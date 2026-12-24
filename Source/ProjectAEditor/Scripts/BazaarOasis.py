from math import cos, exp, hypot, sin, tau

import unreal

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Bazaar_Meshingun/Environment/Assets/"
ARCH = PACK + "Mesh/Architecture/SM_"
PROP = PACK + "Mesh/Prop/SM_"
SET = PACK + "Mesh/Blueprint/BP_"
CLOTH = PACK + "Material/Tileable/MI_Linen_"
PALMS = [PACK + f"Foliage/Mesh/Palm/SM_Tree_Palm_0{i}" for i in (1, 2, 3)]
LAKE_SURFACE = "/Game/Medieval_Environment/Real_Landscape/Default/Materials/Water/MI_Water_Lake_01"
NATURE = "/Game/Medieval_Environment/Real_Landscape/Default/Meshes/"
ROCKS = [NATURE + f"Rocks/SM_Small_Rock_0{i}" for i in range(1, 6)]
REEDS = [PACK + "Foliage/Mesh/GroundCover/SM_Wheat_02a", NATURE + "Plants/SM_Grass_Long_01_Var01"]
WALL = ARCH + "Wall_4x4_01a2"
CANOPY = PROP + "Cover_03a"

# Sun, fog and grade for photo-scanned sandstone, which is darker than the painted kits.
# 채색 메시보다 어두운 실사 사암에 맞춘 햇빛·안개·색보정 값이다.
LOOK = {"sky": (7.6, (255, 226, 184), (0.78, 0.60, 0.40), -43, 52), "exposure": 0.6, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (PROP + "Table_Wood_02a", 196)
CRATES = [PROP + "WoodCrate_02a", PROP + "Pot_Pattern_01a", PROP + "WeaverBasket_03a"]
SHOP_LIGHTS = ((548, 62, 196, 37, 412, (255, 190, 122)), (300, -150, 236, 16, 420, (255, 214, 168)))
LAKE = (3150, -1900)

# Wall height, crown, front panel and cloth of each slot; the last entry is the inn.
# 슬롯마다 벽 높이·지붕 장식·정면·차양 천을 정하며 마지막은 여관이다.
FRONTS = (
    (392, "battlement", "Doorway_01a", "01b"),
    (372, "dome", "Window_04b", "02a"),
    (400, "gold", "Doorway_01a", "01c"),
    (352, "loft", "Window_03b", "01e"),
    (366, "gold", "Doorway_01a", "02b"),
    (384, "battlement", "Window_04b", "01c"),
    (358, "terrace", "Doorway_01a", "01b"),
    (374, "dome", "Doorway_01a", "01a"),
)
CROWNS = {"battlement": 72, "dome": 252, "gold": 262, "loft": 285, "terrace": 210}


def stones():
    # Warm children of the pack materials. The originals stay untouched for other levels.
    # 팩 재질의 자식 인스턴스로 따뜻한 사암색을 만들고 원본은 그대로 둔다.
    source = PACK + "Material/Tileable/MI_"
    return {
        "MI_Brick_01a": L.tint_instance("MI_OasisSandstone", source + "Brick_01a", {"Main_AlbedoTint": (1.85, 1.5, 1.08, 0)}),
        "MI_Brick_01a_NOPOM": L.tint_instance("MI_OasisPaving", source + "Brick_01a_NOPOM", {"Main_AlbedoTint": (1.8, 1.47, 1.08, 0)}),
        "MI_Trimsheet_Stone_01a": L.tint_instance("MI_OasisTrim", source + "Trimsheet_Stone_01a", {"Main_AlbedoTint": (1.75, 1.42, 1.02, 0)}),
        "MI_Trimsheet_Stone_01b": L.tint_instance("MI_OasisCornice", source + "Trimsheet_Stone_01b", {"Main_AlbedoTint": (2.35, 1.95, 1.45, 0)}),
    }


def water():
    return L.tint_instance("MI_OasisWater", LAKE_SURFACE, {"Water_MainColor": (0.004, 0.075, 0.095, 1), "Water_ShoreColor": (0.055, 0.225, 0.205, 1)}, {"Water_Metallic": 0.25, "Water_Roughness": 0.06})


def half(slot):
    height, crown, _, _ = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[crown]) / 2)


