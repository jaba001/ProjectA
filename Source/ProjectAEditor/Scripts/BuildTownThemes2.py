import sys
import math
import importlib
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import TownThemeLib as L
importlib.reload(L)
import BuildTownThemes as B
importlib.reload(B)
from TownThemeLib import CROPOUT, DUNGEON, DMV, ICE, BIOMS, FOREST, LOWPOLY
from BuildTownThemes import T, HOUSE, FLAG, FIRE, SMOKE, BEAM, alcove

# Expansion town recipes (TOWNS.csv candidates); same rules as BuildTownThemes.py: run one town at a time, only the Generated folder is rebuilt.
# 확장 마을 레시피(TOWNS.csv 후보)이며 BuildTownThemes.py와 같이 마을 하나씩 실행하고 Generated 폴더만 다시 굽습니다.

# Shared market frame: every town keeps the readable seven-slot ring (slot, x, y, facing, keeper side) checked by ProjectA.Town.ThemeLevels.
# 공용 시장 틀: 모든 마을이 ProjectA.Town.ThemeLevels가 검사하는 7칸 고리(슬롯, x, y, 방향, 상인 쪽)를 유지합니다.
SLOTS = ((0, 1550.0, 0.0, 180.0, 1.0), (3, 1350.0, -1550.0, 165.0, -1.0), (1, 1350.0, 1550.0, 195.0, 1.0), (4, 200.0, -1800.0, 110.0, -1.0),
         (2, -1000.0, -1500.0, 120.0, -1.0), (5, 200.0, 1800.0, -110.0, 1.0), (6, -1000.0, 1500.0, -120.0, 1.0))
WALL_PARENT = "/Game/Fantastic_Dungeon_Pack/materials/MI_MOD_Wall_01_v3"
CLIFF_PARENT = "/Game/Orasot_Bundle/StylizedForestLandscape/Material_Instances/MI_Cliff_Rock"
LEAVES_PARENT = BIOMS + "/Biom_Red/Material_Instances/MI_Leaves_A_4"
STONE_WALL = "/Game/Fantastic_Dungeon_Pack/meshes/modular/wall/pivotMiddle/MOD_Wall_01_M_straight_large"
COLUMN = "/Game/Fantastic_Dungeon_Pack/meshes/modular/column/MOD_Column_01_large"
DOOR = "/Game/Fantastic_Dungeon_Pack/meshes/modular/gateway/MOD_Gateway_Door_01_med_01"
LAMP = DUNGEON + "/light/SM_PROP_lamp_dungeon_01"
LAMP2 = DUNGEON + "/light/SM_PROP_lamp_dungeon_02"
TORCH = DUNGEON + "/light/SM_PROP_torch_standing_dungeon"
WEETOWER = ICE + "/Env_Ice_Rocky/StaticMesh/SM_Env_Ice_Weetower001"
BATTLEMENT = ICE + "/EXO_RockyRuins/StaticMesh/SM_REL_Battlement_00%d"
EXWALL = ICE + "/EXO_RockyRuins/StaticMesh/SM_Ex_Walls_Normal_%dTier"
HORN_SKULL = ICE + "/Env_Ice_DecoDetailAssets/StaticMesh/SM_EX_EnvAssets_Skull5"
SHARDS = [ICE + "/DR_Ice_Mountain/StaticMesh/SM_Ice_Shard_%s" % k for k in ("A", "B", "G")]
CRYSTALS = [ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Crystals", ICE + "/Env_Ice_Ground/StaticMesh/SM_IceCrystals"]
ORB = ICE + "/EX_Env_Ice_Artifacts/StaticMesh/SM_Exo_OrbLight%d"
LOG_SPIKES = ICE + "/EX_Env_Ice_1/StaticMesh/SM_Log_Spikes_%d"
MISC = "/Game/InfinityBladeIceLands/Environments/Misc/Exo_Deco01/StaticMesh/"
HERO_TREE = BIOMS + "/Biom_Desert/StaticMeshes/SM_Hero_Tree_1_with_Roots"
RED_TREES = [BIOMS + "/Biom_Red/StaticMeshes/SM_Tree_%d" % i for i in (1, 2, 3, 4)]
DEAD_TREES = [LOWPOLY + "/SM_Env_death_tree_%d" % i for i in (1, 2, 3, 4, 5)]
ICE_FLAGS = [ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Flag1"] + [ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_flag%d" % i for i in (2, 3, 4, 5, 6)]
KOBO = "/Game/Kobo_Nature/Meshes"
KOBO_CRYSTAL = KOBO + "/SM-Crystal-01"
KOBO_PALMS = [KOBO + "/SM-Palm/SM-Palm-0%d" % i for i in (1, 2, 3, 4, 5)]
KOBO_ROCKS = [KOBO + "/SM-Rocks/SM-Rock-%02d" % i for i in (1, 3, 5, 7, 9, 11)]
KOBO_PLANTS = [KOBO + "/SM-Plants/SM-Plants-%02d" % i for i in (1, 2, 3, 4, 5, 6)]
ICE_BUILD = ICE + "/Env_Ice_Buildings/StaticMesh/SM_"
RUINS = ICE + "/EXO_RockyRuins/StaticMesh/SM_"
TARP = MISC + "SM_ClothTarps_01"
CARTS = [DUNGEON + "/carts/SM_PROP_cart_dungeon_01", DUNGEON + "/carts/SM_PROP_cart_dungeon_02", DUNGEON + "/carts/SM_PROP_cart_barrel_dungeon"]
OVERVIEW = ((-4900.0, 0.0, 4300.0), (750.0, 0.0, 0.0))


def pond_instance(name, color, glow):
    # Still water as a glossy ground tint; the Kobo water material shows its tiling grid on these flat patches.
    # 잔잔한 물을 광택 지면 틴트로 표현하며 Kobo 물 머티리얼은 평면 패치에서 타일 격자가 보입니다.
    return L.ground_instance(name, T["sand"], color, tiling=900.0, macro=0.45, roughness=0.04, emissive=glow, flow=(8.0, 3.0), macro_tiling=1600.0)


def wall_tint(name, color):
    return L.tint_instance(name, WALL_PARENT, {"Base Color Tint": tuple(color) + (1.0,)})


def cliff_tint(name, color, moss):
    return L.tint_instance(name, CLIFF_PARENT, {"Tint Color": tuple(color) + (1.0,), "GrassColor": tuple(moss) + (1.0,), "GrassPaintNoiseColor": tuple(moss) + (1.0,)})


def leaves_tint(name, base, gradient):
    return L.tint_instance(name, LEAVES_PARENT, {"BaseColor": tuple(base) + (1.0,), "GradientColor": tuple(gradient) + (1.0,), "Texture Color": tuple(gradient) + (1.0,)})


def ring_points(center, radius, count, start=0.0, end=360.0, seed=1, jitter=0.12, skip=None):
    # Points on an arc; skip=(angle, half_width) leaves a gap, used to keep the exit side open.
    # 호 위의 점이며 skip=(각도, 반폭)은 출구 쪽을 비워 둡니다.
    points = []
    for index in range(count):
        angle = start + (end - start) * (index + 0.5) / count
        if skip and abs(((angle - skip[0] + 180.0) % 360.0) - 180.0) < skip[1]:
            continue
        hashed = ((index + 1) * 2654435761 + seed * 97) & 0xFFFF
        r = radius * (1.0 + jitter * ((hashed % 1000) / 999.0 - 0.5) * 2.0)
        points.append((center[0] + math.cos(math.radians(angle)) * r, center[1] + math.sin(math.radians(angle)) * r))
    return points


def grove(town, paths, points, heights, folder, seed=1, swap=None, material=None, z=0.0, roll=0.0):
    # Height-scaled scatter (trees, spires, crystals) with optional slot swap.
    # 높이 기준 흩뿌리기(나무·첨탑·수정)이며 슬롯 교체를 지원합니다.
    placed = []
    for index, (x, y) in enumerate(points):
        hashed = (index * 73856093 + seed * 19349663) & 0xFFFF
        height = heights[0] + (heights[1] - heights[0]) * ((hashed % 997) / 996.0)
        placed.append(town.mesh(paths[hashed % len(paths)], x, y, yaw=(hashed % 3600) / 10.0, height=height, z=z, folder=folder, swap=swap, material=material, roll=roll * ((hashed % 3) - 1)))
    return placed


def build_shop(town, slot, x, y, facing, keeper, side, parts=(), base=(), banner=None, banner_height=330.0, lamp=None, lamp_color=(255, 190, 120), lamp_height=230.0,
               glow=None, fire=False, max_height=520.0, counter_size=260.0, cloth=L.DUNGEON + "/fabrics/SM_PROP_rug_table_01", counter=L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01"):
    # parts: (path, depth behind the counter, lateral, mesh options); yaw in options is added to the facing.
    # parts: (경로, 계산대 뒤 거리, 옆 거리, 메시 옵션)이며 옵션의 yaw는 facing에 더합니다.
    folder = "Shops/Slot%d" % slot
    actors = list(base)
    for path, depth, lateral, options in parts:
        options = dict(options)
        px, py = town.offset(x, y, facing, -depth, lateral)
        yaw = facing + options.pop("yaw", 0.0)
        options.setdefault("center", True)
        actors.append(town.mesh(path, px, py, yaw=yaw, folder=folder, **options))
    if lamp:
        lx, ly = town.offset(x, y, facing, 40.0, -side * (counter_size * 0.5 + 160.0))
        # The side lamp stays out of the click volume so neighbouring shops keep their own screen space.
        # 옆 등불은 클릭 범위에서 빼 이웃 상점의 화면 영역을 침범하지 않게 합니다.
        post = town.mesh(lamp, lx, ly, height=lamp_height, folder=folder)
        town.light(lx, ly, lamp_height + 20.0, lamp_color, intensity=22.0, radius=900.0)
        if fire:
            town.fx(FIRE, lx, ly, z=town.top(post) - 15.0, scale=0.6)
    if glow:
        gx, gy = town.offset(x, y, facing, -420.0, 0.0)
        town.light(gx, gy, 650.0, glow, intensity=35.0, radius=1300.0)
    actors += town.stall(slot, x, y, facing, banner=banner, banner_height=banner_height, counter_size=counter_size, cloth=cloth, counter=counter)
    return town.shop(slot, actors, facing, keeper, keeper_offset=150.0, keeper_side=side * 220.0, max_height=max_height)


def market(town, build, keepers):
    for (slot, x, y, facing, side), keeper in zip(SLOTS, keepers):
        build(slot, x, y, facing, keeper, side)


def gate_exit(town, post, post_height=620.0, post_material=None, lintel=BEAM, lintel_material=None, flag=FLAG % 3, light=None, torch=None, x=-1500.0, width=960.0, post_options=None, lintel_z=None):
    # Two posts, a lintel and a banner over the road out; the click box covers the opening.
    # 기둥 둘·상인방·깃발로 된 출구 문이며 클릭 범위가 통로를 덮습니다.
    actors = []
    for side in (-1, 1):
        options = dict(post_options or {})
        # A pitched post is sized along its length, since height would scale its thin axis.
        # 눕혀 세운 기둥은 높이가 얇은 축을 키우므로 길이 기준으로 맞춥니다.
        options.setdefault("size" if abs(options.get("pitch", 0.0)) > 45.0 else "height", post_height)
        actors.append(town.mesh(post, x, 250.0 + side * width * 0.5, folder="Exit", material=post_material, center=True, **options))
    top = lintel_z if lintel_z is not None else min(town.top(actor) for actor in actors) - 30.0
    if lintel:
        actors.append(town.mesh(lintel, x, 250.0, yaw=90.0, size=width + 240.0, z=top, folder="Exit", ground=False, material=lintel_material))
    if flag:
        actors.append(town.mesh(flag, x + 30.0, 250.0, yaw=90.0, height=min(380.0, top * 0.6), z=top * 0.3, folder="Exit"))
    for side in (-1, 1):
        if torch:
            actors.append(town.mesh(torch, x + 250.0, 250.0 + side * (width * 0.5 - 80.0), height=250.0, folder="Exit"))
        if light:
            town.light(x + 250.0, 250.0 + side * (width * 0.5 - 80.0), 280.0, light, intensity=20.0, radius=850.0)
    town.exit(x, 250.0, 180.0, (380.0, width * 0.5 + 100.0, 300.0), actors)
    return actors


def close(town, key, quest_keeper):
    town.quest(-450.0, -400.0, 200.0, keeper=quest_keeper)
    town.overview(OVERVIEW[0], OVERVIEW[1], fov=55.0)
    town.finish()
    L.theme_asset(key, town.tag, town.level)
    return town.report


def base_grounds(town, key, ground, plaza, road=None, road_yaw=0.0):
    town.ground(ground, size=36000.0)
    town.patch(plaza, 150.0, 0.0, 1100.0, label=key + "_Plaza")
    if road:
        town.strip(road, -2600.0, 250.0, 2600.0, 440.0, yaw=road_yaw, label=key + "_ExitRoad")


# ---------------------------------------------------------------- recipes

def sky_island():
    key = "SkyIsland"
    town = L.Town(key, "Town.Theme.SkyIsland", "Town_SkyIsland").open()
    # Bright high-altitude noon above a sea of clouds; everything is airy blue and white.
    # 구름바다 위 높은 하늘의 밝은 한낮이며 전체가 푸르고 하얀 공기감입니다.
    town.lighting(-48.0, 130.0, 6.5, (255, 248, 235), sky_intensity=1.8, sky_lower=(0.3, 0.35, 0.45), fog_density=0.006, fog_color=(0.75, 0.85, 1.0),
                  fog_falloff=0.05, fog_start=8000.0, exposure=2.2, saturation=1.1, temperature=6800.0, bloom=0.9, vignette=0.25)
    clouds = L.ground_instance("MI_Ground_CloudSea", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (1.1, 1.14, 1.22), tiling=2600.0, macro=0.8, emissive=(0.35, 0.38, 0.45), flow=(25.0, 6.0))
    meadow = L.ground_instance("MI_Ground_SkyMeadow", T["grass"], (0.82, 1.0, 0.55), tiling=450.0, macro=0.75)
    stone = L.ground_instance("MI_Ground_SkyStone", T["flagstone"], (1.05, 1.0, 0.92), tiling=260.0, macro=0.85)
    fall = L.ground_instance("MI_Ground_SkyFall", T["sand"], (0.6, 0.8, 1.0), tiling=500.0, macro=0.4, roughness=0.1, emissive=(0.4, 0.6, 0.8), flow=(0.0, -60.0), macro_tiling=900.0)
    rock = cliff_tint("MI_Sky_Rock", (0.72, 0.66, 0.6), (0.45, 0.62, 0.3))
    town.ground(clouds, size=60000.0, z=-1200.0)
    # The island: a rock slab with a meadow top, its rim broken up by half-sunk boulders.
    # 섬: 풀밭을 덮은 바위 판이며 가장자리는 반쯤 묻힌 바위로 끊어 줍니다.
    town.mesh("/Engine/BasicShapes/Cylinder", 500.0, 0.0, stretch=(70.0, 70.0, 6.0), z=-600.0, folder="Ground", ground=False, material=rock, label=key + "_IslandRock")
    town.patch(meadow, 500.0, 0.0, 3480.0, z=1.0, label=key + "_Meadow")
    town.patch(stone, 150.0, 0.0, 1100.0, z=2.0, label=key + "_Plaza")
    town.strip(stone, -2200.0, 250.0, 1600.0, 420.0, z=2.0, label=key + "_ExitRoad")
    boulders = [FOREST + "/SM_Big_Rock_1", FOREST + "/SM_Big_Rock_2", FOREST + "/SM_Big_Rock_3"]
    town.scatter(boulders, [p for p in ring_points((500.0, 0.0), 3550.0, 34, seed=3, jitter=0.03, skip=(180.0, 40.0)) if p[0] < 2600.0], (600.0, 850.0), "IslandRim", material=rock, seed=5, z=-560.0)
    # Floating islets around the town, each with a little meadow and a tree; the largest carries the sky castle and pours a waterfall.
    # 마을 둘레의 떠 있는 작은 섬들이며 저마다 풀밭과 나무를 얹고, 가장 큰 섬은 하늘 성을 이고 폭포를 쏟습니다.
    for index, (x, y, z, size) in enumerate(((3600.0, -3000.0, 700.0, 1400.0), (4100.0, 3000.0, 1000.0, 1600.0), (2000.0, 4200.0, 400.0, 1000.0), (1200.0, -4400.0, 300.0, 900.0), (5100.0, 0.0, -300.0, 2600.0))):
        islet = town.mesh(FOREST + "/SM_Big_Rock_2", x, y, yaw=index * 77.0, pitch=180.0, size=size, z=z, folder="Islets", ground=False, material=rock)
        top = town.top(islet)
        town.patch(meadow, x, y, size * 0.38, z=top - 40.0)
        if index < 4:
            town.mesh(FOREST + ("/SM_Poplar_Tree" if index % 2 else "/SM_Oak_Tree"), x, y, height=size * 0.55, z=top - 45.0, folder="Islets")
        else:
            town.mesh(L.CROPOUT + "/Building/SM_TownHall", x, y, yaw=180.0, height=1700.0, z=top - 45.0, folder="Landmark", label=key + "_SkyCastle")
            town.mesh("/Engine/BasicShapes/Cube", x + 200.0, y + size * 0.42, stretch=(4.0, 0.3, (top + 1200.0) / 100.0), z=-1200.0, folder="Landmark", ground=False, material=fall, label=key + "_Waterfall")
            town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara", x + 200.0, y + size * 0.42, z=-700.0, scale=4.0)
    for index, (x, y, z) in enumerate(((3200.0, -800.0, 1500.0), (-600.0, 3000.0, 1300.0), (4800.0, 900.0, 2400.0))):
        town.creature("eagle", x, y, 90.0 + index * 100.0, scale=2.5, z=z, start=index * 0.4)
    town.scatter([FOREST + "/SM_Flower", FOREST + "/SM_Red_Flower", FOREST + "/SM_Pink_Flower", FOREST + "/SM_Bush"], ring_points((500.0, 0.0), 2800.0, 30, seed=7, skip=(180.0, 12.0)), (120.0, 200.0), "Plants", seed=9)
    town.scatter([FOREST + "/SM_Poplar_Tree", FOREST + "/SM_Poplar_Tree_2"], [(2600.0, -2700.0), (2700.0, 2600.0), (-1900.0, -2400.0), (-1900.0, 2500.0)], (420.0, 520.0), "Trees", seed=11)

    house = lambda size, yaw=0.0: [(HOUSE, 440.0, 0.0, {"size": size, "yaw": yaw})]
    sizes = {0: 720.0, 3: 600.0, 1: 600.0, 4: 560.0, 2: 540.0, 5: 560.0, 6: 540.0}
    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, house(sizes[slot]), banner=FLAG % (4 + slot % 6)),
           ["knight", "adventure1_1", "adventure2_1", "adventure3_1", "adventure4_1", "adventure5_1", "viking"])
    gate_exit(town, BEAM, post_height=600.0, post_options={"pitch": 90.0}, flag=FLAG % 3)
    town.mesh(DUNGEON + "/construct/SM_PROP_woodbridge_dungeon_01", -3300.0, 250.0, size=1300.0, z=-40.0, folder="Exit", ground=False, center=True)
    return close(town, key, "adventure2_3")


