import json
import sys
from pathlib import Path

import unreal as u

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import BakeAdversaryMotion as b
from BakeAdversaryMotion import X, Y, Z, add, asset, blend, chord, dot, ease, mul, qmul, rotation, sample, sub, unit

ROOT = "/Game/User_JeHoon/Assets/"
UNITS = {x["id"]: x for x in json.loads(b.SPECS.read_text(encoding="utf-8-sig"))["units"]}
ARGS = u.SystemLibrary.get_command_line().split()


class Parents(dict):
    # Shared skeletons include bones absent from individual skins. 공유 골격에서 현재 메시가 쓰는 관절만 조회합니다.
    def __init__(self, mesh):
        super().__init__()
        self.mesh = mesh

    def __missing__(self, key):
        self[key] = str(self.mesh.get_bone_parent(key))
        return self[key]


class CombatRig(b.Rig):
    def __init__(self, spec):
        self.spec = spec
        self.uid = spec["id"]
        self.mesh = asset(spec["mesh"])
        self.skeleton = self.mesh.get_editor_property("skeleton")
        self.rest = b.extract(self.skeleton.get_reference_pose())
        self.parents = Parents(self.mesh)
        idle = spec["locomotion"][0] if self.uid != "Werewolf" else "/Game/Fantasy_Pack/Animations/2Without_Weapon/Anim_Idle_Without_Weapon"
        self.idle = asset(idle)
        self.stance = sample(self.idle, 0)
        self.set_pose(self.stance)

    def reach(self, chain, pole, *goals):
        target = self.pos(chain[-1])
        for point, amount in goals:
            target = blend(target, point, amount)
        self.solve(*chain, target, pole)


def merge(left, right, weight):
    result = {}
    for name, (p, q) in left.items():
        v, w = right[name]
        result[name] = blend(p, v, weight), unit(blend(q, w if dot(q, w) > 0 else mul(w, -1), weight))
    return result


def combination(r):
    # Crossfade between the two native strikes after contact. 첫 타격 직후 원본 좌우 공격을 연결합니다.
    base = "/Game/ParagonMinions/Characters/Minions/Down_Minions/Animations/Melee/Attack_"
    left, right, lead, gap, steps = asset(base + "B"), asset(base + "A"), 1.24, .37, 36
    frames = []
    for i in range(steps + 1):
        t = i / 30
        first = sample(left, t * lead / left.get_play_length())
        second = sample(right, max(0, t-gap) * lead / right.get_play_length())
        frames.append(merge(first, second, ease((t-gap)/.15)))
    return frames


def twin_strikes(r):
    # Use adjacent right and left swings from one take so both windups stay visible.
    # 한 번에 녹화된 오른쪽과 왼쪽 공격을 이어 써서 두 준비 동작을 보존합니다.
    source = asset("/Game/ParagonGrux/Characters/Heroes/Grux/Animations/PrimaryAttack_FourStrikes")
    frames = []
    for step in range(42):
        t = step / 30
        pose = sample(source, min(1.47, max(0, t - .12) * 1.35) / source.get_play_length())
        frames.append(merge(r.stance, pose, ease(t / .12) * ease((1.37 - t) / .27)))
    return frames


def wolf_combo(r):
    # Repeat the native claw arc on the opposite side, solving the elbow in the mirrored plane.
    # 원본 할퀴기 궤적을 반대편 팔에도 적용하고 팔꿈치를 대칭인 평면에서 풉니다.
    source = asset("/Game/Werewolf/Animations/Anim_Werewolf_attack1")
    frames = []
    for step in range(32):
        t = step / 30
        first = sample(source, min(1.45, t * 2.38) / source.get_play_length())
        r.set_pose(first)
        phase = t - .32
        weight = ease(phase / .23) * ease((1.03 - t) / .27)
        if weight:
            second = sample(source, min(1.5, phase * 2.38) / source.get_play_length())
            r.set_pose(second)
            elbow, hand = r.pos("lowerarm_r"), r.pos("hand_r")
            r.set_pose(first)
            r.turn("spine_01", Z, 53 * weight)
            r.turn("spine_02", Z, 19 * weight)
            r.turn("head", Z, -42 * weight)
            r.reach(("upperarm_l", "lowerarm_l", "hand_l"), (-elbow[0], -.55 * abs(elbow[0]), -45), ((-hand[0], hand[1], hand[2]), weight))
            r.turn("hand_l", X, -27 * weight)
            r.reach(("upperarm_r", "lowerarm_r", "hand_r"), (-1, -.4, -.2), ((-62, -12, 125), weight))
        frames.append(merge(r.stance, r.pose, ease(t / .12) * ease((1.03 - t) / .25)))
    return frames


