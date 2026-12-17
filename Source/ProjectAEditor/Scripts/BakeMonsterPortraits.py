import csv
import json
import math
from pathlib import Path

import unreal


# Bake one portrait texture per monster of DataCatalogs/MONSTER_STATS.csv by rendering its unit Blueprint on an empty stage.
# Existing portraits are kept (designer edits survive) unless -MonsterPortraitOverwrite is given; runtime only loads them by monster ID.
# Rendering needs a full editor that keeps ticking while shaders compile: UnrealEditor.exe <uproject> "-ExecCmds=py <this>" -RenderOffscreen -MonsterPortraitQuit
# DataCatalogs/MONSTER_STATS.csv의 몬스터마다 빈 무대에서 유닛 Blueprint를 렌더링해 초상화 텍스처를 하나씩 굽습니다.
# 기존 초상화는 유지하며(디자이너 수정 보존) -MonsterPortraitOverwrite일 때만 다시 굽고 런타임은 몬스터 ID로 불러오기만 합니다.
# 렌더링에는 셰이더 컴파일 동안 계속 진행하는 전체 에디터가 필요합니다: UnrealEditor.exe <uproject> "-ExecCmds=py <this>" -RenderOffscreen -MonsterPortraitQuit
ROOT = Path(unreal.Paths.project_dir()).resolve()
PORTRAIT_DIR = "/Game/User_JeHoon/UI/MonsterPortraits"
SPECS = json.loads(Path(__file__).with_name("MonsterContentSpecs.json").read_text(encoding="utf-8-sig"))["units"]
COMMAND_LINE = unreal.SystemLibrary.get_command_line()
OVERWRITE = "-MonsterPortraitOverwrite" in COMMAND_LINE
ONLY = next((token.split("=", 1)[1].split(",") for token in COMMAND_LINE.split() if token.startswith("-MonsterPortraitOnly=")), None)
ASSETS = unreal.EditorAssetLibrary
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
SIZE = 256
FOV = 30.0
# A three-quarter view from slightly above reads better than a flat front view.
# 정면보다 살짝 위에서 비스듬히 본 시점이 더 잘 읽힙니다.
VIEW_YAW = 30.0
VIEW_PITCH = 12.0
BACKGROUND = unreal.LinearColor(0.06, 0.05, 0.05, 1.0)
WAIT_SECONDS = 45.0


def vec(x, y, z):
    return unreal.Vector(x, y, z)


def read_monsters():
    with open(ROOT / "DataCatalogs" / "MONSTER_STATS.csv", encoding="utf-8-sig", newline="") as handle:
        rows = list(csv.reader(handle))
    return [(row[0], row[2]) for row in rows[1:] if len(row) > 2 and row[0]]


def find_idle(mesh):
    # Use the exact authored idle including hovering and coiled poses before looking for a skeleton-wide fallback.
    # 공중 대기와 몸을 감은 자세를 포함해 제작 명세의 대기 모션을 우선하며 없을 때만 골격에서 찾습니다.
    for spec in SPECS:
        if spec["mesh"] == mesh.get_path_name().split(".")[0]:
            return spec["locomotion"][0]
    # Use an authored idle of the same skeleton, preferring the creature's own folder over shared poses such as swimming.
    # 같은 스켈레톤의 제작된 대기 애니메이션을 쓰며 수영 같은 공용 포즈보다 생물 자신의 폴더를 우선합니다.
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    skeleton = mesh.get_editor_property("skeleton")
    skeleton_name = skeleton.get_name()
    creature = mesh.get_path_name().split("/")[-3].lower()
    best = None
    for data in registry.get_assets_by_class(unreal.TopLevelAssetPath("/Script/Engine", "AnimSequence")):
        name = str(data.asset_name).lower()
        if "idle" not in name or any(word in name for word in ("swim", "fly", "sit", "sleep")):
            continue
        tag = str(data.get_tag_value("Skeleton") or "")
        if "/" + skeleton_name + "." not in tag:
            continue
        package = str(data.package_name).lower()
        score = (0 if "/" + creature + "/" in package else 1, 0 if "combat" in name or "battle" in name else 1, len(name))
        if best is None or score < best[0]:
            best = (score, str(data.package_name) + "." + str(data.asset_name))
    return best[1] if best else None


def build_stage():
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    for command in ("Editor.AsyncTextureCompilation 0", "r.TextureStreaming 0"):
        unreal.SystemLibrary.execute_console_command(None, command)
    key = ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 500), unreal.Rotator(0.0, -40.0, -130.0))
    key.light_component.set_intensity(12.0)
    fill = ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 500), unreal.Rotator(0.0, -15.0, 160.0))
    fill.light_component.set_intensity(6.0)
    fill.light_component.set_cast_shadows(False)
    rim = ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 500), unreal.Rotator(0.0, -20.0, 30.0))
    rim.light_component.set_intensity(6.0)
    rim.light_component.set_cast_shadows(False)


