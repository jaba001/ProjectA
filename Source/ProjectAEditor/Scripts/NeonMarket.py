import unreal

import TownThemeLib as L


LAB = "/Game/SciFiWorld/Meshes/SM_"
MODULE = "/Game/SciFiWorld/Modules/Meshes/SM_"
PREFAB = "/Game/Modular_Sci_Fi/Meshes/Build/SM_"
TOKYO = "/Game/TokyoStylizedEnvironment/Meshes/"
ROOF = TOKYO + "Building_Decor/SM_"
RAIL = TOKYO + "Maglev_Train/"
DESK = LAB + "LabDesk03_2"
BEAM = TOKYO + "Modular_BuildingBlocks/SM_Beam01"
HOVER = "/Game/Modular_Sci_Fi/Meshes/Hover_RZ_V6/SK_Hover_RZ_V6"
PANELS = "/Game/SciFiWorld/Modules/Materials/MI_"
FLOOR = PANELS + "MFloor02B"
GATE = MODULE + "MGate01-500x350-1_GateFrame"
WALL = MODULE + "MWall03-700x350-1"
SIGN = "/Game/User_JeHoon/Town/Architecture/SM_ArcadeSign"
ICE = (38, 193, 255)
PINK = (255, 36, 111)
GOLD = (255, 135, 45)
MINT = (30, 255, 183)
VIOLET = (152, 71, 255)
ACCENTS = (GOLD, ICE, PINK, ICE, MINT, PINK, GOLD, GOLD)
INN_HALF = (315, 358, 277)


def shop_half(slot):
    return (454, 355, (379, 314, 351, 322, 358, 290, 301)[slot])


def check_sign(building, slot):
    # Reuse the front pass for click volumes while leaving hand-placed machinery in place.
    # 상점 외관 검사에서 클릭 범위는 조정하되 직접 배치한 설비는 보존한다.
    sign = L.require(unreal.load_asset(SIGN + str(slot)), SIGN + str(slot))
    pieces = building.get_editor_property("highlight_actors")
    matches = [a for a in pieces if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh == sign]
    L.require(len(matches) == 1, building.get_actor_label() + " 간판 확인 필요")