def paw_slam(r):
    # Keep the rear and slam but omit the moving recovery and reset the root.
    # 일어서기와 내려찍기를 살리고 이동하는 후속 구간을 덜어내며 루트를 고정합니다.
    source = asset(b.SRC + "Enemy_Bear/Enemy_Bear_Animations/ExoGame_Bears_Attack_Melee")
    frames = []
    for step in range(33):
        t = step / 30
        time = min(1.43, .16 + 1.48 * t + .86 * max(0, t - .53))
        pose = sample(source, time / source.get_play_length())
        pose["Root"] = r.stance["Root"]
        frames.append(merge(r.stance, pose, ease(t / .12) * ease((1.07 - t) / .28)))
    return frames


def sweep(r, t):
    # Wind up with the torso, pass through the target and let the wrist follow the elbow.
    # 몸통으로 예비 동작을 만들고 타격점을 통과하며 손목이 팔꿈치를 뒤따라가게 합니다.
    orc = r.uid == "RedOrc"
    stalker = r.uid == "AbyssStalker"
    phase = t - r.spec["windup"]
    wind = chord(phase, (-.46, 0), (-.17, 1), (0, 0))
    cut = chord(phase, (-.18, 0), (.12, 1), (.53, 0))
    thrust = chord(phase, (-.17, 0), (.01, 1), (.26, 0))
    spine, chest, head = ("Spine", "Spine1", "Head") if orc else ("spine_01", "spine_02", "head")
    r.turn(spine, Z, 28 * wind - 41 * cut)
    r.turn(chest, Z, 17 * wind - 23 * cut)
    r.turn(spine, X, 13 * wind - 24 * thrust)
    r.turn(head, Z, -30 * wind + 38 * cut)
    if orc:
        arm = ("RightArm", "RightForeArm", "RightHand")
        r.reach(arm, (-1, -.9, -.3), ((-86, -35, 161), wind), ((58, 32, 107), cut), ((-8, 102, 128), thrust))
        edge = b.rotate(r.orientation("weapon1"), X)
        aim = unit((-wind + .85 * cut, 1.8 * thrust, 1.3 * wind - .4 * cut))
        weight = max(wind, cut, thrust)
        r.set_rotation("RightHand", qmul(b.shortest(edge, blend(edge, aim, weight)), r.orientation("RightHand")))
        r.turn("LeftArm", Z, 32 * cut)
        return
    height = 129 if stalker else 151
    r.reach(("upperarm_r", "lowerarm_r", "hand_r"), (-1, -.7, -.4), ((-86, 12, height + 35), wind), ((57, 36, height - 57), cut), ((-1, 111, height - 15), thrust))
    r.reach(("upperarm_l", "lowerarm_l", "hand_l"), (1, -.9, -.6), ((28, 65, height - 21), wind), ((69, -36, height - 31), cut))
    r.turn("hand_r", X, 19 * wind - 32 * thrust)
    r.turn("hand_r", Z, -32 * cut)
    if stalker:
        for side, sign in [("l", 1), ("r", -1)]:
            r.turn("front_upperarm_" + side, Z, sign * (25 * wind - 32 * cut))
            r.turn("back_upperarm_" + side, X, 19 * wind - 28 * thrust)
    else:
        r.turn("spine_03", X, -12 * cut)


