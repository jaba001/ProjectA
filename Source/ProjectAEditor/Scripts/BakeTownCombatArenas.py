import importlib
import json
import math
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import TownThemeLib as L
importlib.reload(L)


# Bake one combat level per town theme from the town's own level, moved so a clear spot of the town sits on the fixed combat grid.
# Existing combat levels are kept (designer edits survive) unless -TownArenaOverwrite is given; runtime only streams the result.
# 마을 테마마다 마을 레벨에서 전투 레벨을 굽고 마을의 빈 자리가 고정 전투 그리드에 오도록 옮깁니다.
# 기존 전투 레벨은 유지하며(디자이너 수정 보존) -TownArenaOverwrite일 때만 다시 굽고 런타임은 결과를 스트리밍만 합니다.
CORE = "/Game/User_JeHoon/LEVEL/Core/Town"
ARENA_DIR = "/Game/User_JeHoon/LEVEL/Arenas"
COMMAND_LINE = unreal.SystemLibrary.get_command_line()
OVERWRITE = "-TownArenaOverwrite" in COMMAND_LINE
CAPTURE = "-TownArenaCapture" in COMMAND_LINE
ONLY = next((token.split("=", 1)[1].split(",") for token in COMMAND_LINE.split() if token.startswith("-TownArenaOnly=")), None)
ASSETS = unreal.EditorAssetLibrary
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
FLOOR_TAG = "CombatFloor"

# Fixed combat core of Core/Town (same values as the arena environment bake): grid clearance, sample points and grid centre.
# Core/Town의 고정 전투 코어(전투장 환경 굽기와 같은 값)이며 그리드 여유 공간·표본점·그리드 중심입니다.
CLEARANCE_MIN = (-790.0, -190.0, 3.0)
CLEARANCE_MAX = (190.0, 990.0, 600.0)
GRID_CENTER = ((CLEARANCE_MIN[0] + CLEARANCE_MAX[0]) / 2.0, (CLEARANCE_MIN[1] + CLEARANCE_MAX[1]) / 2.0)
# Units step slightly past the tiles while fighting, so props keep this much extra distance.
# 유닛이 싸우며 타일 밖으로 조금 나가므로 소품은 이만큼 더 떨어뜨립니다.
MARGIN = 150.0
SAMPLES = [(-row * 200.0, column * 200.0 + (200.0 if column >= 2 else 0.0), height) for row in range(4) for column in range(4) for height in (5.0, 150.0, 300.0)]
# Town levels look along +X from the gate; the combat camera looks along +Y, so towns turn a quarter to keep the overview composition.
# 마을 레벨은 성문에서 +X를 보고 전투 카메라는 +Y를 보므로 마을을 90도 돌려 전경 구도를 유지합니다.
GRID_YAW = 90.0
# People and click volumes belong to the town visit only.
# 사람과 클릭 범위는 마을 방문에만 속합니다.
REMOVED_FOLDERS = ("Npcs", "Quest")
WEIGHTS = {"Landmark": 6.0, "Shops": 3.0}
FLAT_HEIGHT = 30.0
FLAT_TOP = 20.0
SURROUNDING_SPAN = 5000.0


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def folder_group(actor):
    parts = str(actor.get_folder_path()).split("/")
    return parts[1] if parts[0] == L.GENERATED and len(parts) > 1 else parts[0]


def is_visual(actor):
    # Lights, sky and post process keep their own placement; only meshes, creatures and effects can block the battle.
    # 조명·하늘·후처리는 그대로 두며 메시·생물·효과만 전투를 가릴 수 있습니다.
    if folder_group(actor) == "Lighting" or isinstance(actor, (unreal.Light, unreal.PostProcessVolume, unreal.SkyAtmosphere, unreal.SkyLight, unreal.ExponentialHeightFog, unreal.VolumetricCloud)):
        return False
    return isinstance(actor, (unreal.StaticMeshActor, unreal.SkeletalMeshActor, unreal.NiagaraActor, unreal.Emitter))


def bounds(actor):
    origin, extent = actor.get_actor_bounds(False)
    return (origin.x - extent.x, origin.y - extent.y, origin.z - extent.z), (origin.x + extent.x, origin.y + extent.y, origin.z + extent.z)


def is_flat(lo, hi):
    return hi[2] - lo[2] <= FLAT_HEIGHT and hi[2] <= FLAT_TOP


def is_surrounding(lo, hi):
    # Ground planes, cliff rings and sky domes span the whole town; their box always covers the grid without blocking it.
    # 지면·절벽 고리·하늘 돔은 마을 전체를 덮어 상자가 항상 그리드를 포함하지만 실제로 가리지는 않습니다.
    return hi[0] - lo[0] >= SURROUNDING_SPAN and hi[1] - lo[1] >= SURROUNDING_SPAN


