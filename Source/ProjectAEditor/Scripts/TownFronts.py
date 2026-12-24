from math import dist
from typing import NamedTuple

import unreal

import TownDistricts as districts
import TownKits as kits
import TownPortraits as portraits
import NeonMarket as neon
import TownResidents as residents
import TownThemeLib as L
from TownThemeLib import require, vec

KIT = "/Game/User_JeHoon/Town/Architecture/SM_"
SHOP_ORIGIN = 118
COUNTER_OFFSET = 501
INN_HALF = (278, 327, 281)
INN_NPC = 233
INN_LIGHT = (342, -52, 194)
INN_BARREL = (254, -117)
BRAZIER_OFFSET = 462
INN_MUSHROOMS = [(-1300, 585, 189, 0.51), (-1425, 430, 171, 0.26)]
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"


class Piece(NamedTuple):
    name: str
    forward: float = 0
    side: float = 0
    height: float = -10
    scale: tuple = (1, 1, 1)
    turn: float = 0

    def place(self, district, location, folder, label=None):
        x, y, yaw = location
        return district.place(self.name, *district.t.offset(x, y, yaw, self.forward, self.side), yaw + self.turn, z=self.height, stretch=self.scale, folder=folder, label=label)


INN_PARTS = {
    "House": Piece("Lodge", 0, scale=(1.04, 1.07, 1.08)),
    "Sign": Piece("SignInn", 246, 232, scale=(1.12, 1.12, 1.12), turn=-11),
    "Beacon": Piece("Beacon", 236, -235, scale=(0.71, 0.71, 0.71)),
}


def shop(district, slot, style, fabric):
    # The counter, goods and merchant keep their original scale.
    # 계산대와 진열 상품, 상인의 크기는 유지한다.
    sign = Piece("Sign" + L.SLOT_NAMES[slot], 66, height=32, scale=(0.86, 0.86, 0.86))
    if slot == 0:
        return (Piece("Smithy"), Piece("SmithyPorch"), sign), (359, 325, 363)
    if slot == 4:
        return (Piece("Alchemist"), Piece("ApothecaryPorch"), sign), (369, 311, 349)
    if district.key not in districts.DISTRICTS and style in ("Hearth", "Guild", "Manor", "Inn"):
        style = {1: "Vault", 2: "Dome", 3: "Bastion"}.get(slot, style)
    mesh = require(unreal.load_asset(KIT + style), style)
    bounds = mesh.get_bounding_box()
    span = bounds.max.y - bounds.min.y
    width = min(0.82, 540 / span)
    height = min(0.78, 557 / (bounds.max.z - bounds.min.z))
    body = Piece(style, 241 * (1 - width), scale=(width, width, height))
    awning = Piece("Awning" + fabric, scale=(1, 0.81, 1))
    top = height * (bounds.max.z - bounds.min.z)
    # The front row needs a deeper click box to reach the near edge of the counter.
    # 앞줄 상점은 진열대 앞끝까지 클릭할 수 있도록 선택 영역을 늘린다.
    depth = COUNTER_OFFSET + 54 - SHOP_ORIGIN if slot in (1, 5, 6) else 342
    return (body, awning, sign), (depth, 293, round(max(530, top + 77) / 2))


def shop_light(slot):
    if slot == 0:
        return 321, -59, 143, (255, 89, 24)
    if slot == 4:
        return 319, -131, 187, (73, 248, 226)
    return None


def workshop_effects(district, slot, location, label, existing, apply):
    folder = "Shops/" + L.SLOT_NAMES[slot]
    changed = False
    if shop_light(slot) and label + "_Workbench" not in existing:
        changed = True
        if apply:
            forward, side, height, hue = shop_light(slot)
            light = district.t.light(*district.t.offset(*location, forward, side), height, hue, 13, 271, folder)
            light.set_actor_label(label + "_Workbench")
    if slot == 0:
        for index, side in enumerate((-63, 63)):
            name = label + "_Fire" + str(index)
            if name in existing:
                continue
            require(unreal.load_asset(FIRE), FIRE)
            changed = True
            if apply:
                fire = district.t.fx(FIRE, *district.t.offset(*location, 264, side), 73, 1.18, folder)
                fire.set_actor_label(name)
    return changed


