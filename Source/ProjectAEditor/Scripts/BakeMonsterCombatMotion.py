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
    if r.uid == "TwinCrusher":
        base = "/Game/ParagonGrux/Characters/Heroes/Grux/Animations/PrimaryAttack_"
        left, right, lead, gap, steps = asset(base + "LA_Fast"), asset(base + "RA_Fast"), 1.0, .35, 30
    else:
        base = "/Game/ParagonMinions/Characters/Minions/Down_Minions/Animations/Melee/Attack_"
        left, right, lead, gap, steps = asset(base + "B"), asset(base + "A"), 1.24, .37, 36
    frames = []
    for i in range(steps + 1):
        t = i / 30
        first = sample(left, t * lead / left.get_play_length())
        second = sample(right, max(0, t-gap) * lead / right.get_play_length())
        frames.append(merge(first, second, ease((t-gap)/.15)))
    return frames


def daggers(r):
    base = ROOT + "ParagonAnimationsRetargetedToManny/GreystoneManny/Attack/AS_DoubleStrike_"
    attacks = [asset(base + side) for side in ("Left", "Right")]
    frames = []
    for i in range(34):
        t = i / 30
        r.set_pose(r.stance)
        r.turn("spine_01", Z, chord(t, (0, 0), (.12, -30), (.31, 40), (.49, 28), (.7, -38), (1.1, 0)))
        for side, seq, time, weight in [("l", attacks[0], t, ease(t/.1)*ease((.58-t)/.18)), ("r", attacks[1], t+.28, ease((t-.32)/.13)*ease((1.1-t)/.23))]:
            if not weight:
                continue
            # Transfer player arm directions without changing the assassin's bone lengths. 팔 길이는 보존하고 플레이어 쌍수의 관절 방향을 옮깁니다.
            pose = b.EXT.get_anim_pose_at_time(seq, min(time, seq.get_play_length()), u.AnimPoseEvaluationOptions())
            chain = ["upperarm_" + side, "lowerarm_" + side, "hand_" + side]
            points = [b.unpack(b.EXT.get_bone_pose(pose, n, u.AnimPoseSpaces.WORLD))[0] for n in chain]
            initial = dict(r.pose)
            for j in range(2):
                r.point(chain[j], chain[j+1], add(r.pos(chain[j]), sub(points[j+1], points[j])))
            r.set_pose(merge(initial, r.pose, weight))
        frames.append(r.pose)
    return frames


