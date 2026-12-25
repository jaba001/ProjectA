from math import exp, sin

import unreal

import BazaarOasis as oasis
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/LakeTown/Meshes/SM_"
RUIN = "/Game/ModularLostRuinKit/Models/"
ELDER = "/Game/DeepElderCaves/Meshes/Props/SM_"
LAMP = PACK + "Lamp"
TREES = [RUIN + f"Nature/Foliage/SM_Fol_Tree{name}" for name in ("B_1", "B_2", "A_1")]
DEAD = ["/Game/Medieval_Environment/Real_Landscape/Default/Meshes/Trees/SM_White_Oak_01", TREES[0], TREES[1]]
ROCKS = [RUIN + f"Nature/Rocks/SM_Medium_Rock_{i}" for i in (1, 2, 4, 6)]
FERNS = [RUIN + f"Nature/Foliage/SM_Fol_{name}" for name in ("Fern1", "Fern2", "Fern4", "Bush_1", "Bush_2", "Undergrown_Set1")]
CAPS = [ELDER + "Mushroom_Green_" + name for name in "CDEF"]
CAULDRON = L.DMV + "/SM_Cauldron_01"
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
MIST = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"

# Overcast green dusk. Lamps and cauldrons carry the warm notes over black water.
# 흐린 녹색 해 질 녘이다. 검은 물 위에서 등과 가마솥이 따뜻한 빛을 낸다.
LOOK = {"sky": (6.6, (214, 232, 220), (0.40, 0.54, 0.47), -42, -57), "exposure": 0.66, "saturation": 0.86}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [RUIN + "Props/SM_Barrel", RUIN + "Props/SM_WoodenBox1"]
SHOP_LIGHTS = ((548, 62, 196, 32, 412, (255, 196, 128)), (300, -150, 236, 15, 420, (146, 232, 158)))
WATER = -96

# House, turn, scale and forward shift of each slot; the last entry is the inn. Decks sink into the ground.
# 슬롯마다 집·방향·배율·앞뒤 위치를 정하며 마지막은 여관이다. 집에 딸린 마루는 땅에 묻는다.
FRONTS = (("HouseC", 180, 0.62, -96), ("HouseA", 180, 0.62, -120), ("HouseD", 180, 0.55, -84), ("HouseB", 180, 0.58, -104), ("HouseA", 180, 0.60, -120), ("HouseC", 180, 0.62, -96), ("HouseD", 180, 0.55, -84), ("HouseB", 180, 0.54, -112))
FLOORS = {"HouseA": -355, "HouseB": -420, "HouseC": -365, "HouseD": -423}
TOPS = {"HouseA": 826, "HouseB": 726, "HouseC": 748, "HouseD": 837}


def thawed():
    # The pack paints snow on boards and roofs. Child instances turn it off for warmer towns.
    # 팩은 판자와 지붕에 눈을 입힌다. 따뜻한 마을은 자식 인스턴스로 눈을 끈다.
    names = ("Planks", "Planks_TileA", "Planks_TileB", "Planks_TileC", "Planks_TileD", "RoofA", "Roofb")
    return {f"M_{n}.M_": L.tint_instance("MI_Thawed_" + n, "/Game/LakeTown/Materials/M_" + n, {}, {"SnowMult": 0.0}) for n in names}


def boards():
    # Weathered planks from the houses replace the pack's red desert timber.
    # 팩의 붉은 사막 목재 대신 가옥과 같은 낡은 판자 재질을 쓴다.
    return {"MI_WoodPlanks_Sand": thawed()["M_Planks_TileA.M_"]}


def thaw():
    materials = thawed()
    for actor in L.ACTORS.get_all_level_actors():
        if not isinstance(actor, unreal.StaticMeshActor):
            continue
        component = actor.static_mesh_component
        for index in range(component.get_num_materials()):
            original = component.get_material(index)
            for key, material in materials.items():
                if original and key.lower() in original.get_path_name().lower() and "/LakeTown/" in original.get_path_name():
                    component.set_material(index, material)


def half(slot):
    name, _, scale, _ = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, TOPS[name] * scale / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, thawed())
    name, turn, scale, shift = FRONTS[slot]
    b.pivot(PACK + name, shift, 0, -22, (scale, scale, scale), turn)
    if slot == 7:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PACK + "SeatB", 236, -214, -12, (0.9, 0.9, 0.9), 90)
        return b.actors
    # A rag-hung drying rack becomes the stall roof.
    # 천을 널어 둔 건조대를 상점 차양으로 쓴다.
    b.part(PACK + "Market", 352, 0, -14, (0.86, 0.72, 0.94), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [PACK + FRONTS[slot][0]] + ([] if slot == 7 else [PACK + "Market"]))


