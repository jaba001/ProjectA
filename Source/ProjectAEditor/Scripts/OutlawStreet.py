from math import cos, radians, sin

import unreal

import CaravanCamp as caravan
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Wild_West/Meshes/"
BUILD = PACK + "Structure/"
PROP = PACK + "Props/"
CLIFFS = [PACK + "Cliff/SM_Cliff_" + i for i in "ABC"]
BARRELS = PROP + "Barrel/SM_Barrel_bunch"
BARREL = PROP + "Barrel/SM_Barrel_low"
SACKS = PROP + "Sack/SM_Sack_bunch"
SACK = PROP + "Sack/SM_Sack_single"
CACTUS = PROP + "Cactus/SM_cactus"
SKULL = PROP + "Bull_Skull/SM_Bull_Skull"
LAMP = PROP + "Oil_Lamp/SM_Oil_Lamp"
CHURN = PROP + "Milk_Can/SM_milk_can"
CHAIR = PROP + "Chair/SM_Chair"
BRIDGE = BUILD + "Rope_Bridge/SM_Rope_Bridg_F"
CHURCH = BUILD + "Church/SM_Church"
GAMBLING = BUILD + "Gambling_Hall/SM_Gambaling_Hall"
TANK = BUILD + "Water_Tank/SM_Water_Tank"
AIRSHIP = PACK + "Airship/SM_Airship"
SMOKE = "/Game/Wild_West/VFX/Niagara/NS_Chimney_Smoke"
DUST = "/Game/DeepElderCaves/Particles/PS_DustBloing_01"
SCRUB = caravan.CLIFFS
EMBER = (255, 176, 104)

# A low sun rakes the street and red dust hangs over the canyon.
# 낮은 해가 거리를 비스듬히 쓸고 협곡에는 붉은 먼지가 떠 있다.
LOOK = {"sky": (7.4, (255, 188, 132), (0.60, 0.32, 0.20), -25, 40), "exposure": 0.62, "saturation": 0.88, "fog_density": 0.04}
OVERVIEW = ((-5060, 0, 4060), (560, 0, 680), 60)
COUNTER = caravan.COUNTER
CRATES = [BARREL, SACK, CHURN]
SHOP_LIGHTS = ((548, 62, 196, 38, 412, (255, 204, 146)), (300, -150, 236, 22, 420, EMBER))

# The street cuts the town at an angle. Along and across are measured from the crossing at the origin.
# 거리는 마을을 비스듬히 가른다. 원점의 네거리에서 길 방향과 옆 방향으로 자리를 잰다.
SLANT = 20


def spot(along, across):
    a = radians(SLANT)
    return along * cos(a) - across * sin(a), along * sin(a) + across * cos(a)


def lot(along, across, yaw):
    x, y = spot(along, across)
    return round(x), round(y), yaw


LAYOUT = ([lot(-1480, -1560, 146), lot(-180, -1560, 146), lot(1080, -1560, 150), lot(2280, -1560, 156), (-1072, 1400, 180), lot(2250, 2250, 220), lot(3360, 1560, 212)], spot(612, 1401))
EXIT = (*spot(3060, 60), 200)

# Each building gives its front axis, front edge, centre line and scale, all measured above ground from the pack mesh.
# 건물마다 정면 축과 정면 끝, 중심선, 배율을 적는다. 값은 팩 메시의 지면 위쪽에서 잰 것이다.
HOUSES = {
    "general": (BUILD + "Genral_Store_A/SM_Genral_Store_A", "x", 7, -410, 0.80),
    "gambling": (GAMBLING, "x", 6, -300, 0.84),
    "smith": (BUILD + "Structure_Store/SM_Structure_Store", "y", 6, 300, 0.84),
    "stable": (BUILD + "Genral_Strore_B/SM_Genral_Strore_B", "y", 6, 296, 0.84),
    "trader": (BUILD + "Trading_House_B/SM_Structure_Trading_House_B", "x", 18, -275, 0.90),
    "wild": (BUILD + "WildWest_Traders/SM_Structure_Wild_West_Traders", "y", 151, 170, 0.80),
    "barn": (BUILD + "Structure_Trading_House_C/SM_Structure_Trading_House_C", "y", 239, -278, 0.80),
    "saloon": (BUILD + "DeadWood_Saloon/SM_Structure_DeadWood_Saloon", "-x", -457, 213, 0.72),
}
FRONTS = ("smith", "general", "gambling", "barn", "trader", "wild", "stable", "saloon")
TOPS = {"general": 567, "gambling": 546, "smith": 760, "stable": 546, "trader": 773, "wild": 828, "barn": 558, "saloon": 600}


