from math import cos, hypot, pi, sin, tau

import unreal

import BakeFormFrameEquipment as importer
import BazaarOasis as oasis
import CaravanCamp as camp
import CastleKeep as castle
import TownArchitecture as kit
import TownSetPieces as pieces
import TownThemeLib as L

SKY = "/Game/SkyTown/Meshes/SM_"
COTTON = "/Game/Bazaar_Meshingun/Environment/Assets/Texture/Tiling/T_Cotton_01a_"
AWNING = camp.AWNING
POLE = camp.POLE
CURTAIN = SKY + "Tapestry0"
GARLAND = SKY + "FlagsSky01_6m"
LAMPS = SKY + "LampsHanging01_6m"
WAGONS = [SKY + "Cart01", SKY + "Cart02", camp.CARTS[0]]
HAY = [SKY + "HayBale01", SKY + "HayPile01"]
CRATES = [SKY + "Barrel01", SKY + "Box01"]
TREES = castle.OAKS
FIRE = camp.FIRE

# Warm dusk sinks the fields while lamps light the striped canvas.
# 따뜻한 해 질 녘 들판이 어두워지고 등불이 줄무늬 천막을 비춘다.
LOOK = {"sky": (6.4, (255, 214, 176), (0.62, 0.60, 0.74), -34, -50), "exposure": 0.56, "saturation": 0.96}
# The rows sit wider than in other towns, so a wider lens keeps the outer nameplates on screen.
# 상점 줄 간격이 다른 마을보다 넓어 바깥쪽 이름표가 화면에 들어오도록 화각을 넓힌다.
OVERVIEW = ((-4780, 0, 4380), (151, 0, 321), 59)
COUNTER = castle.COUNTER
SHOP_LIGHTS = ((548, 62, 196, 36, 412, (255, 198, 134)), (300, -150, 236, 40, 460, (255, 208, 150)))

# Canvas colour and peak height of each slot; the last entry is the inn.
# 슬롯마다 천 색과 꼭대기 높이를 정하며 마지막은 여관이다.
FRONTS = (("Red", 520), ("Blue", 500), ("Gold", 512), ("Red", 496), ("Green", 520), ("Gold", 500), ("Red", 506), ("Blue", 500))
CANVAS = {"Red": (0.62, 0.05, 0.04), "Blue": (0.05, 0.13, 0.36), "Gold": (0.78, 0.42, 0.06), "Green": (0.05, 0.24, 0.13)}
WEDGES = 16
RADIUS = 250
EAVES = 240
PEAK = 500


def canvas(color):
    # Pack cotton fills both blend slots; vertex red picks the coloured or the cream stripe.
    # 두 혼합 칸 모두 팩의 면직물 질감을 쓰고 정점의 빨간 채널로 색 줄과 크림색 줄을 나눈다.
    name = "MI_Circus" + color
    path = L.MATERIAL_DIR + "/" + name
    if L.ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    instance = L.require(unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, L.MATERIAL_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()), path)
    instance.set_editor_property("parent", pieces.master())
    for slot, tint in (("Base", CANVAS[color]), ("Worn", (0.86, 0.78, 0.62))):
        for key, suffix in (("Color", "D"), ("Normal", "N")):
            L.require(L.MEL.set_material_instance_texture_parameter_value(instance, slot + key, L.require(unreal.load_asset(COTTON + suffix), COTTON + suffix)), slot + key)
        L.require(L.MEL.set_material_instance_vector_parameter_value(instance, slot + "Tint", unreal.LinearColor(*tint, 1)), slot)
    L.require(L.ASSETS.save_loaded_asset(instance), path)
    return instance


def profile():
    # Sagging roof, short valance, then upright canvas walls: radius and height pairs.
    # 처진 지붕과 짧은 드림, 곧게 선 천 벽을 반지름과 높이로 나타낸다.
    roof = [(6 + (RADIUS + 14) * t, EAVES + 26 + (PEAK - EAVES - 26) * (1 - t) ** 1.45) for t in (i / 12 for i in range(13))]
    return [roof, [(RADIUS + 20, EAVES + 26), (RADIUS + 24, EAVES - 14)], [(RADIUS - 4, EAVES + 10), (RADIUS + 4, -14)]]


