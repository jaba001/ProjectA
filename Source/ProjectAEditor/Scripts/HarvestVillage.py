from math import cos, hypot, radians, sin

import unreal

import CastleKeep as castle
import TownSetPieces as pieces
import TownThemeLib as L
import WorldTreeGrove as grove

PART = castle.PART
VILLAGE = grove.PARTS
FLORA = grove.FLORA
WARE = "/Game/Bazaar_Meshingun/Environment/Assets/Mesh/Prop/SM_"
FARM = "/Game/InfinityBladeIceLands/Environments/Misc/Exo_Deco01/StaticMesh/SM_"
BOARDS = "/Game/MedievalVillage/Materials/Tileable/MI_Wood_Planks_004"
WALL = VILLAGE + "wall_3mx3m_001"
TIMBER = PART + "Stone_Wall_Thin_01"
THATCH = VILLAGE + "Roof_M_001"
WHEAT = FLORA + "wheat01"
HAY = FARM + "Exo_Hay"
FLOWERS = [FLORA + name for name in ("Ramashka01", "Ramashka02", "flowers01", "flowers04", "Grass1_03", "Grass2_04")]
TREES = [castle.OAKS[0], castle.OAKS[1], FLORA + "Tree02"]

# Late afternoon light keeps the grain golden without washing out the plaster walls.
# 회벽이 하얗게 뜨지 않으면서 밀이 금빛으로 보이는 늦은 오후 햇빛이다.
LOOK = {"sky": (7.8, (255, 224, 172), (0.70, 0.58, 0.40), -41, 52), "exposure": 0.51, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = castle.CRATES
SHOP_LIGHTS = ((548, 62, 196, 34, 412, (255, 200, 140)), (300, -150, 236, 16, 420, (255, 226, 184)))
MILL = (2420, -1500)

# Wall height, roof rise and build of each slot; the last entry is the inn.
# 슬롯마다 벽 높이·지붕 높이·구조를 정하며 마지막은 여관이다.
FRONTS = ((372, 214, "barn"), (346, 236, "cottage"), (388, 220, "cottage"), (358, 226, "barn"), (380, 238, "cottage"), (352, 210, "barn"), (366, 228, "barn"), (376, 232, "cottage"))
# Grain fields as x, y, half length and half width.
# 밀밭의 중심 x·y와 절반 길이·너비다.
FIELDS = (
    (3150, 1250, 620, 860), (3050, 3080, 720, 760), (4750, 1500, 800, 1050), (4550, 3700, 700, 850), (3750, -2850, 900, 620), (4800, -1150, 700, 780), (3380, -640, 420, 330),
    (-900, 3900, 1150, 520), (1350, 3950, 850, 560), (-1150, -3950, 950, 540), (950, -3900, 950, 520), (-2950, 1500, 520, 900), (-2950, -1500, 520, 900),
)


def boards():
    return {"Stone_Wall_01": L.require(unreal.load_asset(BOARDS), BOARDS)}


def half(slot):
    height, rise, _ = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + rise) / 2)


def cottage(b, height, rise, depth, width):
    # Stone and plaster walls carry a tiled roof; crossed timbers frame the front.
    # 돌과 회벽 위에 기와지붕을 얹고 정면에는 목재 골조를 댄다.
    for s in (-1, 1):
        b.part(WALL, s * depth, 0, -13, (width / 150, 1, (height + 16) / 300), 90 * s)
        b.part(WALL, 0, s * width, -13, (depth / 150, 1, (height + 16) / 300), 90 + s * 90)
        for bay in (-1, 0, 1):
            b.part(THATCH, bay * (depth + 43) * 2 / 3, s * (width + 31) / 2, height - 24, ((width + 39) / 206, (depth + 44) / 150, (rise + 25) / 111), -90 * s)
        for slope, name in ((-1, "Slope_Left_01"), (1, "Slope_Right_01")):
            b.part(PART + "Stone_Wall_Thin_" + name, s * (depth - 20), -slope * s * width / 2, height - 28, (width / 300, 0.4, rise / 300), -90 * s)
        b.part(VILLAGE + "Window_003", depth + 14, s * width * 0.66, 104, (1.1, 1.4, 1.5))


