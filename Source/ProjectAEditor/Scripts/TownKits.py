import ArenaForum
import BambooHermitage
import BazaarOasis
import CanalAlley
import CastleKeep
import CrimsonAbbey
import DragonHollow
import DwarfHold
import FjordHarbor
import FrostHold
import GiantSanctum
import GoblinShanty
import GothicAcademy
import HarvestVillage
import LagoonStilts
import LavaForge
import MoonTemple
import MushroomHollow
import OrcWarcamp
import SakuraTown
import SaltSanctum
import SnowOnsen
import WitchFen
import WorldTreeGrove

# Towns assembled from pack meshes. Each module supplies half, facade, check_facade, prepare, compose and gateway
# with its LOOK, OVERVIEW, COUNTER, CRATES and SHOP_LIGHTS. Combat arenas keep the shared kit.
# 팩 메시로 조립하는 마을이다. 모듈마다 half·facade·check_facade·prepare·compose·gateway 함수와
# LOOK·OVERVIEW·COUNTER·CRATES·SHOP_LIGHTS 값을 제공하며 전투장은 공용 키트를 유지한다.
KITS = {
    "WorldTree": WorldTreeGrove,
    "DesertOasis": BazaarOasis,
    "KnightFortress": CastleKeep,
    "WheatField": HarvestVillage,
    "Glacier": FrostHold,
    "HotSpring": SnowOnsen,
    "PirateHarbor": FjordHarbor,
    "Lava": LavaForge,
    "Mushroom": MushroomHollow,
    "DwarfMine": DwarfHold,
    "Witch": WitchFen,
    "OrcTribe": OrcWarcamp,
    "SaltLake": SaltSanctum,
    "GoblinJunk": GoblinShanty,
    "WaterCity": LagoonStilts,
    "Bamboo": BambooHermitage,
    "Vampire": CrimsonAbbey,
    "Moonlight": MoonTemple,
    "DragonBones": DragonHollow,
    "MagicSchool": GothicAcademy,
    "Giant": GiantSanctum,
    "CherryBlossom": SakuraTown,
    "ThiefAlley": CanalAlley,
    "Colosseum": ArenaForum,
}
