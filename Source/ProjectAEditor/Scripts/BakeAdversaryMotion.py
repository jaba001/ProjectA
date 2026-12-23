from pathlib import Path
import json
import math
from math import pi, sin, cos
import unreal as u

SPECS = Path(u.Paths.project_dir()).resolve() / "Source/ProjectAEditor/Scripts/MonsterContentSpecs.json"
ROOT = "/Game/User_JeHoon/Assets/InfinityBladeAdversaries/Enemy/"
SRC = "/Game/InfinityBladeAdversaries/Enemy/"
UNITS = [s for s in json.loads(SPECS.read_text(encoding="utf-8-sig"))["units"] if s["mesh"].startswith(SRC)]
EXT = u.AnimPoseExtensions
A = u.EditorAssetLibrary
TAG = "ProjectA.IBMotion"
VER = "RigBake1"
X, Y, Z = (1., 0., 0.), (0., 1., 0.), (0., 0., 1.)
ZERO, IDENTITY = (0., 0., 0.), (0., 0., 0., 1.)


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def mul(v, s):
    return tuple(x * s for x in v)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def length(v):
    return math.sqrt(dot(v, v))


def unit(v):
    return mul(v, 1 / max(length(v), 1e-8))


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def qmul(q, r):
    x, y, z, w = q
    a, b, c, d = r
    return (w*a+x*d+y*c-z*b, w*b-x*c+y*d+z*a, w*c+x*b-y*a+z*d, w*d-x*a-y*b-z*c)


def inverse(q):
    return (-q[0], -q[1], -q[2], q[3])


def rotate(q, v):
    return qmul(qmul(q, (*v, 0.)), inverse(q))[:3]


def rotation(axis, degrees):
    half = math.radians(degrees) * .5
    return (*mul(axis, sin(half)), cos(half))


def shortest(a, b):
    a, b = unit(a), unit(b)
    return unit((*cross(a, b), 1 + dot(a, b)))


def blend(a, b, t):
    return add(mul(a, 1-t), mul(b, t))


def ease(t):
    t = max(0., min(1., t))
    return t * t * (3 - 2 * t)


def chord(t, *keys):
    for (p, start), (q, end) in zip(keys, keys[1:]):
        if t <= q:
            return start + (end - start) * ease((t-p)/(q-p))
    return keys[-1][1]


def unpack(t):
    v, q = t.translation, t.rotation
    return (v.x, v.y, v.z), unit((q.x, q.y, q.z, q.w))


def extract(pose):
    return {str(n): unpack(EXT.get_bone_pose(pose, n)) for n in EXT.get_bone_names(pose)}


def asset(path):
    obj = u.load_asset(path)
    if not obj:
        raise RuntimeError(path)
    return obj


def sample(seq, fraction):
    return extract(EXT.get_anim_pose_at_time(seq, min(1., fraction) * seq.get_play_length(), u.AnimPoseEvaluationOptions()))