def bigtop():
    # No owned pack has a round tent, so bake one mesh and dress it in pack cloth.
    # 보유 팩에 둥근 천막이 없어 형태만 메시 하나로 굽고 팩의 천 질감을 입힌다.
    name = "CircusTent"
    if L.ASSETS.does_asset_exist(pieces.FOLDER + "/SM_" + name):
        return
    kit.WORK.mkdir(parents=True, exist_ok=True)
    slices = 4
    for wedge in range(WEDGES):
        stripe = wedge % 2
        for band, line in enumerate(profile()):
            rows = []
            for i, (r, z) in enumerate(line):
                (r0, z0), (r1, z1) = line[max(0, i - 1)], line[min(len(line) - 1, i + 1)]
                length = hypot(r1 - r0, z1 - z0)
                nr, nz = (z0 - z1) / length, (r1 - r0) / length
                row = []
                for k in range(slices + 1):
                    a = tau * (wedge + k / slices) / WEDGES
                    # The valance is scalloped at each stripe.
                    # 드림은 줄마다 둥글게 처진다.
                    drop = 16 * sin(pi * k / slices) if band == 1 and i == 1 else 0
                    row.append(len(kit.VERTS))
                    kit.VERTS.append((r * cos(a) / 100, (z - drop) / 100, r * sin(a) / 100, nr * cos(a), nz, nr * sin(a), a * RADIUS / 160, (z + r) / 160, 1 - stripe if band == 1 else stripe, 0, 0, 1, 0, 1))
                rows.append(row)
            for upper, lower in zip(rows, rows[1:]):
                for k in range(slices):
                    p, q, r, s = upper[k], lower[k], lower[k + 1], upper[k + 1]
                    kit.INDICES.extend((p, r, q, p, s, r))
    kit.save(name)
    importer.import_mesh(name, canvas("Red"), False, pieces.FOLDER, kit.WORK)


def tent(d, color, x, y, yaw, stretch, z, folder):
    actor = d.place("CircusTent", x, y, yaw, stretch=stretch, z=z, folder=folder)
    actor.static_mesh_component.set_material(0, canvas(color))
    return actor


def half(slot):
    return (303 if slot == 7 else 438, 304, min(520, FRONTS[slot][1] + 70) / 2)


def facade(d, slot, location, group):
    color, peak = FRONTS[slot]
    b = pieces.Builder(d, location, group, camp.linen(("02b", "02a", "01c", "02b", "01c", "02b", "01c", "02a")[slot]))
    inn = slot == 7
    depth = 178 if inn else 208
    b.actors.append(tent(d, color, *d.t.offset(*location, 0, 0), location[2], (depth / 254, 1.0, peak / 500), 0, group))
    b.part(POLE, 0, 0, peak - 40, (0.22, 0.22, 0.30))
    b.part(SKY + "Banner0" + str(1 + slot % 5), 14, 0, peak + 30, (0.42, 0.42, 0.42), 90)
    # Parted drapes mark the entrance.
    # 양쪽으로 걷은 휘장이 입구를 나타낸다.
    for s in (-1, 1):
        b.part(POLE, depth + 8, s * 96, -14, (0.18, 0.18, 0.46))
        b.part(HAY[0], 236, s * 226, -14, (0.62, 0.62, 0.62), 20 * s)
    b.part(CURTAIN + str(1 + slot % 5), depth + 10, 0, 6, (1.0, 1.0, 1.0), 0)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        return b.actors
    # A striped awning reaches over the counter.
    # 줄무늬 차양이 계산대까지 뻗는다.
    b.part(AWNING, 342, 0, -16, (1.12, 0.98, 1.10), 0)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [pieces.FOLDER + "/SM_CircusTent"] + ([] if slot == 7 else [AWNING]))


def fair(x, y):
    far = pieces.outside(x, y, 2400, 3500)
    return -28 + 6 * sin(x / 260 + sin(y / 330)) + pieces.smooth(700, 5200, far) * (330 + 210 * sin(x / 940 + 0.7) * sin(y / 1090))


def trodden(x, y):
    # Crowds have worn the grass down around the ring and the stalls.
    # 관객들이 밟아 원형 무대와 매대 둘레의 풀이 닳았다.
    lane = min(abs(y) - 260, abs(x - 640) - 170, abs(x + 1290) - 170, hypot(x, y) - 520)
    return min(1, max(0.1, 0.95 * (1 - pieces.smooth(-60, 260, lane + 50 * sin(x / 130) * sin(y / 150)))))


def prepare():
    material = pieces.surface("MI_CircusField", "Grass_Near_01", "Dirt_Near_01", (0.62, 0.62, 0.42), (0.86, 0.72, 0.56))
    pieces.heightfield("CircusField", fair, trodden, material)
    for color in CANVAS:
        canvas(color)
    bigtop()


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", camp.linen("02b"))
    for s in (-1, 1):
        for color, side, size in (("Red", 420, 0.52), ("Gold", 640, 0.36)):
            b.actors.append(tent(d, color, *d.t.offset(1775, 0, 180, 0, s * side), 180, (size, size, 1.05 if side == 420 else 0.8), 0, "Waygate"))
        b.part(POLE, 30, s * 270, -40, (0.8, 0.8, 1.16))
    b.part(POLE, 30, -320, 500, (0.7, 0.7, 1.24), roll=90)
    b.part(AWNING, 40, 0, 330, (0.7, 1.05, 0.98), 0)
    b.actors.append(pieces.garland(d, GARLAND, (1729, -270, 474), (1729, 270, 474), "Waygate"))
    return b.actors


