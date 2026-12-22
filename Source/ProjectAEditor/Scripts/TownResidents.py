import unreal

import TownThemeLib as L
import TownHumanResidents as humans
from TownThemeLib import ACTORS, require, vec

CATS = {"tabby": "Rd", "blackCat": "Bk", "silverCat": "Gr", "tuxedo": "BkWh"}
TURTLES = {"reef": "Gn", "lagoon": "Bl", "coral": "Rd", "sunrise": "Ye"}
CLOAKS = {"sand": 1, "jade": 2, "raven": 3, "night": 4}


# Quest giver, seven merchants in slot order, then the innkeeper. Original sets keep their own idle and materials.
# 퀘스트 담당자, 슬롯 순서의 상인 일곱 명, 여관 주인 순이다. 원본 세트는 팩의 동작과 재질을 유지한다.
ROSTERS = {
    "WheatField": ("Harvest", "Smith", "Helmer", "Lapidary", "Armorer", "Elixir", "Sewing", "Tanner", "Hearth"),
    "Mushroom": ("Briar", "Smith", "Helmer", "Jade", "Armorer", "Morel", "Velvet", "Tracker", "Honey"),
    "WorldTree": ("Briar", "jade", "Helmer", "Jade", "golem", "Fern", "Sewing", "Tracker", "Honey"),
    "CherryBlossom": ("Blossom", "Smith", "Helmer", "Jade", "Armorer", "Fern", "Velvet", "Tracker", "TeaHouse"),
    "Bamboo": ("Sage", "Smith", "Helmer", "Jade", "jade", "Fern", "Sewing", "Tanner", "TeaHouse"),
    "HotSpring": ("North", "Smith", "Helmer", "Pearl", "Armorer", "Frost", "Weaver", "Furrier", "SnowInn"),
    "Lava": ("Mechanic", "Smith", "Helmer", "Goldsmith", "golem", "Cinder", "Quartermaster", "Tanner", "Tavern"),
    "DesertOasis": ("Nomad", "sand", "Helmer", "Goldsmith", "Armorer", "Coral", "Weaver", "Tracker", "Quayside"),
    "Glacier": ("Luna", "North", "Helmer", "Amethyst", "Armorer", "Frost", "Weaver", "wolf", "SnowInn"),
    "SaltLake": ("Scholar", "Smith", "Helmer", "Pearl", "sand", "Coral", "Weaver", "Furrier", "Quayside"),
    "DwarfMine": ("dwarf", "dwarf", "Mechanic", "dwarf", "dwarf", "Cinder", "dwarf", "dwarf", "dwarf"),
    "GoblinJunk": ("Mechanic", "dwarf", "orc", "Goldsmith", "troll", "Cinder", "warrior", "Tanner", "Tavern"),
    "OrcTribe": ("orc", "orc", "barbarian", "orc", "troll", "hooded", "orc", "barbarian", "orc"),
    "Cat": ("tabby", "tuxedo", "silverCat", "tabby", "tabby", "silverCat", "blackCat", "tabby", "MoonInn"),
    "Skeleton": ("skeleton", "skeleton", "skeleton", "skeleton", "skeleton", "skeleton", "skeleton", "skeleton", "skeleton"),
    "Giant": ("troll", "barbarian", "orc", "Goldsmith", "golem", "hooded", "warrior", "viking", "troll"),
    "Witch": ("Fern", "jade", "hooded", "Amethyst", "night", "Hemlock", "Velvet", "raven", "MoonInn"),
    "Crystal": ("Magus", "Smith", "Helmer", "Amethyst", "golem", "Frost", "Weaver", "sand", "SnowInn"),
    "MagicSchool": ("Dean", "Smith", "Helmer", "Lapidary", "Armorer", "Elixir", "Sewing", "Tracker", "Hearth"),
    "Clockwork": ("Mechanic", "Smith", "Quartermaster", "Lapidary", "Armorer", "Cinder", "Weaver", "Tanner", "Tavern"),
    "Moonlight": ("Luna", "night", "Helmer", "Amethyst", "golem", "Frost", "Velvet", "raven", "MoonInn"),
    "Vampire": ("Baron", "raven", "Helmer", "Amethyst", "night", "Hemlock", "skeleton", "wolf", "MoonInn"),
    "Spider": ("Magus", "night", "skeleton", "Amethyst", "Armorer", "Hemlock", "raven", "wolf", "MoonInn"),
    "Abyss": ("Baron", "skeleton", "night", "Amethyst", "golem", "Hemlock", "wolf", "raven", "MoonInn"),
    "DragonBones": ("hooded", "Smith", "skeleton", "Goldsmith", "barbarian", "Cinder", "Tanner", "wolf", "Tavern"),
    "PirateHarbor": ("Captain", "North", "Helmer", "Pearl", "Armorer", "Coral", "Weaver", "Tanner", "Quayside"),
    "WaterCity": ("Captain", "Smith", "Helmer", "Pearl", "Armorer", "Coral", "Sewing", "Tracker", "Quayside"),
    "KnightFortress": ("Guard", "Smith", "Helmer", "Goldsmith", "Armorer", "Cinder", "Quartermaster", "Tanner", "Tavern"),
    "Caravan": ("Nomad", "Smith", "Helmer", "Goldsmith", "sand", "Fern", "Velvet", "Tanner", "Hearth"),
    "Festival": ("Blossom", "Smith", "Helmer", "Jade", "Armorer", "Morel", "Quartermaster", "Tracker", "TeaHouse"),
    "SkyIsland": ("Luna", "Smith", "Quartermaster", "Pearl", "golem", "Frost", "Sewing", "sand", "SnowInn"),
    "TreasureChest": ("Regent", "Smith", "Mechanic", "Goldsmith", "Armorer", "Cinder", "Velvet", "Tracker", "Hearth"),
    "TurtleShell": ("reef", "Captain", "lagoon", "sunrise", "Armorer", "coral", "Weaver", "Tracker", "Quayside"),
    "PopupBook": ("Scholar", "Smith", "Helmer", "Lapidary", "Armorer", "Morel", "Sewing", "Tanner", "Hearth"),
    "ThiefAlley": ("raven", "night", "Helmer", "Goldsmith", "sand", "Hemlock", "Velvet", "jade", "Tavern"),
    "Capital": ("Regent", "Smith", "Helmer", "Lapidary", "Armorer", "Elixir", "Velvet", "Tanner", "Hearth"),
    "Colosseum": ("Guard", "barbarian", "orc", "Goldsmith", "Armorer", "Cinder", "Quartermaster", "Tanner", "Tavern"),
    "Circus": ("Ringmaster", "Smith", "Helmer", "Jade", "orc", "Morel", "Sewing", "Tracker", "Hearth"),
    "Sanctuary": ("Abbot", "Smith", "Helmer", "Pearl", "Armorer", "Frost", "Sewing", "Tanner", "TeaHouse"),
    "MageTower": ("Magus", "night", "Helmer", "Amethyst", "golem", "Elixir", "Weaver", "raven", "MoonInn"),
    "Cyberpunk": ("Mechanic", "night", "Quartermaster", "Amethyst", "Armorer", "Frost", "Velvet", "Tracker", "MoonInn"),
    "WhiteOrbit": ("Luna", "Mechanic", "Quartermaster", "Pearl", "Armorer", "Frost", "Coral", "Tracker", "Hearth"),
}


