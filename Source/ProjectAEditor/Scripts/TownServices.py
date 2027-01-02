import csv
from typing import NamedTuple

import unreal

import NeonMarket as neon
import TownFronts as fronts
import TownKits as kits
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
SITE_HALF = (163, 176, 222)
BATH_ATTENDANT = 460
BATH_OFFSET = 70


class Service(NamedTuple):
    role: str
    label: str
    x: float
    y: float
    half: tuple[int, int, int]
    body: str
    yaw: float = 180
    bath: unreal.StaticMeshActor | None = None

    def volume(self, lift=0):
        transform = unreal.Transform(location=vec(self.x, self.y, self.half[2] + lift), rotation=unreal.Rotator(0, 0, 0 if self.bath else self.yaw), scale=vec(1, 1, 1))
        return self.label, transform, vec(*self.half)


def hosts_encounter(tag):
    with (L.ROOT / "DataCatalogs/TOWN_ENCOUNTERS.csv").open(encoding="utf-8-sig", newline="") as stream:
        return any(tag in row["마을 태그"].split("|") for row in csv.DictReader(stream))


def encounter_site(district, person, costume, yaw):
    # The host stands alone in the plaza, so the click volume wraps the person instead of a building.
    # 광장에 담당자만 서 있으므로 클릭 범위는 건물이 아니라 인물을 감싼다.
    t = district.t
    point = person.get_actor_location()
    building = t._building(district.key + "_EncounterSite", point.x, point.y, yaw, SITE_HALF, SITE_HALF[2])
    for role in ROLES:
        building.set_editor_property(role, False)
    building.set_editor_property("slot_index", L.GUILD_SLOT)
    building.set_editor_property("encounter_site", True)
    building.set_editor_property("highlight_actors", [person, *costume])
    portraits.frame(building, person, residents.resident(district.key, residents.HOST_INDEX), True)
    residents.light_host(building, t)
    t._focus_light(building)


def host_encounter(district, floor=0):
    x, y, yaw = district.encounter_spot()
    person, costume = residents.spawn(district.t, residents.HOST_INDEX, x, y, yaw)
    person.set_actor_location(vec(x, y, floor), False, True)
    encounter_site(district, person, costume, yaw)


def layout(district, actors):
    if district.key == "HotSpring":
        # Use the existing pool and include the attendant at its edge in the same click volume.
        # 기존 탕과 가장자리의 안내인을 하나의 클릭 범위로 묶는다.
        mesh = require(unreal.load_asset(KIT + "Bath"), "온천탕 메시 누락")
        baths = [actor for actor in actors if isinstance(actor, unreal.StaticMeshActor) and actor.static_mesh_component.static_mesh == mesh]
        require(len(baths) == 1, "온천 마을 탕은 하나여야 합니다.")
        center = baths[0].get_actor_location()
        return [Service("inn", district.key + "_Inn", center.x + BATH_OFFSET, center.y, (525, 455, 168), residents.resident(district.key, 8), -30, baths[0])]
    x, y = district.inn_position
    half = neon.INN_HALF if district.key == "Cyberpunk" else fronts.INN_HALF
    if district.key in kits.KITS:
        half = kits.KITS[district.key].half(7)
    result = [Service("inn", district.key + "_Inn", x, y, half, residents.resident(district.key, 8))]
    if district.tag == "Town.Theme.Basic":
        result.append(Service("village_chief", district.key + "_VillageChief", -206, 440, (163, 176, 222), residents.resident(district.key, 9)))
    return result


def check_assets(service, key):
    residents.assets(service.body)
    if service.bath:
        return
    paths = []
    if service.role == "inn" and key == "Cyberpunk":
        paths.append(neon.SIGN + "7")
    elif service.role == "inn":
        parts = fronts.INN_PARTS
        paths.extend([KIT + parts["House"].name, KIT + parts["Beacon"].name, BARREL])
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
    if service.bath:
        parts.append(service.bath)
        x, y = t.offset(x, y, service.yaw, BATH_ATTENDANT, 0)
        light = t.light(*t.offset(x, y, service.yaw, 109, -52), 194, (255, 189, 121), 25, 385, folder)
    elif inn and district.key == "Cyberpunk":
        parts.extend(neon.facade(district, 7, (x, y, 180), folder))
        light = t.light(x - 342, y + 52, 194, (255, 189, 121), 25, 385, folder)
        x -= fronts.INN_NPC
    elif inn:
        ensure_sign()
        if district.key in kits.KITS:
            parts.extend(kits.KITS[district.key].facade(district, 7, (x, y, 180), folder))
        else:
            parts.extend(part.place(district, (x, y, 180), folder, name + "_" + suffix) for suffix, part in fronts.INN_PARTS.items())
        dx, dy = fronts.INN_BARREL
        parts.append(district.place(BARREL, x - dx, y - dy, yaw=206, height=87, z=-10, folder=folder, label=name + "_Barrel"))
        dx, dy, z = fronts.INN_LIGHT
        light = t.light(x - dx, y - dy, z, (255, 189, 121), 25, 385, folder)
        x -= fronts.INN_NPC
    else:
        parts.append(district.place(CHEST, x - 37, y + 116, yaw=198, size=108, z=0, folder=folder, label=name + "_Chest"))
        light = t.light(x - 209, y + 82, 277, (255, 222, 179), 24, 370, folder)
    light.set_actor_label(name + "_KeyLight")
    body, _ = residents.source(service.body)
    person = t.skeletal(body, x, y, service.yaw, z=-9 if inn else 0, folder=folder, label=name + "_Npc")
    residents.dress(person, district.key, 8 if inn else 9)
    building = t._building(name, service.x, service.y, service.yaw, service.half, service.half[2], None if inn else (546, 0, 210))
    if service.bath:
        # Align the pool's click volume to the plaza even when the attendant faces diagonally.
        # 안내인이 비스듬히 서 있어도 탕의 클릭 범위는 광장 축에 맞춘다.
        building.get_component_by_class(unreal.BoxComponent).set_relative_rotation(unreal.Rotator(0, 0, -service.yaw), False, False)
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


