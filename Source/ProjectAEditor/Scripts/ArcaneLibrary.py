from math import cos, radians, sin

import CastleKeep as castle
import CrimsonAbbey as abbey
import CryptQuarter as crypt
import GothicAcademy as academy
import TownSetPieces as pieces
import TownThemeLib as L

SHELVES = [L.DUNGEON + f"/furniture/SM_PROP_bookshelf_dungeon_0{i}" for i in (2, 4, 3, 1)]
FILLED = [L.DUNGEON + "/small_deco/SM_PROP_book_dungeon_0" + i for i in "89"]
OPEN = L.DUNGEON + "/small_deco/SM_PROP_book_dungeon_06"
PILES = [L.DUNGEON + "/small_deco/SM_PROP_bookpile_dungeon_0" + i for i in "12"]
CLOSED = ["/Game/FantasyInterior01/Meshes/SM_Book_0" + i for i in "123"]
FLASKS = ["/Game/FantasyInterior01/Meshes/SM_Flask_0" + i for i in "123"]
SCROLLS = ["/Game/FantasyInterior01/Meshes/SM_Scroll_0" + i for i in "123"]
RUNES = "/Game/InfinityBladeIceLands/Environments/Ice/EX_Env_Ice_1/StaticMesh/SM_Ex_Rune_"
ORB = "/Game/InfinityBladeIceLands/Environments/Ice/EX_Env_Ice_Artifacts/StaticMesh/SM_Exo_OrbLight1"
POST = academy.POST
CANDLES = abbey.CANDLES
TREES = academy.TREES

# Starlight cools the lawns while candles and rune lamps warm the shelves.
# 별빛이 뜰을 식히고 촛불과 룬 등불이 서가를 데운다.
LOOK = {"sky": (5.0, (196, 204, 255), (0.46, 0.46, 0.72), -44, -56), "exposure": 0.92, "saturation": 0.96}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = [L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02", "/Game/FantasyInterior01/Meshes/SM_Chest_01"]
SHOP_LIGHTS = ((548, 62, 196, 38, 412, (255, 200, 140)), (300, -150, 236, 26, 420, (255, 214, 168)))

# Roof book and shelf height of each slot; the last entry is the inn.
# 슬롯마다 지붕이 되는 책과 서가 높이를 정하며 마지막은 여관이다.
FRONTS = (("open", 344), ("stack", 332), ("open", 352), ("stack", 340), ("open", 336), ("stack", 348), ("open", 340), ("stack", 336))
CROWNS = {"open": 150, "stack": 230}


def half(slot):
    roof, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[roof]) / 2)


def book(b, index, forward, side, z, wide, deep, thick, angle=90):
    # A closed book lies flat; its long edge is X in the pack.
    # 덮은 책은 눕혀 놓으며 팩에서 긴 변이 X축이다.
    size = ((58, 40, 14), (54, 36, 10), (48, 28, 6))[index % 3]
    return b.part(CLOSED[index % 3], forward, side, z, (wide / size[0], deep / size[1], thick / size[2]), angle)