def facade(d, slot, location, folder):
    x, y, yaw = location
    parts = []
    color = ACCENTS[slot]
    inn = slot == 7
    front = 63 if inn else 207
    sign_side = (44, -47, 24, -50, 46, 0, -18, 0)[slot]

    def add(model, forward, side, z=-9, scale=1, turn=0):
        pos = d.t.offset(x, y, yaw, forward, side)
        factors = scale if isinstance(scale, tuple) else (scale,) * 3
        parts.append(d.place(model, *pos, yaw + turn, stretch=factors, z=z, folder=folder))

    def glow(forward, side, z, power, reach, hue=color):
        d.light(*d.t.offset(x, y, yaw, forward, side), z, power, reach, hue)

    def pod(style, forward, side, z=-9, scale=1, turn=0):
        # Align the cylinder and glass by their shared source pivot, before centring the pair on the roof.
        # 본체와 유리의 공통 원점을 맞춘 후 설비 전체를 지붕에 놓는다.
        model = LAB + "LabCapsule" + style
        add(model + "_Capsule", forward, side, z, scale, turn)
        origin = parts[-1].get_actor_location()
        parts.append(d.t.mesh(model + "_Glass", origin.x, origin.y, yaw=yaw + turn, scale=scale, z=origin.z, folder=folder, ground=False))

    if not inn:
        add(MODULE + "MFloor02-700x350-1", 359, 0, -6, (1.42, 0.91, 1))
    # The white composites are open toward the street. The rear screen is also the backdrop for the portrait camera.
    # 흰 복합재 모듈 입구를 길 쪽으로 두고 안쪽 디스플레이를 상인 대화 배경으로 쓴다.
    if slot in (1, 7):
        add(PREFAB + "Block_Balcon", front - 188, 0, -11, (0.98, 1.14, 1.02))
    else:
        corners = ("Block_A_R", "Block_A_L") if slot in (2, 6) else ("Block_C_01_R", "Block_C_01_L")
        for s, model in zip((1, -1), corners):
            add(PREFAB + model, front - 173, s * 163, -11, (1.06, 0.815, 0.92))
    add(WALL, front - 361, 0, -9, (1, 0.92, 1.04))
    if slot in (0, 3, 5):
        add(GATE, front + 15, 0, -9, (1.49, 1.3, 1.05))
        add(MODULE + "MWall07-350x350-1", front - 102, 0, -7, (1, 1.54, 0.99))
    else:
        add(MODULE + "MWall03-350x350-2", front - 125, 0, -7, (1, 1.76, 1.01), 180)
        if inn:
            add(ROOF + "Door01", front - 102, 0, -8, 1.08, 90)
        for s in (-1, 1):
            add(MODULE + "MPillar02_1", front - 10, s * 272)
    # Brackets hold each terminal at the side of the service window, below the lightbox.
    # 창구 양옆의 단말기와 돌출 간판이 브래킷에 걸리도록 고정한다.
    for s in (-1, 1):
        add(BEAM, front + 36, s * 145 + sign_side, 322, (0.24, 1, 0.87))
        if slot in (2, 6, 7) and s == -1:
            pod("10", front - 15, -166, -8, 0.88)
            continue
        add(MODULE + "MPillar02_1", front - 22, s * 174, -8, (0.57, 0.96, 0.39))
        add(LAB + "LabDisplay01_2", front + 4, s * 174, 116, 1.19, -s * 28)
    glow(front + 48, -95, 259, 49, 431)
    glow(front + 188, 198, 129, 26, 352, (255, 192, 152))
    top = 355
    if slot in (1, 3, 4, 5, 6):
        add(MODULE + "MFloor02-700x350-2", 27, 0, top, (1.08, 0.91, 3))
        parts[-1].static_mesh_component.set_material(0, unreal.load_asset(FLOOR))
        top += 3
    if slot == 0:
        pod("11_1", -12, 79, top, 1.16)
        add(ROOF + "AC01", -22, -213, top, 0.88, 90)
        add(ROOF + "Antenna01", -131, -281, top, 0.82)
        glow(105, 82, 523, 185, 447)
        add(LAB + "ControlPanel01", 315, -283, -8, 1.15, 15)
    elif slot == 1:
        add(ROOF + "AC02", -40, 129, top, 0.87, 90)
        add(ROOF + "Vent02", 45, -107, top, 2.46)
        pod("02_1", 173, -337, -7, 0.97, 19)
    elif slot == 2:
        pod("01", -23, 64, top, 1.13)
        add(ROOF + "Antenna01", -87, -201, top, 0.63)
        add(LAB + "LabHoloProjector01_Base", 311, 235)
        add(LAB + "LabHoloProjector01_Volume", 311, 235, 20)
        glow(57, 64, 484, 152, 406)
    elif slot == 3:
        for i in (-1, 1):
            add(ROOF + "AC01", -17, i * 135, top, 1.12, 90)
        add(ROOF + "Antenna02", -71, 263, top, 0.71)
        add(LAB + "ControlPanel01", 323, 276, -9, 1.13, -20)
    elif slot == 4:
        # The guild projects its open contracts beside the counter.
        # 길드는 계산대 옆에 받을 수 있는 의뢰를 홀로그램으로 띄운다.
        add(ROOF + "AC02", -40, -129, top, 0.87, 90)
        add(ROOF + "Antenna02", -71, 214, top, 0.71)
        add(LAB + "LabHoloProjector01_Base", 311, 235)
        add(LAB + "LabHoloProjector01_Volume", 311, 235, 20)
    elif slot == 5:
        for i in (-1, 0, 1):
            add(ROOF + "Vent02", 18, i * 180, top, 1.83)
        add(LAB + "ControlPanel01", 298, 265, -7, 1.14, -33)
    elif slot == 6:
        add(ROOF + "Vent02", -49, -97, top, 2.93)
        add(ROOF + "AC03", -95, 179, top, 1.17, 90)
        pod("02_2", 267, 268, -9, 0.79, -16)
    else:
        for i in (-1, 1):
            pod("02_1", -147, i * 158, top, 0.67, -i * 24)
        add(LAB + "ControlPanel01", 231, -157, -5, 0.93, 14)
        glow(-56, 0, 523, 90, 380, PINK)
    add("ArcadeSign" + str(slot), front + 74, sign_side, 289, 1.8)
    if slot in (0, 1, 3, 5, 6):
        for i in range(3):
            add(LAB + "LabBarrels01_" + str(i + 1), 277 + (i % 2) * 64, (1 if slot % 2 == 0 else -1) * (237 + i * 45), -8, 0.89 + 0.13 * i)
    return parts


