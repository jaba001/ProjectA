from math import cos, hypot, sin, tau

import unreal

import BazaarOasis as oasis
import CastleKeep as castle
import FrostHold as frost
import TownServices as services
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/ModularJAP/Meshes/"
BASE = PACK + "BaseParts/"
ROOF = PACK + "RoofParts/"
DECOR = PACK + "PaintsPapersDecorations/"
PLASTER = DECOR + "Wallpaint_White"
LANTERN = DECOR + "Outer_Decor_Lantern"
BUCKET = DECOR + "DarkWood_Bath_Bucket"
STEAM = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"

# Blue winter dusk lets the paper windows and stone lanterns light the square.
# 푸른 겨울 해 질 녘으로 두어 창호지와 석등이 광장을 밝힌다.
LOOK = {"sky": (4.6, (244, 224, 226), (0.44, 0.52, 0.66), -34, -57), "exposure": 0.54, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [BUCKET, frost.DECO + "Barrel1"]
SHOP_LIGHTS = ((548, 62, 196, 34, 412, (255, 190, 122)), (300, -150, 236, 16, 420, (255, 206, 150)))

# Ridge direction, roof tile, timber and upper wall height of each slot; the last entry is the unused inn front.
# 슬롯마다 용마루 방향·기와·목재·윗벽 높이를 정하며, 여관은 노천탕이 대신하므로 마지막 값은 크기 계산에만 쓴다.
FRONTS = (("eaves", "Grey", "Light", 96), ("gable", "Blue", "Light", 84), ("eaves", "Blue", "Light", 112), ("gable", "Grey", "Light", 100), ("eaves", "Grey", "Light", 88), ("gable", "Grey", "Light", 108), ("eaves", "Blue", "Light", 92), ("eaves", "Grey", "Dark", 96))
BAYS, DEEP, FLOOR = 4, 3, 50
HALF_WIDTH, HALF_DEPTH = 60 * BAYS + 20, 60 * DEEP + 20


def paper():
    # Warm lamplight behind shoji paper, without a real light for every window.
    # 창문마다 조명을 두지 않고 창호지 자체가 따뜻하게 빛나게 한다.
    return L.ground_instance("MI_OnsenPaper", pieces.SURFACES + "Snow_Near_01_BC", (0.62, 0.50, 0.34), 260, 0.9, 0.8, (1.5, 0.72, 0.24))


def tiles():
    # Lift the near-black grey tiles enough to read as slate at dusk.
    # 거의 검은 회색 기와를 해 질 녘에도 석판으로 보일 만큼 밝힌다.
    values = {"Roof_Tile_Color": (0.115, 0.12, 0.13, 1)}
    names = ("GreyRoof_Long", "GreyRooftop_Long")
    return {name + "_Mat_Inst": L.tint_instance("MI_Onsen" + name, "/Game/ModularJAP/Materials/" + name + "_Mat_Inst", values) for name in names}


def half(slot):
    ridge, _, _, upper = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (FLOOR + 320 + upper + (113 if ridge == "eaves" else 143) + 60) / 2)


