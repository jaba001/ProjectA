from math import cos, exp, radians, sin, tau

import unreal

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Atlantis_Ruins/Meshes/"
WALL = PACK + "SM_Wall_00"
WINDOW = PACK + "SM_Window_02"
ROSE = PACK + "SM_Window_00"
VAULT = PACK + "SM_Ceiling_01"
OCULUS = PACK + "SM_Ceiling_00"
COLUMN = PACK + "SM_Column_00"
SLENDER = PACK + "SM_Column_02"
BROKEN = PACK + "SM_Column_01"
PLINTH = PACK + "SM_Column_Lowerpart_02"
CAPITAL = PACK + "SM_Column_Upperpart_00"
TRITON = PACK + "SM_Statue_00"
SAGE = PACK + "SM_Statue_01"
DISC = "/Engine/BasicShapes/Cylinder"
CORALS = [PACK + "SM_Coral_00", PACK + "SM_Coral_04"]
WEEDS = [PACK + "SM_Seaweed_00", PACK + "SM_Seaweed_03"]
ROCKS = [PACK + f"SM_Rock_0{i}" for i in (0, 3, 4)]
CLOWN = PACK + "SK_ClownFish_00"
ANGEL = PACK + "SK_AngelFish_00"
TURTLE = PACK + "SK_SeaTurtle_00"
BUBBLES = "/Game/SciFiWorld/Particles/Particles/PS_Bubbles02"
SHAFT = "/Game/Weapon_Pack/Blueprints/Lightshaft/BP_GodRay"
GLOW = (96, 226, 232)

# Filtered daylight falls almost straight down. Teal water swallows everything beyond the last houses.
# 물에 걸러진 빛이 거의 수직으로 내리고 마지막 집 너머는 청록 물빛에 묻힌다.
LOOK = {"sky": (4.6, (150, 226, 240), (0.012, 0.115, 0.150), -64, 28), "fog_density": 0.085, "fog_falloff": 0.06, "fog_start": 4300, "exposure": 0.92, "saturation": 0.96}
OVERVIEW = ((-5060, 0, 4060), (560, 0, 680), 60)
COUNTER = (PACK + "SM_Rocks_Large_02", 330)
CRATES = [CORALS[1], PLINTH]
SHOP_LIGHTS = ((548, 62, 196, 34, 412, (214, 244, 255)), (300, -150, 250, 26, 460, GLOW))

# Seven temples fan out around a round court, and the two nearest the sea king stand on his terrace.
# 신전 일곱 채가 둥근 광장을 부채꼴로 두르며 바다의 왕에게 가까운 두 채는 그의 단 위에 선다.
TERRACE = 96
LAYOUT = ([(1900, -1330, 158), (900, -2240, 136), (-330, -2560, 128), (-1120, -1420, 160), (1900, 1330, 202), (900, 2240, 224), (-330, 2560, 232)], (-1180, 1280))
LIFTS = {0: TERRACE, 4: TERRACE, "exit": TERRACE}
EXIT = (2380, 0, 180)
QUEST = (-120, -520, 184)
FRONTS = (("vault", 640), ("ruin", 600), ("rose", 610), ("vault", 640), ("rose", 610), ("vault", 640), ("ruin", 600), ("vault", 640))


def half(slot):
    return (303 if slot == 7 else 438, 306, FRONTS[slot][1] / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    style = FRONTS[slot][0]
    inn = slot == 7
    front = 210 if inn else 560
    middle = front - 262
    b.part(WINDOW if style == "vault" else WALL, front - 560, 0, -16, (0.8, 0.86, 0.74))
    if style == "vault":
        # A groin vault rests on four fluted columns.
        # 홈 새긴 기둥 네 개가 교차 볼트를 받친다.
        for i in (-1, 1):
            for s in (-1, 1):
                b.part(SLENDER, middle + i * 236, s * 262, -16, (0.62, 0.62, 0.68))
        b.part(OCULUS if slot % 2 else VAULT, middle, 0, 296, (0.92, 0.98, 0.92))
    elif style == "rose":
        b.part(VAULT, middle - 60, 0, 296, (0.80, 0.98, 0.86))
        for s in (-1, 1):
            b.part(WALL, middle - 60, s * 286, -16, (0.6, 0.70, 0.54), 90)
            b.part(COLUMN, front - 14, s * 276, -16, (0.62, 0.62, 0.55))
        b.part(ROSE, front - 520, 0, 296, (0.62, 1.4, 0.62), 90)
    else:
        # Fallen columns leave this temple open to the water.
        # 기둥이 무너져 물속으로 트인 신전이다.
        for i, s, broken in ((-1, -1, False), (-1, 1, False), (1, -1, True), (1, 1, False)):
            b.part(BROKEN if broken else COLUMN, middle + i * 236, s * 266, -16, (0.64, 0.64, 1.0 if broken else 0.58))
        b.part(OCULUS, middle - 120, 0, 326, (0.62, 0.98, 0.84))
    for s in (-1, 1):
        b.part(CORALS[(slot + (s > 0)) % 2], front - 40, s * 372, -20, (2.7, 2.7, 2.7), 50 * s + 31 * slot)
        b.part(WEEDS[(slot + (s < 0)) % 2], front - 330, s * 372, -20, (1.9, 1.9, 2.3), 80 * s)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        return b.actors
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WINDOW if FRONTS[slot][0] == "vault" else WALL])