def square(d):
    # A maintenance cradle outside combat. These are animated scenery, never combat units.
    # 전투 전용 배치를 유지하며 마을 정비대의 기계 야수는 배경 애니메이션만 재생한다.
    d.place(LAB + "LabHoloProjector01_Base", 75, 117, 145, 4.15, -3, "Foundry")
    d.place("NeonPad", 75, 117, 0, 0.278, 125, "Foundry")
    bull = "/Game/SciFi_Beast06/"
    d.t.skeletal(bull + "Mesh/SK_SciFi_Beast06_Skin1", 75, 117, 135, 3.05, bull + "Animations/Anim_SciFi_Beast06_Idle1", 126, "Foundry", play_rate=0.64)
    dog = "/Game/SciFi_Dog/"
    d.t.skeletal(dog + "Mesh/SK_SciFi_Dog_Skin1", -241, -555, 215, 2.07, dog + "Animations/Anim_SciFi_Dog_Idle1", 2, "Quest")
    d.place(LAB + "ControlPanel01", -193, -237, 168, 1.03, 2, "Quest")
    d.light(434, 81, 473, 325, 651, ICE)
    d.light(-195, -113, 623, 293, 806, (255, 219, 170))
    d.light(-74, 557, 349, 156, 548, PINK)
    d.light(-362, -482, 183, 36, 461, ICE)


def station(d):
    # Assemble a station over the service trench, behind the departure icon.
    # 출발 표식 뒤쪽의 정비 수로 위에 철도역을 조립한다.
    d.place(GATE, 1930, 0, 180, 1.57, -9, "Waygate")
    wall = L.require(unreal.load_asset(PANELS + "MWall03B"), "승강장 외벽")
    for i in range(-7, 8):
        y = 500 * i
        d.place(RAIL + "SM_Maglev_Track05", 2710, y, 180, 1, -328, "Transit")
        d.place(RAIL + "Maglev_Track02", 2384, y, 180, 1, -43, "Transit", stretch=(1, 5 / 7, 1))
        if i % 2 == 1:
            d.place(RAIL + "Maglev_Track01", 2710, y, 180, 1, -336, "Transit")
    for i in range(-3, 4):
        if i < 2:
            d.place(RAIL + "SM_Maglev_Train01", 2710, 968 * i + 93, 180, 1, 141, "Transit")
        d.light(2210, 968 * i, 421, 159, 829, ICE if i % 2 else VIOLET)
    for s, hue in ((-1, ICE), (1, PINK)):
        d.light(1467, s * 266, 326, 127, 710, hue)
        d.light(1623, s * 1510, 704, 228, 929, hue)
        for j in range(4):
            y = s * (832 + 692 * j)
            d.place(WALL, 1958, y, 180, z=-87, folder="Platform", stretch=(1, 1, 1.24), material=wall)
            d.place(MODULE + "MPillar02_1", 1910, y - s * 335, 180, 1.17, -15, "Platform")
        d.place(ROOF + "Antenna02", 1782, s * 1593, 180, 1.14, 0, "Platform")
    if not d.battle:
        d.place("ArcadeMarquee", 642, -2473, 155, 1.23, 137, "Arcade")
        d.place("ArcadeBull", 762, 2611, 208, 1.52, 622, "Arcade")
        d.light(696, 2449, 749, 128, 570, PINK)
        d.place(TOKYO + "StreetArch/SM_Post01", 691, -2496, 155, 1.5, -8, "Arcade")


