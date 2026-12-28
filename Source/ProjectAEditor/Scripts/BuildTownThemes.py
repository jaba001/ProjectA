import math
import random
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import BakeTownArenas as courts
import NeonMarket as neon
import TownDistricts as districts
import TownFronts as fronts
import TownKits as kits
import TownMarketRows as market
import TownPortraits as portraits
import TownResidents as residents
import TownServices as services
import TownThemeLib as L
from TownThemeLib import ACTORS, ASSETS, BIOMS, DUNGEON, FOREST, require, vec

KIT = "/Game/User_JeHoon/Town/Architecture/SM_"
ARENAS = "/Game/User_JeHoon/LEVEL/Arenas/Arena_"
CART = DUNGEON + "/carts/SM_PROP_cart_barrel_dungeon"
BARREL = DUNGEON + "/container/SM_PROP_barrel_dungeon_02"
CRATE = DUNGEON + "/container/SM_PROP_crate_dungeon_01"
BOULDERS = [FOREST + f"/SM_Big_Rock_{i}" for i in (1, 2, 3)]
TREES = [FOREST + "/SM_Oak_Tree", FOREST + "/SM_Poplar_Tree", FOREST + "/SM_Birch_Tree"]
# Towns with a pack kit bring their own look. The rest list their shop halls and sky.
# 팩 키트가 있는 마을은 모듈의 설정을 쓰고 나머지는 점포 건물과 하늘을 여기서 정한다.
DISTRICTS = {**dict.fromkeys(kits.KITS), **districts.DISTRICTS, "Cat": ("HGIHHGI", "spring")}
HALLS = {"H": "Hearth", "I": "Inn", "G": "Guild"}
AWNINGS = ["Wine", "Indigo", "Sea", "Copper", "Moss", "Ruby", "Indigo"]
SKIES = {
    "gold": (5.4, (255, 218, 169), (0.73, 0.57, 0.37), -36, 52),
    "clear": (5.9, (255, 241, 217), (0.48, 0.67, 0.82), -47, -59),
    "spring": (5.3, (255, 225, 202), (0.78, 0.55, 0.55), -51, 44),
    "neon": (2.8, (167, 179, 255), (0.10, 0.09, 0.24), -49, -46),
}
# The quest giver stands on the opposite side of the aisle here.
# 퀘스트 담당자가 통로 반대편에 서는 마을이다.
QUEST_OPPOSITE = {"WorldTree", "Abyss", "MageTower", "HotSpring", "Moonlight", "Spider", "CherryBlossom", "Caravan", "TreasureChest", "OrcTribe"}
# Cloaked keepers get a face light in these towns.
# 망토를 두른 상인의 얼굴에 조명을 더하는 마을이다.
CLOAK_LIT = {"Clockwork", "TurtleShell", "WorldTree", "PopupBook", "ThiefAlley", "Abyss", "Capital", "Colosseum", "Circus", "Sanctuary", "MageTower", "Cyberpunk"}
SHOP_EYE = 945
SHOP_ORIGIN = fronts.SHOP_ORIGIN
KEEPER_OFFSET = 371
LOOSE_SCENERY = {
    "Market", "Street", "Garden", "Gardens", "Fields", "Graves", "Ore", "Loot", "Cargo", "Guard", "Casks", "Drifts", "Caravan", "Pennants", "Fair", "Caps", "Geodes",
}


