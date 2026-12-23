import csv
import json
from pathlib import Path

import unreal

# Place every monster of DataCatalogs/MONSTER_STATS.csv in one review level; AMonsterReviewGameMode only plays their attacks.
# An existing level is only checked. -MonsterReviewOverwrite replaces the actors in the Generated folder and keeps everything else.
# DataCatalogs/MONSTER_STATS.csv의 모든 몬스터를 검수 레벨 하나에 배치하며 AMonsterReviewGameMode는 공격 재생만 담당합니다.
# 기존 레벨은 검사만 합니다. -MonsterReviewOverwrite는 Generated 폴더의 액터만 교체하고 나머지는 유지합니다.
ROOT = Path(unreal.Paths.project_dir()).resolve()
LEVEL = "/Game/User_JeHoon/LEVEL/Development/MonsterReview"
FLOOR = "/Game/User_JeHoon/LEVEL/Development/MI_MonsterReviewFloor"
# Two party members serve as targets for projectiles and effects; the game mode moves them.
# 파티원 둘을 투사체와 이펙트의 표적으로 놓으며 위치는 게임 모드가 옮깁니다.
TARGET = "/Game/User_JeHoon/Blueprint/Unit/BP_WarriorUnit.BP_WarriorUnit_C"
TARGET_TAG = "MonsterReviewTarget"
GENERATED = "Generated"
_, SWITCHES, _ = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
OVERWRITE = "MonsterReviewOverwrite" in SWITCHES
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
# Similar sizes share a row so a dragon never hides a hare. Values are half extents in centimeters.
# 용이 토끼를 가리지 않도록 비슷한 크기끼리 줄을 세웁니다. 값은 반지름(cm)입니다.
SIZE_LIMITS = (75.0, 120.0, 180.0, 280.0, 420.0, float("inf"))
ROW_WIDTH = 5000.0
GAP = 130.0


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def vec(x, y, z=0.0):
    return unreal.Vector(x, y, z)


def read_monsters():
    with open(ROOT / "DataCatalogs" / "MONSTER_STATS.csv", encoding="utf-8-sig", newline="") as handle:
        rows = [row for row in csv.reader(handle) if row][1:]
    return [{"id": row[0], "name": row[1], "path": row[2]} for row in rows]


def measure(monster):
    monster["class"] = require(unreal.load_class(None, monster["path"]), "몬스터 클래스 없음 " + monster["path"])
    defaults = unreal.get_default_object(monster["class"])
    actor = require(ACTORS.spawn_actor_from_class(monster["class"], vec(0, 0)), "배치 실패 " + monster["id"])
    if not actor.get_editor_property("mesh").get_editor_property("anim_class"):
        unreal.log_warning("MONSTER_REVIEW 애니메이션 블루프린트 없음 " + monster["id"])
    box = unreal.MonsterReviewGameMode.measure_unit(actor)
    ACTORS.destroy_actor(actor)
    monster["half_width"] = max((box.max.x - box.min.x) / 2.0, (box.max.y - box.min.y) / 2.0)
    monster["radius"] = max(monster["half_width"], (box.max.z - box.min.z) / 2.0)
    # Stand on the floor exactly as the encounter spawns units on a tile.
    # 전투가 타일 위에 세우는 방식과 똑같이 바닥에 세웁니다.
    monster["height"] = defaults.get_editor_property("capsule_component").get_editor_property("capsule_half_height")


def make_rows(monsters):
    rows = []
    for index, limit in enumerate(SIZE_LIMITS):
        floor = SIZE_LIMITS[index - 1] if index else 0.0
        row, width = [], 0.0
        for monster in monsters:
            if not floor <= monster["radius"] < limit:
                continue
            size = max(260.0, monster["half_width"] * 2.0 + GAP)
            if row and width + size > ROW_WIDTH * (1.0 if limit < 400.0 else 2.0):
                rows.append((row, width))
                row, width = [], 0.0
            row.append((monster, size))
            width += size
        if row:
            rows.append((row, width))
    return rows


def spawn(cls, location, label, folder, rotation=None):
    actor = require(ACTORS.spawn_actor_from_class(cls, location, rotation or unreal.Rotator()), "배치 실패 " + label)
    actor.set_actor_label(label)
    actor.set_folder_path(GENERATED + "/" + folder)
    return actor


def place_monsters(rows):
    x, previous = 0.0, 0.0
    for index, (row, width) in enumerate(rows):
        largest = max(monster["radius"] for monster, _ in row)
        # Leave the walkway wide enough for the focus camera of AMonsterReviewController.
        # AMonsterReviewController의 확대 카메라가 들어갈 만큼 줄 앞을 비워 둡니다.
        if index:
            x += previous + largest * 2.2 + 260.0
        previous = largest
        y = -width / 2.0
        for monster, size in row:
            label = "{}_{}".format(monster["name"], monster["id"]).replace(" ", "")
            spawn(monster["class"], vec(x, y + size / 2.0, monster["height"]), label, "Monsters/Row{:02d}".format(index + 1), unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0))
            y += size
    return x