def perimeter(d):
    width = 1800 if d.battle else 3000
    for s, hue in ((-1, ICE), (1, PINK)):
        for i in range(-3, 3):
            x = 300 + i * 600
            d.place("NeonRail", x, s * (width - 40), 90, 1, -9, "Parapet")
        for i in range(width // 600):
            d.place("NeonRail", -1740, s * (300 + i * 600), 0, 1, -9, "Parapet")
        posts = [(-499, 1035), (420, 1050), (1152, 476)] if d.battle else [(-1430, 575), (930, 440), (219, 2470)]
        for x, y in posts:
            d.place("NeonBeacon", x, s * y, 0, 0.81, -7, "Lights")
            lamp = d.t.light(*d.point(x, s * y), 167, hue, 39, 439)
            lamp.get_component_by_class(unreal.PointLightComponent).set_editor_property("specular_scale", 0.32)
        for i in range(6):
            x = -1040 + i * 797
            d.place("NeonTower" + str(i % 3), x, s * (width + 503), s * 90, 1, d.rng.randint(-2783, -1870), "Skyline")
        for rank in range(3):
            for i in range(6):
                height = d.rng.randint(250, 1300) + rank * 680
                d.place("NeonTower" + str(d.rng.randrange(3)), 3720 + 810 * rank, s * (401 + 750 * i - 226 * rank), 180, 1, height - 2780, "Skyline")
        if d.battle:
            for i, shop in enumerate(("Armory", "Lab", "Vault")):
                d.place("Neon" + shop, 1350 - i * 920, s * 1410, 180 + s * (35 + 36 * i), 0.89, -10, "Street")
                d.place(LAB + "LabCapsule01_Capsule", 934 - i * 900, s * 1410, 180 + s * 80, 1.21, -8, "Street")
            continue
        d.place("NeonTower2", 1480, s * 4237, s * 90, 1.24, -1027, "Skyline")
        for i in range(3):
            d.place("NeonTower" + str(i), 2771 + 742 * i, s * 3895, s * 90, 1.18, -1568 + 457 * i, "Skyline")
        for i, shop in enumerate(("Forge", "Hands", "Boots", "Hotel", "Jewel")):
            x = 1324 - i * 635
            d.place("Neon" + shop, x, s * 2843, 180 + 87 * s, 1.15, -20, "Arcade")
            d.place("NeonCanopy", x, s * 2843, 180 + 87 * s, 0.88, -20, "Arcade")
            d.light(x, s * 2380, 319, 132, 655, hue if i % 2 else GOLD)
        d.place(TOKYO + "Street_Light/SM_StreetLight01", -317, s * 2488, 180 if s == 1 else 0, 0.74, -8, "StreetFurniture")
        d.place(ROOF + "Cable02", 38, s * 2540, 0, 1, 488, "Arcade", stretch=(14.6, 4, 9))
    d.place("NeonMetro", 3852, 0, 180, 1.5, 254, "Transit")


def taxi_rank(d):
    d.place("ArcadeBay", -1317, 2094, -101, 1, -4, "Taxi")
    d.t.skeletal(HOVER, -1317, 2094, -11, 0.93, z=63, folder="Taxi")
    d.light(-1260, 2017, 66, 83, 553, ICE)
    d.light(-1454, 1766, 369, 127, 690, (254, 166, 111))
    d.place("ArcadeBay", -1293, -2045, 87, 0.87, -4, "Taxi")
    for j in range(3):
        d.place(TOKYO + "Road_Barriers/SM_Barrier01", -1557, -2237 + j * 175, 90, 1, -8, "Taxi")
    for x, y in ((179, -1451), (292, 1737), (-1378, -2452)):
        d.place(LAB + "ControlPanel01", x, y, 158, 1.13, -7, "StreetFurniture")
        d.light(x - 70, y, 133, 36, 359, ICE)
    for s in (-1, 1):
        d.place(TOKYO + "Road_Fences/SM_Fence03", -1681, s * 1088, 90, 1.12, -9, "StreetFurniture")


def compose(d):
    width = 1 if d.battle else 2
    for i in range(-1, 2):
        for j in range(-width, width + 1):
            d.place("NeonDeck", i * 1200, j * 1200, 0, z=-11, folder="Masonry")
    dark = L.require(unreal.load_asset(FLOOR), FLOOR)
    for i in range(-4, 4):
        for j in range(-2 * width, 2 * width):
            style = 1 if abs(i + 0.5) < 2 else 2
            d.place(MODULE + "MFloor02-700x350-" + str(style), i * 450 + 225, j * 750 + 375, 180 if i >= 0 else 0,
                    z=-9, folder="Concourse", stretch=(450 / 350, 750 / 700, 1), material=dark)
    d.place("NeonPad", 0, 0, 0, 1 if d.battle else 0.82, folder="Inlay")
    d.place("SealCyberpunk", 0, 0, 0, 1.12 if d.battle else 1, 2.11, "Inlay")
    station(d)
    perimeter(d)
    if d.battle:
        d.place("NeonGate", 1681, 0, 180, 1.03, -11, "Waygate")
    else:
        square(d)
        taxi_rank(d)
