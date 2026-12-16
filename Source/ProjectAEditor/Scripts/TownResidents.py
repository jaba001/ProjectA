from typing import NamedTuple

import TownThemeLib as L
import unreal
from TownThemeLib import ACTORS, require, vec

WARDROBE = "/Game/User_JeHoon/Town/Wardrobe/SM_"
VILLAGERS = {
    "worker": "primitive1_1", "huntress": "primitive2_1", "elder": "primitive3_1", "seer": "primitive4_1", "herbalist": "primitive4_2",
    "weaver": "primitive5_1", "pale": "primitive5_2", "scrapper": "orc", "brute": "barbarian",
}
CATS = {"tabby": "Rd", "blackCat": "Bk", "silverCat": "Gr", "tuxedo": "BkWh"}
TURTLES = {"reef": "Gn", "lagoon": "Bl", "coral": "Rd", "sunrise": "Ye"}
CLOAKS = {"sand": 1, "jade": 2, "raven": 3, "night": 4}


class Look(NamedTuple):
    body: str
    hat: str | None = None
    mantle: str | None = None
    robe: str | None = None


# Quest giver followed by the seven slots in L.SLOT_NAMES order.
# 퀘스트 담당자 다음에 무기·투구·액세서리·갑옷·물약·장갑·신발 상인 순으로 둔다.
ROSTERS = {
    "Clockwork": (
        Look("dwarf", "Horologist", "Sea"), Look("worker", "Lenses", "Ash"), Look("knight", "Horologist", "Ash"), Look("weaver", "Lenses", "Sea"),
        Look("warrior", "Lamp"), Look("elder", "Horologist", "Pine"), Look("dwarf", "Lenses"), Look("huntress", "Lamp", "Ash"),
    ),
    "TurtleShell": (
        Look("reef"), Look("elder", "Captain", "Sea"), Look("lagoon"), Look("sunrise"),
        Look("viking", None, "Sea"), Look("coral"), Look("worker", "Reed", "Sea"), Look("huntress", "Captain", "Snow"),
    ),
    "WorldTree": (
        Look("seer", None, "Pine", "Briar"), Look("jade"), Look("warrior", "Laurel", "Pine"), Look("weaver", "Bloom", "Pine"),
        Look("golem"), Look("herbalist", "Laurel", "Leaf"), Look("worker", "Laurel", "Sea"), Look("huntress", "Harvest", "Pine"),
    ),
    "PopupBook": (
        Look("weaver", "Folio", "Leaf", "Leaf"), Look("warrior", "Folio", "Royal"), Look("knight", "Plume", "Rose"), Look("huntress", "Folio", "Leaf"),
        Look("worker", "Folio", "Rose"), Look("elder", "Star", "Leaf"), Look("herbalist", "Folio", "Royal"), Look("dwarf", "Folio", "Ash"),
    ),
    "ThiefAlley": (
        Look("raven"), Look("night"), Look("warrior", "Rook", "Ash"), Look("dwarf", "Lenses", "Rose"),
        Look("sand"), Look("pale", "Rook", "Void"), Look("worker", "Rook", "Rose"), Look("jade"),
    ),
    "Abyss": (
        Look("pale", "Oracle", "Void", "Void"), Look("bones", "Oracle", "Ash"), Look("night"), Look("weaver", "Thorn", "Void"),
        Look("skeleton", None, "Void"), Look("herbalist", "Oracle", "Night"), Look("wolf"), Look("raven"),
    ),
    "Capital": (
        Look("worker", "Regent", "Royal", "Royal"), Look("knight", "Plume", "Royal"), Look("warrior", "Sun", "Rose"), Look("weaver", "Regent", "Snow"),
        Look("viking", None, "Royal"), Look("elder", "Sun", "Royal"), Look("huntress", "Plume", "Royal"), Look("herbalist", "Bloom", "Rose"),
    ),
    "Colosseum": (
        Look("warrior", "Champion", "Rose"), Look("brute"), Look("orc", "Champion"), Look("huntress", "Laurel", "Rose"),
        Look("knight", "Champion"), Look("elder", "Laurel", "Snow"), Look("dwarf", "Champion"), Look("viking", None, "Rose"),
    ),
    "Circus": (
        Look("huntress", "Ringmaster", "Rose", "Wine"), Look("dwarf", "Jester", "Sea"), Look("worker", "Ringmaster", "Royal"), Look("weaver", "Jester", "Rose"),
        Look("orc", "Jester"), Look("herbalist", "Dusk", "Void"), Look("warrior", "Jester", "Night"), Look("elder", "Ringmaster", "Sea"),
    ),
    "Sanctuary": (
        Look("herbalist", "Pontiff", "Chapel", "Chapel"), Look("knight", "Sun", "Chapel"), Look("warrior", "Plume", "Snow"), Look("weaver", "Laurel", "Chapel"),
        Look("viking", None, "Chapel"), Look("elder", "Pontiff", "Snow"), Look("huntress", "Laurel", "Sea"), Look("worker", "Pontiff", "Chapel"),
    ),
    "MageTower": (
        Look("elder", "Astral", "Void", "Star"), Look("night"), Look("knight", "Astral", "Night"), Look("weaver", "Star", "Void"),
        Look("golem"), Look("herbalist", "Astral", "Void"), Look("worker", "Dusk", "Night"), Look("huntress", "Astral", "Royal"),
    ),
    "WheatField": (
        Look("worker", "Harvest", "Pine"), Look("dwarf", "Lenses"), Look("warrior", "Plume", "Rose"), Look("weaver", "Bloom", "Pine"),
        Look("knight", None, "Ash"), Look("herbalist", "Harvest", "Pine"), Look("huntress", "Bloom", "Rose"), Look("elder", "Harvest"),
    ),
    "Mushroom": (
        Look("herbalist", "Scarlet", "Pine"), Look("dwarf", "Honey"), Look("elder", "Scarlet", "Pine"), Look("weaver", "Honey", "Sea"),
        Look("warrior", "Scarlet", "Ash"), Look("huntress", "Scarlet", "Pine"), Look("worker", "Honey", "Pine"), Look("jade"),
    ),
    "CherryBlossom": (
        Look("huntress", "Bloom", "Rose", "Wine"), Look("warrior", "Reed", "Rose"), Look("warrior", "Plume", "Rose"), Look("weaver", "Bloom", "Rose"),
        Look("knight", None, "Rose"), Look("herbalist", "Bloom", "Snow"), Look("worker", "Reed", "Rose"), Look("elder", "Bloom", "Sea"),
    ),
    "Bamboo": (
        Look("elder", "Reed", "Pine", "Briar"), Look("warrior", "Reed", "Ash"), Look("warrior", None, "Pine"), Look("huntress", "Reed", "Sea"),
        Look("jade"), Look("herbalist", "Reed", "Pine"), Look("weaver", "Harvest", "Pine"), Look("worker", "Reed"),
    ),
    "HotSpring": (
        Look("viking", None, "Snow"), Look("elder", "Frost", "Ash"), Look("dwarf", "Frost"), Look("huntress", "Frost", "Sea"),
        Look("warrior", None, "Snow"), Look("herbalist", "Frost", "Snow"), Look("weaver", "Bloom", "Snow"), Look("worker", "Frost", "Pine"),
    ),
    "Lava": (
        Look("dwarf", "Lamp"), Look("dwarf", "Lenses"), Look("knight", None, "Ash"), Look("worker", "Lamp", "Ash"),
        Look("golem"), Look("hooded", None, "Rose"), Look("warrior", "Lenses", "Ash"), Look("dwarf", "Plume"),
    ),
    "DesertOasis": (
        Look("herbalist", "Wrap", "Sea", "Tide"), Look("sand"), Look("worker", "Wrap", "Ash"), Look("huntress", "Sun", "Sea"),
        Look("warrior", "Wrap", "Sea"), Look("elder", "Wrap", "Snow"), Look("weaver", "Wrap", "Rose"), Look("knight", "Wrap", "Sea"),
    ),
    "Glacier": (
        Look("knight", "Ice", "Snow"), Look("viking"), Look("dwarf", "Frost"), Look("weaver", "Ice", "Snow"),
        Look("warrior", "Frost", "Ash"), Look("elder", "Frost", "Night"), Look("huntress", "Frost", "Snow"), Look("wolf"),
    ),
    "SaltLake": (
        Look("weaver", "Ice", "Sea", "Tide"), Look("warrior", "Wrap", "Sea"), Look("warrior", "Ice", "Ash"), Look("huntress", "Bloom", "Snow"),
        Look("sand"), Look("herbalist", "Ice", "Sea"), Look("worker", "Wrap", "Snow"), Look("elder", "Harvest", "Sea"),
    ),
    "DwarfMine": (
        Look("dwarf", "Lamp", "Ash"), Look("dwarf", "Lenses"), Look("dwarf", "Lamp"), Look("dwarf", "Sun", "Rose"),
        Look("dwarf", None, "Ash"), Look("dwarf", "Briar", "Pine"), Look("dwarf", "Lenses", "Sea"), Look("dwarf", "Harvest"),
    ),
    "GoblinJunk": (
        Look("scrapper", "Lenses"), Look("dwarf", "Lamp"), Look("scrapper", "Lamp"), Look("worker", "Lenses", "Ash"),
        Look("orc", "Lenses"), Look("scrapper", "Briar"), Look("warrior", "Lenses", "Sea"), Look("scrapper", "Plume"),
    ),
    "OrcTribe": (
        Look("orc", "Bone"), Look("orc", "Lenses"), Look("orc", "Bone"), Look("orc", "Plume"),
        Look("troll"), Look("orc", "Briar"), Look("orc"), Look("orc", "Lamp"),
    ),
    "Cat": (
        Look("tabby"), Look("tuxedo"), Look("silverCat"), Look("tabby"),
        Look("tabby"), Look("silverCat"), Look("blackCat"), Look("tabby"),
    ),
    "Skeleton": (
        Look("bones", "Bone", "Night"), Look("skeleton"), Look("bones", "Lamp", "Ash"), Look("bones", "Sun", "Rose"),
        Look("skeleton", None, "Ash"), Look("bones", "Dusk", "Night"), Look("bones", "Thorn"), Look("skeleton", None, "Pine"),
    ),
    "Giant": (
        Look("troll"), Look("brute"), Look("orc"), Look("warrior", "Sun", "Ash"),
        Look("golem"), Look("hooded", None, "Pine"), Look("orc", "Lenses"), Look("viking"),
    ),
    "Witch": (
        Look("herbalist", "Briar", "Pine", "Briar"), Look("jade"), Look("hooded", None, "Pine"), Look("weaver", "Dusk", "Night"),
        Look("night"), Look("elder", "Briar", "Pine"), Look("huntress", "Briar", "Sea"), Look("raven"),
    ),
    "Crystal": (
        Look("weaver", "Star", "Night", "Star"), Look("dwarf", "Lamp"), Look("knight", "Ice", "Night"), Look("huntress", "Thorn", "Night"),
        Look("golem"), Look("herbalist", "Star", "Sea"), Look("worker", "Ice", "Night"), Look("sand"),
    ),
    "MagicSchool": (
        Look("elder", "Star", "Night", "Star"), Look("warrior", "Plume", "Night"), Look("warrior", "Star", "Ash"), Look("weaver", "Star", "Sea"),
        Look("knight", None, "Night"), Look("herbalist", "Dusk", "Rose"), Look("worker", "Plume", "Night"), Look("huntress", "Star", "Rose"),
    ),
    "Moonlight": (
        Look("seer", None, "Snow", "Moon"), Look("night"), Look("knight", "Ice", "Night"), Look("weaver", "Ice", "Night"),
        Look("golem"), Look("elder", "Star", "Snow"), Look("huntress", "Thorn", "Sea"), Look("raven"),
    ),
    "Vampire": (
        Look("pale", "Thorn", "Rose", "Wine"), Look("raven"), Look("knight", "Thorn", "Rose"), Look("weaver", "Dusk", "Rose"),
        Look("night"), Look("pale", "Dusk", "Rose"), Look("bones", None, "Rose"), Look("wolf"),
    ),
    "Spider": (
        Look("seer", None, "Night", "Star"), Look("night"), Look("bones", "Thorn", "Night"), Look("pale", "Dusk", "Night"),
        Look("skeleton", None, "Night"), Look("herbalist", "Dusk", "Pine"), Look("raven"), Look("wolf"),
    ),
    "DragonBones": (
        Look("seer"), Look("warrior", "Bone", "Ash"), Look("skeleton", None, "Ash"), Look("herbalist", "Bone", "Rose"),
        Look("brute"), Look("hooded", None, "Ash"), Look("worker", "Bone", "Rose"), Look("wolf"),
    ),
    "PirateHarbor": (
        Look("elder", "Captain", "Sea"), Look("viking"), Look("dwarf", "Lenses"), Look("huntress", "Captain", "Rose"),
        Look("warrior", "Captain", "Sea"), Look("herbalist", "Plume", "Sea"), Look("worker", "Lenses", "Sea"), Look("weaver", "Captain"),
    ),
    "WaterCity": (
        Look("weaver", "Captain", "Sea", "Tide"), Look("warrior", "Captain", "Sea"), Look("viking", None, "Sea"), Look("herbalist", "Bloom", "Sea"),
        Look("knight", None, "Sea"), Look("elder", "Wrap", "Sea"), Look("huntress", "Harvest", "Sea"), Look("worker", "Captain"),
    ),
    "KnightFortress": (
        Look("knight", "Sun", "Rose"), Look("warrior", None, "Ash"), Look("viking"), Look("warrior", "Plume", "Rose"),
        Look("knight", None, "Rose"), Look("elder", "Plume", "Snow"), Look("dwarf", "Lenses"), Look("huntress", "Plume", "Ash"),
    ),
    "Caravan": (
        Look("worker", "Wrap", "Rose"), Look("warrior", "Wrap", "Ash"), Look("dwarf", "Plume"), Look("weaver", "Wrap", "Rose"),
        Look("sand"), Look("elder", "Harvest", "Rose"), Look("huntress", "Wrap", "Pine"), Look("warrior", "Reed"),
    ),
    "Festival": (
        Look("huntress", "Plume", "Rose"), Look("warrior", "Plume", "Rose"), Look("worker", "Honey", "Rose"), Look("weaver", "Bloom", "Rose"),
        Look("warrior", "Plume", "Sea"), Look("herbalist", "Scarlet", "Rose"), Look("dwarf", "Plume"), Look("elder", "Bloom", "Pine"),
    ),
    "SkyIsland": (
        Look("weaver", "Ice", "Snow", "Moon"), Look("knight", None, "Snow"), Look("warrior", "Ice", "Sea"), Look("elder", "Star", "Snow"),
        Look("warrior", "Plume", "Snow"), Look("herbalist", "Star", "Sea"), Look("huntress", "Bloom", "Snow"), Look("sand"),
    ),
    "TreasureChest": (
        Look("dwarf", "Sun", "Rose"), Look("knight", None, "Ash"), Look("dwarf", "Lamp"), Look("weaver", "Sun", "Rose"),
        Look("warrior", "Sun", "Ash"), Look("elder", "Plume", "Rose"), Look("dwarf", "Lenses"), Look("warrior", "Plume", "Rose"),
    ),
}