def island(x, y):
    # Black pools surround a firm island; hummocks and a causeway rise from the fen.
    # 단단한 섬을 검은 웅덩이가 둘러싸고 늪 위로 둔덕과 둑길이 올라온다.
    far = pieces.outside(x, y, 1950, 3300)
    pools = 0.5 + 0.5 * sin(x / 390 + 1.5 * sin(y / 470)) * sin(y / 430 - x / 900)
    bank = pieces.smooth(30, 330, far)
    road = exp(-((y - 90 * sin(x / 760)) / 240) ** 2) * (1 if abs(x) > 1500 else 0)
    wild = -168 + 150 * pools + pieces.smooth(1500, 4600, far) * 420
    ground = -20 + 7 * sin(x / 137) * sin(y / 163)
    return ground * (1 - bank) + max(wild, -36 * road - 200 * (1 - road)) * bank


def mud(x, y):
    paths = min(abs(y), abs(abs(y) - 1000), abs(abs(y) - 2000), abs(x + 1250) * 0.8, abs(x - 640) * 0.8)
    wet = pieces.smooth(-40, -110, island(x, y))
    return min(1, wet + 0.85 * (1 - pieces.smooth(90, 380, paths)) + 0.16 * sin(x / 91) * sin(y / 77))


def prepare():
    material = pieces.surface("MI_WitchFen", "Grass_Near_01", "Dirt_Near_01", (0.40, 0.40, 0.30), (0.40, 0.36, 0.30))
    pieces.heightfield("WitchFen", island, mud, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(RUIN + "Structure/SM_Rock_Arc_1X5", 0, 0, -30, (1.42, 1.7, 1.75), -90)
    for s in (-1, 1):
        b.part(RUIN + "Nature/Rocks/SM_Relic_Rock_" + ("1" if s < 0 else "3"), 120, s * 330, -30, (1.5, 1.5, 1.5), 40 * s)
    return b.actors


def thicket(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        for i in range(5):
            b.part(PACK + "BridgeA", 2020, s * (690 + i * 640), -905, (0.62, 0.66, 0.96), 90)
        for i in range(8):
            b.part(RUIN + "Structure/SM_Wood_Fence_2X1", 1560 - i * 440, s * 3320, -30, (1.5, 1, 0.8 + 0.12 * (i % 3)), 90 - 90 * s + 5 * (i % 3 - 1))
        for x, y, tall in ((1740, 3080, 980), (-1760, 3050, 620), (1690, 700, 760), (150, 3170, 700)):
            d.place(DEAD[int(y + x) % 3], x, s * y, rng.randrange(360), height=tall, z=-24, folder="Oldwood")
        for i in range(26):
            x, y = (rng.randint(-1840, 1800), s * rng.randint(3040, 3280)) if i < 16 else (rng.randint(-1900, -1720), s * rng.randint(330, 3150))
            d.place(rng.choice(FERNS), x, y, rng.randrange(360), height=rng.randint(48, 104), z=-24, folder="Undergrowth")


def coven(d):
    for s in (-1, 1):
        for x, y in ((760, 452), (-455, 780), (-1330, 505), (1500, 520)):
            d.place(LAMP, x, s * y, 90 - 90 * s, height=390, z=-16, folder="Lamps")
            d.light(x, s * y, 262, 66, 680, (255, 184, 100))
        # Brewing hearths steam between the shop rows.
        # 두 상점 줄 사이에서 약초를 끓인다.
        d.place(CAULDRON, 90, s * 1540, 0, height=158, z=-16, folder="Brew")
        d.t.fx(FIRE, 90, s * 1540, 4, 1.1)
        d.t.fx(MIST, 90, s * 1540, 150, 1.0)
        d.light(90, s * 1540, 220, 70, 660, (142, 236, 120))
        for name, x, y, yaw, tall in (("CombinePropsE", 70, 1990, 90, 176), ("CombinePropsD", 90, 2560, 20, 196), ("WoodPileA", -1640, 1500, 12, 66), ("CombinePropsF", -1640, 2180, 80, 112), ("CombinePropsA", 1710, 1500, 80, 160)):
            d.place(PACK + name, x, s * y, yaw * s, height=tall, z=-18, folder="Stores")
        for i, (x, y) in enumerate(((-1700, 2920), (1700, 2620), (180, 2990), (-1690, 1010))):
            d.place(CAPS[i], x, s * y, i * 80, height=150 + 40 * i, z=-46, folder="Caps")
            d.light(x, s * y, 120, 22, 420, (176, 236, 92))


def fen(d):
    rng = d.rng
    pieces.restyle_horizon(d, DEAD, ROCKS, ((PACK + "HouseE", 1100), (PACK + "TowerA", 1500), (PACK + "HouseA", 1050)), lambda x, y: max(island(x, y), WATER - 40), lambda x, y: (x, y))
    for s in (-1, 1):
        # Stilt huts keep their own decks over the water, level with the island.
        # 물 위 오두막은 팩의 마루와 기둥을 그대로 살려 섬 높이에 맞춘다.
        for x, y, name, yaw, scale in ((3150, 1250, "HouseA", 180, 0.92), (3350, 2750, "HouseD", 200, 0.86), (4550, 1500, "TowerC", 170, 1.05), (4700, 3000, "HouseB", 190, 1.0), (1000, 4450, "HouseC", -90 * s, 0.86)):
            low = {"TowerC": -430}.get(name, FLOORS.get(name, -400)) * scale
            d.place(PACK + name, x, s * y, yaw, scale, z=30 + low, folder="Huts")
            d.light(x - 420, s * y, 190, 70, 1000, (255, 178, 92))
        for x, y, yaw in ((2650, 620, 30), (2750, 2120, 110), (-2350, 1500, 70)):
            d.place(PACK + ("Boat" if x < 2700 else "CombinePropsG"), x, s * y, yaw, 1.0, z=WATER - 16, folder="Boats")
        for i in range(24):
            x, y = (rng.randint(2500, 4900), s * rng.randint(420, 3400)) if i < 12 else (rng.randint(-2700, 4200), s * rng.randint(3700, 4700))
            d.place(DEAD[i % 3], x, y, rng.randrange(360), height=rng.randint(520, 1150), z=max(island(x, y), WATER - 60) - 24, folder="Oldwood")
        for i in range(30):
            x, y = rng.randint(-2600, 4300), s * rng.randint(3520, 4500)
            if island(x, y) > WATER:
                d.place(ROCKS[i % 4] if i % 5 == 0 else rng.choice(FERNS), x, y, rng.randrange(360), height=rng.randint(60, 170), z=island(x, y) - 10, folder="Undergrowth")
        for x, y in ((2700, 900), (2900, 2500), (600, 3900), (-1500, 3850)):
            d.t.fx(MIST, x, s * y, WATER + 10, 2.4)


def compose(d):
    d.t.ground(L.ground_instance("MI_WitchHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.26, 0.27, 0.20), 900, 0.86, 0.95), 60000, -260)
    d.place("WitchFen", 0, 0, 0, folder="Ground")
    water = L.tint_instance("MI_FenWater", oasis.LAKE_SURFACE, {"Water_MainColor": (0.010, 0.026, 0.016, 1), "Water_ShoreColor": (0.045, 0.080, 0.035, 1)}, {"Water_Metallic": 0.0, "Water_Roughness": 0.08})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=15000, z=WATER, folder="Water", shadow=False).static_mesh_component.set_material(0, water)
    # Boardwalks cross the island where people walk.
    # 사람이 다니는 길에 나무 널길을 놓는다.
    for i in [n for n in range(-5, 6) if n]:
        d.place(RUIN + "Structure/SM_Wood_Plate_4X2", i * 372, 0, 90, stretch=(1.5, 0.93, 1), z=-20, folder="Boardwalk", swap=boards())
    for s in (-1, 1):
        for i in range(8):
            d.place(RUIN + "Structure/SM_Wood_Plate_4X2", -160, s * (560 + i * 372), 0, stretch=(1.2, 0.93, 1), z=-22, folder="Boardwalk", swap=boards())
    for i in range(6):
        d.place(RUIN + "Structure/SM_Wood_Plate_4X2", 2130 + i * 372, 0, 90, stretch=(1.4, 0.93, 1), z=-24, folder="Boardwalk", swap=boards())
    d.place(RUIN + "Structure/SM_Symbolic_Structure_4X4", 0, 0, 0, stretch=(1.32, 1.32, 0.5), z=-31, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 4, "Inlay")
    thicket(d)
    coven(d)
    fen(d)
    thaw()