def shelved(b, height, depth, width, seed, z=-14):
    # Bookcases stand back to back as the walls.
    # 서가를 바깥으로 세워 벽으로 쓴다.
    tall = (height - z) / 254
    for i, side in enumerate((-172, 172)):
        b.part(SHELVES[(seed + i) % 3], depth - 26, side, z, (0.90, 0.9, tall), -90)
        for row in range(3):
            b.part(FILLED[(seed + row + i) % 2], depth - 12, side - 30 + 26 * (row % 2), z + (0.12 + 0.26 * row) * (height - z), (1.25, 1.25, 1.35), -90)
    for s in (-1, 1):
        for i in (-1, 1):
            b.part(SHELVES[(seed + i + s) % 3], i * depth / 2, s * (width - 26), z, (depth / 180, 0.9, tall), 0 if s > 0 else 180)
    for i in (-1, 0, 1):
        b.part(SHELVES[(seed + i) % 3], 26 - depth, i * 167, z, (0.93, 0.9, tall), 90)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    roof, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 208), 250
    shelved(b, height, depth, width, slot)
    b.part(crypt.part("Doorway_Smooth_01"), depth - 8, 0, -14, (0.9, 0.98, 1.0), 0)
    b.part(crypt.part("Door_01"), depth - 20, 0, -12, (1.2, 1.32, 1.02), 0)
    for s in (-1, 1):
        for i in (-1, 1):
            b.part(POST, i * (depth - 6), s * (width - 2), -14, (0.50, 0.50, (height + 20) / 236))
    # Giant books make the roof.
    # 거대한 책이 지붕이 된다.
    book(b, 1, 0, 0, height - 6, 2 * width + 70, 2 * depth + 60, 34)
    if roof == "open":
        b.part(OPEN, 0, 0, height + 26, ((2 * width + 40) / 60, (2 * depth + 30) / 48, 9.0), 90)
        b.part(CANDLES[slot % 3], -depth + 70, -170, height + 62, (2.4, 2.4, 2.4))
        b.part(academy.BOOKS[slot % 4], -depth + 60, 170, height + 62, (3.0, 3.0, 3.0), 30)
    else:
        book(b, 0, -6, 8, height + 28, 2 * width - 20, 2 * depth - 20, 92, 97)
        book(b, 2, 4, -14, height + 120, 2 * width - 110, 2 * depth - 90, 52, 78)
        b.part(FLASKS[slot % 3], 20, -60, height + 172, (1.6, 1.6, 1.6))
        b.part(CANDLES[slot % 3], -30, 70, height + 172, (2.0, 2.0, 2.0))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(ORB, 238, -226, -14, (0.9, 0.9, 0.9))
        d.light(*d.t.offset(*location, 238, -226), 120, 24, 420, (150, 190, 255))
        return b.actors
    # A thin book on stone posts shelters the counter.
    # 돌기둥에 얹은 얇은 책이 계산대를 가린다.
    book(b, 2, 330, 0, 264, 2 * width + 40, 250, 26)
    for s in (-1, 1):
        b.part(POST, 428, s * (width - 14), -14, (0.62, 0.62, 1.19))
        b.part(PILES[(slot + (s > 0)) % 2], 262, s * 212, -12, (1.9, 1.9, 1.9), 60 * slot)
        b.part(CANDLES[(slot + (s > 0)) % 3], 402, s * 196, -12, (1.7, 1.7, 1.7))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [SHELVES[0], POST, CLOSED[1]])


def lawn(x, y):
    far = pieces.outside(x, y, 2200, 3300)
    return -32 + 4 * sin(x / 180) * sin(y / 200) + pieces.smooth(400, 5200, far) * (420 + 200 * sin(x / 870 + 0.4) * sin(y / 930))


def walks(x, y):
    return min(1, max(0, 0.16 + 0.24 * sin(x / 241 + sin(y / 293)) + 0.12 * sin(x / 91) * sin(y / 107)))


def prepare():
    material = pieces.surface("MI_MageTowerLawn", "Grass_Near_01", "Dirt_Near_01", (0.40, 0.50, 0.52), (0.48, 0.46, 0.54))
    pieces.heightfield("MageTowerLawn", lawn, walks, material)


def pillar(d, x, y, z, count, size, folder, spire=True):
    # Leaning stacks of books rise like towers.
    # 책을 엇갈려 쌓아 탑처럼 세운다.
    b = pieces.Builder(d, (x, y, 0), folder)
    top = z
    for i in range(count):
        thick = size * (0.26, 0.19, 0.15)[i % 3]
        wide = size * (1 - 0.35 * i / count)
        book(b, i, 0, 0, top, wide, wide * 0.72, thick, 37 * i + x % 90)
        top += thick - 2
    if spire:
        scale = size * 0.6 / 1000
        b.part(academy.SPIRE, 0, 0, top - 6, (scale, scale, scale * 0.8))
    return top


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    # Two stacks of books carry an open spell book over the road.
    # 책더미 두 개가 길 위로 펼친 마법서를 받친다.
    for s in (-1, 1):
        z = -20
        for i in range(8):
            thick = (74, 58, 44)[i % 3]
            book(b, i, 0, s * 400, z, 270 - 8 * i, 210 - 6 * i, thick, 90 + (13, -9, 6)[i % 3])
            z += thick - 1
        b.part(ORB, 96, s * 246, -14, (1.3, 1.3, 1.3))
        d.light(1660, s * 246, 150, 40, 800, (150, 190, 255))
    b.part(OPEN, 0, 0, 440, (17.5, 8.0, 9.0), 90)
    return b.actors


