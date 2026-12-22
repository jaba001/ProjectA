import math

import TownThemeLib as L
import unreal

# The seven shop fronts alternate local workshops and town-specific guild houses.
# 일곱 점포에 지역 공방과 각 마을 전용 길드 건물을 섞는다.
DISTRICTS = {
    "Clockwork": ("Slate", "Clockwork", "XGXBXTX", "ash", "mist", 0, "Horologe"),
    "TurtleShell": ("Stone", "TurtleShell", "XIXGXHX", "sand", "clear", 1, "SeaTurtle"),
    "WorldTree": ("Stone", "WorldTree", "XXHGXXX", "grove", "spring", 2, "Bower"),
    "PopupBook": ("Cream", "PopupBook", "XXXXXXX", "grove", "gold", 3, "Cutout"),
    "ThiefAlley": ("Slate", "ThiefAlley", "XIXMXXG", "dead", "thieves", 1, "Smugglers"),
    "Abyss": ("Slate", "Abyss", "XAXXVXX", "ash", "rift", 2, "Rift"),
    "Capital": ("Cream", "Capital", "XMXTXMX", "cherry", "clear", 3, "Palace"),
    "Colosseum": ("Stone", "Colosseum", "XXBXXXB", "sand", "gold", 0, "GateStone"),
    "Circus": ("Stone", "Circus", "XSXSXXX", "pine", "carnival", 1, "Midway"),
    "Sanctuary": ("Cream", "Sanctuary", "XAXTXAX", "grove", "spring", 0, "Cathedral"),
    "MageTower": ("Slate", "MageTower", "XTXTXXX", "ash", "cosmos", 2, "Orrery"),
    "Cyberpunk": ("Slate", "Cyberpunk", "XXXXXXX", "ash", "neon", 4, "NeonGate"),
}
SKIES = {
    "thieves": (2.05, (167, 165, 230), (0.16, 0.12, 0.23), -46, 35),
    "rift": (2.79, (186, 119, 252), (0.1, 0.04, 0.21), -40, 63),
    "carnival": (3.19, (167, 152, 251), (0.12, 0.08, 0.28), -48, 31),
    "cosmos": (3.1, (161, 162, 255), (0.11, 0.14, 0.31), -55, -67),
    "neon": (2.8, (167, 179, 255), (0.10, 0.09, 0.24), -49, -46),
}
AWNINGS = {
    "Clockwork": ("Copper", "Sea"), "TurtleShell": ("Sea", "Indigo"), "WorldTree": ("Moss", "Sea"), "PopupBook": ("Ruby", "Indigo"),
    "ThiefAlley": ("Wine", "Copper"), "Abyss": ("Indigo", "Wine"), "Capital": ("Indigo", "Ruby"), "Colosseum": ("Ruby", "Copper"),
    "Circus": ("Ruby", "Sea", "Copper"), "Sanctuary": ("Sea", "Indigo"), "MageTower": ("Indigo", "Sea"),
}
BARREL = L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02"
BOOK = L.DUNGEON + "/small_deco/SM_PROP_book_dungeon_0"
STATUE = L.ICE + "/EXO_RockyRuins/StaticMesh/SM_Statue01"
MIST = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara"


