from math import cos, hypot, sin, tau

import CaravanCamp as camp
import CastleKeep as castle
import CircusTents as circus
import HarvestVillage as harvest
import TownSetPieces as pieces
import TownThemeLib as L

SKY = circus.SKY
AWNING = camp.AWNING
POLE = camp.POLE
GARLANDS = [SKY + "FlagsSky0" + i + "_6m" for i in "1234"]
LAMPS = SKY + "LampsHanging01_6m"
TABLE = SKY + "PicnicTable01"
FEAST = [SKY + name for name in ("FruitCrate01", "FruitCrate02", "Pumpkins01_Item01", "Barrel01", "Basket01")]
FLOWERS = harvest.FLOWERS
TREES = [SKY + "AutumnTree01", SKY + "AutumnTree02", castle.OAKS[0]]

# Clear holiday noon with warm light on plaster, bunting and flowers.
# 회벽과 깃발, 꽃을 따뜻하게 비추는 맑은 축제날 한낮이다.
LOOK = {"sky": (8.0, (255, 236, 206), (0.58, 0.68, 0.82), -46, -50), "exposure": 0.74, "saturation": 1.02}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = [SKY + "Barrel01", SKY + "FruitCrate01"]
SHOP_LIGHTS = ((548, 62, 196, 30, 412, (255, 208, 152)), (300, -150, 236, 18, 420, (255, 226, 184)))

# Wall height, roof rise and awning cloth of each slot; the last entry is the inn.
# 슬롯마다 벽 높이·지붕 높이·차양 천을 정하며 마지막은 여관이다.
FRONTS = ((356, 226, "02b"), (340, 240, "01c"), (372, 220, "02a"), (348, 232, "02b"), (364, 238, "02a"), (344, 226, "01e"), (358, 230, "01c"), (366, 232, "02b"))


def half(slot):
    height, rise, _ = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, min(520, height + rise) / 2)


def facade(d, slot, location, group):
    height, rise, cloth = FRONTS[slot]
    b = pieces.Builder(d, location, group, {**harvest.boards(), **camp.linen(cloth)})
    inn = slot == 7
    depth, width = (170 if inn else 213), 252
    harvest.cottage(b, height, rise, depth, width)
    harvest.frame(b, height, depth, width)
    b.part(harvest.VILLAGE + "Door_Exterior_Frame_001", depth + 12, 0, -14, (1.15, 1.18, 1.14))
    b.part(harvest.VILLAGE + "Door_Exterior_001_new", depth + 13, 0, -10, (1, 1.18, 1.14))
    b.part(harvest.VILLAGE + "Chimney_Inclined_001", -72, (1 if slot % 2 else -1) * 128, height + rise * 0.24, (1.48, 1.32, 3.1))
    # Bunting hangs along the eaves.
    # 처마를 따라 깃발 줄을 건다.
    b.actors.append(pieces.garland(d, GARLANDS[slot % 4], (*d.t.offset(*location, depth + 46, -264), height - 34), (*d.t.offset(*location, depth + 46, 264), height - 34), group))
    for s in (-1, 1):
        for i, forward in enumerate((depth + 48, depth + 74)):
            for n in range(3):
                d.place(FLOWERS[(slot + n + i) % 4], *d.t.offset(*location, forward, s * (150 + 34 * n)), 57 * n + 90 * i, height=34 + 6 * n, z=-16, folder=group)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(SKY + "Barrel02", 240, -226, -14, (1, 1, 1))
        return b.actors
    b.part(AWNING, 342, 0, -16, (1.12, 0.98, 1.10), 0)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [harvest.WALL, harvest.THATCH] + ([] if slot == 7 else [AWNING]))


def green(x, y):
    far = pieces.outside(x, y, 2300, 3400)
    return -28 + 5 * sin(x / 230 + sin(y / 310)) + pieces.smooth(500, 5200, far) * (380 + 230 * sin(x / 1010 + 0.4) * sin(y / 1170))


def paths(x, y):
    lane = min(abs(y) - 300, abs(x - 640) - 140, abs(x + 1290) - 140, hypot(x, y) - 560)
    return min(1, max(0.04, 0.94 * (1 - pieces.smooth(-40, 170, lane + 44 * sin(x / 130) * sin(y / 150)))))