class Rig:
    def __init__(self, spec):
        self.spec = spec
        self.uid = spec["id"]
        self.mesh = asset(spec["mesh"])
        self.skeleton = self.mesh.get_editor_property("skeleton")
        self.rest = extract(self.skeleton.get_reference_pose())
        self.parents = {n: str(self.mesh.get_bone_parent(n)) for n in self.rest}
        self.set_pose(self.rest)
        self.reference = {n:self.world(n) for n in self.rest}
        self.stance = self.rest
        if self.uid.startswith("Ice"):
            self.stance = sample(asset(SRC + "Enemy_Frost_Giant/Enemy_Frost_Giant_All_Animation/ExoGame_FrostGiant_Attck_Melee_C"), 0)
        if self.uid in ("RocketGolem", "MaceGolem"):
            self.stance = sample(asset(SRC + "Enemy_Robo_Golem/Enemy_Robo_Golem_Animation/ExoGame_RoboGolem_Projectile_Fire"), 0)
        if self.uid == "ForgeKing":
            self.stance = sample(asset(spec["locomotion"][0]), 0)
        if self.rest.keys() != self.stance.keys():
            raise RuntimeError(self.uid)
        self.set_pose(self.stance)

    def set_pose(self, data):
        self.pose = dict(data)
        self.cache = {"None": (ZERO, IDENTITY)}

    def world(self, name):
        if name not in self.cache:
            t, r = self.world(self.parents[name])
            offset, orient = self.pose[name]
            self.cache[name] = add(t, rotate(r, offset)), unit(qmul(r, orient))
        return self.cache[name]

    def pos(self, name):
        return self.world(name)[0]

    def orientation(self, name):
        return self.world(name)[1]

    def set_rotation(self, name, q):
        self.pose[name] = self.pose[name][0], unit(qmul(inverse(self.orientation(self.parents[name])), q))
        self.cache = {"None": (ZERO, IDENTITY)}

    def turn(self, name, axis, degrees):
        self.set_rotation(name, qmul(rotation(axis, degrees), self.orientation(name)))

    def shift(self, name, vector):
        t, q = self.pose[name]
        self.pose[name] = add(t, rotate(inverse(self.orientation(self.parents[name])), vector)), q
        self.cache = {"None": (ZERO, IDENTITY)}

    def point(self, name, child, target):
        origin = self.pos(name)
        self.set_rotation(name, qmul(shortest(sub(self.pos(child), origin), sub(target, origin)), self.orientation(name)))

    # Solve the knee in the limb plane and preserve the imported bone lengths. 무릎을 관절 평면에서 풀고 원본 골격의 길이를 유지합니다.
    def solve(self, a, b, c, target, pole):
        start, mid, end = self.pos(a), self.pos(b), self.pos(c)
        upper, lower = length(sub(mid, start)), length(sub(end, mid))
        axis = unit(sub(target, start))
        normal = unit(sub(pole, mul(axis, dot(axis, pole))))
        reach = max(abs(upper-lower)+.01, min(length(sub(target, start)), upper+lower-.01))
        along = (upper*upper + reach*reach - lower*lower) / (2 * reach)
        side = math.sqrt(max(0, upper*upper - along*along))
        self.point(a, b, add(add(start, mul(axis, along)), mul(normal, side)))
        self.point(b, c, add(start, mul(axis, reach)))


def step(phase):
    t = phase % 1
    if t < .56:
        return 1 - 2*t/.56, 0.
    swing = (t-.56)/.44
    return -cos(pi*swing), sin(pi*swing)**2


# Diagonal paw pairs share a planted interval and an airborne return. 대각선 발을 한 쌍으로 묶고 지지와 회수 구간을 나눕니다.
def wolf(r, t):
    phase = 2*pi*t
    r.shift("Body", (1.6*sin(phase), 0, -8.2+2.3*sin(2*phase)))
    r.turn("spine_lo", Z, 4*sin(phase))
    r.turn("spine_up", X, -5+2*cos(2*phase))
    r.turn("Neck", X, -4*sin(2*phase))
    r.turn("head", Z, -4*sin(phase))
    r.turn("Jaw", X, -7+2*sin(2*phase))
    for j in range(1, 5):
        r.turn("tail"+str(j), Z, 7*sin(phase-j*.5))
        r.turn("tail"+str(j), X, 5+2*cos(2*phase-j*.5))
    for s, sign in (("lf", 1), ("rt", -1)):
        p = t if sign == 1 else t+.5
        y, up = step(p)
        paw = "hand_" + s
        r.solve("uparm_"+s, "loarm_"+s, paw, (39*sign, 44+22*y, 11+12*up), (.12*sign, -1, 0))
        r.set_rotation(paw, r.reference[paw][1])
        r.turn(paw, X, 9*up)
        y, up = step(p+.49)
        paw = "foot_" + s
        lower = "loleg_" + s
        goal = (21*sign, -39+20*y, 11+11*up)
        tip = rotate(rotation(X, -14*y-13*up), sub(r.reference[paw][0], r.reference[lower][0]))
        r.solve("upleg_"+s, "midleg_"+s, lower, sub(goal, tip), (.12*sign, 1, 0))
        r.point(lower, paw, goal)
        r.set_rotation(paw, r.reference[paw][1])
        r.turn(paw, X, 12*up)