def place_targets():
    target_class = require(unreal.load_class(None, TARGET), "표적 클래스 없음 " + TARGET)
    height = unreal.get_default_object(target_class).get_editor_property("capsule_component").get_editor_property("capsule_half_height")
    for index in range(2):
        target = spawn(target_class, vec(-600.0, 400.0 + index * 200.0, height), "Target{}".format(index + 1), "Targets")
        target.set_editor_property("tags", [TARGET_TAG])


def floor_material():
    # A neutral mid gray keeps both pale and black monsters readable.
    # 밝은 몬스터와 검은 몬스터가 모두 보이도록 중간 회색을 씁니다.
    if unreal.EditorAssetLibrary.does_asset_exist(FLOOR):
        return unreal.load_asset(FLOOR)
    folder, name = FLOOR.rsplit("/", 1)
    material = require(unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()), "바닥 재질을 만들지 못했습니다.")
    unreal.MaterialEditingLibrary.set_material_instance_parent(material, unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial"))
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(material, "Color", unreal.LinearColor(0.12, 0.13, 0.14, 1.0))
    require(unreal.MaterialEditingLibrary.get_material_instance_vector_parameter_value(material, "Color").r < 0.2, "바닥 재질 색을 지정하지 못했습니다.")
    require(unreal.EditorAssetLibrary.save_loaded_asset(material), "바닥 재질을 저장하지 못했습니다.")
    return material


def build_stage(depth):
    floor = spawn(unreal.StaticMeshActor, vec(depth / 2.0, 0.0), "Floor", "Stage")
    floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
    floor.static_mesh_component.set_material(0, floor_material())
    floor.set_actor_scale3d(vec(4000.0, 4000.0, 1.0))
    # The sun stays behind the viewer because every monster faces the entrance.
    # 모든 몬스터가 입구를 보므로 해를 관찰자 뒤쪽에 둡니다.
    sun = spawn(unreal.DirectionalLight, vec(0, 0, 1500), "Sun", "Stage", unreal.Rotator(roll=0.0, pitch=-42.0, yaw=28.0))
    sun.light_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sun.light_component.set_editor_property("intensity", 4.0)
    sun.light_component.set_editor_property("atmosphere_sun_light", True)
    spawn(unreal.SkyAtmosphere, vec(0, 0, 0), "SkyAtmosphere", "Stage")
    sky = spawn(unreal.SkyLight, vec(0, 0, 1500), "SkyLight", "Stage")
    sky.light_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sky.light_component.set_editor_property("real_time_capture", True)
    sky.light_component.set_editor_property("intensity", 1.5)
    volume = spawn(unreal.PostProcessVolume, vec(0, 0, 0), "Grade", "Stage")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for name, value in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False),
                        ("auto_exposure_bias", 1.0), ("motion_blur_amount", 0.0), ("vignette_intensity", 0.0)):
        settings.set_editor_property("override_" + name, True)
        settings.set_editor_property(name, value)
    volume.set_editor_property("settings", settings)
    spawn(unreal.PlayerStart, vec(-900.0, 0.0, 260.0), "PlayerStart", "Stage")


def main():
    monsters = read_monsters()
    exists = unreal.EditorAssetLibrary.does_asset_exist(LEVEL)
    if exists:
        require(LEVELS.load_level(LEVEL), "레벨을 열지 못했습니다.")
    else:
        require(LEVELS.new_level(LEVEL), "레벨을 만들지 못했습니다.")
    if not exists or OVERWRITE:
        generated = [actor for actor in ACTORS.get_all_level_actors() if str(actor.get_folder_path()).split("/")[0] == GENERATED]
        if generated:
            require(ACTORS.destroy_actors(generated), "이전 배치를 지우지 못했습니다.")
        for monster in monsters:
            measure(monster)
        rows = make_rows(monsters)
        build_stage(place_monsters(rows))
        place_targets()
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, "/Script/ProjectA.MonsterReviewGameMode"))
        require(LEVELS.save_current_level(), "레벨을 저장하지 못했습니다.")
    placed = [actor.get_class().get_path_name() for actor in ACTORS.get_all_level_actors() if isinstance(actor, unreal.EnemyUnit)]
    expected = [monster["path"] for monster in monsters]
    report = {"monsters": len(expected), "placed": len(placed), "missing": sorted(set(expected) - set(placed)), "unknown": sorted(set(placed) - set(expected)),
              "duplicates": sorted({path for path in placed if placed.count(path) > 1})}
    path = ROOT / "Saved/Automation/MonsterReview.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("MONSTER_REVIEW " + json.dumps(report, ensure_ascii=False))
    require(not report["missing"] and not report["unknown"] and not report["duplicates"], "몬스터 표와 배치가 다릅니다. -MonsterReviewOverwrite로 다시 배치하세요.")


main()