def bamboo():
    key = "Bamboo"
    town = L.Town(key, "Town.Theme.Bamboo", "Town_Bamboo").open()
    # Misty green morning inside a bamboo grove, soft diffuse light.
    # 대나무 숲 속 안개 낀 초록 아침이며 부드러운 확산광입니다.
    town.lighting(-32.0, 110.0, 4.2, (255, 245, 220), sky_intensity=1.6, sky_lower=(0.08, 0.12, 0.08), fog_density=0.03, fog_color=(0.68, 0.8, 0.7),
                  fog_falloff=0.2, fog_start=2200.0, exposure=2.8, saturation=1.08, temperature=6300.0, gain=(0.98, 1.03, 0.97), bloom=1.0, vignette=0.4)
    moss = L.ground_instance("MI_Ground_BambooMoss", BIOMS + "/Biom_Bamboo/Textures/T_Grass_bamboo", (0.8, 1.0, 0.65), tiling=450.0, macro=0.7)
    slate = L.ground_instance("MI_Ground_BambooSlate", T["flagstone"], (0.78, 0.84, 0.78), tiling=240.0, macro=0.8)
    pebble = L.ground_instance("MI_Ground_BambooPebble", T["gravel"], (0.85, 0.85, 0.78), tiling=300.0, macro=0.8)
    base_grounds(town, key, moss, slate, pebble)
    stalks = [BIOMS + "/Biom_Bamboo/StaticMeshes/SM_Bamboo", BIOMS + "/Biom_Bamboo/StaticMeshes/SM_Bamboo_2"]
    for index, radius in enumerate((3300.0, 4300.0, 5400.0, 6600.0)):
        grove(town, stalks, ring_points((600.0, 0.0), radius, 34 + index * 8, start=-150.0, end=150.0, seed=13 + index, jitter=0.1), (1500.0 + index * 300.0, 2300.0 + index * 300.0), "Bamboo", seed=17 + index)
    town.scatter([FOREST + "/SM_Fern", FOREST + "/SM_Fern_2", FOREST + "/SM_Bush"], ring_points((600.0, 0.0), 3250.0, 40, start=-150.0, end=150.0, seed=19), (160.0, 240.0), "Plants", seed=23)
    # Landmark: a mossy cliff with a waterfall into a lotus pond and a round stone pagoda beside it.
    # 랜드마크: 이끼 낀 절벽의 폭포가 연못으로 떨어지고 그 곁에 둥근 석탑이 섭니다.
    cliff = cliff_tint("MI_Bamboo_Cliff", (0.55, 0.6, 0.52), (0.35, 0.55, 0.25))
    fall = L.ground_instance("MI_Ground_BambooFall", T["sand"], (0.55, 0.75, 0.8), tiling=400.0, macro=0.4, roughness=0.1, emissive=(0.25, 0.4, 0.45), flow=(0.0, -50.0), macro_tiling=900.0)
    town.mesh(FOREST + "/SM_Rock_Cliff", 4300.0, 300.0, yaw=0.0, height=2300.0, center=True, folder="Landmark", material=cliff)
    town.mesh("/Engine/BasicShapes/Cube", 3700.0, 300.0, stretch=(0.3, 3.0, 19.0), folder="Landmark", material=fall, label=key + "_Waterfall")
    town.patch(pond_instance("MI_Ground_BambooPond", (0.22, 0.42, 0.38), (0.03, 0.08, 0.07)), 3200.0, 200.0, 900.0, z=3.0, label=key + "_Pond")
    town.scatter([FOREST + "/SM_Rock", FOREST + "/SM_Rock_2", FOREST + "/SM_Rock_4"], ring_points((3200.0, 200.0), 950.0, 16, seed=29), (160.0, 260.0), "Pond", material=cliff, seed=31)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara", 3600.0, 300.0, z=0.0, scale=3.0)
    town.mesh(WEETOWER, 3000.0, -1700.0, yaw=30.0, height=1500.0, folder="Landmark", label=key + "_Pagoda")
    town.mesh(WEETOWER, 3300.0, 1900.0, yaw=200.0, height=1100.0, folder="Landmark")
    # Market: bamboo-fenced stalls framed by bamboo posts, each with a paper lamp.
    # 시장: 대나무 기둥과 울타리로 두른 가판이며 저마다 등불이 걸립니다.
    fence = BIOMS + "/Biom_Bamboo/StaticMeshes/SM_Bamboo_fence"

    def stall_parts(slot):
        return [(fence, 300.0, -180.0, {"size": 380.0, "yaw": 90.0}), (fence, 300.0, 180.0, {"size": 380.0, "yaw": 90.0}),
                (stalks[slot % 2], 120.0, -260.0, {"height": 620.0}), (stalks[(slot + 1) % 2], 120.0, 260.0, {"height": 650.0}),
                (BEAM, 120.0, 0.0, {"size": 620.0, "yaw": 90.0, "z": 560.0, "ground": False})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, stall_parts(slot), banner=FLAG % (4 + slot % 6), lamp=LAMP2, lamp_color=(255, 200, 140)),
           ["warrior", "hooded", "adventure1_2", "adventure2_2", "adventure3_2", "adventure4_2", "adventure5_2"])
    gate_exit(town, stalks[0], post_height=760.0, flag=FLAG % 2, torch=LAMP2, light=(255, 200, 140))
    return close(town, key, "adventure2_3")


def glacier():
    key = "Glacier"
    town = L.Town(key, "Town.Theme.Glacier", "Town_Glacier").open()
    # Polar night: cold moonlight, glowing blue ice, dark sky.
    # 극야: 차가운 달빛과 빛나는 푸른 얼음, 어두운 하늘입니다.
    town.lighting(-24.0, 60.0, 1.8, (170, 200, 255), sky_intensity=1.2, sky_lower=(0.04, 0.08, 0.14), fog_density=0.02, fog_color=(0.25, 0.45, 0.6),
                  fog_falloff=0.2, fog_start=3000.0, exposure=3.6, saturation=1.15, temperature=9000.0, gain=(0.92, 1.0, 1.1), bloom=1.4, vignette=0.5,
                  clouds=False, rayleigh=(0.04, 0.1, 0.18))
    ice = L.ground_instance("MI_Ground_GlacierIce", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (0.72, 0.88, 1.08), tiling=1100.0, macro=0.75, roughness=0.25, emissive=(0.02, 0.06, 0.1))
    lake = L.ground_instance("MI_Ground_FrozenLake", T["sand"], (0.35, 0.62, 0.82), tiling=900.0, macro=0.5, roughness=0.05, emissive=(0.04, 0.16, 0.26), macro_tiling=1600.0)
    crystal = L.ground_instance("MI_Glacier_Crystal", T["sand"], (0.4, 0.75, 1.0), tiling=300.0, macro=0.5, roughness=0.05, emissive=(0.3, 1.0, 1.6), macro_tiling=600.0)
    base_grounds(town, key, ice, lake, lake)
    # Landmark: a cluster of giant glowing ice spires behind the market.
    # 랜드마크: 시장 뒤 빛나는 거대한 얼음 첨탑 무리입니다.
    for path, x, y, height in ((SHARDS[0], 3900.0, -300.0, 3400.0), (SHARDS[1], 4400.0, 900.0, 2500.0), (SHARDS[2], 3500.0, -1500.0, 2100.0), (SHARDS[0], 4900.0, -1300.0, 2700.0)):
        town.mesh(path, x, y, yaw=x * 0.1, height=height, folder="Landmark", material=crystal, label=key + "_IceSpire" if height > 3000 else None)
        town.light(x - 400.0, y, height * 0.5, (120, 220, 255), intensity=60.0, radius=2200.0)
    grove(town, CRYSTALS, ring_points((300.0, 0.0), 2700.0, 10, start=-150.0, end=150.0, seed=37), (180.0, 320.0), "Crystals", seed=41, material=crystal)
    cliffs = [ICE + "/Env_Ice_Cliffs/StaticMesh/SM_Env_Ice_Cliffs_CliffWall_0%s" % k for k in ("1a", "2a", "3a")]
    town.ring(cliffs, 7600.0, 18, (2000.0, 2600.0), "Backdrop", seed=43, start=-120.0, end=120.0)
    grove(town, SHARDS, ring_points((300.0, 0.0), 5400.0, 8, start=-110.0, end=110.0, seed=47), (1200.0, 2000.0), "Backdrop", seed=53, material=crystal)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_particles_dungeon_01_Niagara", 300.0, 0.0, z=300.0, scale=4.0)
    # Market: ice-block alcoves of glacier walls with an orb lamp each.
    # 시장: 빙벽 조각으로 세운 얼음 벽감이며 저마다 구슬 등불이 있습니다.
    wall = ICE + "/Env_Ice_Deco/StaticMesh/SM_IceWall_Half_01"
    chunks = [ICE + "/Ice_Fortress/StaticMesh/SM_Ice_Chunk_%d" % i for i in (1, 2, 3, 4, 5)]

    def ice_parts(slot):
        return [(SHARDS[slot % 2], 400.0, 0.0, {"height": 560.0, "yaw": slot * 50.0, "material": crystal}), (chunks[slot % 5], 220.0, -250.0, {"height": 240.0, "material": crystal}),
                (chunks[(slot + 2) % 5], 220.0, 250.0, {"height": 220.0, "material": crystal})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, ice_parts(slot), banner=ICE_FLAGS[slot % 6],
                                                                                     lamp=ORB % (1 + slot % 4), lamp_color=(140, 220, 255), glow=(90, 200, 255)),
           ["viking", "barbarian", "dwarf", "knight", "adventure4_1", "adventure2_1", "warrior"])
    gate_exit(town, ICE + "/Ice_Fortress/StaticMesh/SM_Ice_Fort_Pillar_1", post_height=640.0, post_material=crystal, flag=ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_flag3", light=(140, 220, 255))
    return close(town, key, "hooded")


def cherry_blossom():
    key = "CherryBlossom"
    town = L.Town(key, "Town.Theme.CherryBlossom", "Town_CherryBlossom").open()
    # Soft spring afternoon under pink blossoms.
    # 분홍 꽃 아래의 부드러운 봄 오후입니다.
    town.lighting(-36.0, 140.0, 5.0, (255, 236, 232), sky_intensity=1.7, sky_lower=(0.14, 0.1, 0.12), fog_density=0.012, fog_color=(1.0, 0.82, 0.9),
                  fog_falloff=0.12, fog_start=5000.0, exposure=2.6, saturation=1.1, temperature=6200.0, gain=(1.04, 0.98, 1.0), bloom=1.0, vignette=0.3)
    grass = L.ground_instance("MI_Ground_SpringGrass", T["grass"], (0.85, 1.05, 0.65), tiling=450.0, macro=0.75)
    stone = L.ground_instance("MI_Ground_SpringStone2", T["flagstone"], (1.02, 0.96, 0.95), tiling=250.0, macro=0.85)
    petals = L.ground_instance("MI_Ground_CherryPetals", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (1.2, 0.72, 0.85), tiling=500.0, macro=0.8)
    base_grounds(town, key, grass, stone, stone)
    pink = leaves_tint("MI_Cherry_Leaves", (1.0, 0.55, 0.72), (1.0, 0.8, 0.88))
    swap = {"Leaves": pink, "leaves": pink}
    # Landmark: the great cherry tree on a petal carpet beside a koi pond.
    # 랜드마크: 꽃잎 융단 위 거대한 벚나무와 그 곁의 잉어 연못입니다.
    town.patch(petals, 3900.0, -300.0, 1900.0, z=0.8)
    town.mesh(HERO_TREE, 3900.0, -300.0, yaw=200.0, height=3400.0, folder="Landmark", swap=swap, label=key + "_GreatTree")
    town.patch(pond_instance("MI_Ground_KoiPond", (0.25, 0.5, 0.6), (0.03, 0.08, 0.1)), 3000.0, 1500.0, 800.0, z=3.0, label=key + "_KoiPond")
    town.scatter([FOREST + "/SM_Rock", FOREST + "/SM_Rock_2"], ring_points((3000.0, 1500.0), 840.0, 14, seed=59), (140.0, 220.0), "Pond", seed=61)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_particles_dungeon_02_Niagara", 3900.0, -300.0, z=1500.0, scale=5.0)
    for index, (x, y) in enumerate(ring_points((600.0, 0.0), 3300.0, 16, start=-150.0, end=150.0, seed=67)):
        town.patch(petals, x, y, 420.0, z=0.7)
    grove(town, RED_TREES, ring_points((600.0, 0.0), 3300.0, 16, start=-150.0, end=150.0, seed=67), (900.0, 1300.0), "Trees", seed=71, swap=swap)
    grove(town, RED_TREES, ring_points((600.0, 0.0), 5600.0, 26, start=-130.0, end=130.0, seed=73), (1200.0, 1700.0), "Trees", seed=79, swap=swap)
    # Market: round stone tea-houses with conical roofs and paper lamps.
    # 시장: 원뿔 지붕의 둥근 석조 찻집과 등불입니다.
    sizes = {0: 1000.0, 3: 860.0, 1: 860.0, 4: 800.0, 2: 760.0, 5: 800.0, 6: 760.0}
    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, [(WEETOWER, 430.0, 0.0, {"height": sizes[slot], "yaw": slot * 40.0})],
                                                                                     banner=FLAG % (4 + slot % 6), lamp=LAMP2, lamp_color=(255, 180, 190)),
           ["adventure1_1", "adventure2_2", "adventure3_1", "adventure4_2", "adventure5_1", "adventure1_2", "adventure2_1"])
    gate_exit(town, BEAM, post_height=640.0, post_options={"pitch": 90.0}, flag=FLAG % 6, torch=LAMP2, light=(255, 180, 190))
    return close(town, key, "adventure3_2")