def worm(r, t):
    gather = chord(t, (0, 0), (.29, 1), (.51, 0))
    bite = chord(t, (.28, 0), (.49, 1), (.55, .94), (1, 0))
    pinch = chord(t, (.02, 0), (.32, -1), (.54, 1), (.75, .65), (1, 0))
    r.shift("Pelvis", (0, 16*gather-42*bite, 8*gather+7*bite))
    r.turn("Spine01", X, -22*gather-6*bite)
    r.turn("Jaw", X, 26*gather+14*bite)
    r.turn("head", X, -12*gather)
    for suffix, side in (("Lt", 1), ("Rt", -1)):
        r.turn("Pincher_"+suffix+"_01", Z, -side*31*pinch)
        r.turn("Pincher_"+suffix+"_02", Z, -side*19*pinch)
    r.turn("Tail01", X, -8*gather+3*bite)
    r.turn("Tail02", Z, 12*gather-11*bite)
    r.turn("Sack_01", X, -15*gather+12*bite)


# Both hands and the embedded weapon follow the spine together. 두 손의 간격을 고정한 채 내장 무기를 상체와 함께 회전시킵니다.
def forge(r, t):
    lift = chord(t, (0, 0), (.38, 1), (.63, 0), (.74, -.05), (1, 0))
    swing = chord(t, (0, 0), (.34, -.31), (.63, 1), (.71, 1.08), (1, 0))
    r.turn("b_MF_Spine_01", Z, 42*swing)
    r.turn("B_MF_Spine_02", Z, 28*swing)
    r.turn("b_MF_Spine_03", Z, 13*swing)
    r.turn("b_MF_Spine_01", Y, -39*lift)
    r.turn("B_MF_Spine_02", X, -3*swing+9*lift)
    r.turn("b_MF_Neck", Z, -43*swing)
    r.turn("b_MF_Neck", Y, 22*lift)


