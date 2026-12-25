from math import cos, exp, radians, sin

import CaravanCamp as camp
import CastleKeep as castle
import GiantSanctum as giant
import TownSetPieces as pieces
import TownThemeLib as L

CAVES = "/Game/DeepElderCaves/Meshes/"
CHESTS = "SM_TreasureChest_"
SPOILS = "/Game/ModularLostRuinKit/Models/"
PALACE = "/Game/PalaceHall/SM/SM_"
COLUMN = PALACE + "Pilar_01"
STATUES = [PALACE + "Statue_" + i for i in ("1", "3", "10")]
VASE = PALACE + "Vase"
DISC = giant.DISC
PAVING = castle.PART + "Stone_Floor_01"
FIRE = giant.FIRE
BOWL = giant.BOWL
ROCKS = camp.CLIFFS

# Warm shafts of light glitter on heaps of gold.
# 쌓인 금화 위로 따뜻한 빛줄기가 반짝인다.
LOOK = {"sky": (7.4, (255, 232, 196), (0.70, 0.70, 0.72), -44, -52), "exposure": 0.58, "saturation": 0.94}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
SHOP_LIGHTS = ((548, 62, 196, 32, 412, (255, 208, 146)), (300, -150, 236, 34, 460, (255, 214, 158)))
ASSETS = {}

# Chest wood, open lid and size of each slot; the last entry is the inn.
# 슬롯마다 상자 색과 뚜껑 열림, 크기를 정하며 마지막은 여관이다.
FRONTS = (("C", True, 4.6), ("A", False, 4.7), ("C", True, 4.7), ("B", True, 4.6), ("C", False, 4.7), ("A", True, 4.7), ("C", True, 4.6), ("C", False, 4.7))


def find(name):
    # Resolve pack props that sit in different subfolders.
    # 하위 폴더가 다른 팩 소품의 경로를 찾는다.
    if not ASSETS:
        for root in (CAVES, SPOILS):
            for path in L.ASSETS.list_assets(root, recursive=True):
                path = path.split(".")[0]
                ASSETS.setdefault(path.rsplit("/", 1)[1], path)
    return L.require(ASSETS.get(name), name)


CRATES = giant.POTS[:2]


def gold():
    metal = L.unreal.load_asset("/Game/PalaceHall/Mat/INST/MI_Gold")
    return {name: metal for name in ("MI_Pilar_01", "MI_Marble", "MI_concrete_01", "MI_concrete_02")}


def piles():
    return [find("SM_Treasure_Pile_" + i) for i in "123"] + [find("SM_Treasure_Set_" + i) for i in "12"]


def half(slot):
    _, opened, size = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, size * (92 if opened else 78) / 2 + 6)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    wood, opened, size = FRONTS[slot]
    inn = slot == 7
    front = 176 if inn else 200
    chest = find(CHESTS + wood + ("_02" if opened else "_01"))
    # The mesh centre shifts back when the lid is open, so align by the chest front.
    # 뚜껑이 열리면 중심이 뒤로 밀리므로 상자 앞면을 기준으로 맞춘다.
    deep = 98 if opened else 56
    b.part(chest, front - deep * size / 2, 0, -14, (size, size * 1.02, size), 0)
    if opened:
        b.part(find("SM_AncientCoinChest_01"), front - 28 * size, 0, 42 * size, (size * 1.16, size * 1.06, size * 1.5))
        b.part(piles()[slot % 3], front - 28 * size, 60 - 40 * (slot % 4), 44 * size, (1.2, 1.6, 1.8), 90)
    for s in (-1, 1):
        b.part(piles()[(slot + (s > 0)) % 3], front + 36, s * 206, -14, (0.72, 0.72, 0.9), 90 * s)
    if inn:
        # The inn is a closed chest with a door cut below the clasp.
        # 여관은 닫힌 상자이며 걸쇠 아래에 문을 냈다.
        b.part("/Game/Village/Meshes/SM_DoorHouse01", front + 5, 0, -10, (1.0, 1.0, 1.02), 90)
        b.part("/Game/Village/Meshes/SM_DoorHouse01_Doorframe02", front + 7, 0, -14, (1.02, 1.4, 1.03), 90)
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        return b.actors
    # A tented awning on gilded poles stands before each chest.
    # 상자 앞마다 금빛 기둥에 천 차양을 친다.
    cloth = pieces.Builder(d, location, group, camp.linen(("01c", "01e", "01c", "02b")[slot % 4]))
    cloth.actors = b.actors
    cloth.part(camp.AWNING, 338, 0, -16, (1.12, 0.98, 1.14), 0)
    gilt = pieces.Builder(d, location, group, gold())
    gilt.actors = b.actors
    if opened:
        gilt.part(VASE, front - 28 * size, 150 - 300 * (slot % 2), 43 * size, (0.62, 0.62, 0.62))
    for s in (-1, 1):
        gilt.part(COLUMN, 446, s * 250, -14, (0.24, 0.24, 0.40))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    wood, opened, _ = FRONTS[slot]
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [find(CHESTS + wood + ("_02" if opened else "_01"))])


