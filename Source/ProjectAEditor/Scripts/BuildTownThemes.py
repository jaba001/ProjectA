import sys
import math
import importlib
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import TownThemeLib as L
importlib.reload(L)
from TownThemeLib import vec, CROPOUT, DUNGEON, DMV, ICE, KOBO, BIOMS, FOREST, LOWPOLY

# Editor recipes that bake each themed town level; run one town at a time through the Unreal MCP or the editor Python console.
# 테마 마을 레벨을 굽는 에디터 레시피이며 Unreal MCP나 에디터 Python 콘솔에서 마을 하나씩 실행합니다.
# Rebuilding replaces only actors under the Generated outliner folder, so hand edits outside it stay.
# 다시 굽기는 아웃라이너 Generated 폴더 아래 액터만 교체하므로 그 밖의 직접 수정은 유지됩니다.

T = {
    "grass": BIOMS + "/Biom_Green/Textures/T_Grass",
    "grass_yellow": BIOMS + "/Biom_Desert/Textures/T_Grass_Yellow",
    "dirt": "/Game/Orasot_Bundle/LowPolyForestVol2/Textures/T_Dirt_basecolor",
    "sand": BIOMS + "/Biom_Desert/Textures/T_Sand",
    "gravel": BIOMS + "/Biom_Dark/Textures/T_Gravel",
    "dark_grass": BIOMS + "/Biom_Dark/Textures/T_Grass",
    "red_grass": BIOMS + "/Biom_Red/Textures/T_Red_Grass_1",
    "rock": BIOMS + "/Biom_Dark/Textures/T_Rock_base",
    "flagstone": "/Game/Dungeon_Modular_V1/Textures/T_Floor_Flagstone_01_D",
    "basalt": "/Game/__AoeVFX/_GenericSource/Texture/T_Vfx_Stuff_Rock_Basalt_D1",
}
WATER = BIOMS + "/Global/StaticMeshes/SM_Water_Plane"
HOUSE = CROPOUT + "/Building/SM_House_04"
TOWNHALL = CROPOUT + "/Building/SM_TownHall"
FLAG = DUNGEON + "/fabrics/SM_PROP_flag_dungeon_0%d"
HAY = "/Game/InfinityBladeIceLands/Environments/Misc/Exo_Deco01/StaticMesh/SM_Exo_Hay"
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
SMOKE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"
BEAM = DUNGEON + "/construct/SM_PROP_beam_wood_dungeon_03"


def clear_legacy(level):
    # One-time step for a migrated town that is being redesigned: removes every actor outside Generated (the old hand-built layout).
    # 다시 디자인하는 이관 마을의 1회성 단계이며 Generated 밖의 모든 액터(이전 수작업 배치)를 지웁니다.
    require_level = L.LEVEL_DIR + "/" + level
    L.require(L.LEVELS.load_level(require_level), "Could not load " + require_level)
    removed = 0
    for actor in L.ACTORS.get_all_level_actors():
        if str(actor.get_folder_path()).split("/")[0] != L.GENERATED and not isinstance(actor, (unreal.WorldSettings, unreal.Brush)):
            L.ACTORS.destroy_actor(actor)
            removed += 1
    L.LEVELS.save_current_level()
    return removed


def field(town, x0, y0, columns, rows, path, tile=600.0, yaw=0.0, height_scale=1.0, folder="Fields"):
    # Grid of crop tiles; slight per-tile yaw flips hide repetition.
    # 작물 타일 격자이며 타일마다 방향을 뒤집어 반복을 숨깁니다.
    for column in range(columns):
        for row in range(rows):
            x, y = town.offset(x0, y0, yaw, column * tile, row * tile)
            flip = 180.0 if (column * 7 + row * 3) % 2 else 0.0
            actor = town.mesh(path, x, y, yaw=yaw + flip, size=tile * 1.02, folder=folder, center=True)
            scale = actor.get_actor_scale3d()
            jitter = 0.8 + 0.4 * (((column * 73856093) ^ (row * 19349663)) % 101) / 100.0
            actor.set_actor_scale3d(vec(scale.x, scale.y, scale.z * height_scale * jitter))


def fence_line(town, x0, y0, x1, y1, path=FOREST + "/SM_Fence_Full", segment=230.0, folder="Fences"):
    import math
    length = math.hypot(x1 - x0, y1 - y0)
    count = max(int(length / segment), 1)
    yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
    for index in range(count):
        t = (index + 0.5) / count
        town.mesh(path, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, yaw=yaw, size=segment * 1.02, folder=folder, center=True)


