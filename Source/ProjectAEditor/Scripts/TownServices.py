from typing import NamedTuple

import unreal

import TownFronts as fronts
import TownPortraits as portraits
import TownResidents as residents
import TownThemeLib as L
from TownThemeLib import require, vec

KIT = "/Game/User_JeHoon/Town/Architecture/SM_"
SIGN = KIT + "SignInn"
SURFACE = L.MATERIAL_DIR + "/MI_TownAlloy"
BARREL = L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02"
CHEST = L.DUNGEON + "/container/SM_PROP_chest_dungeon_02"
ROLES = ("departure", "quest_giver", "inn", "village_chief")


class Service(NamedTuple):
    role: str
    label: str
    x: int
    y: int
    half: tuple[int, int, int]
    body: str

    def volume(self):
        transform = unreal.Transform(location=vec(self.x, self.y, self.half[2]), rotation=unreal.Rotator(0, 0, 180), scale=vec(1, 1, 1))
        return self.label, transform, vec(*self.half)


def layout(district, actors):
    # Leave the pools untouched and put the inn opposite the quest giver in those squares.
    # 광장 앞 연못을 그대로 두고 그런 광장에서는 퀘스트 담당자 반대편에 여관을 배치한다.
    pool = any(str(actor.get_folder_path()) == L.GENERATED + "/Spring" for actor in actors)
    x, y = (-325, -478 if district.plan == 2 else 478) if pool else (-1120, 0)
    result = [Service("inn", district.key + "_Inn", x, y, fronts.INN_HALF, residents.resident(district.key, 8))]
    if district.tag == "Town.Theme.Basic":
        result.append(Service("village_chief", district.key + "_VillageChief", -206, 440, (163, 176, 222), residents.resident(district.key, 9)))
    return result


def check_assets(service):
    residents.assets(service.body)
    paths = []
    if service.role == "inn":
        paths.extend([KIT + "Lodge", KIT + "Beacon", BARREL])
        if L.ASSETS.does_asset_exist(SIGN):
            paths.append(SIGN)
        else:
            require(unreal.load_asset(SURFACE), SURFACE)
    else:
        paths.append(CHEST)
    for path in paths:
        require(isinstance(unreal.load_asset(path), unreal.StaticMesh), path)


def ensure_sign():
    if L.ASSETS.does_asset_exist(SIGN):
        return
    import BakeFormFrameEquipment as importer
    import TownArchitecture as kit

    kit.WORK.mkdir(parents=True, exist_ok=True)
    kit.inn_sign()
    kit.save("SignInn")
    importer.import_mesh("SignInn", require(unreal.load_asset(SURFACE), SURFACE), False, SIGN.rsplit("/", 1)[0], kit.WORK)


def place(district, service):
    t = district.t
    inn = service.role == "inn"
    x, y, name = service.x, service.y, service.label
    folder = "Services/" + ("Inn" if inn else "VillageChief")
    parts = []
    if inn:
        ensure_sign()
        parts.extend(part.place(district, (x, y, 180), folder, name + "_" + suffix) for suffix, part in fronts.INN_PARTS.items())
        dx, dy = fronts.INN_BARREL
        parts.append(district.place(BARREL, x - dx, y - dy, yaw=206, height=87, z=-10, folder=folder, label=name + "_Barrel"))
        dx, dy, z = fronts.INN_LIGHT
        light = t.light(x - dx, y - dy, z, (255, 189, 121), 25, 385, folder)
    else:
        parts.append(district.place(CHEST, x - 37, y + 116, yaw=198, size=108, z=0, folder=folder, label=name + "_Chest"))
        light = t.light(x - 209, y + 82, 277, (255, 222, 179), 24, 370, folder)
    light.set_actor_label(name + "_KeyLight")
    body, _ = residents.source(service.body)
    person = t.skeletal(body, x - fronts.INN_NPC if inn else x, y, 180, z=-9 if inn else 0, folder=folder, label=name + "_Npc")
    residents.dress(person, district.key, 8 if inn else 9)
    building = t._building(name, x, y, 180, service.half, service.half[2], None if inn else (546, 0, 210))
    for role in ROLES:
        building.set_editor_property(role, role == service.role)
    building.set_editor_property("highlight_actors", [person, *parts])
    if inn:
        portraits.frame(building, person, service.body, True)
    else:
        camera = building.get_component_by_class(unreal.CameraComponent)
        camera.set_editor_property("field_of_view", 60)
        camera.set_relative_rotation(L.look_rotation(camera.get_editor_property("relative_location"), vec(0, 0, 138)), False, False)
    t._focus_light(building)


