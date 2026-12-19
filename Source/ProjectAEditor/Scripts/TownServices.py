from typing import NamedTuple

import unreal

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
    look: residents.Look

    def volume(self):
        transform = unreal.Transform(location=vec(self.x, self.y, self.half[2]), rotation=unreal.Rotator(0, 0, 180), scale=vec(1, 1, 1))
        return self.label, transform, vec(*self.half)


def layout(district, actors):
    # Leave the pools untouched and put the inn opposite the quest giver in those squares.
    # 광장 앞 연못을 그대로 두고 그런 광장에서는 퀘스트 담당자 반대편에 여관을 배치한다.
    pool = any(str(actor.get_folder_path()) == L.GENERATED + "/Spring" for actor in actors)
    x, y = (-325, -478 if district.plan == 2 else 478) if pool else (-1120, 0)
    look = residents.Look("herbalist", "Honey", "Rose", "Wine")
    if district.pier or district.sky in ("ice", "moon", "rift", "cosmos"):
        look = residents.Look("weaver", "Bloom", "Sea", "Tide")
    elif district.wood in ("grove", "cherry", "pine", "bamboo"):
        look = residents.Look("herbalist", "Bloom", "Leaf", "Leaf")
    result = [Service("inn", district.key + "_Inn", x, y, (252, 214, 192), look)]
    if district.tag == "Town.Theme.Basic":
        result.append(Service("village_chief", district.key + "_VillageChief", -206, 440, (163, 176, 222), residents.Look("elder", "Regent", "Royal", "Royal")))
    return result


def check_assets(service):
    look = service.look
    body, idle = residents.source(look.body)
    mesh = require(unreal.load_asset(body), body)
    animation = require(unreal.load_asset(idle), idle)
    require(mesh.get_editor_property("skeleton") == animation.get_editor_property("skeleton"), body + " " + idle)
    paths = [residents.WARDROBE + kind + name for kind, name in zip(("Hat", "Mantle", "Robe"), look[1:]) if name]
    if service.role == "inn":
        paths.extend([KIT + "Tent", KIT + "Beacon", BARREL])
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
        parts.append(district.place("Tent", x + 58, y, scale=0.48, z=-10, folder=folder, label=name + "_Tent"))
        parts.append(district.place("SignInn", x - 148, y - 134, yaw=169, z=-10, folder=folder, label=name + "_Sign"))
        parts.append(district.place("Beacon", x - 126, y + 127, height=182, z=-10, folder=folder, label=name + "_Beacon"))
        parts.append(district.place(BARREL, x - 184, y + 91, yaw=206, height=87, z=-10, folder=folder, label=name + "_Barrel"))
        light = t.light(x - 231, y + 84, 182, (255, 189, 121), 25, 385, folder)
        eye, target = (594, 0, 202), (98, 0, 125)
    else:
        parts.append(district.place(CHEST, x - 37, y + 116, yaw=198, size=108, z=0, folder=folder, label=name + "_Chest"))
        light = t.light(x - 209, y + 82, 277, (255, 222, 179), 24, 370, folder)
        eye, target = (546, 0, 210), (0, 0, 138)
    light.set_actor_label(name + "_KeyLight")
    body, idle = residents.source(service.look.body)
    person = t.skeletal(body, x - 163 if inn else x, y, 180, scale=1.05 if inn else 1.34, anim=idle, z=-9 if inn else 0, folder=folder, label=name + "_Npc", start=0.46)
    costume = residents.tailor(person, service.look)
    t.count += len(costume)
    building = t._building(name, x, y, 180, service.half, service.half[2], eye)
    for role in ROLES:
        building.set_editor_property(role, role == service.role)
    building.set_editor_property("highlight_actors", [person, *costume, *parts])
    camera = building.get_component_by_class(unreal.CameraComponent)
    camera.set_editor_property("field_of_view", 60)
    camera.set_relative_rotation(L.look_rotation(vec(*eye), vec(*target)), False, False)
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
        screen = t.check_screen()
        require(not screen["problems"], t.level + " " + str(screen["problems"]))
    t.report["screen"] = screen
    t.report["services"] = [service.label for service in missing]
    return bool(missing)
