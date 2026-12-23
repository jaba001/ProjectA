import csv
import json
import math
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import UiTextureBake as bake

# Bake one portrait texture per monster of DataCatalogs/MONSTER_STATS.csv by rendering its unit Blueprint on an empty stage.
# Existing portraits are kept (designer edits survive) unless -MonsterPortraitOverwrite is given; runtime only loads them by monster ID.
# Rendering needs a full editor that keeps ticking while shaders compile: UnrealEditor.exe <uproject> "-ExecCmds=py <this>" -RenderOffscreen -MonsterPortraitQuit
# DataCatalogs/MONSTER_STATS.csv의 몬스터마다 빈 무대에서 유닛 Blueprint를 렌더링해 초상화 텍스처를 하나씩 굽습니다.
# 기존 초상화는 유지하며(디자이너 수정 보존) -MonsterPortraitOverwrite일 때만 다시 굽고 런타임은 몬스터 ID로 불러오기만 합니다.
# 렌더링에는 셰이더 컴파일 동안 계속 진행하는 전체 에디터가 필요합니다: UnrealEditor.exe <uproject> "-ExecCmds=py <this>" -RenderOffscreen -MonsterPortraitQuit
ROOT = Path(unreal.Paths.project_dir()).resolve()
PORTRAIT_DIR = "/Game/User_JeHoon/UI/MonsterPortraits"
SPECS = json.loads(Path(__file__).with_name("MonsterContentSpecs.json").read_text(encoding="utf-8-sig"))["units"]
_, SWITCHES, OPTIONS = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
OVERWRITE = "MonsterPortraitOverwrite" in SWITCHES
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
SIZE = 256
# Render larger and halve down to SIZE because a scene capture has no temporal anti-aliasing.
# 장면 캡처에는 시간축 안티앨리어싱이 없어 크게 찍은 뒤 SIZE까지 절반씩 줄입니다.
CAPTURE_SIZE = 1024
FOV = 30.0
# A three-quarter view from slightly above reads better than a flat front view.
# 정면보다 살짝 위에서 비스듬히 본 시점이 더 잘 읽힙니다.
VIEW_YAW = 30.0
VIEW_PITCH = 12.0
BACKGROUND = unreal.LinearColor(0.06, 0.05, 0.05, 1.0)
# Capture in batches so full-resolution textures of every monster never sit in memory together.
# 모든 몬스터의 최고 해상도 텍스처가 한꺼번에 메모리에 올라가지 않게 나눠 찍습니다.
BATCH_SIZE = 40
WAIT_SECONDS = 25.0


def vec(x, y, z):
    return unreal.Vector(x, y, z)


def read_monsters():
    with open(ROOT / "DataCatalogs" / "MONSTER_STATS.csv", encoding="utf-8-sig", newline="") as handle:
        rows = list(csv.reader(handle))
    if any(row and (len(row) < 3 or not row[2]) for row in rows[1:]):
        raise ValueError("몬스터 카탈로그의 유닛 경로를 확인하세요.")
    return [(row[0], row[2]) for row in rows[1:] if row]


def find_idle(mesh, monster_id):
    # Use the exact authored idle including hovering and coiled poses before looking for a skeleton-wide fallback.
    # 공중 대기와 몸을 감은 자세를 포함해 제작 명세의 대기 모션을 우선하며 없을 때만 골격에서 찾습니다.
    for spec in SPECS:
        if spec["id"] == monster_id and spec["mesh"] == mesh.get_path_name().split(".")[0]:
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
    if not unreal.EditorLoadingAndSavingUtils.new_blank_map(False):
        raise RuntimeError("초상화 촬영용 레벨을 열지 못했습니다.")
    # Keep streaming on: turning it off mid-session also drops the full-mip requests of load_full_textures.
    # 실행 중에 스트리밍을 끄면 load_full_textures의 최고 밉 요청도 처리되지 않아 켜 둡니다.
    unreal.SystemLibrary.execute_console_command(None, "Editor.AsyncTextureCompilation 0")
    key = ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 500), unreal.Rotator(0.0, -40.0, -130.0))
    key.light_component.set_intensity(12.0)
    fill = ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 500), unreal.Rotator(0.0, -15.0, 160.0))
    fill.light_component.set_intensity(6.0)
    fill.light_component.set_cast_shadows(False)
    rim = ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 500), unreal.Rotator(0.0, -20.0, 30.0))
    rim.light_component.set_intensity(6.0)
    rim.light_component.set_cast_shadows(False)