def barn(b, height, rise, depth, width):
    b.around(TIMBER, 0, 0, -12, depth, width, 300, (height + 12) / 300, 0.5, 26)
    castle.gable_roof(b, height, depth, width, rise)
    for s in (-1, 1):
        b.part(VILLAGE + "Window_003", depth + 8, s * width * 0.66, 116, (1.1, 1.35, 1.35))


def frame(b, height, depth, width):
    # Corner posts, sill and lintel beams hide every wall seam seen from the counter.
    # 계산대에서 보이는 벽 이음새는 모서리 기둥과 위아래 보로 가린다.
    for s in (-1, 1):
        for end in (-1, 1):
            b.part(PART + "Wood_Pillar_01", end * (depth - 2), s * (width - 2), -14, (0.6, 0.6, (height + 4) / 300))
        b.part(PART + "Wood_Pillar_04", depth + 6, s * 104, -14, (1, 1, (height + 4) / 300))
        b.part(PART + "Wood_Plank_01", 0, s * (width + 6), height - 38, (2 * depth / 299, 1.2, 5), 0)
    for z in (62, height - 38):
        for s in (-1, 1):
            b.part(PART + "Wood_Plank_01", depth + 10, s * (width + 100) / 2, z, ((width - 104) / 299, 0.8, 4.4), 90)
    b.part(PART + "Wood_Plank_01", depth + 10, 0, height - 38, (212 / 299, 0.8, 4.4), 90)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, boards())
    height, rise, build = FRONTS[slot]
    inn = slot == 7
    depth, width = (170 if inn else 213), 252
    (cottage if build == "cottage" else barn)(b, height, rise, depth, width)
    frame(b, height, depth, width)
    b.part(VILLAGE + "Door_Exterior_Frame_001", depth + 12, 0, -14, (1.15, 1.18, 1.14))
    b.part(VILLAGE + "Door_Exterior_001_new", depth + 13, 0, -10, (1, 1.18, 1.14))
    if build == "cottage":
        b.part(VILLAGE + "Chimney_Inclined_001", -72, (1 if slot % 3 else -1) * 128, height + rise * 0.24, (1.48, 1.32, 3.1))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(HAY, 222, -226, -12, (1, 1, 1), 24)
        b.part(PART + "Wood_Pillar_04", 256, -166, -12, (0.9, 0.9, 0.62))
        b.part(L.DUNGEON + "/light/SM_PROP_candle_dungeon_05", 256, -166, 172, (1.4, 1.4, 1.4))
        return b.actors
    b.part(castle.TILES, 328, 0, 272, ((2 * width + 44) / 300, 246 / 300, 0.33), -90)
    for s in (-1, 1):
        b.part(PART + "Wood_Pillar_04", 430, s * (width - 2), -12, (1.25, 1.25, 1.0))
        name, size = WARES[slot][s > 0]
        b.part(name, depth + 62, s * 206, -10, (size, size, size), 31 * s)
        # Sheaves hang from the porch posts as the village's harvest mark.
        # 마을의 추수 표시로 처마 기둥에 밀단을 묶는다.
        d.place(WHEAT, *d.t.offset(*location, 442, s * (width - 2)), 60 * s, stretch=(0.17, 0.17, 0.3), z=118, folder=group)
    b.part(PART + "Wood_Plank_01", 430, 0, 278, ((2 * width + 40) / 299, 1.1, 3.6), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


WARES = (
    ((WARE + "WoodCrate_01a", 1.3), (WARE + "Metalware_04b", 1.8)),
    ((HAY, 0.9), (WARE + "WoodCrate_02b", 1.1)),
    ((WARE + "WeaverBasket_01a", 1.5), (WARE + "Porcelain_03c", 1.4)),
    ((WARE + "WoodCrate_02a", 1.2), (WARE + "WeaverBasket_02a", 1.4)),
    ((WARE + "WeaverBasket_Spice_01a", 1.4), (WARE + "Claypot_04a", 1.2)),
    ((WARE + "WeaverBasket_03a", 1.4), (HAY, 0.9)),
    ((WARE + "FlourSack_01a", 1.1), (WARE + "WeaverBasket_01a", 1.5)),
)


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL if FRONTS[slot][2] == "cottage" else TIMBER] + ([] if slot == 7 else [castle.TILES]))


def paved(x, y):
    # Cobbles follow the main road, both market lanes and the round square.
    # 돌길은 중앙 길과 두 상점 골목, 둥근 광장을 따라 놓인다.
    lane = min(abs(x - 560), abs(x + 1420)) - 300 if abs(y) < 2420 else 999
    return min(abs(y) - 330, lane, hypot(x, y) - 900)