def salt_lake():
    key = "SaltLake"
    town = L.Town(key, "Town.Theme.SaltLake", "Town_SaltLake").open()
    # Pink-lilac dusk over a blinding white salt flat with mirror pools.
    # 눈부신 흰 소금 평원과 거울 웅덩이 위의 분홍 라일락 황혼입니다.
    town.lighting(-12.0, 200.0, 3.6, (255, 175, 190), sky_intensity=1.6, sky_lower=(0.2, 0.12, 0.2), fog_density=0.012, fog_color=(0.85, 0.62, 0.78),
                  fog_falloff=0.1, fog_start=4500.0, exposure=2.8, saturation=1.1, temperature=6800.0, gain=(1.04, 0.96, 1.04), bloom=1.1, vignette=0.35)
    salt = L.ground_instance("MI_Ground_SaltFlat", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (1.12, 1.08, 1.06), tiling=600.0, macro=0.85, roughness=0.5)
    crust = L.ground_instance("MI_Ground_SaltCrust2", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (1.0, 0.95, 0.95), tiling=260.0, macro=0.6, roughness=0.6)
    crystal = L.ground_instance("MI_Salt_Crystal", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (1.1, 0.95, 1.0), tiling=200.0, macro=0.7, roughness=0.2, emissive=(0.18, 0.12, 0.16))
    wall = wall_tint("MI_Salt_Wall3", (4.4, 4.2, 4.1))
    mirror = L.ground_instance("MI_Ground_SaltMirror3", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (0.62, 0.78, 0.95), tiling=2400.0, macro=0.2, roughness=0.02, emissive=(0.22, 0.3, 0.42))
    base_grounds(town, key, salt, crust, crust)
    # Landmark: a towering salt crystal rising from a still mirror lake.
    # 랜드마크: 잔잔한 거울 호수에서 솟은 거대한 소금 결정입니다.
    town.patch(mirror, 3500.0, 0.0, 1700.0, z=2.0, label=key + "_MirrorLake")
    town.mesh(SHARDS[0], 3700.0, -200.0, yaw=40.0, height=2400.0, folder="Landmark", material=crystal, label=key + "_SaltSpire")
    town.mesh(SHARDS[1], 4000.0, 600.0, yaw=100.0, height=1500.0, folder="Landmark", material=crystal)
    for x, y, r in ((-200.0, -3400.0, 900.0), (1600.0, 3300.0, 1100.0), (-2600.0, 2600.0, 700.0), (6000.0, -2600.0, 1200.0)):
        town.patch(mirror, x, y, r, z=2.0)
    grove(town, CRYSTALS + SHARDS[:1], ring_points((300.0, 0.0), 2700.0, 24, start=-150.0, end=150.0, seed=127), (180.0, 420.0), "Crystals", seed=131, material=crystal)
    grove(town, SHARDS, ring_points((300.0, 0.0), 6200.0, 20, start=-120.0, end=120.0, seed=137), (700.0, 1500.0), "Backdrop", seed=139, material=crystal)
    town.scatter([DUNGEON + "/environment/SM_PROP_dirtpile_dungeon_0%d" % i for i in (1, 2, 3)], ring_points((300.0, 0.0), 2300.0, 14, start=-140.0, end=140.0, seed=149), (220.0, 360.0), "Piles", material=crystal, seed=151)
    # Market: white salt-brick alcoves with carts of salt blocks.
    # 시장: 흰 소금 벽돌 벽감과 소금 덩어리 수레입니다.
    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, base=alcove(town, slot, x, y, facing, STONE_WALL, wall, width=2, scale=0.65),
                                                                                     banner=FLAG % (4 + slot % 6), lamp=LAMP2, lamp_color=(255, 190, 200)),
           ["adventure1_1", "adventure2_1", "adventure3_2", "barbarian", "adventure4_1", "adventure5_2", "hooded"])
    gate_exit(town, COLUMN, post_height=640.0, post_material=wall, flag=FLAG % 9, light=(255, 190, 200))
    town.mesh(DUNGEON + "/carts/SM_PROP_cart_dungeon_02", -2300.0, 900.0, yaw=20.0, size=360.0, folder="Exit")
    return close(town, key, "adventure2_3")


