from math import cos, exp, sin, tau

import TownSetPieces as pieces
import TownThemeLib as L

PACK = L.ICE + "/"
FORT = PACK + "Ice_Fortress/StaticMesh/SM_Ice_Fort_"
ROCKY = PACK + "Env_Ice_Rocky/StaticMesh/SM_Env_Ice_"
RUIN = PACK + "EXO_RockyRuins/StaticMesh/SM_"
WOOD = PACK + "Env_Ice_Buildings/StaticMesh/SM_"
DECO = PACK + "Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_"
PEAK = PACK + "DR_Ice_Mountain/StaticMesh/SM_"
CLIFF = PACK + "Env_Ice_Cliffs/StaticMesh/SM_Env_Ice_Cliffs_CliffWall_"
HALL = WOOD + "Viking_House_A"
STONE = RUIN + "Ex_Walls_Normal_2Tier"
BATTLEMENT = RUIN + "REL_Battlement_004"
TOWER = ROCKY + "Weetower001"
DOOR = WOOD + "Env_Ice_Buildings_Door4"
ICICLE = PACK + "Env_Ice_Deco/StaticMesh/SM_Ice_Icicle_Half_01"
SHARDS = [PEAK + "Ice_Shard_A", PEAK + "Ice_Shard_B"]
PINES = [PEAK + "Snowy_Pine_Tree", PACK + "Env_Ice_Foliage/StaticMesh/SM_ENV_Ice_Foliage_PineTree_01"]
ROCKS = [DECO + f"Rock{i}" for i in (1, 2, 3, 4)]
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"

# Overcast polar daylight. Snow is bright, so exposure stays below the stone and sand towns.
# 흐린 극지의 낮이다. 눈이 밝으므로 석재·모래 마을보다 노출을 낮춘다.
LOOK = {"sky": (6.2, (222, 236, 255), (0.44, 0.58, 0.74), -40, -57), "exposure": 0.28, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [DECO + "Barrel1", DECO + "Boxes1"]
SHOP_LIGHTS = ((548, 62, 196, 37, 412, (255, 184, 120)), (300, -150, 236, 16, 420, (188, 216, 255)))

# Style and wall height of each slot; the last entry is the inn.
# 슬롯마다 건물 형태와 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("hall", 588), ("keep", 392), ("turret", 372), ("hall", 560), ("turret", 388), ("hall", 604), ("keep", 408), ("hall", 572))
CROWNS = {"hall": 0, "keep": 156, "turret": 330}


def half(slot):
    style, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[style]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    style, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 214), 254
    if style == "hall":
        # The nordic hall turns its carved gable to the square.
        # 북방 가옥의 조각 박공이 광장을 향한다.
        b.part(HALL, -8, 0, -12, ((2 * depth + 60) / 1484, (2 * width + 46) / 708, (height + 12) / 865))
    else:
        b.around(STONE, 0, 0, -12, depth, width, 510, (height + 12) / 512, 0.5, 16)
        b.part(FORT + "Floor_2", 0, 0, height - 16, (2 * depth / 260, 2 * width / 260, 1.4))
        for s in (-1, 1):
            for i in (-1, 1):
                b.part(BATTLEMENT, s * (depth - 14), i * width / 2, height - 8, (width / 260, 0.7, 0.78), -90 * s)
                b.part(BATTLEMENT, i * depth / 2, s * (width - 14), height - 8, (depth / 260, 0.7, 0.78), 90 - 90 * s)
                b.part(ROCKY + "BlockWall001", i * (depth - 6), s * (width - 6), -14, (0.58, 0.58, (height + 26) / 400))
        for i in range(-3, 4):
            drop = 0.24 + 0.09 * ((i * 5 + slot) % 3)
            b.part(ICICLE, depth + 8, i * 71, height - 6 - 349 * drop, (0.42, 0.5, drop), -90)
        if style == "turret":
            b.part(TOWER, -76, 96 if slot % 4 else -96, height - 58, (0.4, 0.4, 0.43), 20 * slot)
    b.part(DOOR, depth + (12 if style == "hall" else 26), 0, -12, (0.7, 1.02, 1.06))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(FORT + "Brazier_2", 238, -224, -12, (0.72, 0.72, 0.62))
        return b.actors
    # Bronze braziers warm both ends of the counter and stay clear of the merchant.
    # 청동 화로로 계산대 양 끝을 밝히고 상인 앞은 비워 둔다.
    for s in (-1, 1):
        b.part(FORT + "Brazier_1", 372, s * 276, -12, (0.82, 0.82, 0.98))
        x, y = d.t.offset(*location, 372, s * 276)
        d.t.fx(FIRE, x, y, 58, 0.62)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [DOOR, HALL if FRONTS[slot][0] == "hall" else STONE])