def field(x, y):
    # Positive inside a field, fading to zero at its edge.
    # 밀밭 안쪽은 양수이고 가장자리에서 0이 된다.
    return max(min(fx - abs(x - cx), fy - abs(y - cy)) for cx, cy, fx, fy in FIELDS)


def meadow(x, y):
    far = pieces.outside(x, y, 2260, 3300)
    climb = pieces.smooth(500, 5200, far)
    return -13 + 3 * sin(x / 190) * sin(y / 230) - 20 * pieces.smooth(0, 300, far) + climb * (300 + 190 * sin(x / 1720 + 0.6) * sin(y / 1540)) + pieces.smooth(200, 1400, far) * 17 * sin(x / 431 + y / 517)


def tilled(x, y):
    road = 1 - pieces.smooth(230, 420, abs(y - 110 * sin(x / 1100))) if abs(x) > 1700 else 0
    yard = 1 - pieces.smooth(-40, 330, paved(x, y) + 70 * sin(x / 83 + y / 131)) if pieces.outside(x, y, 1950, 2900) == 0 else 0
    grain = pieces.smooth(-60, 70, field(x, y))
    return max(road, 0.9 * yard, 0.92 * grain) + 0.1 * sin(x / 71) * sin(y / 89)


def prepare():
    material = pieces.surface("MI_HarvestMeadow", "Grass_Near_01", "Dirt_Near_01", (1.05, 1.0, 0.72), (1.18, 0.98, 0.70))
    pieces.heightfield("HarvestMeadow", meadow, tilled, material)


def gateway(d):
    # A roofed timber gate opens onto the farm road.
    # 지붕을 얹은 목조 문이 농로로 이어진다.
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", boards())
    for s in (-1, 1):
        for end in (-1, 1):
            b.part(PART + "Wood_Pillar_01", end * 92, s * 318, -14, (1.1, 1.1, 1.62))
        b.part(PART + "Wood_Plank_01", 0, s * 318, 420, (240 / 299, 1.6, 6))
        b.part(PART + "Wood_Plank_01", s * 92, 0, 440, (690 / 299, 1.6, 7), 90)
        b.part(HAY, 60, s * 420, -14, (1.2, 1.2, 1.2), 70 * s)
    castle.gable_roof(b, 478, 128, 352, 176)
    return b.actors


def windmill(d):
    # Tapered stone drum, shingled cap and four lattice sails facing the square.
    # 위로 갈수록 좁아지는 석조 몸체와 너와 지붕에 광장을 향한 격자 날개 네 장을 단다.
    x, y = MILL
    base = meadow(x, y)
    b = pieces.Builder(d, (x, y, 180), "Windmill")
    for i, radius in enumerate((330, 296, 262)):
        b.quarters(PART + "Stone_Wall_Thin_Round_01", 0, 0, base - 30 + i * 262, radius, 400, 0.89)
    b.quarters(PART + "Shingle_Roof_Round_01", 0, 0, base + 748, 318, 300, 0.56)
    b.part(PART + "Wood_Floor_01_Round_01", 0, 0, base + 742, (1.03, 1.03, 1.4))
    b.part(PART + "Wood_Door_01_Left_01", 338, 0, base - 10, (1.6, 1, 1.15), -90)
    for angle, z in ((0, 330), (0, 560)):
        b.part(VILLAGE + "Window_003", 306 - z * 0.06, 0, base + z, (1.6, 1.5, 1.5), angle)
    hub = (x - 372, y, base + 800)

    def bar(path, along, across, angle, length, thick, turn=0):
        # Local axes: along runs out on the sail, across is its trailing side.
        # along은 날개 바깥 방향, across는 날개의 뒷전 방향이다.
        a = radians(angle)
        py = hub[1] - along * sin(a) + across * cos(a)
        pz = hub[2] + along * cos(a) + across * sin(a)
        d.t.mesh(path, hub[0], py, z=pz, roll=angle + turn, stretch=(thick, thick, length / 300), ground=False, folder="Windmill")

    d.t.mesh(PART + "Wood_Pillar_01", hub[0] - 26, y, z=hub[2], pitch=-90, stretch=(1.4, 1.4, 0.75), ground=False, folder="Windmill")
    for angle in (28, 118, 208, 298):
        bar(PART + "Wood_Pillar_04", 0, 0, angle, 640, 1.5)
        for across in (92, 176):
            bar(PART + "Wood_Pillar_05", 120, across, angle, 500, 1.1)
        for i in range(11):
            bar(PART + "Wood_Pillar_05", 126 + i * 49, 0, angle, 180, 1.0, 90)