def crown(b, style, height, depth, width):
    if style in ("battlement", "terrace", "loft"):
        for s in (-1, 1):
            for i in range(-2, 3):
                b.part(ARCH + "Teeth_01b", s * (depth - 18), i * (width - 34) / 2, height, (0.8, 0.8, 0.72), -90 * s)
            for i in range(-1, 2):
                b.part(ARCH + "Teeth_01b", i * (depth - 18) / 2, s * (width - 18), height, (0.8, 0.8, 0.72), 90 - 90 * s)
    if style == "dome":
        b.part(ARCH + "Dome_01a", 0, 0, height - 4, (0.44, 0.52, 0.5))
        b.part(ARCH + "GoldPoint_01a", 0, 0, height + 222, (0.5, 0.5, 0.45))
    elif style == "gold":
        b.around(ARCH + "Wall_4x4_01a2", 0, 0, height, 118, 118, 400, 0.15, 0.6, 14)
        b.part(ARCH + "Dome_02a", 0, 0, height + 34, (0.36, 0.36, 0.4))
    elif style == "loft":
        b.around(ARCH + "Window_02b", -72, 62, height, 118, 150, 400, 0.6, 0.6, 14)
        b.part(ARCH + "Floor_4x4_01a", -72, 62, height + 226, (0.64, 0.8, 0.8))
        b.around(ARCH + "Trim_02a", -72, 62, height + 206, 132, 164, 400, 0.6, 0.6)
    elif style == "terrace":
        shade = b.part(CANOPY, -28, 0, height, (0.72, 0.92, 0.51), 90)
        shade.static_mesh_component.set_material(0, L.require(unreal.load_asset(CLOTH + "01d"), "linen"))
        b.part(PROP + "Rug_02a", -28, 0, height + 4, (0.9, 0.9, 1), 90)
        for i, name in enumerate(("Pillow_01a", "Pillow_02b", "Pillow_03a")):
            b.part(PROP + name, -70, -62 + i * 61, height + 6, (1.35, 1.35, 1.35), 31 * i)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, stones())
    height, style, front, cloth = FRONTS[slot]
    inn = slot == 7
    depth, width = (170 if inn else 213), 259
    # Build a thick sandstone shell, then trim every edge so seams never show in the shop close-up.
    # 두꺼운 사암 골조를 세우고 상점 근접 화면에 이음새가 보이지 않도록 모든 모서리에 몰딩을 두른다.
    b.around(WALL, 0, 0, -10, depth, width, 400, (height + 10) / 400, 1, 25, (1, 2, 3))
    b.around(ARCH + front, 0, 0, -10, depth, width, 400, (height + 10) / 400, 1, 16, (0,))
    b.part(ARCH + "Floor_4x4_01a", 0, 0, height - 23, (depth / 200, width / 200, 1))
    b.around(ARCH + "Trim_02a", 0, 0, height - 40, depth + 34, width + 34, 400, 1, 1, 16)
    b.around(ARCH + "Trim_01d", 0, 0, height * 0.62, depth + 14, width + 14, 400, 1, 1, 7, (1, 3))
    for s in (-1, 1):
        for end in (-1, 1):
            b.part(ARCH + "Wall_Corner_01a", end * (depth - 14), s * (width - 14), -10, (0.92, 0.92, (height + 8) / 401), {(1, 1): -90, (1, -1): 180, (-1, 1): 0, (-1, -1): 90}[(end, s)])
    if front == "Doorway_01a":
        b.part(ARCH + "Door_01a", depth - 34, 0, -6, (1.32, 1, 1.12), -90)
    crown(b, style, height, depth, width)
    for i, s in enumerate((-1, 1)):
        # Hang a rug on each side of the entrance.
        # 입구 양쪽에 융단을 하나씩 건다.
        b.part(PROP + f"Rug_0{1 + (slot + i) % 3}a", depth + 9, s * 188, 84, (0.56, 0.68, 1), -90, roll=90)
    if inn:
        for s in (-1, 1):
            b.part(PROP + "Lamp_01a", depth + 34, s * 92, 262, (1.25, 1.25, 1.25))
        b.part(SHELF, depth + 48, 192, -10, (0.62, 0.62, 0.62), -90)
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
    else:
        # Four poles carry the slot's cloth above the counter without covering the merchant's face.
        # 상인의 얼굴을 가리지 않도록 계산대 위에 네 기둥으로 차양을 세운다.
        shade = b.part(CANOPY, 331, 0, -10, (1.14, 0.86, 0.89), 90)
        shade.static_mesh_component.set_material(0, L.require(unreal.load_asset(CLOTH + cloth), cloth))
        for s in (-1, 1):
            b.part(PROP + "Lamp_01a", 422, s * 171, 236)
        b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=32, folder=group))
        for i, (name, forward, side, size) in enumerate(WARES[slot]):
            b.part(PROP + name, forward, side, -10, (size, size, size), 37 * i)
    return b.actors