def ground(d):
    key = d.key
    void = key in ("MageTower", "Abyss")
    if void:
        d.t.fx(MIST, *d.point(0, 0), -1127, 6.0)
    else:
        surface = {"TurtleShell": "Tidal", "Colosseum": "Dune", "WorldTree": "Meadow", "Capital": "Meadow", "Sanctuary": "Meadow"}.get(key, "Cinder")
        path = L.MATERIAL_DIR + "/MI_" + surface
        depth = {"TurtleShell": -594, "PopupBook": -321}.get(key, -97)
        d.t.ground(L.require(unreal.load_asset(path), path), 50000, depth)
    if key == "PopupBook":
        d.place("Folio", 0, 0, 0, 0.66 if d.battle else 1, folder="Binding")
    elif key == "TurtleShell":
        d.place("Carapace", 0, 0, 0, 0.76 if d.battle else 1, folder="Harbor")
    if key not in ("PopupBook", "TurtleShell"):
        r = 1 if d.battle else 2
        for i in range(-r, r + 1):
            for j in range(-r, r + 1):
                if not d.battle and (i == -2 or (i == 2 and abs(j) == 2)):
                    continue
                if void and abs(i) + abs(j) > r + 1:
                    continue
                path = "Pier" if key in ("Circus", "WorldTree") else "Paving" + d.stone
                d.place(path, 1200 * i, 1200 * j, 0, z=-10, folder="Masonry")
        if not d.battle:
            d.place("Bridge", -2376, 0, 0, z=-10, folder="Waygate")
            for s in (-1, 1):
                for j in range(5):
                    d.place("Parapet", -1470 + j * 598, s * 2898, 0, z=-14, folder="Masonry")
                for y in (623, 1225):
                    d.place("Parapet", -1771, s * y, 90, z=-13, folder="Masonry")
    d.place("Plaza" + key, 0, 0, 0, 1 if d.battle else 0.89, folder="Inlay")
    d.place("Seal" + key, 0, 0, 0, 1.12 if d.battle else 1, 2.11, "Inlay")


def waterfront(d):
    for j in range(4):
        d.place("Pier", (j - 1.5) * 442, 0, 0, 0.37, -8, "Harbor")
    d.light(1026, 253, 741, 121, 1261, (157, 232, 255))
    for s in (-1, 1):
        d.place("Sail", 3310, s * 2419, 168, 1.15, -643, "Harbor")
        d.place("Sail", 4703, s * 1226, 219, 0.75, -642, "Harbor")
        d.place("Bridge", 1798, s * 1174, s * 40, 0.64, -35, "Harbor")
        for j in range(3):
            d.place(BARREL, 1472 + j * 88, s * (578 + 71 * j), j * 29, height=117, z=-12, folder="Casks")
            d.place(L.KOBO + f"/SM-Palm/SM-Palm-0{[1, 3, 5][j]}", 577 - j * 878, s * 2561, j * 87, height=1028 - j * 85, z=-31, folder="Shore")
        d.t.creature("eagle", *d.point(1445, s * 1461), d.turn + 237, 1.42, 731)


def forest(d):
    d.place("ElderTree", 2937, 0, 180, 1.06, -99, "SacredTree")
    for s in (-1, 1):
        d.place("Bower", 2495, s * 1564, 180 + s * 43, 0.83, -17, "SacredTree")
        d.place("HouseWorldTree", 1705, s * 2467, 180 + s * 36, 1.41, -52, "Grove")
        d.place("Garden", 1144, s * 502, 90, 0.8, -19, "Market")
        for i in range(6):
            d.place(L.FOREST + "/SM_Oak_Tree", i * 757 - 1355, s * (2931 + i % 2 * 380), i * 63, height=1420 + 267 * (i % 3), z=-171, folder="Grove")
            d.place(L.FOREST + "/SM_Fern", i * 497 - 1400, s * 2311, i * 53, size=327, z=-22, folder="Street")
        d.light(1770, s * 488, 473, 86, 819, (255, 187, 81))


def chasm(d):
    for s in (-1, 1):
        for i in range(5):
            x = -1000 + 875 * i
            d.place("Basalt", x, s * (3130 if not d.battle else 2435), 13 * i, height=810 + 172 * (i % 3), z=-347, folder="Chasm")
        for x in (1953, -1461):
            d.place("Chain", x, s * 2107, 92 * s, 1.64, 44, "Chains", pitch=25)
        d.place("Chain", 1819, s * 503, 33 * s, 1.58, 117, "Chains", pitch=24)
        d.place("Basalt", 3485, s * 1295, 171 + s * 23, height=1150, z=-432, folder="Chasm")
        for j in range(4):
            d.place("Amethyst", 2564 + j * 322, s * (593 + j * 113), 24 * j, 1, 379 - j * 322, "Floating")
        d.light(1500, s * 435, 296, 95, 594, (193, 71, 255))