class House:
    # Assemble the pack on its own 120-unit module inside a scaled and turned local frame.
    # 확대·회전한 지역 좌표 안에서 팩의 120 단위 모듈 규격대로 조립한다.
    def __init__(self, builder, wood, tile, forward=0, side=0, z=0, scale=1):
        self.b = builder
        self.wood = BASE + wood + "Wood_"
        self.tile = ROOF + tile
        self.at = (forward, side, z)
        self.k = scale

    def put(self, path, forward, side, z, stretch=(1, 1, 1), angle=0, turn=0, material=None):
        if turn:
            forward, side = -side, forward
        k = self.k
        return self.b.pivot(path, self.at[0] + k * forward, self.at[1] + k * side, self.at[2] + k * z, tuple(k * v for v in stretch), angle + turn, material=material)

    def panel(self, frame, fill, forward, side, z, angle, wide=1, tall=1, material=None):
        self.put(self.wood + frame, forward, side, z, (1, wide, tall), angle)
        if fill:
            self.put(DECOR + fill, forward, side, z, (1, wide, tall), angle, material=material)

    def storey(self, z, bays, deep, front, glow):
        # Shoji fill the middle of the front; plaster panels close the corners and sides.
        # 정면 가운데는 장지문, 모서리와 옆면은 회벽으로 채운다.
        depth, width = 60 * deep, 60 * bays
        for i in range(bays):
            side = -width + 120 * (i + 1)
            open_bay = 0 < i < bays - 1 or not front
            if open_bay:
                self.panel("Window_Shoji_" + "AB"[i % 2], "Shoji_Paper_Opaque_" + "AB"[i % 2], depth, side, z, 0, material=glow)
            else:
                self.panel("Wall_Wooden_B", None, depth, side, z, 0)
            self.panel("Window_Shoji_A_Up_Half", "Shoji_Paper_Opaque_A_Up_Half", depth, side, z + 240, 0, material=glow)
        for s in (-1, 1):
            for i in (0, 1):
                self.panel("Wall_Plain", "Wallpaint_White", -depth + depth * (i + (s < 0)), s * width, z, 90 * s, deep / 2)
            self.panel("Wall_Plain_Up_Half", "Wallpaint_White_Up_Half", -depth if s > 0 else depth, s * width, z + 240, 90 * s, deep)
            self.panel("Wall_Wooden_A", None, -depth, -width + width * (s > 0), z, 180, bays / 2, 320 / 240)
            for end in (-1, 1):
                self.put(self.wood + "Log", end * depth - 20 * (end < 0), s * width - 20 * (s < 0), z, (1, 1, 322 / 440))

    def band(self, z, bays, deep, tall):
        depth, width = 60 * deep, 60 * bays
        for angle, forward, side, wide in ((0, depth, width, bays), (90, -depth, width, deep), (180, -depth, -width, bays), (-90, depth, -width, deep)):
            self.panel("Wall_Plain_Up_Half", "Wallpaint_White_Up_Half", forward, side, z, angle, wide, tall / 80)

    def gable(self, z, rows, length, span, wall, turn=0, snow=True):
        # Tile rows step 120 out and 60 down from the ridge, as in the pack's own buildings.
        # 팩 건물과 같이 기와 줄은 용마루에서 바깥으로 120, 아래로 60씩 내려간다.
        for row in range(rows):
            for s in (-1, 1):
                self.put(self.tile + "Roof_Long", s * 120 * row, s * length / 2, z - 60 * row, (1, length / 480, 1), 90 - 90 * s, turn)
        self.put(self.tile + "Rooftop_Long", 0, length / 2, z, (1, length / 500, 1), 0, turn)
        for s in (-1, 1):
            self.put(self.tile + "Rooftop_Decor", 0, s * length / 2, z, (1, 1, 1), 90 - 90 * s, turn)
            for face in (0, 180):
                self.put(PLASTER + "_Roof", 0, s * wall, z - 12, (span / 186, 1, span / 186), face, turn)
        if snow:
            self.put(pieces.FOLDER + "/SM_OnsenSnowcap", 0, 0, z, (rows / 3 * 1.02, length / 600 * 0.86, 1), 0, turn)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, {**castle.paving(), **tiles()})
    ridge, tile, wood, upper = FRONTS[slot]
    house = House(b, wood, tile)
    top = FLOOR + 320 + upper
    b.part(castle.PART + "Stone_Floor_01", 0, 0, -16, ((HALF_DEPTH + 16) / 150, (HALF_WIDTH + 16) / 150, 2.2))
    house.storey(FLOOR, BAYS, DEEP, True, paper())
    house.band(FLOOR + 320, BAYS, DEEP, upper)
    if ridge == "eaves":
        house.gable(top + HALF_DEPTH / 2 + 13, 3, 2 * HALF_WIDTH + 90, HALF_DEPTH, HALF_WIDTH - 10)
    else:
        house.gable(top + HALF_WIDTH / 2 + 13, 3, 2 * HALF_DEPTH + 120, HALF_WIDTH, HALF_DEPTH - 10, 90)
    # A raised veranda and a tiled lean-to shelter the merchant without hiding the face.
    # 툇마루와 기와 처마가 상인의 얼굴을 가리지 않고 머리 위를 덮는다.
    house.put(house.wood + "Outer_Long", HALF_DEPTH, HALF_WIDTH, 0, (0.58, 2 * HALF_WIDTH / 500, 1))
    for row in range(2):
        house.put(house.tile + "Roof_Long", HALF_DEPTH + 4 + 118 * row, HALF_WIDTH + 28, top - upper + 32 - 53 * row, (0.98, (2 * HALF_WIDTH + 56) / 480, 0.88))
    house.put(pieces.FOLDER + "/SM_OnsenEaveSnow", HALF_DEPTH + 4, 0, top - upper + 32, (0.79, 0.95, 1))
    house.put(house.wood + "Log_Horizontal_Long", 418, HALF_WIDTH + 10, 282, (1, (2 * HALF_WIDTH + 20) / 480, 1))
    for s in (-1, 1):
        house.put(house.wood + "Log", 418, s * HALF_WIDTH - 10, -8, (1, 1, 292 / 445))
        b.part(LANTERN, 366, s * 330, -12, (0.95, 0.95, 0.95))
        x, y = d.t.offset(*location, 366, s * 330)
        d.light(x, y, 98, 9, 260)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=20, folder=group))
    return b.actors


