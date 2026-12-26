import TownHumanResidents as humans
import TownThemeLib as L
import unreal
from TownThemeLib import ACTORS, require, vec

CATS = {"tabby": "Rd", "blackCat": "Bk", "silverCat": "Gr", "tuxedo": "BkWh"}
TURTLES = {"reef": "Gn", "lagoon": "Bl", "coral": "Rd", "sunrise": "Ye"}
CLOAKS = {"sand": 1, "jade": 2, "raven": 3, "night": 4}


# Quest giver, seven merchants in slot order, then the innkeeper. Original sets keep their own idle and materials.
# 퀘스트 담당자, 슬롯 순서의 상인 일곱 명, 여관 주인 순이다. 원본 세트는 팩의 동작과 재질을 유지한다.
ROSTERS = {
    "WheatField": ("Stag/Barley", "WheatSmith", "Rowan/Mill", "Hazel/Hay", "Ash/Brass", "Lily/Fern", "Rose/Cider", "Ember/Rider", "Laurel/Silk"),
    "Mushroom": ("Poppy/Ribbon", "Oak/Moss", "Ash/Ranger", "Lily/Bloom", "Pine/Bark", "Ember/Fern", "Hazel/Silk", "Rowan/Fox", "Wren/Cider"),
    "WorldTree": ("Dove/Leaf", "Rowan/Bark", "Elm/Ranger", "Mist/Moss", "Bear/Scale", "Wren/Venom", "Rose/Fern", "jade", "Dawn/Hay"),
    "CherryBlossom": ("Lily/Bloom", "Flint/Rider", "Rowan/Guard", "Swan/Petal", "Ash/Lion", "Rosefinch/Silk", "Wren/Fern", "Finch/Moss", "Olive/Gold"),
    "Bamboo": ("Pine/Leaf", "jade", "Flint/Ranger", "Wren/Moss", "Elm/Bark", "Olive/Fern", "Lily/Hay", "Rowan/Mill", "Rosefinch/Sail"),
    "HotSpring": ("Oak/Fur", "Elm/Fox", "Ash/Winter", "Pearl/Mist", "Hawk/Scale", "Dove/Snow", "Wren/Hay", "Dawn/Moss", "Swan/Winter"),
    "Lava": ("titan", "Bear/Coal", "Hawk/Ore", "Ember/Brass", "dwarf", "Fox/Ember", "Pine/Forge", "Ash/Iron", "Poppy/Blood"),
    "DesertOasis": ("Olive/Dune", "Ram/Sand", "Hawk/Brass", "Lily/Sun", "Flint/Tide", "Kite/Pearl", "Dawn/Hay", "Elm/Mill", "sand"),
    "Glacier": ("iceSeer", "viking", "Crow/Winter", "Frost/Mist", "iceGuard", "Pearl/Snow", "Elm/Fur", "Oak/Fox", "Mist/Ice"),
    "SaltLake": ("Mist/Pearl", "Reed/Tide", "sand", "Dove/Glass", "Bear/Halo", "Hazel/Sun", "Poppy/Sail", "Stag/Dune", "Dawn/Petal"),
    "DwarfMine": ("Oak/Forge", "knight", "dwarf", "Duke/Brass", "Elm/Coal", "Hawk/Ember", "Ash/Ore", "Ember/Smith", "Flint/Iron"),
    "GoblinJunk": ("scrapChief", "scrapBlade", "scrapCap", "scrapJewel", "scrapPlate", "scrapBrew", "scrapGlove", "scrapBoot", "scrapInn"),
    "OrcTribe": ("redOrc", "troll", "orc", "scrapJewel", "barbarian", "scrapBrew", "warrior", "hooded", "viking"),
    "Skeleton": ("lich", "skull3", "skull5", "skull1", "skull7", "skull6", "skull4", "skull2", "bones"),
    "Giant": ("iceGuard", "viking", "barbarian", "iceScout", "troll", "iceSeer", "orc", "hooded", "Pine/Fur"),
    "Witch": ("Ivy/Venom", "raven", "Rose/Veil", "Pearl/Crow", "Elm/Coal", "Dove/Leaf", "Fox/Blood", "jade", "Wren/Ink"),
    "Crystal": ("Pearl/Glass", "Crow/Steel", "Frost/Halo", "Mist/Quill", "titan", "Dove/Moon", "Wolf/Mist", "Swan/Pearl", "Rune/Chapel"),
    "MagicSchool": ("Rune/Quill", "Rowan/Star", "Ash/Page", "Laurel/Glass", "Crow/Moon", "Mist/Leaf", "Rosefinch/Petal", "Finch/Ink", "Hazel/Bloom"),
    "Clockwork": ("Duke/Brass", "dwarf", "Oak/Iron", "Ember/Gold", "titan", "Rose/Page", "Flint/Forge", "Reed/Mill", "Hawk/Ore"),
    "Moonlight": ("Mist/Moon", "raven", "Wolf/Halo", "Pearl/Chapel", "Crow/Steel", "Swan/Mist", "Rosefinch/Glass", "Dove/Ink", "Frost/Pearl"),
    "Vampire": ("Crow/Bat", "night", "skull5", "Ivy/Blood", "Elm/Coal", "Pearl/Crow", "Rose/Ink", "raven", "Wolf/Ember"),
    "Spider": ("Pearl/Venom", "skull3", "raven", "Ivy/Ink", "skull4", "lich", "Wren/Crow", "night", "Swan/Veil"),
    "Abyss": ("lich", "skull4", "raven", "Frost/Crow", "skull5", "Ivy/Moon", "bones", "Wolf/Veil", "Dove/Blood"),
    "DragonBones": ("barbarian", "viking", "skull7", "dwarf", "knight", "hooded", "warrior", "Ash/Fang", "Oak/Scale"),
    "PirateHarbor": ("Pine/Tide", "viking", "Hawk/Mill", "Dawn/Sail", "knight", "Olive/Dune", "Kite/Rider", "warrior", "Oak/Fur"),
    "WaterCity": ("Dawn/Pearl", "Hawk/Tide", "Stag/Sand", "Mist/Sun", "Ash/Brass", "Pearl/Sail", "Laurel/Petal", "Wren/Hay", "Bear/Dune"),
    "KnightFortress": ("knight", "Oak/Steel", "Rowan/Guard", "Duke/Crown", "Flint/Lion", "Swan/Chapel", "Ash/Forge", "warrior", "Stag/Ember"),
    "Caravan": ("sand", "Bear/Smith", "Stag/Sand", "Hazel/Gold", "Hawk/Brass", "Wren/Sun", "Olive/Ribbon", "Dawn/Rider", "Ram/Dune"),
    "ThiefAlley": ("night", "raven", "Ash/Veil", "Kite/Blood", "warrior", "Ivy/Venom", "jade", "Hawk/Fang", "Flint/Ink"),
    "Festival": ("Hawk/Ribbon", "Oak/Rider", "Dawn/Silk", "Lily/Gold", "Fox/Lion", "Hazel/Bloom", "Poppy/Petal", "Reed/Barley", "Olive/Cider"),
    "Capital": ("Duke/Crown", "knight", "Rowan/Guard", "Pearl/Gold", "Elm/Lion", "Dove/Chapel", "Crow/Steel", "Reed/Page", "Lily/Glass"),
    "SkyIsland": ("Swan/Mist", "Wolf/Ice", "Dawn/Winter", "Dove/Pearl", "Mist/Halo", "Pearl/Snow", "Crow/Glass", "Finch/Fox", "Frost/Chapel"),
    "TreasureChest": ("Lion/Crown", "dwarf", "Stag/Guard", "Dawn/Gold", "knight", "Poppy/Glass", "Hawk/Brass", "sand", "Flint/Lion"),
    "PopupBook": ("Finch/Page", "Fox/Ribbon", "Wren/Ranger", "Hazel/Bloom", "Rowan/Lion", "Lily/Leaf", "Swan/Quill", "Dawn/Silk", "Duke/Barley"),
    "Colosseum": ("barbarian", "warrior", "hooded", "Lion/Scale", "troll", "Ember/Fang", "knight", "orc", "Hawk/Rider"),
    "Circus": ("Fox/Star", "hooded", "Lion/Ribbon", "Poppy/Gold", "dwarf", "Ivy/Crow", "Ember/Bloom", "Finch/Silk", "Hazel/Petal"),
    "Sanctuary": ("Pearl/Halo", "knight", "Crow/Chapel", "Lily/Pearl", "Duke/Steel", "Dove/Chapel", "Rose/Hay", "Wolf/Mist", "Elm/Pearl"),
    "MageTower": ("Crow/Moon", "Elm/Star", "Frost/Quill", "Ivy/Glass", "Wolf/Crown", "Rose/Venom", "Pearl/Ink", "night", "Duke/Quill"),
    "Cyberpunk": ("runner", "duskBlade", "respirator", "shades", "duskShield", "chemist", "tech", "scout", "mechanic"),
    "WhiteOrbit": ("android", "dawnBlade", "pilot", "dawnCore", "dawnShield", "medic", "titan", "respirator", "scout"),
    "Atlantis": ("Crow/Tide", "Stag/Scale", "Reed/Halo", "Pearl/Pearl", "Bear/Steel", "Mist/Glass", "Dove/Sail", "Kite/Moon", "Swan/Mist"),
    "Outlaw": ("Hawk/Rider", "Flint/Smith", "Ram/Dune", "Fox/Gold", "Bear/Iron", "Rose/Cider", "Ash/Ranger", "Olive/Sand", "Poppy/Ribbon"),
    "Steam": ("Duke/Coal", "mechanic", "respirator", "shades", "Elm/Iron", "chemist", "tech", "scout", "Oak/Forge"),
    "Cat": ("tabby", "tuxedo", "silverCat", "tabby", "tabby", "silverCat", "blackCat", "tabby", "MoonInn"),
    "TurtleShell": ("reef", "Captain", "lagoon", "sunrise", "Armorer", "coral", "Weaver", "Tracker", "Quayside"),
}