def orc_tribe():
    key = "OrcTribe"
    town = L.Town(key, "Town.Theme.OrcTribe", "Town_OrcTribe").open()
    # Blood-red sunset over a war camp, smoke and bonfire light.
    # 전쟁 야영지 위 핏빛 노을과 연기, 모닥불 빛입니다.
    town.lighting(-14.0, 200.0, 3.8, (255, 115, 70), sky_intensity=1.1, sky_lower=(0.14, 0.05, 0.03), fog_density=0.022, fog_color=(0.55, 0.2, 0.1),
                  fog_falloff=0.2, fog_start=3000.0, exposure=3.9, saturation=1.05, temperature=5400.0, gain=(1.04, 0.96, 0.9), bloom=1.1, vignette=0.5, clouds=False)
    dirt = L.ground_instance("MI_Ground_WarDirt", T["dirt"], (0.78, 0.5, 0.34), tiling=360.0, macro=0.7)
    trodden = L.ground_instance("MI_Ground_WarTrodden", T["gravel"], (0.68, 0.48, 0.38), tiling=300.0, macro=0.75)
    base_grounds(town, key, dirt, trodden, trodden)
    spikes = [LOG_SPIKES % i for i in (1, 2, 3, 4, 5)]
    # Palisade of sharpened logs around the camp, open toward the exit.
    # 뾰족한 통나무 울타리가 야영지를 두르고 출구 쪽만 열려 있습니다.
    for x, y in ring_points((400.0, 0.0), 3300.0, 40, seed=157, jitter=0.02, skip=(180.0, 14.0)):
        town.mesh(spikes[int(abs(x + y)) % 5], x, y, yaw=math.degrees(math.atan2(y, x - 400.0)) + 90.0, size=520.0, folder="Palisade")
    # Landmark: the great bonfire ringed by skull totems.
    # 랜드마크: 해골 토템이 두른 거대한 모닥불입니다.
    town.mesh(DUNGEON + "/light/SM_PROP_campfire_dungeon_01", 3300.0, 0.0, size=900.0, folder="Landmark", label=key + "_Bonfire")
    town.fx(FIRE, 3300.0, 0.0, z=40.0, scale=5.0)
    town.fx(SMOKE, 3300.0, 0.0, z=400.0, scale=4.0)
    town.light(3200.0, 0.0, 600.0, (255, 130, 50), intensity=140.0, radius=4000.0)
    for angle in range(0, 360, 60):
        tx, ty = 3300.0 + math.cos(math.radians(angle)) * 900.0, math.sin(math.radians(angle)) * 900.0
        pole = town.mesh(BEAM, tx, ty, pitch=90.0, size=1300.0, folder="Landmark")
        town.mesh(HORN_SKULL, tx, ty, yaw=angle + 180.0, size=360.0, z=town.top(pole) - 80.0, folder="Landmark", ground=False)
        town.mesh(FLAG % (1 + angle // 60 % 3), tx + 40.0, ty, yaw=angle, height=500.0, z=600.0, folder="Landmark", ground=False)
    town.scatter([DUNGEON + "/environment/SM_PROP_skeleton_bonepile_dungeon_01", DUNGEON + "/environment/SM_PROP_skeleton_bone_pile_dungeon", HORN_SKULL], ring_points((400.0, 0.0), 2600.0, 18, start=-150.0, end=150.0, seed=163), (150.0, 260.0), "Bones", seed=167)
    grove(town, DEAD_TREES, ring_points((400.0, 0.0), 5600.0, 20, start=-130.0, end=130.0, seed=173), (900.0, 1500.0), "Trees", seed=179)
    town.ring([FOREST + "/SM_Rock_Cliff", FOREST + "/SM_Rock_Cliff_3"], 7800.0, 16, (1600.0, 2400.0), "Backdrop", material=cliff_tint("MI_War_Cliff", (0.5, 0.36, 0.3), (0.35, 0.25, 0.18)), seed=181, start=-110.0, end=110.0)
    # Market: log-pile lean-tos with a skull post and a brazier each.
    # 시장: 통나무 더미 움막에 해골 기둥과 화로가 하나씩 있습니다.

    def camp_parts(slot):
        return [(DUNGEON + "/light/SM_PROP_logpile_dungeon", 360.0, 0.0, {"size": 620.0, "yaw": 90.0}), (spikes[slot % 5], 300.0, -330.0, {"size": 400.0}),
                (spikes[(slot + 2) % 5], 300.0, 330.0, {"size": 400.0}), (HORN_SKULL, 120.0, 300.0 * (1 if slot % 2 else -1), {"size": 220.0})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, camp_parts(slot), banner=FLAG % (1 + slot % 3), lamp=DUNGEON + "/light/SM_PROP_brazier_dungeon_01",
                                                                                     lamp_height=180.0, lamp_color=(255, 140, 60), fire=True),
           ["orc", "troll", "barbarian", "orc", "hooded", "troll", "barbarian"])
    gate_exit(town, spikes[0], post_height=700.0, post_options={"pitch": 0.0}, flag=FLAG % 1, torch=TORCH, light=(255, 140, 60))
    return close(town, key, "orc")


def skeleton():
    key = "Skeleton"
    town = L.Town(key, "Town.Theme.Skeleton", "Town_Skeleton").open()
    # Teal moonlit night over a town of the dead.
    # 죽은 자의 마을 위 청록 달밤입니다.
    town.lighting(-45.0, -40.0, 1.4, (150, 225, 210), sky_intensity=0.9, sky_lower=(0.02, 0.06, 0.06), fog_density=0.026, fog_color=(0.1, 0.3, 0.3),
                  fog_falloff=0.22, fog_start=2500.0, exposure=3.7, saturation=1.1, temperature=8200.0, gain=(0.9, 1.04, 1.02), bloom=1.3, vignette=0.55,
                  clouds=False, rayleigh=(0.02, 0.08, 0.08))
    gravel = L.ground_instance("MI_Ground_CryptGravel", T["gravel"], (0.38, 0.42, 0.42), tiling=380.0, macro=0.6)
    crypt = L.ground_instance("MI_Ground_CryptStone", T["flagstone"], (0.48, 0.55, 0.55), tiling=250.0, macro=0.75)
    wall = wall_tint("MI_Crypt_Wall", (0.55, 0.66, 0.66))
    base_grounds(town, key, gravel, crypt, crypt)
    teal = (90, 255, 210)
    # Landmark: a mausoleum built into a giant skull, ghost-light in its eyes.
    # 랜드마크: 거대한 해골로 지은 영묘이며 눈에서 유령 빛이 새어 나옵니다.
    skull = town.mesh(DUNGEON + "/environment/SM_PROP_skeleton_skull_dungeon", 3500.0, -200.0, yaw=180.0, height=1900.0, folder="Landmark", label=key + "_SkullMausoleum")
    town.light(3000.0, -200.0, 1200.0, teal, intensity=90.0, radius=2600.0)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara", 3000.0, -200.0, z=0.0, scale=4.0)
    for side in (-1, 1):
        town.mesh(COLUMN, 2900.0, -200.0 + side * 1100.0, height=1100.0, folder="Landmark", material=wall)
        town.mesh(DUNGEON + "/light/SM_PROP_brazier_dungeon_02", 2700.0, -200.0 + side * 800.0, height=240.0, folder="Landmark")
        town.light(2700.0, -200.0 + side * 800.0, 320.0, teal, intensity=30.0, radius=1100.0)
    graves = [DUNGEON + "/furniture/SM_PROP_gravestone_dungeon_0%d" % i for i in (1, 2, 3)] + [ICE + "/Env_Ice_Graveyard/StaticMesh/SM_Env_Ice_Graveyard_Stone0%d" % i for i in (1, 2, 3, 4)]
    for sign in (-1, 1):
        town.scatter(graves, [(2100.0 + (i % 5) * 360.0, sign * (2300.0 + (i // 5) * 340.0)) for i in range(15)], (160.0, 230.0), "Graves", seed=191 + sign, yaw_jitter=30.0)
    town.scatter([DMV + "/SM_Skeleton_Pose_0%d" % i for i in (1, 2, 3, 4)] + [DUNGEON + "/environment/SM_PROP_skeleton_bone_pile_dungeon", DUNGEON + "/furniture/SM_PROP_tomb_dungeon_01"],
                 ring_points((300.0, 0.0), 2600.0, 20, start=-150.0, end=150.0, seed=193), (150.0, 260.0), "Bones", seed=197)
    grove(town, DEAD_TREES, ring_points((400.0, 0.0), 5000.0, 22, start=-130.0, end=130.0, seed=199), (900.0, 1400.0), "Trees", seed=211)
    town.ring([DMV + "/SM_Wall_Stone_Crypt_01_Sml"], 6800.0, 22, (900.0, 1200.0), "Backdrop", material=wall, seed=223, start=-110.0, end=110.0)
    # Market: crypt alcoves with an upright coffin and candles beside each counter.
    # 시장: 계산대 곁에 선 관과 촛불이 있는 납골 벽감입니다.

    def crypt_parts(slot):
        return [(DUNGEON + "/container/SM_PROP_coffin_dungeon", 200.0, 330.0 * (1 if slot % 2 else -1), {"size": 380.0, "pitch": 80.0}),
                (DMV + "/SM_Candelabra_01", 120.0, -300.0 * (1 if slot % 2 else -1), {"height": 200.0})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, crypt_parts(slot), base=alcove(town, slot, x, y, facing, STONE_WALL, wall, width=2),
                                                                                     banner=FLAG % (4 + slot % 6), glow=teal),
           ["skeleton", "skeleton", "skeleton", "skeleton", "hooded", "skeleton", "skeleton"])
    gate_exit(town, COLUMN, post_height=640.0, post_material=wall, flag=FLAG % 9, light=teal)
    for side in (-1, 1):
        town.mesh(DUNGEON + "/environment/SM_PROP_skeleton_skull_dungeon", -1500.0, 250.0 + side * 480.0, yaw=180.0, height=150.0, z=640.0, folder="Exit", ground=False)
    return close(town, key, "skeleton")


def giant():
    key = "Giant"
    town = L.Town(key, "Town.Theme.Giant", "Town_Giant").open()
    # Clear midday among giant-sized furniture; the town lives in a giant's yard.
    # 거인 크기 가구 사이의 맑은 한낮이며 마을은 거인의 마당에 있습니다.
    town.lighting(-50.0, 130.0, 6.2, (255, 246, 225), sky_intensity=1.6, sky_lower=(0.14, 0.12, 0.1), fog_density=0.01, fog_color=(0.75, 0.82, 0.95),
                  fog_falloff=0.1, fog_start=7000.0, exposure=2.4, saturation=1.1, temperature=6300.0, bloom=0.8, vignette=0.3)
    grass = L.ground_instance("MI_Ground_GiantLawn", T["grass"], (0.95, 1.1, 0.6), tiling=900.0, macro=0.75)
    floor = L.ground_instance("MI_Ground_GiantPlanks", "/Game/Dungeon_Modular_V1/Textures/T_Floor_Flagstone_01_D", (0.95, 0.8, 0.6), tiling=700.0, macro=0.85)
    base_grounds(town, key, grass, floor, floor)
    # Landmark: a giant's table with a mug and candle, and the chair beside it.
    # 랜드마크: 머그잔과 초가 놓인 거인의 탁자와 그 곁의 의자입니다.
    table = town.mesh(DUNGEON + "/furniture/SM_PROP_table_dungeon_02", 4600.0, -300.0, yaw=90.0, size=4200.0, folder="Landmark", center=True, label=key + "_GiantTable")
    top = town.top(table)
    town.mesh(DUNGEON + "/container/SM_PROP_cup_dungeon_02", 4400.0, -900.0, size=700.0, z=top - 10.0, folder="Landmark", ground=False)
    candle = town.mesh(DUNGEON + "/light/SM_PROP_candle_dungeon_05", 4700.0, 500.0, height=900.0, z=top - 10.0, folder="Landmark", ground=False)
    town.fx(FIRE, 4700.0, 500.0, z=town.top(candle) - 20.0, scale=2.5)
    town.light(4700.0, 500.0, town.top(candle) + 100.0, (255, 180, 90), intensity=80.0, radius=3000.0)
    town.mesh(DUNGEON + "/furniture/SM_PROP_chair_01_dungeon", 3800.0, 2400.0, yaw=200.0, height=3600.0, folder="Landmark")
    town.mesh(DUNGEON + "/small_deco/SM_PROP_bookpile_dungeon_01", 3600.0, -2700.0, yaw=30.0, size=1500.0, folder="Landmark")
    # Giant cutlery stuck in the ground and a giant's boot-sized props fill the yard.
    # 땅에 꽂힌 거대한 식기와 거인의 소품이 마당을 채웁니다.
    for index, (path, x, y, roll) in enumerate(((DUNGEON + "/tools/SM_PROP_fork_dungeon", 2300.0, -2900.0, 12.0), (DUNGEON + "/tools/SM_PROP_spoon_dungeon_01", 2400.0, 2900.0, -10.0),
                                                (DUNGEON + "/tools/SM_PROP_knife_dungeon_01", -2200.0, -2800.0, 8.0), (DUNGEON + "/tools/SM_PROP_shovel_dungeon", -2300.0, 2800.0, -12.0))):
        town.mesh(path, x, y, yaw=index * 40.0, pitch=88.0, roll=roll, size=1800.0, folder="Cutlery")
    town.scatter([DUNGEON + "/container/SM_PROP_plate_dungeon_0%d" % i for i in (1, 3, 5)] + [DUNGEON + "/small_deco/SM_PROP_coin_dungeon_01"], ring_points((300.0, 0.0), 2700.0, 12, start=-150.0, end=150.0, seed=227), (300.0, 500.0), "Props", seed=229)
    town.ring([FOREST + "/SM_Oak_Tree", FOREST + "/SM_Oak_Tree_2", FOREST + "/SM_Poplar_Tree"], 7400.0, 22, (900.0, 1200.0), "Trees", seed=233, start=-115.0, end=115.0)
    town.ring([FOREST + "/SM_Fence_Full"], 5600.0, 26, (1400.0, 1400.0), "Fence", seed=239, start=-110.0, end=110.0)
    # Market: shops live in giant barrels, crates, buckets and pots with doors cut into them.
    # 시장: 문을 낸 거대한 술통·상자·양동이·항아리에 상점이 들어 있습니다.
    homes = {0: (DUNGEON + "/container/SM_PROP_barrel_dungeon_01", 1000.0), 3: (DUNGEON + "/container/SM_PROP_crate_dungeon_01", 780.0), 1: (DUNGEON + "/container/SM_PROP_bucket_dungeon_01", 780.0),
             4: (DUNGEON + "/container/SM_PROP_pot_dungeon_03", 760.0), 2: (DUNGEON + "/container/SM_PROP_barrel_dungeon_03", 600.0), 5: (DUNGEON + "/container/SM_PROP_chest_dungeon_03", 620.0),
             6: (DUNGEON + "/container/SM_PROP_pot_dungeon_07", 520.0)}

    def home_parts(slot):
        path, height = homes[slot]
        # Sized by footprint so wide containers (chest, crate) do not swell the click volume.
        # 넓은 용기(상자·궤짝)가 클릭 범위를 키우지 않게 바닥 폭으로 맞춥니다.
        return [(path, 520.0, 0.0, {"size": height * 0.8, "yaw": slot * 31.0}), (DOOR, 260.0, 0.0, {"height": 330.0, "yaw": 90.0})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, home_parts(slot), banner=FLAG % (4 + slot % 6), lamp=LAMP, lamp_color=(255, 200, 140)),
           ["dwarf", "adventure1_1", "adventure2_1", "adventure3_1", "adventure4_1", "adventure5_1", "knight"])
    gate_exit(town, DUNGEON + "/light/SM_PROP_candle_dungeon_05", post_height=700.0, flag=FLAG % 4, light=(255, 200, 140))
    return close(town, key, "adventure2_3")


def crystal():
    key = "Crystal"
    town = L.Town(key, "Town.Theme.Crystal", "Town_Crystal").open()
    # Violet night in a crystal valley; the crystals are the light.
    # 수정 골짜기의 보랏빛 밤이며 수정이 곧 조명입니다.
    town.lighting(-50.0, 30.0, 0.9, (190, 150, 255), sky_intensity=0.9, sky_lower=(0.05, 0.02, 0.09), fog_density=0.024, fog_color=(0.26, 0.1, 0.42),
                  fog_falloff=0.2, fog_start=2500.0, exposure=3.8, saturation=1.2, temperature=8000.0, gain=(1.0, 0.92, 1.1), bloom=1.6, vignette=0.55,
                  clouds=False, rayleigh=(0.1, 0.04, 0.2))
    rock = L.ground_instance("MI_Ground_CrystalRock", T["rock"], (0.32, 0.27, 0.4), tiling=420.0, macro=0.6)
    tiles = L.ground_instance("MI_Ground_CrystalTiles", T["flagstone"], (0.48, 0.42, 0.6), tiling=260.0, macro=0.75)
    amethyst = L.ground_instance("MI_Crystal_Amethyst", T["sand"], (0.4, 0.15, 0.6), tiling=300.0, macro=0.5, roughness=0.1, emissive=(1.2, 0.35, 2.0), macro_tiling=600.0)
    rose = L.ground_instance("MI_Crystal_Rose", T["sand"], (0.6, 0.2, 0.4), tiling=300.0, macro=0.5, roughness=0.1, emissive=(2.0, 0.4, 1.0), macro_tiling=600.0)
    aqua = L.ground_instance("MI_Crystal_Aqua", T["sand"], (0.2, 0.5, 0.6), tiling=300.0, macro=0.5, roughness=0.1, emissive=(0.3, 1.4, 1.8), macro_tiling=600.0)
    wall = wall_tint("MI_Crystal_Wall", (0.42, 0.36, 0.55))
    cliff = cliff_tint("MI_Crystal_Cliff", (0.3, 0.25, 0.38), (0.35, 0.2, 0.45))
    base_grounds(town, key, rock, tiles, tiles)
    gems = (amethyst, rose, aqua)
    colors = ((200, 110, 255), (255, 110, 200), (90, 230, 255))
    # Landmark: a giant amethyst spire cluster.
    # 랜드마크: 거대한 자수정 첨탑 무리입니다.
    for index, (x, y, height) in enumerate(((3900.0, -200.0, 3600.0), (4400.0, 900.0, 2500.0), (3500.0, -1400.0, 2200.0), (4800.0, -1100.0, 2800.0), (3300.0, 1100.0, 1600.0))):
        town.mesh(SHARDS[index % 3], x, y, yaw=index * 63.0, height=height, folder="Landmark", material=gems[0 if index < 2 else index % 3], label=key + "_AmethystSpire" if index == 0 else None)
        town.light(x - 500.0, y, height * 0.45, colors[0 if index < 2 else index % 3], intensity=70.0, radius=2400.0)
    for index in range(3):
        grove(town, CRYSTALS + SHARDS[:1], ring_points((300.0, 0.0), 2650.0, 9, start=-150.0 + index * 100.0, end=-50.0 + index * 100.0, seed=241 + index), (200.0, 480.0), "Crystals", seed=251 + index, material=gems[index])
    town.ring([FOREST + "/SM_Rock_Cliff", FOREST + "/SM_Rock_Cliff_3"], 6000.0, 16, (2400.0, 3200.0), "Backdrop", material=cliff, seed=257, start=-110.0, end=110.0)
    grove(town, SHARDS, ring_points((300.0, 0.0), 5000.0, 16, start=-120.0, end=120.0, seed=263), (900.0, 1800.0), "Backdrop", seed=269, material=amethyst)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_particles_dungeon_02_Niagara", 300.0, 0.0, z=300.0, scale=5.0)
    # Market: dark stone alcoves, each lit by its own coloured crystal.
    # 시장: 어두운 석조 벽감이며 저마다 고유한 색의 수정이 비춥니다.

    def gem_parts(slot):
        return [(SHARDS[slot % 3], 260.0, 250.0 * (1 if slot % 2 else -1), {"height": 420.0, "material": gems[slot % 3]})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, gem_parts(slot), base=alcove(town, slot, x, y, facing, STONE_WALL, wall, width=2),
                                                                                     banner=FLAG % (4 + slot % 6), glow=colors[slot % 3]),
           ["dwarf", "hooded", "adventure1_2", "adventure2_2", "golem", "adventure3_2", "adventure4_2"])
    gate_exit(town, SHARDS[0], post_height=700.0, post_material=amethyst, flag=FLAG % 7, light=colors[0])
    return close(town, key, "hooded")


def vampire():
    key = "Vampire"
    town = L.Town(key, "Town.Theme.Vampire", "Town_Vampire").open()
    # Blood moon over a gothic domain; bats circle the castle.
    # 고딕 영지 위의 붉은 달이며 박쥐가 성을 맴돕니다.
    town.lighting(-25.0, -30.0, 2.4, (255, 175, 180), sky_intensity=0.9, sky_lower=(0.08, 0.03, 0.06), fog_density=0.018, fog_color=(0.3, 0.08, 0.14),
                  fog_falloff=0.2, fog_start=3000.0, exposure=4.6, saturation=1.0, temperature=7800.0, gain=(1.0, 0.95, 1.02), bloom=1.3, vignette=0.6,
                  clouds=False, rayleigh=(0.15, 0.02, 0.04))
    grass = L.ground_instance("MI_Ground_GraveGrass", T["dark_grass"], (0.32, 0.22, 0.25), tiling=450.0, macro=0.6)
    court = L.ground_instance("MI_Ground_BloodStone", T["flagstone"], (0.48, 0.32, 0.34), tiling=250.0, macro=0.75)
    wall = wall_tint("MI_Vampire_Wall", (0.42, 0.3, 0.34))
    base_grounds(town, key, grass, court, court)
    red = (255, 60, 70)
    # Landmark: the vampire castle on a rock behind the town, three towers and battlements.
    # 랜드마크: 마을 뒤 바위 위 흡혈귀 성이며 탑 셋과 흉벽이 있습니다.
    cliff = cliff_tint("MI_Vampire_Cliff", (0.25, 0.2, 0.22), (0.2, 0.1, 0.12))
    town.mesh(FOREST + "/SM_Rock_Cliff", 4200.0, 0.0, yaw=90.0, height=700.0, center=True, folder="Landmark", material=cliff)
    for x, y, height in ((3500.0, -1300.0, 1700.0), (3900.0, 0.0, 2300.0), (3500.0, 1300.0, 1700.0)):
        town.mesh(WEETOWER, x, y, yaw=x, height=height, folder="Landmark", material=wall, label=key + "_Keep" if height > 2000 else None)
        town.light(x - 400.0, y, height * 0.7, red, intensity=50.0, radius=2000.0)
    for index in range(5):
        town.mesh(BATTLEMENT % (1 + index % 2), 3200.0, -1000.0 + index * 500.0, yaw=90.0, size=520.0, folder="Landmark", material=wall)
    for index, (x, y, z) in enumerate(((3800.0, -600.0, 2600.0), (4600.0, 700.0, 3200.0), (2600.0, 1800.0, 1600.0), (2400.0, -2000.0, 1800.0), (5200.0, -1700.0, 2900.0))):
        town.creature("bat", x, y, index * 70.0, scale=2.0, z=z, start=index * 0.3)
    graves = [DUNGEON + "/furniture/SM_PROP_gravestone_dungeon_0%d" % i for i in (1, 2, 3)] + [DUNGEON + "/furniture/SM_PROP_tomb_dungeon_02"]
    town.scatter(graves, ring_points((300.0, 0.0), 2600.0, 22, start=-150.0, end=150.0, seed=271), (160.0, 240.0), "Graves", seed=277, yaw_jitter=30.0)
    grove(town, DEAD_TREES, ring_points((300.0, 0.0), 4600.0, 22, start=-130.0, end=130.0, seed=281), (1000.0, 1500.0), "Trees", seed=283)
    town.ring([FOREST + "/SM_Rock_Cliff_3"], 7400.0, 16, (2400.0, 3000.0), "Backdrop", material=cliff, seed=293, start=-110.0, end=110.0)
    # Market: dark gothic alcoves with an upright coffin and a candelabra.
    # 시장: 세운 관과 촛대가 있는 어두운 고딕 벽감입니다.

    def gothic_parts(slot):
        return [(DUNGEON + "/container/SM_PROP_coffin_dungeon", 200.0, 330.0 * (1 if slot % 2 else -1), {"size": 380.0, "pitch": 80.0}), (DMV + "/SM_Candelabra_01", 120.0, -300.0 * (1 if slot % 2 else -1), {"height": 220.0})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, gothic_parts(slot), base=alcove(town, slot, x, y, facing, STONE_WALL, wall, width=2, column=COLUMN, column_material=wall),
                                                                                     banner=FLAG % (1 + slot % 3), glow=red),
           ["hooded", "knight", "warrior", "adventure2_2", "adventure3_2", "adventure4_2", "adventure5_2"])
    gate_exit(town, COLUMN, post_height=680.0, post_material=wall, lintel=None, flag=None, light=red)
    town.mesh(DUNGEON + "/construct/SM_PROP_bars_doorway_dungeon_01", -1500.0, 250.0, yaw=90.0, size=640.0, folder="Exit", center=True)
    return close(town, key, "hooded")


def spider():
    key = "Spider"
    town = L.Town(key, "Town.Theme.Spider", "Town_Spider").open()
    # Grey-green gloom in a web-choked forest.
    # 거미줄로 뒤덮인 숲의 잿빛 초록 어스름입니다.
    town.lighting(-35.0, 20.0, 1.3, (175, 205, 175), sky_intensity=0.9, sky_lower=(0.04, 0.05, 0.04), fog_density=0.03, fog_color=(0.24, 0.3, 0.24),
                  fog_falloff=0.22, fog_start=2200.0, exposure=3.6, saturation=0.95, temperature=7200.0, gain=(0.96, 1.02, 0.96), bloom=1.1, vignette=0.6, clouds=False)
    moss = L.ground_instance("MI_Ground_WebMoss", T["dark_grass"], (0.32, 0.36, 0.3), tiling=420.0, macro=0.55)
    path = L.ground_instance("MI_Ground_WebPath", T["dirt"], (0.5, 0.48, 0.42), tiling=300.0, macro=0.7)
    silk = L.ground_instance("MI_Spider_Silk", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (1.0, 1.0, 0.95), tiling=150.0, macro=0.7, emissive=(0.08, 0.1, 0.08))
    base_grounds(town, key, moss, path, path)
    webs = [DUNGEON + "/environment/SM_PROP_spiderweb_dungeon_0%d" % i for i in (1, 2, 3, 4)]
    green = (160, 255, 140)
    # Landmark: the brood mother on her giant web between dead trees.
    # 랜드마크: 고목 사이 거대한 거미줄 위의 여왕 거미입니다.
    for index, (dx, dy) in enumerate(((0.0, -1600.0), (0.0, 1600.0), (600.0, 0.0))):
        town.mesh(DEAD_TREES[index], 4300.0 + dx, dy, yaw=index * 90.0, height=2800.0, folder="Landmark")
    for index, (dy, dz) in enumerate(((-800.0, 900.0), (800.0, 900.0), (0.0, 1600.0))):
        town.mesh(webs[index], 4100.0, dy, yaw=90.0, pitch=0.0, size=2200.0, z=dz, folder="Landmark", ground=False)
    town.creature("spider", 3900.0, 0.0, 180.0, scale=14.0, z=0.0, folder="Landmark")
    town.light(3200.0, 0.0, 900.0, green, intensity=60.0, radius=2600.0)
    for index, (x, y) in enumerate(((2400.0, -2500.0), (2500.0, 2600.0), (-1800.0, -2400.0), (-1900.0, 2500.0), (900.0, -2800.0))):
        town.creature("spider", x, y, index * 70.0, scale=2.2, start=index * 0.5)
    grove(town, DEAD_TREES, ring_points((300.0, 0.0), 4200.0, 24, start=-130.0, end=130.0, seed=307), (1100.0, 1700.0), "Trees", seed=311)
    for index, (x, y) in enumerate(ring_points((300.0, 0.0), 4200.0, 12, start=-130.0, end=130.0, seed=313)):
        town.mesh(webs[index % 4], x, y, yaw=index * 33.0, size=900.0, z=500.0, folder="Webs", ground=False)
        town.mesh(DUNGEON + "/container/SM_PROP_sack_dungeon_05", x + 120.0, y, height=260.0, z=300.0, folder="Webs", ground=False, material=silk)
    town.ring([BIOMS + "/Biom_Dark/StaticMeshes/SM_Tree_1"], 6800.0, 20, (1000.0, 1300.0), "Backdrop", seed=317, start=-120.0, end=120.0)
    # Market: web-shrouded houses, a green lamp on each.
    # 시장: 거미줄로 덮인 집이며 초록 등불이 하나씩 걸립니다.
    sizes = {0: 720.0, 3: 600.0, 1: 600.0, 4: 560.0, 2: 540.0, 5: 560.0, 6: 540.0}

    def web_parts(slot):
        return [(HOUSE, 440.0, 0.0, {"size": sizes[slot]}), (webs[slot % 4], 380.0, 0.0, {"size": sizes[slot] * 0.9, "yaw": 90.0, "z": 250.0, "ground": False})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, web_parts(slot), banner=FLAG % (4 + slot % 6), lamp=LAMP, lamp_color=green),
           ["hooded", "adventure2_2", "adventure3_2", "warrior", "adventure4_2", "adventure5_2", "adventure1_2"])
    gate_exit(town, DEAD_TREES[1], post_height=900.0, lintel=None, flag=None, light=green)
    return close(town, key, "hooded")


def knight_fortress():
    key = "KnightFortress"
    town = L.Town(key, "Town.Theme.KnightFortress", "Town_KnightFortress").open()
    # Crisp morning in the fortress courtyard; blue banners everywhere.
    # 요새 안뜰의 맑은 아침이며 곳곳에 푸른 깃발이 걸립니다.
    town.lighting(-38.0, 130.0, 6.0, (255, 246, 230), sky_intensity=1.6, sky_lower=(0.12, 0.12, 0.13), fog_density=0.01, fog_color=(0.7, 0.8, 0.95),
                  fog_falloff=0.1, fog_start=6000.0, exposure=2.4, saturation=1.08, temperature=6600.0, bloom=0.8, vignette=0.35)
    grass = L.ground_instance("MI_Ground_FortGrass", T["grass"], (0.8, 0.95, 0.6), tiling=450.0, macro=0.75)
    court = L.ground_instance("MI_Ground_FortCourt", T["flagstone"], (0.88, 0.88, 0.9), tiling=260.0, macro=0.85)
    wall = wall_tint("MI_Fort_Wall", (0.95, 0.93, 0.9))
    town.ground(grass, size=36000.0)
    town.patch(court, 300.0, 0.0, 2900.0, label=key + "_Courtyard")
    # Curtain wall: battlements in a ring with towers at the corners, open at the gate.
    # 성벽: 고리 모양 흉벽과 모서리 탑이며 성문 쪽이 열려 있습니다.
    for x, y in ring_points((400.0, 0.0), 3400.0, 44, seed=331, jitter=0.0, skip=(180.0, 10.0)):
        town.mesh(BATTLEMENT % 1, x, y, yaw=math.degrees(math.atan2(y, x - 400.0)) + 90.0, size=560.0, folder="Walls", material=wall)
    for angle in (-130.0, -60.0, 60.0, 130.0):
        x, y = 400.0 + math.cos(math.radians(angle)) * 3400.0, math.sin(math.radians(angle)) * 3400.0
        town.mesh(WEETOWER, x, y, yaw=angle, height=1700.0, folder="Walls", material=wall)
        town.mesh(FLAG % 4, x - 200.0, y, yaw=angle, height=500.0, z=900.0, folder="Walls", ground=False)
    # Landmark: the great keep with banners, behind the market.
    # 랜드마크: 시장 뒤 깃발을 단 거대한 본성입니다.
    town.mesh(WEETOWER, 4300.0, 0.0, yaw=180.0, height=3200.0, folder="Landmark", material=wall, label=key + "_Keep")
    for side in (-1, 1):
        town.mesh(WEETOWER, 3900.0, side * 1100.0, yaw=0.0, height=2200.0, folder="Landmark", material=wall)
        town.mesh(FLAG % 4, 3500.0, side * 1100.0, yaw=180.0, height=900.0, z=900.0, folder="Landmark", ground=False)
    town.mesh(EXWALL % 2, 3600.0, 0.0, yaw=90.0, size=1200.0, folder="Landmark", material=wall)
    town.scatter([L.WEAPONS + "/Props/Interior/SM_Weapon_rack_1", DUNGEON + "/tools/SM_PROP_weapon_shield_dungeon_01", DUNGEON + "/container/SM_PROP_barrel_dungeon_01", DUNGEON + "/container/SM_PROP_crate_dungeon_01"],
                 [(2400.0, -2300.0), (2500.0, 2300.0), (-1300.0, -2400.0), (-1300.0, 2500.0), (2900.0, -1900.0), (2900.0, 1900.0)], (180.0, 260.0), "Yard", seed=337)
    town.ring([FOREST + "/SM_Pine", FOREST + "/SM_Pine_2"], 7600.0, 26, (700.0, 1000.0), "Trees", seed=347, start=-120.0, end=120.0)
    # Market: stone-walled armoury stalls with paired blue banners.
    # 시장: 석벽 무기고 가판과 푸른 깃발 한 쌍입니다.
    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, [(EXWALL % 1, 400.0, 0.0, {"size": 640.0, "yaw": 90.0, "material": wall})],
                                                                                     banner=FLAG % 4, lamp=TORCH, lamp_color=(255, 180, 100), fire=True),
           ["knight", "knight", "warrior", "viking", "adventure1_1", "barbarian", "knight"])
    gate_exit(town, WEETOWER, post_height=1200.0, post_material=wall, lintel=None, flag=None, width=1200.0, light=(255, 190, 120))
    town.mesh(DUNGEON + "/construct/SM_PROP_bars_doorway_dungeon_01", -1500.0, 250.0, yaw=90.0, size=800.0, folder="Exit", center=True)
    return close(town, key, "knight")