def check_facade(building, slot):
    if slot != 7:
        wood = BASE + FRONTS[slot][2] + "Wood_"
        pieces.check_parts(building, L.SLOT_NAMES[slot], [wood + "Window_Shoji_A", wood + "Log", pieces.FOLDER + "/SM_OnsenSnowcap"])


def cap(x, y):
    y *= 0.86
    # Snow follows the roof pitch, rounds over the ridge and breaks off unevenly above the eaves.
    # 눈은 지붕 경사를 따라 쌓이고 용마루를 덮으며 처마 위에서 불규칙하게 끊긴다.
    edge = min(320 - abs(x) + 12 * sin(y / 31) + 13 * sin(y / 13 + x / 40), 278 - abs(y) + 7 * sin(x / 27))
    patch = 0.62 + 0.38 * sin(x / 77 + 1.7 * sin(y / 91)) + 0.22 * sin(y / 53 - x / 119)
    depth = 26 * pieces.smooth(0, 46, edge) * pieces.smooth(0.05, 0.42, patch)
    ridge = 70 * (1 - pieces.smooth(34, 58, abs(x)))
    return -0.5 * abs(x) - 5 + depth + 4 * pieces.smooth(0, 30, edge) + ridge * pieces.smooth(-4, 16, edge) + 3 * sin(x / 19 + y / 23)


def eave(x, y):
    x *= 0.79
    edge = min(214 - x + 16 * sin(y / 29) + 9 * sin(y / 11), x + 20, 284 - abs(y))
    patch = 0.6 + 0.4 * sin(y / 67 + x / 90) + 0.24 * sin(y / 37 - x / 51)
    return -0.45 * max(0, x) - 8 + 24 * pieces.smooth(0, 40, edge) * pieces.smooth(0.1, 0.46, patch) + 2.4 * sin(x / 17 + y / 21)


def pool(d):
    return d.inn_position[0] - services.BATH_OFFSET, d.inn_position[1]


BATH = (-998, 1090)


def drift(x, y):
    # Steam keeps the paving around the bath bare.
    # 김이 오르는 탕 주변 바닥에는 눈이 쌓이지 않는다.
    return frost.drift(x, y) * pieces.smooth(560, 900, hypot(x - BATH[0], y - BATH[1]))