def source(body):
    if body in humans.PEOPLE:
        return humans.PEOPLE[body].leader()
    if body in TURTLES:
        return L.CREATURE_DIR + "/Meshes/Turtle/SK_Turtle_Body", L.CREATURE_DIR + "/Animations/Turtle/A_Turtle_idle"
    if body in CATS:
        return L.CREATURES["cat"]
    if body in CLOAKS:
        return "/Game/Assassin/Mesh/SKM_Assassin_Skin" + str(CLOAKS[body]), "/Game/Assassin/Animation/Anim_Assassin_idle1"
    if body == "wolf":
        return "/Game/Fantasy_Pack/Characters/Werewolf/Mesh/SK_Werewolf_Full_01", L.IDLE_HUMAN
    path = L.NPC[body]
    mesh = require(unreal.load_asset(path), path)
    skeleton = mesh.get_editor_property("skeleton").get_path_name().split(".")[0]
    return path, L.IDLES[skeleton]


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


def assets(body):
    path, idle = source(body)
    mesh = require(unreal.load_asset(path), path)
    animation = require(unreal.load_asset(idle), idle)
    if body not in humans.PEOPLE:
        require(mesh.get_editor_property("skeleton") == animation.get_editor_property("skeleton"), path + " " + idle)
    return mesh, animation