SHELF = PROP + "Shelf_Wood_01a"
WARES = (
    (("Metalware_03b", 288, -232, 1.7), ("Metalware_04b", 296, 231, 1.8), ("WoodCrate_01a", 262, 196, 1.3)),
    (("WoodCrate_02b", 272, -221, 1.15), ("Metalware_04b", 281, 226, 1.9)),
    (("Porcelain_03a", 277, -205, 1.3), ("Porcelain_03b", 286, -243, 1.3), ("Porcelain_03c", 279, 223, 1.5)),
    (("WoodCrate_02a", 270, -223, 1.2), ("WeaverBasket_02a", 279, 224, 1.4)),
    (("WeaverBasket_Spice_01a", 281, -226, 1.4), ("WeaverBasket_Spice_01c", 279, 224, 1.4), ("Claypot_04a", 263, 180, 1.2)),
    (("WeaverBasket_01a", 274, -226, 1.5), ("Pillow_02a", 277, 221, 1.6)),
    (("WeaverBasket_03a", 274, -226, 1.4), ("FlourSack_01a", 279, 223, 1.1)),
)


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL] if slot == 7 else [WALL, CANOPY])


def shore(x, y):
    # Negative inside the lake. Two sine waves keep the waterline from reading as an ellipse.
    # 호수 안쪽은 음수다. 사인파 두 개로 물가가 타원처럼 보이지 않게 한다.
    dx, dy = (x - LAKE[0]) / 1180, (y - LAKE[1]) / 1330
    return hypot(dx, dy) - 1 + 0.09 * sin(x / 263 + y / 351) + 0.06 * cos(x / 137 - y / 171)


def dune(x, y):
    far = pieces.outside(x, y, 1960, 3150)
    rise = pieces.smooth(500, 4200, far)
    ridge = abs(sin(x / 1190 + 0.9 * sin(y / 1730)))
    land = -47 + rise * (150 + 420 * ridge * ridge) + pieces.smooth(80, 900, far) * (26 * sin(x / 311 + y / 420) + 14 * sin(y / 187))
    lake = shore(x, y)
    flat = pieces.smooth(0, 0.75, lake)
    return land * flat + (1 - flat) * (-108 + 250 * max(-0.7, min(0.25, lake)))


def worn(x, y):
    damp = exp(-(shore(x, y) / 0.16) ** 2)
    path = exp(-(y / 330) ** 2) * (1 if x > 1800 else 0)
    return 0.85 * damp + 0.55 * path + 0.12 * sin(x / 97) * sin(y / 118)


def prepare():
    material = pieces.surface("MI_OasisSand", "Sand_Near_01", "Desert_Near_01", (0.98, 0.88, 0.72), (0.80, 0.68, 0.52))
    pieces.heightfield("OasisDunes", dune, worn, material)


def gateway(d):
    # The city arch is the exit's click target. Its walls stay outside the highlighted group.
    # 도시 아치가 출구의 클릭 대상이며 옆 성벽은 강조 대상에서 제외한다.
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", stones())
    b.part(ARCH + "Arch_Large_01a", 0, 0, -10, (0.82, 0.82, 0.78), -90)
    for i in range(-3, 4):
        b.part(ARCH + "Teeth_01b", 0, i * 92, 611, (0.95, 1.6, 0.8), -90)
    return b.actors


def rampart(d):
    # A crenellated wall closes the rear of the square; low parapets keep the front view open.
    # 광장 뒤쪽은 성가퀴를 올린 벽으로 막고 앞쪽은 낮은 난간으로 시야를 연다.
    b = pieces.Builder(d, (0, 0, 0), "Rampart", stones())
    for s in (-1, 1):
        for i in range(6):
            y = s * (528 + i * 400)
            b.part(WALL, 1800, y, -14, (1, 1, 0.68), 90)
            b.part(ARCH + "Trim_02a", 1766, y, 222, (1, 0.8, 0.8), 90)
            for j in (-1, 0, 1):
                b.part(ARCH + "Teeth_01b", 1800, y + j * 133, 257, (0.9, 0.9, 0.75), 90)
        for i in range(9):
            x = -1600 + i * 400
            b.part(ARCH + "Wall_2x4_01a", x, s * 3010, -14, (1, 1, 0.62), 90 - 90 * s)
            b.part(ARCH + "Trim_Wall_01a", x, s * 3010, 108, (1, 2.3, 0.4), 90 - 90 * s)
        for i in range(5):
            b.part(ARCH + "Wall_2x4_01a", -1850, s * (820 + i * 440), -14, (1.1, 0.8, 0.36), 90)
        for x in (1800, -1850):
            b.part(ARCH + "Pillar_04a", x, s * 3010, -14, (0.92, 0.92, 0.62 if x > 0 else 0.35))