def drift(x, y):
    # Wind-blown snow buries the paving near the walls and leaves the lanes and the seal clear.
    # 바람에 날린 눈이 벽 근처 바닥을 덮고 통로와 중앙 문장은 드러난다.
    edge = pieces.smooth(700, 90, min(1960 - abs(x), 3260 - abs(y)))
    noise = 0.5 + 0.27 * sin(x / 233 + 1.3 * sin(y / 317)) + 0.23 * sin(y / 271 - x / 419)
    lane = pieces.smooth(230, 620, min(abs(y), abs(x - 620), abs(x + 1330)))
    return pieces.smooth(0.5, 0.92, 0.85 * edge + 0.62 * noise * (0.3 + 0.7 * lane))


def slope(x, y):
    far = pieces.outside(x, y, 2260, 3420)
    climb = pieces.smooth(250, 3900, far)
    inside = 41 * drift(x, y) * (1 - pieces.smooth(0, 160, far))
    return -40 + inside + climb * (420 + 260 * sin(x / 1270 + 0.7) * sin(y / 1180)) + pieces.smooth(60, 700, far) * (31 * sin(x / 307 + y / 401) + 17 * sin(y / 163 - x / 251))


def bare(x, y):
    # Rock shows through on steep ground and along the trodden road.
    # 가파른 곳과 사람들이 다닌 길에서 바위가 드러난다.
    steep = abs(slope(x + 60, y) - slope(x - 60, y)) + abs(slope(x, y + 60) - slope(x, y - 60))
    road = exp(-((y - 120 * sin(x / 900)) / 210) ** 2) * (1 if abs(x) > 1700 else 0)
    return pieces.smooth(38, 92, steep) * 0.85 + 0.42 * road


