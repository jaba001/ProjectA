import json
import math
import sys
from pathlib import Path

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(unreal.Paths.project_dir()).resolve() / "Source/ProjectAEditor/Scripts"))
import BakeAdversaryMotion as rig
import BakeParagonMonsterMotion as anim


WARD_CASTERS = {"FrostGolem", "WardGrunt"}


def arm_chains(bones):
    if "b_MF_UpperArm_L" in bones:
        return [tuple("b_MF_" + name + "_" + side for name in ("UpperArm", "Forearm", "Hand")) for side in ("L", "R")]
    return [tuple(name + "_" + side for name in ("upperarm", "lowerarm", "hand")) for side in ("l", "r")]


def read_joint(pose, bone):
    return rig.unpack(unreal.AnimPoseExtensions.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD))


def mix(start, end, alpha):
    aligned = end if rig.dot(start, end) >= 0 else rig.mul(end, -1)
    return rig.unit(rig.blend(start, aligned, alpha))


def shape_ward(target, chains, phase, release, amount):
    # Bend the long forearms towards the target, then open the ward as the spell releases.
    # 긴 아래팔을 표적 쪽으로 굽힌 뒤 주문이 발동할 때 양팔을 벌려 결계를 펼칩니다.
    lift = rig.chord(phase, (0, 0), (release * .62, 1), (release, .48), (.72, .08), (1, 0))
    spread = rig.chord(phase, (0, 0), (release * .62, .12), (release, 1), (.7, .54), (1, 0))
    for side, (_, (arm, elbow, hand)) in zip((1, -1), chains):
        upper = (side * (.52 + .32 * spread), .46, -.62 + .68 * lift)
        lower = (side * (-.25 + .53 * spread), 1., -.25 + 1.6 * lift)
        for joint, child, direction in ((arm, elbow, upper), (elbow, hand, lower)):
            start = target.pos(joint)
            current = rig.unit(rig.sub(target.pos(child), start))
            goal = rig.blend(current, rig.unit(direction), amount * .85)
            target.point(joint, child, rig.add(start, goal))