def fountain(d):
    x0, y0 = -1258, 61
    for ring, (radius, z, height) in enumerate(((322, -12, 1.35), (302, 22, 0.9))):
        for i in range(16):
            a = (i + ring / 2) * tau / 16
            d.place(ARCH + ("Stone_01a", "Stone_01b", "Stone_01c")[i % 3], x0 + radius * cos(a), y0 + radius * sin(a), a * 360 / tau + 90, stretch=(1.34, 1.25, height), z=z, folder="Fountain", swap=stones())
    d.t.patch(water(), x0, y0, 292, 25, label=d.key + "_Pool")
    d.light(x0, y0, 128, 18, 620, (106, 205, 218))


def stands(d):
    # Fill the free aisle between both shop rows with one trade per stand.
    # 두 상점 줄 사이의 빈 통로를 업종별 노점으로 채운다.
    for s in (-1, 1):
        for name, x, y, yaw, scale in (
            ("Spice_Stand_01a" if s > 0 else "Table_01a", 95, 1510, 90, 0.82), ("Pot_Pattern_Set_01a", -60, 1960, 40, 1.5), ("Shelf_01a", 150, 2130, 180, 1),
            ("RugSet_01a" if s < 0 else "Spice_Table_01a", 40, 2500, 118, 1.05), ("Crateset_01a", 190, 2790, 21, 1.05), ("Rug_Crate_01a", -1560, 2740, 200, 1.1),
        ):
            pieces.structure(d, SET + name, x, s * y, yaw * s, scale, -9, "Stands")
        d.place(PROP + "WheelBarrow_01a", -1590, s * 690, 60 * s, 1.25, z=-9, folder="Stands")
        for x, y in ((760, 430), (-430, 760), (1480, 440)):
            if d.in_shop_view(x, s * y, 40):
                continue
            d.place(ARCH + "Pillar_02a", x, s * y, 0, stretch=(0.72, 0.72, 0.46), z=-10, folder="Lamps")
            d.place(PROP + "Lamp_01a", x, s * y, 0, 1.35, z=173, folder="Lamps")
            d.light(x, s * y, 236, 26, 640)


def city(d):
    rng = d.rng
    # Sun-bleached roofs step back from the wall on the right; the lake opens the left horizon.
    # 오른쪽은 햇볕에 바랜 지붕이 겹겹이 물러나고 왼쪽은 호수가 시야를 연다.
    houses = ((2560, 900, 0.62, "House_02a"), (2700, 1840, 0.7, "House_01a"), (2590, 2790, 0.66, "House_01c"), (3560, 820, 0.8, "House_01c"), (3720, 1980, 0.86, "House_01b"), (3620, 3230, 0.85, "House_02a"),
              (4900, 420, 1.05, "House_01b"), (4980, 1850, 1.1, "House_01c"), (4850, 3420, 1.1, "House_01a"), (2420, 3820, 0.66, "House_01b"), (5100, -1250, 1.05, "House_02a"), (5300, -2900, 1.1, "House_01c"))
    warm = stones()
    for x, y, scale, name in houses:
        pieces.structure(d, SET + name, x, y, rng.choice((90, 180, 270)) + rng.randint(-7, 7), scale, -72, swap=warm)
    pieces.structure(d, SET + "Dome_01a", 2930, 60, 180, 0.95, -62, swap=warm)
    pieces.structure(d, SET + "Tower_02a", 4210, 1330, 180, 0.3, -60, swap=warm)
    pieces.structure(d, SET + "Tower_02a", 4420, -290, 180, 0.26, -60, swap=warm)
    for x, y, scale, z in ((2700, 1840, 0.44, 470), (3720, 1980, 0.5, 596), (4900, 420, 0.7, 744)):
        d.place(ARCH + "Dome_01a", x, y, 0, scale, z=z, folder="Skyline", swap=warm)