def treasure_chest():
    key = "TreasureChest"
    town = L.Town(key, "Town.Theme.TreasureChest", "Town_TreasureChest").open()
    # Warm golden evening glinting off mountains of treasure.
    # 보물 더미에 반짝이는 따뜻한 황금빛 저녁입니다.
    town.lighting(-24.0, 150.0, 5.0, (255, 205, 140), sky_intensity=1.3, sky_lower=(0.12, 0.08, 0.03), fog_density=0.014, fog_color=(0.9, 0.62, 0.3),
                  fog_falloff=0.15, fog_start=4500.0, exposure=2.8, saturation=1.15, temperature=5500.0, gain=(1.08, 1.0, 0.86), bloom=1.2, vignette=0.4)
    gold = L.ground_instance("MI_Ground_GoldSand", T["sand"], (1.3, 0.92, 0.32), tiling=600.0, macro=0.75, roughness=0.4, emissive=(0.12, 0.08, 0.0))
    marble = L.ground_instance("MI_Ground_TreasureMarble", T["flagstone"], (1.1, 1.0, 0.85), tiling=250.0, macro=0.85)
    ruby = L.ground_instance("MI_Gem_Ruby", T["sand"], (0.7, 0.05, 0.1), tiling=300.0, macro=0.5, roughness=0.05, emissive=(1.8, 0.1, 0.2), macro_tiling=600.0)
    emerald = L.ground_instance("MI_Gem_Emerald", T["sand"], (0.05, 0.6, 0.2), tiling=300.0, macro=0.5, roughness=0.05, emissive=(0.1, 1.6, 0.4), macro_tiling=600.0)
    sapphire = L.ground_instance("MI_Gem_Sapphire", T["sand"], (0.05, 0.2, 0.8), tiling=300.0, macro=0.5, roughness=0.05, emissive=(0.2, 0.5, 2.0), macro_tiling=600.0)
    base_grounds(town, key, gold, marble, marble)
    piles = [DUNGEON + "/small_deco/SM_PROP_goldpile_dungeon_0%d" % i for i in (1, 2, 3, 4)]
    # Landmark: a colossal open treasure chest spilling gold, coins standing like monoliths.
    # 랜드마크: 금을 쏟아내는 거대한 열린 보물상자와 비석처럼 선 금화입니다.
    chest = town.mesh(DUNGEON + "/container/SM_PROP_chest_dungeon_02", 4300.0, -200.0, yaw=180.0, size=3200.0, folder="Landmark", center=True, label=key + "_GiantChest")
    town.light(3500.0, -200.0, 1400.0, (255, 200, 100), intensity=90.0, radius=3200.0)
    town.scatter(piles, [(3200.0, -900.0), (3100.0, 500.0), (2800.0, -200.0), (3600.0, 1300.0), (3500.0, -1700.0)], (500.0, 900.0), "Gold", seed=353)
    for index, (x, y) in enumerate(((2600.0, -2500.0), (2700.0, 2500.0), (5600.0, -2200.0), (5700.0, 2000.0))):
        town.mesh(DUNGEON + "/small_deco/SM_PROP_coin_dungeon_0%d" % (1 + index % 3), x, y, yaw=index * 50.0, pitch=85.0, size=900.0, folder="Coins")
    for index, (x, y) in enumerate(ring_points((300.0, 0.0), 2700.0, 18, start=-150.0, end=150.0, seed=359)):
        town.mesh(SHARDS[index % 3], x, y, yaw=index * 40.0, height=260.0 + (index % 4) * 60.0, folder="Gems", material=(ruby, emerald, sapphire)[index % 3])
    town.scatter(piles, ring_points((300.0, 0.0), 4600.0, 22, start=-130.0, end=130.0, seed=367), (1000.0, 1600.0), "Gold", seed=373)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_particles_dungeon_01_Niagara", 300.0, 0.0, z=300.0, scale=4.0)
    # Market: treasure-chest kiosks, lids open, gold on every counter.
    # 시장: 뚜껑 열린 보물상자 가판이며 계산대마다 금이 놓입니다.
    heights = {0: 700.0, 3: 600.0, 1: 600.0, 4: 560.0, 2: 520.0, 5: 560.0, 6: 520.0}

    def chest_parts(slot):
        return [(DUNGEON + "/container/SM_PROP_chest_dungeon_0%d" % (1 + slot % 4), 480.0, 0.0, {"height": heights[slot], "yaw": 90.0}), (piles[slot % 4], 260.0, 330.0 * (1 if slot % 2 else -1), {"size": 260.0})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, chest_parts(slot), banner=FLAG % (4 + slot % 6), lamp=LAMP, lamp_color=(255, 210, 120)),
           ["dwarf", "adventure1_1", "adventure2_1", "adventure3_1", "hooded", "adventure4_1", "adventure5_1"])
    gate_exit(town, COLUMN, post_height=640.0, post_material=L.tint_instance("MI_Gold_Column", WALL_PARENT, {"Base Color Tint": (1.6, 1.15, 0.4, 1.0)}), flag=FLAG % 5, light=(255, 210, 120))
    return close(town, key, "dwarf")