def royal(d, sacred):
    for s in (-1, 1):
        d.place("House" + d.key, 2714, s * 971, 182 + 17 * s, 1.4, -58, "Skyline")
        for j in range(3):
            d.place("Belfry" if sacred else "Manor", 3373, s * (2012 + 780 * j), 166 + j * 11, 1.43, -104, "Skyline")
            d.place("Garden", 1734 + 350 * j, s * 902, 90, 1, -17, "Gardens")
            d.place(L.FOREST + ("/SM_Poplar_Tree" if sacred else "/SM_Birch_Tree"), 753 - j * 891, s * 2749, 83 * j, height=1419 - j * 126, z=-70, folder="Grove")
        d.place(STATUE, 1281, s * 523, 180 + s * 51, height=473 if sacred else 349, z=-9, folder="Guard")
        d.place("Standard", 1151, s * 372, 193, 0.84, -11, "Guard")
        if not d.battle:
            d.place("Garden", -1467, s * 742, 90, 1.01, -16, "Gardens")
        d.light(1787, s * 618, 423, 47, 601, (204, 211, 255) if sacred else (255, 180, 87))
    if not d.battle:
        d.place("Bath", -1329, 0, 0, 0.91, -18, "Spring")
        d.light(-1329, 0, 131, 16, 382, (96, 223, 241))


def spin(actor, roll=0, yaw=0):
    # Instance components retain their local axes and rates in the level without a runtime spawner.
    # 액터별 컴포넌트에 로컬 회전축과 속도를 저장해 런타임 생성 없이 동작시킨다.
    actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    actor.static_mesh_component.set_collision_profile_name("NoCollision")
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = subsystem.k2_gather_subobject_data_for_instance(actor)[0]
    _, reason = subsystem.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.RotatingMovementComponent))
    rotor = L.require(actor.get_component_by_class(unreal.RotatingMovementComponent), str(reason))
    rotor.set_editor_property("rotation_rate", unreal.Rotator(roll, 0, yaw))
    rotor.set_editor_property("rotation_in_local_space", True)


def fair(d):
    for s in (-1, 1):
        spin(d.place("Carousel", 1812, s * 1941, 197, 1.16, -25, "Fairground"), yaw=14 * s)
        d.place("Festoon", 1194, s * 849, 178, 0.77, -11, "Fairground")
        d.place("Festoon", -88, s * 2538, 90, 1.26, -11, "Fairground")
        if not d.battle:
            d.place("Festoon", -1487, s * 1267, 12 * s, 0.73, -12, "Fairground")
        d.place("HouseCircus", 3086, s * 896, 159, 1.42, -45, "Fairground")
        for i in range(4):
            d.place("Bunting", i * 693 - 883, s * 2547, 90, 0.96, -11, "Fairground")
            d.place("Tent", i * 938 - 1594, s * (3195 + i % 2 * 420), 73 * i, 1.24, -104, "Fairground")
        d.light(1448, s * 744, 322, 81, 765, (255, 74, 87) if s == 1 else (91, 155, 255))
        d.light(-821, s * 963, 178, 42, 540, (253, 104, 65))
        if not d.battle:
            d.place("Bunting", -1483, s * 947, 0, 0.61, -11, "Fair")


def machinery(d):
    for s in (-1, 1):
        for i in range(3):
            d.place("HouseClockwork", 3065 + i * 358, s * (889 + i * 936), 181 + s * 18, 1.47, -43, "Skyline")
            cog = d.place("Cog", 2350, s * (753 + i * 703), 180 + s * 9, (1.12, 0.78, 1.3)[i], 613 + 315 * (i % 2), "Mechanism", roll=17 * i)
            spin(cog, roll=s * (9, -13, 8)[i])
        for i in range(4):
            d.place("Winch", -1128 + i * 883, s * 2916, 90 * s, 1.27, -51, "Works")
        spin(d.place("Cog", -773, s * (1540 if d.battle else 2450), 90 + 180 * (s < 0), 0.89, 242, "Mechanism"), roll=7)
        d.light(1722, s * 540, 288, 66, 651, (57, 243, 247))