# Full outfits use the idle authored for their skeleton. Scale keeps eyes above the counter.
# 완성형 복장은 같은 스켈레톤의 대기 동작을 쓰고 진열대 위에 눈이 오도록 크기를 맞춘다.
ADVENTURE = "/Game/Adventures_Pack/"
MACHINES = "/Game/ParagonMinions/Characters/Minions/"
GIANTS = "InfinityBladeAdversaries/Enemy/Enemy_Frost_Giant/"
SENTINEL = "InfinityBladeAdversaries/Enemy/Elemental_Robot/"
GOBLIN = "/Game/Goblin/Mesh/"
CAST = {
    "redOrc": ("/Game/Orc/Mesh/SK_Orc_red", "/Game/Orc/Animations/axe_IDLE1_1", 0.94),
    "lich": ("/Game/UndeadPack/Lich/Mesh/SK_Lich", "/Game/UndeadPack/Lich/Animations/Anim_Idle", 0.87),
    "bones": ("/Game/UndeadPack/SkeletonEnemy/Mesh/SK_Skeleton", "/Game/UndeadPack/SkeletonEnemy/Animations/Anim_Idle", 1.1),
    "android": ("/Game/Robot3/Mesh_UE5/Full/SKM_Robot3_Full", "/Game/Robot3/Demo/Animations/Anim_MM_Idle", 1.04),
    "titan": ("/Game/" + SENTINEL + "SK_Elemental_Robot", "/Game/User_JeHoon/Assets/" + SENTINEL + "Animations/AS_ElementalSentry_Idle", 0.94),
}