def slope(x, y):
    far = pieces.outside(x, y, 2260, 3420)
    climb = pieces.smooth(200, 4300, far)
    inside = 41 * drift(x, y) * (1 - pieces.smooth(0, 160, far))
    return -40 + inside + climb * (620 + 330 * sin(x / 1390 + 0.4) * sin(y / 1270)) + pieces.smooth(60, 700, far) * (27 * sin(x / 331 + y / 397) + 15 * sin(y / 171 - x / 243))


def bare(x, y):
    steep = abs(slope(x + 60, y) - slope(x - 60, y)) + abs(slope(x, y + 60) - slope(x, y - 60))
    road = 1 - pieces.smooth(120, 330, abs(y - 130 * sin(x / 900))) if abs(x) > 1950 else 0
    return pieces.smooth(90, 190, steep) * 0.4 + 0.4 * road


def snow():
    return pieces.surface("MI_GlacierSnow", "Snow_Near_01", "Rock_Near_01", (0.86, 0.93, 1.0), (0.74, 0.80, 0.88))


def prepare():
    pieces.heightfield("OnsenSlope", slope, bare, snow())
    pieces.heightfield("OnsenSnowcap", cap, lambda x, y: 0, snow(), 30, 11, 260)
    pieces.heightfield("OnsenEaveSnow", eave, lambda x, y: 0, snow(), 27, 11, 260)


def gateway(d, snow=True):
    # A roofed timber gate stands over the mountain road.
    # 산길 위에 기와를 얹은 목조 문을 세운다.
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    gate = House(b, "Light", "Blue", z=-14, scale=1.32)
    for s in (-1, 1):
        for end in (-1, 1):
            gate.put(gate.wood + "Log", end * 62 - 15, s * 236 - 15, 0, (1.5, 1.5, 330 / 445))
        gate.put(gate.wood + "Log_Horizontal_Long", s * 62 - 13, 300, 300, (1.3, 1.25, 1.4))
        gate.put(gate.wood + "Log_Horizontal_Short", 110, s * 236 - 13, 262, (1.3, 0.61, 1.3), 90)
        gate.put(gate.wood + "Wall_Wooden_C", -8, s * 236 + (118 if s > 0 else 0), 0, (0.9, 0.98, 1.05))
    gate.gable(398, 2, 640, 118, 262, snow=snow)
    return b.actors


def walls(d):
    # Tile-capped plaster walls enclose the inn town; the front stays low and open.
    # 기와를 얹은 담장으로 온천 거리를 두르고 앞쪽은 낮고 트이게 둔다.
    b = pieces.Builder(d, (0, 0, 0), "Walls")
    slate = tiles()

    def run(x, y, angle, tall):
        wall = House(pieces.Builder(d, (x, y, angle), "Walls", slate), "Dark", "Grey")
        for i in (0, 1):
            wall.panel("Wall_Plain", "Wallpaint_White", -10, 240 * i, -14, 0, 2, tall / 240)
        for s in (-1, 1):
            wall.put(wall.tile + "Roof_Long_Half", 0, s * 240, tall + 32, (1.05, 1, 1), 90 - 90 * s)

    for s in (-1, 1):
        for i in range(5):
            run(1960, s * (690 + i * 480), 180, 214)
        for i in range(8):
            run(1700 - i * 480, s * 3080, -90 * s, 176)
        for i in range(5):
            b.pivot(BASE + "DarkWood_Outer_Railing_Long", -1900, s * (860 + i * 480) + 240, -16, (1.6, 1, 1.75))
        for x, y in ((1960, 3080), (1960, 440), (-1900, 3080), (-1900, 610)):
            b.part(BASE + "DarkWood_Log", x, s * y, -16, (2.4, 2.4, 0.62 if x > 0 else 0.34))


