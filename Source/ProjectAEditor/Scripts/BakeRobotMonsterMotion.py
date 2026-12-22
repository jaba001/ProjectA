from pathlib import Path
from math import cos, dist, pi, sin
import sys
import unreal as u

previous = sys.dont_write_bytecode
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(u.Paths.project_dir()).resolve() / "Source/ProjectAEditor/Scripts"))
from BakeAdversaryMotion import A, EXT, IDENTITY, X, Y, Z, ZERO, Rig, add, asset, chord, dot, extract, inverse, mul, qmul, rotate, rotation, sub, unit
sys.path.pop(0)
sys.dont_write_bytecode = previous


TAG = "ProjectA.MonsterMotion"
ALLOY = "AlloyHunter"
RIVET = "RivetBot"
BODY = {ALLOY: "/Game/Robot3/Mesh_UE5/Full/SKM_Robot3_Full", RIVET: "/Game/RadicalMike/Mesh/SKM_MegaMikeZ"}
SOURCE = {ALLOY: "/Game/Robot3/Demo/Animations/Anim_MM_", RIVET: "/Game/RadicalMike/Animations/Anim_ZMIKE_"}
MOTIONS = {ALLOY: {"Idle": "Idle", "Walk": "Walk_InPlace", "Run": "Run_Fwd", "Attack": "Idle"}, RIVET: {"Walk": "Walk", "Run": "RunChase", "Attack": "FireR"}}


class RobotRig(Rig):
    def __init__(self, uid):
        self.uid = uid
        self.mesh = asset(BODY[uid])
        self.skeleton = self.mesh.get_editor_property("skeleton")
        # The shared skeleton also contains corrective bones absent from Robot 3. 공유 골격에만 존재하는 보정 본은 제외합니다.
        self.parents = {str(b.name): str(b.parent_name) or "None" for b in u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem).list_bones(self.mesh)}
        pose = extract(self.skeleton.get_reference_pose())
        self.rest = {n: pose[n] for n in self.parents}


def tracks(sequence, i, count):
    pose = EXT.get_anim_pose_at_time(sequence, sequence.get_play_length()*i/count, u.AnimPoseEvaluationOptions())
    if not EXT.is_valid(pose):
        raise RuntimeError(sequence.get_path_name())
    result = {}
    for n in EXT.get_bone_names(pose):
        t = EXT.get_bone_pose(pose, n)
        result[str(n)] = [tuple(round(getattr(v, a), 7) for a in axes) for v, axes in ((t.translation, "xyz"), (t.rotation, "xyzw"), (t.scale3d, "xyz"))]
    return result


def clip(rig, name, limit=None):
    seq = asset(SOURCE[rig.uid] + name)
    if seq.get_editor_property("skeleton") != rig.skeleton:
        raise RuntimeError(seq.get_path_name())
    steps = round(seq.get_play_length()*30)
    return [tracks(seq, i, steps) for i in range(min(limit or steps+1, steps+1))]


def place(rig, name, position, orient):
    parent = rig.parents[name]
    inv = inverse(rig.orientation(parent))
    rig.pose[name] = rotate(inv, sub(position, rig.pos(parent))), unit(qmul(inv, orient))
    rig.cache = {"None": (ZERO, IDENTITY)}


def rifle(rig, name, t):
    aim = chord(t, (0, 0), (.18, .22), (.36, 1), (.61, 1), (1, 0)) if name == "Attack" else 0
    kick = chord(t, (0, 0), (16/36, 0), (18/36, 1), (22/36, -.16), (26/36, 0)) if name == "Attack" else 0
    pitch = -17 + 16*aim + 6.5*kick
    yaw = -27 + 20*aim
    if name == "Walk":
        pitch += 1.8*sin(8*pi*t)
        yaw += 2.8*sin(4*pi*t)
    elif name == "Run":
        pitch += -12 + 4.2*sin(12*pi*t)
        yaw += -4 + 4*sin(6*pi*t)
    elif name == "Idle":
        pitch += 1.3*sin(4*pi*t)
    rig.turn("spine_04", X, -3.8*aim + 2.8*kick)
    rig.turn("neck_01", X, -5*aim)
    rig.turn("head", Y, -6*aim)
    axis = qmul(rotation(Z, yaw), rotation(X, pitch))
    # Anchor the stock at the shoulder and solve both arms in weapon space. 개머리판을 어깨에 맞추고 총을 기준으로 두 팔을 풉니다.
    anchor = add(rig.pos("upperarm_r"), (3+3*aim, 3-2*kick, -7+10*aim))
    origin = sub(anchor, rotate(axis, (0, -27, 3.4)))
    right = ("r", (-3.2, -11, -4), rotation(Z, -90), (-1, -.3, -1))
    left = ("l", (7.2, 11.2 if name == "Run" else 16.8, -4.3), qmul(rotation(Y, 180), rotation(X, 90)), (1, -.1, -1))
    for side, pivot, orient, pole in (right, left):
        hand = "hand_" + side
        goal = add(origin, rotate(axis, pivot))
        rig.solve("upperarm_" + side, "lowerarm_" + side, hand, goal, pole)
        rig.set_rotation(hand, qmul(axis, orient))
        if dist(rig.pos(hand), goal) > .1:
            raise RuntimeError("소총 손잡이 위치 오류 " + hand)
        for finger in ("index", "middle", "ring", "pinky"):
            for num, angle in enumerate((15, 26, 18), 1):
                if side == "r" and finger == "index":
                    angle = 2 + 4*aim
                rig.turn(finger + "_0" + str(num) + "_" + side, rotate(axis, Z if side == "r" else Y), -angle if side == "r" else angle)
    place(rig, "ik_hand_gun", origin, axis)
    for side in ("l", "r"):
        place(rig, "ik_hand_" + side, rig.pos("hand_" + side), rig.orientation("hand_" + side))


