from math import exp, sin

import CastleKeep as castle
import GothicAcademy as academy
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/PalaceHall/SM/SM_"
WALL = PACK + "wall_base_big"
PLAIN = PACK + "BlankWall_300cm"
DADO = PACK + "Wall_Base"
DOORS = PACK + "Window_Square"
WINDOW = PACK + "Window_Squar_Single"
ARCHED = PACK + "Window_Round"
COLUMN = PACK + "Pilar_01"
BEAM = PACK + "Bar"
SLAB = PACK + "Floor"
RAIL = PACK + "Trail"
FENCE = PACK + "Trail_02"
VASE = PACK + "Vase"
STATUES = [PACK + "Statue_" + i for i in ("1", "3", "10", "3")]
DOME = "/Game/ModularTemplePlaza/Models/Temple/SM_TempleRoof"
PAVEMENT = castle.PART + "Stone_Floor_01"
FOUNTAIN = academy.FOUNTAIN
LAMP = academy.LAMP
BUSH = "/Game/SkyTown/Meshes/SM_Bush01"
OAKS = castle.OAKS
MATERIALS = "/Game/PalaceHall/Mat/INST/"

# Clear morning light over cream walls, gilded trim and slate blue roofs.
# 크림색 벽과 금장식, 푸른 석판 지붕 위로 맑은 아침 햇빛이 비친다.
LOOK = {"sky": (7.2, (255, 238, 212), (0.54, 0.64, 0.80), -43, -54), "exposure": 0.40, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = [academy.PACK + "Clutter/SM_Box_01a", academy.PACK + "Clutter/SM_Barrel"]
SHOP_LIGHTS = ((548, 62, 196, 28, 412, (255, 210, 160)), (300, -150, 236, 12, 420, (255, 226, 190)))

# Roof and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕과 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("terrace", 430), ("slate", 398), ("dome", 412), ("slate", 410), ("terrace", 420), ("dome", 404), ("slate", 402), ("dome", 416))
CROWNS = {"terrace": 190, "slate": 220, "dome": 210}


def palette():
    cream = {"Lerp CLR": (0.66, 0.59, 0.48, 1)}
    swaps = dict(academy.polished())
    for name, tone in (("MI_concrete_01", 0.82), ("MI_concrete_02", 0.82), ("MI_Pilar_01", 0.42), ("MI_Marble", 0.62)):
        swaps[name] = L.tint_instance("MI_Capital_" + name[3:], MATERIALS + name, cream, {"Lerp to CLR": tone})
    pale = {f"Layer_0{i}_BC_Coloration": tone for i, tone in ((0, (0.98, 0.90, 0.76, 1)), (1, (0.90, 0.82, 0.69, 1)), (2, (0.60, 0.55, 0.48, 1)), (4, (0.80, 0.73, 0.61, 1)))}
    swaps["MI_CF_01_Stone_Floor_01"] = L.tint_instance("MI_CapitalPaving", castle.STONE, pale)
    # Plastered gables replace the rubble of the cathedral pack.
    # 성당 팩의 거친 돌 박공을 매끈한 회벽으로 바꾼다.
    for slot in L.require(L.unreal.load_asset(academy.GABLE), academy.GABLE).static_materials:
        swaps[slot.material_interface.get_name()] = swaps["MI_concrete_02"]
    return swaps


def shade():
    # Dark rooms behind the glazing.
    # 유리창 뒤에 어두운 실내를 만든다.
    return {"MI_concrete_01": L.tint_instance("MI_CapitalShade", MATERIALS + "MI_concrete_01", {"Lerp CLR": (0.035, 0.045, 0.075, 1)}, {"Lerp to CLR": 1.0, "Base multiply": 0.5})}


def half(slot):
    roof, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[roof]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, palette())
    dark = pieces.Builder(d, location, group, shade())
    dark.actors = b.actors
    roof, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (170 if inn else 206), 250
    b.around(WALL, 0, 0, -14, depth, width, 334, (height + 14) / 438, 0.36, 28)
    # Glazed double doors stand between tall windows.
    # 유리 여닫이문 양옆에 긴 창을 낸다.
    dark.part(PLAIN, depth + 1, 0, -12, (0.47, 0.35, 0.345), -90)
    b.part(DOORS, depth + 6, 0, -12, (0.50, 0.7, 0.49), -90)
    for s in (-1, 1):
        dark.part(PLAIN, depth + 1, s * 158, 34, (0.24, 0.35, 0.275), -90)
        b.part(WINDOW, depth + 6, s * 158, 32, (0.54, 0.7, 0.40), -90)
        for i in (-1, 1):
            b.part(COLUMN, i * (depth - 4), s * (width - 4), -14, (0.26, 0.26, (height + 16) / 722))
            dark.part(PLAIN, i * depth * 0.42, s * (width + 1), 34, (0.24, 0.35, 0.275), 0)
            b.part(WINDOW, i * depth * 0.42, s * (width + 6), 32, (0.54, 0.7, 0.40), 0)
    if roof == "slate":
        academy.pitched(b, height, depth, width, 196)
    else:
        b.part(SLAB, 0, 0, height - 8, ((2 * depth + 50) / 100, (2 * width + 50) / 100, 1.6))
        for i in (-1, 1):
            b.part(RAIL, i * (depth + 8), 0, height + 6, ((2 * width + 14) / 352, 1, 0.44), 90)
            b.part(RAIL, 0, i * (width + 8), height + 6, ((2 * depth + 14) / 352, 1, 0.44), 0)
            for s in (-1, 1):
                b.part(VASE, i * (depth + 4), s * (width + 4), height + 4, (0.46, 0.46, 0.46))
    if roof == "dome":
        b.part(DOME, -10, 0, height + 8, ((2 * depth - 40) / 1765, (2 * depth - 40) / 1758, 0.40))
    elif roof == "terrace":
        b.part(STATUES[slot % 4], depth - 46, 0, height + 6, (0.86, 0.86, 0.86), 90)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(VASE, 236, -222, -14, (0.62, 0.62, 0.62))
        return b.actors
    # A balcony on slim columns shelters the counter.
    # 가는 기둥이 받치는 발코니가 계산대를 덮는다.
    b.part(SLAB, 322, 0, 280, (2.62, (2 * width + 30) / 100, 1.5))
    b.part(BEAM, 436, 0, 254, ((2 * width + 26) / 303, 0.42, 0.9), 90)
    b.part(RAIL, 446, 0, 294, ((2 * width + 24) / 352, 1, 0.42), 90)
    for s in (-1, 1):
        b.part(BEAM, 322, s * (width - 4), 254, (0.80, 0.42, 0.9), 0)
        b.part(RAIL, 326, s * (width + 8), 294, (0.70, 1, 0.42), 0)
        b.part(COLUMN, 430, s * (width - 14), -14, (0.24, 0.24, 0.376))
        b.part(castle.FLAG, depth + 30, s * 226, 70, (0.82, 0.82, 0.62), 0)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, DOORS, COLUMN])