def hedge(d):
    b = pieces.Builder(d, (0, 0, 0), "Fence")
    for s in (-1, 1):
        for i in range(8):
            b.part(PART + f"Wood_GuardRail_0{1 + i % 3}", 1960, s * (620 + i * 300), -14, (1, 1.2, 1.05), 90)
        for i in range(12):
            b.part(PART + f"Wood_GuardRail_0{1 + i % 3}", 1810 - i * 300, s * 2985, -14, (1, 1.2, 1.05))
        for i in range(8):
            b.part(PART + "Stone_Wall_Thin_Unfinished_01", -1890, s * (620 + i * 300), -16, (1.02, 0.6, 0.86), 90)


def yard(d):
    rng = d.rng
    for s in (-1, 1):
        for path, x, y, yaw, tall in (
            (FARM + "Exo_Cart_Damaged", 60, 2130, 74, 150), (HAY, 150, 1470, 20, 112), (HAY, 40, 1545, 96, 112), (HAY, 95, 1505, 61, 0), (WARE + "FlourSack_01a", 170, 2480, 0, 88),
            (WARE + "WoodCrate_02a", 60, 2560, 24, 96), (WARE + "WeaverBasket_01a", 160, 2600, 0, 70), (L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02", -1590, 2150, 0, 128),
            (WARE + "WheelBarrow_01a", -1600, 700, 60, 96), (HAY, -1650, 2620, 12, 118), (HAY, -1540, 2700, 80, 118),
        ):
            d.place(path, x, s * y, yaw * s, height=tall or 112, z=-14 if tall else 92, folder="Market")
        for x, y in ((760, 470), (-430, 790), (-1330, 520)):
            d.place(PART + "Wood_Pillar_04", x, s * y, 0, stretch=(1.1, 1.1, 0.72), z=-14, folder="Lamps")
            d.place(WARE + "Lamp_01a", x, s * y, 0, 1.35, z=198, folder="Lamps")
            d.light(x, s * y, 250, 22, 560)
        for x, y in ((1700, 590), (1720, 1340), (1740, 2620), (300, 2740), (-900, 2760), (-1740, 1300), (90, 1260), (-260, 1890), (1180, 420)):
            for _ in range(11):
                px, py = x + rng.randint(-150, 150), s * (y + rng.randint(-110, 110))
                if d.in_shop_view(px, py, 60) or paved(px, py) < 30:
                    continue
                d.place(rng.choice(FLOWERS), px, py, rng.randrange(360), height=rng.randint(42, 88), z=-18, folder="Flowers")
        for x, y, tall in ((1660, 2700, 620), (-1690, 2740, 520), (120, 2820, 560)):
            d.place(castle.OAKS[s > 0], x, s * y, 71 * s, height=tall, z=-24, folder="Trees")


def farmland(d):
    rng = d.rng
    spots = []
    for cx, cy, fx, fy in FIELDS:
        for i in range(int(2 * fx / 112)):
            for j in range(int(2 * fy / 112)):
                x, y = cx - fx + 56 + i * 112 + rng.randint(-34, 34), cy - fy + 56 + j * 112 + rng.randint(-34, 34)
                if hypot(x - MILL[0], y - MILL[1]) < 520 or abs(y - 110 * sin(x / 1100)) < 300:
                    continue
                spots.append((x, y, meadow(x, y) - 16, rng.randrange(360), rng.randint(138, 188)))
    pieces.planted(d, WHEAT, spots, "Fields")
    for x, y, yaw, scale, name in ((4020, 760, 164, 0.62, "Building_01"), (4050, -1800, 195, 0.66, "Building_02"), (3820, 2350, 88, 0.62, "Building_02"), (5650, 700, 180, 0.8, "Building_01")):
        d.place(castle.WHOLE + name, x, y, yaw, scale, z=meadow(x, y) - 50, folder="Farms")
    for s in (-1, 1):
        for i in range(15):
            x, y = -2350 + i * 500 + rng.randint(-110, 110), s * (rng.randint(4600, 5000) if i < 9 else rng.randint(4650, 5400))
            d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(720, 1120), z=meadow(x, y) - 25, folder="Trees")
        for i in range(24):
            x, y = 2230 + rng.randint(-60, 60), s * (430 + i * 128)
            if hypot(x - MILL[0], y - MILL[1]) > 480:
                d.place(rng.choice([FLORA + "bush01", FLORA + "bush02", *FLOWERS]), x, y, rng.randrange(360), height=rng.randint(80, 150), z=meadow(x, y) - 14, folder="Hedges")
            x, y = -2300 + i * 190, s * (3230 + rng.randint(-60, 60))
            d.place(rng.choice([FLORA + "bush01", FLORA + "bush03", *FLOWERS]), x, y, rng.randrange(360), height=rng.randint(80, 160), z=meadow(x, y) - 14, folder="Hedges")
    for i in range(9):
        d.place(HAY, 2550 + (i * 733) % 2600, (-1 if i % 2 else 1) * (420 + (i * 977) % 2900), i * 47, height=150, z=meadow(2550 + (i * 733) % 2600, (-1 if i % 2 else 1) * (420 + (i * 977) % 2900)) - 8, folder="Bales")