def prepare():
    material = pieces.surface("MI_GlacierSnow", "Snow_Near_01", "Rock_Near_01", (0.86, 0.93, 1.0), (0.74, 0.80, 0.88))
    pieces.heightfield("GlacierSlope", slope, bare, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(FORT + "Door_1", 0, 0, -12, (1.34, 1.2, 1.3), -90)
    for s in (-1, 1):
        b.part(FORT + "Pillar_1", 40, s * 420, -12, (1.1, 1.1, 1.18))
    return b.actors


def rampart(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        b.part(TOWER, 1930, s * 690, -40, (0.82, 0.82, 0.92), 40 * s)
        b.part(TOWER, 1960, s * 3270, -40, (1.1, 1.1, 1.05), 70 * s)
        for i in range(3):
            b.part(ROCKY + f"Crenulater00{4 + (i + (s > 0)) % 3}", 1980, s * (1240 + i * 780), -20, (0.9, 0.78, 0.98), 180)
        for i in range(4):
            b.part(ROCKY + f"Crenulater00{4 + i % 3}", 1420 - i * 930, s * 3300, -30, (0.9, 0.93, 0.56), 90 * s)
        for i in range(5):
            b.part(BATTLEMENT, -1890, s * (760 + i * 500), -16, (1.9, 1, 0.62), 90)
        b.part(TOWER, -1890, s * 3280, -240, (0.7, 0.7, 0.6))


def camp(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 470), (-455, 800), (-1330, 505)):
            d.place(FORT + "Brazier_2", x, s * y, 0, stretch=(0.9, 0.9, 0.62), z=-12, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 142, 0.95)
            d.light(x, s * y, 236, 70, 640)
        d.place(DECO + "firepit", 90, s * 2140, 40 * s, height=205, z=-14, folder="Camp")
        d.t.fx(FIRE, 90, s * 2140, 6, 1.0)
        d.light(90, s * 2140, 120, 62, 620)
        for name, x, y, yaw, tall in (("Boxes1", 160, 1490, 12, 150), ("Barrel1", 60, 1560, 0, 124), ("Barrel1", 150, 1640, 60, 124), ("Barrel1", 30, 2560, 33, 120),
                                      ("Boxes1", 160, 2640, 71, 144), ("Boxes1", -1610, 2150, 15, 132), ("Barrel1", -1560, 2260, 80, 118)):
            d.place(DECO + name, x, s * y, yaw * s, height=tall, z=-14, folder="Camp")
        d.place(ROCKY + "PillarArch001", 1500, s * 470, 90, height=430, z=-14, folder="Sentinels")
        d.place(L.ICE + "/EXO_RockyRuins/StaticMesh/SM_Statue01", -1600, s * 1040, 180 + s * 24, height=400, z=-14, folder="Sentinels")
        # Clear ice breaks through at the corners.
        # 모서리에는 투명한 얼음이 솟는다.
        for x, y, tall in ((1740, 3010, 640), (1610, 3080, 390), (-1700, 3020, 420), (-1580, 3110, 250), (1760, 950, 330)):
            for i in range(3):
                d.place(SHARDS[i % 2], x + 74 * cos(i * tau / 3 + x), s * (y + 74 * sin(i * tau / 3 + x)), rng.randrange(360), height=tall * (1, 0.68, 0.46)[i], z=-34, folder="Shards")
            d.light(x - 90, s * y, 170, 30, 560, (112, 190, 255))


def fjord(d):
    rng = d.rng
    pieces.restyle_horizon(d, PINES, ROCKS, ((HALL, 640), (TOWER, 980), (WOOD + "Snowy_Farm", 560)), slope, lambda x, y: (x, y))
    # A carved giant watches the road beyond the gate.
    # 성문 너머에서 조각된 거인이 길을 지켜본다.
    d.place(ROCKY + "NordHeed01", 3280, -1080, 200, 0.92, z=slope(3280, -1080) - 90, folder="Giant")
    for x, y, yaw, scale, path in ((3000, 1240, 158, 0.72, HALL), (3150, 2440, 201, 0.76, WOOD + "Snowy_Farm"), (4320, 1660, 172, 0.92, HALL), (3180, -2420, 164, 0.76, HALL), (4460, -2250, 190, 0.94, WOOD + "Snowy_Farm")):
        d.place(path, x, y, yaw, scale, z=slope(x, y) - 30, folder="Hamlet")
    for s in (-1, 1):
        for i in range(3):
            x, y = 5350 + 260 * i, s * (560 + i * 1650)
            d.place(CLIFF + ("01a", "02a", "03a")[i], x, y, 180 + s * 14 * i, 1.75, z=slope(x, y) - 260, folder="Cliffs")
        for i in range(4):
            x, y = -1500 + i * 1500, s * (5300 + 140 * (i % 2))
            d.place(CLIFF + ("02a", "01a", "03a", "01a")[i], x, y, -90 * s, 1.5, z=slope(x, y) - 320, folder="Cliffs")
        for i in range(5):
            x, y = 2620 + i * 430, s * (3560 + 210 * (i % 2))
            d.place(SHARDS[i % 2], x, y, i * 71, height=(880, 1240, 700, 1430, 960)[i], z=slope(x, y) - 90, folder="Shards")
        for i in range(26):
            near = i < 12
            x = -2350 + i * 520 + rng.randint(-150, 150) if near else 2450 + (i - 12) * 215 + rng.randint(-90, 90)
            y = s * (rng.randint(3640, 4500) if near else rng.randint(640, 4300))
            d.place(PINES[i % 2], x, y, rng.randrange(360), height=rng.randint(560, 980), z=slope(x, y) - 22, folder="Pines")
        for i in range(22):
            x, y = rng.randint(-2300, 4200), s * rng.randint(3480, 4300)
            path = rng.choice(ROCKS) if i % 3 == 0 else PEAK + ("Snowy_Bush" if i % 3 == 1 else "Snowy_Grass")
            d.place(path, x, y, rng.randrange(360), size=rng.randint(150, 330), z=slope(x, y) - 18, folder="Undergrowth")


def compose(d):
    d.t.ground(L.ground_instance("MI_GlacierHorizon", pieces.SURFACES + "Snow_Near_01_BC", (0.86, 0.93, 1.0), 900, 0.86, 0.9), 60000, -190)
    d.place("GlacierSlope", 0, 0, 0, folder="Ground")
    for i in range(-4, 5):
        for j in range(-7, 8):
            d.place(FORT + "Floor_3", i * 470, j * 470, 90 * ((i * 3 + j) % 4), stretch=(1.815, 1.815, 2), z=-25, folder="Masonry")
    for i in range(7):
        for s in (-1, 1):
            d.place(PEAK + "Snowy_Pathway", s * (2230 + i * 300), 30 * sin(i), 90 * (i % 2), stretch=(1.9, 1.9, 1.6), z=-34, folder="Road")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    rampart(d)
    camp(d)
    fjord(d)
