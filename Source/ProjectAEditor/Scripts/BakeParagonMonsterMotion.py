import math
import unreal


MINIONS = "/Game/ParagonMinions/Characters/"
LANE = MINIONS + "Minions/Down_Minions/"
HELIX = MINIONS + "Minions/Prime_Helix/"
BLUE = MINIONS + "Buff/Buff_Blue/"
RAMPAGE = "/Game/ParagonRampage/Characters/Heroes/Rampage/"
HOWITZER = "/Game/ParagonHowitzer/Characters/Heroes/Howitzer/"
TARGET = "/Game/User_JeHoon/Assets/ParagonMinions/Characters/"
TAG = "ProjectA.MonsterMotion"
POSE = unreal.AnimPoseExtensions
ASSETS = unreal.EditorAssetLibrary
WORLD = unreal.AnimPoseSpaces.WORLD
MUL = unreal.MathLibrary.multiply_quat_quat
SLERP = unreal.MathLibrary.quat_slerp
MOTIONS = {
    "CannonPilot": (HOWITZER + "Meshes/Howitzer_GDC", HOWITZER + "Animations/Primary_Fire", "/Game/User_JeHoon/Assets/ParagonHowitzer/Characters/Heroes/Howitzer/Animations/AS_CannonPilot_Fire"),
    "DuskSiege": (MINIONS + "Minions/Dusk_Minions/Meshes/Minion_Lane_Siege_Dusk", LANE + "Animations/Siege/Fire_A", TARGET + "Minions/Down_Minions/Animations/Siege/AS_DuskSiege_Fire"),
    "IvoryGuard": (MINIONS + "Buff/Buff_White/Meshes/Buff_White", MINIONS + "Buff/Buff_White/Animations/Melee_Attack_01_A", TARGET + "Buff/Buff_White/Animations/AS_IvoryGuard_Slash"),
    "SkySpark": (BLUE + "Meshes/Buff_Blue", BLUE + "Animations/Fire_A", TARGET + "Buff/Buff_Blue/Animations/AS_SkySpark_Fire"),
    "RiftWarden": (HELIX + "Meshes/Prime_Helix", RAMPAGE + "Animations/Run_Fwd", TARGET + "Minions/Prime_Helix/Animations/AS_RiftWarden_Stride"),
}


def asset(path):
    obj = unreal.load_asset(path)
    if not obj:
        raise RuntimeError(path)
    return obj


def sample(sequence, fraction):
    opts = unreal.AnimPoseEvaluationOptions()
    opts.set_editor_property("retrieve_additive_as_full_pose", True)
    pose = POSE.get_anim_pose_at_time(sequence, fraction * sequence.get_play_length(), opts)
    if not POSE.is_valid(pose):
        raise RuntimeError(sequence.get_path_name())
    return pose


def tracks(pose):
    return {str(name): POSE.get_bone_pose(pose, name) for name in POSE.get_bone_names(pose)}


def world_rotation(pose, bone):
    return POSE.get_bone_pose(pose, bone, WORLD).rotation


def stride_frames(mesh, source):
    # Apply the donor's component-space rotations to the giant's bind pose while retaining its own body proportions.
    # 원본 달리기의 컴포넌트 공간 회전을 거인의 기준 자세에 적용해 팔과 다리 길이를 유지합니다.
    source_ref = source.get_editor_property("skeleton").get_reference_pose()
    target_ref = mesh.get_editor_property("skeleton").get_reference_pose()
    idle = sample(asset(HELIX + "Animations/Idle"), 0)
    body = tracks(target_ref)
    parents = {n: str(mesh.get_bone_parent(n)) for n in body}
    driven = {"pelvis": 0.65, "spine_01": 0.75, "spine_02": 0.75, "spine_03": 0.75, "neck_01": 0.6, "head": 0.55}
    for name in ("l", "r"):
        for bone, amount in [("thigh", 0.9), ("calf", 0.9), ("foot", 0.8), ("upperarm", 0.66), ("lowerarm", 0.66), ("hand", 0.66)]:
            driven[bone + "_" + name] = amount
    source_bind = {n: world_rotation(source_ref, n).inversed() for n in driven}
    target_bind = {n: world_rotation(target_ref, n) for n in driven}
    stance = {n: world_rotation(idle, n) for n in driven}
    frames = []
    for i in range(31):
        donor = sample(source, (i % 30) / 30)
        frame = tracks(idle)
        rotations = {}
        locations = {}
        for name in body:
            parent = parents[name]
            local = frame[name]
            parent_rot = rotations.get(parent, unreal.Quat(0, 0, 0, 1))
            if name in driven:
                correction = MUL(world_rotation(donor, name), source_bind[name])
                desired = SLERP(stance[name], MUL(correction, target_bind[name]), driven[name])
                local.rotation = MUL(parent_rot.inversed(), desired).normalized()
            if name == "pelvis":
                move = POSE.get_bone_pose(donor, name, WORLD).translation
                local.translation = unreal.Vector((move.x - 2) * 1.7, -54 + (move.y + 10) * 1.6, 160)
            rotations[name] = MUL(parent_rot, local.rotation).normalized()
            locations[name] = locations.get(parent, unreal.Vector()) + parent_rot.rotate_vector(local.translation)
        # Ground the planted foot and transfer the airborne part of the running stride.
        # 지지발을 바닥에 맞추고 원본의 양발이 공중에 뜨는 구간도 반영합니다.
        donor_low = min(POSE.get_bone_pose(donor, n, WORLD).translation.z for n in ("foot_l", "foot_r"))
        current_low = min(locations["foot_l"].z, locations["foot_r"].z)
        lift = 45.66 + max(0.0, donor_low - 16.0) * 1.4 - current_low
        frame["pelvis"].translation = frame["pelvis"].translation + unreal.Vector(0, 0, lift)
        frames.append(frame)
    return frames