def horizon():
    # Swap only the painted meshes of the authored horizon. Labels, layout and instances stay.
    # 원경에 직접 배치된 액터의 이름·배치·인스턴스는 유지하고 채색 메시만 바꾼다.
    for actor in L.ACTORS.get_all_level_actors():
        folder = str(actor.get_folder_path())
        if folder in ("Horizon/Hamlets", "Horizon/Fields") and isinstance(actor, unreal.StaticMeshActor):
            mesh = actor.static_mesh_component.static_mesh.get_name()
            path = {"SM_Wheat": WHEAT, "SM_Windmill": castle.WHOLE + "Tower_Round_01_Exterior"}.get(mesh, castle.WHOLE + "Building_01")
            if not actor.static_mesh_component.static_mesh.get_path_name().startswith(L.MATERIAL_DIR.rsplit("/", 1)[0] + "/"):
                continue
            point = actor.get_actor_location()
            pieces.restyle(actor, path, {"SM_Wheat": 172, "SM_Windmill": 900}.get(mesh, 520), point.x, point.y, meadow(point.x, point.y) - 18)
        elif folder == "Horizon/Orchards":
            for component in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
                old = component.static_mesh
                path = {"SM_Oak_Tree": castle.OAKS[0], "SM_Poplar_Tree": castle.OAKS[1], "SM_Birch_Tree": FLORA + "Tree02", "SM_Bush": FLORA + "bush02"}.get(old.get_name())
                if not path:
                    continue
                new = L.require(unreal.load_asset(path), path)
                before, after = old.get_bounding_box(), new.get_bounding_box()
                ratio = (before.max.z - before.min.z) / (after.max.z - after.min.z)
                places = [component.get_instance_transform(i, True) for i in range(component.get_instance_count())]
                component.set_editor_property("override_materials", [])
                component.set_static_mesh(new)
                for i, place in enumerate(places):
                    point, scale = place.translation, place.scale3d.z * ratio
                    place.translation = L.vec(point.x, point.y, meadow(point.x, point.y) - 20 - after.min.z * scale)
                    place.scale3d = L.vec(scale, scale, scale)
                    component.update_instance_transform(i, place, True, i == len(places) - 1, True)


def compose(d):
    d.t.ground(L.ground_instance("MI_HarvestHorizon", pieces.SURFACES + "Grass_Near_01_BC", (1.05, 1.0, 0.72), 900, 0.82, 0.95), 60000, -190)
    d.place("HarvestMeadow", 0, 0, 0, folder="Ground")
    for i in range(-6, 7):
        for j in range(-9, 10):
            x, y = i * 292, j * 292
            if paved(x, y) < 40:
                d.place(PART + ("Stone_Floor_01" if (i + j) % 2 else "Stone_Floor_02"), x, y, 90 * ((i * 3 + j) % 4), stretch=(1, 1, 1), z=-28, folder="Masonry", swap=castle.paving())
    d.place(PART + "Stone_Floor_Round_01", 0, 0, 0, stretch=(2.1, 2.1, 1), z=-22, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -0.6, "Inlay")
    windmill(d)
    hedge(d)
    yard(d)
    farmland(d)
    horizon()