def beside_lake(x, y):
    # Push a point out of the water along the line from the lake centre.
    # 물 안에 놓인 지점은 호수 중심에서 바깥 방향으로 물가까지 밀어낸다.
    dx, dy = x - LAKE[0], y - LAKE[1]
    reach = hypot(dx / 1180, dy / 1330)
    if reach >= 1.18:
        return x, y
    push = 1.25 / max(reach, 0.01)
    return LAKE[0] + dx * push, LAKE[1] + dy * push


def oasis(d):
    rng = d.rng
    d.place(NATURE + "Water/SM_Water_Plane_01", LAKE[0], LAKE[1], 0, stretch=(17, 19, 1), z=-92, folder="Oasis", shadow=False).static_mesh_component.set_material(0, water())
    pieces.restyle_horizon(d, PALMS[:2], ROCKS, ((PACK + "Mesh/Merged/SM_MERGED_Tower_01b", 1180), (ARCH + "Dome_01a", 420)), dune, beside_lake)
    for i in range(34):
        a = i * tau / 34 + rng.uniform(-0.06, 0.06)
        reach = 1.12 + rng.uniform(0, 0.24)
        x, y = LAKE[0] + 1180 * reach * cos(a), LAKE[1] + 1330 * reach * sin(a)
        if x < 1990 and abs(y) < 3150:
            continue
        ground = dune(x, y)
        d.place(PALMS[i % 3], x, y, rng.randrange(360), height=(rng.randint(980, 1330), rng.randint(760, 1040), rng.randint(420, 610))[i % 3], z=ground - 24, folder="Palms")
        for _ in range(3):
            px, py = x + rng.randint(-170, 170), y + rng.randint(-170, 170)
            d.place(rng.choice(REEDS), px, py, rng.randrange(360), height=rng.randint(95, 190), z=dune(px, py) - 9, folder="Reeds")
        if i % 2:
            px, py = LAKE[0] + 1180 * 1.02 * cos(a + 0.1), LAKE[1] + 1330 * 1.02 * sin(a + 0.1)
            d.place(ROCKS[i % 5], px, py, rng.randrange(360), size=rng.randint(170, 390), z=dune(px, py) - 42, folder="Rocks")
    for s in (-1, 1):
        for i in range(7):
            x, y = -1880 + i * 590 + rng.randint(-120, 120), s * rng.randint(3180, 3520)
            d.place(PALMS[i % 3], x, y, rng.randrange(360), height=(rng.randint(840, 1080), rng.randint(720, 920), rng.randint(430, 600))[i % 3], z=dune(x, y) - 20, folder="Palms")
            d.place(rng.choice(REEDS), x + 90, y - s * 40, rng.randrange(360), height=rng.randint(90, 160), z=dune(x, y) - 8, folder="Reeds")
        for x, y, height in ((1560, 2860, 640), (-1640, 2860, 470), (1530, 560, 560)):
            d.place(PALMS[2], x, s * y, 73 * s, height=height, z=-14, folder="Palms")


def compose(d):
    d.t.ground(L.ground_instance("MI_OasisHorizon", pieces.SURFACES + "Sand_Near_01_BC", (0.98, 0.88, 0.72), 900, 0.82, 0.95), 60000, -190)
    d.place("OasisDunes", 0, 0, 0, folder="Ground")
    warm = stones()
    for i in range(-2, 3):
        for j in range(-4, 5):
            d.place(ARCH + "Floor_8x8_01a", i * 800, j * 760, 90 * ((i + j) % 4), stretch=(1.001, 1.001, 1), z=-34, folder="Masonry", swap=warm)
    for i in range(4):
        d.place(ARCH + "Floor_4x4_01a", 2180 + i * 400, 0, 0, stretch=(1, 1.35, 1), z=-37, folder="Road", swap=warm)
        d.place(ARCH + "Floor_4x4_01a", -2200 - i * 400, 0, 0, stretch=(1, 1.35, 1), z=-37, folder="Road", swap=warm)
    for i in range(4):
        for j in range(4):
            d.place(ARCH + "Stone_Pattern_01a", (i - 1.5) * 330, (j - 1.5) * 330, 90 * ((i * 3 + j) % 4), stretch=(0.825, 0.825, 1), z=-9, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.18, -1.2, "Inlay")
    rampart(d)
    fountain(d)
    stands(d)
    city(d)
    oasis(d)
