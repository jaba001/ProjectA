import math
import re
import shutil
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import TownThemeLib as L

ARENAS = "/Game/User_JeHoon/LEVEL/Arenas/Arena_"
# The town's X axis becomes the world's Y axis, as the combat camera expects. PLAZA_X is set where the square is off the town origin.
# 전투 카메라 방향에 맞춰 마을의 X축이 월드 Y축이 되도록 돌린다. 광장이 마을 원점에서 벗어난 곳은 PLAZA_X에 적는다.
CENTER = (-300, 400)
PLAZA_X = {"WhiteOrbit": 180}
TURN = unreal.Rotator(0, 0, 90)
# Half sizes in town axes and the tallest scenery allowed inside: the grid, the follow camera's reach and the quarter view's corner.
# 마을 축 기준 절반 크기와 그 안에 둘 수 있는 최대 높이다. 순서는 격자, 추적 카메라가 닿는 범위다.
CLEARINGS = ((980, 870, 14), (1420, 1300, 230))
# The quarter view looks in from this corner, so nothing tall may stand there.
# 쿼터뷰 카메라가 들어오는 모서리에는 높은 물체를 두지 않는다.
CORNER = (-2600, -1000, 700)
# Units stand at 0 and grid tiles are drawn at 5, so paving tops out at 2 and the crest at 4.
# 유닛은 높이 0에 서고 격자 칸은 5에 그려지므로 포장 윗면은 2, 문장은 4에 맞춘다.
PAVING = ("Masonry", "Path", "Deck", "Boardwalk", "Spine")
PAVING_TOP = 2
CREST_TOP = 4
# How far soil and lawn below the paving rise to reach the units' feet.
# 포장보다 낮은 흙과 잔디를 유닛 발밑까지 올리는 높이다.
TERRAIN = {
    "Bamboo": 24, "MagicSchool": 20, "CherryBlossom": 20, "Colosseum": 7, "Capital": 26, "SkyIsland": 29, "Spider": 22, "Skeleton": 22,
    "Sanctuary": 27, "Circus": 22, "Crystal": 18, "Abyss": 19, "Festival": 22, "Caravan": 18, "Witch": 9, "GoblinJunk": 17, "DragonBones": 9, "WorldTree": 9,
    "Atlantis": 14, "Outlaw": 22, "Steam": 2,
}
BARE = ("SkyIsland", "Spider", "Circus", "Festival", "Caravan", "Outlaw")
OVERHEAD = 1600
INNER_LOT = 1500
SCENERY = ("Ground", "Lighting")
SIGN = re.compile(r"SM_(Orbit)?Sign[A-Z]")


def folder_of(actor):
    return str(actor.get_folder_path()).split("/")


def mesh_name(actor):
    mesh = actor.static_mesh_component.static_mesh if isinstance(actor, unreal.StaticMeshActor) else None
    return mesh.get_name() if mesh else ""


def close_market(actors):
    # Drop click volumes, cameras, residents and goods. The four outer shops stay as buildings behind the fight.
    # 클릭 범위·카메라·주민·상품을 치운다. 바깥쪽 상점 네 채는 전투 뒤편의 건물로 남긴다.
    lots = {}
    for actor in actors:
        folder = folder_of(actor)
        if len(folder) > 2 and folder[1] in ("Shops", "Services") and mesh_name(actor):
            lots.setdefault(folder[2], []).append(actor.get_actor_location().y)
    inner = {lot for lot, sides in lots.items() if abs(sum(sides) / len(sides)) < INNER_LOT}
    for actor in actors:
        folder = folder_of(actor)
        group = folder[1] if len(folder) > 1 and folder[0] == L.GENERATED else ""
        indoors = group in ("Shops", "Services")
        if (isinstance(actor, (unreal.TownBuilding, unreal.CameraActor)) or group == "Quest"
                or indoors and (folder[2] in inner or folder[2] == "Encounter" or folder[2].startswith("Slot") or isinstance(actor, unreal.SkeletalMeshActor) or SIGN.match(mesh_name(actor)))):
            yield actor