def frame(component, mesh, monster_id):
    bounds = mesh.get_bounds()
    transform = component.get_world_transform()
    center = transform.transform_location(bounds.origin)
    scale = transform.scale3d
    extent = bounds.box_extent
    height = extent.z * abs(scale.z)
    width = max(extent.x * abs(scale.x), extent.y * abs(scale.y))
    half = max(height, width * 0.8) * 1.05
    yaw = math.radians(VIEW_YAW)
    pitch = math.radians(VIEW_PITCH)
    # A coiled or flying creature has a different silhouette than its reference pose. Frame it in camera space.
    # 몸을 감거나 날고 있는 몬스터는 기준 자세와 윤곽이 달라 카메라 기준으로 구도를 조정합니다.
    crop = next((spec.get("portrait", {}) for spec in SPECS if spec["id"] == monster_id), {})
    right = (0.5 - crop.get("center_x", 0.5)) * 2.0 * half
    up = (0.5 - crop.get("center_y", 0.5)) * 2.0 * half
    center = vec(center.x - math.sin(yaw) * right - math.sin(pitch) * math.cos(yaw) * up,
                 center.y + math.cos(yaw) * right - math.sin(pitch) * math.sin(yaw) * up,
                 center.z + math.cos(pitch) * up)
    distance = half / (crop.get("zoom", 1.0) * math.tan(math.radians(FOV / 2.0)))
    eye = vec(center.x + math.cos(yaw) * math.cos(pitch) * distance, center.y + math.sin(yaw) * math.cos(pitch) * distance, center.z + math.sin(pitch) * distance)
    rotation = unreal.MathLibrary.find_look_at_rotation(eye, center)
    return eye, rotation


def capture(actor, eye, rotation, png):
    world = unreal.EditorLevelLibrary.get_editor_world()
    target = unreal.RenderingLibrary.create_render_target2d(world, SIZE, SIZE, unreal.TextureRenderTargetFormat.RTF_RGBA8, BACKGROUND)
    camera = ACTORS.spawn_actor_from_class(unreal.SceneCapture2D, eye, rotation)
    component = camera.get_editor_property("capture_component2d")
    component.set_editor_property("texture_target", target)
    component.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    component.set_editor_property("fov_angle", FOV)
    component.set_editor_property("primitive_render_mode", unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
    component.show_only_actor_components(actor, True)
    settings = component.get_editor_property("post_process_settings")
    settings.set_editor_property("override_auto_exposure_method", True)
    settings.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    settings.set_editor_property("override_auto_exposure_bias", True)
    settings.set_editor_property("auto_exposure_bias", 10.0)
    component.set_editor_property("post_process_settings", settings)
    component.set_editor_property("post_process_blend_weight", 1.0)
    component.capture_scene()
    png.parent.mkdir(parents=True, exist_ok=True)
    unreal.RenderingLibrary.export_render_target(world, target, str(png.parent), png.name)
    ACTORS.destroy_actor(camera)


def import_texture(png, name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(png))
    task.set_editor_property("destination_path", PORTRAIT_DIR)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(PORTRAIT_DIR + "/" + name)
    if not texture:
        raise RuntimeError("Could not import " + str(png))
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("never_stream", True)
    if not ASSETS.save_loaded_asset(texture):
        raise RuntimeError("Could not save " + name)


def place(index, monster_id, class_path, report):
    # Each monster stands apart on the stage; the capture shows only its own actor.
    # 몬스터마다 무대에 떨어져 서며 캡처는 자기 액터만 보입니다.
    name = "T_MonsterPortrait_" + monster_id
    if ASSETS.does_asset_exist(PORTRAIT_DIR + "/" + name) and not OVERWRITE:
        report[monster_id] = {"result": "kept existing"}
        return None
    unit_class = unreal.load_class(None, class_path)
    if not unit_class:
        report[monster_id] = {"result": "missing class " + class_path}
        return None
    actor = ACTORS.spawn_actor_from_class(unit_class, vec(0, index * 3000.0, 0), unreal.Rotator(0, 0, 0))
    component = actor.get_component_by_class(unreal.SkeletalMeshComponent)
    mesh = component.get_editor_property("skeletal_mesh_asset") if component else None
    if not mesh:
        ACTORS.destroy_actor(actor)
        report[monster_id] = {"result": "no skeletal mesh"}
        return None
    idle = find_idle(mesh)
    if idle:
        component.override_animation_data(unreal.load_asset(idle), True, False, 0.3, 0.0)
    report[monster_id] = {"result": "baked", "idle": idle}
    return monster_id, name, actor, component, mesh


def finish(pending, report):
    for monster_id, name, actor, component, mesh in pending:
        eye, rotation = frame(component, mesh, monster_id)
        png = ROOT / "Saved/Automation/MonsterPortraits" / (monster_id + ".png")
        capture(actor, eye, rotation, png)
        ACTORS.destroy_actor(actor)
        import_texture(png, name)
        report[monster_id]["capture"] = str(png)
    path = ROOT / "Saved/Automation/MonsterPortraits.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("MONSTER_PORTRAITS_DONE " + str(path))
    if "-MonsterPortraitQuit" in COMMAND_LINE:
        unreal.SystemLibrary.quit_editor()


def main():
    build_stage()
    report = {}
    pending = []
    for monster_id, class_path in read_monsters():
        if ONLY and monster_id not in ONLY:
            continue
        placed = place(len(pending), monster_id, class_path, report)
        if placed:
            pending.append(placed)
    # Let the editor tick until material shaders finish compiling, otherwise fresh meshes render with placeholder materials.
    # 머티리얼 셰이더 컴파일이 끝날 때까지 에디터를 진행시키며 그러지 않으면 새 메시가 임시 머티리얼로 렌더링됩니다.
    state = {"elapsed": 0.0, "handle": None}

    def tick(delta):
        state["elapsed"] += delta
        if state["elapsed"] < WAIT_SECONDS:
            return
        unreal.unregister_slate_post_tick_callback(state["handle"])
        finish(pending, report)

    state["handle"] = unreal.register_slate_post_tick_callback(tick)


if __name__ == "__main__":
    main()