def magic_school():
    key = "MagicSchool"
    town = L.Town(key, "Town.Theme.MagicSchool", "Town_MagicSchool").open()
    # Indigo twilight over the academy towers; glowing orbs and floating books.
    # 학원 탑 위의 남빛 황혼이며 빛나는 구슬과 떠다니는 책이 있습니다.
    town.lighting(-14.0, 200.0, 2.4, (200, 170, 255), sky_intensity=1.1, sky_lower=(0.06, 0.05, 0.14), fog_density=0.02, fog_color=(0.25, 0.2, 0.5),
                  fog_falloff=0.18, fog_start=3000.0, exposure=4.0, saturation=1.1, temperature=7200.0, gain=(1.0, 0.98, 1.06), bloom=1.4, vignette=0.45,
                  clouds=False, rayleigh=(0.06, 0.06, 0.2))
    lawn = L.ground_instance("MI_Ground_AcademyLawn", T["grass"], (0.45, 0.58, 0.62), tiling=450.0, macro=0.7)
    tiles = L.ground_instance("MI_Ground_AcademyTiles", T["flagstone"], (0.62, 0.6, 0.78), tiling=240.0, macro=0.8)
    rune = L.ground_instance("MI_Ground_RuneGlow", T["flagstone"], (0.3, 0.3, 0.6), tiling=240.0, macro=0.6, emissive=(0.4, 0.5, 1.6))
    wall = wall_tint("MI_Academy_Wall", (0.75, 0.72, 0.9))
    base_grounds(town, key, lawn, tiles, tiles)
    blue = (120, 160, 255)
    # Plaza: a glowing rune circle.
    # 광장: 빛나는 마법진입니다.
    town.patch(rune, 150.0, 0.0, 700.0, z=2.0, label=key + "_RuneCircle")
    town.patch(tiles, 150.0, 0.0, 560.0, z=2.5)
    town.light(150.0, 0.0, 200.0, blue, intensity=40.0, radius=1600.0)
    # Landmark: the academy, three towers crowned with glowing orbs.
    # 랜드마크: 빛나는 구슬을 얹은 세 탑의 학원입니다.
    for index, (x, y, height) in enumerate(((3600.0, 0.0, 2300.0), (3300.0, -1500.0, 1700.0), (3300.0, 1500.0, 1700.0), (4200.0, -900.0, 1500.0))):
        tower = town.mesh(WEETOWER, x, y, yaw=x + y, height=height, folder="Landmark", material=wall, label=key + "_Academy" if index == 0 else None)
        orb = town.mesh(ORB % (1 + index), x, y, height=420.0, z=town.top(tower) - 20.0, folder="Landmark", ground=False)
        town.light(x, y, town.top(orb) + 100.0, blue, intensity=70.0, radius=2500.0)
    for index in range(14):
        angle = index * 360.0 / 14
        x, y = 2600.0 + math.cos(math.radians(angle)) * 900.0, math.sin(math.radians(angle)) * 900.0
        town.mesh(DUNGEON + "/small_deco/SM_PROP_book_dungeon_0%d" % (1 + index % 9), x, y, yaw=angle, pitch=20.0 * ((index % 3) - 1), size=160.0, z=500.0 + (index % 5) * 180.0, folder="FloatingBooks", ground=False)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_particles_dungeon_02_Niagara", 2600.0, 0.0, z=600.0, scale=4.0)
    town.ring([FOREST + "/SM_Poplar_Tree", FOREST + "/SM_Poplar_Tree_2"], 5600.0, 24, (500.0, 650.0), "Trees", seed=379, start=-125.0, end=125.0)
    town.scatter([DUNGEON + "/small_deco/SM_PROP_bookpile_dungeon_0%d" % i for i in (1, 2)] + [DUNGEON + "/furniture/SM_PROP_readingstand_dungeon"], ring_points((300.0, 0.0), 2600.0, 14, start=-150.0, end=150.0, seed=383), (160.0, 240.0), "Props", seed=389)
    # Market: bookshelf alcoves with an orb lamp.
    # 시장: 책장 벽감과 구슬 등불입니다.

    def library_parts(slot):
        return [(DUNGEON + "/furniture/SM_PROP_bookshelf_dungeon_0%d" % (1 + slot % 4), 330.0, -150.0, {"height": 420.0, "yaw": 90.0}),
                (DUNGEON + "/furniture/SM_PROP_bookshelf_dungeon_0%d" % (1 + (slot + 1) % 4), 330.0, 150.0, {"height": 420.0, "yaw": 90.0})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, library_parts(slot), base=alcove(town, slot, x, y, facing, STONE_WALL, wall, width=2),
                                                                                     banner=FLAG % (4 + slot % 6), lamp=ORB % (1 + slot % 4), lamp_color=blue),
           ["hooded", "adventure1_2", "adventure2_2", "adventure3_2", "adventure4_2", "adventure5_2", "adventure2_3"])
    gate_exit(town, COLUMN, post_height=640.0, post_material=wall, flag=FLAG % 7, light=blue)
    return close(town, key, "hooded")


def dragon_bones():
    key = "DragonBones"
    town = L.Town(key, "Town.Theme.DragonBones", "Town_DragonBones").open()
    # Ashen dusk in a wasteland where a dragon fell; the village lives among its bones.
    # 용이 쓰러진 황무지의 잿빛 황혼이며 마을은 그 뼈 사이에 자리 잡았습니다.
    town.lighting(-18.0, 190.0, 3.2, (255, 180, 140), sky_intensity=1.1, sky_lower=(0.1, 0.08, 0.07), fog_density=0.022, fog_color=(0.46, 0.38, 0.34),
                  fog_falloff=0.18, fog_start=3500.0, exposure=3.1, saturation=0.85, temperature=5800.0, gain=(1.04, 0.98, 0.92), bloom=0.9, vignette=0.5)
    ash = L.ground_instance("MI_Ground_Ash", T["gravel"], (0.6, 0.55, 0.5), tiling=420.0, macro=0.6)
    stone = L.ground_instance("MI_Ground_BoneStone", T["flagstone"], (0.75, 0.7, 0.64), tiling=260.0, macro=0.8)
    bone = L.ground_instance("MI_Dragon_Bone", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (0.95, 0.88, 0.75), tiling=250.0, macro=0.6)
    base_grounds(town, key, ash, stone, stone)
    ribs = DUNGEON + "/environment/SM_PROP_skeleton_ribs_dungeon_0%d"
    # Landmark: the dragon's spine and ribcage arching behind the market, the horned skull facing the plaza.
    # 랜드마크: 시장 뒤로 휘어진 용의 척추와 갈비뼈이며 뿔 달린 두개골이 광장을 봅니다.
    for index in range(5):
        x = 2900.0 + index * 650.0
        town.mesh(ribs % (1 + index % 2), x, 0.0, yaw=90.0, size=1900.0 - index * 180.0, folder="Landmark", material=bone, center=True, label=key + "_Ribcage" if index == 0 else None)
    town.mesh(HORN_SKULL, 3000.0, -2000.0, yaw=150.0, size=1500.0, folder="Landmark", center=True, label=key + "_DragonSkull")
    for index in range(8):
        town.mesh(DUNGEON + "/environment/SM_PROP_skeleton_bone_dungeon_0%d" % (1 + index % 4), 5300.0 + index * 450.0, 300.0 * math.sin(index), yaw=90.0 + index * 10.0, size=700.0, folder="Landmark", material=bone)
    town.light(3000.0, 0.0, 1200.0, (255, 170, 120), intensity=60.0, radius=3000.0)
    town.scatter([DUNGEON + "/environment/SM_PROP_skeleton_bone_dungeon_0%d" % i for i in (1, 2, 3, 4)] + [DUNGEON + "/environment/SM_PROP_skeleton_bonepile_dungeon_01"],
                 ring_points((300.0, 0.0), 2700.0, 22, start=-150.0, end=150.0, seed=397), (220.0, 420.0), "Bones", material=bone, seed=401)
    town.ring([FOREST + "/SM_Rock_Cliff", FOREST + "/SM_Rock_Cliff_3"], 7400.0, 16, (1800.0, 2600.0), "Backdrop", material=cliff_tint("MI_Ash_Cliff", (0.42, 0.38, 0.36), (0.3, 0.28, 0.26)), seed=409, start=-110.0, end=110.0)
    grove(town, DEAD_TREES, ring_points((300.0, 0.0), 5000.0, 16, start=-125.0, end=125.0, seed=419), (800.0, 1200.0), "Trees", seed=421)
    town.fx(SMOKE, 3500.0, -800.0, z=0.0, scale=3.0)
    # Market: hide-covered huts framed with rib bones.
    # 시장: 갈비뼈로 뼈대를 세우고 가죽을 덮은 오두막입니다.
    tarp = MISC + "SM_ClothTarps_01"

    def bone_parts(slot):
        return [(ribs % (1 + slot % 2), 380.0, 0.0, {"size": 560.0, "yaw": 90.0, "material": bone}), (tarp, 380.0, 0.0, {"stretch": (2.6, 3.0, 1.0), "z": 300.0, "pitch": -14.0, "ground": False})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, bone_parts(slot), banner=FLAG % (1 + slot % 3), lamp=TORCH, lamp_color=(255, 160, 90), fire=True),
           ["barbarian", "hooded", "viking", "warrior", "adventure3_2", "dwarf", "adventure4_2"])
    gate_exit(town, DUNGEON + "/environment/SM_PROP_skeleton_bone_dungeon_01", post_height=800.0, post_options={"pitch": 80.0}, post_material=bone, lintel=None, flag=FLAG % 2, torch=TORCH, light=(255, 160, 90))
    return close(town, key, "barbarian")


def goblin_junk():
    key = "GoblinJunk"
    town = L.Town(key, "Town.Theme.GoblinJunk", "Town_GoblinJunk").open()
    # Smoggy yellow-green noon over heaps of scrap.
    # 고철 더미 위로 스모그 낀 누런 초록 한낮입니다.
    town.lighting(-40.0, 120.0, 4.2, (240, 230, 180), sky_intensity=1.2, sky_lower=(0.1, 0.1, 0.06), fog_density=0.026, fog_color=(0.55, 0.55, 0.32),
                  fog_falloff=0.2, fog_start=3500.0, exposure=4.1, saturation=1.15, temperature=5800.0, gain=(1.02, 1.02, 0.9), bloom=0.9, vignette=0.5)
    mud = L.ground_instance("MI_Ground_JunkMud", T["dirt"], (0.58, 0.52, 0.38), tiling=320.0, macro=0.65)
    scrap = L.ground_instance("MI_Ground_ScrapPlates", T["gravel"], (0.62, 0.58, 0.48), tiling=280.0, macro=0.75)
    base_grounds(town, key, mud, scrap, scrap)
    junk = [MISC + "SM_Exo_Cart_Damaged", MISC + "SM_Exo_Crate_Open_Destroyed", MISC + "SM_WoodenBarrel_Damaged", MISC + "SM_Exo_Crate_Open_Damaged",
            DUNGEON + "/carts/SM_PROP_wheel_dungeon_01", DUNGEON + "/container/SM_PROP_box_dungeon_03", DUNGEON + "/construct/SM_PROP_planks_dungeon_03", DUNGEON + "/environment/SM_PROP_debris_stones_dungeon_02"]
    # Landmark: a teetering junk tower with a crane and a wheel turning on top, smoke pouring out.
    # 랜드마크: 꼭대기에 기중기와 바퀴를 얹은 위태로운 고철 탑이며 연기를 뿜습니다.
    z = 0.0
    for index in range(7):
        piece = town.mesh(junk[index % 6], 3300.0 + (index % 2) * 120.0, -200.0 + (index % 3) * 100.0, yaw=index * 53.0, size=1300.0 - index * 110.0, z=z, folder="Landmark", ground=False if index else True, label=key + "_JunkTower" if index == 0 else None)
        z = town.top(piece) - 60.0
    town.mesh(DUNGEON + "/construct/SM_PROP_waterwheel_dungeon_01", 3300.0, -200.0, yaw=90.0, height=700.0, z=z, folder="Landmark", ground=False)
    town.fx(SMOKE, 3300.0, -200.0, z=z, scale=3.0)
    for index in range(2):
        town.mesh(BEAM, 2800.0, -800.0 + index * 1200.0, pitch=70.0, size=2600.0, z=0.0, folder="Landmark")
    for index, (x, y) in enumerate(ring_points((300.0, 0.0), 2800.0, 10, start=-150.0, end=150.0, seed=431) + ring_points((300.0, 0.0), 5000.0, 14, start=-125.0, end=125.0, seed=433)):
        heap_z = 0.0
        for level in range(3 if index < 10 else 4):
            piece = town.mesh(junk[(index + level * 3) % len(junk)], x + level * 40.0, y, yaw=index * 37.0 + level * 70.0, size=(500.0 if index < 10 else 900.0) - level * 90.0, z=heap_z, folder="Heaps", ground=level == 0)
            heap_z = town.top(piece) - 50.0
    town.fx(SMOKE, 2500.0, -2400.0, z=0.0, scale=2.0)
    town.fx(SMOKE, 2400.0, 2500.0, z=0.0, scale=2.0)
    # Market: plank shacks under patched tarps, lanterns made from junk.
    # 시장: 덧댄 천 아래 널빤지 판잣집과 고철 등불입니다.
    tarp = MISC + "SM_ClothTarps_01"

    def shack_parts(slot):
        return [(DUNGEON + "/construct/SM_PROP_planks_dungeon_0%d" % (1 + slot % 6), 360.0, 0.0, {"size": 640.0, "yaw": 90.0, "pitch": 90.0}),
                (tarp, 260.0, 0.0, {"stretch": (2.2, 3.2, 1.0), "z": 420.0, "pitch": -12.0, "ground": False}), (junk[slot % 6], 240.0, 340.0 * (1 if slot % 2 else -1), {"size": 280.0})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, shack_parts(slot), banner=FLAG % (1 + slot % 9), lamp=LAMP2, lamp_color=(255, 210, 140)),
           ["primitive1_1", "primitive2_1", "primitive3_1", "primitive4_1", "primitive5_1", "primitive1_2", "primitive3_2"])
    gate_exit(town, DUNGEON + "/construct/SM_PROP_planks_dungeon_02", post_height=620.0, post_options={"pitch": 90.0}, flag=FLAG % 8, light=(255, 210, 140))
    town.mesh(MISC + "SM_Exo_Cart_Damaged", -2200.0, -400.0, yaw=60.0, size=500.0, folder="Exit")
    return close(town, key, "primitive4_2")