def library(d, arcane):
    for s in (-1, 1):
        if arcane:
            d.place("Spiral", 2602, s * 1130, 20 + s * 37, 0.86, -118, "Archives")
            d.place("HouseMageTower", 2602, s * 1130, 189, 1.29, -154, "Archives")
            for i in range(4):
                d.place("Belfry", -1643 + i * 1466, s * 3511, 180, 1.45, -462 + i * 123, "Skyline")
                d.place("Amethyst", 1162 + 361 * i, s * (657 + i * 241), 61 * i, 0.8, 140 + 164 * i, "Geodes")
            d.light(1642, s * 479, 316, 71, 667, (185, 114, 255))
        else:
            d.place("Cutout", 3396, s * 2079, 180 + s * 28, 1.28, -325, "Archives")
            d.place(BOOK + "2", 3146, s * 2214, 125, size=2441, z=-324, folder="Library")
        for i in range(4):
            x, y, z = (1045 + 116 * i, 426 + i * 93, 136 + i * 69) if arcane else (1154, 463, 30 * i - 7)
            d.place(BOOK + str(1 + i % 3), x, s * y, 29 * i, size=142, z=z, folder="Archives")


def gallery(d):
    if d.key == "Colosseum":
        radius = 2125 if d.battle else 2781
        for i in range(-6, 7):
            a = math.radians(17 * i)
            d.place("Terrace", radius * math.cos(a), radius * math.sin(a), 180 + i * 17, 0.92 if d.battle else 1.19, -21, "Grandstand")
        for s in (-1, 1):
            for j in range(3):
                d.place("Standard", 1086 + 251 * j, s * 458, 146 + s * 54, 0.72, -13, "Guard")
            d.place(STATUE, 1657, s * 719, 182 + s * 34, height=566, z=-17, folder="Guard")
    else:
        for s in (-1, 1):
            d.place("Smugglers", 2046, s * 1970, 137, 1.27, -29, "Underworld")
            for i in range(6):
                d.place("HouseThiefAlley", 3225 - i * 844, s * 2975, 63 + 180 * (s > 0), 1.29 + 0.13 * (i % 3), -89, "Skyline")
                d.place("Hearth", 3515, s * (229 + 705 * i), 189, 1.5, -92, "Skyline")
            for i in range(4):
                d.place(BARREL, 1364 - 128 * i, s * (418 + i * 54), 13 * i, height=151 - i * 12, z=-11, folder="Cargo")
            d.light(1438, s * 348, 273, 52, 598, (255, 52, 35))


def gateway(d):
    if d.key == "TurtleShell":
        return d.place(d.hero, 2028, 0, 155, 1.18, -207, "Waygate")
    return d.place(d.hero, 1681 if d.battle else 1775, 0, 180, 0.98 if d.key in ("Sanctuary", "Capital") else 1.03, -11, "Waygate")