def load_full_textures(component):
    # Without this the capture can use low mips and blur the portrait. The request outlasts the batch wait.
    # 이 요청이 없으면 낮은 밉으로 찍혀 초상화가 뭉개질 수 있으며 유지 시간은 묶음 대기보다 깁니다.
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=False, include_hard_package_references=True)
    queue = [material.get_path_name().split(".")[0] for material in component.get_materials() if material]
    seen = set()
    while queue:
        package = queue.pop()
        if package in seen or not package.startswith("/Game/"):
            continue
        seen.add(package)
        asset = unreal.load_asset(package)
        if isinstance(asset, unreal.Texture2D):
            asset.set_force_mip_levels_to_be_resident(WAIT_SECONDS * 10.0)
        elif isinstance(asset, unreal.MaterialInterface):
            queue.extend(str(name) for name in registry.get_dependencies(package, options) or [])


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


def halve(world, source, size):
    # Bilinear sampling at exactly half size averages each 2x2 block.
    # 정확히 절반 크기의 이중 선형 샘플링은 2x2 픽셀의 평균과 같습니다.
    target = unreal.RenderingLibrary.create_render_target2d(world, size, size, unreal.TextureRenderTargetFormat.RTF_RGBA8, BACKGROUND)
    canvas, _, context = unreal.RenderingLibrary.begin_draw_canvas_to_render_target(world, target)
    canvas.draw_texture(source, unreal.Vector2D(0, 0), unreal.Vector2D(size, size), unreal.Vector2D(0, 0), unreal.Vector2D(1, 1),
                        unreal.LinearColor(1, 1, 1, 1), unreal.BlendMode.BLEND_OPAQUE, 0.0, unreal.Vector2D(0, 0))
    unreal.RenderingLibrary.end_draw_canvas_to_render_target(world, context)
    return target


def capture(actor, eye, rotation, png, exposure=10.0):
    world = unreal.EditorLevelLibrary.get_editor_world()
    target = unreal.RenderingLibrary.create_render_target2d(world, CAPTURE_SIZE, CAPTURE_SIZE, unreal.TextureRenderTargetFormat.RTF_RGBA8, BACKGROUND)
    camera = ACTORS.spawn_actor_from_class(unreal.SceneCapture2D, eye, rotation)
    try:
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
        settings.set_editor_property("auto_exposure_bias", exposure)
        component.set_editor_property("post_process_settings", settings)
        component.set_editor_property("post_process_blend_weight", 1.0)
        component.capture_scene()
        size = CAPTURE_SIZE
        while size > SIZE:
            size //= 2
            target = halve(world, target, size)
        png.parent.mkdir(parents=True, exist_ok=True)
        unreal.RenderingLibrary.export_render_target(world, target, str(png.parent), png.name)
    finally:
        ACTORS.destroy_actor(camera)


def place(index, monster_id, class_path, package, report):
    # Each monster stands apart on the stage. The capture shows only its own actor.
    # 몬스터마다 무대에 떨어져 서며 캡처는 자기 액터만 보입니다.
    unit_class = unreal.load_class(None, class_path)
    if not unit_class:
        report[monster_id] = {"result": "missing class " + class_path}
        return None
    actor = ACTORS.spawn_actor_from_class(unit_class, vec(0, index * 3000.0, 0), unreal.Rotator(0, 0, 0))
    component = actor.get_editor_property("mesh")
    mesh = component.get_editor_property("skeletal_mesh_asset") if component else None
    if not mesh:
        ACTORS.destroy_actor(actor)
        report[monster_id] = {"result": "no skeletal mesh"}
        return None
    idle = find_idle(mesh, monster_id)
    if idle:
        component.override_animation_data(unreal.load_asset(idle), True, False, 0.3, 0.0)
    report[monster_id] = {"result": "pending", "idle": idle}
    # Editor actors skip the in-game appearance pass. 에디터 액터에는 게임의 숨김 본 설정을 직접 적용합니다.
    appearance = actor.get_component_by_class(unreal.CharacterAppearanceComponent)
    if appearance:
        for bone in appearance.get_editor_property("hidden_mesh_bones"):
            component.hide_bone_by_name(bone, unreal.PhysBodyOp.PBO_NONE)
    component.set_forced_lod(1)
    load_full_textures(component)
    return monster_id, package, actor, component, mesh


