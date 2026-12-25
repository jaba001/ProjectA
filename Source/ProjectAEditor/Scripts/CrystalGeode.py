from math import cos, radians, sin

import unreal

import CrimsonAbbey as abbey
import CryptQuarter as crypt
import SanctuaryTemple as temple
import TownSetPieces as pieces
import TownThemeLib as L

SHARD = "/Game/InfinityBladeIceLands/Environments/Ice/Env_Ice_Ground/StaticMesh/SM_IceCrystals"
CLUSTER = "/Game/__GroundAttackVFX/_GenericSource/FBX/SM_MyCrystalCluster"
GLASS = "/Game/__GroundAttackVFX/_GenericSource/Material/M_Vfx_Basic_Wall"
TREES = abbey.TREES
GRASS = abbey.GRASS

# Cool overcast light lets the lit crystals carry the colour.
# 차갑고 흐린 빛 아래에서 빛나는 수정이 색을 이끈다.
LOOK = {"sky": (5.4, (214, 214, 255), (0.48, 0.48, 0.66), -42, -56), "exposure": 0.86, "saturation": 0.88}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = abbey.COUNTER
CRATES = abbey.CRATES
SHOP_LIGHTS = ((548, 62, 196, 36, 412, (255, 208, 176)), (300, -150, 236, 26, 420, (206, 176, 255)))

# Crystal hue, boulder mesh and boulder height of each slot; the last entry is the inn.
# 슬롯마다 수정 색과 바위 종류, 바위 높이를 정하며 마지막은 여관이다.
FRONTS = (("Violet", 2, 430), ("Rose", 1, 452), ("Azure", 2, 418), ("Violet", 1, 440), ("Azure", 1, 446), ("Rose", 2, 426), ("Violet", 2, 436), ("Azure", 2, 424))
HUES = {"Violet": (0.17, 0.08, 0.36), "Rose": (0.36, 0.11, 0.21), "Azure": (0.07, 0.20, 0.36)}
GLOW = {"Violet": (170, 110, 255), "Rose": (255, 120, 176), "Azure": (110, 184, 255)}


def crystal(hue):
    glass = L.tint_instance("MI_Crystal" + hue, GLASS, {"Color": (*HUES[hue], 1)}, {"Roughness": 0.12, "RimPower": 2.2})
    return {"M_IceShard": glass, "M_Vfx_Basic_Wall": glass}


def boulder(index):
    return temple.part("RockBackround" + str(index))


def half(slot):
    return (303 if slot == 7 else 438, 304, min(520, FRONTS[slot][2] + 130) / 2)


def facade(d, slot, location, group):
    hue, rock, height = FRONTS[slot]
    b = pieces.Builder(d, location, group, crystal(hue))
    inn = slot == 7
    depth, width = (186 if inn else 214), 262
    # A hollow geode boulder is the house and a stone arch opens its face.
    # 속이 빈 정동석 바위가 집이고 앞면에 석조 아치 문을 낸다.
    mesh = L.require(unreal.load_asset(boulder(rock)), "boulder").get_bounding_box()
    size = [getattr(mesh.max, axis) - getattr(mesh.min, axis) for axis in "xyz"]
    b.part(boulder(rock), -6, 0, -110, (2 * depth / size[0], 2 * width / size[1], (height + 110) / size[2]), 0)
    b.part(crypt.part("Doorway_Pillar_01"), depth + 14, 0, -14, (1.3, 1.0, 0.92), 0)
    b.part(crypt.part("Door_01"), depth + 22, 0, -12, (1.4, 1.44, 1.02), 0)
    # Crystals break through the crown and lean out of the flanks.
    # 수정이 바위 위와 옆면을 뚫고 솟는다.
    b.part(SHARD, -40, 10, height - 60, (3.0, 3.4, 3.2), 40 * slot)
    b.part(CLUSTER, 60, -90, height - 86, (1.8, 1.5, 1.7), 30 + 50 * slot)
    b.part(SHARD, 40, 130, height - 110, (1.9, 1.9, 2.0), 110 + 30 * slot)
    for s in (-1, 1):
        b.part(CLUSTER, depth - 20, s * (width - 24), -20, (1.5, 0.9, 1.7), 60 * s)
        b.part(SHARD, -40, s * (width - 14), -20, (2.2, 2.2, 2.6), 90 * s)
    x, y = d.t.offset(*location, 60, 0)
    d.light(x, y, height + 120, 30, 620, GLOW[hue])
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        return b.actors
    # A rough slab on stone posts covers the counter.
    # 돌기둥에 얹은 석판이 계산대를 덮는다.
    b.part(crypt.part("Floor_Flagstone_01"), 330, 0, 264, (0.62, 1.30, 1.6))
    for s in (-1, 1):
        b.part(crypt.part("Pillar_02"), 426, s * 236, -14, (0.62, 0.62, 0.70))
        b.part(SHARD, 426, s * 214, 284, (0.95, 0.95, 1.1), 80 * s)
        b.part(SHARD, 262, s * 226, -16, (1.0, 1.0, 1.3), 50 * s + 20 * slot)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [boulder(FRONTS[slot][1]), SHARD, CLUSTER])