def neon_city(d):
    # Leave a gap in the parapet behind the departure gate, with the metro crossing the backdrop.
    # 출구 뒤의 난간은 비워 두고 그 너머에 고가철도를 놓는다.
    width = 1 if d.battle else 2
    edge = 1200 * width + 545
    for i in range(-1, 2):
        for j in range(-width, width + 1):
            d.place("NeonDeck", i * 1200, j * 1200, 0, z=-10, folder="Masonry")
    d.place("NeonDeck", 2400, 0, 0, z=-10, folder="Masonry")
    d.place("NeonPad", 0, 0, 0, 1 if d.battle else 0.86, folder="Inlay")
    d.place("SealCyberpunk", 0, 0, 0, 1.12 if d.battle else 1, 2.11, "Inlay")
    d.place("NeonMetro", 3220, 0, 180, 1.5, -197, "Transit")
    if d.battle:
        gateway(d)
    else:
        d.light(-379, -357, 214, 48, 409, (255, 191, 108))
    for s, color in [(-1, (41, 178, 255)), (1, (249, 43, 164))]:
        for i in range(-3, 3):
            d.place("NeonRail", i * 600 + 300, s * edge, 90, 1, -10, "Parapet")
        for i in range(2 * width + 1):
            y = s * (300 + i * 600)
            d.place("NeonRail", -1750, y, 0, 1, -10, "Parapet")
            d.place("NeonRail", 1750 if i else 2960, y, 0, 1, -10, "Parapet")
        for x in (2100, 2700):
            d.place("NeonRail", x, 575 * s, 90, 1, -10, "Parapet")
        posts = [(-420, 1050), (420, 1050), (1152, 476)] if d.battle else [(-1418, 575), (895, 423), (353, 2350)]
        for x, y in posts:
            d.place("NeonBeacon", x, s * y, 0, 0.83, -10, "Lights")
            d.light(x, s * y, 148, 41, 502, color)
        d.light(1530, s * 264, 329, 84, 743, color)
        if d.battle:
            for i, shop in enumerate(("Armory", "Lab", "Vault")):
                d.place("Neon" + shop, 1350 - i * 920, s * 1410, 180 + s * (35 + 36 * i), 0.89, -10, "Street")
        for i in range(5):
            d.place("NeonTower" + str(i % 3), -755 + i * 740, s * (edge + 545), s * 90, 1, d.rng.randint(-2640, -1930), "Skyline")
        for i in range(3):
            d.place("NeonTower" + str(i), 1540 + i * 800, s * (edge + 1190), s * 90, 1.1, -1850 + 344 * i, "Skyline")
        for rank in range(2):
            for i in range(6):
                height = d.rng.randint(450, 1500) + rank * 690
                d.place("NeonTower" + str(d.rng.randrange(3)), 3740 + 810 * rank, s * (390 + 740 * i - 202 * rank), 180, 1, height - 2780, "Skyline")


def compose(d):
    if d.key == "Cyberpunk":
        neon_city(d)
        return
    ground(d)
    key = d.key
    if d.battle:
        gateway(d)
        for s in (-1, 1):
            for i, (x, y) in enumerate([(1553, 1133), (546, 1785), (-691, 1791)]):
                d.place("House" + key, x, s * y, 179 + s * (39 + i * 33), 0.91, -38, "Street")
            d.place("Parapet", 78, s * 1242, 0, z=-13, folder="Gallery")
    if key == "TurtleShell":
        waterfront(d)
    elif key in ("MageTower", "PopupBook"):
        library(d, key == "MageTower")
    elif key == "Clockwork":
        machinery(d)
    elif key == "WorldTree":
        forest(d)
    elif key in ("Sanctuary", "Capital"):
        royal(d, key == "Sanctuary")
    elif key == "Abyss":
        chasm(d)
    elif key == "Circus":
        fair(d)
    else:
        gallery(d)
    posts = [(-420, 987), (414, 987), (1152, 476)] if d.battle else [(-1418, 412), (895, 423)]
    for s in (-1, 1):
        for x, y in posts:
            d.place("Beacon", x, s * y, 0, 0.75, -14, "Lights")
            d.light(x, s * y, 157, 16, 370)
        if not d.battle:
            for i, (x, y) in enumerate([(-1602, 1500), (260, 2450), (1152, 2260)]):
                for j in range(3):
                    prop = {
                        "WorldTree": L.FOREST + "/SM_Fern", "TurtleShell": BARREL, "ThiefAlley": L.DUNGEON + "/container/SM_PROP_chest_dungeon_02",
                        "PopupBook": BOOK + str(1 + j), "MageTower": "Amethyst", "Clockwork": "Cog", "Capital": "Garden",
                        "Sanctuary": "Garden", "Colosseum": "Standard", "Abyss": "Amethyst", "Circus": "Bunting",
                    }[key]
                    d.place(prop, x + d.rng.randint(-109, 109), s * y + d.rng.randint(-126, 126), i * 63 + 25 * j, size=186 + 47 * j, z=72 if prop == "Cog" else -13, folder="Street")