def bake_batch(pending, report):
    try:
        # A texture may appear or be edited during the shader wait. Recheck before writing any of them.
        # 셰이더 대기 중 텍스처가 생기거나 수정될 수 있어 첫 임포트 전에 다시 검사합니다.
        dirty = bake.dirty_packages()
        jobs = {package for _, package, *_ in pending if bake.needs_import(package, OVERWRITE, dirty)}
        for monster_id, package, actor, component, mesh in pending:
            if package not in jobs:
                report[monster_id] = {"result": "kept existing"}
                continue
            eye, rotation = frame(component, mesh, monster_id)
            png = ROOT / "Saved/Automation/MonsterPortraits" / (monster_id + ".png")
            exposure = next((spec.get("portrait", {}).get("exposure", 10.0) for spec in SPECS if spec["id"] == monster_id), 10.0)
            capture(actor, eye, rotation, png, exposure)
            task = bake.make_task(png, package, OVERWRITE)
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
            bake.save_import(task, package)
            report[monster_id].update(result="baked", capture=str(png))
    finally:
        for _, _, actor, *_ in pending:
            ACTORS.destroy_actor(actor)


def finish(report):
    path = ROOT / "Saved/Automation/MonsterPortraits.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("MONSTER_PORTRAITS_DONE " + str(path))
    if "MonsterPortraitQuit" in SWITCHES:
        unreal.SystemLibrary.quit_editor()


def main():
    monsters = read_monsters()
    ids = [monster_id for monster_id, _ in monsters]
    bake.validate_ids(ids)
    if "MonsterPortraitOnly" in SWITCHES:
        raise ValueError("-MonsterPortraitOnly에 몬스터 ID가 필요합니다.")
    only = {key.strip() for key in OPTIONS["MonsterPortraitOnly"].split(",")} if "MonsterPortraitOnly" in OPTIONS else set(ids)
    if not only.issubset(ids):
        raise ValueError(f"알 수 없는 몬스터 ID {sorted(only.difference(ids))}")
    report = {}
    jobs = []
    dirty = bake.dirty_packages()
    for monster_id, class_path in monsters:
        if monster_id not in only:
            continue
        package = f"{PORTRAIT_DIR}/T_MonsterPortrait_{monster_id}"
        if bake.needs_import(package, OVERWRITE, dirty):
            jobs.append((monster_id, class_path, package))
        else:
            report[monster_id] = {"result": "kept existing"}
    if "DryRun" in SWITCHES:
        unreal.log(f"MonsterPortraitBake 미리보기 대상 {len(only)}건 임포트 예정 {len(jobs)}건 유지 {len(report)}건")
        return
    if not jobs:
        return finish(report)
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("저장하지 않은 레벨 변경이 있어 촬영을 중단합니다.")
    build_stage()
    # Let the editor tick until material shaders finish compiling, otherwise fresh meshes render with placeholder materials.
    # 머티리얼 셰이더 컴파일이 끝날 때까지 에디터를 진행시키며 그러지 않으면 새 메시가 임시 머티리얼로 렌더링됩니다.
    state = {"elapsed": 0.0, "handle": None, "pending": []}

    def place_batch():
        state["elapsed"] = 0.0
        state["pending"] = []
        while jobs and len(state["pending"]) < BATCH_SIZE:
            monster_id, class_path, package = jobs.pop(0)
            placed = place(len(state["pending"]), monster_id, class_path, package, report)
            if placed:
                state["pending"].append(placed)
        state["handle"] = unreal.register_slate_post_tick_callback(tick)

    def tick(delta):
        state["elapsed"] += delta
        if state["elapsed"] < WAIT_SECONDS:
            return
        unreal.unregister_slate_post_tick_callback(state["handle"])
        bake_batch(state["pending"], report)
        state["pending"] = []
        if jobs:
            unreal.SystemLibrary.collect_garbage()
            place_batch()
        else:
            finish(report)

    place_batch()


if __name__ == "__main__":
    main()