def resident(key, index):
    return "Elder" if index == 9 else ROSTERS[key][index]


def dress(person, key, index):
    body = resident(key, index)
    mesh, animation = assets(body)
    component = person.skeletal_mesh_component
    component.set_editor_property("override_materials", [])
    component.set_skinned_asset_and_update(mesh, True)
    variant = (index * 7 + sum(map(ord, key))) % 11
    start, rate = animation.get_play_length() * variant / 11, 0.91 + 0.017 * variant
    component.override_animation_data(animation, True, True, start, rate)
    scale = {"troll": 0.87, "golem": 0.97, "dwarf": 0.97, "orc": 1.02}.get(body, 1.02)
    if index == 8:
        scale = 1.05
    elif index == 9:
        scale = 1.34
    elif key == "Giant" and body != "golem":
        scale *= 1.09
    humans.bake(person, body, True)
    parts = []
    if body in CATS:
        color = L.CREATURE_DIR + "/Materials/Instances/Cat/MI_Cat_" + CATS[body]
        component.set_material(0, require(unreal.load_asset(color), color))
        scale = 0.83 if index else 0.97
        if index:
            facing = unreal.Rotator(0, 0, person.get_actor_rotation().yaw + 90)
            parts.append(perch(person, person.get_actor_location(), facing, index))
    if body in TURTLES:
        scale = 0.79 if index else 1.26
        if index:
            facing = unreal.Rotator(0, 0, person.get_actor_rotation().yaw + 90)
            parts.append(perch(person, person.get_actor_location(), facing, index))
        parts.append(turtle_shell(person, TURTLES[body], animation, start, rate))
    if index == 0:
        scale *= 1.33
    person.set_actor_scale3d(vec(scale, scale, scale))
    return parts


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


def update(district, apply):
    # Retain the existing keeper, highlight references and merchandise.
    # 기존 주민 액터·강조 참조·진열품을 유지하고 외형만 바꾼다.
    key = district.key
    require(len(ROSTERS[key]) == 9, key + " 주민 수 오류")
    changed = []
    for building in ACTORS.get_all_level_actors():
        if not isinstance(building, unreal.TownBuilding) or building.get_editor_property("departure"):
            continue
        if building.get_editor_property("quest_giver"):
            index, label = 0, key + "_QuestNpc"
        elif building.get_editor_property("inn"):
            index, label = 8, key + "_Inn_Npc"
        elif building.get_editor_property("village_chief"):
            index, label = 9, key + "_VillageChief_Npc"
        else:
            index = building.get_editor_property("slot_index") + 1
            label = f"{key}_Slot{index - 1}_Keeper"
        actors = list(building.get_editor_property("highlight_actors"))
        keepers = [actor for actor in actors if isinstance(actor, unreal.SkeletalMeshActor) and actor.get_actor_label() == label]
        require(len(keepers) == 1, label + " 담당자 확인 필요")
        person = keepers[0]
        component = person.skeletal_mesh_component
        body = resident(key, index)
        mesh, idle = assets(body)
        replace = component.get_skinned_asset() != mesh or component.get_editor_property("animation_data").get_editor_property("anim_to_play") != idle
        if not replace and not humans.bake(person, body, False):
            continue
        require(body not in CATS and body not in TURTLES, label + " 동물 발판과 등껍질은 테마 도구로 배치하세요.")
        changed.append(label)
        if apply:
            dress(person, key, index)
    district.t.report["residents"] = changed
    return bool(changed)