def update_mesh(town, actor, part, location, apply):
    component = actor.static_mesh_component
    mesh = require(unreal.load_asset(KIT + part.name), part.name)
    x, y, yaw = location
    # Preserve the shared origin of each kit. Signs are modelled at eave height.
    # 같은 건물의 메시들은 원점을 공유하며 간판 자체에 처마 높이가 포함돼 있다.
    point = vec(*town.offset(x, y, yaw, part.forward, part.side), part.height)
    scale = vec(*part.scale)
    if (component.static_mesh == mesh and dist(actor.get_actor_location().to_tuple(), point.to_tuple()) < 0.01
            and dist(actor.get_actor_scale3d().to_tuple(), part.scale) < 0.001):
        return False
    if apply:
        component.set_static_mesh(mesh)
        actor.set_actor_location_and_rotation(point, unreal.Rotator(0, 0, yaw + part.turn), False, False)
        actor.set_actor_scale3d(scale)
    return True


def fit_box(town, building, half, apply):
    box = building.get_component_by_class(unreal.BoxComponent)
    center = vec(0, 0, half[2] if building.get_editor_property("inn") else half[2] - 5)
    if box.get_unscaled_box_extent() == vec(*half) and box.get_editor_property("relative_location") == center:
        return False
    if apply:
        box.set_box_extent(vec(*half), False)
        box.set_relative_location(center, False, False)
        town._focus_light(building)
    return True


def update_inn(town, building, actors, apply):
    # TownServices binds the open-air bath and its attendant without an inn facade.
    # 노천탕과 안내인은 TownServices에서 연결하므로 여관 외관을 적용하지 않는다.
    if town.key == "HotSpring":
        return False
    if town.key in kits.KITS:
        kits.KITS[town.key].check_facade(building, 7)
        return fit_box(town, building, kits.KITS[town.key].half(7), apply)
    if town.key == "Cyberpunk":
        neon.check_sign(building, 7)
        return fit_box(town, building, neon.INN_HALF, apply)
    label = building.get_actor_label()
    group = {actor.get_actor_label().removeprefix(label + "_"): actor for actor in building.get_editor_property("highlight_actors")}
    if "Tent" in group:
        group["House"] = group.pop("Tent")
    require({"Npc", "House", "Barrel", "Sign", "Beacon"}.issubset(group), label + " 여관 구성 오류")
    key = actors[label + "_KeyLight"]
    origin = building.get_actor_location()
    location = (origin.x, origin.y, building.get_actor_rotation().yaw)
    changed = fit_box(town, building, INN_HALF, apply)
    for name, part in INN_PARTS.items():
        changed |= update_mesh(town, group[name], part, location, apply)
    if apply and changed:
        group["House"].set_actor_label(label + "_House")
        group["Npc"].set_actor_location(origin + vec(-INN_NPC, 0, -9), False, False)
        key.set_actor_location(origin + vec(-INN_LIGHT[0], -INN_LIGHT[1], INN_LIGHT[2]), False, False)
        barrel = group["Barrel"]
        center, extent = barrel.get_actor_bounds(False)
        target = origin + vec(-INN_BARREL[0], -INN_BARREL[1], extent.z - 10)
        barrel.set_actor_location(barrel.get_actor_location() + (target - center), False, False)
        portraits.frame(building, group["Npc"], residents.resident(town.key, 8), True)
    return changed