def install(district, apply):
    # Never infer a role from a label. Keep authored locations, props and highlights for existing services.
    # 이름으로 역할을 추정하지 않고 기존 서비스의 위치·소품·강조 설정은 그대로 보존한다.
    t = district.t
    actors = L.ACTORS.get_all_level_actors()
    cameras = [a for a in actors if isinstance(a, unreal.CameraActor) and "TownOverview" in map(str, a.tags)]
    require(len(cameras) == 1, t.level + " 전경 카메라 수 오류")
    t.camera = cameras[0]
    tag = L.make_tag(t.tag).export_text()
    found, slots, sites = set(), [], []
    for actor in actors:
        if not isinstance(actor, unreal.TownBuilding):
            continue
        label = actor.get_actor_label()
        require(actor.get_editor_property("town_tag").export_text() == tag, label + " 마을 태그 오류")
        roles = [role for role in ROLES if actor.get_editor_property(role)]
        if not roles:
            if actor.get_editor_property("encounter_site"):
                sites.append(label)
            else:
                slots.append(actor.get_editor_property("slot_index"))
            continue
        require(len(roles) == 1 and roles[0] not in found, label + " 역할 중복")
        found.add(roles[0])
    require(tuple(sorted(slots)) == L.SHOP_SLOTS, t.level + " 상점 슬롯 오류")
    hosted = hosts_encounter(t.tag)
    require(len(sites) <= hosted, t.level + " 인카운터 장소 수 오류")
    add_site = hosted and not sites
    require({"departure", "quest_giver"}.issubset(found), t.level + " 출구 또는 퀘스트 담당자 누락")
    require("village_chief" not in found or t.tag == "Town.Theme.Basic", t.level + " 촌장 위치 오류")
    services = layout(district, actors)
    missing = [service for service in services if service.role not in found]
    labels = [actor.get_actor_label() for actor in actors]
    for service in missing:
        require(not any(name == service.label or name.startswith(service.label + "_") for name in labels), service.label + " 기존 액터 이름 충돌")
        if service.bath:
            require(not district.in_shop_view(*t.offset(service.x, service.y, service.yaw, BATH_ATTENDANT, 0), 65), "온천 안내인 상점 시야 충돌")
        else:
            require(not district.in_shop_view(service.x, service.y, service.half[0]), service.label + " 상점 시야 충돌")
        check_assets(service, district.key)
    lifts = getattr(district, "lifts", {})
    planned = [service.volume(lifts.get(7, 0) if service.role == "inn" else 0) for service in missing]
    if add_site:
        residents.assets(residents.resident(district.key, residents.HOST_INDEX))
        x, y, yaw = district.encounter_spot()
        planned.append((district.key + "_EncounterSite", unreal.Transform(location=vec(x, y, SITE_HALF[2]), rotation=unreal.Rotator(0, 0, yaw), scale=vec(1, 1, 1)), vec(*SITE_HALF)))
    screen = t.check_screen(planned=planned)
    require(not screen["problems"], t.level + " " + str(screen["problems"]))
    if apply and (missing or add_site):
        for service in missing:
            first = set(L.ACTORS.get_all_level_actors()) if service.role == "inn" and 7 in lifts else None
            place(district, service)
            if first:
                district.raise_new(first, 7)
        if add_site:
            district.host_encounter()
        screen = t.check_screen()
        require(not screen["problems"], t.level + " " + str(screen["problems"]))
    for service in services:
        if service.bath and (apply or service.role in found):
            building = require(t.existing(service.label), "온천 클릭 범위 누락")
            parts = list(building.get_editor_property("highlight_actors"))
            person = require(t.existing(service.label + "_Npc"), "온천 안내인 누락")
            require(len(parts) == 2 and all(actor in parts for actor in (person, service.bath)), "온천은 탕과 안내인만 강조해야 합니다.")
    t.report["screen"] = screen
    t.report["services"] = [service.label for service in missing]
    t.report["encounter_site_added"] = add_site
    return bool(missing or add_site)