def half(slot):
    return (303 if slot == 7 else 438, 306, min(640, TOPS[FRONTS[slot]]) / 2)


def raise_house(b, name, reach, z=-10):
    # Stilts below ground level stay buried, so every building stands with its porch on the street.
    # 지면 아래 지지대는 묻고 현관이 거리에 닿게 세운다.
    path, axis, edge, middle, scale = HOUSES[name]
    box = L.require(unreal.load_asset(path), path).get_bounding_box()
    cx, cy = (box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2
    if axis == "x":
        forward, side, angle = cx - edge, cy - middle, 0
    elif axis == "-x":
        forward, side, angle = edge - cx, middle - cy, 180
    else:
        forward, side, angle = cy - edge, middle - cx, -90
    return b.part(path, reach + forward * scale, side * scale, z + box.min.z * scale, (scale, scale, scale), angle)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    inn = slot == 7
    raise_house(b, FRONTS[slot], 190 if inn else 316)
    front = 150 if inn else 330
    for s in (-1, 1):
        b.part((BARRELS, SACKS, CHAIR)[(slot + (s > 0)) % 3], front, s * 366, -14, (1, 1, 1), 90 * s)
        b.part(LAMP, front - 30, s * 250, 214, (1.2, 1.2, 1.2), 90)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        return b.actors
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [HOUSES[FRONTS[slot]][0]])


def canyon(x, y):
    # The street is flat and the desert climbs into the canyon walls.
    # 거리는 평평하고 사막은 협곡 벽 쪽으로 높아진다.
    far = pieces.outside(x, y, 3300, 3100)
    return -22 + 2 * sin(x / 173) * sin(y / 211) + pieces.smooth(60, 1500, far) * (90 * sin(x / 700) * sin(y / 640) + 60) + 820 * pieces.smooth(2600, 6000, far)


def trail(x, y):
    a = radians(SLANT)
    across = abs(y * cos(a) - x * sin(a))
    return min(1, max(0, 1.1 - pieces.smooth(300, 980, across + 90 * sin(x / 260)) + 0.22 * sin(x / 90) * sin(y / 120)))


def prepare():
    pieces.seal("Outlaw")
    material = pieces.surface("MI_OutlawDesert", "Sand_Near_01", "Dirt_Near_01", (0.92, 0.60, 0.42), (0.80, 0.56, 0.42))
    pieces.heightfield("OutlawDesert", canyon, trail, material)


def gateway(d):
    # A ranch gate with a longhorn skull marks the road out.
    # 소뿔을 단 목장 문이 마을을 나가는 길을 알린다.
    b = pieces.Builder(d, EXIT, "Waygate")
    for s in (-1, 1):
        b.part(caravan.POLE, 0, s * 360, -40, (1.1, 1.1, 1.4))
        b.part(BARRELS, 40, s * 470, -20, (1, 1, 1), 60 * s)
        b.part(LAMP, 60, s * 330, 300, (1.6, 1.6, 1.6), 90)
    b.part(caravan.POLE, 0, -440, 560, (0.9, 0.9, 1.72), roll=90)
    b.part(SKULL, 50, 0, 540, (2.0, 2.0, 2.0), 90)
    return b.actors