def source(body):
    if body in TURTLES:
        return L.CREATURE_DIR + "/Meshes/Turtle/SK_Turtle_Body", L.CREATURE_DIR + "/Animations/Turtle/A_Turtle_idle"
    if body in CATS:
        return L.CREATURES["cat"]
    if body in CLOAKS:
        return "/Game/Assassin/Mesh/SKM_Assassin_Skin" + str(CLOAKS[body]), "/Game/Assassin/Animation/Anim_Assassin_idle1"
    if body == "wolf":
        return "/Game/Fantasy_Pack/Characters/Werewolf/Mesh/SK_Werewolf_Full_01", L.IDLE_HUMAN
    if body == "bones":
        return L.NPC["skeleton"] + "_Body", L.IDLES["/Game/Skeleton_Guard/Demoscene_UE4/Mesh/UE4_Mannequin_Skeleton"]
    path = L.NPC[VILLAGERS.get(body, body)]
    mesh = require(unreal.load_asset(path), path)
    skeleton = mesh.get_editor_property("skeleton").get_path_name().split(".")[0]
    return path, L.IDLES[skeleton]


# Bone-local frames measured at the start of each pack's idle. A newly swapped mesh can still report the previous pose.
# 팩별 대기 동작 첫 프레임에서 측정한 뼈 기준축이다. 메시 교체 직후에는 이전 인물의 자세가 남을 수 있다.
HUMAN = {"pelvis": (-90.52, -23.35, 89.49), "head": (-91.41, -2.22, 90.49), "spine_03": (-86.62, -18.96, 79.73)}
FANTASY = {"head": (-92.26, 3.12, 71.56), "spine_03": (-92.56, -18.23, 79.97)}
ORC_HEAD = "CATRigHub002Bone001"


