from math import sin

import CrimsonAbbey as abbey
import TownSetPieces as pieces
import TownThemeLib as L

LOG = "/Game/Village/Meshes/SM_Loghouse01_"
YARD = "/Game/Village/Meshes/SM_"
FRONT = LOG + "Shortside_NoWindows01"
WINDOWS = LOG + "Shortside_Windows01"
GABLES = [LOG + "RoofFrame01_FrontBoards0" + i for i in ("2", "3", "1")]
ROOFS = [LOG + "Roofing0" + i for i in ("1", "2", "3")]
RAFTERS = LOG + "RoofFrame03"
DOOR = YARD + "DoorHouse01"
FRAME = YARD + "DoorHouse01_Doorframe02"
CANOPY = YARD + "Porch01_Roofing01"
POLE = YARD + "FenceHigh01_Pole"
FENCES = [YARD + "FenceHigh0" + i for i in ("2", "3", "1")]
LOW = YARD + "FenceLow04"
WEBS = ["/Game/FantasyInterior01/Meshes/SM_Spiderwebs_0" + i for i in ("6", "2", "4", "1", "5")]
SHEETS = ["/Game/Fantastic_Dungeon_Pack/meshes/props/environment/SM_PROP_spiderweb_dungeon_0" + i for i in ("2", "3")]
TREES = abbey.TREES
GRASS = abbey.GRASS
ROCKS = abbey.ROCKS
CANDLES = abbey.CANDLES
SPIDER = "/Game/InfinityBladeAdversaries/Enemy/Enemy_Great_Spider/SK_Greater_Spider"
CRAWL = "/Game/InfinityBladeAdversaries/Enemy/Enemy_Great_Spider/Enemy_SpiderGreater_Animation/ExoGame_Greater_Spider_Idle"
SPIDERLING = "/Game/InfinityBladeAdversaries/Enemy/Enemy_Spiderling/SK_Spiderling"
SMOKE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara"

# Cold moonlight catches the webs over an abandoned timber village.
# 버려진 통나무 마을을 뒤덮은 거미줄이 차가운 달빛에 드러난다.
LOOK = {"sky": (5.2, (196, 214, 255), (0.40, 0.46, 0.58), -40, -54), "exposure": 0.80, "saturation": 0.86}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = abbey.COUNTER
CRATES = abbey.CRATES
SHOP_LIGHTS = ((548, 62, 196, 38, 412, (255, 192, 128)), (300, -150, 236, 18, 420, (255, 208, 160)))

# Wall height, gable and roof of each slot; the last entry is the inn.
# 슬롯마다 벽 높이와 박공·지붕을 정하며 마지막은 여관이다.
FRONTS = ((318, 0, 0), (300, 1, 1), (326, 0, 2), (306, 1, 0), (320, 0, 1), (312, 1, 2), (302, 0, 0), (322, 0, 1))


def half(slot):
    return (303 if slot == 7 else 438, 304, (FRONTS[slot][0] + 206) / 2)


def web(b, index, forward, side, z, size, angle=-90):
    b.part(WEBS[index % 5], forward, side, z, (size, size, size), angle)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    height, gable, roof = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 208), 250
    tall = (height + 14) / 394
    # Log walls close every side; the boarded gable faces the square.
    # 사방을 통나무 벽으로 막고 판자 박공이 광장을 본다.
    b.part(FRONT, depth - 16, 0, -14, (2 * width / 768, 1, tall), -90)
    b.part(FRONT, 16 - depth, 0, -14, (2 * width / 768, 1, tall), 90)
    for s in (-1, 1):
        b.part(WINDOWS, 0, s * (width - 16), -14, (2 * depth / 768, 1, tall), 0 if s > 0 else 180)
    for i, side in ((gable, 1), (2, -1)):
        b.part(GABLES[i], side * (depth - 6), 0, height - 6, (0.70, 1, 0.52), -90 * side)
    b.part(ROOFS[roof], 0, 0, height - 34, (0.70, (2 * depth + 74) / 1394, 0.56), -90)
    b.part(DOOR, depth + 8, 0, -10, (1.0, 1.0, 1.06), 90)
    b.part(FRAME, depth + 10, 0, -14, (1.02, 1.2, 1.06), 90)
    for s in (-1, 1):
        web(b, slot + (s > 0), depth + 14, s * 172, height - 172, 3.6)
        web(b, slot + 2, depth * 0.4, s * (width + 12), height - 190, 4.4, 0)
    web(b, slot + 1, depth + 40, 0, height + 6, 3.4)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(CANDLES[0], 226, -206, -12, (2.2, 2.2, 2.2))
        return b.actors
    # A sagging felt lean-to covers the counter.
    # 처진 방수포 처마가 계산대를 덮는다.
    b.part(CANOPY, 326, 0, 226, (0.44, 0.88, 0.9), 0)
    for s in (-1, 1):
        b.part(POLE, 436, s * 236, -14, (2.2, 2.2, 1.52))
        web(b, slot + 3 * (s > 0), 440, s * 176, 122, 3.2)
        b.part(CANDLES[(slot + (s > 0)) % 3], 268, s * 206, -12, (1.9, 1.9, 1.9))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [FRONT, DOOR] + ([] if slot == 7 else [CANOPY]))