# Start from a native fighting pose and place each foot with the target rig's limb lengths. 원본 전투 자세에서 각 골격의 다리 길이에 맞춰 발을 배치합니다.
def biped(r, kind, t, impact):
    uid = r.uid
    attack = kind == "Attack"
    moving = kind == "Walk"
    elemental = uid.startswith("Elemental")
    frost = uid.startswith("Ice")
    lamp = uid == "Taskmaster"
    robot = uid in ("MaceGolem", "RocketGolem")
    phase = 2*pi*t
    wave, weight = sin(phase), cos(phase)
    length_scale = r.reference["b_MF_Pelvis"][0][2]
    lean = chord(t, (0, 0), (impact*.66, -.45), (impact, 1), (impact+.06, .91), (1, 0)) if attack else 0.
    lift = chord(t, (0, 0), (impact*.54, 1), (impact, 0), (1, 0)) if attack else 0.
    breath = wave if not moving and not attack else 0.
    swing = weight if moving else 0.
    bob = .026 * sin(2*phase+.7) if moving else .012*breath
    side = .053*wave if moving else .009*breath
    rise = -.047 if not frost else .046
    if robot:
        rise = -.035
    r.shift("b_MF_Pelvis", mul((side, .043*lean, rise+bob-.016*lift), length_scale))
    r.turn("b_MF_Spine_01", X, -2.8+1.7*breath-4*lean)
    r.turn("B_MF_Spine_02", Z, 6*swing-17*lean)
    r.turn("b_MF_Spine_03", Z, 3*swing-9*lean)
    r.turn("b_MF_Neck", Z, -6*swing+18*lean)
    r.turn("b_MF_Neck", X, 2.5*breath+3*lean)
    for s, sign in (("L", 1), ("R", -1)):
        thigh, calf, foot = ("b_MF_" + n + "_" + s for n in ("Thigh", "Calf", "Foot"))
        stride, stepup = step(t + (0 if sign == 1 else .5)) if moving else (0, 0)
        anchor = r.reference[foot][0]
        spread = (1.12 if frost else 1.04) * anchor[0]
        pos = (spread, r.reference["b_MF_Pelvis"][0][1]+length_scale*(.234*stride-.065+.055*sign), anchor[2]+length_scale*.126*stepup)
        if frost:
            pos = (spread, -15+36*stride+15*sign, 29.2+16*stepup)
        if elemental:
            mid = "b_MF_Calf_Mid_"+s
            offset = rotate(rotation(X, -9*stride), sub(r.reference[foot][0], r.reference[mid][0]))
            r.solve(thigh, calf, mid, sub(pos, offset), (.1*sign, 1, 0))
            r.point(mid, foot, pos)
        else:
            r.solve(thigh, calf, foot, pos, (.36*sign, 1, 0))
        r.set_rotation(foot, r.reference[foot][1])
        r.turn(foot, X, 9*stepup)
        upper, elbow = "b_MF_UpperArm_"+s, "b_MF_Forearm_"+s
        if elemental:
            r.turn(upper, Y, sign*67)
            r.turn(upper, X, 12)
            r.turn(elbow, X, 32)
        if frost:
            r.turn(upper, Y, sign*19)
            r.turn(upper, X, 13)
            r.turn(elbow, X, 15)
        if lamp and s == "R":
            r.turn(upper, X, 46)
            r.turn(elbow, X, 15)
        r.turn(upper, X, -sign*15*swing+2*breath)
        r.turn(elbow, X, sign*3*swing+3*breath)
        if attack:
            if s == "L":
                r.turn(upper, X, -23*lean+26*lift)
                r.turn(elbow, X, 21*lift)
            elif uid == "MaceGolem":
                r.turn(upper, X, 109*lift+32*lean)
                r.turn(elbow, X, 18*lift-6*lean)
            elif lamp:
                r.turn(upper, X, 23*lift+45*lean)
                r.turn(elbow, X, -4*lift+6*lean)
            else:
                r.turn(upper, X, -23*lift+67*lean)
                r.turn(elbow, X, 31*lift-23*lean)
                r.turn(upper, Z, 10*lift-10*lean)
    # The lantern is part of the skinned body. Its ring swings independently. 등불은 본체에 포함되어 있으며 고리 관절이 따로 흔들립니다.
    if lamp:
        r.set_rotation("b_MF_Lantern_Ring", r.reference["b_MF_Lantern_Ring"][1])
        r.turn("b_MF_Lantern_Ring", X, 3*breath+9*swing+25*lean-12*lift)


# Only matching hierarchies and rest transforms are sampled directly. 계층과 기준 자세가 일치하는 골격에서만 관절 동작을 직접 가져옵니다.
def retarget(r, src, phase, root=None, trim=False):
    frame = sample(src, phase)
    if root:
        pos, q = frame[root]
        frame[root] = (0., 0., pos[2]), q
    if trim:
        key = "b_MF_Pelvis"
        translation, orient = frame[key]
        start, end = sample(src, 0), sample(src, 1)
        drift = sub(end[key][0], start[key][0])
        frame[key] = sub(translation, mul((drift[0], drift[1], 0), phase)), orient
        fade = ease((phase-.82)/.18)
        if fade:
            for name, (pos, rot) in frame.items():
                target, q = start[name]
                frame[name] = blend(pos, target, fade), unit(blend(rot, q if dot(rot, q)>0 else mul(q, -1), fade))
    if r.rest.keys() != frame.keys():
        raise RuntimeError(r.uid)
    return frame