def gardens(x, y):
    # Level lawns rise to a terrace under the palace.
    # 평평한 정원이 궁전 앞 단까지 오른다.
    far = pieces.outside(x, y, 2200, 3400)
    knoll = 260 * pieces.smooth(2700, 3700, x) * (1 - pieces.smooth(2600, 4200, abs(y)))
    return -30 + 3 * sin(x / 170) * sin(y / 190) + knoll + pieces.smooth(900, 3200, far) * 90 * sin(x / 760 + 0.4) * sin(y / 690) + 560 * pieces.smooth(4200, 7600, far)


def avenue(x, y):
    road = exp(-(y / 330) ** 4) * (1 if x > 1600 else 0)
    return min(1, max(0, 0.06 + road + 0.14 * sin(x / 263 + sin(y / 307))))


def prepare():
    material = pieces.surface("MI_CapitalGarden", "Grass_Near_01", "Dirt_Near_01", (0.62, 0.68, 0.50), (0.90, 0.82, 0.68))
    pieces.heightfield("CapitalGarden", gardens, avenue, material)
    palette()
    shade()


def colonnade(b, x, s, start, count, step, z, height, angle=-90):
    for i in range(count):
        b.part(COLUMN, x, s * (start + step * i), z, (0.8, 0.8, height / 722))


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", palette())
    # A triumphal arch: paired columns, an entablature and statues on top.
    # 쌍기둥과 보, 꼭대기 조각상으로 이루어진 개선문이다.
    for s in (-1, 1):
        b.part(WALL, 0, s * 400, -20, (0.62, 0.9, 1.38), -90)
        for t in (-1, 1):
            b.part(COLUMN, 92, s * (400 + 104 * t), -20, (0.42, 0.42, 0.81))
        b.part(STATUES[1 if s > 0 else 0], 20, s * 400, 712, (1.0, 1.0, 1.0), 90)
        b.part(castle.FLAG, 104, s * 400, 170, (1.1, 1.1, 1.0), 0)
    b.part(PACK + "Wall_Ornamental", 0, 0, 566, (3.7, 1.25, 0.80), -90)
    return b.actors