def accessory(actor, name, socket, forward, height, size):
    component = actor.skeletal_mesh_component
    require(component.does_socket_exist(socket), name + " " + socket)
    unit = 1
    if socket == ORC_HEAD:
        rotation = unreal.Rotator(86.03, 0.22, -24.58)
        unit = 1 / 2.54
    else:
        frames = FANTASY if component.get_skinned_asset().get_path_name().startswith("/Game/Fantasy_Pack/") else HUMAN
        rotation = unreal.Rotator(*frames[socket])
    point = (rotation.get_forward_vector() * forward + rotation.get_up_vector() * height) * unit
    piece = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, actor.get_actor_location(), unreal.Rotator())
    piece.set_actor_label(actor.get_actor_label() + "_" + name)
    piece.set_folder_path(actor.get_folder_path())
    part = piece.static_mesh_component
    part.set_mobility(unreal.ComponentMobility.MOVABLE)
    part.set_static_mesh(require(unreal.load_asset(WARDROBE + name), name))
    part.set_collision_profile_name("NoCollision")
    part.set_editor_property("can_ever_affect_navigation", False)
    radius = unit * size
    rule = unreal.AttachmentRule.KEEP_RELATIVE
    require(piece.attach_to_component(component, socket, rule, rule, rule, False), name)
    transform = unreal.Transform(location=point, rotation=rotation, scale=vec(radius, radius, radius))
    piece.set_actor_relative_transform(transform, False, True)
    return piece