def corrected_legs(r, frames):
    # Fit the actual skinned claw tips to the floor, keeping the original joints intact. 원본 관절 길이를 유지하며 집게 끝을 바닥에 맞춥니다.
    mesh, outcome = u.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(r.mesh, u.DynamicMesh(), u.GeometryScriptCopyMeshFromAssetOptions(), u.GeometryScriptMeshReadLOD())
    if mesh.get_vertex_count() < 1:
        raise RuntimeError(str(outcome))
    bounds = r.mesh.get_bounds()
    target_z = bounds.origin.z - bounds.box_extent.z
    names = list(r.rest)
    if r.uid == "Spiderling":
        grouped = {n:r.parents[n] for n in r.rest if n.endswith("_2")}
    else:
        grouped = {n:r.parents[n] for n in r.rest if n.endswith(("Pincer_Arm_2", "Knee"))}
    tips = {n:[] for n in grouped}
    for i in range(mesh.get_vertex_count()):
        _, weight, valid = mesh.get_largest_vertex_bone_weight(i)
        if not valid or weight.weight <= .8:
            continue
        name = names[weight.bone_index]
        if name in tips:
            point, valid = mesh.get_vertex_position(i)
            if valid:
                p, q = r.reference[name]
                tips[name].append(rotate(inverse(q), sub((point.x, point.y, point.z), p)))
    output = []
    for frame in frames:
        r.set_pose(frame)
        for n, pivot in grouped.items():
            if not tips[n]:
                continue
            pos, q = r.world(n)
            low = min((add(pos, rotate(q, t)) for t in tips[n]), key=lambda a:a[2])
            if low[2] >= target_z:
                continue
            origin = r.pos(pivot)
            arm = sub(low, origin)
            horiz = (arm[0], arm[1], 0)
            dist = length(arm)
            target = min(max((target_z - origin[2])/dist, -1.), 1.)
            degrees = math.degrees(math.asin(target)-math.atan2(arm[2], length(horiz)))
            r.turn(pivot, unit(cross(horiz, Z)), min(degrees, 31))
        output.append(r.pose)
    return output


def frames_for(r, kind):
    uid = r.uid
    strike = r.spec["windup"]
    source = None
    root = None
    trim = False
    if uid == "BroodMatron":
        source = SRC + "Enemy_Great_Spider/Enemy_SpiderGreater_Animation/ExoGame_Greater_Spider_" + dict(Idle="Idle", Walk="Walk_Fwd", Attack="Attack_Melee_C")[kind]
    if uid == "Spiderling":
        source = SRC + "Enemy_Creature_Spider/Enemy_CreatureSpider2_Animation/ExoGame_Spider_" + dict(Idle="Idle", Walk="Walk", Attack="Attack_Melee")[kind]
        if kind == "Attack":
            root = "b_SPR_Root"
    if uid == "ForgeKing" and kind == "Walk":
        source = SRC + "Enemy_Forge_King/Enemy_Forge_King_Animation/ExoGame_ForgeKing_Walk"
        trim = True
    if uid == "IceOracle" and kind == "Attack":
        source = SRC + "Enemy_Frost_Giant/Enemy_Frost_Giant_All_Animation/ExoGame_FrostGiant_Trap_Magic"
    if source:
        src = asset(source)
        steps = round(src.get_play_length()*30)
        if uid == "Spiderling" and kind == "Idle":
            return corrected_legs(r, [retarget(r, src, .5-.5*cos(2*pi*i/36)) for i in range(37)])
        keys = [retarget(r, src, i/steps, root, trim) for i in range(steps+1)]
        if kind == "Walk" and uid in ("Spiderling", "BroodMatron"):
            # Close incomplete source cycles with a short transition in local joint space. 원본 보행 끝을 관절 공간에서 짧게 이어 순환시킵니다.
            end, start = keys[-1], keys[0]
            for i in range(1, 5):
                fade = ease(i/4)
                frame = {}
                for name, (p, q) in end.items():
                    target, orient = start[name]
                    frame[name] = blend(p, target, fade), unit(blend(q, orient if dot(q, orient)>0 else mul(orient, -1), fade))
                keys.append(frame)
        return corrected_legs(r, keys) if uid in ("Spiderling", "BroodMatron") else keys
    if kind == "Idle":
        steps = 90
    elif kind == "Walk":
        steps = 24 if uid.endswith("Wolf") else 42 if uid.startswith("Ice") else 36
    else:
        steps = round(strike*30/.58)
    result = []
    for index in range(steps+1):
        t = index / steps
        r.set_pose(r.stance)
        if uid.endswith("Wolf"):
            wolf(r, t)
        elif uid == "ClotWorm":
            worm(r, t)
        elif uid == "ForgeKing":
            forge(r, t)
        else:
            biped(r, kind, t, strike*30/steps)
        result.append(r.pose)
    return result