def save_sequence(mesh, path, frames, label):
    folder, name = path.rsplit("/", 1)
    factory = unreal.AnimSequenceFactory()
    factory.set_editor_property("edit_after_new", False)
    factory.set_editor_property("target_skeleton", mesh.get_editor_property("skeleton"))
    factory.set_editor_property("preview_skeletal_mesh", mesh)
    seq = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.AnimSequence, factory)
    if not seq:
        raise RuntimeError(path)
    controller = seq.get_editor_property("controller")
    controller.open_bracket("몬스터 전투 동작 굽기", False)
    try:
        controller.remove_all_bone_tracks(False)
        controller.set_frame_rate(unreal.FrameRate(numerator=30, denominator=1), False)
        controller.set_number_of_frames(unreal.FrameNumber(value=len(frames) - 1), False)
        for bone in frames[0]:
            keys = [frame[bone] for frame in frames]
            if not controller.add_bone_curve(bone, False):
                raise RuntimeError(bone)
            if not controller.set_bone_track_keys(bone, [k.translation for k in keys], [k.rotation for k in keys], [k.scale3d for k in keys], False):
                raise RuntimeError(bone)
    finally:
        controller.close_bracket(False)
    ASSETS.set_metadata_tag(seq, TAG, label)
    if not ASSETS.save_loaded_asset(seq, False):
        raise RuntimeError(path)
    return seq


def bake(unit):
    mesh_path, source_path, destination = MOTIONS[unit]
    mesh, source = asset(mesh_path), asset(source_path)
    label = unit + ".v1"
    if ASSETS.does_asset_exist(destination):
        output = asset(destination)
        if ASSETS.get_metadata_tag(output, TAG) != label:
            raise RuntimeError("기존 수동 작업 보존 " + destination)
    else:
        if unit == "RiftWarden":
            frames = stride_frames(mesh, source)
        else:
            # Resolve additive firing poses and normalize the guard's accelerated strike for full-body montages.
            # 가산 발사 동작은 기준 자세와 합치고 파수병의 가속된 공격은 전신 몽타주에 맞게 균일한 속도로 굽습니다.
            if mesh.get_editor_property("skeleton") != source.get_editor_property("skeleton"):
                raise RuntimeError(source_path)
            count = round(source.get_play_length() * 30)
            frames = [tracks(sample(source, i / count)) for i in range(count + 1)]
        output = save_sequence(mesh, destination, frames, label)
    if output.get_editor_property("skeleton") != mesh.get_editor_property("skeleton") or unreal.AnimationLibrary.get_animation_notify_events(output):
        raise RuntimeError(destination)
    if output.get_editor_property("additive_anim_type") != unreal.AdditiveAnimationType.AAT_NONE or not math.isclose(output.get_editor_property("rate_scale"), 1.0):
        raise RuntimeError("전신 몽타주 재생 방식 불일치 " + destination)
    if not math.isclose(output.get_play_length(), 1.0 if unit == "RiftWarden" else source.get_play_length(), abs_tol=0.001):
        raise RuntimeError(destination)
    return destination


if __name__ == "__main__":
    for selected in MOTIONS:
        bake(selected)