def spring(d):
    # Rough boulders ring the bath and leave the attendant's side open.
    # 바위로 탕을 두르되 안내인이 선 쪽은 비워 둔다.
    x0, y0 = pool(d)
    water = L.tint_instance("MI_OnsenWater", oasis.LAKE_SURFACE, {"Water_MainColor": (0.02, 0.105, 0.11, 1), "Water_ShoreColor": (0.10, 0.25, 0.23, 1)}, {"Water_Metallic": 0.1, "Water_Roughness": 0.1})
    d.place("Bath", x0, y0, 0, 1.16, -17, "Spring")
    d.t.patch(water, x0, y0, 372, 57, label=d.key + "_Pool")
    for i in range(22):
        a = i * tau / 22 - 0.44
        if i in (0, 1, 21):
            continue
        reach = 404 + 18 * sin(i * 2.3)
        d.place(frost.ROCKS[i % 4], x0 + reach * cos(a), y0 + reach * sin(a), i * 67, size=(262, 216, 288, 238)[i % 4], z=-14, folder="Spring")
    for x, y, size in ((-90, 60, 150), (120, 170, 118)):
        d.place(frost.ROCKS[1], x0 + x, y0 + y, 40, size=size, z=2, folder="Spring")
    for x, y, scale in ((-60, -40, 1.05), (150, 120, 0.8), (-190, 150, 0.8)):
        d.t.fx(STEAM, x0 + x, y0 + y, 62, scale)
    d.light(x0, y0, 210, 13, 760, (150, 206, 210))
    # Stools and buckets make a small washing corner beside the bath.
    # 탕 옆에 의자와 나무통을 두어 씻는 자리를 만든다.
    for x, y, name, yaw in ((-420, -330, "DarkWood_Bath_Stool", 20), (-330, -410, "DarkWood_Bath_Stool", 75), (-470, -260, "DarkWood_Bath_Bucket", 0), (-390, -390, "DarkWood_Bath_Bucket", 0), (300, 420, "DarkWood_Bath_Bucket", 0)):
        d.place(DECOR + name, x0 + x, y0 + y, yaw, 1.5, z=-12, folder="Spring")


def street(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 470), (-430, 790), (-1370, 500), (1500, 480), (1640, 1560), (240, 2700)):
            if hypot(x - BATH[0], s * y - BATH[1]) < 780:
                continue
            d.place(LANTERN, x, s * y, 0, 1.75, z=-14, folder="Lanterns")
            d.light(x, s * y, 162, 24, 560)
        # An open tea rest fills the aisle between the shop rows.
        # 두 상점 줄 사이 통로에 차를 마시는 쉼터를 둔다.
        for x, y, yaw in ((95, 1560, 90), (150, 2180, 90)):
            d.place(DECOR + "DarkWood_Table", x, s * y, yaw, 1.25, z=-14, folder="Rest")
            for i, name in enumerate(("Decor_Blue_Teapot", "Decor_Blue_Teacup", "Decor_Red_Bottle")):
                d.place(DECOR + name, x + 24 * i - 24, s * y + 38 * i - 38, 40 * i, 1.7, z=36, folder="Rest")
        for name, x, y, tall in ((frost.DECO + "Barrel1", 40, 2560, 122), (frost.DECO + "Barrel1", 140, 2610, 122), (frost.DECO + "Boxes1", -1600, 2500, 132), (DECOR + "Outer_Decor_Fountain", -20, 1830, 104)):
            d.place(name, x, s * y, 31 * s, height=tall, z=-14, folder="Rest")
        for x, y, tall in ((1740, 2860, 690), (-1690, 2820, 520), (70, 2920, 600), (1770, 1090, 470)):
            d.place(frost.PINES[s > 0], x, s * y, 71 * s, height=tall, z=-30, folder="Pines")
            for _ in range(3):
                d.place(rng.choice(frost.ROCKS), x + rng.randint(-110, 110), s * y + rng.randint(-90, 90), rng.randrange(360), size=rng.randint(80, 170), z=-22, folder="Rocks")