def save_sequence(r, path, frames):
    if not path.startswith(ROOT) or A.does_asset_exist(path):
        raise RuntimeError("기존 에셋 보호 " + path)
    folder, name = path.rsplit("/", 1)
    factory = u.AnimSequenceFactory()
    factory.set_editor_property("edit_after_new", False)
    factory.set_editor_property("target_skeleton", r.skeleton)
    factory.set_editor_property("preview_skeletal_mesh", r.mesh)
    seq = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.AnimSequence, factory)
    if not seq or seq.get_editor_property("skeleton") != r.skeleton:
        raise RuntimeError(path)
    A.set_metadata_tag(seq, TAG, VER)
    return write_frames(r, seq, frames)


def write_frames(r, seq, frames, bone_scales=None):
    path = seq.get_path_name()
    ctrl = seq.get_editor_property("controller")
    ctrl.open_bracket("몬스터 관절 동작 굽기", False)
    try:
        ctrl.remove_all_bone_tracks(False)
        ctrl.set_frame_rate(u.FrameRate(numerator=30, denominator=1), False)
        ctrl.set_number_of_frames(u.FrameNumber(value=len(frames)-1), False)
        scales = [u.Vector(1, 1, 1) for _ in frames]
        for name in r.rest:
            points = []
            quats = []
            prior = IDENTITY
            for frame in frames:
                t, q = frame[name]
                if not all(math.isfinite(v) for v in (*t, *q)) or abs(length(q)-1) >= .0001:
                    raise RuntimeError(name)
                if dot(prior, q)<0:
                    q = mul(q, -1)
                prior = q
                points.append(u.Vector(*t))
                quats.append(u.Quat(*q))
            track_scale = bone_scales.get(name, scales) if bone_scales else scales
            if not ctrl.add_bone_curve(name, False) or not ctrl.set_bone_track_keys(name, points, quats, track_scale, False):
                raise RuntimeError(name)
    finally:
        ctrl.close_bracket(False)
    if not math.isclose(seq.get_play_length(), (len(frames)-1)/30, abs_tol=.002):
        raise RuntimeError(path)
    if not A.save_loaded_asset(seq, False):
        raise RuntimeError(path)
    return seq


def todo(spec):
    for kind, path in zip(("Idle", "Walk", "Attack"), spec["locomotion"][:2] + [spec["attack"]]):
        if path.startswith(ROOT):
            yield kind, path


def bake(spec):
    if not any(todo(spec)):
        return
    rig = Rig(spec)
    for kind, path in todo(spec):
        seq = asset(path) if A.does_asset_exist(path) else save_sequence(rig, path, frames_for(rig, kind))
        if A.get_metadata_tag(seq, TAG) != VER or seq.get_editor_property("skeleton") != rig.skeleton:
            raise RuntimeError("애니메이션 소유권 또는 골격 불일치 " + path)
        if u.AnimationLibrary.get_animation_notify_events(seq) or seq.get_play_length() <= (spec["windup"] if kind == "Attack" else 0):
            raise RuntimeError("전투 동작 검증 실패 " + path)


if __name__ == "__main__":
    for item in UNITS:
        bake(item)