def transfer(spec, source, target):
    magic = spec["magic"]
    start, end, duration = magic["retarget_range"]
    steps = round(duration * 30)
    if not 0 <= start < end <= source.get_play_length() + .001 or not 0 < magic["windup"] < steps / 30:
        raise RuntimeError(spec["id"])
    end = min(end, source.get_play_length())
    if spec["id"] == "SkySpark":
        # Resolve the additive wing beat against its own flight pose. 날갯짓의 가산 트랙을 비행 기준 자세와 합성합니다.
        return [anim.tracks(anim.sample(source, index / steps)) for index in range(steps + 1)]
    # Keep the target stance and its joint offsets, including the extra calf links on the elemental frames.
    # 정령 기갑의 추가 종아리 관절을 포함해 대상의 지지 자세와 뼈 길이를 유지합니다.
    stance = spec["attack"] if spec["id"].endswith("Grunt") else spec["locomotion"][0]
    idle = anim.sample(anim.asset(stance), 0)
    rest = anim.tracks(idle)
    target.set_pose(rig.extract(idle))
    neutral = target.pose
    first = anim.sample(source, start / source.get_play_length())
    names = anim.tracks(first)
    chains = list(zip(arm_chains(names), arm_chains(rest)))
    source_spine = "b_MF_Spine_03" if "b_MF_Spine_03" in names else "spine_03"
    target_spine = next(bone for bone in rest if bone.lower() in ("b_mf_spine_02", "spine_02"))
    initial = read_joint(first, source_spine)[1]
    # Calibrate the donor's local bone axes once, then transfer full component rotations, including forearm twist.
    # 원본의 관절 축을 한 번 보정하고 전완 회전을 포함한 컴포넌트 공간 회전을 옮깁니다.
    offsets = {}
    for donor, receiver in chains:
        for joint in (0, 1):
            a, b = donor[joint:joint + 2]
            x, y = receiver[joint:joint + 2]
            origin, orientation = read_joint(first, a)
            line = rig.sub(read_joint(first, b)[0], origin)
            align = rig.shortest(rig.sub(target.pos(y), target.pos(x)), line)
            offsets[x] = rig.qmul(rig.inverse(orientation), rig.qmul(align, target.orientation(x)))
    sequence = []
    prior = {}
    for i in range(steps + 1):
        t = i / steps
        amount = rig.ease(t / .18) * rig.ease((1 - t) / .27)
        pose = anim.sample(source, (start + (end - start) * t) / source.get_play_length())
        target.set_pose(neutral)
        swing = rig.qmul(read_joint(pose, source_spine)[1], rig.inverse(initial))
        torso = target.orientation(target_spine)
        target.set_rotation(target_spine, mix(torso, rig.qmul(swing, torso), .5 * amount))
        for donor, receiver in chains:
            for joint in (0, 1):
                name = receiver[joint]
                goal = rig.qmul(read_joint(pose, donor[joint])[1], offsets[name])
                # Track the same quaternion hemisphere through overhead arcs. 머리 위를 지나갈 때 회전 보간의 방향을 유지합니다.
                base = target.orientation(name)
                if rig.dot(prior.get(name, base), goal) < 0:
                    goal = rig.mul(goal, -1)
                prior[name] = goal
                weight = amount * (.75 if spec["id"] == "ForgeKing" else 1)
                target.set_rotation(name, rig.unit(rig.blend(base, goal, weight)))
        if spec["id"] in WARD_CASTERS:
            shape_ward(target, chains, t, magic.get("source_release", magic["windup"]) / duration, amount)
        # Keep the lantern vertical, and carry the forge hammer with its grip instead of inheriting wrist roll.
        # 등불은 수직으로 유지하고 대장장이의 망치는 손목 비틀림 없이 손잡이와 함께 움직입니다.
        for bone in ("b_MF_Lantern_Ring", "ForgeKing_Weapon_Grip"):
            if bone in rest:
                target.set_rotation(bone, read_joint(idle, bone)[1])
        frame = dict(rest)
        for name, (_, rotation) in target.pose.items():
            if target.pose[name] == neutral[name]:
                continue
            if not all(math.isfinite(value) for value in rotation) or abs(rig.length(rotation) - 1) > .0001:
                raise RuntimeError(name)
            transform = rest[name].copy()
            transform.rotation = unreal.Quat(*rotation)
            frame[name] = transform
        sequence.append(frame)
    # Smooth sharp arm reversals on short rigs without shifting the release frame or the planted feet.
    # 짧은 팔의 급격한 방향 전환을 완화하고 발 위치와 시전 프레임은 그대로 유지합니다.
    for bone in rest:
        if all(frame[bone] is rest[bone] for frame in sequence):
            continue
        keys = [rig.unpack(frame[bone])[1] for frame in sequence]
        for i in range(1, len(keys)):
            if rig.dot(keys[i], keys[i - 1]) < 0:
                keys[i] = rig.mul(keys[i], -1)
        for i in range(1, steps):
            window = [keys[max(0, min(steps, i + k))] for k in range(-3, 4)]
            values = [sum(a * b for a, b in zip(axis, (1, 2, 3, 4, 3, 2, 1))) for axis in zip(*window)]
            transform = rest[bone].copy()
            transform.rotation = unreal.Quat(*rig.unit(values))
            sequence[i][bone] = transform
    return sequence


def bake(spec, verify):
    magic = spec["magic"]
    path = magic["sequence"]
    if path != spec["animation_output"] + "/AS_MonsterMagic_" + spec["id"] or not path.startswith("/Game/User_JeHoon/Assets/"):
        raise RuntimeError(path)
    inputs = [magic["retarget_from"], magic["retarget_range"], spec["mesh"]]
    if spec["id"] in WARD_CASTERS:
        inputs.extend(["WardCast.v1", magic.get("source_release", magic["windup"])])
    metadata = json.dumps(inputs)
    mesh = anim.asset(spec["mesh"])
    if anim.ASSETS.does_asset_exist(path):
        output = anim.asset(path)
    else:
        if verify:
            raise RuntimeError(path)
        frames = transfer(spec, anim.asset(magic["retarget_from"]), rig.Rig(spec))
        output = anim.save_sequence(mesh, path, frames, metadata)
    if anim.ASSETS.get_metadata_tag(output, anim.TAG) != metadata or mesh.get_editor_property("skeleton") != output.get_editor_property("skeleton"):
        raise RuntimeError(path)
    if unreal.AnimationLibrary.get_animation_notify_events(output) or not math.isclose(output.get_play_length(), round(magic["retarget_range"][2] * 30) / 30, abs_tol=.001):
        raise RuntimeError(path)
    return output


if __name__ == "__main__":
    units = json.loads(Path(__file__).with_name("MonsterContentSpecs.json").read_text(encoding="utf-8-sig"))["units"]
    for item in units:
        if item.get("magic", {}).get("retarget_from"):
            bake(item, "-MonsterVerifyOnly" in unreal.SystemLibrary.get_command_line())