def claws(r, t, idle):
    if r.uid == "Werewolf":
        r.turn("spine_01", X, -15)
        r.turn("spine_02", X, -13)
        r.turn("head", X, 15)
        for sign, side in [(-1, "r"), (1, "l")]:
            r.turn("upperarm_" + side, X, 47)
            r.turn("upperarm_" + side, Y, -17*sign)
    if idle:
        return
    moon = r.uid == "MoonHowler"
    for sign, side, hit in ([(1, "l", .33), (-1, "r", .67)] if moon else [(-1, "r", .43)]):
        phase = t-hit
        sweep = chord(phase, (-.31, 0), (-.12, 1), (.14, 1), (.42, 0))
        if not sweep:
            continue
        turn = chord(phase, (-.30, 0), (-.13, -30), (.10, 37), (.4, 0))
        r.turn("spine_01", Z, sign * turn)
        r.turn("spine_02", X, -10*sweep)
        reach = chord(phase, (-.14, 0), (0, 1), (.13, 0))
        across = chord(phase, (-.14, 76), (.13, -47))
        height = chord(phase, (-.15, 178), (.14, 84))
        point = mul((sign*across, 29+65*reach, height), 1.2 if moon else 1)
        r.reach(("upperarm_"+side, "lowerarm_"+side, "hand_"+side), (sign, -.6, -.9), (point, sweep))
        r.turn("hand_"+side, X, -26*sweep)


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
            r.turn("b_MF_Spine_01", X, 13*lift-32*drive)
            r.reach(right, (-1, 0, -.4), ((-124, 79, 350), lift), ((-57, 144, 221), drive))
            r.set_rotation(grip, qmul(rotation(Z, 79*drive), qmul(rotation(Y, -46*lift+49*drive), start)))
            target = blend(r.pos(grip), r.pos("ForgeKing_Weapon_Pivot"), .46)
            r.reach(left, (1, -.4, -.6), (target, lift))
    elif r.uid == "Taskmaster":
        ring = r.orientation("b_MF_Lantern_Ring")
        r.turn("b_MF_Spine_01", Z, -21*drive)
        r.reach(right, (-1, -.5, -.3), ((-82, 60, 227), lift), ((-32, 121, 193), drive))
        r.set_rotation("b_MF_Lantern_Ring", ring)
    elif magic:
        stone = r.uid == "CragGolem"
        r.turn("spine_01" if stone else "b_MF_Spine_01", X, 14*lift-53*drive)
        for sign, chain, side in [(-1, right, "r"), (1, left, "l")]:
            if stone:
                chain = ("upperarm_"+side, "lowerarm_"+side, "hand_"+side)
            size = .83 if stone else 1
            r.reach(chain, (sign, -.5, 0), (mul((sign*40, 39, 232), size), lift), (mul((sign*24, 83, 66), size), drive))
    elif r.uid == "AbyssStalker":
        r.turn("spine_02", X, -19*drive)
        for sign, side in [(-1, "r"), (1, "l")]:
            chain = ("upperarm_"+side, "lowerarm_"+side, "hand_"+side)
            r.reach(chain, (sign, -.6, -.5), ((sign*81, 30, 145), lift), ((sign*9, 105, 95), drive))
            r.turn("front_upperarm_"+side, X, 28*drive)
    else:
        if r.uid == "MaceGolem":
            right = (*right[:2], "b_MF_Hand_R_Mace")
            start, end = (-115, 67, 216), (-22, 204, 196)
        elif r.uid == "IceOracle":
            start, end = (-86, 75, 349), (-30, 192, 226)
        else:
            start, end = (-66, 23, 133), (-16, 102, 126)
        r.turn("b_MF_Spine_01", Z, 17*lift-48*drive)
        r.turn("b_MF_Spine_01", X, -16*drive)
        r.reach(right, (-1, -.7, -.5), (start, lift), (end, drive))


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
    if r.uid in ("DuskBlade", "TwinCrusher"):
        return combination(r)
    if r.uid == "Assassin":
        return daggers(r)
    if r.uid == "BroodMatron":
        src = asset(b.SRC + "Enemy_Great_Spider/Enemy_SpiderGreater_Animation/ExoGame_Greater_Spider_Cast_Roar")
        r.set_pose(r.rest)
        r.reference = {n: r.world(n) for n in r.rest}
        return b.corrected_legs(r, [b.retarget(r, src, i/42) for i in range(43)])
    if r.uid == "AshGunner":
        fire = asset("/Game/ParagonRevenant/Characters/Heroes/Revenant/Animations/Primary_Fire_Med")
        steps = round(fire.get_play_length()*30)+5
        return [merge(r.stance, sample(fire, max(0, i-5)/(steps-5)), ease(i/5)) for i in range(steps+1)]
    duration = (r.spec["magic"] if magic else r.spec)["windup"] + .6
    steps = round((r.idle.get_play_length() if idle else duration)*30)
    result = []
    for i in range(steps+1):
        r.set_pose(sample(r.idle, i/steps) if idle else r.stance)
        t = i/30
        if r.uid in ("Werewolf", "MarshReptile", "MoonHowler"):
            claws(r, t, idle)
        elif r.uid == "BrassArcher":
            draw(r, t)
        else:
            heavy(r, t, magic)
        # Blend IK back into the original elbow plane at both boundaries. 시작과 종료 지점에서 원본 팔꿈치 방향으로 부드럽게 이어 줍니다.
        result.append(r.pose if idle else merge(r.stance, r.pose, ease(t/.13)*ease((steps-i)/5)))
    return result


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
    "attack": "Centaur DuskBlade TwinCrusher Assassin MoonHowler Werewolf MarshReptile BrassArcher AshGunner MaceGolem ElementalSentry IceOracle ForgeKing AbyssStalker".split(),
    "magic": "BroodMatron ForgeKing ElementalSentry Taskmaster CragGolem".split()
}


if __name__ == "__main__":
    for group, names in TASKS.items():
        for name in names:
            bake(name, group)
