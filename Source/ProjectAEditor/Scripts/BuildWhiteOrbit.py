import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import BakeFormFrameEquipment as importer
import TownDistricts as districts
import TownPortraits as portraits
import TownResidents as residents
import TownServices as services
import TownThemeLib as L
import WhiteOrbitArchitecture as architecture
from TownThemeLib import ASSETS, require, vec


KEY = "WhiteOrbit"
TAG = "Town.Theme." + KEY
LEVEL = "Town_" + KEY
ARENA = "/Game/User_JeHoon/LEVEL/Arenas/Arena_" + KEY
KIT = services.KIT + "Orbit"
LAB = "/Game/SciFiWorld/Meshes/SM_"
MODULE = "/Game/SciFiWorld/Modules/Meshes/SM_"
FURNITURE = "/Game/Modular_Sci_Fi/Meshes/Furniture/SM_"
BLOCK = "/Game/Modular_Sci_Fi/Meshes/Build/SM_Block_"
PLANT = "/Game/Modular_Sci_Fi/Meshes/Plants/SM_"
SKYLIGHT = "/Game/Modular_Sci_Fi/Meshes/Build_B/SM_Roof_Structure_03_02"
HOVER = "/Game/Modular_Sci_Fi/Meshes/Hover_RZ_V6/SK_Hover_RZ_V6"
FLOOR = -9
AXIS = 180
FRONT_X = -780
BACK_X = 1310
INNER_Y = 1175
OUTER_Y = 2375

# Both rows share the same columns. Shop slots precede the inn.
# 두 줄 모두 같은 열에 맞추고 상점 슬롯 다음에 여관을 배치한다.
LOTS = (
    (BACK_X, -INNER_Y, 0, "05"),
    (FRONT_X, -OUTER_Y, 0, "02_1"),
    (BACK_X, INNER_Y, 0, "01"),
    (BACK_X, -OUTER_Y, 0.93, ""),
    (FRONT_X, INNER_Y, 0, "10"),
    (FRONT_X, -INNER_Y, 0, "02_2"),
    (FRONT_X, OUTER_Y, 0, "05"),
    (BACK_X, OUTER_Y, 1.03, ""),
)


def import_kit(replace):
    folder = KIT.rsplit("/", 1)[0]
    surface = require(unreal.load_asset(services.SURFACE), services.SURFACE)
    for name in architecture.generate():
        if replace or not ASSETS.does_asset_exist(folder + "/" + name):
            importer.import_mesh(name[3:], surface, replace, folder, architecture.kit.WORK)