def fairground(d):
    rng = d.rng
    for s in (-1, 1):
        # Performers practise in a small ring beside the shops.
        # 상점 옆 작은 원형 무대에서 곡예사가 연습한다.
        for i in range(12):
            a = tau * i / 12
            d.place(HAY[0], 90 + 330 * cos(a), s * 1530 + 330 * sin(a), 30 * i + 90, 1.5, z=-26, folder="Ring")
        d.place(POLE, 90, s * 1530, 0, stretch=(0.5, 0.5, 1.1), z=-30, folder="Ring")
        for i in range(4):
            pieces.garland(d, GARLAND, (90, s * 1530, 440), (90 + 330 * cos(tau * i / 4), s * 1530 + 330 * sin(tau * i / 4), 40), "Ring")
        d.place(SKY + "RugSky01", 90, s * 1530, 0, size=360, z=-24, folder="Ring")
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(POLE, x, s * y, 0, stretch=(0.26, 0.26, 0.46), z=-26, folder="Lamps")
            d.place(SKY + "Lantern01_Item04", x, s * (y - 20), 0, 1.1, z=176, folder="Lamps")
            d.light(x, s * (y - 24), 190, 34, 640, (255, 196, 124))
        # Garlands and lamp strings line the main lane.
        # 깃발 줄과 등 줄이 큰길 양옆을 따라간다.
        for i, x in enumerate((1000, 380, -1400)):
            pieces.garland(d, LAMPS if i % 2 else GARLAND, (x + 310, s * 330, 316), (x - 310, s * 330, 316), "Garlands")
        for x in (1310, 690, 70, -1090, -1710):
            d.place(POLE, x, s * 330, 0, stretch=(0.2, 0.2, 0.78), z=-26, folder="Garlands")
        for i, (x, y, color, size) in enumerate(((1700, 1110, "Gold", 0.8), (1700, 2480, "Red", 1.2), (-1720, 1480, "Blue", 0.9), (-1700, 2700, "Red", 1.1), (90, 2560, "Green", 1.15))):
            tent(d, color, x, s * y, 20 * i, (size, size, size * 0.96), -14, "Tents")
        for i, (x, y) in enumerate(((1620, 790), (-1660, 930), (1640, 1780), (-1640, 2080), (480, 2900))):
            d.place(WAGONS[i % 3], x, s * y, rng.randrange(360), 1.0, z=-26, folder="Wagons")
            d.place(rng.choice(CRATES), x + 170, s * (y + 60), rng.randrange(360), 1.0, z=-26, folder="Wagons")
            d.place(HAY[i % 2], x - 160, s * (y + 90), rng.randrange(360), 0.9, z=-26, folder="Wagons")
        for i in range(14):
            d.place(SKY + "FenceGarden01_200cm", 2010, s * (640 + 202 * i), 90, 1.0, z=-26, folder="Fences")
        for i in range(18):
            d.place(SKY + "FenceGarden01_200cm", 1900 - 202 * i, s * 3160, 0, 1.0, z=-26, folder="Fences")


def showground(d):
    # The main big top towers behind the gate with smaller tents around it.
    # 문 뒤에 대형 천막이 솟고 작은 천막이 둘러선다.
    rng = d.rng
    tent(d, "Red", 4200, 0, 11, (5.6, 5.6, 3.7), fair(4200, 0) - 20, "BigTop")
    for i in range(16):
        a = tau * i / 16
        x, y = 4200 + 1560 * cos(a), 1560 * sin(a)
        d.place(POLE, x, y, 0, stretch=(0.7, 0.7, 1.5), z=fair(x, y) - 20, folder="BigTop")
    for s in (-1, 1):
        for i, (x, y, color, size) in enumerate(((2700, 1500, "Blue", 2.0), (3100, 2700, "Gold", 2.5), (1100, 4150, "Red", 2.4), (-500, 4250, "Green", 2.0), (-1900, 4000, "Gold", 2.2), (5200, 2300, "Blue", 3.0))):
            tent(d, color, x, s * y, 13 * i, (size, size, size * 0.9), fair(x, s * y) - 14, "Tents")
        for i in range(24):
            x, y = (rng.randint(2400, 6200), s * rng.randint(3300, 4600)) if i < 10 else (rng.randint(-2600, 2200), s * rng.randint(4700, 6000))
            d.place(TREES[i % len(TREES)], x, y, rng.randrange(360), height=rng.randint(560, 900), z=fair(x, y) - 24, folder="Trees")
    pieces.restyle_horizon(d, TREES, camp.CLIFFS, ((pieces.FOLDER + "/SM_CircusTent", 1000), (TREES[0], 900)), fair, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_CircusHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.54, 0.55, 0.38), 900, 0.9, 0.95), 60000, -220)
    d.place("CircusField", 0, 0, 0, folder="Ground")
    d.place(SKY + "Pavement_Circle_01", 0, 0, 0, 0.44, z=-54, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -4, "Inlay")
    fairground(d)
    showground(d)
