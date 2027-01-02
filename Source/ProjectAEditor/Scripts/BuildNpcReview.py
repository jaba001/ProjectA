import unreal as u

LEVEL = "/Game/User_JeHoon/LEVEL/Development/NpcReview"
FLOOR = "/Game/User_JeHoon/LEVEL/Development/MI_MonsterReviewFloor"
MODE = "/Script/ProjectA.NpcReviewGameMode"
ACTORS = u.get_editor_subsystem(u.EditorActorSubsystem)
LEVELS = u.get_editor_subsystem(u.LevelEditorSubsystem)
V = u.Vector
R = u.Rotator


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def spawn(cls, name, position, rotation=None):
    actor = require(ACTORS.spawn_actor_from_class(cls, position, rotation or R()), name)
    actor.set_actor_label(name)
    actor.set_folder_path("Generated")
    return actor


def surface(name, position, pitch, size):
    actor = spawn(u.StaticMeshActor, name, position, R(pitch=pitch))
    component = actor.static_mesh_component
    component.set_static_mesh(require(u.load_asset("/Engine/BasicShapes/Plane"), name))
    component.set_material(0, require(u.load_asset(FLOOR), FLOOR))
    component.set_collision_profile_name("NoCollision")
    actor.set_actor_scale3d(size)


def light(name, yaw, pitch, intensity, color, shadows=False):
    actor = spawn(u.DirectionalLight, name, V(0, yaw * 3, 450), R(pitch=pitch, yaw=yaw))
    component = actor.light_component
    component.set_mobility(u.ComponentMobility.MOVABLE)
    component.set_intensity(intensity)
    component.set_light_color(u.LinearColor(*color))
    component.set_cast_shadows(shadows)
    component.set_editor_property("forward_shading_priority", 1 if shadows else 0)
    component.set_editor_property("atmosphere_sun_light", False)
    component.set_editor_property("light_source_angle", 7.0)


def stage():
    # Stand transforms are editable. The controller reads their order from left to right.
    # 전시 위치와 방향은 레벨에서 편집하며 컨트롤러가 왼쪽부터 읽는다.
    for index in range(10):
        point = spawn(u.TargetPoint, f"Stand_{index + 1:02d}", V(0, (index - 4.5) * 158, 0), R(yaw=90))
        point.set_editor_property("tags", ["NpcStand"])
    surface("Floor", V(0, 0, -1), 0, V(120, 120, 1))
    surface("Backdrop", V(750, 0, 800), 90, V(17, 100, 1))
    light("Key", 32, -38, 3.3, (1.0, 0.91, 0.82), True)
    light("Fill", -52, -10, 1.7, (0.67, 0.81, 1.0))
    light("Rim", 155, -28, 3.0, (0.65, 0.83, 1.0))
    grade = spawn(u.PostProcessVolume, "Exposure", V(0, 0, 400))
    grade.set_editor_property("unbound", True)
    settings = grade.get_editor_property("settings")
    overrides = {"auto_exposure_method": u.AutoExposureMethod.AEM_MANUAL, "auto_exposure_apply_physical_camera_exposure": False,
                 "auto_exposure_bias": 0.3, "motion_blur_amount": 0.0, "vignette_intensity": 0.32, "bloom_intensity": 0.1}
    for key, value in overrides.items():
        settings.set_editor_property("override_" + key, True)
        settings.set_editor_property(key, value)
    grade.set_editor_property("settings", settings)
    camera = spawn(u.CameraActor, "ReviewCamera", V(-3000, 0, 375), R(pitch=-5))
    camera.set_editor_property("tags", ["NpcCamera"])
    camera.camera_component.set_editor_property("constrain_aspect_ratio", False)
    camera.camera_component.set_field_of_view(32)
    spawn(u.PlayerStart, "PlayerStart", V(-850, 0, 120))


def main():
    _, switches, _ = u.SystemLibrary.parse_command_line(u.SystemLibrary.get_command_line())
    exists = u.EditorAssetLibrary.does_asset_exist(LEVEL)
    require(not u.EditorLoadingAndSavingUtils.get_dirty_map_packages(), "저장하지 않은 레벨을 먼저 확인하세요.")
    require(LEVELS.load_level(LEVEL) if exists else LEVELS.new_level(LEVEL), LEVEL)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    settings = world.get_world_settings()
    mode = require(u.load_class(None, MODE), MODE)
    write = not exists or "NpcReviewOverwrite" in switches
    if write:
        old = [actor for actor in ACTORS.get_all_level_actors() if str(actor.get_folder_path()).split("/")[0] == "Generated"]
        if old:
            require(ACTORS.destroy_actors(old), "이전 검수 무대를 교체할 수 없습니다.")
        stage()
        settings.set_editor_property("default_game_mode", mode)
    actors = ACTORS.get_all_level_actors()
    points = [a for a in actors if isinstance(a, u.TargetPoint) and a.actor_has_tag("NpcStand")]
    cameras = [a for a in actors if isinstance(a, u.CameraActor) and a.actor_has_tag("NpcCamera")]
    require(len(points) >= 10 and len(cameras) == 1, "전시 위치 또는 카메라 누락")
    require(settings.get_editor_property("default_game_mode") == mode, "검수 게임 모드 누락")
    if write:
        require(LEVELS.save_current_level(), "주민 검수 레벨 저장 실패")
    u.log(f"NPC_REVIEW 전시 위치 {len(points)}개, 카메라 {len(cameras)}개, {mode.get_name()}")


if __name__ == "__main__":
    main()