def obstructs(low, high):
    if low.z > OVERHEAD:
        return False
    for half_x, half_y, tall in CLEARINGS:
        if high.z > tall and low.x < half_x and high.x > -half_x and low.y < half_y and high.y > -half_y:
            return True
    near, far, tall = CORNER
    middle = ((low.x + high.x) / 2, (low.y + high.y) / 2)
    return high.z > tall and all(near < value < far for value in middle)


def thin(actor):
    # Instanced plants are cleared one by one so the rest of the bed survives.
    # 인스턴스로 심은 식물은 하나씩 걸러 나머지 화단을 남긴다.
    removed = 0
    for component in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        box = component.static_mesh.get_bounding_box()
        for index in reversed(range(component.get_instance_count())):
            place = component.get_instance_transform(index, True)
            point, scale = place.translation, place.scale3d.z
            top = L.vec(point.x, point.y, point.z + box.max.z * scale)
            if obstructs(L.vec(point.x, point.y, point.z), top):
                component.remove_instance(index)
                removed += 1
    return removed


def clear(actors):
    blocked = []
    for actor in actors:
        folder = folder_of(actor)
        if folder[0] != L.GENERATED or folder[1] in SCENERY:
            continue
        if actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
            thin(actor)
        elif actor.get_components_by_class(unreal.MeshComponent):
            origin, extent = actor.get_actor_bounds(False)
            if obstructs(origin - extent, origin + extent):
                blocked.append(actor)
    return blocked


def move(actor, x=0, y=0, z=0):
    actor.set_actor_location(actor.get_actor_location() + L.vec(x, y, z), False, True)


def top_of(actor):
    origin, extent = actor.get_actor_bounds(False)
    return origin.z + extent.z


def cover_canals(actors):
    # The alley's canals reach under the grid, so the paving and the quay end wall step back one slab.
    # 뒷골목 운하는 격자 밑까지 닿으므로 포장과 석축 끝벽을 판석 한 장만큼 물린다.
    slab = 402
    for actor in actors:
        point, name = actor.get_actor_location(), mesh_name(actor)
        if name == "SM_floor_1" and abs(point.x + 280) < 5 and abs(abs(point.y) - slab) < 5 or name == "SM_WallCanal2x2_01" and abs(point.x + 280) < 5 and abs(abs(point.y) - 543) < 5:
            copy = L.ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, point + L.vec(0, math.copysign(slab, point.y), 0), actor.get_actor_rotation())
            copy.set_actor_scale3d(actor.get_actor_scale3d())
            copy.static_mesh_component.set_static_mesh(actor.static_mesh_component.static_mesh)
            for index, material in enumerate(actor.static_mesh_component.get_materials()):
                copy.static_mesh_component.set_material(index, material)
            copy.set_folder_path(actor.get_folder_path())
        elif name.startswith("SM_Fence_01") and abs(point.x + 280) < 200 and abs(point.y) < 603 + slab:
            L.ACTORS.destroy_actor(actor)


def level(key, actors):
    # Bring the floor up to the units' feet: the whole town by its paving, then terrain and crest on their own.
    # 바닥을 유닛 발밑에 맞춘다. 마을 전체는 포장 높이로 올리고 지형과 문장은 따로 맞춘다.
    paving = []
    for actor in actors:
        origin, extent = actor.get_actor_bounds(False)
        if folder_of(actor)[-1] in PAVING and mesh_name(actor) and abs(origin.x) < 845 + extent.x and abs(origin.y) < 735 + extent.y:
            paving.append(origin.z + extent.z)
    terrain = TERRAIN.get(key)
    rise = PAVING_TOP - max(paving) if paving else terrain if key in BARE else 0
    for actor in actors:
        folder, name = folder_of(actor), mesh_name(actor)
        if folder[-1] == "Inlay" and name:
            move(actor, z=(CREST_TOP if name.startswith("SM_Seal") else CREST_TOP - 1) - top_of(actor))
        elif folder[-1] == "Tiles":
            move(actor, z=PAVING_TOP - 1 - top_of(actor))
        elif folder[-1] == "Ground" and terrain and name != "Plane":
            move(actor, z=terrain)
        elif not isinstance(actor, (unreal.Light, unreal.PostProcessVolume)) or isinstance(actor, unreal.PointLight):
            move(actor, z=rise)
    return round(rise, 1)