def box_hits_segment(lo, hi, start, end):
    # Slab test of a segment against an axis-aligned box.
    # 축 정렬 상자와 선분의 슬랩 교차 검사입니다.
    t0, t1 = 0.0, 1.0
    for axis in range(3):
        delta = end[axis] - start[axis]
        if abs(delta) < 1e-6:
            if start[axis] < lo[axis] or start[axis] > hi[axis]:
                return False
            continue
        a = (lo[axis] - start[axis]) / delta
        b = (hi[axis] - start[axis]) / delta
        t0, t1 = max(t0, min(a, b)), min(t1, max(a, b))
        if t0 > t1:
            return False
    return True


def overlap_area(lo, hi, box_lo, box_hi):
    dx = min(hi[0], box_hi[0]) - max(lo[0], box_lo[0])
    dy = min(hi[1], box_hi[1]) - max(lo[1], box_lo[1])
    return dx * dy if dx > 0 and dy > 0 else 0.0


def to_town(point, center):
    # Persistent grid-space point to town space for a town centre placed on the grid centre (inverse quarter turn).
    # 그리드 공간 점을 그리드 중심에 놓인 마을 중심 기준 마을 공간으로 바꿉니다(90도 역회전).
    dx, dy = point[0] - GRID_CENTER[0], point[1] - GRID_CENTER[1]
    radians = math.radians(-GRID_YAW)
    return (center[0] + dx * math.cos(radians) - dy * math.sin(radians), center[1] + dx * math.sin(radians) + dy * math.cos(radians), point[2])


def choose_center(blockers, camera):
    # Pick the town spot nearest the plaza whose battle box and camera view lose the fewest props, weighting landmarks and shops.
    # 전투 상자와 카메라 시야에서 잃는 소품이 가장 적은 광장 근처 지점을 고르며 랜드마크·상점에 가중치를 줍니다.
    best = None
    for x in range(-1600, 1201, 100):
        for y in range(-800, 801, 100):
            center = (float(x), float(y))
            corners = [to_town((px, py, 0.0), center) for px in (CLEARANCE_MIN[0] - MARGIN, CLEARANCE_MAX[0] + MARGIN) for py in (CLEARANCE_MIN[1] - MARGIN, CLEARANCE_MAX[1] + MARGIN)]
            box_lo = (min(c[0] for c in corners), min(c[1] for c in corners))
            box_hi = (max(c[0] for c in corners), max(c[1] for c in corners))
            eye = to_town(camera, center)
            targets = [to_town(sample, center) for sample in SAMPLES[1::3]]
            score = math.hypot(x, y) * 2.0
            for lo, hi, weight in blockers:
                area = overlap_area(lo, hi, box_lo, box_hi)
                if area <= 0.0:
                    padded_lo, padded_hi = (lo[0] - 60.0, lo[1] - 60.0, lo[2]), (hi[0] + 60.0, hi[1] + 60.0, hi[2] + 20.0)
                    area = 40000.0 if any(box_hits_segment(padded_lo, padded_hi, eye, target) for target in targets) else 0.0
                score += area * weight / 100.0
            if best is None or score < best[0]:
                best = (score, center)
    return best[1]


def read_core():
    # Tag the plain floor so the town combat level can hide it, and read the combat camera the arena activates.
    # 마을 전투 레벨이 숨길 수 있게 기본 바닥에 태그를 달고 전투장이 쓰는 전투 카메라를 읽습니다.
    require(unreal.EditorLoadingAndSavingUtils.load_map(CORE), "Cannot load " + CORE)
    arena = require(next((actor for actor in ACTORS.get_all_level_actors() if isinstance(actor, unreal.CombatArena)), None), "Combat arena missing")
    camera = arena.get_editor_property("camera_anchor")
    require(camera and isinstance(camera, unreal.CameraActor), "Combat camera anchor missing")
    floor = require(next((actor for actor in ACTORS.get_all_level_actors() if actor.get_actor_label() == "Floor"), None), "Combat floor missing")
    if not any(str(tag) == FLOOR_TAG for tag in floor.tags):
        floor.modify()
        floor.tags = list(floor.tags) + [unreal.Name(FLOOR_TAG)]
        require(unreal.EditorLoadingAndSavingUtils.save_map(floor.get_world(), CORE), "Cannot save floor tag")
    location = camera.get_actor_location()
    return {"location": (location.x, location.y, location.z), "rotation": camera.get_actor_rotation(), "fov": camera.get_editor_property("camera_component").field_of_view}