for name, variant, animation in [("iceGuard", "Captain", "Commander"), ("iceSeer", "Magic", "Oracle"), ("iceScout", "Ranged", "Artillery")]:
    CAST[name] = ("/Game/" + GIANTS + "SK_Enemy_FrostGiant_" + variant, "/Game/User_JeHoon/Assets/" + GIANTS + "Animations/AS_Ice" + animation + "_Idle", 0.67)

SKULLS = ["SK_SKnigh_01_full", "SK_SKnigh_02_full", "SK_SKnight_full_03", "SK_SKnight_full_04", "SK_SKnight_full_05", "SK_SKnight_full_06", "SK_SKnight_07_full"]
for number, mesh in enumerate(SKULLS, 1):
    pack = f"/Game/SKnight_modular/Skeleton_Knight_{number:02}/"
    CAST[f"skull{number}"] = (pack + "mesh/" + mesh, pack + "demo/animations/ThirdPersonIdle", 1.03)

CREW = {"runner": (3, 1), "respirator": (2, 1), "shades": (1, 1), "chemist": (4, 1), "tech": (5, 1), "scout": (3, 2), "mechanic": (2, 2), "pilot": (1, 2), "medic": (5, 2)}
for name, (model, suit) in CREW.items():
    mesh = ADVENTURE + f"Mesh/Adventure_{model:02}/Mesh_UE5/Full/SK_UE5_Adventure_{model:02}_Full_{suit:02}"
    CAST[name] = (mesh, ADVENTURE + "Demoscene_UE5/Animations/MM_Idle", 1.02)