def street(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Street")
    for along, across in ((-1500, 600), (-300, -640), (900, 640), (2100, -640)):
        x, y = spot(along, across)
        if not d.in_shop_view(x, y, 90):
            b.part(caravan.POLE, x, y, -40, (0.6, 0.6, 1.0))
            b.part(LAMP, x, y, 360, (1.7, 1.7, 1.7))
            d.light(x, y, 340, 40, 620, EMBER)
    for name, along, across, yaw in (("general", 3700, -1900, 160), ("trader", 4300, 1900, 214), ("wild", 1500, 3700, 226), ("smith", 200, -3100, 150), ("stable", 3100, -3000, 152), ("gambling", 200, 3100, 226)):
        x, y = spot(along, across)
        raise_house(pieces.Builder(d, (x, y, yaw), "Skyline"), name, 0, canyon(x, y) - 14)
        d.t.fx(SMOKE, x, y, 640, 1.0)
    for x, y, yaw in ((-1500, 2700, 30), (*spot(-900, -2650), 150)):
        d.place(TANK, x, y, yaw, 0.62, z=canyon(x, y) - 60, folder="Skyline")
    for i in range(26):
        x, y = spot(rng.uniform(-2300, 3600), rng.choice((-1, 1)) * rng.uniform(420, 940))
        d.place(rng.choice((BARREL, SACK, CHURN, BARREL)), x, y, rng.randrange(360), z=-24, folder="Market")


def badlands(d):
    rng = d.rng
    # Mesas close the canyon. The church and the gambling hall look down from stilts, joined by a rope bridge.
    # 메사가 협곡을 막는다. 교회와 도박장은 높은 지지대 위에서 내려다보고 밧줄 다리가 둘을 잇는다.
    pieces.restyle_horizon(d, [CACTUS], [SCRUB[0], SCRUB[2]], ((CLIFFS[0], 1500), (CLIFFS[1], 1700), (CLIFFS[0], 1200)), canyon, lambda x, y: (x, y))
    for path, x, y, yaw, scale in ((CLIFFS[2], 6900, -400, -90, 0.52), (CLIFFS[1], 5900, 3900, 200, 0.46), (CLIFFS[1], 5700, -4300, 150, 0.44), (CLIFFS[2], 1900, -5400, 180, 0.40),
                                   (CLIFFS[2], 1500, 5500, 0, 0.40), (CLIFFS[0], -1700, -4500, 100, 0.5), (CLIFFS[0], -1700, 4500, 260, 0.5), (CLIFFS[0], 4700, -2500, 170, 0.42), (CLIFFS[0], 4800, 2900, 190, 0.42)):
        d.place(path, x, y, yaw, scale, z=canyon(x, y) - 180, folder="Mesa")
    d.place(CHURCH, 4500, -1500, 70, 0.44, z=-60, folder="Landmark")
    d.place(GAMBLING, 4700, 2050, 196, 0.50, z=-60, folder="Landmark")
    d.place(BRIDGE, 4600, 330, 90, stretch=(1.72, 1.7, 1.2), z=1230, folder="Landmark")
    d.place(AIRSHIP, 3500, -3300, 62, 0.42, z=1080, folder="Landmark")
    spots = []
    for i in range(150):
        x, y = rng.uniform(-2700, 6200), rng.choice((-1, 1)) * rng.uniform(1300, 5000)
        if not d.in_shop_view(x, y, 120) and all((x - a) ** 2 + (y - b) ** 2 > 800 ** 2 for a, b in [s[:2] for s in d.stalls] + [d.inn_position]):
            spots.append((x, y, canyon(x, y) - 16, rng.uniform(0, 360), rng.uniform(130, 340)))
    # The pack cactus has one dense level of detail, so only a few stand as separate meshes.
    # 팩 선인장은 LOD 없이 삼각형이 많아 적은 수만 개별 메시로 세운다.
    for x, y, z, yaw, tall in spots[:20]:
        d.place(CACTUS, x, y, yaw, height=tall, z=z, folder="Cactus")
    for x, y, z, yaw, tall in spots[20:60]:
        d.place(rng.choice(SCRUB), x, y, yaw, height=tall * 0.6, z=z - 20, folder="Rocks")
    for x, y in ((-1400, 0), (900, 500), (2300, 700)):
        d.t.fx(DUST, x, y, 10, 1.6)


def compose(d):
    d.t.ground(L.ground_instance("MI_OutlawHorizon", "/Game/Wild_West/Textures/Tarrain/Sandstone/T_Rock_Sandstone_D", (0.80, 0.52, 0.38), 1400, 0.86, 0.95), 60000, -210)
    d.place("OutlawDesert", 0, 0, 0, folder="Ground")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -18, "Inlay")
    street(d)
    badlands(d)