def hammer_swing(r, t, right, left):
    # Drive a rigid handle with both palms using the grip offsets from the original idle.
    # 원본 대기 자세의 양손 간격과 손목 각도를 유지하며 한 자루를 양손으로 움직입니다.
    grip = "ForgeKing_Weapon_Grip"
    start, orientation = r.world(grip)
    wind = chord(t, (0, 0), (.5, 1), (.79, 0))
    swing = chord(t, (.51, 0), (.88, 1), (1.39, 0))
    reach = chord(t, (.5, 0), (.79, 1), (1.28, 0))
    direction = qmul(rotation(Z, -25 * wind + 75 * swing), rotation(Y, -37 * wind + 12 * swing))
    midpoint = add(blend(start, r.pos("ForgeKing_Weapon_Pivot"), .25), (-45 * wind + 8 * swing, -30 * wind + 40 * reach, 118 * wind - 18 * swing))
    center = blend(start, r.pos("ForgeKing_Weapon_Pivot"), .25)
    wrists = [r.world(chain[-1]) for chain in (right, left)]
    r.turn("b_MF_Spine_01", Z, -20 * wind + 32 * swing)
    r.turn("b_MF_Spine_01", X, 12 * wind - 23 * reach)
    goals = [add(midpoint, b.rotate(direction, sub(point, center))) for point, _ in wrists]
    # Shift both grips together into the arms' shared reach before bending either elbow.
    # 양쪽 팔꿈치를 굽히기 전에 양손을 함께 옮겨 두 팔이 모두 닿는 범위에 둡니다.
    for _ in range(10):
        for index, (shoulder, elbow, hand) in enumerate((right, left)):
            radius = b.length(sub(r.pos(hand), r.pos(elbow))) + b.length(sub(r.pos(elbow), r.pos(shoulder))) - .5
            delta = sub(goals[index], r.pos(shoulder))
            if b.length(delta) > radius:
                correction = mul(unit(delta), radius - b.length(delta))
                goals = [add(point, correction) for point in goals]
    for chain, sign, goal, (_, wrist) in zip((right, left), (-1, 1), goals, wrists):
        r.solve(*chain, goal, (sign, -1, -.4))
        r.set_rotation(chain[-1], qmul(direction, wrist))
    r.set_rotation(grip, qmul(direction, orientation))


def claws(r, t, idle):
    r.turn("spine_01", X, -15)
    r.turn("spine_02", X, -13)
    r.turn("head", X, 15)
    for sign, side in [(-1, "r"), (1, "l")]:
        r.turn("upperarm_" + side, X, 47)
        r.turn("upperarm_" + side, Y, -17*sign)
    if idle:
        return
    phase = t - .43
    weight = chord(phase, (-.31, 0), (-.12, 1), (.14, 1), (.42, 0))
    if not weight:
        return
    turn = chord(phase, (-.30, 0), (-.13, -30), (.10, 37), (.4, 0))
    r.turn("spine_01", Z, -turn)
    r.turn("spine_02", X, -10 * weight)
    reach = chord(phase, (-.14, 0), (0, 1), (.13, 0))
    across = chord(phase, (-.14, 76), (.13, -47))
    height = chord(phase, (-.15, 178), (.14, 84))
    r.reach(("upperarm_r", "lowerarm_r", "hand_r"), (-1, -.6, -.9), ((-across, 29 + 65 * reach, height), weight))
    r.turn("hand_r", X, -26 * weight)