DRONES = {"duskBlade": "Melee_Dusk", "duskShield": "Ranged_Core_Dusk", "dawnBlade": "Melee_Dawn", "dawnCore": "Ranged_Core_Dawn", "dawnShield": "Ranged_Dawn"}
for name, frame in DRONES.items():
    folder = "Down_Minions" if frame.endswith("Dawn") else "Dusk_Minions"
    CAST[name] = (MACHINES + folder + "/Meshes/Minion_Lane_" + frame, MACHINES + "Down_Minions/Animations/Melee/NonCombat_Idle", 1.24)

# These fitted meshes share the goblin's pose. Keep their original materials.
# 고블린 전용 장비는 몸체의 자세를 공유하고 원래 재질을 유지한다.
PLATE = "Goblin_armor/SK_Goblin_"
HIDE = "Goblin_Light_Armor/SK_"
WIZARD = "Goblin_Wizard/SK_Wizard_"
GEAR = {
    "scrapChief": ("_Red", [WIZARD + "Pants", WIZARD + "Cloak", WIZARD + "Hat", WIZARD + "Scroll"]),
    "scrapBlade": ("_Red", [PLATE + "skirt", PLATE + "Body_Armor", PLATE + "Bracers"]),
    "scrapCap": ("", [HIDE + "Fabric_Skirt", HIDE + "Body_belt", "Goblin_armor/SK_Head_Helmet"]),
    "scrapJewel": ("_ice", [WIZARD + "Pants", WIZARD + "Cloak", WIZARD + "Bracers"]),
    "scrapPlate": ("_ice", ["Goblin_armor_ice/SK_Goblin_skirt_ice", "Goblin_armor_ice/SK_Goblin_Body_Armor_ice", "Goblin_armor_ice/SK_Head_Helmet_ice"]),
    "scrapBrew": ("", [WIZARD + "Pants", WIZARD + "Cloak", WIZARD + "Hat", WIZARD + "Bottle"]),
    "scrapGlove": ("_Red", [HIDE + "Fabric_Skirt", HIDE + "Body_belt", HIDE + "Fabric_Bracers", HIDE + "Head_Hat"]),
    "scrapBoot": ("", [PLATE + "skirt", PLATE + "Body_Armor", PLATE + "Leg_Armor"]),
    "scrapInn": ("_ice", [HIDE + "Fabric_Skirt", HIDE + "Body_belt", HIDE + "Head_Hat"]),
}
for name, (skin, _) in GEAR.items():
    CAST[name] = (GOBLIN + "Goblin_Base/SK_Goblin" + skin, "/Game/Goblin/Animation/Anim_Goblin_body_idle", 1.29)