def dunes(x, y):
    # Coin dunes bank up around the vault.
    # 보물 창고 둘레로 금화 언덕이 쌓인다.
    far = pieces.outside(x, y, 2150, 3250)
    return -28 + 4 * sin(x / 190) * sin(y / 230) + pieces.smooth(40, 900, far) * (150 + 120 * sin(x / 430 + 0.6) * sin(y / 510)) + 520 * pieces.smooth(1600, 5600, far)


def hoard(x, y):
    far = pieces.outside(x, y, 2100, 3200)
    return min(1, max(0, 0.35 + 0.3 * sin(x / 230 + 1.3 * sin(y / 270)) - 0.3 * pieces.smooth(0, 700, far)))


def prepare():
    material = pieces.surface("MI_TreasureSand", "Sand_Near_01", "Dirt_Near_01", (0.84, 0.76, 0.56), (0.74, 0.66, 0.54))
    pieces.heightfield("TreasureDunes", dunes, hoard, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", gold())
    for s in (-1, 1):
        for t in (0, 1):
            b.part(COLUMN, 20 + 150 * t, s * 390, -20, (0.50, 0.50, 0.74))
        b.part(STATUES[1 if s > 0 else 0], 95, s * 390, 560, (1.2, 1.2, 1.2), 90)
    b.part(PALACE + "Wall_Ornamental", 95, 0, 496, (3.1, 1.3, 0.62), -90)
    b.actors.append(d.place(find(CHESTS + "C_02"), *d.t.offset(1775, 0, 180, 95, 0), 180, stretch=(2.2, 2.2, 2.2), z=606, folder="Waygate"))
    return b.actors


def spoils(d):
    rng, gilt = d.rng, gold()
    heaps = piles()
    for s in (-1, 1):
        # A golden statue rises from a coin mound in each side court.
        # 양쪽 뜰의 금화 더미 위에 황금 조각상이 서 있다.
        for i in range(5):
            a = radians(72 * i)
            d.place(heaps[i % 3], 90 + 150 * cos(a), s * 1530 + 150 * sin(a), 72 * i, 2.3, z=-24, folder="Mounds")
        d.place(STATUES[0 if s > 0 else 1], 90, s * 1530, 180, height=430, z=18, folder="Mounds", swap=gilt)
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(BOWL, x, s * y, 0, height=74, z=-16, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 46, 0.62)
            d.light(x, s * y, 130, 40, 620, (255, 188, 104))
        for i, (x, y, size) in enumerate(((1680, 1080, 3.0), (1690, 2450, 3.6), (-1700, 1500, 2.4), (-1690, 2700, 3.2), (90, 2500, 3.2), (1640, 760, 1.8))):
            kind = "CAB"[i % 3] + ("_02" if i % 2 else "_01")
            d.place(find(CHESTS + kind), x, s * y, 180 + rng.randint(-40, 40), size, z=-24, folder="Chests")
            for n in range(3):
                d.place(heaps[(i + n) % 5], x + rng.randint(-260, 200), s * y + rng.randint(-240, 240), rng.randrange(360), rng.uniform(0.9, 1.8), z=-22, folder="Mounds")
        for i in range(8):
            y = 640 + 330 * i
            d.place(giant.CURB, 2010, s * y, 90, stretch=(1.32, 1.5, 1.6), z=-24, folder="Rampart")
            if i % 2 == 0:
                d.place(COLUMN, 2010, s * y, 0, stretch=(0.46, 0.46, 0.48), z=-24, folder="Rampart", swap=gilt)
                d.place(VASE, 2010, s * y, 0, 1.1, z=318, folder="Rampart", swap=gilt)
        for i in range(12):
            d.place(giant.CURB, 1840 - 334 * i, s * 3150, 0, stretch=(1.32, 1.5, 1.6), z=-24, folder="Rampart")
        for i in range(16):
            x, y = rng.randint(-1850, 1800), s * rng.randint(2900, 3080)
            d.place(find("SM_Coin_Set_" + "123"[i % 3]), x, y, rng.randrange(360), rng.uniform(1.4, 2.6), z=-18, folder="Coins")


def horizon(d):
    rng, gilt = d.rng, gold()
    heaps = piles()
    for s in (-1, 1):
        for i, (x, y, size, yaw) in enumerate(((3000, 1450, 9.5, 190), (3500, 3000, 12.0, 160), (900, 4300, 10.0, -90), (-1200, 4200, 8.5, -80), (4700, 1500, 15.0, 185))):
            d.place(find(CHESTS + ("C_02", "A_01", "C_01", "B_02", "A_02")[i]), x, s * y, yaw * (1 if yaw > 0 else s), size, z=dunes(x, s * y) - 60, folder="Chests")
        for i in range(34):
            x, y = (rng.randint(2350, 5200), s * rng.randint(430, 3800)) if i < 20 else (rng.randint(-2400, 3600), s * rng.randint(3400, 4700))
            d.place(heaps[i % 3], x, y, rng.randrange(360), rng.uniform(2.6, 7.5), z=dunes(x, y) - 14, folder="Mounds")
        for i in range(6):
            x, y = 2500 + 520 * i, s * 470
            d.place(COLUMN, x, y, 0, stretch=(0.8, 0.8, (1.1, 0.6, 1.0, 0.8, 1.1, 0.5)[i]), z=dunes(x, y) - 30, folder="Ruins", swap=gilt)
        for i in range(12):
            x, y = (rng.randint(2500, 5200), s * rng.randint(700, 4200)) if i < 6 else (rng.randint(-2300, 2300), s * rng.randint(3700, 4800))
            d.place(ROCKS[i % 4], x, y, rng.randrange(360), height=rng.randint(160, 420), z=dunes(x, y) - 50, folder="Rocks")
    pieces.restyle_horizon(d, camp.oasis.PALMS, ROCKS, ((COLUMN, 1200), (ROCKS[0], 1100), (ROCKS[2], 1500)), lambda x, y: dunes(x, y) - 20, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_TreasureHorizon", pieces.SURFACES + "Sand_Near_01_BC", (0.76, 0.68, 0.50), 900, 0.86, 0.95), 60000, -200)
    d.place("TreasureDunes", 0, 0, 0, folder="Ground")
    stone = castle.paving()
    for i in range(-6, 6):
        for j in range(-2, 3):
            d.place(PAVING, i * 304 + 160, j * 304, 90 * ((i * 3 + j) % 4), stretch=(1.02, 1.02, 1), z=-25 - (i * i + j) % 3 * 0.6, folder="Masonry", swap=stone)
    for x in (640, -1290):
        for s in (-1, 1):
            for j in range(3, 10):
                d.place(PAVING, x, s * j * 304, 90 * ((j + s) % 4), stretch=(1.4, 1.02, 1), z=-25.6 - j % 2 * 0.6, folder="Masonry", swap=stone)
    d.place(DISC, 0, 0, 0, stretch=(1.1, 1.1, 0.5), z=-14, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    spoils(d)
    horizon(d)