def connect_bath(district, apply):
    # Keep the pool, steam and pool lights in place. Move only the original generated inn group.
    # 탕과 증기·수면 조명은 그대로 두고 기존 자동 배치 여관 구성만 함께 옮긴다.
    actors = L.ACTORS.get_all_level_actors()
    building = next(actor for actor in actors if isinstance(actor, unreal.TownBuilding) and actor.get_editor_property("inn"))
    parts = list(building.get_editor_property("highlight_actors"))
    mesh = require(unreal.load_asset(KIT + "Bath"), "온천탕 메시 누락")
    baths = [actor for actor in actors if isinstance(actor, unreal.StaticMeshActor) and actor.static_mesh_component.static_mesh == mesh]
    require(len(baths) == 1, "온천 마을 탕은 하나여야 합니다.")
    bath = baths[0]
    label = building.get_actor_label()
    deck_name = label + "_Deck"
    deck = district.t.existing(deck_name)
    if bath in parts:
        require(deck and deck in parts, "온천탕과 여관 사이 마루 누락")
        return False
    require(not deck and str(bath.get_folder_path()) == L.GENERATED + "/Spring", "온천탕 또는 마루 수동 배치 확인 필요")
    require(building.get_actor_location() == vec(-325, -478) and bath.get_actor_location() == vec(-1258, 61, -17), "온천탕 또는 여관 수동 이동 확인 필요")
    light = require(district.t.existing(label + "_KeyLight"), "온천 여관 조명 누락")
    require(all(str(actor.get_folder_path()) == L.GENERATED + "/Services/Inn" for actor in [*parts, light]), "온천 여관의 추가 구성 확인 필요")
    if not apply:
        return True
    before = building.get_actor_transform()
    origin = vec(-647, -494, 26)
    yaw = 138
    turn = yaw - building.get_actor_rotation().yaw
    building.set_actor_location_and_rotation(origin, unreal.Rotator(0, 0, yaw), False, False)
    after = building.get_actor_transform()
    for actor in [*parts, light]:
        point = after.transform_location(before.inverse_transform_location(actor.get_actor_location()))
        rotation = actor.get_actor_rotation()
        rotation.yaw += turn
        actor.set_actor_location_and_rotation(point, rotation, False, False)
    deck = fronts.Piece("Pier", 128, height=16, scale=(0.56, 0.61, 1.04)).place(district, (origin.x, origin.y, yaw), "Services/Inn", deck_name)
    building.set_editor_property("highlight_actors", [*parts, deck, bath])
    box = building.get_component_by_class(unreal.BoxComponent)
    box.set_box_extent(vec(800, 452, 284), False)
    box.set_relative_location(vec(481, 0, 284), False, False)
    return True


def install(district, apply):
    # Never infer a role from a label. Keep authored locations, props and highlights for existing services.
    # 이름으로 역할을 추정하지 않고 기존 서비스의 위치·소품·강조 설정은 그대로 보존한다.
    t = district.t
    actors = L.ACTORS.get_all_level_actors()
    cameras = [a for a in actors if isinstance(a, unreal.CameraActor) and "TownOverview" in map(str, a.tags)]
    require(len(cameras) == 1, t.level + " 전경 카메라 수 오류")
    t.camera = cameras[0]
    tag = L.make_tag(t.tag).export_text()
    found, slots = set(), []
    for actor in actors:
        if not isinstance(actor, unreal.TownBuilding):
            continue
        label = actor.get_actor_label()
        require(actor.get_editor_property("town_tag").export_text() == tag, label + " 마을 태그 오류")
        roles = [role for role in ROLES if actor.get_editor_property(role)]
        if not roles:
            slots.append(actor.get_editor_property("slot_index"))
            continue
        require(len(roles) == 1 and roles[0] not in found, label + " 역할 중복")
        found.add(roles[0])
    require(sorted(slots) == list(range(7)), t.level + " 상점 슬롯 오류")
    require({"departure", "quest_giver"}.issubset(found), t.level + " 출구 또는 퀘스트 담당자 누락")
    require("village_chief" not in found or t.tag == "Town.Theme.Basic", t.level + " 촌장 위치 오류")
    missing = [service for service in layout(district, actors) if service.role not in found]
    labels = [actor.get_actor_label() for actor in actors]
    for service in missing:
        require(not any(name == service.label or name.startswith(service.label + "_") for name in labels), service.label + " 기존 액터 이름 충돌")
        require(not district.in_shop_view(service.x, service.y, service.half[0]), service.label + " 상점 시야 충돌")
        check_assets(service)
    screen = t.check_screen(planned=[service.volume() for service in missing])
    require(not screen["problems"], t.level + " " + str(screen["problems"]))
    if apply and missing:
        for service in missing:
            place(district, service)
    changed = bool(missing)
    if district.key == "HotSpring" and (apply or "inn" in found):
        changed |= connect_bath(district, apply)
    if apply and changed:
        screen = t.check_screen()
        require(not screen["problems"], t.level + " " + str(screen["problems"]))
    t.report["screen"] = screen
    t.report["services"] = [service.label for service in missing]
    return changed