def seabed(x, y):
    # Sand ripples in the court and a rising reef around it.
    # 광장 주변은 모래 물결이고 바깥은 솟아오르는 암초다.
    far = pieces.outside(x, y, 2100, 2700)
    reef = 210 * exp(-(((x - 4300) / 1500) ** 2 + (y / 1900) ** 2))
    return -26 + 5 * sin(x / 61 + 2 * sin(y / 420)) + pieces.smooth(80, 1300, far) * (130 * sin(x / 540) * sin(y / 610 + 1) + 90 + reef) + 760 * pieces.smooth(2700, 6200, far)


def silt(x, y):
    return min(1, max(0, 0.18 + pieces.smooth(300, 2400, pieces.outside(x, y, 2100, 2700)) * (0.42 + 0.4 * sin(x / 310 + 1.4 * sin(y / 270)))))


def prepare():
    pieces.seal("Atlantis")
    material = pieces.surface("MI_AtlantisSeabed", "Sand_Near_01", "Rock_Near_01", (0.66, 0.84, 0.86), (0.34, 0.52, 0.52))
    pieces.heightfield("AtlantisSeabed", seabed, silt, material)


def gateway(d):
    b = pieces.Builder(d, EXIT, "Waygate")
    for s in (-1, 1):
        b.part(COLUMN, 0, s * 330, -14, (1.1, 1.1, 0.86))
        b.part(TRITON, 60, s * 560, -14, (0.94, 0.94, 0.94), -90)
    b.part(VAULT, 0, 0, 470, (0.6, 1.24, 0.8))
    return b.actors


def marble():
    return L.ground_instance("MI_AtlantisPaving", "/Game/Medieval_Environment/Medieval_Castle_Vol1/Textures/T_CF_01_Stone_Floor_01_BC", (0.74, 0.96, 1.0), 760, 0.86, 0.62)


def disc(d, x, y, radius, top, low, folder="Masonry"):
    d.place(DISC, x, y, 0, stretch=(radius / 50, radius / 50, (top - low) / 100), z=low, folder=folder, material=marble())


def temple(d, x, y, yaw, scale):
    # A closed shrine from the pack's wall, window and vault modules.
    # 팩의 벽·창·볼트 모듈로 짠 닫힌 신전이다.
    b = pieces.Builder(d, (x, y, yaw), "Skyline")
    z = seabed(x, y) - 40
    size = 330 * scale
    for i, path in enumerate((WINDOW, WALL, WALL, WALL)):
        a = 90 * i
        b.part(path, size * cos(radians(a)), size * sin(radians(a)), z, (scale, 1.02 * scale, scale), a)
    b.part(VAULT, 0, 0, z + 590 * scale, (1.18 * scale, 1.18 * scale, 1.2 * scale))
    for i in (-1, 1):
        for s in (-1, 1):
            b.part(COLUMN, i * size, s * size, z, (scale, scale, 1.08 * scale))


def court(d):
    # Concentric marble rings step up to the terrace of the sea king.
    # 동심원 대리석 바닥이 바다의 왕이 선 단까지 이어진다.
    disc(d, 0, 0, 1900, -12, -60)
    disc(d, 2500, 0, 1960, 28, -60, "Terrace")
    disc(d, 2560, 0, 1900, 62, -60, "Terrace")
    disc(d, 2620, 0, 1840, TERRACE - 8, -60, "Terrace")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 3, "Inlay")
    for i in range(16):
        a = tau * (i + 0.5) / 16
        x, y = 1660 * cos(a), 1660 * sin(a)
        if abs(y) < 420 or x > 700 or d.in_shop_view(x, y, 120):
            continue
        d.place(SLENDER if i % 3 else BROKEN, x, y, 0, stretch=(0.9, 0.9, 0.62 if i % 3 else 1.2), z=-20, folder="Colonnade")
    for s in (-1, 1):
        for x, y in ((760, 700), (-760, 760)):
            d.place(PLINTH, x, s * y, 0, z=-16, folder="Lamps")
            d.place(CORALS[0], x, s * y, 40 * s, height=150, z=94, folder="Lamps")
            d.light(x, s * y, 270, 60, 760, GLOW)
        d.place(SAGE, 1290, s * 760, 180, 0.86, z=TERRACE - 14, folder="Statues")
    # The sea king holds his trident over the whole town.
    # 바다의 왕이 도시 전체를 내려다보며 삼지창을 든다.
    disc(d, 3700, 0, 620, 260, -60, "Terrace")
    d.place(TRITON, 3700, 0, 90, 3.0, z=250, folder="Landmark")
    for s in (-1, 1):
        d.light(3180, s * 420, 640, 210, 2100, GLOW)