# ---------------------------------------------------------------- asset-led recipes
# These concepts were re-planned around hero assets already in the project (Viking houses, the ruin statue, Cropout bridges, creatures).
# 프로젝트에 있는 대표 에셋(바이킹 집·유적 석상·Cropout 다리·생물)을 기준으로 다시 기획한 마을입니다.

def creature_height(town, kind, x, y, facing, height, z=0.0, folder="Creatures", start=0.0):
    # Scale a creature to a target height from its skeletal bounds.
    # 스켈레탈 경계로 생물을 목표 높이에 맞춥니다.
    path, _ = L.CREATURES[kind]
    extent = unreal.load_asset(path).get_bounds().box_extent
    return town.creature(kind, x, y, facing, scale=height / max(extent.z * 2.0, 1.0), z=z, folder=folder, start=start)


def viking_harbor():
    key = "PirateHarbor"
    town = L.Town(key, "Town.Theme.PirateHarbor", "Town_PirateHarbor").open()
    # Grey northern morning on a fjord; longhouses with dragon-head gables line the harbour.
    # 피오르의 잿빛 북방 아침이며 용머리 박공 장옥이 항구를 두릅니다.
    town.lighting(-30.0, 120.0, 4.6, (235, 240, 255), sky_intensity=1.5, sky_lower=(0.1, 0.12, 0.15), fog_density=0.018, fog_color=(0.6, 0.7, 0.8),
                  fog_falloff=0.15, fog_start=3500.0, exposure=2.9, saturation=1.0, temperature=7200.0, bloom=0.8, vignette=0.4)
    snow = L.ground_instance("MI_Ground_FjordSnow", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (0.88, 0.92, 0.98), tiling=900.0, macro=0.7)
    planks = L.ground_instance("MI_Ground_FjordPlanks3", T["flagstone"], (0.82, 0.86, 0.95), tiling=260.0, macro=0.85)
    sea = pond_instance("MI_Ground_FjordSea", (0.12, 0.26, 0.34), (0.01, 0.03, 0.05))
    base_grounds(town, key, snow, planks, planks)
    # The fjord: dark water behind the market, wooden piers reaching out, ice cliffs closing both sides.
    # 피오르: 시장 뒤 짙은 바다와 뻗어 나간 나무 부두, 양옆을 막는 빙벽입니다.
    town.mesh("/Engine/BasicShapes/Plane", 7600.0, 0.0, stretch=(90.0, 120.0, 1.0), z=3.0, folder="Ground", ground=False, material=sea, label=key + "_Fjord")
    for y in (-1500.0, 0.0, 1500.0):
        town.mesh(ICE_BUILD + "Snowy_Bridge_Wooden_noBase", 3300.0, y, yaw=0.0, size=1500.0, z=5.0, folder="Piers", ground=False, center=True)
    longhouse = town.mesh(ICE_BUILD + "Viking_House_A", 3800.0, -2300.0, yaw=200.0, size=2600.0, folder="Landmark", label=key + "_Longhouse")
    town.mesh(ICE_BUILD + "Snowy_Farm", 3700.0, 2400.0, yaw=160.0, size=1700.0, folder="Landmark")
    cliffs = [ICE + "/Env_Ice_Cliffs/StaticMesh/SM_Env_Ice_Cliffs_CliffWall_0%s" % k for k in ("1a", "2a", "3a")]
    for side in (-1, 1):
        for index in range(4):
            town.mesh(cliffs[index % 3], 4200.0 + index * 1800.0, side * (4300.0 + index * 300.0), yaw=90.0 * side + 180.0, height=2600.0 + index * 300.0, folder="Backdrop")
    town.ring([FOREST + "/SM_Pine", FOREST + "/SM_Pine_2"], 5200.0, 22, (800.0, 1200.0), "Trees", seed=503, start=-115.0, end=-45.0)
    town.ring([FOREST + "/SM_Pine", FOREST + "/SM_Pine_2"], 5200.0, 22, (800.0, 1200.0), "Trees", seed=509, start=45.0, end=115.0)
    town.scatter([DUNGEON + "/container/SM_PROP_barrel_dungeon_01", DUNGEON + "/container/SM_PROP_crate_dungeon_01", DUNGEON + "/container/SM_PROP_sack_dungeon_01", MISC + "SM_Exo_Hay"],
                 [(2500.0, -900.0), (2600.0, 900.0), (2300.0, -2300.0), (2400.0, 2300.0), (2900.0, 300.0)], (160.0, 240.0), "Docks", seed=521)
    town.fx(SMOKE, 3800.0, -2300.0, z=900.0, scale=2.0)
    # Market: small Viking houses, a brazier at each.
    # 시장: 작은 바이킹 집과 화로입니다.
    sizes = {0: 1000.0, 3: 920.0, 1: 920.0, 4: 880.0, 2: 860.0, 5: 880.0, 6: 860.0}
    homes = [ICE_BUILD + "Viking_House_A", ICE_BUILD + "Village_Low_Poly"]
    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, [(homes[slot % 2], 470.0, 0.0, {"size": sizes[slot], "yaw": 90.0})],
                                                                                     banner=ICE_FLAGS[slot % 6], lamp=DUNGEON + "/light/SM_PROP_brazier_dungeon_01", lamp_height=170.0, lamp_color=(255, 160, 90), fire=True),
           ["viking", "barbarian", "dwarf", "viking", "warrior", "barbarian", "viking"])
    gate_exit(town, BEAM, post_height=640.0, post_options={"pitch": 90.0}, flag=ICE_FLAGS[2], torch=TORCH, light=(255, 160, 90))
    return close(town, key, "viking")


def moonlight():
    key = "Moonlight"
    town = L.Town(key, "Town.Theme.Moonlight", "Town_Moonlight").open()
    # Silver-blue full moon over the ruins of a giant statue; the market lives in the old vaults.
    # 거대 석상 유적 위로 은청색 보름달이 뜨고 시장은 옛 궁륭 안에 있습니다.
    town.lighting(-38.0, -60.0, 1.6, (175, 205, 255), sky_intensity=1.0, sky_lower=(0.03, 0.05, 0.1), fog_density=0.02, fog_color=(0.2, 0.28, 0.45),
                  fog_falloff=0.18, fog_start=3000.0, exposure=4.0, saturation=1.0, temperature=8600.0, gain=(0.92, 0.98, 1.1), bloom=1.2, vignette=0.5,
                  clouds=False, rayleigh=(0.04, 0.07, 0.16))
    grass = L.ground_instance("MI_Ground_MoonGrass", T["dark_grass"], (0.42, 0.52, 0.62), tiling=450.0, macro=0.6)
    stone = L.ground_instance("MI_Ground_MoonStone", T["flagstone"], (0.62, 0.66, 0.78), tiling=260.0, macro=0.8)
    pool = pond_instance("MI_Ground_MoonPool", (0.3, 0.42, 0.62), (0.12, 0.18, 0.32))
    base_grounds(town, key, grass, stone, stone)
    silver = (170, 200, 255)
    # Landmark: the colossal statue on its rock, a moon pool at its feet, broken arches around it.
    # 랜드마크: 바위 위 거대 석상과 발치의 달빛 연못, 둘레의 무너진 아치입니다.
    town.patch(pool, 3000.0, 0.0, 1100.0, z=2.0, label=key + "_MoonPool")
    town.mesh(RUINS + "Statue01", 3300.0, 0.0, yaw=180.0, height=2300.0, folder="Landmark", center=True, label=key + "_Statue")
    town.light(3000.0, 0.0, 1400.0, silver, intensity=60.0, radius=3000.0)
    for index, (x, y, yaw) in enumerate(((2600.0, -2300.0, 40.0), (2700.0, 2300.0, -40.0), (4200.0, -1600.0, 80.0), (4200.0, 1600.0, -80.0))):
        town.mesh(RUINS + "EX_CraggyArch_Arch_001", x, y, yaw=yaw, size=1300.0, folder="Ruins")
    for index, (x, y) in enumerate(ring_points((400.0, 0.0), 3000.0, 12, start=-140.0, end=140.0, seed=541)):
        town.mesh(RUINS + ("Ex_Pillar_001" if index % 3 else "Ex_Walls_Pillar_002"), x, y, yaw=index * 30.0, height=500.0 + (index % 4) * 180.0, folder="Ruins")
    town.scatter([RUINS + "Env_RockyRuins_Statue01gibA", RUINS + "Env_RockyRuins_Statue01gibB", RUINS + "Env_RockyRuins_Statue01gibC"], [(2200.0, -800.0), (2300.0, 900.0), (3300.0, -1300.0), (3400.0, 1300.0)], (260.0, 420.0), "Ruins", seed=547)
    grove(town, DEAD_TREES, ring_points((400.0, 0.0), 5200.0, 16, start=-125.0, end=125.0, seed=557), (900.0, 1300.0), "Trees", seed=563)
    town.ring([FOREST + "/SM_Rock_Cliff", FOREST + "/SM_Rock_Cliff_3"], 7400.0, 16, (2000.0, 2800.0), "Backdrop", material=cliff_tint("MI_Moon_Cliff", (0.36, 0.4, 0.5), (0.25, 0.3, 0.38)), seed=569, start=-110.0, end=110.0)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara", 3000.0, 0.0, z=0.0, scale=4.0)
    # Market: stalls tucked into ruined vaults, candles in each.
    # 시장: 무너진 궁륭 안에 들인 가판과 촛불입니다.
    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, [(RUINS + "Ex_Walls_Vault_001", 300.0, 0.0, {"size": 620.0, "yaw": 90.0})],
                                                                                     banner=FLAG % (4 + slot % 6), lamp=DMV + "/SM_CandleStand_01", lamp_height=200.0, lamp_color=silver, glow=silver),
           ["hooded", "adventure1_2", "adventure2_2", "adventure3_2", "knight", "adventure4_2", "adventure5_2"])
    gate_exit(town, RUINS + "Ex_Pillar_001", post_height=700.0, flag=FLAG % 7, light=silver)
    return close(town, key, "hooded")


def water_city():
    key = "WaterCity"
    town = L.Town(key, "Town.Theme.WaterCity", "Town_WaterCity").open()
    # Bright afternoon over a lagoon town: houses on stilts linked by arched bridges.
    # 석호 마을의 밝은 오후이며 기둥 위 집들을 아치 다리가 잇습니다.
    town.lighting(-40.0, 150.0, 5.8, (255, 244, 225), sky_intensity=1.6, sky_lower=(0.1, 0.12, 0.14), fog_density=0.01, fog_color=(0.7, 0.82, 0.95),
                  fog_falloff=0.1, fog_start=6000.0, exposure=2.5, saturation=1.12, temperature=6300.0, bloom=0.9, vignette=0.3)
    lagoon = pond_instance("MI_Ground_Lagoon2", (0.08, 0.32, 0.62), (0.01, 0.06, 0.14))
    deck = L.ground_instance("MI_Ground_CityDeck", T["flagstone"], (0.95, 0.86, 0.72), tiling=240.0, macro=0.85)
    town.ground(lagoon, size=36000.0)
    town.patch(deck, 150.0, 0.0, 1100.0, label=key + "_Plaza")
    town.strip(deck, -2600.0, 250.0, 2600.0, 440.0, label=key + "_ExitRoad")
    # Landmark: the town hall on its own island, reached by a long bridge.
    # 랜드마크: 섬 위 시청이며 긴 다리로 건너갑니다.
    town.patch(deck, 3500.0, 0.0, 1200.0, z=1.0, label=key + "_HallIsland")
    town.mesh(L.CROPOUT + "/Building/SM_TownHall", 3600.0, 0.0, yaw=180.0, height=1500.0, folder="Landmark", label=key + "_TownHall")
    # Causeway to the hall island and rails of posts along it.
    # 섬 시청으로 가는 둑길과 그 옆 말뚝입니다.
    town.strip(deck, 2400.0, 0.0, 1400.0, 360.0, z=1.5, label=key + "_Causeway")
    for index in range(6):
        for side in (-1, 1):
            town.mesh(BEAM, 1800.0 + index * 240.0, side * 200.0, pitch=90.0, size=160.0, folder="Bridges")
    for x, y, r in ((2700.0, -2700.0, 700.0), (2800.0, 2700.0, 700.0), (-1700.0, -2900.0, 600.0), (-1800.0, 3000.0, 600.0)):
        town.patch(deck, x, y, r, z=1.0)
        town.mesh(HOUSE, x, y, yaw=x * 0.05, size=900.0, folder="Houses")
    town.ring([FOREST + "/SM_Poplar_Tree", FOREST + "/SM_Poplar_Tree_2"], 6800.0, 20, (700.0, 900.0), "Trees", seed=613, start=-115.0, end=115.0)
    # Market: stilt houses over the water, each joined to the plaza by a bridge.
    # 시장: 물 위 기둥 집이며 저마다 다리로 광장에 이어집니다.
    sizes = {0: 700.0, 3: 620.0, 1: 620.0, 4: 580.0, 2: 560.0, 5: 580.0, 6: 560.0}

    def stilt(slot, x, y, facing, keeper, side):
        town.patch(deck, *town.offset(x, y, facing, -200.0, 0.0), 560.0, z=1.5)
        bx, by = town.offset(x, y, facing, 560.0, 0.0)
        town.strip(deck, bx, by, 600.0, 300.0, yaw=facing, z=1.5)
        return build_shop(town, slot, x, y, facing, keeper, side, [(HOUSE, 470.0, 0.0, {"size": sizes[slot], "z": 60.0})],
                          banner=FLAG % (4 + slot % 6), lamp=LAMP2, lamp_color=(255, 210, 150))

    market(town, stilt, ["adventure1_1", "adventure2_1", "adventure3_1", "adventure4_1", "adventure5_1", "adventure2_2", "knight"])
    gate_exit(town, BEAM, post_height=620.0, post_options={"pitch": 90.0}, flag=FLAG % 5, torch=LAMP2, light=(255, 210, 150))
    return close(town, key, "adventure2_3")