def draw(r, t):
    lift = chord(t, (0, 0), (.35, 1), (.81, 1), (1.23, 0))
    pull = chord(t, (.24, 0), (.6, 1), (.67, 1), (.76, 1.3), (1.2, 1))
    r.turn("Bip001-Spine1", Z, 27*lift)
    r.turn("Bip001-Head", Z, -27*lift)
    wrist = r.orientation("Bip001-L-Hand")
    r.reach(("Bip001-L-UpperArm", "Bip001-L-Forearm", "Bip001-L-Hand"), (0, -1, -.4), ((88, -14, 155), lift))
    r.set_rotation("Bip001-L-Hand", qmul(rotation(Z, -27*lift), wrist))
    r.reach(("Bip001-R-UpperArm", "Bip001-R-Forearm", "Bip001-R-Hand"), (-1, 1, .15), (blend((64, -12, 155), (24, 4, 160), pull), lift))


def heavy(r, t, magic):
    hit = r.spec["magic"]["windup"] if magic else r.spec["windup"]
    phase = t-hit
    lift = chord(t, (0, 0), (hit-.19, 1), (hit+.09, 1), (hit+.58, 0))
    drive = chord(phase, (-.2, 0), (0, 1), (.11, 1), (.55, 0))
    right = ("b_MF_UpperArm_R", "b_MF_Forearm_R", "b_MF_Hand_R")
    left = ("b_MF_UpperArm_L", "b_MF_Forearm_L", "b_MF_Hand_L")
    if r.uid == "ForgeKing":
        grip = "ForgeKing_Weapon_Grip"
        start = r.orientation(grip)
        if magic:
            r.reach(left, (1, -.5, 0), ((86, 46, 395), lift), ((51, 86, 350), drive))
            r.reach(right, (-1, 0, -.6), ((-159, 52, 207), lift))
            r.set_rotation(grip, start)
        else:
            hammer_swing(r, t, right, left)
    elif r.uid == "Taskmaster":
        ring = r.orientation("b_MF_Lantern_Ring")
        r.turn("b_MF_Spine_01", Z, 19 * lift - 43 * drive)
        r.turn("b_MF_Spine_01", X, -18 * drive)
        r.reach(right, (-1, -.5, -.3), ((-120, 44, 240), lift), ((-21, 158, 199), drive))
        r.reach(left, (1, -.6, -.2), ((72, 64, 153), lift), ((111, -42, 135), drive))
        r.set_rotation("b_MF_Lantern_Ring", qmul(rotation(X, 16 * lift - 24 * drive), ring))
    elif r.uid == "IceOracle":
        r.turn("b_MF_Spine_01", X, 10 * lift - 23 * drive)
        r.turn("b_MF_Spine_01", Z, 12 * lift - 32 * drive)
        r.reach(left, (1, -.8, -.4), ((59, 119, 241), lift), ((135, 51, 142), drive))
        r.reach(right, (-1, -.8, -.4), ((-45, 110, 234), lift), ((-22, 208, 203), drive))
        palm = right[-1]
        r.set_rotation(palm, qmul(b.shortest(b.rotate(r.orientation(palm), X), Y), r.orientation(palm)))
    elif magic and r.uid == "ElementalSentry":
        r.turn("b_MF_Spine_01", X, 19 * lift - 62 * drive)
        r.reach(right, (-1, -.7, 0), ((-54, 27, 239), lift), ((-21, 105, 45), drive))
        r.reach(left, (1, -.4, -.2), ((71, 92, 133), lift), ((109, 2, 84), drive))
    elif magic:
        stone = r.uid == "CragGolem"
        r.turn("spine_01" if stone else "b_MF_Spine_01", X, 14*lift-53*drive)
        for sign, chain, side in [(-1, right, "r"), (1, left, "l")]:
            if stone:
                chain = ("upperarm_"+side, "lowerarm_"+side, "hand_"+side)
            size = .83 if stone else 1
            r.reach(chain, (sign, -.5, 0), (mul((sign*40, 39, 232), size), lift), (mul((sign*24, 83, 66), size), drive))
    else:
        mace = r.uid == "MaceGolem"
        if mace:
            right = (*right[:2], "b_MF_Hand_R_Mace")
        size = 1.0 if mace else .61
        punch = chord(phase, (-.14, 0), (0, 1), (.06, 1), (.33, 0))
        r.turn("b_MF_Spine_01", Z, 23 * lift - 58 * punch)
        r.turn("b_MF_Spine_01", X, -14 * punch)
        r.reach(right, (-1, -.8, -.3), (mul((-117, 57, 229), size), lift), (mul((-20, 211, 215), size), punch))
        r.reach(left, (1, -.5, -.7), (mul((39, 105, 213), size), lift), (mul((95, 25, 151), size), punch))


