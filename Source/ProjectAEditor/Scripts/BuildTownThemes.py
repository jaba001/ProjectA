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
from TownThemeLib import ACTORS, ASSETS, BIOMS, DUNGEON, FOREST, ICE, require, vec

KIT = "/Game/User_JeHoon/Town/Architecture/SM_"
ARENAS = "/Game/User_JeHoon/LEVEL/Arenas/Arena_"
MOUNTAIN = ICE + "/DR_Ice_Mountain/StaticMesh/SM_"
SHARD = MOUNTAIN + "Ice_Shard_A"
STATUE = ICE + "/EXO_RockyRuins/StaticMesh/SM_Statue01"
FIRE = fronts.FIRE
SMOKE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"
CART = DUNGEON + "/carts/SM_PROP_cart_barrel_dungeon"
BARREL = DUNGEON + "/container/SM_PROP_barrel_dungeon_02"
CRATE = DUNGEON + "/container/SM_PROP_crate_dungeon_01"
GRAVE = DUNGEON + "/furniture/SM_PROP_gravestone_dungeon_02"
CHEST = DUNGEON + "/container/SM_PROP_chest_dungeon_02"
GOLD = DUNGEON + "/small_deco/SM_PROP_goldpile_dungeon_02"
WEB = DUNGEON + "/environment/SM_PROP_spiderweb_dungeon_01"
TUSK = ICE + "/EX_Env_Ice_1/StaticMesh/SM_Log_Spikes_1"
CAULDRON = L.DMV + "/SM_Cauldron_01"
SHROOM = L.LOWPOLY + "/SM_Env_mushroom_17"
SKULL = ICE + "/Env_Ice_DecoDetailAssets/StaticMesh/SM_EX_EnvAssets_Skull5"
BOULDERS = [FOREST + f"/SM_Big_Rock_{i}" for i in (1, 2, 3)]
SNOW = [MOUNTAIN + "Snowy_Pine_Tree", ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Pine1"]
PINES = [FOREST + "/SM_Pine", FOREST + "/SM_Pine_2"]
TREES = {
    "grove": [FOREST + "/SM_Oak_Tree", FOREST + "/SM_Poplar_Tree", FOREST + "/SM_Birch_Tree"],
    "snow": SNOW,
    "pine": PINES,
    "sand": [L.KOBO + f"/SM-Palm/SM-Palm-0{i}" for i in (1, 3, 5)],
    "cherry": [BIOMS + f"/Biom_Red/StaticMeshes/SM_Tree_{i}" for i in (1, 2, 3, 4)],
    "bamboo": [BIOMS + "/Biom_Bamboo/StaticMeshes/SM_Bamboo", BIOMS + "/Biom_Bamboo/StaticMeshes/SM_Bamboo_2"],
    "dead": [BIOMS + "/Biom_Dark/StaticMeshes/SM_Tree_1"],
    "ash": ["Basalt"],
}
# Paving, heraldry, architecture sequence, orchard, light, plan and principal silhouette.
# 포장·문장·건축 조합·수목·채광·배치·중심 실루엣.
DISTRICTS = {
    **districts.DISTRICTS,
    "WheatField": ("Stone", "Crown", "HIMGGHI", "grove", "gold", 4, "Windmill"),
    "HotSpring": ("Ash", "Lotus", "IMGIGMH", "snow", "ice", 2, "Inn"),
    "Lava": ("Slate", "Kiln", "VAVBVBA", "ash", "ember", 1, "Vault"),
    "KnightFortress": ("Ash", "Keep", "BMBGBMB", "pine", "clear", 3, "Bastion"),
    "MagicSchool": ("Stone", "Lotus", "TGMTTGM", "cherry", "dusk", 1, "Belfry"),
    "Moonlight": ("Ash", "Lotus", "TBADABT", "dead", "moon", 2, STATUE),
    "Vampire": ("Slate", "Sect", "AMABAMA", "dead", "red", 3, "Abbey"),
    "Witch": ("Slate", "Grove", "GAHIGTA", "dead", "witch", 0, CAULDRON),
    "Skeleton": ("Ash", "Sect", "BAAVBVA", "dead", "moon", 1, DUNGEON + "/environment/SM_PROP_skeleton_skull_dungeon"),
    "Spider": ("Slate", "Dusk", "AIAVVIA", "dead", "witch", 2, "Abbey"),
    "Crystal": ("Ash", "Lotus", "TVTDTAT", "pine", "violet", 3, "Amethyst"),
    "SkyIsland": ("Cream", "Deep", "GTBDTGG", "grove", "clear", 0, "Belfry"),
    "Glacier": ("Ash", "Deep", "MBVVBMG", "snow", "moon", 3, SHARD),
    "Mushroom": ("Stone", "Grove", "DSHGDHS", "pine", "violet", 1, "Mushroom"),
    "CherryBlossom": ("Stone", "Grove", "GSHIGHS", "cherry", "spring", 2, "Pagoda"),
    "Bamboo": ("Ash", "Grove", "GGIGGIG", "bamboo", "mist", 3, "Pagoda"),
    "DesertOasis": ("Cream", "Temple", "DSDVSDS", "sand", "gold", 1, "Dome"),
    "SaltLake": ("Cream", "Deep", "DBTDDBT", "sand", "ice", 0, SHARD),
    "PirateHarbor": ("Ash", "Harbor", "IGMHIIG", "pine", "mist", 1, "Sail"),
    "WaterCity": ("Stone", "Harbor", "DGITDGH", "grove", "clear", 3, "Sail"),
    "Festival": ("Stone", "Crown", "SHGISTH", "cherry", "dusk", 0, "Silk"),
    "Caravan": ("Cream", "Sun", "SSISSHS", "sand", "red", 2, "Silk"),
    "Giant": ("Stone", "Harbor", "IHMIHIM", "grove", "gold", 3, BARREL),
    "TreasureChest": ("Slate", "Temple", "VDBVDBV", "ash", "gold", 2, CHEST),
    "Cat": ("Stone", "Thorn", "HGIHHGI", "grove", "spring", 1, "Inn"),
    "DwarfMine": ("Slate", "Keep", "VBVIBVB", "ash", "dusk", 3, "Winch"),
    "DragonBones": ("Ash", "Kiln", "BVAIVBA", "dead", "ember", 0, SKULL),
    "OrcTribe": ("Stone", "Forge", "ISISBIS", "pine", "red", 2, TUSK),
    "GoblinJunk": ("Slate", "Harbor", "VIBIVHI", "ash", "mist", 0, "Vault"),
}
HALLS = dict(zip("HIGMBAVDST", ("Hearth", "Inn", "Guild", "Manor", "Bastion", "Abbey", "Vault", "Dome", "Silk", "Belfry")))
AWNINGS = ["Wine", "Indigo", "Sea", "Copper", "Moss", "Ruby", "Indigo"]
SKIES = {
    **districts.SKIES,
    "gold": (5.4, (255, 218, 169), (0.73, 0.57, 0.37), -36, 52),
    "clear": (5.9, (255, 241, 217), (0.48, 0.67, 0.82), -47, -59),
    "spring": (5.3, (255, 225, 202), (0.78, 0.55, 0.55), -51, 44),
    "ice": (4.7, (216, 238, 255), (0.43, 0.65, 0.81), -31, 68),
    "mist": (3.8, (217, 235, 239), (0.28, 0.43, 0.44), -53, -81),
    "moon": (2.9, (143, 186, 255), (0.11, 0.19, 0.35), -47, 67),
    "violet": (3.7, (201, 171, 255), (0.31, 0.18, 0.45), -54, -52),
    "witch": (2.6, (131, 212, 202), (0.08, 0.24, 0.25), -54, 57),
    "red": (3.9, (255, 158, 126), (0.42, 0.12, 0.15), -30, 106),
    "ember": (3.4, (255, 163, 126), (0.39, 0.12, 0.07), -47, 73),
    "dusk": (3.6, (223, 196, 255), (0.27, 0.22, 0.39), -38, -61),
}
SHOP_EYE = 945
SHOP_ORIGIN = fronts.SHOP_ORIGIN
LOOSE_SCENERY = {
    "Market", "Street", "Garden", "Gardens", "Fields", "Graves", "Ore", "Loot", "Cargo", "Guard", "Casks", "Drifts", "Caravan", "Pennants", "Fair", "Caps", "Geodes",
}


class District:
    def __init__(self, key, battle):
        self.key = key
        self.battle = battle
        self.rng = random.Random(key + ("Court" if battle else "Town"))
        self.stone, self.crest, self.halls, self.wood, self.sky, self.plan, self.hero = DISTRICTS[key]
        self.stalls, self.inn_position = market.layout(key)
        self.pack = kits.KITS.get(key)
        self.tag = "Town.Theme." + {"WheatField": "Basic", "HotSpring": "Snow", "Lava": "Volcano"}.get(key, key)
        self.t = L.Town(key, self.tag, "Town_" + key)
        if battle:
            self.t.level = ARENAS + key
        self.turn = 90 if battle else 0
        self.pier = key in ("PirateHarbor", "WaterCity", "Caravan", "GoblinJunk", "Giant", "OrcTribe")
        self.gate = "Gate" + ("Cream" if self.stone == "Cream" else "Slate" if self.stone == "Slate" else "Stone")

        if key in ("CherryBlossom", "Bamboo", "Crystal", "Glacier", "Moonlight", "SkyIsland", "MagicSchool", "SaltLake", "Mushroom", "Witch"):
            self.gate = "MoonGate"
        if key == "DragonBones":
            self.gate = "Ribs"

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
        if name == "Basalt":
            scale = min(1.42, kw.pop("height", 823) / 823)
        if name in TREES["dead"]:
            z -= 289
        if self.key == "CherryBlossom" and name in TREES["cherry"]:
            pink = require(unreal.load_asset(L.MATERIAL_DIR + "/MI_Cherry_Leaves"), "벚꽃 잎")
            kw["swap"] = {"Leaves": pink, "leaves": pink}
        return self.t.mesh(name if external else KIT + name, *self.point(x, y), yaw=yaw + self.turn, scale=scale, z=z, folder=folder, center=external, ground=external, **kw)

    def light(self, x, y, z, power=24, reach=500, hue=(255, 157, 71)):
        self.t.light(*self.point(x, y), z, hue, power, reach)

    def lighting(self):
        lux, sun, air, pitch, angle = SKIES[self.sky]
        look = self.pack.LOOK if self.pack else {}
        lux, sun, air, pitch, angle = look.get("sky", (lux, sun, air, pitch, angle))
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
        water = self.key in ("HotSpring", "SaltLake", "WaterCity", "PirateHarbor", "Moonlight", "DesertOasis", "Witch")
        texture = BIOMS + "/Biom_Dark/Textures/T_Gravel"
        if water:
            mi = L.ground_instance("MI_Tidal", texture, (0.14, 0.54, 0.64), 1200, 0.6, 0.15, (0.01, 0.095, 0.12), (7, 2))
        elif self.key == "Lava":
            mi = L.ground_instance("MI_Magma", texture, (0.67, 0.12, 0.01), 750, 0.58, 0.32, (5, 0.41, 0.025), (10, 5))
        elif self.wood == "snow":
            mi = L.ground_instance("MI_Alpine", ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (0.74, 0.85, 1), 580)
        elif self.wood == "sand":
            mi = L.ground_instance("MI_Dune", BIOMS + "/Biom_Desert/Textures/T_Sand", (0.86, 0.59, 0.31), 610)
        elif self.wood in ("ash", "dead"):
            mi = L.ground_instance("MI_Cinder", texture, (0.36, 0.34, 0.32), 520)
        else:
            mi = L.ground_instance("MI_Meadow", BIOMS + "/Biom_Green/Textures/T_Grass", (0.58, 0.54, 0.36), 610)
        if self.key == "SkyIsland":
            self.t.fx("/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara", 0, 0, -862, 6.0)
        else:
            self.t.ground(mi, 60000, -71)
        r = 1 if self.battle else 2
        for i in range(-r, r + 1):
            for j in range(-r, r + 1):
                if ((abs(i) + abs(j) == 2 * r and (not self.battle or water))
                        or (not self.battle and i == -2)):
                    continue
                if (not self.battle
                        and i == 2 and j != 0):
                    continue
                if (self.battle and (i, j) == (1, 0)
                        and (self.pier or water or self.key == "Lava")):
                    self.place("Bridge", 1535, 0, 0, z=-11, folder="Masonry")
                    continue
                path = "Pier" if self.pier else "Paving" + self.stone
                self.place(path, 1200 * i, 1200 * j, 0, z=-10, folder="Masonry")
        if not self.battle:
            self.place("Bridge", -2376, 0, 0, z=-10, folder="Waygate")
            for sign in (-1, 1):
                for i in range(6):
                    self.place("Parapet", -1497 + i * 600, sign * 2945, 0, z=-12, folder="Masonry")
                for i in range(2):
                    self.place("Parapet", 1746, sign * (2104 + i * 600), 90, z=-12, folder="Masonry")
                    self.place("Parapet", -1765, sign * (556 + i * 604), 90, z=-12, folder="Masonry")
        if self.key in ("HotSpring", "DesertOasis", "Moonlight", "Witch", "SaltLake"):
            px, py = (1290, -791) if self.battle else (-1258, 61)
            if not self.battle and self.key == "HotSpring":
                px, py = self.inn_position[0] - services.BATH_OFFSET, self.inn_position[1]
            self.place("Bath", px, py, 0, 0.84 if self.battle else 1.16, -17, "Spring")
            self.light(px, py, 114, 33, 691, (64, 218, 222))
            if self.key in ("Witch", "HotSpring"):
                self.t.fx(SMOKE, *self.point(px, py), 70, 0.8)
        self.place("Court" + self.crest, 0, 0, 0, 1 if self.battle else 0.82, folder="Inlay")
        self.place("Seal" + self.key, 0, 0, 0, 1.12 if self.battle else 0.94, 2.1, "Inlay")
        if not self.battle:
            for sign in (-1, 1):
                for x, y in ((748, 549), (-227, 1246)):
                    if self.plan in (1, 3) and x == 748:
                        continue
                    self.place(BARREL, x, y * sign, 87, height=102, z=-10, folder="Market")
                    self.place(CRATE, x + 78, y * sign + sign * 53, 108, size=92, z=-10, folder="Market")
                    if self.wood in ("grove", "cherry", "pine", "bamboo", "sand"):
                        self.place("Garden", x - 32, y * sign + sign * 41, 86, 0.67, -20, "Market")
        else:
            for sign in (-1, 1):
                self.place("Parapet", 1202, sign * 864, 90, z=-16, folder="Gallery")
                self.place("Parapet", 35, sign * 1488, 0, z=-16, folder="Gallery")

    def shop_style(self, slot):
        style = "House" + self.key if self.halls[slot] == "X" else HALLS[self.halls[slot]]
        if self.key in ("Caravan", "OrcTribe", "Festival") and style == "Silk":
            style = "Tent"
        if self.key == "Mushroom" and slot in (0, 2, 4, 6):
            style = "Mushroom"
        if self.key in ("CherryBlossom", "Bamboo") and slot in (0, 4):
            style = "Pagoda"
        fabrics = districts.AWNINGS.get(self.key, AWNINGS)
        return style, fabrics[slot % len(fabrics)]

    def merchant(self, slot, location):
        x, y, yaw = location
        group = f"Shops/{L.SLOT_NAMES[slot]}"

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
        person, costume = residents.spawn(self.t, slot + 1, *offset(371, 0), yaw)
        actors.extend([person, *costume])
        if self.pack:
            for forward, side, height, power, reach, hue in self.pack.SHOP_LIGHTS:
                self.light(*offset(forward, side), height, power, reach, hue)
        elif self.key == "Cyberpunk":
            self.light(*offset(548, 62), 216, 31, 412, (255, 228, 208))
        else:
            self.light(*offset(548, 62), 196, 37, 412)
        if residents.ROSTERS[self.key][slot + 1] in residents.CLOAKS and self.key in districts.DISTRICTS:
            self.light(*offset(523, -85), 143, 19, 265, (188, 202, 255))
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

    def market(self):
        market.clear_storefronts(self.key, ACTORS.get_all_level_actors())
        for i, location in enumerate(self.stalls):
            self.merchant((0, 3, 1, 5, 4, 2, 6)[i], location)
        if self.pack:
            exit_actors = self.pack.gateway(self)
        elif self.key in districts.DISTRICTS:
            exit_actors = [districts.gateway(self)]
        else:
            exit_actors = [self.place(self.gate, 2070 if self.key == "DragonBones" else 1775, 0, 180, 1.05, -10, "Waygate")]
        self.t.exit(1775, 0, 180, (215, 389, 418), exit_actors)
        position = (-206, -376 if self.plan != 2 else 376, 184)
        person, costume = residents.spawn(self.t, 0, *position)
        quest = self.t.quest(*position, props=self.key != "Cyberpunk", npc=person, costume=costume)
        residents.focus_quest(quest, self.t)
        if self.pack:
            self.t.overview(*self.pack.OVERVIEW)
        elif self.key in districts.DISTRICTS:
            self.t.overview((-4780, 0, 4380), (151, 0, 321), 59 if self.key in ("TurtleShell", "Circus", "PopupBook") else 55)
        else:
            self.t.overview((-4780, 0, 4380), (143, 0, 273), 54)

    def landscape(self):
        rng = self.rng
        snow = self.wood == "snow"
        harbor = self.key in ("PirateHarbor", "WaterCity")
        barren = self.wood in ("ash", "dead")
        if self.battle:
            self.place(self.gate, 1710, 0, 180, 1.14, -10, "Waygate")
            for s in (-1, 1):
                for j in range(3):
                    self.place(HALLS[self.halls[j + (3 if s == 1 else 0)]], 1820 - j * 995, s * (1060 + 680 * min(j, 1)), 180 + 48 * s, 0.98, -43, "Street")
        for sign in (-1, 1):
            for i in range(6):
                x = rng.randint(-1590, 1950)
                y = sign * rng.randint(2630, 3260)
                h = rng.randint(600, 1580)
                if self.wood == "ash":
                    h *= 0.64
                self.place(rng.choice(TREES[self.wood]), x, y, rng.randrange(360), height=h, z=-135, folder="Grove")
            for i in range(3):
                if barren:
                    self.place("Basalt", 2330 + i * 726, sign * (3060 - 281 * i), i * 37, height=1120, z=-151, folder="Ridge")
                elif not harbor:
                    self.place(rng.choice(BOULDERS), 1800 + i * 1280, sign * rng.randint(3180, 4760), i * 37, size=2300, z=-360, folder="Ridge")
            for j in range(5):
                x, y = (self.rng.randint(2150, 3300), sign * (j * 590 + 690))
                if harbor and j < 4:
                    continue
                self.place(rng.choice(TREES[self.wood]), x, y, rng.randrange(360), height=rng.randint(790, 1730), z=-145, folder="Grove")
        for i in range(11):
            x, y = rng.randint(4320, 6100), -6500 + 1300 * i
            if not barren:
                self.place(rng.choice(BOULDERS), x, y, rng.randrange(360), size=rng.randint(1550, 2550), z=-536, folder="Ridge")
            if abs(y) > 1500 and self.key not in ("SkyIsland", "SaltLake", "PirateHarbor", "Lava"):
                self.place(HALLS[rng.choice(self.halls)], x - 890, y, 180 + rng.randint(-30, 30), rng.uniform(1.1, 1.67), -48, "Skyline")
        self.landmark()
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
                    if snow and j:
                        path = MOUNTAIN + "Snowy_Bush"
                    if barren and j:
                        path = GRAVE if self.wood == "dead" else DUNGEON + "/environment/SM_PROP_orevein_copper_dungeon"
                    self.place(path, x + rng.randint(-124, 124), s * (y + rng.randint(-125, 125)), rng.randrange(360), size=(228 if not j else rng.randint(86, 201)), z=-15, folder="Street")
        if not self.battle:
            self.place(CART, -1595, -611, 211, size=315, z=-10, folder="Street")

    def decor(self):
        rng = self.rng
        key = self.key
        # Group related objects by landmarks and sight lines, leaving the central play surface clear.
        # 중앙 전투 구역을 비워 두고 랜드마크와 시선 방향에 따라 소품을 묶는다.
        flowers = self.wood in ("grove", "pine", "cherry", "bamboo", "sand")
        for s in (-1, 1):
            beds = [(-246, 1230), (1208, 605), (846, 971)] if self.battle else [(-1590, 805), (-1213, 2071), (442, 2340), (1550, 1720), (-1655, 1720)]
            for x, y in beds:
                if flowers:
                    for j in range(3):
                        self.place("Garden", x + 105 * j, s * y + rng.randint(-96, 96), rng.randint(0, 360), rng.uniform(0.78, 1.34), -21, "Garden")
                if self.wood == "snow":
                    self.place(ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_snowRocks", x, s * y, rng.randint(0, 360), size=352, z=-36, folder="Drifts")
            if not self.battle:
                self.place(rng.choice(TREES[self.wood]), -1720, s * 2250, 13, height=1038, z=-143, folder="Foreground")
            if key == "WheatField":
                for j in range(5):
                    for k in range(3):
                        x, y = (1150 + k * 174, 334 + 156 * j) if self.battle else (-1770 + k * 114, 1233 + 186 * j)
                        self.place("Wheat", x, s * y, j * 91 + k * 74, 1.22, -23, "Fields")
                        if not self.battle:
                            self.place("Wheat", 1680 + j * 193, s * (2000 + k * 167), j * 78, 1.56, -73, "Fields")
            if key in ("Vampire", "KnightFortress", "OrcTribe", "Lava", "Skeleton", "DwarfMine"):
                self.place("Standard", 1660, s * 559, 180 + s * 18, 1.03, -16, "Pennants")
                if not self.battle:
                    self.place("Standard", -1460, s * 625, 180 + s * 19, 0.72, -15, "Pennants")
            if key in ("Caravan", "Festival", "GoblinJunk"):
                self.place("Bunting", 1953, s * 1002, 183 + s * 16, 1.18, -29, "Festival")
                self.place(CART, 1180, s * 833, 43 * s, size=312, z=-10, folder="Caravan")
            if key in ("Skeleton", "Vampire", "Witch", "Spider", "DragonBones"):
                for i in range(4):
                    x, y = (1240 + i * 149, 612) if self.battle else (-1530 - i * 113, 861 + i * 175)
                    self.place(GRAVE, x, s * y, 184 + s * i * 14, height=rng.randint(105, 204), z=-44, folder="Graves")
                self.place("Garden", x + 61, s * y, 167, 1.5, -46, "Graves")
                self.t.creature("bat", *self.point(1356, 991 * s), 180 + self.turn, 1.12, 748)
            if key in ("Glacier", "Crystal", "SaltLake", "Moonlight", "SkyIsland"):
                mineral = "Amethyst" if key == "Crystal" else "Azure"
                for x, y, scale in [(1541, 697, 0.87), (2994, 1654, 3.2), (-1265, 2121, 1.09), (307, 2482, 1.92)]:
                    self.place(mineral, x, s * y, rng.randrange(360), scale, -49, "Geodes")
                self.light(1250, s * 751, 189, 67, 705, (124, 120, 255))
            if key in ("DwarfMine", "GoblinJunk", "TreasureChest", "Lava"):
                for j in range(4):
                    path = GOLD if key == "TreasureChest" else DUNGEON + "/environment/SM_PROP_orevein_copper_dungeon"
                    self.place(path, 1540 - 126 * j, s * (700 + j * 32), j * 91, size=rng.randint(119, 211), z=-19, folder="Ore")
                    self.place(CHEST if key == "TreasureChest" else CRATE, -1514, s * (930 + j * 233), j * 53, size=184, z=-38, folder="Loot")
            if key in ("OrcTribe", "Lava", "DwarfMine", "DragonBones", "KnightFortress"):
                for j in range(3):
                    self.place(TUSK, 2080 + j * 274, s * (661 + j * 401), 114 * s, height=538, z=-55, folder="Palisade")
                fx, fy = (1154, s * 668) if self.battle else (1236, s * 387)
                self.place(CAULDRON, fx, fy, 0, height=132, z=-18, folder="Forge")
                self.t.fx(FIRE, *self.point(fx, fy), 114, 1.45)
                self.light(fx, fy, 225, 99, 641)
            if key in ("HotSpring", "Witch", "Lava"):
                self.t.fx(SMOKE, *self.point(1970, s * 551), 15, 1.23)
            if key in ("Cat", "Mushroom"):
                px, py = (996, s * 648) if self.battle else (463, s * 188)
                size = 1.6 if self.battle else 0.52 if key == "Cat" else 0.86
                self.t.creature("cat" if key == "Cat" else "toad", *self.point(px, py), self.turn + 212, size, -9)
            if key == "Spider":
                px, py = (1220, s * 654) if self.battle else (1106, s * 303)
                self.t.creature("spider", *self.point(px, py), self.turn + 180, 1.33, -6)
                self.place(WEB, 1910, s * 753, 190, height=670, z=5, folder="Silk")
            if key == "Mushroom":
                for x, y, h in [(766, 1130, 260), (1410, 695, 371), (1864, 2090, 988), (-1770, 2145, 763)]:
                    self.place(SHROOM, x, s * y, 76, height=h, z=-19, folder="Caps")
            if key == "MagicSchool":
                for i in range(4):
                    book = DUNGEON + f"/small_deco/SM_PROP_book_dungeon_0{i + 1}"
                    self.place(book, 1233 + 98 * i, s * (351 + 34 * i), i * 70, size=119, z=267 + i * 72, roll=i * 23, folder="Archives")
            if key in ("CherryBlossom", "Bamboo"):
                self.place("Pagoda", 2442, s * 2076, 180 + s * 26, 1.23, -61, "Temple")
                for j in range(3):
                    self.place("Beacon", 1033 + j * 252, s * (502 - j * 54), 0, 0.74, -10, "Temple")
            if key in ("DesertOasis", "HotSpring", "SaltLake", "Witch"):
                for i in range(7):
                    self.place(FOREST + "/SM_Rock_2", 1856 + i * 153, s * (561 + 92 * i), i * 124, size=rng.randint(204, 412), z=-113, folder="Shore")
            if key in ("KnightFortress", "Moonlight"):
                self.place(STATUE, 2141, s * 728, 181 + s * 37, height=700, z=-51, folder="Guard")
            if key in ("Giant", "PirateHarbor", "WaterCity", "Cat"):
                self.place(BARREL, 1584, s * 729, 28, height=335 if key == "Giant" else 167, z=-15, folder="Casks")

    def approach(self):
        # Keep the entrance sightline low. Each foreground tells a small story before the first shop opens.
        # 입구는 시야를 가리지 않는 높이로 두고 상점에 들어가기 전 마을의 생활상을 보여 준다.
        key = self.key
        for s in (-1, 1):
            x, y = -1300, s * 467
            if key in ("Caravan", "Festival", "GoblinJunk"):
                self.place("Bunting", -1664, s * 839, 180, 0.72, -17, "Fair")
                self.place(CHEST if key == "Caravan" else CRATE, x, y, 204, size=192, z=-11, folder="Fair")
            elif key in ("Vampire", "Skeleton", "DragonBones", "Spider"):
                self.place(SKULL, x, y, 177 + s * 28, height=188, z=-28, folder="Crypt")
                for i in range(3):
                    self.place(DUNGEON + "/light/SM_PROP_candle_dungeon_05", x - 91 + i * 49, y - s * 139, 0, height=81 - i * 16, z=-9, folder="Crypt")
                self.light(x, y - 126 * s, 99, 23, 279)
            elif key in ("Lava", "DwarfMine", "OrcTribe"):
                self.place(CAULDRON, x, s * fronts.BRAZIER_OFFSET, 93, height=168, z=-15, folder="Forge")
                self.t.fx(FIRE, x, s * fronts.BRAZIER_OFFSET, 142, 1.68)
                self.light(x, s * fronts.BRAZIER_OFFSET, 238, 123, 553, (255, 104, 33))
            elif key in ("TreasureChest", "PirateHarbor", "Giant", "WaterCity"):
                self.place(CHEST, x, y, 176 + s * 28, height=151, z=-9, folder="Cargo")
                self.place(BARREL, x + 138, y + s * 129, 64, height=247 if key == "Giant" else 180, z=-10, folder="Cargo")
                for i in range(3):
                    self.place(GOLD, x - 108 + i * 31, y + (88 - i * 94) * s, i * 43, size=140, z=-13, folder="Cargo")
            elif key in ("Glacier", "HotSpring", "SaltLake", "Moonlight", "Crystal", "SkyIsland", "MagicSchool"):
                mineral = "Amethyst" if key in ("Crystal", "MagicSchool") else "Azure"
                self.place(mineral, x - 87, y + 79 * s, 32 * s, 0.78 if s > 0 else 0.51, -44, "Geodes")
                self.light(x, y, 130, 35, 501, (90, 185, 250))
            elif key == "Mushroom":
                for cx, cy, yaw, scale in fronts.INN_MUSHROOMS:
                    self.place("Mushroom", cx, s * cy, yaw, scale, -15, "Caps")
            elif key == "Witch":
                self.place(CAULDRON, x, y + 62 * s, 82, height=193, z=-20, folder="Brew")
                self.t.fx(SMOKE, x, y + 62 * s, 172, 0.82)
                self.light(x, y + 62 * s, 204, 49, 493, (82, 249, 119))
            elif key == "KnightFortress":
                self.place(STATUE, -1490, 921 * s, 180 + s * 22, height=450, z=-19, folder="Guard")
            else:
                for i in range(3):
                    self.place("Wheat" if key == "WheatField" else "Garden", x - 141, y + s * (i * 154 + 80), 82 + i * 13, 1.27, -12, "Gardens")
                if key == "Cat":
                    self.t.creature("cat", x + 81, y, 181 + 58 * s, 0.68, -9)
                if key in ("Bamboo", "CherryBlossom"):
                    self.place("Beacon", x, y - 93 * s, 0, 1.32, -10, "Temple")
                    self.light(x, y - 93 * s, 243, 29, 501)

    def landmark(self):
        self.decor()
        if not self.battle:
            self.approach()
        if self.key in ("PirateHarbor", "WaterCity"):
            self.place("Sail", 2135, -1420, 187, 1.14, -94, "Harbor")
            self.place("Sail", 2415, 1670, 149, 0.85, -94, "Harbor")
            self.place("Sail", 3420, 455, 208, 0.57, -91, "Harbor")
            return
        if self.key == "SkyIsland":
            for s in (-1, 1):
                for j in range(3):
                    x, y = 2543 + j * 765, s * (1078 + 791 * j)
                    self.place("PavingCream", x, y, 14, 0.83, -42, "Isles")
                    self.place(BOULDERS[j], x, y, 13, size=1212, z=-963, folder="Isles")
                    self.place("Belfry", x, y, 170, 0.76, -41, "Isles")
                self.t.creature("eagle", *self.point(2172, s * 858), 21 + self.turn, 1.71, 791)
            return
        if self.hero == "Windmill":
            self.place("Windmill", 2209, -1040, 164, 0.88, -74, "Landmark")
        elif self.hero.startswith("/"):
            self.place(self.hero, 2520, -873, 161, height=1120, z=-48, folder="Landmark")
        else:
            self.place(self.hero, 2434, -894, 164, 1.02, -74, "Landmark")
        if self.key not in ("HotSpring", "Witch", "SaltLake", "DesertOasis", "PirateHarbor", "WaterCity", "Moonlight", "Lava"):
            self.place(HALLS[self.halls[3]], 2780, 1170, 197, 1.33, -74, "Landmark")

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