def cat_town():
    key = "Cat"
    town = L.Town(key, "Town.Theme.Cat", "Town_Cat").open()
    # Lazy golden afternoon; a colossal cat naps behind the market and cats lounge on every roof.
    # 나른한 황금빛 오후이며 시장 뒤에 거대한 고양이가 자고 지붕마다 고양이가 누워 있습니다.
    town.lighting(-30.0, 160.0, 5.2, (255, 225, 185), sky_intensity=1.5, sky_lower=(0.12, 0.1, 0.08), fog_density=0.012, fog_color=(0.95, 0.8, 0.65),
                  fog_falloff=0.12, fog_start=5000.0, exposure=2.6, saturation=1.12, temperature=5800.0, gain=(1.04, 1.0, 0.94), bloom=0.9, vignette=0.35)
    grass = L.ground_instance("MI_Ground_CatGrass", T["grass"], (0.95, 1.0, 0.6), tiling=450.0, macro=0.75)
    stone = L.ground_instance("MI_Ground_CatCobble", T["flagstone"], (1.0, 0.9, 0.8), tiling=250.0, macro=0.85)
    base_grounds(town, key, grass, stone, stone)
    # Landmark: the giant cat curled on a cushion of hay.
    # 랜드마크: 건초 방석 위에 몸을 만 거대 고양이입니다.
    town.scatter([MISC + "SM_Exo_Hay"], [(3700.0, -500.0), (3700.0, 500.0), (4200.0, 0.0)], (900.0, 1100.0), "Landmark", seed=631)
    creature_height(town, "cat", 3700.0, 0.0, 200.0, 1700.0, folder="Landmark")
    for index, (x, y, facing) in enumerate(((2400.0, -800.0, 150.0), (2500.0, 900.0, 220.0), (-300.0, 900.0, 300.0), (600.0, -900.0, 60.0), (2200.0, 2600.0, 200.0), (2300.0, -2600.0, 160.0))):
        creature_height(town, "cat", x, y, facing, 90.0, start=index * 0.37)
    town.scatter([DUNGEON + "/container/SM_PROP_barrel_dungeon_01", DUNGEON + "/container/SM_PROP_sack_dungeon_02", DUNGEON + "/container/SM_PROP_crate_dungeon_01"],
                 [(2600.0, -1700.0), (2700.0, 1700.0), (900.0, -2700.0), (900.0, 2700.0)], (160.0, 220.0), "Props", seed=641)
    town.ring([FOREST + "/SM_Oak_Tree", FOREST + "/SM_Oak_Tree_2"], 5600.0, 22, (800.0, 1000.0), "Trees", seed=643, start=-120.0, end=120.0)
    town.scatter([FOREST + "/SM_Flower", FOREST + "/SM_Red_Flower", FOREST + "/SM_Pink_Flower"], ring_points((300.0, 0.0), 2700.0, 26, start=-150.0, end=150.0, seed=647), (120.0, 180.0), "Plants", seed=653)
    # Market: cottages with a cat sunning on each roof.
    # 시장: 지붕마다 고양이가 볕을 쬐는 오두막입니다.
    sizes = {0: 720.0, 3: 620.0, 1: 620.0, 4: 580.0, 2: 560.0, 5: 580.0, 6: 560.0}

    def cottage(slot, x, y, facing, keeper, side):
        shop = build_shop(town, slot, x, y, facing, keeper, side, [(HOUSE, 440.0, 0.0, {"size": sizes[slot]})], banner=FLAG % (4 + slot % 6), lamp=LAMP2, lamp_color=(255, 200, 140))
        hx, hy = town.offset(x, y, facing, -440.0, 0.0)
        creature_height(town, "cat", hx, hy, facing + 90.0, 80.0, z=sizes[slot] * 0.62, start=slot * 0.5)
        return shop

    market(town, cottage, ["adventure1_1", "adventure2_1", "adventure3_1", "adventure4_1", "adventure5_1", "adventure1_2", "adventure3_2"])
    gate_exit(town, BEAM, post_height=600.0, post_options={"pitch": 90.0}, flag=FLAG % 6, torch=LAMP2, light=(255, 200, 140))
    return close(town, key, "adventure2_3")


def caravan():
    key = "Caravan"
    town = L.Town(key, "Town.Theme.Caravan", "Town_Caravan").open()
    # Dusty gold steppe at sunset; wagons circled around a campfire under striped canopies.
    # 해질녘 먼지 낀 황금 초원이며 줄무늬 차양 아래 마차들이 모닥불을 둘러쌉니다.
    town.lighting(-14.0, 175.0, 4.2, (255, 190, 130), sky_intensity=1.3, sky_lower=(0.14, 0.09, 0.05), fog_density=0.014, fog_color=(0.95, 0.7, 0.45),
                  fog_falloff=0.12, fog_start=5000.0, exposure=3.5, saturation=1.05, temperature=6000.0, gain=(1.02, 0.98, 0.92), bloom=1.0, vignette=0.4)
    steppe = L.ground_instance("MI_Ground_Steppe", T["grass_yellow"], (1.0, 0.88, 0.6), tiling=500.0, macro=0.7)
    trail = L.ground_instance("MI_Ground_Trail2", T["dirt"], (1.0, 0.9, 0.74), tiling=320.0, macro=0.8)
    base_grounds(town, key, steppe, trail, trail)
    # Landmark: the caravan master's great tent of tarps on poles with banners, campfire before it.
    # 랜드마크: 기둥에 천을 씌운 상단주의 큰 천막과 깃발, 그 앞의 모닥불입니다.
    for dx, dy in ((-500.0, -700.0), (-500.0, 700.0), (500.0, -700.0), (500.0, 700.0), (0.0, 0.0)):
        town.mesh(BEAM, 3800.0 + dx, dy, pitch=90.0, size=1300.0 if dx or dy else 1700.0, folder="Landmark")
    town.mesh(TARP, 3800.0, -380.0, yaw=0.0, stretch=(6.0, 5.0, 2.0), z=900.0, roll=-18.0, folder="Landmark", ground=False, label=key + "_GreatTent")
    town.mesh(TARP, 3800.0, 380.0, yaw=180.0, stretch=(6.0, 5.0, 2.0), z=900.0, roll=-18.0, folder="Landmark", ground=False)
    for index in range(3):
        town.mesh(FLAG % (4 + index), 3300.0, -600.0 + index * 600.0, yaw=180.0, height=600.0, z=700.0, folder="Landmark", ground=False)
    town.mesh(DUNGEON + "/light/SM_PROP_campfire_dungeon_01", 2700.0, 0.0, size=500.0, folder="Landmark")
    town.fx(FIRE, 2700.0, 0.0, z=40.0, scale=2.5)
    town.light(2700.0, 0.0, 300.0, (255, 150, 70), intensity=60.0, radius=2200.0)
    for index, (x, y) in enumerate(ring_points((800.0, 0.0), 3100.0, 14, start=-150.0, end=150.0, seed=661)):
        town.mesh(CARTS[index % 3], x, y, yaw=math.degrees(math.atan2(y, x - 800.0)) + 90.0, size=520.0, folder="Wagons")
    town.scatter([DUNGEON + "/container/SM_PROP_sack_dungeon_0%d" % i for i in (1, 2, 4)] + [DUNGEON + "/container/SM_PROP_barrel_dungeon_02", DUNGEON + "/container/SM_PROP_crate_dungeon_01"],
                 ring_points((800.0, 0.0), 2700.0, 16, start=-150.0, end=150.0, seed=673), (130.0, 200.0), "Cargo", seed=677)
    town.ring([FOREST + "/SM_Birch_Tree", FOREST + "/SM_Birch_Tree_2"], 6800.0, 14, (800.0, 1100.0), "Trees", seed=683, start=-110.0, end=110.0)
    # Market: covered wagons with a tarp canopy over each counter.
    # 시장: 계산대 위에 천 차양을 친 덮개 마차입니다.

    def wagon_parts(slot):
        return [(CARTS[slot % 2], 380.0, 0.0, {"size": 520.0, "yaw": 90.0}), (TARP, 220.0, 0.0, {"stretch": (2.4, 3.0, 1.0), "z": 330.0, "pitch": -12.0, "ground": False})]

    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, wagon_parts(slot), banner=FLAG % (4 + slot % 6), lamp=LAMP, lamp_color=(255, 180, 110)),
           ["adventure1_1", "dwarf", "adventure2_1", "adventure3_1", "hooded", "adventure4_1", "adventure5_1"])
    gate_exit(town, BEAM, post_height=600.0, post_options={"pitch": 90.0}, flag=FLAG % 8, torch=LAMP, light=(255, 180, 110))
    return close(town, key, "adventure2_3")


def festival():
    key = "Festival"
    town = L.Town(key, "Town.Theme.Festival", "Town_Festival").open()
    # Festival evening: warm lantern light, flag garlands strung across the square, a maypole in the middle of the meadow.
    # 축제 저녁: 따뜻한 등불과 광장을 가로지른 깃발 줄, 풀밭 가운데의 오월 기둥입니다.
    town.lighting(-10.0, 200.0, 3.4, (255, 170, 140), sky_intensity=1.2, sky_lower=(0.12, 0.06, 0.1), fog_density=0.014, fog_color=(0.85, 0.5, 0.55),
                  fog_falloff=0.12, fog_start=4500.0, exposure=3.2, saturation=1.2, temperature=5600.0, gain=(1.04, 0.96, 1.0), bloom=1.3, vignette=0.35)
    grass = L.ground_instance("MI_Ground_FestivalGrass", T["grass"], (0.85, 1.0, 0.6), tiling=450.0, macro=0.75)
    square = L.ground_instance("MI_Ground_FestivalSquare", T["flagstone"], (1.0, 0.88, 0.82), tiling=240.0, macro=0.85)
    base_grounds(town, key, grass, square, square)
    # Landmark: the maypole hung with banners, ringed by lantern posts and a small stage.
    # 랜드마크: 깃발을 단 오월 기둥과 둘레의 등불 기둥, 작은 무대입니다.
    pole = town.mesh(BEAM, 3300.0, 0.0, pitch=90.0, size=2600.0, folder="Landmark", label=key + "_Maypole")
    for index in range(8):
        angle = index * 45.0
        town.mesh(FLAG % (1 + index % 9), 3300.0 + math.cos(math.radians(angle)) * 160.0, math.sin(math.radians(angle)) * 160.0, yaw=angle, height=700.0, z=1500.0, folder="Landmark", ground=False)
    for index, (x, y) in enumerate(ring_points((3300.0, 0.0), 900.0, 8, seed=701, jitter=0.0)):
        town.mesh(LAMP2, x, y, height=320.0, folder="Landmark")
        town.light(x, y, 340.0, ((255, 190, 120), (255, 140, 180), (160, 200, 255))[index % 3], intensity=30.0, radius=1100.0)
    town.mesh(DUNGEON + "/construct/SM_PROP_platform_dungeon", 4300.0, 0.0, yaw=90.0, size=1200.0, folder="Landmark")
    # Flag garlands: a ring of tall banner poles around the plaza.
    # 깃발 줄: 광장을 두르는 높은 깃발 기둥입니다.
    for index, (x, y) in enumerate(ring_points((150.0, 0.0), 1250.0, 10, start=-150.0, end=150.0, seed=703, jitter=0.0)):
        town.mesh(FLAG % (1 + index % 9), x, y, yaw=math.degrees(math.atan2(y, x - 150.0)), height=520.0, folder="Garlands")
    town.scatter([DUNGEON + "/container/SM_PROP_barrel_dungeon_01", DUNGEON + "/furniture/SM_PROP_table_dungeon_02", DUNGEON + "/container/SM_PROP_sack_dungeon_02"],
                 [(2400.0, -1000.0), (2400.0, 1000.0), (700.0, -2700.0), (700.0, 2700.0)], (200.0, 300.0), "Props", seed=709)
    town.ring([FOREST + "/SM_Oak_Tree", FOREST + "/SM_Poplar_Tree"], 5600.0, 22, (700.0, 1000.0), "Trees", seed=719, start=-120.0, end=120.0)
    # Market: houses with bunting and lanterns.
    # 시장: 깃발 장식과 등불을 단 집입니다.
    sizes = {0: 720.0, 3: 620.0, 1: 620.0, 4: 580.0, 2: 560.0, 5: 580.0, 6: 560.0}
    market(town, lambda slot, x, y, facing, keeper, side: build_shop(town, slot, x, y, facing, keeper, side, [(HOUSE, 440.0, 0.0, {"size": sizes[slot]})],
                                                                                     banner=FLAG % (1 + slot % 9), lamp=LAMP2, lamp_color=((255, 190, 120), (255, 140, 180), (160, 200, 255))[slot % 3]),
           ["adventure1_1", "adventure2_2", "adventure3_1", "adventure4_2", "adventure5_1", "adventure1_2", "adventure3_2"])
    gate_exit(town, BEAM, post_height=620.0, post_options={"pitch": 90.0}, flag=FLAG % 9, torch=LAMP2, light=(255, 190, 120))
    return close(town, key, "adventure2_3")


RECIPES = {
    "SkyIsland": sky_island, "Bamboo": bamboo, "Glacier": glacier, "CherryBlossom": cherry_blossom,
    "SaltLake": salt_lake, "OrcTribe": orc_tribe, "Skeleton": skeleton, "Giant": giant, "Crystal": crystal, "Vampire": vampire, "Spider": spider,
    "KnightFortress": knight_fortress, "TreasureChest": treasure_chest, "MagicSchool": magic_school, "DragonBones": dragon_bones, "GoblinJunk": goblin_junk,
    "PirateHarbor": viking_harbor, "Moonlight": moonlight, "WaterCity": water_city, "Cat": cat_town, "Caravan": caravan, "Festival": festival,
}