def bounds(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart", palette())
    for s in (-1, 1):
        for i in range(8):
            y = 760 + 318 * i
            b.part(FENCE, 1990, s * y, 32, (1.02, 1, 0.92), 90)
            b.part(DADO, 1990, s * y, -20, (1.06, 0.5, 0.28), -90)
        for i in range(12):
            b.part(FENCE, 1830 - 318 * i, s * 3150, 32, (1.02, 1, 0.92), 0)
            b.part(DADO, 1830 - 318 * i, s * 3150, -20, (1.06, 0.5, 0.28), 0)
        for i in range(7):
            b.part(DADO, -1960, s * (720 + 318 * i), -20, (1.06, 0.5, 0.36), 90)
        for x, y in ((1990, 600), (1990, 3150), (-1960, 3150), (-1960, 560)):
            b.part(COLUMN, x, s * y, -20, (0.62, 0.62, 0.50))
            b.part(VASE, x, s * y, 338, (1.0, 1.0, 1.0))


def court(d):
    rng, swaps = d.rng, palette()
    for s in (-1, 1):
        d.place(FOUNTAIN, 90, s * 1530, 0, 0.92, z=-14, folder="Fountain", swap=swaps)
        d.place(academy.PACK + "Misc_exterior/Fountain/SM_Fountain_water_plane", 90, s * 1530, 0, 0.92, z=30, folder="Fountain")
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(LAMP, x, s * y, 90, 0.92, z=-14, folder="Lamps")
            d.light(x, s * y, 300, 26, 600, (255, 206, 142))
        for i, (x, y) in enumerate(((90, 2230), (90, 2700), (1560, 800), (-1640, 900))):
            d.place(DADO, x, s * y, 90, stretch=(0.42, 1.1, 0.5), z=-14, folder="Statues", swap=swaps)
            d.place(STATUES[i], x, s * y, 180, height=330, z=84, folder="Statues", swap=swaps)
        # Clipped beds and vases frame the walks.
        # 다듬은 관목과 석조 화분으로 산책로를 꾸민다.
        for x, y in ((1690, 1100), (1690, 1560), (1690, 2020), (1690, 2480), (-1720, 1600), (-1720, 2150), (-1720, 2700)):
            d.place(BUSH, x, s * y, rng.randrange(360), stretch=(0.17, 0.30, 0.15), z=-24, folder="Garden")
        for x, y in ((760, 760), (-1130, 760), (600, 2900), (-1200, 2900)):
            d.place(VASE, x, s * y, 90, 0.72, z=-14, folder="Garden", swap=swaps)
        for x, y in ((-1640, 1880), (90, 1010)):
            d.place(academy.BENCH, x, s * y, 90, 1.0, z=-14, folder="Garden")


def palace(d):
    # The royal palace closes the avenue with a columned centre, wings and corner domes.
    # 열주 중앙동과 날개동, 모서리 돔을 갖춘 왕궁이 대로 끝을 막는다.
    rng = d.rng
    x0 = 4100
    z = gardens(x0, 0) - 30
    b = pieces.Builder(d, (x0, 0, 180), "Palace", palette())
    dark = pieces.Builder(d, (x0, 0, 180), "Palace", shade())

    def block(forward, side, depth, width, tall, bays):
        b.around(WALL, forward, side, z, depth, width, 334, tall / 438, 1.1, 80)
        b.part(SLAB, forward, side, z + tall - 10, (2 * depth / 100 + 1, 2 * width / 100 + 1, 3))
        for level in range(2):
            for i in range(bays):
                y = side + (i - (bays - 1) / 2) * 2 * width / bays
                base = z + 60 + level * tall * 0.36
                dark.part(PLAIN, forward + depth + 4, y, base, (0.80, 0.6, tall * 0.31 / 730), -90)
                b.part(ARCHED, forward + depth + 18, y, base - 4, (1.75, 1.4, tall * 0.31 / 502), -90)

    block(0, 0, 420, 900, 1500, 5)
    for s in (-1, 1):
        block(-120, s * 1750, 360, 860, 1180, 5)
        block(80, s * 2920, 420, 420, 1420, 2)
        b.part(DOME, 80, s * 2920, z + 1420, (0.46, 0.46, 0.62))
        for i in range(7):
            b.part(VASE, 230, s * (980 + i * 250), z + 1180, (1.3, 1.3, 1.3))
        for i in range(3):
            b.part(COLUMN, 640, s * (170 + 320 * i), z, (1.0, 1.0, 1.42))
        b.part(STATUES[1], 560, s * 720, z + 1180, (2.0, 2.0, 2.0), 90)
    b.part(PACK + "Wall_Ornamental", 570, 0, z + 1020, (6.6, 1.9, 0.86), -90)
    b.part(DOME, 0, 0, z + 1500, (0.66, 0.66, 0.92))
    for s in (-1, 1):
        # Slate-roofed mansions line the avenue.
        # 대로 양옆에 석판 지붕 저택을 세운다.
        for x, y in ((2850, 1350), (2950, 2650), (900, 4150), (-900, 4200)):
            turn = 180 if x > 2000 else -90 * s
            h = pieces.Builder(d, (x, s * y, turn), "Mansions", palette())
            g = pieces.Builder(d, (x, s * y, turn), "Mansions", shade())
            low = gardens(x, s * y) - 40
            h.around(WALL, 0, 0, low, 330, 520, 334, 1.45, 0.8, 60)
            for i in range(4):
                g.part(PLAIN, 334, (i - 1.5) * 250, low + 60, (0.42, 0.5, 0.42), -90)
                h.part(DOORS, 344, (i - 1.5) * 250, low + 58, (0.44, 1, 0.60), -90)
            academy.pitched(h, low + 634, 330, 520, 360)
        for i in range(6):
            d.place(OAKS[i % 2], 2300 + i * 260, s * 640, 60 * i, height=560, z=gardens(2300 + i * 260, s * 640) - 20, folder="Trees")
            d.place(BUSH, 2300 + i * 260, s * 420, 90, stretch=(0.14, 0.18, 0.12), z=gardens(2300 + i * 260, s * 420) - 8, folder="Garden")
        for i in range(22):
            x, y = (rng.randint(2300, 3400), s * rng.randint(1900, 3400)) if i < 6 else (rng.randint(-2400, 4600), s * rng.randint(3500, 5200))
            d.place(OAKS[i % 2], x, y, rng.randrange(360), height=rng.randint(620, 980), z=gardens(x, y) - 26, folder="Trees")
    pieces.restyle_horizon(d, OAKS, academy.CLIFFS, ((academy.SPIRE, 1300), (DOME, 700), (academy.SPIRE, 1100)), gardens, lambda x, y: (x, y))


def compose(d):
    swaps = palette()
    d.t.ground(L.ground_instance("MI_CapitalHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.52, 0.57, 0.43), 900, 0.86, 0.95), 60000, -200)
    d.place("CapitalGarden", 0, 0, 0, folder="Ground")
    # Pale paving with marble bands crosses the lawns.
    # 대리석 띠를 두른 밝은 포장이 잔디밭을 가로지른다.
    for i in range(-5, 5):
        for j in (-1, 0, 1):
            d.place(PAVEMENT, i * 400 + 180, j * 400, 90 * ((i + j) % 4), stretch=(1.336, 1.336, 1), z=-25, folder="Masonry", swap=swaps)
    for x in (780, 380, -1100, -1500):
        for s in (-1, 1):
            for j in range(2, 8):
                d.place(PAVEMENT, x, s * j * 400, 90 * ((j + s) % 4), stretch=(1.336, 1.336, 1), z=-25.6, folder="Masonry", swap=swaps)
    for s in (-1, 1):
        for i in range(10):
            d.place(SLAB, -1620 + i * 400, s * 640, 0, stretch=(4, 0.7, 0.4), z=-13.2, folder="Masonry", swap=swaps)
    for i in range(6):
        x = 2300 + i * 300
        d.place(SLAB, x, 0, 0, stretch=(3, 6.4, 1.6), z=max(gardens(x - 150, 0), gardens(x + 150, 0)) - 8, folder="Road", swap=swaps)
    d.place(academy.ROUND, 0, 0, 0, stretch=(1.5, 1.5, 1), z=-10, folder="Inlay", swap=swaps)
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    bounds(d)
    court(d)
    palace(d)