def hollow(x, y):
    far = pieces.outside(x, y, 2150, 3200)
    return -28 + 7 * sin(x / 210 + sin(y / 260)) + pieces.smooth(80, 4200, far) * (300 + 240 * sin(x / 900) * sin(y / 1050)) + pieces.smooth(30, 500, far) * 34 * sin(x / 170 + y / 230)


def lanes(x, y):
    lane = min(abs(y + 60 * sin(x / 600)) - 190, abs(x - 640) - 120, abs(x + 1290) - 120, (x * x + y * y) ** 0.5 - 420)
    return min(1, max(0.14, 0.9 * (1 - pieces.smooth(-40, 210, lane + 60 * sin(x / 150) * sin(y / 130)))))


def prepare():
    material = pieces.surface("MI_SpiderHollow", "Grass_Near_01", "Dirt_Near_01", (0.50, 0.50, 0.44), (0.52, 0.49, 0.48))
    pieces.heightfield("SpiderHollow", hollow, lanes, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    # Two dead trees lean together and hold a web across the road.
    # 죽은 나무 두 그루가 길 위로 거미줄을 걸고 있다.
    for s in (-1, 1):
        b.actors.append(d.place(TREES[0 if s > 0 else 1], 1790, s * 520, 90 + 90 * s, height=900, z=-40, folder="Waygate"))
        for i in range(2):
            b.part(POLE, 20 + 14 * i, s * (330 + 46 * i), -20, (4.2, 4.2, 3.5))
        b.part(SHEETS[1], 30, s * 236, 250, (1.3, 1.0, 1.25), -90)
        web(b, 0 if s > 0 else 1, 34, s * 200, 330, 6.4)
    b.part(POLE, 24, -400, 520, (4.0, 4.0, 4.9), roll=90)
    web(b, 0, 36, 0, 300, 7.4)
    return b.actors


def yard(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Webs")
    for s in (-1, 1):
        for i in range(8):
            d.place(FENCES[(i + (s > 0)) % 3], 2020, s * (640 + 312 * i), 90, 1.05, z=-26, folder="Fences")
        for i in range(12):
            d.place(FENCES[(i * 2 + (s > 0)) % 3] if i % 5 else LOW, 1800 - 316 * i, s * 3130, 0, 1.05, z=-26, folder="Fences")
        # A web-wrapped well dominates each side court.
        # 양쪽 뜰 가운데에 거미줄에 감긴 우물이 있다.
        d.place("/Game/SkyTown/Meshes/SM_Well02", 90, s * 1530, 90 * s, 1.15, z=-26, folder="Well")
        for i in range(4):
            web(b, i, 90 + (0, 130, 0, -130)[i], s * 1530 + (130, 0, -130, 0)[i], 40, 5.2, 90 * i)
        for i, (x, y, tall) in enumerate(((1700, 1090, 900), (1690, 2760, 1050), (-1700, 1480, 760), (-1720, 2860, 980), (90, 2350, 920), (90, 2900, 700))):
            yaw = rng.randrange(360)
            d.place(TREES[i % 3], x, s * y, yaw, height=tall, z=-40, folder="Trees")
            for n in range(2):
                b.part(SHEETS[n], x + 50 - 80 * n, s * y + 90 - 170 * n, 150 + 90 * n, (1.7, 1, 1.7), 40 + 70 * n)
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(POLE, x, s * y, 0, stretch=(2.6, 2.6, 1.5), z=-26, folder="Lamps")
            d.place("/Game/SkyTown/Meshes/SM_Lantern01_Item04", x, s * (y - 24), 0, 1.0, z=164, folder="Lamps")
            d.light(x, s * (y - 40), 190, 28, 560, (255, 188, 120))
            web(b, 1 if x > 0 else 0, x - 8, s * (y + 34), 130, 2.8)
        # Living spiders wait outside the fences.
        # 울타리 밖에서 거미가 기다린다.
        d.t.skeletal(SPIDER, *d.point(2350, s * 1250), 180 - 24 * s + d.turn, 1.5, CRAWL, z=hollow(2350, s * 1250) - 6, folder="Spiders", start=1.4 if s > 0 else 0)
        for x, y in ((1610, 860), (330, 1820), (-1600, 2250)):
            d.t.skeletal(SPIDERLING, *d.point(x, s * y), 200 * s + x % 90 + d.turn, 0.55, z=-24, folder="Spiders")
        d.t.fx(SMOKE, 1400, s * 3300, -120, 3.0)
        # Silk cocoons hang around the wrecked carts.
        # 부서진 수레 둘레에 고치가 쌓여 있다.
        for x, y in ((1650, 760), (-1650, 2060)):
            d.place("/Game/SkyTown/Meshes/SM_Cart02", x, s * y, 70 * s, 1.0, z=-26, folder="Carts")
            web(b, 3, x, s * y, 60, 4.2, 30)
        for i in range(12):
            x, y = rng.randint(-1900, 1900), s * rng.randint(2920, 3080)
            d.place(rng.choice(ROCKS), x, y, rng.randrange(360), height=rng.randint(24, 60), z=-32, folder="Rocks")
    for path in GRASS[:2]:
        spots = []
        for i in range(420):
            x, y = rng.randint(-2600, 3000), rng.choice((-1, 1)) * rng.randint(420, 3700)
            if lanes(x, y) < 0.35 and not (-1110 < x < -160 or 750 < x < 1660):
                spots.append((x, y, hollow(x, y) - 3, rng.randrange(360), rng.randint(26, 64)))
        pieces.planted(d, path, spots, "Grass")


def outskirts(d):
    rng = d.rng
    for s in (-1, 1):
        for i, (x, y, yaw) in enumerate(((2950, 1500, 190), (3100, 2900, 160), (1000, 4150, -95), (-1100, 4100, -80))):
            z = hollow(x, s * y) - 40
            b = pieces.Builder(d, (x, s * y, yaw if s > 0 else -yaw), "Ruins")
            b.part(FRONT, 640, 0, z, (1, 1, 1), -90)
            b.part(FRONT, -640, 0, z, (1, 1, 1), 90)
            for t in (-1, 1):
                b.part(LOG + ("LongSide_Windows01" if i % 2 else "LongSide_Doorway01"), 0, t * 364, z, (1, 1, 1), 90)
            b.part(GABLES[(i + (s > 0)) % 2], 644, 0, z + 390, (1, 1, 1), -90)
            b.part(RAFTERS if i % 2 else ROOFS[i % 3], 0, 0, z + (210 if i % 2 else 320), (1, 1, 1), -90)
            for n in range(3):
                b.part(SHEETS[n % 2], 690, (n - 1) * 230, z + 180, (1.9, 1, 1.9), -90)
        for i in range(30):
            x, y = (rng.randint(2300, 5400), s * rng.randint(420, 4200)) if i < 16 else (rng.randint(-2400, 4200), s * rng.randint(3400, 5200))
            d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(700, 1350), z=hollow(x, y) - 40, folder="Trees")
    d.t.skeletal(SPIDER, *d.point(4300, 380), 184 + d.turn, 4.2, CRAWL, z=hollow(4300, 380) - 20, folder="Spiders", start=0.6)
    pieces.restyle_horizon(d, TREES, ROCKS, ((TREES[0], 1500), (TREES[2], 1700), (TREES[1], 1400)), hollow, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_SpiderHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.36, 0.38, 0.36), 900, 0.9, 0.95), 60000, -220)
    d.place("SpiderHollow", 0, 0, 0, folder="Ground")
    d.place("/Game/SkyTown/Meshes/SM_Pavement_Circle_01", 0, 0, 0, 0.40, z=-54, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -4, "Inlay")
    yard(d)
    outskirts(d)