def tailor(person, look):
    parts = []
    if look.hat:
        socket = "head"
        forward, height, size = 2.4, 12.1, 1.04
        if look.body in ("orc", "scrapper"):
            socket = ORC_HEAD
            forward, height, size = 12, 16.8, 1.38
        elif look.body == "dwarf":
            forward, height, size = 3, 11.6, 1.16
        elif look.body == "bones":
            forward, height, size = 1.5, 12, 1.03
        parts.append(accessory(person, "Hat" + look.hat, socket, forward, height, size))
    if look.mantle:
        forward, height, size = 4, 8, 1.01
        if look.body == "dwarf":
            forward, height, size = 2, 1, 1.35
        elif look.body in ("knight", "viking", "warrior"):
            forward, height, size = 2, 7, 1.14
        elif look.body in ("bones", "skeleton"):
            forward, height, size = 7, 6, 0.94
        parts.append(accessory(person, "Mantle" + look.mantle, "spine_03", forward, height, size))
    if look.robe:
        parts.append(accessory(person, "Robe" + look.robe, "pelvis", 3, 0, 1))
    return parts


def perch(person, position, facing, index):
    # A low bench keeps animal merchants behind the goods with their faces above the counter.
    # 낮은 발판으로 동물 상인의 발은 상품 뒤에 두고 얼굴은 진열대 위로 올린다.
    back = facing.get_forward_vector()
    base = position - back * 51
    if index == 1:
        base += facing.get_right_vector() * 46
    seat = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, base, unreal.Rotator(0, 0, facing.yaw + 90))
    seat.set_actor_label(person.get_actor_label() + "_Perch")
    seat.set_folder_path(person.get_folder_path())
    seat.static_mesh_component.set_static_mesh(require(unreal.load_asset("/Game/User_JeHoon/Town/Architecture/SM_Counter"), "동물 발판"))
    seat.static_mesh_component.set_collision_profile_name("NoCollision")
    seat.set_actor_scale3d(vec(0.53, 1.67, 0.94))
    person.set_actor_location(base + vec(0, 0, 82), False, True)
    return seat