def reef(d):
    rng = d.rng
    for actor in L.ACTORS.get_all_level_actors():
        if actor.get_actor_label() == d.key + "_Sun":
            # The pack's caustic light function ripples across every lit surface.
            # 팩의 물결 반사광을 해에 걸어 빛 받는 모든 면에 일렁이게 한다.
            caustic = "/Game/Atlantis_Ruins/Material_Instances/MI_Caustic"
            actor.light_component.set_editor_property("light_function_material", L.require(unreal.load_asset(caustic), caustic))
    pieces.restyle_horizon(d, ROCKS, ROCKS, ((ROCKS[0], 1300), (ROCKS[1], 1700), (ROCKS[2], 1500)), seabed, lambda x, y: (x, y))
    for s in (-1, 1):
        for x, y, yaw, scale in ((3300, 1900, 206, 1.1), (4500, 1250, 192, 1.35), (4300, 3050, 212, 1.2), (2300, 3500, 236, 1.0), (5900, 2300, 196, 1.5), (600, 3900, 258, 0.95)):
            temple(d, x, s * y, 360 - yaw if s < 0 else yaw, scale)
        for x, y, height in ((-1500, 3400, 420), (1750, 2900, 360), (-2300, 2500, 380), (3300, 3300, 620), (5200, 700, 700), (1400, 4700, 900), (-300, 4600, 760)):
            d.place(rng.choice(ROCKS), x, s * y, rng.randrange(360), height=height, z=seabed(x, y) - 60, folder="Reef")
    beds = {path: [] for path in CORALS + WEEDS}
    for i in range(620):
        x, y = rng.uniform(-2600, 6200), rng.choice((-1, 1)) * rng.uniform(300, 4900)
        if x * x + y * y < 2020 ** 2 or (x - 2500) ** 2 + y * y < 2060 ** 2 or d.in_shop_view(x, y, 90):
            continue
        path = rng.choice(CORALS + WEEDS * 2)
        tall = rng.uniform(150, 430) if path in WEEDS else rng.uniform(60, 190)
        beds[path].append((x, y, seabed(x, y) - 12, rng.uniform(0, 360), tall))
    for path, spots in beds.items():
        pieces.planted(d, path, spots, "Reef")


def swim(d, path, angle, radius, z, length, rate, x=300, y=0):
    # Fish circle head first. The pack has no swim animation, so the path carries the motion.
    # 물고기는 머리를 앞으로 하고 돈다. 팩에 헤엄 동작이 없어 이동 경로로 움직임을 낸다.
    a = radians(angle)
    actor = d.t.skeletal(path, x + radius * cos(a), y + radius * sin(a), angle + 90, 1, None, z, "Shoals")
    _, extent = actor.get_actor_bounds(False)
    scale = length / (2 * max(extent.x, extent.y))
    actor.set_actor_scale3d(L.vec(scale, scale, scale))
    pieces.orbit(actor, x, y, rate)


def shoals(d):
    rng = d.rng
    for ring in range(4):
        path, x, y = ((CLOWN, 500, -900), (ANGEL, 1200, 1200), (ANGEL, 3600, 0), (CLOWN, -300, 1500))[ring]
        for i in range(7):
            swim(d, path, ring * 70 + i * 13 + rng.uniform(-4, 4), 520 + rng.uniform(-80, 80), 620 + ring * 90 + rng.uniform(-70, 70), rng.uniform(64, 96), 7 + ring, x, y)
    swim(d, TURTLE, 210, 1500, 900, 330, 3.5)
    swim(d, TURTLE, 40, 2300, 1250, 420, 2.6, 1400)
    for s in (-1, 1):
        for x, y in ((-1500, 2300), (1500, 2700), (3000, 900)):
            d.t.fx(BUBBLES, x, s * y, max(0, seabed(x, y)), 1.4)
        for x, y in ((-300, 900), (1500, 500), (3300, 1300)):
            pieces.structure(d, SHAFT, x, s * y, 180, 5, 700, "LightShafts")


def compose(d):
    d.t.ground(L.ground_instance("MI_AtlantisHorizon", pieces.SURFACES + "Sand_Near_01_BC", (0.30, 0.52, 0.56), 900, 0.86, 0.95), 60000, -210)
    d.place("AtlantisSeabed", 0, 0, 0, folder="Ground")
    court(d)
    reef(d)
    shoals(d)