def basin(x, y):
    # A quarry bowl steps up around the square.
    # 광장을 두른 채석장이 단을 이루며 올라간다.
    far = pieces.outside(x, y, 2200, 3300)
    return -30 + 5 * sin(x / 190) * sin(y / 220) + sum(pieces.smooth(edge, edge + 240, far) for edge in (420, 1500, 2700)) * 300 + pieces.smooth(80, 700, far) * 44 * sin(x / 330 + 0.5) * sin(y / 290)


def dust(x, y):
    lane = min(abs(y) - 230, abs(x - 640) - 130, abs(x + 1290) - 130)
    return min(1, max(0.05, 0.9 * (1 - pieces.smooth(-40, 200, lane + 46 * sin(x / 120) * sin(y / 140))) + 0.12 * sin(x / 211) * sin(y / 253)))


def prepare():
    material = pieces.surface("MI_CrystalQuarry", "Rock_Near_01", "Dirt_Near_01", (0.62, 0.60, 0.74), (0.66, 0.62, 0.72))
    pieces.heightfield("CrystalQuarry", basin, dust, material)
    for hue in HUES:
        crystal(hue)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", crystal("Violet"))
    b.part(crypt.part("Doorway_Pillar_01_Lrg"), 0, 0, -30, (1.4, 1.36, 0.86), 0)
    for s in (-1, 1):
        b.part(SHARD, 30, s * 520, -40, (6.5, 6.5, 8.2), 100 * s)
        b.part(CLUSTER, 90, s * 420, -30, (2.8, 1.8, 2.8), 40 * s)
        b.part(SHARD, 10, s * 250, 600, (2.6, 2.6, 3.0), 70 * s)
        d.light(1690, s * 520, 340, 60, 1100, GLOW["Violet"])
    return b.actors