def frames_for(r, kind):
    idle = kind == "idle"
    magic = kind == "magic"
    if r.uid == "Centaur":
        # Raise the striking hand while retaining the donor's hidden bow, arrow and sheathed sword tracks.
        # 검을 든 손목을 높이고 원본의 활·화살·칼집 속 검 숨김 트랙을 유지합니다.
        from BakeParagonMonsterMotion import sample as pose_at, tracks
        src = asset("/Game/QuadrapedCreatures/Centaur/Animations/ANIM_Centaur_Attack2Sword")
        steps = round(src.get_play_length()*30)
        frames = []
        r.scales = {}
        for i in range(steps+1):
            pose = tracks(pose_at(src, i/steps))
            r.set_pose({name: b.unpack(transform) for name, transform in pose.items()})
            for name, transform in pose.items():
                r.scales.setdefault(name, []).append(transform.scale3d)
            weight = chord(i/30, (0, 0), (.22, 1), (.32, 1), (.61, 0))
            r.turn("CENTAUR_HAND_R", X, 51*weight)
            frames.append(r.pose)
        return frames
    if r.uid == "DuskBlade":
        return combination(r)
    if r.uid == "TwinCrusher":
        return twin_strikes(r)
    if r.uid == "MoonHowler":
        return wolf_combo(r)
    if r.uid == "StoneBear":
        return paw_slam(r)
    if r.uid == "BroodMatron":
        src = asset(b.SRC + "Enemy_Great_Spider/Enemy_SpiderGreater_Animation/ExoGame_Greater_Spider_Cast_Roar")
        r.set_pose(r.rest)
        r.reference = {n: r.world(n) for n in r.rest}
        frames = []
        for i in range(43):
            t = i / 30
            r.set_pose(b.retarget(r, src, i / 42))
            spread = chord(t, (0, 0), (.42, 1), (.69, 1), (1.32, 0))
            spit = chord(t, (.44, 0), (.61, 1), (.71, .7), (1, 0))
            r.turn("head", X, 12 * spread - 30 * spit)
            r.shift("head", (0, 14 * spit - 6 * spread, -10 * spit))
            for sign, side in [(1, "Right"), (-1, "Left")]:
                r.turn(side + "_Pincer_Arm_1", Z, sign * 24 * spread)
                r.turn(side + "_Pincer_Arm_2", X, -22 * spit)
            frames.append(r.pose)
        return b.corrected_legs(r, frames)
    if r.uid == "AshGunner":
        fire = asset("/Game/ParagonRevenant/Characters/Heroes/Revenant/Animations/Primary_Fire_Med")
        steps = round(fire.get_play_length() * 30) + 9
        return [merge(r.stance, sample(fire, max(0, i - 9) / (steps - 9)), ease(i / 7)) for i in range(steps + 1)]
    duration = (r.spec["magic"] if magic else r.spec)["windup"] + .6
    steps = round((r.idle.get_play_length() if idle else duration)*30)
    result = []
    for i in range(steps+1):
        r.set_pose(sample(r.idle, i/steps) if idle else r.stance)
        t = i/30
        if r.uid in ("MarshReptile", "AbyssStalker", "RedOrc"):
            sweep(r, t)
        elif r.uid == "Werewolf":
            claws(r, t, idle)
        elif r.uid == "BrassArcher":
            draw(r, t)
        else:
            heavy(r, t, magic)
        # Blend IK back into the original elbow plane at both boundaries. 시작과 종료 지점에서 원본 팔꿈치 방향으로 부드럽게 이어 줍니다.
        result.append(r.pose if idle else merge(r.stance, r.pose, ease(t/.13)*ease((steps-i)/5)))
    return result