def upper_body(rig, bone):
    while bone not in ("None", "spine_01"):
        bone = rig.parents[bone]
    return bone == "spine_01"


def frames_for(rig, name, source):
    shooting = name == "Attack"
    base = clip(rig, source, 37 if shooting and rig.uid == ALLOY else None)
    if rig.uid == RIVET:
        hold = clip(rig, "BusterIdle_R")
        upper = [n for n in rig.rest if upper_body(rig, n)]
        if shooting:
            base = hold[-13:-1] + base
    frames = []
    for i, frame in enumerate(base):
        t = i / (len(base)-1)
        # Keep the arm cannon deployed while the feet follow the original gait. 보행 중 팔포가 축소되지 않도록 장착 상태의 상체를 사용합니다.
        if rig.uid == RIVET and not shooting:
            stance = hold[round(t*(len(hold)-1))]
            frame.update({n: stance[n] for n in upper})
        rig.set_pose({n: (p, unit(q)) for n, (p, q, _) in frame.items() if n in rig.rest})
        rig.pose["root"] = rig.rest["root"]
        if rig.uid == ALLOY:
            rifle(rig, name, t)
        elif not shooting:
            rig.turn("upperarm_r", X, -9 + 4*sin(4*pi*t))
            rig.turn("lowerarm_r", X, 4 + 2*cos(4*pi*t))
        elif i < 12:
            windup = sin(pi*i/12)**2
            rig.turn("upperarm_r", X, -12*windup)
            rig.turn("spine_03", Z, 6*windup)
            rig.turn("head_01", Z, -4*windup)
        frames.append({n: (p, q, frame[n][2] if rig.uid == RIVET else (1, 1, 1)) for n, (p, q) in rig.pose.items()})
    return frames


def create_sequence(rig, path, frames):
    if A.does_asset_exist(path) or not path.startswith("/Game/User_JeHoon/Assets/"):
        raise RuntimeError("기존 에셋 보호 " + path)
    folder, name = path.rsplit("/", 1)
    factory = u.AnimSequenceFactory()
    factory.set_editor_property("edit_after_new", False)
    factory.set_editor_property("target_skeleton", rig.skeleton)
    factory.set_editor_property("preview_skeletal_mesh", rig.mesh)
    seq = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.AnimSequence, factory)
    if not seq:
        raise RuntimeError(path)
    A.set_metadata_tag(seq, TAG, rig.uid + ".v1")
    ctrl = seq.get_editor_property("controller")
    ctrl.open_bracket("로봇 무장 동작 굽기", False)
    try:
        ctrl.remove_all_bone_tracks(False)
        ctrl.set_frame_rate(u.FrameRate(numerator=30, denominator=1), False)
        ctrl.set_number_of_frames(u.FrameNumber(value=len(frames)-1), False)
        for bone in rig.rest:
            points, quats, scales = [], [], []
            prior = IDENTITY
            for frame in frames:
                p, q, scale = frame[bone]
                prior = q if dot(prior, q) >= 0 else mul(q, -1)
                points.append(u.Vector(*p))
                quats.append(u.Quat(*prior))
                scales.append(u.Vector(*scale))
            if not ctrl.add_bone_curve(bone, False) or not ctrl.set_bone_track_keys(bone, points, quats, scales, False):
                raise RuntimeError(bone)
    finally:
        ctrl.close_bracket(False)
    if not A.save_loaded_asset(seq, False):
        raise RuntimeError(path)
    return seq


def verify(seq, rig, frames):
    path = seq.get_path_name()
    if A.get_metadata_tag(seq, TAG) != rig.uid + ".v1" or seq.get_editor_property("skeleton") != rig.skeleton:
        raise RuntimeError("소유권 또는 골격 불일치 " + path)
    if abs(seq.get_play_length() - (len(frames)-1)/30) > .001 or u.AnimationLibrary.get_animation_notify_events(seq):
        raise RuntimeError("길이 또는 알림 불일치 " + path)
    for i, expected in enumerate(frames):
        actual = tracks(seq, i, len(frames)-1)
        for bone, (p, q, s) in expected.items():
            pos, rot, scale = actual[bone]
            if dist(p, pos) > .01 or dist(s, scale) > .001 or abs(dot(q, rot)) < .99999:
                raise RuntimeError(f"동작 불일치 {path} {i} {bone}")


def bake(uid, create_missing=False):
    rig = RobotRig(uid)
    folder = SOURCE[uid].rsplit("/", 1)[0].replace("/Game/", "/Game/User_JeHoon/Assets/")
    paths = []
    for name, source in MOTIONS[uid].items():
        path = folder + "/AS_" + uid + "_" + name
        frames = frames_for(rig, name, source)
        seq = create_sequence(rig, path, frames) if create_missing and not A.does_asset_exist(path) else asset(path)
        verify(seq, rig, frames)
        paths.append(path)
    return paths


if __name__ == "__main__":
    # Validate by default. Only the explicit switch creates missing assets. 기본은 검증이며 명시한 경우에만 없는 동작을 굽습니다.
    create = "-RobotBakeMissing" in u.SystemLibrary.get_command_line().split()
    for robot in MOTIONS:
        u.log("ROBOT_MOTION_VERIFIED " + str(bake(robot, create)))