def veins(d):
    rng = d.rng
    hues = list(HUES)
    for s in (-1, 1):
        # One tall outcrop lights each side court.
        # 양쪽 뜰마다 큰 수정 무더기가 빛을 낸다.
        hue = hues[0 if s > 0 else 2]
        d.place(SHARD, 90, s * 1530, 40, 6.2, z=-40, folder="Outcrops", swap=crystal(hue))
        for i in range(5):
            a = radians(72 * i + 20)
            d.place(CLUSTER, 90 + 230 * cos(a), s * 1530 + 230 * sin(a), 72 * i, 1.8, z=-30, folder="Outcrops", swap=crystal(hues[i % 3]))
        d.light(90, s * 1530, 300, 90, 1300, GLOW[hue])
        for n, (x, y) in enumerate(((760, 470), (-455, 800), (-1330, 505), (1480, 540))):
            d.place(crypt.part("Railing_Stone_01_Post"), x, s * y, 0, stretch=(0.8, 0.8, 0.74), z=-26, folder="Lamps")
            d.place(SHARD, x, s * y, 50 * n, 1.05, z=94, folder="Lamps", swap=crystal(hues[n % 3]))
            d.light(x, s * y, 200, 32, 620, GLOW[hues[n % 3]])
        for i in range(9):
            d.place(boulder(1 + i % 2), 2060 + 60 * (i % 2), s * (690 + 310 * i), rng.randrange(360), height=rng.randint(230, 420), z=-90, folder="Rampart")
            if i % 2:
                d.place(SHARD, 1960, s * (690 + 310 * i), rng.randrange(360), rng.uniform(2.0, 3.6), z=-34, folder="Rampart", swap=crystal(hues[i % 3]))
        for i in range(12):
            d.place(boulder(1 + i % 2), 1840 - 340 * i, s * 3260, rng.randrange(360), height=rng.randint(190, 340), z=-80, folder="Rampart")
            if i % 3 == 0:
                d.place(CLUSTER, 1840 - 340 * i, s * 3110, rng.randrange(360), rng.uniform(1.6, 2.6), z=-32, folder="Rampart", swap=crystal(hues[i % 3]))
        for i, (x, y) in enumerate(((1690, 1080), (1700, 2520), (-1720, 1500), (-1690, 2640), (90, 2480), (-1660, 860))):
            d.place(SHARD if i % 2 else CLUSTER, x, s * y, rng.randrange(360), rng.uniform(2.4, 3.8), z=-34, folder="Outcrops", swap=crystal(hues[i % 3]))
            d.light(x, s * y, 180, 34, 700, GLOW[hues[i % 3]])
    for n, hue in enumerate(hues):
        spots = []
        for i in range(90):
            x, y = rng.randint(-1900, 1900), rng.choice((-1, 1)) * rng.randint(520, 3050)
            if dust(x, y) < 0.3 and not (-1140 < x < -160 or 720 < x < 1660):
                spots.append((x, y, basin(x, y) - 6, rng.randrange(360), rng.randint(20, 62)))
        field = pieces.planted(d, SHARD, spots, "Shards")
        field.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent).set_material(0, crystal(hue)["M_IceShard"])


def quarry(d):
    rng = d.rng
    hues = list(HUES)
    for s in (-1, 1):
        for i in range(30):
            x, y = (rng.randint(2500, 5600), s * rng.randint(520, 4300)) if i < 18 else (rng.randint(-2600, 2400), s * rng.randint(3700, 5400))
            z = basin(x, y)
            d.place(boulder(1 + i % 2), x, y, rng.randrange(360), height=rng.randint(420, 1000), z=z - 220, folder="Cliffs")
            if i % 2 == 0:
                hue = hues[i // 2 % 3]
                d.place(SHARD, x - 260, y - s * 200, rng.randrange(360), rng.uniform(5, 12), z=z - 60, folder="Spires", swap=crystal(hue))
                if i % 6 == 0:
                    d.light(x - 420, y - s * 260, z + 420, 130, 2200, GLOW[hue])
    d.place(SHARD, 4300, 0, 200, 27, z=basin(4300, 0) - 160, folder="Spires", swap=crystal("Violet"))
    d.light(3600, 0, basin(4300, 0) + 1100, 400, 4200, GLOW["Violet"])
    pieces.restyle_horizon(d, TREES, [boulder(1), boulder(2)], ((SHARD, 1500), (boulder(1), 1500)), basin, lambda x, y: (x, y))
    for actor in L.ACTORS.get_all_level_actors():
        if str(actor.get_folder_path()) == "Horizon/District" and isinstance(actor, unreal.StaticMeshActor) and actor.static_mesh_component.static_mesh.get_name() == "SM_IceCrystals":
            actor.static_mesh_component.set_material(0, crystal("Violet")["M_IceShard"])


def compose(d):
    d.t.ground(L.ground_instance("MI_CrystalHorizon", pieces.SURFACES + "Rock_Near_01_BC", (0.46, 0.45, 0.58), 900, 0.9, 0.95), 60000, -220)
    d.place("CrystalQuarry", 0, 0, 0, folder="Ground")
    slab = crypt.part("Floor_Flagstone_01")
    for i in range(-5, 5):
        for j in (-0.5, 0.5):
            d.place(slab, i * 404 + 180, j * 404, 90 * (i * 3 % 4), stretch=(1.012, 1.012, 1), z=-31 - (i * i) % 3, folder="Masonry")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -8, "Inlay")
    veins(d)
    quarry(d)