def focus_quest(building, town):
    camera = building.get_component_by_class(unreal.CameraComponent)
    eye = vec(568, 0, 210)
    target = vec(0, 0, 101 if town.key in ("Cat", "TurtleShell") else 144)
    camera.set_editor_property("field_of_view", 64 if town.key in ("Giant", "OrcTribe", "Moonlight", "Spider", "DragonBones") else 60)
    camera.set_relative_location(eye, False, False)
    camera.set_relative_rotation(L.look_rotation(eye, target), False, False)
    # The hover light switches off when entering the quest view. Keep a soft key within the plaza.
    # 퀘스트 화면에 들어가면 호버 조명이 꺼지므로 광장 안쪽에 부드러운 인물 조명을 둔다.
    if town.key != "Cat":
        point = building.get_actor_transform().transform_location(vec(202, 82, 277))
        tint = (208, 224, 255) if town.key in ("Moonlight", "Spider", "Glacier", "Crystal", "SkyIsland") else (255, 222, 179)
        key_light = town.light(*point.to_tuple(), tint, 24, 370, "Quest")
        key_light.set_actor_label(town.key + "_QuestNpc_KeyLight")


def turtle_shell(person, color, animation, start, rate):
    # Body and shell share the same skeleton and animation phase.
    # 몸체와 등껍질이 같은 스켈레톤과 대기 자세의 재생 시점을 공유한다.
    path = L.CREATURE_DIR + "/Meshes/Turtle/ModularParts/SK_Turtle_Shell_01"
    shell = ACTORS.spawn_actor_from_class(unreal.SkeletalMeshActor, person.get_actor_location(), person.get_actor_rotation())
    shell.set_actor_label(person.get_actor_label() + "_Shell")
    shell.set_folder_path(person.get_folder_path())
    component = shell.skeletal_mesh_component
    mesh = require(unreal.load_asset(path), path)
    require(mesh.get_editor_property("skeleton") == animation.get_editor_property("skeleton"), path)
    component.set_skinned_asset_and_update(mesh, True)
    component.override_animation_data(animation, True, True, start, rate)
    for part, slot in [("Body", person.skeletal_mesh_component), ("Shell", component)]:
        material = L.CREATURE_DIR + "/Materials/Instances/Turtle/MI_Turtle_" + part + "_" + color
        slot.set_material(0, require(unreal.load_asset(material), material))
    rule = unreal.AttachmentRule.SNAP_TO_TARGET
    require(shell.attach_to_actor(person, "None", rule, rule, rule, False), path)
    return shell