def build_gauntlet():
    # The boss has wrist bones but no skinned hands. Bake one segmented gauntlet for both wrists.
    # 대장 메시에는 손목 뼈만 있고 손 형상이 없어 양 손목에 쓸 관절형 건틀릿을 굽습니다.
    path = UNITS["ElementalTitan"]["attachments"][0]["mesh"]
    if not path.startswith(ROOT) or not path.endswith("/SM_ElementalTitan_Gauntlet"):
        raise RuntimeError("기갑대장 주먹 경로 오류")
    if b.A.does_asset_exist(path):
        return
    mesh = u.DynamicMesh()
    options = u.GeometryScriptPrimitiveOptions()

    def joint(start, end, radius, sides=8):
        axis = sub(end, start)
        transform = u.Transform(location=u.Vector(*start), rotation=u.MathLibrary.make_rot_from_z(u.Vector(*axis)))
        u.GeometryScript_Primitives.append_cylinder(mesh, options, transform, radius, b.length(axis), sides, 0, True)

    joint((-17, 0, 0), (5, 0, 0), 15, 12)
    joint((-10, 0, 0), (-3, 0, 0), 18, 12)
    joint((11, 0, -16), (11, 0, 16), 14)
    for index, height in enumerate((-14, -5, 4, 13)):
        tip = 26 if index in (1, 2) else 23
        joint((9, 8, height), (tip, 8, height), 5.5)
        joint((tip, 9, height), (tip, -7, height), 5.8)
        joint((tip, -7, height), (15, -10, height), 4.7)
    joint((4, -6, 13), (14, -17, 9), 7)
    joint((14, -17, 9), (19, -14, -2), 6)
    glove, _ = u.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path, u.GeometryScriptCreateNewStaticMeshAssetOptions())
    if not glove:
        raise RuntimeError("기갑대장 주먹 생성 실패")
    glove.set_material(0, asset("/Game/InfinityBladeIceLands/Environments/Ice/Ice_Fortress/Materials/M_Ice_Fort_Iron_1_Glow"))
    if not b.A.save_loaded_asset(glove, False):
        raise RuntimeError("기갑대장 주먹 저장 실패")


def bake(uid, kind):
    spec = UNITS[uid]
    path = spec["magic"]["sequence"] if kind == "magic" else spec["locomotion"][0] if kind == "idle" else spec["attack"]
    if not path.startswith(ROOT):
        raise RuntimeError("외부 원본 보호 " + path)
    r = CombatRig(spec)
    if b.A.does_asset_exist(path):
        if "-MonsterMotionOverwrite" not in ARGS:
            raise RuntimeError("기존 동작 보호 " + path)
        seq = asset(path)
    else:
        factory = u.AnimSequenceFactory()
        factory.set_editor_property("edit_after_new", False)
        factory.set_editor_property("target_skeleton", r.skeleton)
        factory.set_editor_property("preview_skeletal_mesh", r.mesh)
        folder, name = path.rsplit("/", 1)
        seq = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.AnimSequence, factory)
    if not seq or seq.get_editor_property("skeleton") != r.skeleton:
        raise RuntimeError(path)
    frames = frames_for(r, kind)
    b.write_frames(r, seq, frames, getattr(r, "scales", None))
    u.log("MONSTER_MOTION " + path)


TASKS = {
    "idle": ["Werewolf"],
    "attack": "Centaur DuskBlade TwinCrusher StoneBear RedOrc MoonHowler Werewolf MarshReptile BrassArcher AshGunner MaceGolem ElementalSentry IceOracle ForgeKing AbyssStalker".split(),
    "magic": "BroodMatron ForgeKing ElementalSentry Taskmaster CragGolem".split()
}


if __name__ == "__main__":
    build_gauntlet()
    for group, names in TASKS.items():
        for name in names:
            bake(name, group)