class Station:
    key = KEY
    tag = TAG
    inn_position = (BACK_X - 108, OUTER_Y)

    def __init__(self):
        self.t = L.Town(KEY, TAG, LEVEL)

    def part(self, name, x, y, z, yaw=180, scale=1, folder="Plaza", label=None, stretch=None):
        return self.t.mesh(KIT + name, x, y, yaw=yaw, z=z, scale=scale, stretch=stretch, ground=False, folder=folder, label=label)

    def light(self):
        self.t.lighting(-50, 39, 5.1, (255, 245, 227), sky_intensity=1.2, sky_lower=(0.15, 0.19, 0.23), fog_density=0.092, fog_color=(0.41, 0.68, 0.88),
                        fog_start=7180, exposure=0.25, saturation=0.95, contrast=1.025, bloom=0.32, vignette=0.32, clouds=False)
        for yaw, lux in ((-49, 1.62), (159, 1.24)):
            fill = L.ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 1500), unreal.Rotator(0, -43, yaw))
            fill.light_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
            fill.light_component.set_editor_property("cast_shadows", False)
            fill.light_component.set_editor_property("atmosphere_sun_light", False)
            fill.light_component.set_editor_property("intensity", lux)
            fill.light_component.set_editor_property("light_color", unreal.Color(r=168, g=204, b=255, a=255))
            fill.set_actor_label(KEY + "_Fill_" + str(yaw))
            fill.set_folder_path(L.GENERATED + "/Lighting")

    def deck(self):
        for sign in (-1, 1):
            for j in range(11):
                distance = 875 + 700 * j
                self.part("Road", AXIS + sign * distance, 0, -20, folder="Transit/Spine")
                self.part("Road", AXIS, sign * distance, -20, sign * 90, folder="Transit/Spine")
                if j >= 4:
                    for side in (-1, 1):
                        self.part("Rail", AXIS + sign * distance, side * 485, -14, folder="Transit/Bridge")
                        self.part("Rail", AXIS + side * 485, sign * distance, -14, 90, folder="Transit/Bridge")
            for i in range(-4, 5):
                for j in range(4):
                    path = "MFloor02-700x350-1" if j == 0 else "MFloor01-700x350-1"
                    self.t.mesh(MODULE + path, AXIS + i * 700, sign * (875 + 700 * j), stretch=(2, 1, 1), z=-33, folder="Transit/Tiles", center=True)
            for j in range(4):
                self.part("Rail", 3280, sign * (875 + j * 700), -33, 90, folder="Transit/Bridge")
            for x, y in ((AXIS + sign * 8650, 0), (AXIS, sign * 8650)):
                self.tower(x, y, 860, 45)
        self.t.mesh(MODULE + "MFloor01-350x350-1", AXIS, 0, stretch=(3, 3, 1), z=-33, folder="Transit/Tiles")
        self.part("Plaza", AXIS, 0, -14)
        self.t.mesh(LAB + "LabHoloProjector01_Base", AXIS, 0, scale=1.27, z=132, folder="Plaza")
        globe = self.part("Globe", AXIS, 0, 414, scale=1.22, label=KEY + "_Orrery")
        districts.spin(globe, yaw=14)
        self.t.light(AXIS, 0, 225, (38, 205, 255), 85, 660, "Plaza")
        gate = self.part("Gate", 2040, 0, 409, scale=1.05, folder="Transit/Lock")
        rotor = self.part("Track", 1965, 0, 409, scale=1.05, folder="Transit/Lock")
        districts.spin(rotor, roll=-19)
        self.t.exit(2000, 0, 180, (243, 550, 458), [gate, rotor])
        for side in (-1, 1):
            self.t.light(1920, side * 275, 260, (87, 213, 255), 80, 700, "Transit/Lock")

    def tower(self, x, y, top, yaw=0, scale=2.0, floors=5):
        # Balcony capsules stack in crossed pairs to form a residential tower.
        # 발코니 캡슐을 층마다 엇갈리게 쌓아 주거 타워를 만든다.
        for floor in range(floors):
            turn = yaw + 90 * (floor % 2)
            for side in (0, 180):
                self.t.mesh(BLOCK + "Balcon", *self.t.offset(x, y, turn + side, 226 * scale, 0), yaw=turn + side, scale=scale, z=top - 356 * scale * (floor + 1), folder="Skyline", center=True)

    def shop(self, slot, lot):
        x, y, suite, pod = lot
        yaw = 180
        inn = slot == 7
        role = "Inn" if inn else L.SLOT_NAMES[slot]
        label = KEY + "_Inn" if inn else f"{KEY}_Slot{slot}_{role}Shop"
        folder = "Services/Inn" if inn else "Shops/" + role

        def at(forward, side=0):
            return self.t.offset(x, y, yaw, forward, side)

        self.part("Dock", *at(85), FLOOR - 29, yaw, folder=folder)
        # Two curved composite shells form one open pavilion with a lit screen wall behind the merchant.
        # 곡면 복합재 모듈 두 개로 앞이 트인 매장을 만들고 상인 뒤에 화면 벽을 세운다.
        parts = [self.t.mesh(BLOCK + "C_01_" + model, *at(66, side * 206), yaw=yaw, stretch=(1.6, 1.03, 1.22), z=FLOOR, folder=folder, center=True, label=label + "_Shell" + model) for side, model in ((1, "R"), (-1, "L"))]
        parts.append(self.t.mesh(MODULE + "MWall03-700x350-1", *at(236), yaw=yaw, stretch=(1, 1.08, 1.27), z=FLOOR + 14, folder=folder, center=True))
        parts.append(self.t.mesh(SKYLIGHT, *at(40), yaw=yaw, stretch=(0.86, 1.2, 0.5), z=476, folder=folder, center=True))
        parts.append(self.part("Console", *at(344), 52, yaw, folder=folder))
        parts.append(self.part("Sign" + role, *at(394), 459, yaw, 1.18, folder, label + "_Sign"))
        if suite:
            parts.append(self.t.mesh(BLOCK + "Balcon", *at(60), yaw=yaw, stretch=(1.1, 1.24 * suite, 1.05), z=478, folder=folder, center=True))
        else:
            # The glass and housing share the same pivot, including the offset of the supporting feet.
            # 유리와 본체가 받침대 오프셋을 포함한 같은 피벗을 쓴다.
            scale = 0.42 if slot in (0, 5) else 0.71
            side = 123 if slot in (0, 2, 5) else -166
            for suffix in ("Capsule", "Glass"):
                parts.append(self.t.mesh(LAB + "LabCapsule" + pod + "_" + suffix, *at(-69, side), yaw=yaw, scale=scale, z=480, ground=False, folder=folder))
            if slot in (0, 5):
                parts.append(self.part("Arm", *at(-69, -143), 480, yaw + 90, 0.96, folder))
            elif slot in (1, 6):
                parts.append(self.part("Solar", *at(-37, 126), 480, yaw, 1.05, folder))
            elif slot == 4:
                for lateral in (102, 198):
                    parts.append(self.t.mesh(LAB + "LabBarrels01_1", *at(-106, lateral), yaw=yaw, scale=1.52, z=480, folder=folder))
            else:
                parts.append(self.t.mesh(LAB + "LabHoloProjector01_Base", *at(-53, -160), yaw=yaw, scale=1.55, z=480, folder=folder))
        parts.append(self.t.mesh(LAB + "ControlPanel01", *at(414, 297 if slot == 3 else -297), yaw=yaw + 168, scale=1.1, z=FLOOR, folder=folder))
        body = residents.resident(KEY, slot + 1)
        if inn:
            person = self.t.skeletal(residents.source(body)[0], *at(397), yaw, z=FLOOR, folder=folder, label=label + "_Npc")
            costume = residents.dress(person, KEY, 8)
            parts.append(self.t.mesh(FURNITURE + "Table", *at(516), yaw=yaw, z=FLOOR, folder=folder, center=True))
        else:
            person, costume = residents.spawn(self.t, slot + 1, *at(397), yaw)
            parts.extend(self.t.stall(slot, *at(516), yaw, counter=KIT + "Counter", counter_size=259, cloth=None, banner=None, z=FLOOR, goods_scale=0.81, side_props=False))
        parts.extend([person, *costume])
        self.t.light(*at(560, 95), 231, (255, 226, 196), 14, 435, folder)
        self.t.light(*at(455, -192), 304, (109, 226, 255), 13, 399, folder)
        # Align the tops of the click boxes with the upper roof or the storefront sign.
        # 클릭 영역의 윗면을 2층 지붕이나 1층 간판의 높이에 맞춘다.
        height = 458 if suite else 290
        building = self.t._building(label, *at(108), yaw, (461, 492, height), height + FLOOR)
        building.set_editor_property("inn", inn)
        if not inn:
            building.set_editor_property("slot_index", slot)
            self.t.shops[slot] = {"building": building, "actors": parts, "keeper": person}
        else:
            building.set_editor_property("highlight_actors", parts)
            self.t._focus_light(building)
        portraits.frame(building, person, body, True)

    def garden(self, x, y, index, size=1):
        self.part("Garden", x, y, -36, scale=size, folder="Gardens")
        soil = -36 + 86 * size
        self.t.mesh(PLANT + "Tree_0" + str(1 + index % 6), x, y, yaw=index * 83, height=size * (560 if index % 2 else 680), z=soil, folder="Gardens", center=True)
        for j, (dx, dy) in enumerate(((66, 61), (0, -79), (-79, 45))):
            self.t.mesh(PLANT + ("Flower_01", "Gladis_02", "Flower_02")[j], x + dx * size, y + dy * size, yaw=j * 119, height=74 * size, z=soil - 4, folder="Gardens", center=True)

    def district(self):
        # The edge of the platform opens onto rows of lower residential towers and shuttle docks.
        # 승강장 가장자리 너머로 낮은 주거 타워와 셔틀 계류장이 이어진다.
        for s in (-1, 1):
            for i, (x, y, scale, top) in enumerate(((3790, 1390, 1.03, 336), (4050, 2830, 1.35, 1154), (2990, 4310, 1.12, 875), (1550, 4240, 1.19, 987), (-1240, 3990, 1.1, 540))):
                self.tower(x, s * y, top + s * 129, 24 * i, 1.5 * scale)
            for i in range(6):
                self.tower(5900 + 460 * (i % 2), s * (1320 + i * 1450), 1060 + (i * 418 + s * 320) % 1457, 17 * i, 2.1)
            for j, (x, y, size) in enumerate(((2220, 1820, 1.25), (1990, 798, 0.88), (447, 3060, 1.07), (-1515, 1610, 0.74), (-1930, 742, 0.82), (2365, 3060, 1.15))):
                self.garden(x, s * y, j + s, size)
            for x, y in ((710, 1770), (-1220, 589), (1960, 2910)):
                self.t.mesh(FURNITURE + "Lamp_Post", x, y * s, yaw=-90 * s, scale=0.63, z=-33, folder="Promenade")
            self.t.mesh(FURNITURE + "Bench_02", -1595, INNER_Y * s, yaw=90, scale=0.83, z=-32, folder="Promenade", center=True)
            for j in range(6):
                self.t.mesh(FURNITURE + "Fence_4m", -1790 + 730 * j, s * 3280, yaw=-90 * s, stretch=(1, 2, 1), z=-36, folder="Promenade")
            self.part("Dock", -1790, s * 2220, -43, scale=0.8, folder="Transit/Shuttles")
            self.t.skeletal(HOVER, -1780, s * 2220, -90 * s + 19, 0.86, z=31, folder="Transit/Shuttles")
        self.t.skeletal("/Game/SciFi_Dog/Mesh/SK_SciFi_Dog_Skin1", -776, 197, 204, 2.08, "/Game/SciFi_Dog/Animations/Anim_SciFi_Dog_Idle1", z=-20, folder="Quest")
        point = (-589, 0, 171)
        person, costume = residents.spawn(self.t, 0, *point)
        person.set_actor_location(vec(*point[:2], -20), False, False)
        quest = self.t.quest(*point, npc=person, costume=costume, props=False)
        residents.focus_quest(quest, self.t)
        terminal = self.t.mesh(LAB + "ControlPanel01", -618, -231, yaw=10, scale=1.21, z=-20, folder="Quest")
        self.t.quest_highlights.append(terminal)

    def bake(self, overwrite=False, replace_meshes=False):
        if ASSETS.does_asset_exist(self.t.level) and not overwrite:
            unreal.log(self.t.level + " 유지. 생성 액터를 교체하려면 -TownOverwrite를 지정하세요.")
            return False
        require(not L.LEVELS.is_in_play_in_editor(), "PIE를 종료한 뒤 실행하세요.")
        require(not unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages(), "현재 레벨에 저장하지 않은 변경이 있습니다.")
        dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
        require(not any(package.get_path_name().startswith(KIT) for package in dirty), "저장하지 않은 백야 정거장 메시가 있습니다.")
        L.make_tag(TAG)
        import_kit(replace_meshes)
        self.t.open()
        self.light()
        self.deck()
        self.district()
        for slot, lot in enumerate(LOTS):
            self.shop(slot, lot)
        # Let the visit controller select the overview after streaming.
        # 스트리밍이 끝나면 방문 컨트롤러가 전경 카메라를 선택한다.
        camera = self.t.overview((-5610, 0, 4580), (66, 0, 200), 54)
        unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(camera.get_actor_location(), camera.get_actor_rotation())
        require(not services.install(self, apply=False), "여관이 누락됐습니다.")
        self.t.finish()
        L.write_report(KEY + "/Square.json", self.t.report)
        return True

    def bake_arena(self, overwrite=False):
        if ASSETS.does_asset_exist(ARENA) and not overwrite:
            return
        require(not L.LEVELS.is_in_play_in_editor() and not unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages(), "전투장 생성 전에 PIE를 종료하고 레벨을 저장하세요.")
        self.t.level = ARENA
        self.t.open()
        self.light()
        # Lay the concourse just below the combat grid and keep the camera approach clear.
        # 전투 격자 바로 아래에 갑판을 깔고 카메라가 접근하는 쪽을 비워 둔다.
        cx, cy = -300, 400
        for i in range(-4, 4):
            for j in range(-3, 3):
                tile = "MFloor02-700x350-1" if i in (-4, 3) else "MFloor01-700x350-1"
                floor = self.t.mesh(MODULE + tile, cx + 350 * i + 175, cy + 700 * j + 350, center=True, folder="Deck")
                origin, extent = floor.get_actor_bounds(False)
                floor.set_actor_location(floor.get_actor_location() - vec(0, 0, origin.z + extent.z + 8), False, False)
        for j in range(-3, 3):
            self.part("Road", cx, cy + 700 * j + 350, -2, 90 if j < 0 else -90, stretch=(1, 1.55, 0.2), folder="Runway")
        self.part("Gate", cx, cy + 1800, 385, -90, 0.92, "Lock")
        districts.spin(self.part("Track", cx, cy + 1730, 385, -90, 0.92, "Lock"), roll=-19)
        for side in (-1, 1):
            x = cx + side * 1225
            for j in range(-3, 3):
                self.part("Rail", cx + side * 1370, cy + 700 * j + 350, -15, 90, folder="Edge")
            for y in (-560, 560):
                self.part("Console", x, cy + y, 0, 90 - side * 90, 0.72, "Edge")
            self.garden(x, cy + 1280, side, 0.66)
            self.part("Solar", x, cy - 1380, 0, 90, 0.8, "Edge")
            for j in range(5):
                self.part("Tower", cx + side * (2010 + 260 * (j % 2)), cy + j * 940 - 1810, -3460 + j * 167, scale=0.95, folder="Skyline")
            self.part("Tower", cx + side * 857, cy + 2690, -2410, scale=1.1, folder="Skyline")
        for actor in L.ACTORS.get_all_level_actors():
            if str(actor.get_folder_path()).split("/")[0] != L.GENERATED:
                continue
            for component in actor.get_components_by_class(unreal.PrimitiveComponent):
                component.set_collision_profile_name("NoCollision")
                component.set_editor_property("can_ever_affect_navigation", False)
            if isinstance(actor, unreal.PostProcessVolume):
                settings = actor.get_editor_property("settings")
                settings.set_editor_property("weighted_blendables", unreal.WeightedBlendables())
                actor.set_editor_property("settings", settings)
        self.t.save()


if __name__ == "__main__":
    _, switches, _ = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    Station().bake("TownOverwrite" in switches, "ArchitectureOverwrite" in switches)
    Station().bake_arena("ArenaOverwrite" in switches)
    if not ASSETS.does_asset_exist(L.THEME_DIR + "/DA_TownTheme_" + KEY):
        L.theme_asset(KEY, TAG, L.LEVEL_DIR + "/" + LEVEL, combat=ARENA)