def dress(person, key, index):
    look = ROSTERS[key][index]
    path, idle = source(look.body)
    mesh = require(unreal.load_asset(path), path)
    animation = require(unreal.load_asset(idle), idle)
    require(mesh.get_editor_property("skeleton") == animation.get_editor_property("skeleton"), path + " " + idle)
    component = person.skeletal_mesh_component
    component.set_editor_property("override_materials", [])
    component.set_skinned_asset_and_update(mesh, True)
    variant = (index * 7 + sum(map(ord, key))) % 11
    start, rate = animation.get_play_length() * variant / 11, 0.91 + 0.017 * variant
    component.override_animation_data(animation, True, True, start, rate)
    scale = {"troll": 0.87, "golem": 0.97, "scrapper": 0.92, "dwarf": 0.97, "orc": 1.02, "bones": 1.04}.get(look.body, 1.02)
    if key == "Giant" and look.body != "golem":
        scale *= 1.09
    parts = []
    if look.body in CATS:
        color = L.CREATURE_DIR + "/Materials/Instances/Cat/MI_Cat_" + CATS[look.body]
        component.set_material(0, require(unreal.load_asset(color), color))
        scale = 0.83 if index else 0.97
        if index:
            facing = unreal.Rotator(0, 0, person.get_actor_rotation().yaw + 90)
            parts.append(perch(person, person.get_actor_location(), facing, index))
    if look.body in TURTLES:
        scale = 0.79 if index else 1.26
        if index:
            facing = unreal.Rotator(0, 0, person.get_actor_rotation().yaw + 90)
            parts.append(perch(person, person.get_actor_location(), facing, index))
        parts.append(turtle_shell(person, TURTLES[look.body], animation, start, rate))
    if index == 0:
        scale *= 1.33
    person.set_actor_scale3d(vec(scale, scale, scale))
    return parts + tailor(person, look)


def spawn(town, index, x, y, facing):
    slot = index - 1
    label = town.key + (f"_Slot{slot}_Keeper" if index else "_QuestNpc")
    group = "Shops/" + L.SLOT_NAMES[slot] if index else "Quest"
    location = vec(x, y, -9 if index else 0)
    person = ACTORS.spawn_actor_from_class(unreal.SkeletalMeshActor, location, unreal.Rotator(0, 0, facing - 90))
    person.set_actor_label(label)
    person.set_folder_path(L.GENERATED + "/" + group)
    parts = dress(person, town.key, index)
    town.count += 1 + len(parts)
    return person, parts