class District:
    def __init__(self, key, battle):
        self.key = key
        self.battle = battle
        self.rng = random.Random(key + ("Court" if battle else "Town"))
        self.halls, self.sky = DISTRICTS[key] or ("", "")
        self.pack = kits.KITS.get(key)
        # A kit can lay out its own streets. Each stall is x, y and yaw in the shared slot order, followed by the inn's x and y.
        # 키트가 자체 거리 배치를 정할 수 있다. 공통 슬롯 순서의 x·y·방향 목록과 여관의 x·y를 적는다.
        self.stalls, self.inn_position = getattr(self.pack, "LAYOUT", None) or market.layout(key)
        # Ground height of raised lots by slot. 7 is the inn and "exit" the gate.
        # 높은 터에 세운 상점의 바닥 높이를 슬롯별로 적는다. 7은 여관, "exit"는 출구다.
        self.lifts = getattr(self.pack, "LIFTS", {})
        self.tag = "Town.Theme." + {"WheatField": "Basic", "HotSpring": "Snow", "Lava": "Volcano"}.get(key, key)
        self.t = L.Town(key, self.tag, "Town_" + key)
        if battle:
            self.t.level = ARENAS + key
        self.turn = 90 if battle else 0

    def point(self, x, y):
        return (-300 - y, 400 + x) if self.battle else (x, y)

    def in_shop_view(self, x, y, radius):
        for sx, sy, yaw in self.stalls:
            a = math.radians(yaw)
            dx, dy = x - sx, y - sy
            depth = dx * math.cos(a) + dy * math.sin(a)
            side = dy * math.cos(a) - dx * math.sin(a)
            width = max(44, min(247, (SHOP_EYE - depth) * 0.51))
            if 285 - radius < depth < SHOP_EYE + radius and abs(side) < width + radius:
                return True
        return False

    def place(self, name, x, y, yaw=180, scale=1, z=0, folder="District", **kw):
        # Cull loose scenery in the shop camera cones before baking the market.
        # 장터를 저장하기 전에 상점 카메라의 시야 안에 걸리는 주변 소품은 제외한다.
        if (not self.battle and folder in LOOSE_SCENERY
                and self.in_shop_view(x, y, kw.get("size", 224) * 0.55)):
            return None
        external = name.startswith("/")
        return self.t.mesh(name if external else KIT + name, *self.point(x, y), yaw=yaw + self.turn, scale=scale, z=z, folder=folder, center=external, ground=external, **kw)

    def light(self, x, y, z, power=24, reach=500, hue=(255, 157, 71)):
        self.t.light(*self.point(x, y), z, hue, power, reach)

    def lighting(self):
        look = self.pack.LOOK if self.pack else {}
        lux, sun, air, pitch, angle = look["sky"] if self.pack else SKIES[self.sky]
        if self.sky == "neon":
            self.t.lighting(pitch, angle + self.turn, lux, sun, sky_intensity=0.78, sky_lower=(0.09, 0.10, 0.22), fog_density=0.051, fog_color=air,
                            fog_start=2350 if self.battle else 6350, exposure=0.36, saturation=1.02, contrast=1.025, bloom=0.74, vignette=0.43, clouds=False, sky_tint=(0.16, 0.13, 0.46))
            return
        self.t.lighting(
            pitch,
            angle + self.turn,
            lux,
            sun,
            sky_intensity=1.23,
            sky_lower=(0.13, 0.14, 0.17),
            fog_density=look.get("fog_density", 0.032),
            fog_falloff=look.get("fog_falloff", 0.2),
            fog_color=air,
            fog_start=look.get("fog_start", 2350 if self.battle else 6100),
            exposure=look.get("exposure", 0.89 if lux > 4 else 1.08),
            saturation=look.get("saturation", 0.81),
            gamma=look.get("gamma", 1.0),
            contrast=1.035,
            bloom=0.32,
            vignette=0.43,
            clouds=False,
        )
        # Soft sky bounce stays independent of real-time sky capture while streamed levels switch.
        # 스트리밍 전환 때 실시간 하늘 캡처와 무관하게 그늘의 반사광을 유지한다.
        for yaw, intensity in [(-29, 1.48), (152, 0.85)]:
            fill = ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 1500), unreal.Rotator(0, -46, yaw + self.turn))
            fill.light_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
            fill.light_component.set_editor_property("cast_shadows", False)
            fill.light_component.set_editor_property("atmosphere_sun_light", False)
            fill.light_component.set_editor_property("intensity", intensity)
            fill.light_component.set_editor_property("light_color", unreal.Color(r=177, g=207, b=255, a=255))
            fill.set_folder_path("Generated/Lighting")

    def ground(self):
        self.t.ground(L.ground_instance("MI_Meadow", BIOMS + "/Biom_Green/Textures/T_Grass", (0.58, 0.54, 0.36), 610), 60000, -71)
        r = 1 if self.battle else 2
        for i in range(-r, r + 1):
            for j in range(-r, r + 1):
                if not self.battle and (i == -2 or (i == 2 and j != 0)):
                    continue
                self.place("PavingStone", 1200 * i, 1200 * j, 0, z=-10, folder="Masonry")
        if not self.battle:
            self.place("Bridge", -2376, 0, 0, z=-10, folder="Waygate")
            for sign in (-1, 1):
                for i in range(6):
                    self.place("Parapet", -1497 + i * 600, sign * 2945, 0, z=-12, folder="Masonry")
                for i in range(2):
                    self.place("Parapet", 1746, sign * (2104 + i * 600), 90, z=-12, folder="Masonry")
                    self.place("Parapet", -1765, sign * (556 + i * 604), 90, z=-12, folder="Masonry")
        self.place("CourtThorn", 0, 0, 0, 1 if self.battle else 0.82, folder="Inlay")
        self.place("Seal" + self.key, 0, 0, 0, 1.12 if self.battle else 0.94, 2.1, "Inlay")
        for sign in (-1, 1):
            if self.battle:
                self.place("Parapet", 1202, sign * 864, 90, z=-16, folder="Gallery")
                self.place("Parapet", 35, sign * 1488, 0, z=-16, folder="Gallery")
            else:
                self.place(BARREL, -227, 1246 * sign, 87, height=102, z=-10, folder="Market")
                self.place(CRATE, -149, 1299 * sign, 108, size=92, z=-10, folder="Market")
                self.place("Garden", -259, 1287 * sign, 86, 0.67, -20, "Market")

    def shop_style(self, slot):
        style = "House" + self.key if self.halls[slot] == "X" else HALLS[self.halls[slot]]
        fabrics = districts.AWNINGS.get(self.key, AWNINGS)
        return style, fabrics[slot % len(fabrics)]

    def shop_lights(self, slot, location):
        x, y, yaw = location

        def offset(d, s):
            return self.t.offset(x, y, yaw, d, s)

        if self.pack:
            for forward, side, height, power, reach, hue in self.pack.SHOP_LIGHTS:
                self.light(*offset(forward, side), height, power, reach, hue)
        elif self.key == "Cyberpunk":
            self.light(*offset(548, 62), 216, 31, 412, (255, 228, 208))
        else:
            self.light(*offset(548, 62), 196, 37, 412)
        if residents.ROSTERS[self.key][slot + 1] in residents.CLOAKS and self.key in CLOAK_LIT:
            self.light(*offset(523, -85), 143, 19, 265, (188, 202, 255))

    def encounter_spot(self):
        x, y, yaw = self.stalls[L.CLOSED_SLOT]
        return (*self.t.offset(x, y, yaw, KEEPER_OFFSET, 0), yaw)

    def host_encounter(self):
        first = set(ACTORS.get_all_level_actors()) if L.CLOSED_SLOT in self.lifts else None
        services.host_encounter(self)
        self.shop_lights(L.CLOSED_SLOT, self.stalls[L.CLOSED_SLOT])
        self.raise_new(first, L.CLOSED_SLOT)

    def merchant(self, slot, location):
        x, y, yaw = location
        group = f"Shops/{L.SLOT_NAMES[slot]}"
        first = set(ACTORS.get_all_level_actors()) if slot in self.lifts else None

        def offset(d, s):
            return self.t.offset(x, y, yaw, d, s)

        if self.key == "Cyberpunk":
            actors = neon.facade(self, slot, location, group)
            half = neon.shop_half(slot)
            actors.extend(self.t.stall(slot, *offset(fronts.COUNTER_OFFSET, 0), yaw, counter=neon.DESK, banner=None, cloth=None,
                                       counter_size=253, z=-8, goods_scale=0.9, counter_turn=0, side_props=False))
        else:
            counter, counter_size = self.pack.COUNTER if self.pack else (KIT + "Counter", 258)
            if self.pack:
                actors = self.pack.facade(self, slot, location, group)
                half = self.pack.half(slot)
            else:
                parts, half = fronts.shop(self, slot, *self.shop_style(slot))
                actors = [part.place(self, location, group) for part in parts]
            actors.extend(self.t.stall(slot, *offset(fronts.COUNTER_OFFSET, 0), yaw, counter=counter, banner=None, cloth=None, counter_size=counter_size, z=-9, goods_scale=getattr(self.pack, "GOODS_SCALE", 0.9)))
        person, costume = residents.spawn(self.t, slot + 1, *offset(KEEPER_OFFSET, 0), yaw)
        actors.extend([person, *costume])
        self.shop_lights(slot, location)
        if slot == 3:
            self.light(*offset(603, -175), 194, 27, 361, (254, 211, 158))
        label = f"{self.key}_Slot{slot}_{L.SLOT_NAMES[slot]}Shop"
        if self.key != "Cyberpunk":
            for s in (-1, 1):
                actors.append(self.place(self.rng.choice(self.pack.CRATES if self.pack else [BARREL, CRATE]), *offset(321, s * 314), yaw + 12, height=self.rng.randint(79, 131), z=-10, folder=group))
            if not self.pack:
                fronts.workshop_effects(self, slot, location, label, {}, True)
        building = self.t._building(label, *offset(SHOP_ORIGIN, 0), yaw, half, half[2] - 5)
        building.set_editor_property("slot_index", slot)
        portraits.frame(building, person, residents.ROSTERS[self.key][slot + 1], True)
        building.set_editor_property("departure", False)
        building.set_editor_property("quest_giver", False)
        self.t.shops[slot] = {"building": building, "actors": actors, "keeper": person}
        self.raise_new(first, slot)

    def raise_new(self, before, lot):
        # Lift everything the lot just added, so facades are authored at ground level.
        # 외관은 평지 기준으로 만들고 그 터에 새로 놓인 액터를 한꺼번에 올린다.
        if before is None:
            return
        for actor in ACTORS.get_all_level_actors():
            if actor not in before and actor.get_attach_parent_actor() is None:
                actor.set_actor_location(actor.get_actor_location() + vec(0, 0, self.lifts[lot]), False, True)

    def market(self):
        market.clear_storefronts(self.key, ACTORS.get_all_level_actors())
        for i, location in enumerate(self.stalls):
            slot = (0, 3, 1, 5, 4, 2, 6)[i]
            if slot != L.CLOSED_SLOT:
                self.merchant(slot, location)
        gate = getattr(self.pack, "EXIT", (1775, 0, 180))
        first = set(ACTORS.get_all_level_actors()) if "exit" in self.lifts else None
        if self.pack:
            exit_actors = self.pack.gateway(self)
        elif self.key in districts.DISTRICTS:
            exit_actors = [districts.gateway(self)]
        else:
            exit_actors = [self.place("GateStone", 1775, 0, 180, 1.05, -10, "Waygate")]
        self.t.exit(*gate, (215, 389, 418), exit_actors)
        self.raise_new(first, "exit")
        position = getattr(self.pack, "QUEST", (-206, 376 if self.key in QUEST_OPPOSITE else -376, 184))
        person, costume = residents.spawn(self.t, 0, *position)
        quest = self.t.quest(*position, props=self.key != "Cyberpunk", npc=person, costume=costume)
        residents.focus_quest(quest, self.t)
        if self.pack:
            self.t.overview(*self.pack.OVERVIEW)
        elif self.key in districts.DISTRICTS:
            self.t.overview((-4780, 0, 4380), (151, 0, 321), 55 if self.key == "Cyberpunk" else 59)
        else:
            self.t.overview((-4780, 0, 4380), (143, 0, 273), 54)

    def landscape(self):
        rng = self.rng
        if self.battle:
            self.place("GateStone", 1710, 0, 180, 1.14, -10, "Waygate")
            for s in (-1, 1):
                for j in range(3):
                    self.place(HALLS[self.halls[j + (3 if s == 1 else 0)]], 1820 - j * 995, s * (1060 + 680 * min(j, 1)), 180 + 48 * s, 0.98, -43, "Street")
        for sign in (-1, 1):
            for i in range(6):
                x = rng.randint(-1590, 1950)
                y = sign * rng.randint(2630, 3260)
                h = rng.randint(600, 1580)
                self.place(rng.choice(TREES), x, y, rng.randrange(360), height=h, z=-135, folder="Grove")
            for i in range(3):
                self.place(rng.choice(BOULDERS), 1800 + i * 1280, sign * rng.randint(3180, 4760), i * 37, size=2300, z=-360, folder="Ridge")
            for j in range(5):
                x, y = rng.randint(2150, 3300), sign * (j * 590 + 690)
                self.place(rng.choice(TREES), x, y, rng.randrange(360), height=rng.randint(790, 1730), z=-145, folder="Grove")
        for i in range(11):
            x, y = rng.randint(4320, 6100), -6500 + 1300 * i
            self.place(rng.choice(BOULDERS), x, y, rng.randrange(360), size=rng.randint(1550, 2550), z=-536, folder="Ridge")
            if abs(y) > 1500:
                self.place(HALLS[rng.choice(self.halls)], x - 890, y, 180 + rng.randint(-30, 30), rng.uniform(1.1, 1.67), -48, "Skyline")
        self.decor()
        self.place("Inn", 2434, -894, 164, 1.02, -74, "Landmark")
        self.place("Hearth", 2780, 1170, 197, 1.33, -74, "Landmark")
        for i in range(8):
            a = math.radians(22.5 + 45 * i)
            if not self.battle and i not in (0, 3, 5, 6):
                continue
            r = 1025 if self.battle else 848
            x, y = r * math.cos(a), r * math.sin(a)
            self.place("Beacon", x, y, 0, 0.74 if self.battle else 1, -10, "Lights")
            self.light(x, y, 174 if self.battle else 217, 22)
        for s in (-1, 1):
            locations = [(498, 1330), (-559, 1352), (1260, 599)] if self.battle else [(-1720, 956), (-1630, 2013), (920, 2445), (1830, 1488)]
            for x, y in locations:
                for j in range(4):
                    path = rng.choice([CRATE, BARREL, BARREL, CART] if j == 0 else [FOREST + "/SM_Fern", FOREST + "/SM_Bush", FOREST + "/SM_Rock_2"])
                    self.place(path, x + rng.randint(-124, 124), s * (y + rng.randint(-125, 125)), rng.randrange(360), size=(228 if not j else rng.randint(86, 201)), z=-15, folder="Street")
        if not self.battle:
            self.place(CART, -1595, -611, 211, size=315, z=-10, folder="Street")

    def decor(self):
        # Group related objects by landmarks and sight lines, leaving the central play surface clear.
        # 중앙 전투 구역을 비워 두고 랜드마크와 시선 방향에 따라 소품을 묶는다.
        rng = self.rng
        for s in (-1, 1):
            beds = [(-246, 1230), (1208, 605), (846, 971)] if self.battle else [(-1590, 805), (-1213, 2071), (442, 2340), (1550, 1720), (-1655, 1720)]
            for x, y in beds:
                for j in range(3):
                    self.place("Garden", x + 105 * j, s * y + rng.randint(-96, 96), rng.randint(0, 360), rng.uniform(0.78, 1.34), -21, "Garden")
            if not self.battle:
                self.place(rng.choice(TREES), -1720, s * 2250, 13, height=1038, z=-143, folder="Foreground")
            px, py = (996, s * 648) if self.battle else (463, s * 188)
            self.t.creature("cat", *self.point(px, py), self.turn + 212, 1.6 if self.battle else 0.52, -9)
            self.place(BARREL, 1584, s * 729, 28, height=167, z=-15, folder="Casks")
        if self.battle:
            return
        # Keep the entrance sightline low.
        # 입구는 시야를 가리지 않는 높이로 둔다.
        for s in (-1, 1):
            for i in range(3):
                self.place("Garden", -1441, s * (547 + i * 154), 82 + i * 13, 1.27, -12, "Gardens")
            self.t.creature("cat", -1219, s * 467, 181 + 58 * s, 0.68, -9)

    def protect_grid(self, actor):
        # Keep scenery out of the playing area and the line of sight from the combat camera.
        # 전투 구역과 전투 카메라의 시야에 들어오는 장식은 중앙에서 바깥쪽으로 옮긴다.
        if not isinstance(actor, (unreal.StaticMeshActor, unreal.SkeletalMeshActor)):
            return
        origin, extent = actor.get_actor_bounds(False)
        if origin.z + extent.z <= 3:
            return
        dx, dy = origin.x + 300, origin.y - 400
        gap_x, gap_y = abs(dx) - extent.x, abs(dy) - extent.y
        if gap_x > 735 or gap_y > 845:
            return
        if gap_x >= gap_y:
            change = vec(math.copysign(745 - gap_x, dx), 0)
        else:
            change = vec(0, math.copysign(855 - gap_y, dy))
        actor.set_actor_location(actor.get_actor_location() + change, False, False)

    def bake(self, overwrite):
        if self.battle and self.pack:
            # The battlefield of a finished town is cut from that town level.
            # 완성된 마을의 전투장은 그 마을 레벨에서 잘라 만든다.
            courts.bake(self.key, overwrite)
            return
        if ASSETS.does_asset_exist(self.t.level) and not overwrite:
            return
        if self.pack:
            self.pack.prepare()
        self.t.open()
        self.lighting()
        if self.pack:
            self.pack.compose(self)
        elif self.key in districts.DISTRICTS:
            districts.compose(self)
        else:
            self.ground()
            self.landscape()
        if not self.battle:
            self.market()
            services.install(self, apply=True)
            self.t.finish()
        else:
            for actor in ACTORS.get_all_level_actors():
                if str(actor.get_folder_path()).split("/")[0] != L.GENERATED:
                    continue
                self.protect_grid(actor)
                for component in actor.get_components_by_class(unreal.PrimitiveComponent):
                    component.set_collision_profile_name("NoCollision")
                    component.set_editor_property("can_ever_affect_navigation", False)
                if isinstance(actor, unreal.PostProcessVolume):
                    settings = actor.get_editor_property("settings")
                    settings.set_editor_property("weighted_blendables", unreal.WeightedBlendables())
                    actor.set_editor_property("settings", settings)
            self.t.save()
        unreal.log("District baked " + self.t.level + " " + str(self.t.report["warnings"]))
        L.write_report(self.key + ("/Court.json" if self.battle else "/Square.json"), self.t.report)


def run(modes=(False, True)):
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    keys = options["TownOnly"].split(",") if "TownOnly" in options else list(DISTRICTS)
    require(set(keys).issubset(DISTRICTS), "마을 이름 오류")
    for key in keys:
        for battle in modes:
            District(key, battle).bake("TownOverwrite" in switches)
        if set(modes) != {False, True}:
            continue
        path = L.THEME_DIR + "/DA_TownTheme_" + key
        if not ASSETS.does_asset_exist(path):
            town = District(key, False)
            L.theme_asset(key, town.tag, town.t.level, combat=ARENAS + key)


if __name__ == "__main__":
    run()