def frontage_shop(town, slot, x, y, facing, keeper, backdrop, banner=None, extras=(), keeper_side=-1.0, counter_size=260.0, cloth=L.DUNGEON + "/fabrics/SM_PROP_rug_table_01", counter=L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", max_height=560.0):
    # A shop is a building frontage (backdrop meshes placed behind the counter) + the slot's stall + its keeper.
    # 상점은 건물 정면(계산대 뒤에 놓는 배경 메시) + 슬롯 가판대 + 상인으로 이뤄집니다.
    # backdrop: [(path, size, depth_behind, lateral, yaw_offset)], extras: same tuple for props placed around.
    # backdrop: [(경로, 크기, 뒤로 거리, 옆 거리, 방향 보정)], extras도 같은 형식의 주변 소품입니다.
    actors = []
    for path, size, depth, lateral, yaw_offset in list(backdrop) + list(extras):
        px, py = town.offset(x, y, facing, -depth, lateral)
        actors.append(town.mesh(path, px, py, yaw=facing + yaw_offset, size=size, folder="Shops/Slot%d" % slot, center=True))
    actors += town.stall(slot, x, y, facing, banner=banner, counter_size=counter_size, cloth=cloth, counter=counter)
    return town.shop(slot, actors, facing, keeper, keeper_offset=150.0, keeper_side=keeper_side * (counter_size * 0.5 + 90.0), max_height=max_height)


def wheat_field():
    town = L.Town("WheatField", "Town.Theme.Basic", "Town_WheatField").open()
    # Golden hour: low warm sun behind the market so long shadows run toward the camera.
    # 황금빛 해질녘: 낮고 따뜻한 해가 시장 뒤에서 비춰 긴 그림자가 카메라 쪽으로 드리웁니다.
    town.lighting(-26.0, 150.0, 5.5, (255, 204, 140), sky_intensity=1.6, sky_lower=(0.12, 0.09, 0.05), fog_density=0.012, fog_color=(1.0, 0.74, 0.46),
                  fog_falloff=0.15, fog_start=6000.0, exposure=3.0, saturation=1.12, contrast=1.05, gain=(1.04, 1.0, 0.92), temperature=5700.0, bloom=0.8, vignette=0.35)
    grass = L.ground_instance("MI_Ground_WheatMeadow", T["grass"], (1.25, 1.1, 0.55), tiling=500.0, macro=0.75)
    dirt = L.ground_instance("MI_Ground_FarmDirt", T["dirt"], (0.95, 0.78, 0.55), tiling=350.0, macro=0.8)
    square = L.ground_instance("MI_Ground_WarmFlagstone", T["flagstone"], (1.15, 0.98, 0.78), tiling=260.0, macro=0.85)
    town.ground(grass, size=36000.0)
    town.patch(square, 100.0, 0.0, 1150.0, label="WheatField_Plaza")
    town.strip(dirt, -2500.0, 250.0, 2600.0, 460.0, yaw=-4.0, label="WheatField_ExitRoad")
    town.strip(dirt, 2600.0, -700.0, 1800.0, 380.0, yaw=-20.0, label="WheatField_MillRoad")

    # Landmark: big watermill on a stream behind the market, with the granary tower beside it.
    # 랜드마크: 시장 뒤 개울가의 큰 물레방앗간과 곁의 곡물창고 탑입니다.
    # Still pool as a glossy ground tint; the Kobo water material shows its tiling grid on flat patches.
    # 잔잔한 못을 광택 지면 틴트로 표현하며 Kobo 물 머티리얼은 평면 패치에서 타일 격자가 보입니다.
    water = L.ground_instance("MI_Ground_OasisPool", T["sand"], (0.1, 0.42, 0.5), tiling=900.0, macro=0.45, roughness=0.04, emissive=(0.01, 0.05, 0.06), flow=(8.0, 3.0), macro_tiling=1600.0)
    town.mesh(WATER, 3900.0, 0.0, yaw=90.0, stretch=(80.0, 5.0, 1.0), z=6.0, folder="Landmark", ground=False, center=True, material=water)
    town.mesh(HOUSE, 4650.0, -900.0, yaw=180.0, size=1250.0, folder="Landmark", label="WheatField_Watermill")
    town.mesh(DUNGEON + "/construct/SM_PROP_waterwheel_dungeon_01", 3950.0, -1000.0, yaw=0.0, height=1000.0, z=-160.0, folder="Landmark")
    town.mesh(TOWNHALL, 2900.0, 2300.0, yaw=180.0, height=1300.0, folder="Landmark", label="WheatField_Windmill")
    # No windmill mesh exists in the project, so crossed beam sails on the tower stand in for one.
    # 프로젝트에 풍차 메시가 없어 탑에 교차한 들보 날개를 달아 풍차를 대신합니다.
    for pitch in (40.0, -50.0):
        town.mesh(BEAM, 2480.0, 2300.0, yaw=90.0, pitch=pitch, size=1300.0, z=1000.0, folder="Landmark", ground=False)
    town.fx(SMOKE, 4650.0, -1000.0, z=1150.0)

    # Golden wheat all around: block fields ring the village and fill the horizon.
    # 사방의 황금 밀밭: 블록 밭이 마을을 두르고 지평선을 채웁니다.
    ripe = CROPOUT + "/Crops/SM_Crop_Wheat_02"
    field(town, 5200.0, -7400.0, 6, 25, ripe, tile=560.0, height_scale=1.4)
    field(town, -1600.0, -8400.0, 12, 10, ripe, tile=560.0, height_scale=1.4)
    field(town, -1600.0, 3000.0, 12, 10, ripe, tile=560.0, height_scale=1.4)
    field(town, -8400.0, -5400.0, 8, 7, ripe, tile=560.0, height_scale=1.4)
    field(town, -8400.0, 1600.0, 8, 7, ripe, tile=560.0, height_scale=1.4)
    field(town, 1900.0, -3500.0, 3, 1, CROPOUT + "/Crops/SM_Crop_Pumpkin_03", tile=420.0)
    field(town, 1300.0, 3200.0, 2, 1, CROPOUT + "/Crops/SM_Crop_Corn_03", tile=420.0)
    fence_line(town, -1700.0, -2950.0, 3000.0, -2950.0)
    fence_line(town, -1700.0, 2950.0, 3000.0, 2950.0)
    town.scatter([HAY], [(800.0, -3700.0), (2600.0, 3900.0), (-2600.0, -3400.0), (-3600.0, 3600.0), (5600.0, 3800.0), (-800.0, 4300.0)], (240.0, 320.0), "Fields")
    town.ring([FOREST + "/SM_Poplar_Tree", FOREST + "/SM_Poplar_Tree_2"], 7600.0, 24, (430.0, 560.0), "Trees", seed=3, start=-75.0, end=75.0)
    town.scatter([FOREST + "/SM_Oak_Tree", FOREST + "/SM_Oak_Tree_2"], [(2500.0, -2500.0), (5300.0, -2400.0), (-2000.0, -2700.0), (-2100.0, 2700.0), (5300.0, 2300.0)], (520.0, 680.0), "Trees", seed=5)
    town.scatter([FOREST + "/SM_Bush", FOREST + "/SM_Bush_2", FOREST + "/SM_Flower", FOREST + "/SM_Red_Flower"], [(-1500.0 + i * 500.0, -2780.0) for i in range(9)] + [(-1500.0 + i * 500.0, 2780.0) for i in range(9)], (110.0, 180.0), "Plants", seed=7)

    # Market: three frontages face the camera, the wings face each other across the plaza.
    # 시장: 세 정면은 카메라를, 양 날개는 광장을 사이에 두고 서로 마주봅니다.
    house = lambda size=620.0, depth=420.0, lateral=0.0, yaw=0.0: (HOUSE, size, depth, lateral, yaw)
    forge_extras = [(L.ICE + "/EX_Env_Ice_Artifacts/StaticMesh/SM_Exo_Anvil", 170.0, -60.0, 330.0, 90.0), (DUNGEON + "/light/SM_PROP_campfire_dungeon_01", 150.0, 0.0, -340.0, 0.0), (DUNGEON + "/light/SM_PROP_logpile_dungeon", 160.0, 260.0, -420.0, 0.0)]
    frontage_shop(town, 0, 1500.0, 0.0, 180.0, "dwarf", [house(720.0, 450.0)], extras=forge_extras, keeper_side=1.0)
    px, py = town.offset(1500.0, 0.0, 180.0, 0.0, -340.0)
    town.fx(FIRE, px, py, z=25.0)
    frontage_shop(town, 3, 1350.0, -1500.0, 180.0, "knight", [house(600.0, 420.0, 0.0, 15.0)], banner=FLAG % 4)
    frontage_shop(town, 1, 1350.0, 1500.0, 180.0, "viking", [house(600.0, 420.0, 0.0, -15.0)], banner=FLAG % 5, keeper_side=1.0)
    frontage_shop(town, 4, 250.0, -1750.0, 115.0, "adventure4_1", [house(560.0, 400.0)], banner=FLAG % 6)
    frontage_shop(town, 2, -1050.0, -1550.0, 125.0, "adventure3_1", [house(540.0, 400.0, 0.0, 10.0)], banner=FLAG % 7)
    frontage_shop(town, 5, 250.0, 1750.0, -115.0, "adventure2_1", [house(560.0, 400.0)], banner=FLAG % 8, keeper_side=1.0)
    frontage_shop(town, 6, -1050.0, 1550.0, -125.0, "adventure5_1", [house(540.0, 400.0, 0.0, -10.0)], banner=FLAG % 9, keeper_side=1.0)

    # Plaza: well, harvest cart and sacks; the quest giver stands by the notice stand.
    # 광장: 우물·수확 수레·자루가 있고 의뢰인은 게시대 옆에 섭니다.
    town.mesh(DUNGEON + "/construct/SM_PROP_well_dungeon_01", 250.0, 350.0, size=300.0, folder="Plaza")
    town.mesh(DUNGEON + "/carts/SM_PROP_cart_dungeon_02", 650.0, 800.0, yaw=30.0, size=360.0, folder="Plaza")
    town.scatter([DUNGEON + "/container/SM_PROP_sack_dungeon_0%d" % i for i in (1, 2, 4)], [(780.0, 560.0), (870.0, 660.0), (520.0, 1020.0)], (90.0, 120.0), "Plaza")
    town.scatter([HAY], [(-600.0, 900.0)], (200.0, 200.0), "Plaza")
    town.quest(-450.0, -450.0, 200.0, keeper="hooded")

    # Exit: the dirt road leaves through a wooden gate toward the camera side.
    # 출구: 흙길이 나무 문을 지나 카메라 쪽으로 빠져나갑니다.
    gate = [town.mesh(BEAM, -1450.0, -200.0, pitch=90.0, size=560.0, folder="Exit"),
            town.mesh(BEAM, -1450.0, 700.0, pitch=90.0, size=560.0, folder="Exit"),
            town.mesh(BEAM, -1450.0, 250.0, yaw=90.0, size=1100.0, z=540.0, folder="Exit", ground=False),
            town.mesh(FLAG % 3, -1420.0, 250.0, yaw=90.0, height=360.0, z=180.0, folder="Exit")]
    gate.append(town.mesh(L.LOWPOLY + "/SM_Env_sign_2", -1300.0, 950.0, yaw=200.0, height=220.0, folder="Exit"))
    town.exit(-1450.0, 250.0, 180.0, (380.0, 600.0, 280.0), gate)
    town.overview((-4900.0, 0.0, 4300.0), (750.0, 0.0, 0.0), fov=55.0)
    town.finish()
    L.theme_asset("WheatField", "Town.Theme.Basic", town.level)
    return town.report


def river(town, material, points, width, banks=(), bank_material=None, seed=1):
    # Meandering emissive river from overlapping discs along a polyline, edged with bank rocks; no straight edges.
    # 폴리라인을 따라 겹친 원판으로 만든 굽이치는 발광 강이며 가장자리에 둑 바위를 둬 직선 모서리가 없습니다.
    import math
    step = width * 0.45
    index = 0
    for (x0, y0), (x1, y1) in zip(points[:-1], points[1:]):
        length = math.hypot(x1 - x0, y1 - y0)
        count = max(int(length / step), 1)
        nx, ny = -(y1 - y0) / length, (x1 - x0) / length
        for i in range(count):
            t = i / float(count)
            hashed = ((index + 1) * 2654435761 + seed * 97) & 0xFFFF
            radius = width * 0.5 * (0.8 + 0.4 * (hashed % 100) / 99.0)
            x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
            town.patch(material, x, y, radius, z=2.0 + (index % 7) * 0.05)
            if banks and index % 3 == 0:
                side = 1 if hashed % 2 else -1
                town.mesh(banks[hashed % len(banks)], x + nx * side * (radius + 60.0), y + ny * side * (radius + 60.0), yaw=hashed % 360, size=140.0 + hashed % 160, folder="Banks", material=bank_material)
            index += 1


def alcove(town, slot, x, y, facing, wall, material, width=2, depth=1, scale=0.75, column=None, column_material=None, behind=330.0):
    # Open-roof stone alcove behind a counter: back wall of `width` segments and side walls of `depth` segments, so the top-down camera sees inside.
    # 계산대 뒤 지붕 없는 석조 벽감이며 뒷벽 width칸, 옆벽 depth칸으로 위에서 내려다보는 카메라가 안을 봅니다.
    folder = "Shops/Slot%d" % slot
    segment = 400.0 * scale
    actors = []
    for index in range(width):
        lateral = (index - (width - 1) / 2.0) * segment
        px, py = town.offset(x, y, facing, -behind, lateral)
        actors.append(town.mesh(wall, px, py, yaw=facing + 90.0, scale=scale, folder=folder, material=material, center=True))
    for side in (-1, 1):
        for index in range(depth):
            px, py = town.offset(x, y, facing, -behind + (index + 0.5) * segment, side * width * segment * 0.5)
            actors.append(town.mesh(wall, px, py, yaw=facing, scale=scale, folder=folder, material=material, center=True))
        if column:
            px, py = town.offset(x, y, facing, -behind + depth * segment, side * width * segment * 0.5)
            actors.append(town.mesh(column, px, py, yaw=facing, height=600.0 * scale + 60.0, folder=folder, material=column_material, center=True))
    return actors


def lava():
    town = L.Town("Lava", "Town.Theme.Volcano", "Town_Lava").open()
    # Night under a smoke-red sky: the lava itself is the main light, the sun is only a dim red rim.
    # 연기 낀 붉은 밤하늘: 용암이 주광원이고 해는 희미한 붉은 윤곽광뿐입니다.
    town.lighting(-40.0, 40.0, 2.4, (255, 130, 80), sky_intensity=1.1, sky_lower=(0.16, 0.06, 0.03), fog_density=0.01, fog_color=(0.3, 0.07, 0.03),
                  fog_falloff=0.2, fog_start=4000.0, exposure=3.3, saturation=1.15, contrast=1.12, gain=(1.08, 0.95, 0.88), temperature=5200.0, bloom=1.4,
                  vignette=0.5, clouds=False, rayleigh=(0.12, 0.03, 0.02), mie=(0.05, 0.02, 0.01))
    basalt = L.ground_instance("MI_Ground_Basalt", T["gravel"], (0.28, 0.24, 0.24), tiling=420.0, macro=0.6, roughness=0.85)
    ash = L.ground_instance("MI_Ground_AshPath", T["flagstone"], (0.55, 0.45, 0.42), tiling=320.0, macro=0.7)
    magma = L.ground_instance("MI_Ground_Lava", T["sand"], (0.2, 0.06, 0.02), tiling=900.0, macro=0.25, roughness=0.5, emissive=(5.0, 1.1, 0.12), flow=(9.0, 2.0), macro_tiling=2200.0)
    wall = L.tint_instance("MI_Lava_ForgeWall", "/Game/Fantastic_Dungeon_Pack/materials/MI_MOD_Wall_01_v3", {"Base Color Tint": (0.5, 0.42, 0.42, 1.0)})
    cliff = L.tint_instance("MI_Lava_Cliff", "/Game/Orasot_Bundle/StylizedForestLandscape/Material_Instances/MI_Cliff_Rock", {"Tint Color": (0.22, 0.18, 0.18, 1.0), "GrassColor": (0.12, 0.08, 0.07, 1.0), "GrassPaintNoiseColor": (0.18, 0.1, 0.08, 1.0)})
    town.ground(basalt, size=36000.0)
    town.patch(ash, 150.0, 0.0, 1150.0, label="Lava_Plaza")

    # Lava rivers frame the town; the exit crosses the front river on a bridge.
    # 용암 강이 마을을 두르고 출구는 앞쪽 강을 다리로 건넙니다.
    banks = [L.KOBO + "/SM-Rocks/SM-Rock-0%d" % i for i in (3, 5, 7, 9)]
    river(town, magma, [(-1500.0, -5200.0), (-1700.0, -2600.0), (-1600.0, -800.0), (-1650.0, 1200.0), (-1450.0, 3000.0), (-1800.0, 5200.0)], 560.0, banks, cliff)
    river(town, magma, [(-1500.0, -2900.0), (300.0, -3300.0), (2200.0, -3000.0), (3600.0, -3500.0), (5300.0, -2600.0)], 520.0, banks, cliff, seed=3)
    river(town, magma, [(-1450.0, 3000.0), (400.0, 3350.0), (2300.0, 3100.0), (3700.0, 3600.0), (5300.0, 2700.0)], 560.0, banks, cliff, seed=5)
    river(town, magma, [(5300.0, -5000.0), (5100.0, -2600.0), (5300.0, 0.0), (5000.0, 2700.0), (5300.0, 5000.0)], 900.0, banks, cliff, seed=7)
    for x, y in ((-1650.0, -2200.0), (-1600.0, 2200.0), (1300.0, -3200.0), (1300.0, 3300.0), (4000.0, -3300.0), (5200.0, 1500.0)):
        town.light(x, y, 300.0, (255, 110, 40), intensity=25.0, radius=1800.0)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_particles_dungeon_01_Niagara", 0.0, 0.0, z=200.0, scale=4.0)
    for x, y in ((-1900.0, -1600.0), (1200.0, -3300.0), (1600.0, 3400.0), (5200.0, -800.0)):
        town.fx(SMOKE, x, y, z=50.0, scale=2.0)
        town.fx("/Game/Dungeon_Modular_V1/StarterContent/Particles/P_Sparks", x + 300.0, y, z=30.0)

    # Landmark: a basalt volcano spire pouring a lava cascade behind the market, and the giant anvil monument on the plaza.
    # 랜드마크: 시장 뒤 용암 폭포를 쏟는 현무암 화산 첨탑과 광장의 거대 모루 기념비입니다.
    town.mesh(L.FOREST + "/SM_Rock_Cliff", 6000.0, -700.0, yaw=0.0, height=2400.0, center=True, folder="Landmark", material=cliff, label="Lava_VolcanoSpire")
    town.mesh(L.FOREST + "/SM_Rock_Cliff_3", 6200.0, 1400.0, yaw=20.0, height=2000.0, center=True, folder="Landmark", material=cliff)
    # The world-aligned lava material smears down vertical faces, which reads as a falling cascade.
    # 월드 정렬 용암 머티리얼이 수직면에서 늘어나 쏟아지는 폭포처럼 보입니다.
    town.mesh("/Engine/BasicShapes/Cube", 5500.0, -650.0, yaw=0.0, stretch=(0.4, 3.0, 22.0), material=magma, folder="Landmark", label="Lava_Cascade")
    town.light(5200.0, -650.0, 1000.0, (255, 100, 30), intensity=120.0, radius=4000.0)
    plinth = town.mesh("/Game/Fantastic_Dungeon_Pack/meshes/modular/column/MOD_Column_01_base", 250.0, 150.0, size=520.0, material=wall, folder="Landmark")
    anvil = town.mesh(L.ICE + "/EX_Env_Ice_Artifacts/StaticMesh/SM_Exo_Anvil", 250.0, 150.0, yaw=30.0, size=640.0, z=town.top(plinth), folder="Landmark", label="Lava_GreatAnvil")
    town.fx(FIRE, 250.0, 150.0, z=town.top(anvil) + 10.0, scale=2.5)
    town.light(250.0, 150.0, town.top(anvil) + 250.0, (255, 140, 60), intensity=50.0, radius=2000.0)

    # Basalt spires and dead trees close the horizon.
    # 현무암 첨탑과 죽은 나무가 지평선을 닫습니다.
    rocks = [BIOMS + "/Biom_Dark/StaticMeshes/SM_Rock_%d" % i for i in (1, 2, 4, 6)]
    town.ring(rocks, 8200.0, 22, (1400.0, 2600.0), "Backdrop", seed=11, start=-110.0, end=110.0)
    town.ring([L.FOREST + "/SM_Rock_Cliff", L.FOREST + "/SM_Rock_Cliff_3"], 5600.0, 14, (1500.0, 2200.0), "Backdrop", material=cliff, seed=13, start=-100.0, end=100.0)
    town.scatter([L.LOWPOLY + "/SM_Env_death_tree_%d" % i for i in (1, 2, 3, 4)], [(2600.0, -2300.0), (2500.0, 2400.0), (-900.0, -2600.0), (-900.0, 2600.0), (3500.0, -1700.0), (3600.0, 1800.0)], (160.0, 220.0), "Trees", seed=17)
    town.scatter(banks, [(2100.0, -2500.0), (2300.0, 2500.0), (3300.0, 900.0), (3400.0, -900.0)], (260.0, 420.0), "Rocks", material=cliff, seed=19)

    # Market: open-roof forge alcoves in dark stone; braziers mark every counter.
    # 시장: 지붕 없는 어두운 석조 대장간 벽감이며 화로가 모든 계산대를 표시합니다.
    stone_wall = "/Game/Fantastic_Dungeon_Pack/meshes/modular/wall/pivotMiddle/MOD_Wall_01_M_straight_large"
    column = "/Game/Fantastic_Dungeon_Pack/meshes/modular/column/MOD_Column_01_med"
    brazier = DUNGEON + "/light/SM_PROP_brazier_dungeon_01"

    def forge_shop(slot, x, y, facing, keeper, flag, keeper_side=-1.0, width=2):
        actors = alcove(town, slot, x, y, facing, stone_wall, wall, width=width, column=column, column_material=wall)
        for side in (-1, 1):
            px, py = town.offset(x, y, facing, 120.0, side * (width * 150.0 + 90.0))
            actors.append(town.mesh(brazier, px, py, height=170.0, folder="Shops/Slot%d" % slot))
            town.fx(FIRE, px, py, z=town.top(actors[-1]) - 15.0, scale=0.6)
        px, py = town.offset(x, y, facing, 200.0, 0.0)
        town.light(px, py, 360.0, (255, 160, 80), intensity=30.0, radius=1000.0)
        actors += town.stall(slot, x, y, facing, banner=FLAG % flag, banner_height=330.0)
        return town.shop(slot, actors, facing, keeper, keeper_offset=150.0, keeper_side=keeper_side * 220.0, max_height=520.0)

    forge_shop(0, 1550.0, 0.0, 180.0, "dwarf", 1, keeper_side=1.0, width=3)
    forge_shop(3, 1350.0, -1550.0, 165.0, "golem", 4)
    forge_shop(1, 1350.0, 1550.0, 195.0, "viking", 5, keeper_side=1.0)
    forge_shop(4, 200.0, -1800.0, 110.0, "hooded", 6)
    forge_shop(2, -1000.0, -1500.0, 120.0, "warrior", 7)
    forge_shop(5, 200.0, 1800.0, -110.0, "barbarian", 8, keeper_side=1.0)
    forge_shop(6, -1000.0, 1500.0, -120.0, "knight", 9, keeper_side=1.0)
    town.quest(-450.0, -350.0, 200.0, keeper="skeleton")

    # Exit: a wooden bridge across the front lava river, lit by two torches.
    # 출구: 앞쪽 용암 강을 건너는 나무 다리이며 횃불 두 개가 밝힙니다.
    bridge = [town.mesh(DUNGEON + "/construct/SM_PROP_woodbridge_dungeon_01", -1620.0, 250.0, yaw=0.0, size=800.0, z=5.0, folder="Exit", center=True)]
    for side in (-1, 1):
        bridge.append(town.mesh(DUNGEON + "/light/SM_PROP_torch_standing_dungeon", -1150.0, 250.0 + side * 330.0, height=260.0, folder="Exit"))
        town.fx(FIRE, -1150.0, 250.0 + side * 330.0, z=town.top(bridge[-1]) - 10.0, scale=0.5)
    town.strip(ash, -2700.0, 250.0, 1800.0, 440.0, z=1.0, label="Lava_ExitRoad")
    town.exit(-1550.0, 250.0, 180.0, (480.0, 420.0, 280.0), bridge)
    town.overview((-4900.0, 0.0, 4300.0), (750.0, 0.0, 0.0), fov=55.0)
    town.finish()
    L.theme_asset("Lava", "Town.Theme.Volcano", town.level)
    return town.report


def mushroom():
    town = L.Town("Mushroom", "Town.Theme.Mushroom", "Town_Mushroom").open()
    # Moonlit night in a giant-mushroom forest; warm lantern pools and cyan glow give the colour.
    # 거대 버섯 숲의 달밤이며 따뜻한 등불 웅덩이와 청록 빛이 색을 만듭니다.
    town.lighting(-52.0, -30.0, 1.6, (160, 180, 255), sky_intensity=1.0, sky_lower=(0.05, 0.06, 0.12), fog_density=0.02, fog_color=(0.16, 0.12, 0.32),
                  fog_falloff=0.25, fog_start=2500.0, exposure=3.6, saturation=1.2, contrast=1.08, gain=(0.95, 0.98, 1.08), temperature=8000.0, bloom=1.3,
                  vignette=0.5, clouds=False, rayleigh=(0.03, 0.04, 0.12))
    moss = L.ground_instance("MI_Ground_MossNight", T["dark_grass"], (0.45, 0.62, 0.55), tiling=450.0, macro=0.65)
    path = L.ground_instance("MI_Ground_MushroomPath", T["dirt"], (0.62, 0.5, 0.58), tiling=300.0, macro=0.75)
    town.ground(moss, size=36000.0)
    town.patch(path, 150.0, 0.0, 1100.0, label="Mushroom_Plaza")
    town.strip(path, -2500.0, 200.0, 2800.0, 420.0, yaw=5.0, label="Mushroom_ExitPath")

    giant = [LOWPOLY + "/SM_Env_mushroom_%d" % i for i in (10, 15, 12, 17, 19, 14)]
    small = [LOWPOLY + "/SM_Env_mushroom_%d" % i for i in (1, 2, 3, 5, 6, 7, 8, 9)]
    glow = [(120, 230, 255), (255, 140, 220), (170, 255, 170)]

    # Landmark: the elder mushroom towering over the plaza, ringed by a glowing fairy circle.
    # 랜드마크: 광장 위로 솟은 장로 버섯과 그 둘레의 빛나는 요정 고리입니다.
    town.mesh(LOWPOLY + "/SM_Env_mushroom_15", 2700.0, -1000.0, yaw=40.0, height=2600.0, folder="Landmark", label="Mushroom_ElderMushroom")
    town.mesh(LOWPOLY + "/SM_Env_mushroom_10", 3700.0, 900.0, yaw=200.0, height=2200.0, folder="Landmark")
    town.mesh(LOWPOLY + "/SM_Env_mushroom_12", 3600.0, -1300.0, yaw=120.0, height=1800.0, folder="Landmark")
    for index in range(4):
        town.light(2700.0 + (index - 1.5) * 300.0, -1000.0 + (index % 2) * 400.0, 700.0 + index * 400.0, glow[index % 3], intensity=60.0, radius=1600.0)
    town.ring(small, 1250.0, 22, (60.0, 110.0), "FairyRing", seed=23, center=(150.0, 0.0))
    for index in range(6):
        angle = index * 60.0
        import math
        town.light(150.0 + math.cos(math.radians(angle)) * 1250.0, math.sin(math.radians(angle)) * 1250.0, 120.0, glow[index % 3], intensity=14.0, radius=700.0)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_particles_dungeon_02_Niagara", 300.0, 0.0, z=150.0, scale=4.0)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara", 2600.0, -200.0, z=0.0, scale=3.0)

    # Forest wall: giant mushrooms and dark trees all around.
    # 숲 벽: 사방을 두른 거대 버섯과 어두운 나무입니다.
    town.ring([BIOMS + "/Biom_Dark/StaticMeshes/SM_Tree_1"], 6800.0, 20, (1000.0, 1400.0), "Trees", seed=29, start=-120.0, end=120.0)
    for index, (x, y) in enumerate(((2400.0, -2600.0), (2600.0, 2700.0), (-500.0, -3300.0), (-600.0, 3300.0), (-2600.0, -2300.0), (-2500.0, 2500.0), (4300.0, -2600.0), (4500.0, 2600.0), (1000.0, -3600.0), (1100.0, 3700.0))):
        town.mesh(giant[index % len(giant)], x, y, yaw=index * 47.0, height=1400.0 + (index % 3) * 500.0, folder="Forest")
    town.scatter(small, [(-1800.0 + i * 420.0, -2650.0 + (i % 3) * 90.0) for i in range(10)] + [(-1800.0 + i * 420.0, 2650.0 - (i % 3) * 90.0) for i in range(10)], (70.0, 140.0), "Forest", seed=31)
    town.scatter([L.FOREST + "/SM_Fern", L.FOREST + "/SM_Fern_2", L.FOREST + "/SM_Mushroom"], [(-2200.0 + i * 600.0, -2350.0 + (i % 2) * 200.0) for i in range(8)] + [(-2200.0 + i * 600.0, 2350.0 - (i % 2) * 200.0) for i in range(8)], (160.0, 260.0), "Plants", seed=37)

    # Market: every shop lives under its own giant mushroom with a door and a lantern.
    # 시장: 상점마다 문과 등불이 달린 자기 거대 버섯 아래에 있습니다.
    door = "/Game/Fantastic_Dungeon_Pack/meshes/modular/gateway/MOD_Gateway_Door_01_med_01"
    lantern = DUNGEON + "/light/SM_PROP_lamp_dungeon_01"

    def mushroom_shop(slot, x, y, facing, keeper, cap, cap_height, flag, keeper_side=-1.0, light=0):
        folder = "Shops/Slot%d" % slot
        actors = []
        cx, cy = town.offset(x, y, facing, -560.0, 0.0)
        actors.append(town.mesh(cap, cx, cy, yaw=facing * 1.7 + slot * 33.0, height=cap_height, folder=folder))
        dx, dy = town.offset(x, y, facing, -330.0, 0.0)
        actors.append(town.mesh(door, dx, dy, yaw=facing + 90.0, height=330.0, folder=folder, center=True))
        lx, ly = town.offset(x, y, facing, -250.0, 230.0 * keeper_side * -1.0)
        actors.append(town.mesh(lantern, lx, ly, height=240.0, folder=folder))
        town.light(lx, ly, 260.0, (255, 190, 110), intensity=22.0, radius=900.0)
        gx, gy = town.offset(x, y, facing, -480.0, 0.0)
        town.light(gx, gy, cap_height * 0.75, glow[light % 3], intensity=40.0, radius=1300.0)
        actors += town.stall(slot, x, y, facing, banner=FLAG % flag, banner_height=320.0)
        return town.shop(slot, actors, facing, keeper, keeper_offset=150.0, keeper_side=keeper_side * 220.0, max_height=480.0)

    mushroom_shop(0, 1550.0, 0.0, 180.0, "primitive3_1", giant[0], 1500.0, 1, keeper_side=1.0)
    mushroom_shop(3, 1300.0, -1500.0, 160.0, "primitive4_1", giant[2], 1250.0, 4, light=1)
    mushroom_shop(1, 1300.0, 1500.0, 200.0, "primitive5_1", giant[3], 1250.0, 5, keeper_side=1.0, light=2)
    mushroom_shop(4, 150.0, -1750.0, 115.0, "primitive1_1", giant[4], 1000.0, 6, light=1)
    mushroom_shop(2, -1050.0, -1500.0, 125.0, "primitive2_1", giant[5], 850.0, 7, light=2)
    mushroom_shop(5, 150.0, 1750.0, -115.0, "primitive3_2", giant[1], 1000.0, 8, keeper_side=1.0)
    mushroom_shop(6, -1050.0, 1500.0, -125.0, "primitive4_2", giant[2], 850.0, 9, keeper_side=1.0, light=1)
    town.mesh(LOWPOLY + "/SM_Env_mushroom_collection_1", 300.0, 200.0, height=260.0, folder="Plaza")
    town.light(300.0, 200.0, 300.0, glow[0], intensity=20.0, radius=900.0)
    town.quest(-450.0, -350.0, 200.0, keeper="primitive1_2")

    # Exit: an arch of two leaning mushrooms over the path, lanterns either side.
    # 출구: 길 위로 기운 버섯 두 개가 만든 아치와 양옆의 등불입니다.
    arch = [town.mesh(LOWPOLY + "/SM_Env_mushroom_17", -1650.0, -350.0, yaw=0.0, roll=-14.0, height=900.0, folder="Exit"),
            town.mesh(LOWPOLY + "/SM_Env_mushroom_17", -1650.0, 750.0, yaw=180.0, roll=-14.0, height=900.0, folder="Exit")]
    for side in (-1, 1):
        arch.append(town.mesh(lantern, -1450.0, 200.0 + side * 330.0, height=220.0, folder="Exit"))
        town.light(-1450.0, 200.0 + side * 330.0, 240.0, (255, 190, 110), intensity=18.0, radius=800.0)
    town.exit(-1650.0, 200.0, 180.0, (380.0, 520.0, 300.0), arch)
    town.overview((-4900.0, 0.0, 4300.0), (750.0, 0.0, 0.0), fov=55.0)
    town.finish()
    L.theme_asset("Mushroom", "Town.Theme.Mushroom", town.level)
    return town.report