def ryokan(d, x, y, yaw, bays, floors, scale, tile, wood="Light"):
    # Tall inns on the hillside repeat the shop module at a larger size.
    # 산비탈의 여러 층 료칸은 상점 모듈을 키워 반복한다.
    b = pieces.Builder(d, (x, y, yaw), "Ryokan", tiles())
    base = slope(x, y) - 60
    house = House(b, wood, tile, z=base, scale=scale)
    for floor in range(floors):
        house.storey(400 * floor, bays, 3, False, paper())
        if floor < floors - 1:
            for s in (-1, 1):
                house.put(house.tile + "Roof_Long", s * 190, s * (60 * bays + 100), 400 * floor + 386, (1, (120 * bays + 200) / 480, 1), 90 - 90 * s)
            house.band(400 * floor + 320, bays, 3, 80)
    top = 400 * floors - 80
    house.gable(top + 113, 3, 120 * bays + 130, 200, 60 * bays + 10)


def mountain(d):
    rng = d.rng
    for x, y, yaw, bays, floors, scale, tile in ((3080, 1240, 176, 4, 2, 1.42, "Grey"), (3020, -1560, 190, 4, 2, 1.42, "Blue"), (3200, 2920, 160, 4, 1, 1.45, "Grey"), (4480, 2120, 172, 4, 2, 1.8, "Blue"), (4350, -560, 184, 4, 3, 1.6, "Grey"), (3280, -3080, 204, 4, 1, 1.45, "Grey")):
        ryokan(d, x, y, yaw, bays, floors, scale, tile)
    pieces.restyle_horizon(d, frost.PINES, frost.ROCKS, ((frost.WOOD + "Snowy_Farm", 620), (frost.PEAK + "Snow_Pillar_Snowy", 900)), slope, lambda x, y: (x, y))
    for s in (-1, 1):
        for i in range(3):
            x, y = 5450 + 240 * i, s * (620 + i * 1700)
            d.place(frost.CLIFF + ("01a", "02a", "03a")[i], x, y, 180 + s * 14 * i, 1.75, z=slope(x, y) - 260, folder="Cliffs")
        for i in range(34):
            near = i < 14
            x = -2350 + i * 450 + rng.randint(-130, 130) if near else 2450 + (i - 14) * 160 + rng.randint(-80, 80)
            y = s * (rng.randint(3560, 4600) if near else rng.randint(420, 4300))
            if any(hypot(x - rx, y - ry) < 640 for rx, ry in ((3020, 1180), (2920, -1560), (3200, 2920), (4480, 2120), (4350, -560), (3280, -3080))):
                continue
            d.place(frost.PINES[i % 2], x, y, rng.randrange(360), height=rng.randint(560, 1020), z=slope(x, y) - 22, folder="Pines")
        for i in range(20):
            x, y = rng.randint(-2300, 4200), s * rng.randint(3480, 4300)
            d.place(rng.choice(frost.ROCKS) if i % 2 else frost.PEAK + "Snowy_Bush", x, y, rng.randrange(360), size=rng.randint(150, 330), z=slope(x, y) - 18, folder="Undergrowth")


def compose(d):
    L.require(pool(d) == BATH, "온천탕 위치가 지형과 다릅니다.")
    d.t.ground(L.ground_instance("MI_GlacierHorizon", pieces.SURFACES + "Snow_Near_01_BC", (0.86, 0.93, 1.0), 900, 0.86, 0.9), 60000, -190)
    d.place("OnsenSlope", 0, 0, 0, folder="Ground")
    for i in range(-6, 7):
        for j in range(-10, 11):
            d.place(castle.PART + ("Stone_Floor_01" if (i + j) % 2 else "Stone_Floor_02"), i * 300, j * 300, 90 * ((i * 3 + j) % 4), stretch=(1.01, 1.01, 1), z=-25, folder="Masonry", swap=castle.paving())
    d.place(castle.PART + "Stone_Floor_Round_01", 0, 0, 0, stretch=(2.1, 2.1, 1), z=-20, folder="Inlay", swap=castle.paving())
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 1.2, "Inlay")
    walls(d)
    spring(d)
    street(d)
    mountain(d)