def garden(d):
    rng = d.rng
    for s in (-1, 1):
        # A rune circle glows in each side court.
        # 양쪽 뜰에 룬 마법진이 빛난다.
        d.place(RUNES + "Circle_1", 90, s * 1530, 0, 0.46, z=-24, folder="Runes")
        for i in range(5):
            a = radians(72 * i)
            d.place(RUNES + "Stone_1", 90 + 380 * cos(a), s * 1530 + 380 * sin(a), 72 * i, 0.62, z=-40, folder="Runes")
        d.place(OPEN, 90, s * 1530, 90 + 20 * s, 3.4, z=150, folder="Runes")
        d.light(90, s * 1530, 110, 90, 900, (120, 170, 255))
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(ORB, x, s * y, 0, 1.35, z=-24, folder="Lamps")
            d.light(x, s * (y - 30), 176, 34, 640, (160, 194, 255))
        for i in range(8):
            d.place(SHELVES[i % 3], 2010, s * (700 + 340 * i), 90, stretch=(1.84, 1.6, 1.02), z=-30, folder="Rampart")
            d.place(FILLED[i % 2], 1984, s * (700 + 340 * i), 90, 2.9, z=60, folder="Rampart")
        for i in range(11):
            d.place(SHELVES[(i + 1) % 3], 1800 - 344 * i, s * 3160, 180 if s > 0 else 0, stretch=(1.88, 1.6, 1.02), z=-30, folder="Rampart")
        for i, (x, y) in enumerate(((1660, 1080), (1690, 2520), (-1700, 1480), (-1690, 2640), (90, 2460), (-1660, 900))):
            pillar(d, x, s * y, -28, 4 + i % 3, 170 + 30 * (i % 3), "Stacks", False)
            d.place(PILES[i % 2], x - 180, s * (y + 60), rng.randrange(360), 2.6, z=-26, folder="Stacks")
            d.place(SCROLLS[i % 3], x + 30, s * (y - 170), rng.randrange(360), 2.0, z=-20, folder="Stacks")
        for i in range(5):
            # Books drift above the outer walk.
            # 바깥 길 위로 책이 떠다닌다.
            d.place(OPEN if i % 2 else CLOSED[i % 3], 1500 - 760 * i, s * (2720 + 60 * (i % 2)), rng.randrange(360), 2.8, z=330 + 60 * (i % 3), folder="Floating", pitch=rng.randint(-18, 18))


def archive(d):
    # Colossal shelves curve around the valley and a tower of books crowns it.
    # 거대한 서가가 골짜기를 두르고 책의 탑이 그 위에 솟는다.
    rng = d.rng
    for level in range(2):
        radius, count = 3300 + 900 * level, 9 + 4 * level
        for i in range(count):
            turn = -64 + 128 * i / (count - 1)
            if abs(turn) < 11:
                continue
            a = radians(turn)
            x, y = 300 + radius * cos(a), radius * 1.10 * sin(a)
            d.place(SHELVES[i % 3], x, y, turn + 90, stretch=(4.1, 3.4, 3.5 + level * 1.2), z=lawn(x, y) - 40, folder="Archives")
            for n in range(3):
                d.place(FILLED[(i + n) % 2], x - 60 * cos(a), y - 60 * sin(a), turn + 90, 8.0, z=lawn(x, y) + 90 + n * 230, folder="Archives")
    pillar(d, 4700, 0, lawn(4700, 0) - 60, 11, 1500, "Tower")
    for s in (-1, 1):
        pillar(d, 3900, s * 1250, lawn(3900, s * 1250) - 40, 8, 760, "Tower")
        pillar(d, 1500, s * 4300, lawn(1500, s * 4300) - 40, 7, 800, "Tower")
        pillar(d, -1000, s * 4400, lawn(-1000, s * 4400) - 40, 6, 700, "Tower")
        for i in range(16):
            x, y = rng.randint(-2600, 2400), s * rng.randint(3500, 5200)
            d.place(TREES[i % len(TREES)], x, y, rng.randrange(360), height=rng.randint(480, 820), z=lawn(x, y) - 24, folder="Trees")
    pieces.restyle_horizon(d, TREES, academy.CLIFFS, ((academy.SPIRE, 1500), (RUNES + "Stone_1", 1100)), lawn, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_MageTowerHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.34, 0.42, 0.46), 900, 0.9, 0.95), 60000, -220)
    d.place("MageTowerLawn", 0, 0, 0, folder="Ground")
    stone = academy.polished()
    for i in range(-5, 5):
        for j in (-0.5, 0.5):
            d.place(academy.PAVEMENT, i * 402 + 180, j * 402, 90 * (i * 3 % 4), stretch=(1.01, 1.01, 1), z=-30 - (i * i) % 3 * 0.6, folder="Masonry", swap=stone)
    for x in (640, -1290):
        for s in (-1, 1):
            for j in range(1, 7):
                d.place(academy.PAVEMENT, x, s * (j + 0.5) * 402, 90 * ((j + s) % 4), stretch=(1.0, 1.01, 1), z=-31.5 - j % 2 * 0.6, folder="Masonry", swap=stone)
    d.place(RUNES + "Circle_1", 0, 0, 0, 0.50, z=-32, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -4, "Inlay")
    garden(d)
    archive(d)