def hot_spring():
    town = L.Town("HotSpring", "Town.Theme.Snow", "Town_HotSpring").open()
    # Clear snowy morning in the mountains: cool sun, blue shadows, warm steam and lantern light around the pools.
    # 맑은 설산의 아침이며 차가운 해와 푸른 그림자, 온천 둘레의 따뜻한 김과 등불이 대비됩니다.
    town.lighting(-34.0, 125.0, 5.0, (235, 242, 255), sky_intensity=1.5, sky_lower=(0.08, 0.1, 0.14), fog_density=0.014, fog_color=(0.7, 0.8, 0.95),
                  fog_falloff=0.15, fog_start=5000.0, exposure=2.7, saturation=1.05, contrast=1.05, gain=(0.97, 1.0, 1.06), temperature=7200.0, bloom=0.9, vignette=0.35)
    snow = L.ground_instance("MI_Ground_Snow", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (1.05, 1.08, 1.14), tiling=900.0, macro=0.9, roughness=0.6)
    stone = L.ground_instance("MI_Ground_SpringStone", T["flagstone"], (0.72, 0.76, 0.82), tiling=260.0, macro=0.8)
    path = L.ground_instance("MI_Ground_SnowPath", T["dirt"], (0.55, 0.5, 0.48), tiling=320.0, macro=0.8)
    spring = L.ground_instance("MI_Ground_HotSpringWater", T["sand"], (0.05, 0.3, 0.34), tiling=700.0, macro=0.3, roughness=0.08, emissive=(0.1, 0.55, 0.6), flow=(2.0, 1.0), macro_tiling=1800.0)
    town.ground(snow, size=36000.0)
    town.patch(stone, 150.0, 0.0, 1150.0, label="HotSpring_Plaza")
    town.strip(path, -2600.0, 250.0, 2600.0, 440.0, yaw=-3.0, label="HotSpring_ExitPath")

    rocks = [ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Rock%d" % i for i in (1, 2, 3, 4, 5, 6, 7, 8)]
    steam = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara"

    def pool(points, width, seed, steam_scale=2.0):
        river(town, spring, points, width, rocks, None, seed=seed)
        for x, y in points[::2]:
            town.fx(steam, x, y, z=10.0, scale=steam_scale)
            town.fx(SMOKE, x, y, z=10.0, scale=steam_scale)
            town.light(x, y, 180.0, (255, 210, 160), intensity=18.0, radius=1100.0)

    # Landmark: terraced hot spring pools climbing toward the snow peaks behind the market, steaming under a torii-like wooden gate.
    # 랜드마크: 시장 뒤 설산 쪽으로 올라가는 계단식 온천탕이며 나무 문 아래로 김이 피어오릅니다.
    pool([(2900.0, -1600.0), (3200.0, -900.0), (3100.0, -200.0)], 900.0, 41)
    pool([(3700.0, 300.0), (4000.0, 900.0), (3800.0, 1500.0)], 800.0, 43)
    pool([(4500.0, -1300.0), (4800.0, -500.0)], 700.0, 47, steam_scale=2.5)
    pool([(-200.0, -2900.0), (900.0, -3100.0)], 560.0, 53, steam_scale=1.5)
    pool([(-200.0, 2900.0), (900.0, 3100.0)], 560.0, 59, steam_scale=1.5)
    gate = [town.mesh(BEAM, 3250.0, -1400.0, pitch=90.0, size=700.0, folder="Landmark"),
            town.mesh(BEAM, 3250.0, 300.0, pitch=90.0, size=700.0, folder="Landmark"),
            town.mesh(BEAM, 3250.0, -550.0, yaw=90.0, size=2100.0, z=660.0, folder="Landmark", ground=False),
            ]
    town.mesh(ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_flag3", 3260.0, -550.0, yaw=90.0, height=320.0, z=250.0, folder="Landmark", ground=False)
    town.mesh(ICE + "/Env_Ice_Buildings/StaticMesh/SM_Viking_House_A", 5600.0, 400.0, yaw=200.0, size=1500.0, folder="Landmark", label="HotSpring_Bathhouse")
    town.fx(SMOKE, 5600.0, 400.0, z=900.0, scale=2.0)

    # Snow peaks and pine forest close the horizon.
    # 설산과 소나무 숲이 지평선을 닫습니다.
    town.mesh(ICE + "/DR_Ice_Mountain/StaticMesh/SM_Distant_Mountains", 16000.0, 0.0, yaw=90.0, size=30000.0, folder="Backdrop", ground=False)
    pines = [ICE + "/DR_Ice_Mountain/StaticMesh/SM_Snowy_Pine_Tree", ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Pine1", ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Pine2"]
    town.ring(pines, 7200.0, 30, (900.0, 1400.0), "Trees", seed=61, start=-115.0, end=115.0)
    town.ring(pines, 9000.0, 26, (1200.0, 1700.0), "Trees", seed=67, start=-110.0, end=110.0)
    town.scatter(pines, [(2400.0, -2500.0), (2500.0, 2600.0), (-1800.0, -2600.0), (-1900.0, 2600.0), (5800.0, -2400.0), (5900.0, 2600.0)], (700.0, 1000.0), "Trees", seed=71)
    town.scatter([ICE + "/DR_Ice_Mountain/StaticMesh/SM_Snowy_Bush", ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_snowRocks"], [(-1500.0 + i * 520.0, -2450.0 + (i % 2) * 120.0) for i in range(8)] + [(-1500.0 + i * 520.0, 2450.0 - (i % 2) * 120.0) for i in range(8)], (140.0, 240.0), "Plants", seed=73)

    # Market: Nordic timber houses with snowy roofs; each counter has a firepit glow.
    # 시장: 눈 덮인 지붕의 북방 목조 가옥이며 계산대마다 화톳불이 빛납니다.
    viking = ICE + "/Env_Ice_Buildings/StaticMesh/SM_Viking_House_A"
    firepit = ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_firepit"
    flag = ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_flag%d"

    def lodge(slot, x, y, facing, keeper, house, size, banner, keeper_side=-1.0, yaw_offset=0.0):
        extras = [(firepit, 150.0, -40.0, -keeper_side * 330.0, 0.0)]
        actor = frontage_shop(town, slot, x, y, facing, keeper, [(house, size, 470.0, 0.0, yaw_offset)], banner=flag % banner, extras=extras, keeper_side=keeper_side)
        px, py = town.offset(x, y, facing, 40.0, -keeper_side * 330.0)
        town.fx(FIRE, px, py, z=30.0, scale=0.6)
        town.light(px, py, 200.0, (255, 170, 90), intensity=20.0, radius=900.0)
        return actor

    lodge(0, 1500.0, 0.0, 180.0, "dwarf", viking, 860.0, 1, keeper_side=1.0)
    lodge(3, 1350.0, -1500.0, 180.0, "viking", viking, 760.0, 2, yaw_offset=15.0)
    lodge(1, 1350.0, 1500.0, 180.0, "barbarian", viking, 760.0, 4, keeper_side=1.0, yaw_offset=-15.0)
    lodge(4, 250.0, -1750.0, 115.0, "adventure4_1", viking, 700.0, 5)
    lodge(2, -1050.0, -1550.0, 125.0, "adventure3_1", viking, 680.0, 6)
    lodge(5, 250.0, 1750.0, -115.0, "adventure2_1", viking, 700.0, 1, keeper_side=1.0)
    lodge(6, -1050.0, 1550.0, -125.0, "adventure5_1", viking, 680.0, 2, keeper_side=1.0)

    # Plaza: a small steaming foot bath with a rock rim at the centre; the quest giver waits beside it.
    # 광장: 가운데 바위로 두른 김 나는 족탕이 있고 의뢰인이 그 곁에서 기다립니다.
    town.patch(spring, 300.0, 250.0, 330.0, z=2.0, label="HotSpring_FootBath")
    town.ring(rocks, 370.0, 14, (130.0, 190.0), "Plaza", seed=79, center=(300.0, 250.0))
    town.fx(steam, 300.0, 250.0, z=10.0, scale=1.2)
    town.light(300.0, 250.0, 200.0, (255, 210, 160), intensity=16.0, radius=800.0)
    town.scatter([ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Barrel1", ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_bucket", ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_LargeSacks"], [(700.0, 750.0), (820.0, 640.0), (-300.0, 800.0)], (110.0, 160.0), "Plaza", seed=83)
    town.quest(-450.0, -400.0, 200.0, keeper="hooded")

    # Exit: a snowy wooden bridge over a warm stream, lamp posts either side.
    # 출구: 따뜻한 개울 위 눈 덮인 나무 다리이며 양옆에 등불 기둥이 섭니다.
    river(town, spring, [(-1650.0, -3500.0), (-1700.0, -1200.0), (-1650.0, 1500.0), (-1750.0, 3600.0)], 380.0, rocks, None, seed=89)
    bridge = [town.mesh(ICE + "/Env_Ice_Buildings/StaticMesh/SM_Snowy_Bridge_Wooden_noBase", -1650.0, 250.0, yaw=0.0, size=700.0, z=5.0, folder="Exit", center=True)]
    lamp = DUNGEON + "/light/SM_PROP_lamp_dungeon_01"
    for side in (-1, 1):
        bridge.append(town.mesh(lamp, -1300.0, 250.0 + side * 330.0, height=240.0, folder="Exit"))
        town.light(-1300.0, 250.0 + side * 330.0, 260.0, (255, 190, 110), intensity=18.0, radius=800.0)
    town.fx(steam, -1650.0, -400.0, z=10.0, scale=1.2)
    town.exit(-1600.0, 250.0, 180.0, (420.0, 480.0, 280.0), bridge)
    town.overview((-4900.0, 0.0, 4300.0), (750.0, 0.0, 0.0), fov=55.0)
    town.finish()
    L.theme_asset("HotSpring", "Town.Theme.Snow", town.level)
    return town.report


def witch():
    town = L.Town("Witch", "Town.Theme.Witch", "Town_Witch").open()
    # Violet dusk over a swamp: low backlit sun, dense purple fog, sickly green glow from the cauldron and the bog.
    # 늪 위 보랏빛 황혼이며 낮은 역광 해와 짙은 보라 안개, 가마솥과 늪의 초록 빛이 대비됩니다.
    town.lighting(-12.0, 200.0, 2.6, (255, 130, 110), sky_intensity=1.0, sky_lower=(0.06, 0.03, 0.1), fog_density=0.028, fog_color=(0.32, 0.14, 0.46),
                  fog_falloff=0.22, fog_start=2500.0, exposure=3.4, saturation=1.15, contrast=1.1, gain=(1.02, 0.92, 1.1), temperature=7600.0, bloom=1.2,
                  vignette=0.55, clouds=False, rayleigh=(0.12, 0.04, 0.2))
    moss = L.ground_instance("MI_Ground_WitchMoss", T["dark_grass"], (0.38, 0.32, 0.45), tiling=450.0, macro=0.6)
    path = L.ground_instance("MI_Ground_WitchPath", T["dirt"], (0.5, 0.38, 0.45), tiling=300.0, macro=0.75)
    square = L.ground_instance("MI_Ground_WitchStone", T["flagstone"], (0.5, 0.44, 0.56), tiling=260.0, macro=0.8)
    bog = L.ground_instance("MI_Ground_Bog", T["sand"], (0.03, 0.07, 0.04), tiling=700.0, macro=0.35, roughness=0.15, emissive=(0.04, 0.2, 0.03), flow=(1.5, 0.8), macro_tiling=1600.0)
    town.ground(moss, size=36000.0)
    town.patch(square, 150.0, 0.0, 1100.0, label="Witch_Plaza")
    town.strip(path, -2600.0, 250.0, 2600.0, 420.0, yaw=6.0, label="Witch_ExitPath")
    roots = [L.LOWPOLY + "/SM_Env_treestump_%d" % i for i in (1, 3, 5, 7)] + [L.LOWPOLY + "/SM_Env_rock_%d" % i for i in (2, 4, 6)]
    green = (140, 255, 90)

    # Bog pools glow around the village; the exit crosses the front one.
    # 마을 둘레에 늪 웅덩이가 빛나고 출구는 앞쪽 늪을 건넙니다.
    river(town, bog, [(-1700.0, -4200.0), (-1600.0, -1800.0), (-1750.0, 600.0), (-1600.0, 3000.0), (-1900.0, 4800.0)], 520.0, roots, seed=101)
    river(town, bog, [(2600.0, -3600.0), (3600.0, -2600.0), (4800.0, -2900.0)], 800.0, roots, seed=103)
    river(town, bog, [(2900.0, 3200.0), (4200.0, 2600.0), (5200.0, 3400.0)], 760.0, roots, seed=107)
    for x, y in ((-1650.0, -1500.0), (-1700.0, 2200.0), (3600.0, -2700.0), (4200.0, 2700.0)):
        town.light(x, y, 150.0, green, intensity=18.0, radius=1300.0)
        town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara", x, y, z=0.0, scale=2.0)

    # Landmark: the great bubbling cauldron on the plaza and the hanging tree with its cages behind the market.
    # 랜드마크: 광장의 거대한 끓는 가마솥과 시장 뒤 새장이 매달린 교수목입니다.
    cauldron = town.mesh(DMV + "/SM_Cauldron_01", 300.0, 150.0, yaw=20.0, size=620.0, folder="Landmark", label="Witch_GreatCauldron")
    top = town.top(cauldron)
    town.patch(bog, 300.0, 150.0, 250.0, z=top - 60.0, label="Witch_CauldronBrew")
    town.fx(SMOKE, 300.0, 150.0, z=top - 40.0, scale=2.0)
    town.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_particles_dungeon_02_Niagara", 300.0, 150.0, z=top, scale=1.5)
    town.light(300.0, 150.0, top + 200.0, green, intensity=60.0, radius=1800.0)
    for angle in range(0, 360, 60):
        import math
        px, py = 300.0 + math.cos(math.radians(angle)) * 420.0, 150.0 + math.sin(math.radians(angle)) * 420.0
        town.mesh(DUNGEON + "/light/SM_PROP_campfire_dungeon_02", px, py, yaw=angle, size=120.0, folder="Landmark")
    town.fx(FIRE, 300.0, 150.0, z=20.0, scale=1.4)
    tree = town.mesh(LOWPOLY + "/SM_Env_death_tree_1", 3300.0, -300.0, yaw=200.0, height=2300.0, folder="Landmark", label="Witch_HangingTree")
    for index, (dx, dy, dz) in enumerate(((-350.0, -450.0, 1250.0), (200.0, 380.0, 1450.0), (-150.0, 650.0, 1100.0), (300.0, -650.0, 1200.0))):
        cage = town.mesh(DUNGEON + "/traps/SM_PROP_cage_dungeon_0%d" % (index % 3 + 1), 3300.0 + dx, -300.0 + dy, size=220.0, z=dz, folder="Landmark", ground=False)
        town.mesh(DUNGEON + "/traps/SM_PROP_chain_dungeon_02", 3300.0 + dx, -300.0 + dy, height=500.0, z=dz + 200.0, folder="Landmark", ground=False)
        town.light(3300.0 + dx, -300.0 + dy, dz + 100.0, green if index % 2 else (255, 150, 80), intensity=30.0, radius=1200.0)

    # Pumpkin patches, graves and twisted autumn trees fill the outskirts.
    # 호박밭·무덤·뒤틀린 가을 나무가 외곽을 채웁니다.
    field(town, -400.0, -4300.0, 6, 2, CROPOUT + "/Crops/SM_Crop_Pumpkin_03", tile=420.0)
    field(town, -400.0, 3500.0, 6, 2, CROPOUT + "/Crops/SM_Crop_Pumpkin_04", tile=420.0)
    graves = [DUNGEON + "/furniture/SM_PROP_gravestone_dungeon_0%d" % i for i in (1, 2, 3)]
    town.scatter(graves, [(2300.0 + (i % 4) * 320.0, -2300.0 - (i // 4) * 300.0) for i in range(8)], (150.0, 200.0), "Graves", seed=109, yaw_jitter=40.0)
    town.scatter(graves, [(2300.0 + (i % 4) * 320.0, 2300.0 + (i // 4) * 300.0) for i in range(8)], (150.0, 200.0), "Graves", seed=113, yaw_jitter=40.0)
    autumn = [BIOMS + "/Biom_Red/StaticMeshes/SM_Tree_%d" % i for i in (1, 2, 3, 4)]
    dead = [LOWPOLY + "/SM_Env_death_tree_%d" % i for i in (2, 3, 4, 5)]
    town.ring(autumn, 7000.0, 22, (1100.0, 1500.0), "Trees", seed=127, start=-120.0, end=120.0)
    town.ring(dead, 5600.0, 18, (380.0, 520.0), "Trees", seed=131, start=-110.0, end=110.0)
    town.scatter(dead + autumn[:2], [(-2400.0, -2700.0), (-2500.0, 2700.0), (1000.0, -3200.0), (1100.0, 3200.0), (5600.0, -1600.0), (5700.0, 1500.0)], (420.0, 600.0), "Trees", seed=137)
    town.scatter([DUNGEON + "/environment/SM_PROP_spiderweb_dungeon_0%d" % i for i in (1, 2, 3)] + [L.ICE + "/EX_Env_Ice_1/StaticMesh/SM_Log_Spikes_%d" % i for i in (1, 3)],
                 [(-1300.0 + i * 480.0, -2450.0 + (i % 2) * 140.0) for i in range(7)] + [(-1300.0 + i * 480.0, 2450.0 - (i % 2) * 140.0) for i in range(7)], (160.0, 260.0), "Props", seed=139)

    # Market: crooked timber cottages, each counter lit by candles and a green lantern.
    # 시장: 기울어진 목조 오두막이며 계산대마다 촛불과 초록 등불이 비춥니다.
    lantern = DUNGEON + "/light/SM_PROP_lamp_dungeon_01"

    def cottage(slot, x, y, facing, keeper, size, flag, keeper_side=-1.0, lean=5.0):
        folder = "Shops/Slot%d" % slot
        hx, hy = town.offset(x, y, facing, -440.0, 0.0)
        actors = [town.mesh(HOUSE, hx, hy, yaw=facing, roll=lean, size=size, folder=folder, center=True)]
        for side in (-1, 1):
            cx, cy = town.offset(x, y, facing, 40.0, side * 190.0)
            actors.append(town.mesh(DUNGEON + "/light/SM_PROP_candle_dungeon_0%d" % (7 + side), cx, cy, height=90.0, folder=folder))
        lx, ly = town.offset(x, y, facing, -120.0, 300.0 * -keeper_side)
        actors.append(town.mesh(lantern, lx, ly, height=240.0, folder=folder))
        town.light(lx, ly, 250.0, green, intensity=22.0, radius=900.0)
        fx, fy = town.offset(x, y, facing, 150.0, 0.0)
        town.light(fx, fy, 220.0, (255, 170, 110), intensity=18.0, radius=800.0)
        actors += town.stall(slot, x, y, facing, banner=FLAG % flag, banner_height=320.0)
        return town.shop(slot, actors, facing, keeper, keeper_offset=150.0, keeper_side=keeper_side * 220.0, max_height=520.0)

    cottage(0, 1500.0, 0.0, 180.0, "hooded", 760.0, 1, keeper_side=1.0, lean=4.0)
    cottage(3, 1350.0, -1500.0, 165.0, "adventure2_2", 640.0, 4, lean=-6.0)
    cottage(1, 1350.0, 1500.0, 195.0, "adventure1_1", 640.0, 5, keeper_side=1.0, lean=6.0)
    cottage(4, 250.0, -1750.0, 115.0, "adventure3_2", 600.0, 6, lean=5.0)
    cottage(2, -1050.0, -1550.0, 125.0, "skeleton", 560.0, 7, lean=-5.0)
    cottage(5, 250.0, 1750.0, -115.0, "adventure4_2", 600.0, 8, keeper_side=1.0, lean=-5.0)
    cottage(6, -1050.0, 1550.0, -125.0, "adventure5_2", 560.0, 9, keeper_side=1.0, lean=6.0)
    town.quest(-450.0, -400.0, 200.0, keeper="adventure2_3")

    # Exit: a rickety plank bridge over the bog between two leaning dead trees.
    # 출구: 기울어진 두 고목 사이 늪 위의 흔들리는 널빤지 다리입니다.
    bridge = [town.mesh(DUNGEON + "/construct/SM_PROP_woodbridge_dungeon_01", -1650.0, 250.0, yaw=0.0, size=760.0, z=5.0, folder="Exit", center=True)]
    for side, lean in ((-1, -10.0), (1, 10.0)):
        bridge.append(town.mesh(LOWPOLY + "/SM_Env_death_tree_small_%d" % (2 if side < 0 else 4), -1300.0, 250.0 + side * 520.0, yaw=90.0 * side, roll=lean, height=700.0, folder="Exit"))
        bridge.append(town.mesh(lantern, -1250.0, 250.0 + side * 330.0, height=220.0, folder="Exit"))
        town.light(-1250.0, 250.0 + side * 330.0, 240.0, green, intensity=20.0, radius=800.0)
    town.exit(-1600.0, 250.0, 180.0, (420.0, 480.0, 280.0), bridge)
    town.overview((-4900.0, 0.0, 4300.0), (750.0, 0.0, 0.0), fov=55.0)
    town.finish()
    L.theme_asset("Witch", "Town.Theme.Witch", town.level)
    return town.report


def dwarf_mine():
    town = L.Town("DwarfMine", "Town.Theme.DwarfMine", "Town_DwarfMine").open()
    # Late afternoon in a canyon: warm low sun on ochre cliffs, dusty haze, forge and lantern light around the mine.
    # 협곡의 늦은 오후이며 황토 절벽에 낮고 따뜻한 해, 먼지 안개, 광산 둘레의 화로와 등불 빛입니다.
    town.lighting(-34.0, 165.0, 5.5, (255, 200, 150), sky_intensity=1.6, sky_lower=(0.1, 0.07, 0.05), fog_density=0.016, fog_color=(0.55, 0.4, 0.28),
                  fog_falloff=0.18, fog_start=4500.0, exposure=3.3, saturation=1.05, contrast=1.08, gain=(1.05, 0.98, 0.9), temperature=5600.0, bloom=0.9, vignette=0.4)
    gravel = L.ground_instance("MI_Ground_MineGravel", T["gravel"], (0.95, 0.78, 0.6), tiling=420.0, macro=0.65)
    square = L.ground_instance("MI_Ground_MineStone", T["flagstone"], (0.82, 0.7, 0.58), tiling=260.0, macro=0.8)
    dirt = L.ground_instance("MI_Ground_MineDirt", T["dirt"], (0.7, 0.55, 0.42), tiling=320.0, macro=0.8)
    wall = L.tint_instance("MI_Mine_Wall", "/Game/Fantastic_Dungeon_Pack/materials/MI_MOD_Wall_01_v3", {"Base Color Tint": (0.85, 0.7, 0.55, 1.0)})
    cliff = L.tint_instance("MI_Mine_Cliff", "/Game/Orasot_Bundle/StylizedForestLandscape/Material_Instances/MI_Cliff_Rock", {"Tint Color": (0.62, 0.46, 0.34, 1.0), "GrassColor": (0.36, 0.32, 0.18, 1.0), "GrassPaintNoiseColor": (0.42, 0.36, 0.2, 1.0)})
    town.ground(gravel, size=36000.0)
    town.patch(square, 150.0, 0.0, 1100.0, label="DwarfMine_Plaza")
    town.strip(dirt, -2600.0, 250.0, 2600.0, 460.0, label="DwarfMine_ExitRoad")
    town.strip(dirt, 2700.0, -250.0, 2600.0, 520.0, label="DwarfMine_MineRoad")

    # Terrain: a horseshoe of tall cliffs closes the canyon behind and beside the market.
    # 지형: 높은 절벽이 말발굽처럼 시장 뒤와 양옆 협곡을 막습니다.
    cliffs = [L.FOREST + "/SM_Rock_Cliff", L.FOREST + "/SM_Rock_Cliff_3"]
    town.ring(cliffs, 5200.0, 16, (2600.0, 3400.0), "Cliffs", material=cliff, seed=151, start=-95.0, end=95.0)
    town.ring(cliffs, 7600.0, 16, (3200.0, 4200.0), "Cliffs", material=cliff, seed=157, start=-110.0, end=110.0)
    town.scatter([L.FOREST + "/SM_Big_Rock_1", L.FOREST + "/SM_Big_Rock_2", L.FOREST + "/SM_Big_Rock_3"], [(2400.0, -2700.0), (2600.0, 2700.0), (-1900.0, -2700.0), (-2000.0, 2800.0), (-700.0, -3400.0), (-700.0, 3500.0)], (900.0, 1300.0), "Rocks", material=cliff, seed=163)

    # Landmark: the grand mine gate carved into the cliff, timbered, with rails and ore carts leading in, and a pulley head frame beside it.
    # 랜드마크: 절벽에 새긴 거대한 갱도 문과 목재 버팀, 그 안으로 이어진 레일·광차, 곁의 도르래 탑입니다.
    town.mesh(L.FOREST + "/SM_Rock_Cliff", 4300.0, -250.0, yaw=0.0, height=2600.0, center=True, folder="Landmark", material=cliff)
    gate = town.mesh("/Game/Fantastic_Dungeon_Pack/meshes/modular/gateway/MOD_Gateway_Door_01_large", 3600.0, -250.0, yaw=90.0, height=1300.0, center=True, folder="Landmark", material=wall, label="DwarfMine_GreatGate")
    for side in (-1, 1):
        town.mesh(BEAM, 3450.0, -250.0 + side * 520.0, pitch=90.0, size=1500.0, folder="Landmark")
        town.mesh(DUNGEON + "/light/SM_PROP_brazier_dungeon_02", 3200.0, -250.0 + side * 700.0, height=260.0, folder="Landmark")
        town.fx(FIRE, 3200.0, -250.0 + side * 700.0, z=240.0, scale=1.0)
        town.light(3150.0, -250.0 + side * 700.0, 400.0, (255, 160, 80), intensity=45.0, radius=1600.0)
    town.mesh(BEAM, 3450.0, -250.0, yaw=90.0, size=1300.0, z=1420.0, folder="Landmark", ground=False)
    for flag_side in (-1, 1):
        town.mesh(FLAG % 1, 3470.0, -250.0 + flag_side * 360.0, yaw=90.0, height=700.0, z=650.0, folder="Landmark", ground=False)
    for rail in (-120.0, 120.0):
        for index in range(4):
            town.mesh(DUNGEON + "/construct/SM_PROP_beam_wood_dungeon_04", 1900.0 + index * 380.0, -250.0 + rail, yaw=0.0, size=400.0, folder="Rails", center=True)
    for index, x in enumerate((2200.0, 2900.0)):
        cart = town.mesh(DUNGEON + "/carts/SM_PROP_cart_dungeon_01", x, -250.0, yaw=0.0, size=360.0, folder="Rails", center=True)
        town.mesh(DUNGEON + "/environment/SM_PROP_orevein_%s_dungeon" % ("gold" if index else "iron"), x, -250.0, size=220.0, z=town.top(cart) - 60.0, folder="Rails", center=True)
    tower = [(-200.0, -200.0), (-200.0, 200.0), (200.0, -200.0), (200.0, 200.0)]
    for dx, dy in tower:
        town.mesh(BEAM, 3000.0 + dx, 2000.0 + dy, pitch=90.0, size=1500.0, folder="Landmark")
    town.mesh(DUNGEON + "/construct/SM_PROP_waterwheel_dungeon_01", 3000.0, 2000.0, yaw=0.0, height=700.0, z=1150.0, folder="Landmark", ground=False, label="DwarfMine_HeadFrame")
    ores = [DUNGEON + "/environment/SM_PROP_orevein_%s_dungeon" % kind for kind in ("copper", "gold", "iron", "silver")]
    town.scatter(ores, [(3700.0, -1300.0), (3800.0, 800.0), (2500.0, -2000.0), (2600.0, 2100.0), (4200.0, 1900.0), (4100.0, -2000.0)], (260.0, 380.0), "Ores", seed=167)
    town.scatter([DUNGEON + "/environment/SM_PROP_dirtpile_dungeon_0%d" % i for i in (1, 2, 3)] + [DUNGEON + "/environment/SM_PROP_debris_stones_dungeon_0%d" % i for i in (1, 2)],
                 [(-1300.0 + i * 500.0, -2450.0 + (i % 2) * 150.0) for i in range(8)] + [(-1300.0 + i * 500.0, 2450.0 - (i % 2) * 150.0) for i in range(8)], (200.0, 320.0), "Props", seed=173)

    # Market: stone smithy alcoves held up by mine timbers; every counter has a lantern.
    # 시장: 갱목으로 받친 석조 대장간 벽감이며 계산대마다 등불이 있습니다.
    stone_wall = "/Game/Fantastic_Dungeon_Pack/meshes/modular/wall/pivotMiddle/MOD_Wall_01_M_straight_large"
    lantern = DUNGEON + "/light/SM_PROP_lamp_dungeon_02"

    def smithy(slot, x, y, facing, keeper, flag, keeper_side=-1.0, width=2):
        folder = "Shops/Slot%d" % slot
        actors = alcove(town, slot, x, y, facing, stone_wall, wall, width=width)
        for side in (-1, 1):
            px, py = town.offset(x, y, facing, -20.0, side * (width * 150.0 + 30.0))
            actors.append(town.mesh(BEAM, px, py, pitch=90.0, size=520.0, folder=folder))
        bx, by = town.offset(x, y, facing, -20.0, 0.0)
        actors.append(town.mesh(BEAM, bx, by, yaw=facing + 90.0, size=width * 300.0 + 160.0, z=500.0, folder=folder, ground=False))
        lx, ly = town.offset(x, y, facing, 60.0, -keeper_side * (width * 150.0 + 110.0))
        actors.append(town.mesh(lantern, lx, ly, height=230.0, folder=folder))
        town.light(lx, ly, 240.0, (255, 180, 100), intensity=24.0, radius=900.0)
        actors += town.stall(slot, x, y, facing, banner=FLAG % flag, banner_height=330.0)
        return town.shop(slot, actors, facing, keeper, keeper_offset=150.0, keeper_side=keeper_side * 220.0, max_height=540.0)

    smithy(0, 1550.0, 0.0, 180.0, "dwarf", 1, keeper_side=1.0, width=3)
    smithy(3, 1350.0, -1550.0, 165.0, "golem", 4)
    smithy(1, 1350.0, 1550.0, 195.0, "viking", 5, keeper_side=1.0)
    smithy(4, 200.0, -1800.0, 110.0, "barbarian", 6)
    smithy(2, -1000.0, -1500.0, 120.0, "warrior", 7)
    smithy(5, 200.0, 1800.0, -110.0, "knight", 8, keeper_side=1.0)
    smithy(6, -1000.0, 1500.0, -120.0, "adventure1_2", 9, keeper_side=1.0)
    town.mesh(L.ICE + "/EX_Env_Ice_Artifacts/StaticMesh/SM_Exo_Brazier2", 300.0, 200.0, height=320.0, folder="Plaza")
    town.fx(FIRE, 300.0, 200.0, z=300.0, scale=1.2)
    town.light(300.0, 200.0, 450.0, (255, 160, 80), intensity=30.0, radius=1400.0)
    town.scatter([DUNGEON + "/container/SM_PROP_crate_dungeon_01", DUNGEON + "/container/SM_PROP_barrel_dungeon_02", DUNGEON + "/carts/SM_PROP_cart_barrel_dungeon"], [(700.0, 760.0), (820.0, 650.0), (-300.0, 820.0)], (130.0, 200.0), "Plaza", seed=179)
    town.quest(-450.0, -400.0, 200.0, keeper="dwarf")

    # Exit: a timber gatehouse on the canyon road, two standing torches.
    # 출구: 협곡 길 위의 목재 관문이며 횃불 두 개가 섭니다.
    gate = [town.mesh(BEAM, -1500.0, -230.0, pitch=90.0, size=620.0, folder="Exit"),
            town.mesh(BEAM, -1500.0, 730.0, pitch=90.0, size=620.0, folder="Exit"),
            town.mesh(BEAM, -1500.0, 250.0, yaw=90.0, size=1160.0, z=600.0, folder="Exit", ground=False),
            town.mesh(FLAG % 2, -1470.0, 250.0, yaw=90.0, height=380.0, z=200.0, folder="Exit")]
    for side in (-1, 1):
        gate.append(town.mesh(DUNGEON + "/light/SM_PROP_torch_standing_dungeon", -1250.0, 250.0 + side * 420.0, height=260.0, folder="Exit"))
        town.fx(FIRE, -1250.0, 250.0 + side * 420.0, z=town.top(gate[-1]) - 10.0, scale=0.5)
    town.exit(-1500.0, 250.0, 180.0, (380.0, 600.0, 300.0), gate)
    town.overview((-4900.0, 0.0, 4300.0), (750.0, 0.0, 0.0), fov=55.0)
    town.finish()
    L.theme_asset("DwarfMine", "Town.Theme.DwarfMine", town.level)
    return town.report


def desert_oasis():
    town = L.Town("DesertOasis", "Town.Theme.DesertOasis", "Town_DesertOasis").open()
    # Blazing noon: high white sun, short shadows, warm haze; the oasis is the only cool colour.
    # 작열하는 한낮이며 높은 흰 해와 짧은 그림자, 따뜻한 아지랑이 속 오아시스만 차가운 색입니다.
    town.lighting(-58.0, 140.0, 7.0, (255, 238, 210), sky_intensity=1.4, sky_lower=(0.16, 0.12, 0.08), fog_density=0.01, fog_color=(0.95, 0.78, 0.58),
                  fog_falloff=0.12, fog_start=6000.0, exposure=2.3, saturation=1.12, contrast=1.06, gain=(1.05, 1.0, 0.9), temperature=6000.0, bloom=0.8, vignette=0.3)
    sand = L.ground_instance("MI_Ground_DesertSand", T["sand"], (1.15, 0.95, 0.68), tiling=700.0, macro=0.75)
    square = L.ground_instance("MI_Ground_Sandstone", T["flagstone"], (1.2, 1.0, 0.74), tiling=260.0, macro=0.85)
    lush = L.ground_instance("MI_Ground_OasisGrass", T["grass"], (0.8, 1.05, 0.55), tiling=400.0, macro=0.75)
    wall = L.tint_instance("MI_Desert_Wall", "/Game/Fantastic_Dungeon_Pack/materials/MI_MOD_Wall_01_v3", {"Base Color Tint": (1.35, 1.08, 0.78, 1.0)})
    # Still pool as a glossy ground tint; the Kobo water material shows its tiling grid on flat patches.
    # 잔잔한 못을 광택 지면 틴트로 표현하며 Kobo 물 머티리얼은 평면 패치에서 타일 격자가 보입니다.
    water = L.ground_instance("MI_Ground_OasisPool", T["sand"], (0.1, 0.42, 0.5), tiling=900.0, macro=0.45, roughness=0.04, emissive=(0.01, 0.05, 0.06), flow=(8.0, 3.0), macro_tiling=1600.0)
    town.ground(sand, size=36000.0)
    town.patch(square, 150.0, 0.0, 1100.0, label="DesertOasis_Plaza")

    # Landmark: the oasis pool inside an ancient ring shrine, ringed by palms, right behind the bazaar.
    # 랜드마크: 시장 바로 뒤 고대 원형 성소 안의 오아시스 못과 둘레의 야자수입니다.
    town.patch(lush, 3900.0, 0.0, 1900.0, z=0.5, label="DesertOasis_Green")
    town.patch(water, 3900.0, 0.0, 1350.0, z=3.0, label="DesertOasis_Pool")
    town.mesh(CROPOUT + "/Building/SM_Monument_05", 3900.0, 0.0, yaw=200.0, size=1800.0, center=True, folder="Landmark", label="DesertOasis_Shrine")
    palms = [BIOMS + "/Biom_Desert/StaticMeshes/SM_PalmTree", BIOMS + "/Biom_Desert/StaticMeshes/SM_PalmTree_Bend", BIOMS + "/Biom_Desert/StaticMeshes/SM_PalmTree_Slightly_Bend"]
    grove = town.ring(palms, 2100.0, 9, (800.0, 1100.0), "Palms", seed=181, start=-130.0, end=130.0, z=-90.0, center=(3900.0, 0.0))
    town.scatter([L.FOREST + "/SM_Fern", L.FOREST + "/SM_Fern_2", BIOMS + "/Biom_Desert/StaticMeshes/SM_Mid_Bush_1"], [(3900.0 + 1250.0 * math.cos(a * 0.4), 1250.0 * math.sin(a * 0.4)) for a in range(16)], (160.0, 260.0), "Palms", seed=191)

    # Mesas and dunes of rock close the horizon; palms dot the sand.
    # 메사 절벽이 지평선을 닫고 모래 위에 야자수가 흩어집니다.
    # The desert biome rock materials expect landscape data and render blue here, so mesas use a sandstone tint of the forest cliff material.
    # 사막 바이옴 바위 머티리얼은 랜드스케이프 데이터를 요구해 여기서 파랗게 나오므로 메사는 숲 절벽 머티리얼의 사암 색조를 씁니다.
    sandstone = L.tint_instance("MI_Desert_Cliff2", "/Game/Orasot_Bundle/StylizedForestLandscape/Material_Instances/MI_Cliff_Rock", {"Tint Color": (1.15, 0.6, 0.3, 1.0), "GrassColor": (1.05, 0.66, 0.36, 1.0), "GrassPaintNoiseColor": (0.95, 0.56, 0.3, 1.0)})
    mesas = [L.FOREST + "/SM_Rock_Cliff", L.FOREST + "/SM_Rock_Cliff_3"]
    town.ring(mesas, 8200.0, 18, (2600.0, 3600.0), "Backdrop", material=sandstone, seed=193, start=-115.0, end=115.0)
    scattered = town.scatter(palms + [BIOMS + "/Biom_Desert/StaticMeshes/SM_PalmTree_Small"], [(-2200.0, -2700.0), (-2300.0, 2800.0), (1000.0, -3300.0), (1100.0, 3300.0), (5900.0, -2600.0), (6000.0, 2500.0), (-600.0, -4200.0), (-500.0, 4100.0)], (800.0, 1200.0), "Palms", seed=197, z=-90.0)
    # The palm bark master material blends a landscape colour at the trunk base that is missing here, so sandstone rocks hide the root.
    # 야자 껍질 마스터 머티리얼이 밑동에 없는 랜드스케이프 색을 섞으므로 사암 바위로 뿌리를 가립니다.
    for index, actor in enumerate(grove + scattered):
        base = actor.get_actor_location()
        town.mesh(L.FOREST + "/SM_Rock_%s" % ("2" if index % 2 else "4"), base.x, base.y, yaw=index * 61.0, size=260.0, z=-40.0, folder="Palms", material=sandstone)
    town.scatter([L.FOREST + "/SM_Rock", L.FOREST + "/SM_Rock_2", L.FOREST + "/SM_Rock_4"],
                 [(-1400.0 + i * 520.0, -2500.0 + (i % 2) * 160.0) for i in range(8)] + [(-1400.0 + i * 520.0, 2500.0 - (i % 2) * 160.0) for i in range(8)], (180.0, 320.0), "Rocks", material=sandstone, seed=199)

    # Market: sandstone bazaar alcoves under stretched cloth awnings, pots and rugs everywhere.
    # 시장: 천 차양을 친 사암 시장 벽감이며 항아리와 깔개가 곳곳에 놓입니다.
    stone_wall = "/Game/Fantastic_Dungeon_Pack/meshes/modular/wall/pivotMiddle/MOD_Wall_01_M_straight_large"
    awning = "/Game/InfinityBladeIceLands/Environments/Misc/Exo_Deco01/StaticMesh/SM_ClothTarps_01"
    pots = [DUNGEON + "/container/SM_PROP_pot_dungeon_0%d" % i for i in (1, 3, 5, 7)]

    def bazaar(slot, x, y, facing, keeper, rug, keeper_side=-1.0, width=2):
        folder = "Shops/Slot%d" % slot
        actors = alcove(town, slot, x, y, facing, stone_wall, wall, width=width, scale=0.65)
        ax, ay = town.offset(x, y, facing, -250.0, 0.0)
        actors.append(town.mesh(awning, ax, ay, yaw=facing, pitch=-12.0, stretch=(1.5, width * 1.6 + 0.6, 1.0), z=430.0, folder=folder, ground=False))
        rx, ry = town.offset(x, y, facing, 120.0, 0.0)
        actors.append(town.mesh(DUNGEON + "/fabrics/SM_PROP_rug_dungeon_0%d" % rug, rx, ry, yaw=facing + 90.0, size=420.0, z=0.5, folder=folder, center=True))
        for index, side in enumerate((-1, 1)):
            px, py = town.offset(x, y, facing, -60.0, side * (width * 130.0 + 150.0))
            actors.append(town.mesh(pots[(slot + index) % len(pots)], px, py, height=120.0, folder=folder))
        actors += town.stall(slot, x, y, facing, banner=None)
        return town.shop(slot, actors, facing, keeper, keeper_offset=150.0, keeper_side=keeper_side * 220.0, max_height=520.0)

    bazaar(0, 1550.0, 0.0, 180.0, "barbarian", 1, keeper_side=1.0, width=3)
    bazaar(3, 1350.0, -1550.0, 165.0, "adventure1_1", 2)
    bazaar(1, 1350.0, 1550.0, 195.0, "adventure2_1", 3, keeper_side=1.0)
    bazaar(4, 200.0, -1800.0, 110.0, "adventure3_1", 4)
    bazaar(2, -1000.0, -1500.0, 120.0, "hooded", 5)
    bazaar(5, 200.0, 1800.0, -110.0, "adventure4_1", 1, keeper_side=1.0)
    bazaar(6, -1000.0, 1500.0, -120.0, "adventure5_1", 2, keeper_side=1.0)
    town.mesh(DUNGEON + "/construct/SM_PROP_well_dungeon_02", 300.0, 200.0, size=320.0, folder="Plaza")
    town.scatter(pots + [DUNGEON + "/container/SM_PROP_sack_dungeon_05"], [(700.0, 760.0), (820.0, 650.0), (-300.0, 820.0), (-200.0, 900.0)], (90.0, 140.0), "Plaza", seed=211)
    town.quest(-450.0, -400.0, 200.0, keeper="adventure2_3")

    # Exit: a caravan gate of two sandstone pillars and a beam lintel on the road out.
    # 출구: 사암 기둥 둘과 들보 상인방으로 된 대상 관문입니다.
    column = "/Game/Fantastic_Dungeon_Pack/meshes/modular/column/MOD_Column_01_large"
    gate = [town.mesh(column, -1500.0, -230.0, height=640.0, folder="Exit", material=wall, center=True),
            town.mesh(column, -1500.0, 730.0, height=640.0, folder="Exit", material=wall, center=True),
            town.mesh(BEAM, -1500.0, 250.0, yaw=90.0, size=1200.0, z=620.0, folder="Exit", ground=False),
            town.mesh(FLAG % 6, -1470.0, 250.0, yaw=90.0, height=380.0, z=220.0, folder="Exit")]
    town.strip(square, -2600.0, 250.0, 2400.0, 440.0, label="DesertOasis_ExitRoad")
    town.scatter([DUNGEON + "/carts/SM_PROP_cart_dungeon_02"], [(-2300.0, 900.0)], (360.0, 360.0), "Exit", seed=223)
    town.exit(-1500.0, 250.0, 180.0, (380.0, 600.0, 300.0), gate)
    town.overview((-4900.0, 0.0, 4300.0), (750.0, 0.0, 0.0), fov=55.0)
    town.finish()
    L.theme_asset("DesertOasis", "Town.Theme.DesertOasis", town.level)
    return town.report