def prepare():
    material = pieces.surface("MI_FestivalGreen", "Grass_Near_01", "Dirt_Near_01", (0.62, 0.74, 0.40), (0.94, 0.82, 0.66))
    pieces.heightfield("FestivalGreen", green, paths, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", camp.linen("02b"))
    # Flower-wound poles carry banners and three rows of bunting over the road.
    # 꽃을 두른 기둥에 깃발을 걸고 길 위로 깃발 줄을 세 줄 늘인다.
    for s in (-1, 1):
        b.part(POLE, 0, s * 330, -40, (0.9, 0.9, 1.5))
        b.part(SKY + "Banner0" + ("1" if s > 0 else "3"), 40, s * 330, 210, (0.86, 0.86, 0.86), 90)
        b.part(AWNING, 20, s * 560, -30, (0.7, 0.62, 1.2), 0)
        for n in range(8):
            d.place(FLOWERS[n % 4], *d.t.offset(1775, 0, 180, 70 * cos(tau * n / 8), s * 330 + 70 * sin(tau * n / 8)), 45 * n, height=70, z=-20, folder="Waygate")
    b.part(POLE, 30, -320, 540, (0.7, 0.7, 1.24), roll=90)
    for i, z in enumerate((440, 372, 300)):
        b.actors.append(pieces.garland(d, GARLANDS[i], (1735 - 12 * i, -330, z), (1735 - 12 * i, 330, z), "Waygate"))
    return b.actors


def maypole(d, x, y, folder):
    # Ribbons of bunting fan out from a tall maypole.
    # 높은 기둥에서 깃발 줄이 우산살처럼 뻗는다.
    d.place(POLE, x, y, 0, stretch=(0.5, 0.5, 1.2), z=-40, folder=folder)
    for i in range(6):
        a = tau * i / 6
        pieces.garland(d, GARLANDS[i % 4], (x, y, 470), (x + 400 * cos(a), y + 400 * sin(a), 170), folder)
    for i in range(18):
        a = tau * i / 18
        d.place(FLOWERS[i % 4], x + 74 * cos(a), y + 74 * sin(a), 20 * i, height=48, z=-22, folder=folder)


def feast(d):
    rng = d.rng
    for s in (-1, 1):
        maypole(d, 90, s * 1530, "Maypole")
        for i in range(4):
            a = tau * (i + 0.5) / 4
            x, y = 90 + 380 * cos(a), s * 1530 + 380 * sin(a)
            d.place(TABLE, x, y, 90 * i + 45, 1.0, z=-26, folder="Feast")
            d.place(FEAST[i], x + 120, y + 60, rng.randrange(360), 1.0, z=-26, folder="Feast")
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(POLE, x, s * y, 0, stretch=(0.26, 0.26, 0.46), z=-26, folder="Lamps")
            d.place(SKY + "Lantern01_Item04", x, s * (y - 20), 0, 1.1, z=176, folder="Lamps")
            d.light(x, s * (y - 24), 190, 24, 560, (255, 206, 140))
        for i, x in enumerate((1000, 380, -1400)):
            pieces.garland(d, LAMPS if i % 2 else GARLANDS[i], (x + 310, s * 330, 316), (x - 310, s * 330, 316), "Garlands")
        for x in (1310, 690, 70, -1090, -1710):
            d.place(POLE, x, s * 330, 0, stretch=(0.2, 0.2, 0.78), z=-26, folder="Garlands")
        for i, (x, y) in enumerate(((1690, 1100), (1690, 2500), (-1720, 1480), (-1700, 2660), (90, 2540), (-1660, 900))):
            d.place(circus.WAGONS[i % 3], x, s * y, rng.randrange(360), 1.0, z=-26, folder="Wagons")
            d.place(FEAST[i % 5], x + 170, s * (y - 70), rng.randrange(360), 1.0, z=-26, folder="Wagons")
            d.place(circus.HAY[i % 2], x - 190, s * (y + 60), rng.randrange(360), 0.9, z=-26, folder="Wagons")
            d.place(TREES[i % 3], x + 110, s * (y + 240), rng.randrange(360), height=rng.randint(400, 560), z=-40, folder="Trees")
        for i in range(14):
            d.place(SKY + "FenceGarden01_200cm", 2010, s * (640 + 202 * i), 90, 1.0, z=-26, folder="Fences")
        for i in range(18):
            d.place(SKY + "FenceGarden01_200cm", 1900 - 202 * i, s * 3160, 0, 1.0, z=-26, folder="Fences")
    for flower in range(4):
        # Wild flowers fill the grass between the lanes.
        # 길 사이 풀밭을 들꽃으로 채운다.
        spots = []
        while len(spots) < 420:
            x, y = rng.randint(-2100, 2500), rng.choice((-1, 1)) * rng.randint(420, 3700)
            shop = (-1140 < x < -160 or 720 < x < 1660) and abs(y) < 2420
            if paths(x, y) < 0.3 and not shop:
                spots.append((x, y, green(x, y) - 3, rng.randrange(360), rng.randint(26, 52)))
        pieces.planted(d, FLOWERS[flower], spots, "Flowers")


def countryside(d):
    rng = d.rng
    maypole(d, 2900, 0, "Fairground")
    for s in (-1, 1):
        for i, (x, y, color, size) in enumerate(((3100, 1100, "Red", 1.7), (3700, 2300, "Gold", 2.1), (900, 4100, "Blue", 1.8), (-1300, 4000, "Red", 1.7))):
            circus.tent(d, color, x, s * y, 13 * i, (size, size, size * 0.9), green(x, s * y) - 14, "Tents")
        for i, (x, y) in enumerate(((4500, 900), (4900, 3100), (2300, 4300), (-200, 4700))):
            d.place(SKY + ("House03" if i % 2 else "House04"), x, s * y, 40 * i * s + 90, 0.8, z=green(x, s * y) - 30, folder="Houses")
        for i in range(30):
            x, y = (rng.randint(2600, 6200), s * rng.randint(3300, 5200)) if i < 14 else (rng.randint(-2600, 2300), s * rng.randint(4700, 6000))
            d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(520, 860), z=green(x, y) - 24, folder="Trees")
    d.place(SKY + "BellTower01", 5400, 0, 180, 0.34, z=green(5400, 0) - 900, folder="Houses")
    pieces.restyle_horizon(d, TREES, castle.ROCKS, ((SKY + "House03", 1000), (TREES[2], 900)), green, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_FestivalHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.54, 0.65, 0.36), 900, 0.9, 0.95), 60000, -220)
    d.place("FestivalGreen", 0, 0, 0, folder="Ground")
    d.place(SKY + "Pavement_Circle_01", 0, 0, 0, 0.44, z=-54, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -4, "Inlay")
    feast(d)
    countryside(d)