def make_scenery_safe(actors):
    # Scenery never collides or changes navigation, and drops the town outline post process that would outline combat units.
    # Applied to every bake, kept levels included, so designer-added actors follow the same rule.
    # 배경은 충돌하거나 내비게이션을 바꾸지 않으며 전투 유닛을 강조할 수 있는 마을 외곽선 후처리를 뺍니다.
    # 유지한 레벨을 포함해 굽기마다 적용하므로 디자이너가 추가한 액터도 같은 규칙을 따릅니다.
    changed = 0
    for actor in actors:
        for component in actor.get_components_by_class(unreal.PrimitiveComponent):
            # The profile is what gets saved; a bare collision switch is replaced by the profile on load.
            # 저장되는 것은 프로필이며 충돌 설정만 바꾸면 로드 때 프로필 값으로 돌아갑니다.
            if str(component.get_collision_profile_name()) != "NoCollision" or component.get_editor_property("can_ever_affect_navigation"):
                component.set_collision_profile_name("NoCollision")
                component.set_editor_property("can_ever_affect_navigation", False)
                changed += 1
        if isinstance(actor, unreal.PostProcessVolume):
            settings = actor.get_editor_property("settings")
            if len(settings.get_editor_property("weighted_blendables").get_editor_property("array")):
                settings.set_editor_property("weighted_blendables", unreal.WeightedBlendables())
                actor.set_editor_property("settings", settings)
                changed += 1
    return changed


def relocate_town(camera, entry):
    # Remove the town-visit actors, pick the clearest plaza spot, move the town onto the grid and drop what blocks the battle or camera.
    # 마을 방문용 액터를 빼고 가장 트인 광장 지점을 골라 마을을 그리드로 옮긴 뒤 전투·카메라를 가리는 것을 뺍니다.
    removed = {"town": 0, "battle": 0, "camera": 0}
    blockers = []
    for actor in ACTORS.get_all_level_actors():
        if isinstance(actor, (unreal.TownBuilding, unreal.CameraActor)) or folder_group(actor) in REMOVED_FOLDERS:
            ACTORS.destroy_actor(actor)
            removed["town"] += 1
            continue
        if is_visual(actor):
            lo, hi = bounds(actor)
            if not is_flat(lo, hi) and not is_surrounding(lo, hi):
                blockers.append((lo, hi, WEIGHTS.get(folder_group(actor), 1.0)))
    center = choose_center(blockers, camera["location"])
    entry["center"] = center
    town_anchor = unreal.Transform(location=L.vec(center[0], center[1]), rotation=unreal.Rotator(0.0, 0.0, 0.0))
    grid_anchor = unreal.Transform(location=L.vec(GRID_CENTER[0], GRID_CENTER[1]), rotation=unreal.Rotator(0.0, 0.0, GRID_YAW))
    relocate = unreal.MathLibrary.compose_transforms(unreal.MathLibrary.invert_transform(town_anchor), grid_anchor)
    clearance_lo = (CLEARANCE_MIN[0] - MARGIN, CLEARANCE_MIN[1] - MARGIN, CLEARANCE_MIN[2])
    clearance_hi = (CLEARANCE_MAX[0] + MARGIN, CLEARANCE_MAX[1] + MARGIN, CLEARANCE_MAX[2])
    for actor in ACTORS.get_all_level_actors():
        if isinstance(actor, unreal.WorldSettings) or actor.get_attach_parent_actor():
            continue
        actor.set_actor_transform(unreal.MathLibrary.compose_transforms(actor.get_actor_transform(), relocate), False, False)
    for actor in ACTORS.get_all_level_actors():
        if not is_visual(actor):
            continue
        lo, hi = bounds(actor)
        if is_flat(lo, hi) or is_surrounding(lo, hi):
            continue
        if overlap_area(lo, hi, clearance_lo, clearance_hi) > 0.0 and lo[2] < clearance_hi[2] and hi[2] > clearance_lo[2]:
            ACTORS.destroy_actor(actor)
            removed["battle"] += 1
            continue
        padded_lo, padded_hi = (lo[0] - 60.0, lo[1] - 60.0, lo[2]), (hi[0] + 60.0, hi[1] + 60.0, hi[2] + 20.0)
        if any(box_hits_segment(padded_lo, padded_hi, camera["location"], sample) for sample in SAMPLES):
            ACTORS.destroy_actor(actor)
            removed["camera"] += 1
    entry["removed"] = removed