def source(body):
    style = humans.portrait(body)
    if style:
        return style.leader()
    if body in CAST:
        return CAST[body][:2]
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
    if not humans.portrait(body):
        require(mesh.get_editor_property("skeleton") == animation.get_editor_property("skeleton"), path + " " + idle)
    return mesh, animation


def resident(key, index):
    return "Rune/Gold" if index == 9 else ROSTERS[key][index]


def bake_outfit(person, body, apply):
    layers = [GOBLIN + path for path in GEAR[body][1]] if body in GEAR else []
    return humans.bake(person, body, apply, layers)


def dress(person, key, index):
    body = resident(key, index)
    mesh, animation = assets(body)
    component = person.skeletal_mesh_component
    component.set_editor_property("override_materials", [])
    component.set_skinned_asset_and_update(mesh, True)
    variant = (index * 7 + sum(map(ord, key))) % 11
    start, rate = animation.get_play_length() * variant / 11, 0.91 + 0.017 * variant
    # Bake with the catalog preview, then switch to the resident's motion on the same skeleton.
    # 카탈로그 기본 자세로 의상을 연결한 뒤 같은 뼈대의 주민 전용 동작으로 바꾼다.
    style = humans.portrait(body)
    preview = require(unreal.load_asset(humans.IDLE), humans.IDLE) if style and style.idle != humans.IDLE else animation
    require(preview.get_editor_property("skeleton") == animation.get_editor_property("skeleton"), body + " 대기 동작 뼈대 불일치")
    component.override_animation_data(preview, True, True, start, rate)
    scale = {"troll": 0.87, "golem": 0.97, "dwarf": 0.97, "orc": 1.02}.get(body, 1.02)
    if index == 8:
        scale = 1.05
    elif index == 9:
        scale = 1.34
    elif key == "Giant" and body != "golem":
        scale *= 1.09
    if body in CAST:
        scale = CAST[body][2]
    elif key == "DwarfMine" and humans.portrait(body):
        scale = 0.94
    bake_outfit(person, body, True)
    if preview != animation:
        component.override_animation_data(animation, True, True, start, rate)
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


def facing_offset(body):
    # The axe idle has the orc turned toward the lead shoulder.
    # 도끼 대기 동작에서 앞쪽 어깨로 돌아간 오크의 시선을 손님에게 맞춘다.
    return -52 if body == "redOrc" else 0


def spawn(town, index, x, y, facing):
    slot = index - 1
    label = town.key + (f"_Slot{slot}_Keeper" if index else "_QuestNpc")
    group = "Shops/" + L.SLOT_NAMES[slot] if index else "Quest"
    location = vec(x, y, -9 if index else 0)
    person = ACTORS.spawn_actor_from_class(unreal.SkeletalMeshActor, location, unreal.Rotator(0, 0, facing - 90 + facing_offset(resident(town.key, index))))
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
    looks = [resident(key, index) for index in range(10 if key == "WheatField" else 9)]
    faces = [style.face for body in looks if (style := humans.portrait(body))]
    require(len(faces) == len(set(faces)), key + " 주민 얼굴 중복")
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
        offset = facing_offset(body)
        yaw = building.get_actor_rotation().yaw - 90 + offset
        rotation = unreal.Rotator(yaw=yaw)
        previous = component.get_skinned_asset()
        was_turned = previous and previous.get_path_name().split(".")[0] == CAST["redOrc"][0]
        turn = (offset or was_turned) and not person.get_actor_rotation().is_near_equal(rotation, 0.01)
        if (not replace and not turn
                and not bake_outfit(person, body, False)):
            continue
        require(body not in CATS and body not in TURTLES, label + " 동물 발판과 등껍질은 테마 도구로 배치하세요.")
        changed.append(label)
        if apply:
            if turn:
                person.set_actor_rotation(rotation, False)
            dress(person, key, index)
    district.t.report["residents"] = changed
    return bool(changed)