def update_shop(district, building, actors, apply):
    slot = building.get_editor_property("slot_index")
    label = building.get_actor_label()
    town = district.t
    if town.key in kits.KITS:
        kits.KITS[town.key].check_facade(building, slot)
        return fit_box(town, building, kits.KITS[town.key].half(slot), apply)
    if town.key == "Cyberpunk":
        neon.check_sign(building, slot)
        return fit_box(town, building, neon.shop_half(slot), apply)
    pivot = building.get_actor_location()
    yaw = building.get_actor_rotation().yaw
    location = (*town.offset(pivot.x, pivot.y, yaw, -SHOP_ORIGIN, 0), yaw)
    style, fabric = district.shop_style(slot)
    parts, half = shop(district, slot, style, fabric)
    # Match only generated shop meshes, leaving independently placed props and NPC attachments intact.
    # 생성된 상점 메시만 찾아 별도로 배치한 소품과 NPC 부착물은 유지한다.
    group = L.GENERATED + "/Shops/" + L.SLOT_NAMES[slot]
    found = {}
    for actor in building.get_editor_property("highlight_actors"):
        if isinstance(actor, unreal.StaticMeshActor) and str(actor.get_folder_path()) == group:
            path = actor.static_mesh_component.static_mesh.get_path_name().split(".")[0]
            if path.startswith(KIT):
                found.setdefault(path.removeprefix(KIT), []).append(actor)
    changed = fit_box(town, building, half, apply)
    for part, original in zip(parts, (style, "Awning" + fabric, parts[2].name)):
        candidates = [actor for name in {part.name, original} for actor in found.get(name, [])]
        require(len(candidates) == 1, label + " 외관 메시 확인 필요 " + original + " " + str(list(found)))
        if update_mesh(town, candidates[0], part, location, apply):
            changed = True
            if apply:
                candidates[0].set_actor_label(label + "_" + part.name)
    changed |= workshop_effects(district, slot, location, label, actors, apply)
    return changed


def clear_inn_entrance(district, actors, apply):
    if district.key == "Mushroom":
        moved = []
        positions = {(x, old_y): y for (x, y, _, _), old_y in zip(INN_MUSHROOMS, (467, 294))}
        for actor in actors:
            if str(actor.get_folder_path()) != L.GENERATED + "/Caps" or not isinstance(actor, unreal.StaticMeshActor):
                continue
            point = actor.get_actor_location()
            offset = positions.get((point.x, abs(point.y)))
            if offset is None or actor.static_mesh_component.static_mesh.get_name() != "SM_Mushroom":
                continue
            moved.append(actor.get_actor_label())
            if apply:
                actor.set_actor_location(vec(point.x, offset if point.y > 0 else -offset, point.z), False, False)
        require(len(moved) in (0, 4), district.key + " 여관 앞 버섯 배치 확인 필요 " + str(moved))
        return moved
    # Shift only the original paired braziers, keeping their fire and light centred on the bowls.
    # 원래 입구에 있던 화로 한 쌍만 불꽃과 조명이 그릇 중앙에 오도록 함께 옮긴다.
    if district.key not in ("Lava", "OrcTribe", "DwarfMine"):
        return []
    moved = []
    for actor in actors:
        folder = str(actor.get_folder_path())
        if folder == L.GENERATED + "/Forge" and isinstance(actor, unreal.StaticMeshActor):
            point, _ = actor.get_actor_bounds(False)
        elif folder in (L.GENERATED + "/FX", L.GENERATED + "/Lights") and isinstance(actor, (unreal.NiagaraActor, unreal.PointLight)):
            point = actor.get_actor_location()
        else:
            continue
        if abs(point.x + 1300) > 1 or abs(abs(point.y) - 308) > 1:
            continue
        moved.append(actor.get_actor_label())
        if apply:
            shift = (BRAZIER_OFFSET - 308) * (1 if point.y > 0 else -1)
            actor.set_actor_location(actor.get_actor_location() + vec(0, shift, 0), False, False)
    require(len(moved) in (0, 6), district.key + " 입구 화로와 조명 배치 확인 필요 " + str(moved))
    return moved


def update(district, apply):
    all_actors = L.ACTORS.get_all_level_actors()
    actors = {actor.get_actor_label(): actor for actor in all_actors}
    changed = clear_inn_entrance(district, all_actors, apply)
    for actor in all_actors:
        if not isinstance(actor, unreal.TownBuilding):
            continue
        if actor.get_editor_property("inn"):
            edited = update_inn(district.t, actor, actors, apply)
        elif (actor.get_editor_property("departure") or actor.get_editor_property("quest_giver")
                or actor.get_editor_property("village_chief")):
            continue
        else:
            edited = update_shop(district, actor, actors, apply)
        if edited:
            changed.append(actor.get_actor_label())
    if apply and changed:
        screen = district.t.check_screen()
        require(not screen["problems"], district.key + " " + str(screen["problems"]))
        district.t.report["screen"] = screen
    district.t.report["fronts"] = changed
    return bool(changed)