def bake(theme, camera, report):
    town_level = theme.get_editor_property("level").get_path_name().split(".")[0]
    key = town_level.rsplit("/", 1)[1].replace("Town_", "")
    arena_level = ARENA_DIR + "/Arena_" + key
    entry = {"town": town_level, "arena": arena_level}
    report[key] = entry
    if ASSETS.does_asset_exist(arena_level) and OVERWRITE:
        # Unlink first; a referenced package is not deleted. If the path stays taken, delete the level in the Content Browser and run again.
        # 참조된 패키지는 지워지지 않으므로 먼저 연결을 풉니다. 경로가 남으면 콘텐츠 브라우저에서 레벨을 지우고 다시 실행합니다.
        theme.set_editor_property("combat_level", None)
        require(ASSETS.save_loaded_asset(theme, False), "Cannot unlink " + theme.get_path_name())
        require(unreal.EditorLoadingAndSavingUtils.load_map(CORE), "Cannot load " + CORE)
        unreal.SystemLibrary.collect_garbage()
        ASSETS.delete_asset(arena_level)
        require(not ASSETS.does_asset_exist(arena_level), arena_level + " is still on disk; delete it in the Content Browser, then bake again")
    if ASSETS.does_asset_exist(arena_level):
        entry["result"] = "kept existing"
        require(unreal.EditorLoadingAndSavingUtils.load_map(arena_level), "Cannot load " + arena_level)
    else:
        # The duplicate starts as the town; the town package itself is never modified.
        # 복제본은 마을과 같은 상태로 시작하며 마을 패키지 자체는 바꾸지 않습니다.
        require(ASSETS.duplicate_asset(town_level, arena_level), "Cannot duplicate " + town_level)
        require(unreal.EditorLoadingAndSavingUtils.load_map(arena_level), "Cannot load " + arena_level)
        relocate_town(camera, entry)
        entry["result"] = "baked"
    entry["safety_changes"] = make_scenery_safe(ACTORS.get_all_level_actors())
    if entry["result"] == "baked" or entry["safety_changes"]:
        require(LEVELS.save_current_level(), "Cannot save " + arena_level)
    theme.set_editor_property("combat_level", unreal.load_asset(arena_level))
    require(ASSETS.save_loaded_asset(theme, False), "Cannot save " + theme.get_path_name())
    if CAPTURE:
        capture(arena_level, key, camera, entry)

def capture(arena_level, key, camera, entry):
    # Preview from the combat camera with temporary tile markers that are never saved.
    # 저장하지 않는 임시 타일 표식과 함께 전투 카메라 시점 미리보기를 남깁니다.
    # Compile textures synchronously and keep full mips so previews show real surfaces instead of placeholders.
    # 미리보기가 임시 텍스처 대신 실제 표면을 보이도록 텍스처를 동기 컴파일하고 전체 밉을 유지합니다.
    for command in ("Editor.AsyncTextureCompilation 0", "r.TextureStreaming 0"):
        unreal.SystemLibrary.execute_console_command(None, command)
    require(unreal.EditorLoadingAndSavingUtils.load_map(arena_level), "Cannot load " + arena_level)
    markers = []
    for x, y, height in SAMPLES[::3]:
        marker = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, L.vec(x, y, 5.0))
        marker.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
        marker.set_actor_scale3d(L.vec(1.8, 1.8, 0.05))
        markers.append(marker)
    folder = L.ROOT / "Saved/Automation/TownArenas"
    entry["capture"] = L.capture(L.vec(*camera["location"]), camera["rotation"], camera["fov"], folder / (key + ".png"))
    # A low view behind the party, close to the third-person combat camera, shows the town skyline.
    # 3인칭 전투 카메라와 비슷하게 파티 뒤 낮은 시점에서 마을 스카이라인을 봅니다.
    eye = L.vec(GRID_CENTER[0], CLEARANCE_MIN[1] - 500.0, 450.0)
    entry["capture_side"] = L.capture(eye, L.look_rotation(eye, L.vec(GRID_CENTER[0], CLEARANCE_MAX[1] + 600.0, 150.0)), 75.0, folder / (key + "_Side.png"))
    for marker in markers:
        ACTORS.destroy_actor(marker)


def main():
    camera = read_core()
    report = {}
    themes = sorted(path.split(".")[0] for path in ASSETS.list_assets(L.THEME_DIR, False))
    for path in themes:
        theme = unreal.load_asset(path)
        if not isinstance(theme, unreal.TownThemeDataAsset) or not theme.get_editor_property("level"):
            continue
        if ONLY and not any(path.endswith("_" + name) for name in ONLY):
            continue
        bake(theme, camera, report)
    unreal.EditorLoadingAndSavingUtils.load_map(CORE)
    unreal.log("Town combat arenas: " + L.write_report("../TownArenas.json", report))
    unreal.log("TOWN_COMBAT_ARENAS_DONE")
    # Captures need a rendering editor (-ExecutePythonScript), which closes itself after the bake.
    # 캡처는 렌더링하는 에디터(-ExecutePythonScript)가 필요하며 굽기 후 스스로 닫습니다.
    if "-TownArenaQuit" in COMMAND_LINE:
        unreal.SystemLibrary.quit_editor()


if __name__ == "__main__":
    main()