def settle(actor):
    # Turn the town around the grid and keep it out of collision, navigation and outlines.
    # 마을을 격자 방향으로 돌리고 충돌·내비게이션·외곽선에서 제외한다.
    point = actor.get_actor_location()
    actor.set_actor_location_and_rotation(L.vec(CENTER[0] - point.y, CENTER[1] + point.x, point.z), unreal.MathLibrary.compose_rotators(actor.get_actor_rotation(), TURN), False, True)
    # Blueprint props rebuild their components on load, so the switch on the actor is the one that lasts.
    # 블루프린트 소품은 불러올 때 컴포넌트를 다시 만들므로 액터의 충돌 스위치도 끈다.
    actor.set_actor_enable_collision(False)
    for component in actor.get_components_by_class(unreal.PrimitiveComponent):
        component.set_collision_profile_name("NoCollision")
        component.set_editor_property("can_ever_affect_navigation", False)
    if isinstance(actor, unreal.PostProcessVolume):
        settings = actor.get_editor_property("settings")
        settings.set_editor_property("weighted_blendables", unreal.WeightedBlendables())
        actor.set_editor_property("settings", settings)


def bake(key, overwrite=False):
    # The finished town level is the source, so placement edits, backdrop and lighting carry over to its battlefield.
    # 완성된 마을 레벨을 원본으로 삼아 배치 수정·원경·조명이 전투장에 그대로 이어진다.
    path = ARENAS + key
    if L.ASSETS.does_asset_exist(path) and not overwrite:
        unreal.log(path + " 유지. 마을에서 다시 만들려면 덮어쓰기 옵션을 지정하세요.")
        return None
    L.require(not L.LEVELS.is_in_play_in_editor(), "PIE를 종료한 뒤 실행하세요.")
    L.require(not unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages(), "저장하지 않은 레벨 변경이 있습니다.")
    town = L.LEVEL_DIR + "/Town_" + key
    # Save As cannot replace an existing level in a commandlet, so set the old file aside and put it back if anything fails.
    # 커맨들릿에서는 다른 이름으로 저장이 기존 레벨을 덮어쓰지 못한다. 기존 파일을 옮겨 두고 실패하면 되돌린다.
    file = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())) / (path.removeprefix("/Game/") + ".umap")
    aside = L.OUTPUT / key / (file.name + ".old")
    aside.parent.mkdir(parents=True, exist_ok=True)
    if aside.exists() and not file.exists():
        shutil.move(aside, file)
    replacing = file.exists()
    if replacing:
        shutil.move(file, aside)
    try:
        report = convert(key, town, path)
    except Exception:
        if replacing:
            shutil.move(aside, file)
        raise
    aside.unlink(missing_ok=True)
    L.write_report(key + "/Court.json", report)
    return report


def convert(key, town, path):
    L.require(L.LEVELS.load_level(town), town)
    market = list(close_market(L.ACTORS.get_all_level_actors()))
    L.require(L.ACTORS.destroy_actors(market), key + " 상점 정리")
    if key in PLAZA_X:
        for actor in L.ACTORS.get_all_level_actors():
            if actor.get_attach_parent_actor() is None and not isinstance(actor, (unreal.WorldSettings, unreal.Brush)):
                move(actor, x=-PLAZA_X[key])
    if key == "ThiefAlley":
        cover_canals(L.ACTORS.get_all_level_actors())
    blocked = clear(L.ACTORS.get_all_level_actors())
    names = sorted({mesh_name(actor) or actor.get_actor_label() for actor in blocked})
    if blocked:
        L.require(L.ACTORS.destroy_actors(blocked), key + " 격자 정리")
    actors = [actor for actor in L.ACTORS.get_all_level_actors() if not isinstance(actor, (unreal.WorldSettings, unreal.Brush)) or isinstance(actor, unreal.PostProcessVolume)]
    loose = [actor for actor in actors if actor.get_attach_parent_actor() is None]
    rise = level(key, loose)
    for actor in loose:
        settle(actor)
    L.require(unreal.EditorLoadingAndSavingUtils.save_map(unreal.EditorLevelLibrary.get_editor_world(), path), path)
    return {"arena": path, "source": town, "meshes": sum(isinstance(actor, unreal.StaticMeshActor) for actor in actors), "rise": rise, "market": len(market), "cleared": len(blocked), "cleared_meshes": names}
