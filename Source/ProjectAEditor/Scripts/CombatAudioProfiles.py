import csv
import json
from pathlib import Path


def _groups(*rows):
    profiles = {}
    for release, impact, pitch, names in rows:
        for name in names.split():
            if name in profiles:
                raise ValueError(f"전투음 중복 지정 {name}")
            profiles[name] = (release, impact, pitch)
    return profiles


_WEAPONS = _groups(
    ("Sword", "Stab", 1.0, "Sword"),
    ("Knife", "Stab", 1.12, "Dagger"),
    ("Cleave", "Stab", 0.9, "Axe Scythe"),
    ("Cleave", "Blunt", 0.87, "Hammer"),
    ("Wood", "Blunt", 0.93, "MaceClub"),
    ("Wind", "Stab", 1.05, "Spear"),
    ("Wind", "Blunt", 1.06, "Gauntlet"),
    ("Shield", "Block", 1.0, "Shield"),
    ("Bow", "Arrow", 1.0, "Bow"),
    ("Bolt", "Arrow", 0.94, "Crossbow"),
    ("Wood", "Blunt", 1.04, "StaffWand"),
    ("Arcane", "ArcHit", 1.0, "Spellbook"),
)


# Several actives reuse one visual asset but have different attack sounds.
# 같은 연출 에셋을 공유해도 액티브 태그에 따라 공격음을 구분합니다.
_ACTIVES = _groups(
    ("Cleave", "Stab", 1.02, "Sweep Solar"),
    ("Knife", "Stab", 1.08, "Needle Slip Unpick"),
    ("Sword", "Block", 0.95, "Breach"),
    ("Cleave", "Claw", 0.94, "BloodSweep Rend"),
    ("Sword", "Stab", 1.02, "BloodEdge"),
    ("Sword", "Flare", 1.04, "Brand Bank"),
    ("Sword", "Blunt", 1.0, "Silence"),
    ("Knife", "Acid", 1.1, "Venom Extract"),
    ("Shadow", "Stab", 1.08, "Shadow Ambush"),
    ("Knife", "Stab", 1.05, "Cut Finish"),
    ("Knife", "Stab", 1.17, "Fan"),
    ("Wood", "Blunt", 1.05, "BowBash"),
    ("Wood", "ArcHit", 0.97, "StaffStrike"),
    ("Bow", "Arrow", 1.1, "Barrage Scatter"),
    ("Bow", "Arrow", 0.9, "Aim Rain"),
    ("Bow", "Shatter", 1.04, "FrostArrow"),
    ("Bow", "Vines", 0.96, "Net"),
    ("Bow", "Thunder", 1.03, "StormArrow"),
    ("Bow", "Flare", 1.05, "CinderArrow"),
    ("Bow", "Arrow", 0.98, "HemArrow"),
    ("Bow", "ArcHit", 1.07, "StarArrow"),
    ("Arcane", "ArcHit", 1.07, "Bolt"),
    ("Shadow", "ArcHit", 0.93, "Hex"),
    ("Toxin", "Acid", 0.9, "Drain"),
    ("Shield", "Block", 0.94, "Bash Thorn"),
    ("Shield", "Ward", 0.94, "Brace"),
    ("Shield", "Block", 1.1, "Throw"),
    ("Bell", "Block", 0.88, "Bell"),
    ("Bell", "Heal", 1.06, "RelayHeal"),
)


_ELEMENTS = _groups(
    ("Fire", "Flare", 1.0, "Skill.Element.Fire"),
    ("Ice", "Shatter", 1.0, "Skill.Element.Cold"),
    ("Spark", "Thunder", 1.0, "Skill.Element.Lightning"),
    ("Toxin", "Acid", 1.0, "Skill.Element.Chaos"),
    ("Rock", "Blunt", 0.92, "Skill.Element.Physical"),
)


_SPELLS = _groups(
    ("Arcane", "Heal", 1.0, "heal"),
    ("Arcane", "Ward", 1.0, "shield"),
    ("Cleave", "Stab", 0.9, "Slash_Axe Slash_Reaper"),
    ("Sword", "Stab", 1.0, "Slash_CurvedSword"),
    ("Sword", "Stab", 1.1, "Slash_Katana"),
    ("Bow", "Arrow", 1.0, "Arrow"),
    ("Wind", "Stab", 1.12, "SonicBlade"),
    ("Arcane", "ArcHit", 1.02, "MagicLanceShuriken HolyEnergy Comet Link_Magic"),
    ("Rock", "Flare", 0.85, "AOE_Meteoroid_lite"),
    ("Rock", "Shatter", 0.97, "AberrateObelisk Lazurite"),
    ("Vines", "Stab", 0.96, "BrambleTusk Link_Bramble"),
    ("Vines", "Acid", 0.96, "PoisonCannibalPlant"),
    ("Shadow", "Claw", 0.93, "FeudFang"),
    ("Wind", "Bite", 0.94, "HuntingSharkFin"),
)


# Monsters sharing the bare-hand template inherit the sound of the animation owner.
# 맨손 템플릿을 공유하는 몬스터는 동작 원본의 공격음을 물려받습니다.
_MONSTER_ATTACKS = _groups(
    ("Cleave", "Blunt", 0.85, "Orc Troll Dwarf VenomTroll MaceGolem ForgeKing SoulMaul TwinCrusherQilin"),
    ("Rock", "Blunt", 0.86, "Golem CragGolem ReefBruteElemental"),
    ("Shield", "Blunt", 0.88, "ArmoredGolem WheelGolem CageCharger ElementalSentry GearBoxer GunArmCyborg IronTackler"),
    ("Ice", "Blunt", 0.88, "IceCommander ElementalTitan"),
    ("Fire", "Blunt", 0.91, "EmberGolem MagmaFist"),
    ("Cleave", "Claw", 0.86, "Bear Dragon TerrorDragon StoneBear Grizzly OnyxDragon IronBear"),
    ("Wind", "Claw", 1.0, "Werewolf Tiger Raptor Eagle MoonHowler MarshReptile Griffon Lion Lioness Ghoul Zombie AbyssStalker"),
    ("Knife", "Claw", 1.15, "Wildcat Chicken Crow"),
    ("Shadow", "Claw", 0.9, "Whisper"),
    ("Wind", "Bite", 0.86, "Crocodile UsurperDragon MountainDragon RiverCrocodile Hippo NightFang BronzeDragon CinderDragon"),
    ("Wind", "Bite", 1.0, "Wolf Spider Toad Turtle BrassFang TigerDrake SkitterSpider Barghest GrayWolf SteelHound DuskWolf Ashscale SpiritWolf"),
    ("Knife", "Bite", 1.16, "Bat Snake Fox SpineLarva ClotWorm Spiderling"),
    ("Knife", "Stab", 1.16, "Wasp Assassin DuskBlade"),
    ("Wind", "Stab", 0.94, "Boar Goat Cow TuskBoar Stag Elephant Rhino IvoryDragon TombSpearman BonePikeman IvoryGuard"),
    ("Wind", "Blunt", 1.1, "Sheep Pig Snail Hare FeralPig Goblin"),
    ("Wind", "Blunt", 0.88, "SoulEaterDragon Kraken Doe Zebra TombBrawler SiegeOgre ArmoredWolf ReefBrute"),
    ("Claw", "Block", 0.98, "HermitCrab PincerSpider SpineTitan BroodMatron IronClawOgre"),
    ("Wood", "Blunt", 0.91, "TreeEnt AshEnt BirchEnt SpruceEnt BarkGiant"),
    ("Wood", "Blunt", 1.04, "SkyStaff WarDrummer"),
    ("Sword", "Stab", 1.0, "Knight Warrior BoneGuard VaultBeast Centaur GraveSwordsman TurbanSwordsman VeiledDuelist GoblinWarrior"),
    ("Cleave", "Stab", 0.91, "ScaleBerserker SandExecutioner SaberOgre BoneAxeman RedOrc BladeBull DuskVanguard TwinCrusher PeltHunter SwordShielder GlaiveMonk BulwarkAxe"),
    ("Sword", "Flare", 0.93, "FurnaceGrunt"),
    ("Shadow", "Stab", 0.92, "DarkKnightF DarkKnightM"),
    ("Shield", "Block", 0.94, "ChainWarden"),
    ("Bolt", "Arrow", 0.94, "BoneCrossbowman"),
    ("Bolt", "ArcHit", 1.0, "DuskRifle"),
    ("Bolt", "Thunder", 1.07, "DroneGunner AlloyHunter"),
    ("Bolt", "Flare", 0.92, "AshGunner RivetBot CannonPilot"),
)


_MONSTER_SPELLS = _groups(
    ("Wind", "Stab", 0.95, "Goat Cow"),
    ("Wind", "Bite", 0.93, "SpiritWolf"),
    ("Wood", "Blunt", 1.0, "SkyStaff WarDrummer SkyStaff_Poke"),
    ("Wind", "Claw", 0.85, "IronBear"),
    ("Shield", "Block", 0.93, "IronTackler BulwarkAxe IronTackler_ShieldDive IronTackler_ShieldThrow BulwarkAxe_ShieldBash"),
    ("Shield", "Blunt", 0.91, "GearBoxer RivetBot GearBoxer_Cross GearBoxer_Hook GearBoxer_GutPunch"),
    ("Spark", "Thunder", 0.94, "ChainWarden ChainWarden_Lockdown GearBoxer_EmpoweredHook"),
    ("Cleave", "Stab", 0.93, "SwordShielder GlaiveMonk PeltHunter PeltHunter_AxeThrow GlaiveMonk_LeapSlash"),
    ("Vines", "Acid", 1.04, "BroodMatron"),
    ("Shadow", "ArcHit", 0.9, "Whisper Lich SoulMaul SoulMaul_SoulSiphon SoulMaul_Subjugate SoulMaul_Dash SkyStaff_Clone"),
    ("Wind", "Blunt", 0.84, "SkyStaff_CloudPush SkyStaff_CloudSlam ReefBrute_Roar TwinCrusher_Roar TwinCrusher_HardKnocks PeltHunter_BeastRoar"),
)


def build_profiles(root: Path) -> tuple[dict, dict, dict]:
    scripts = root / "Source/ProjectAEditor/Scripts"
    spells = json.loads((scripts / "DrGameSkillSpecs.json").read_text(encoding="utf-8-sig"))["entries"]
    monsters = json.loads((scripts / "MonsterContentSpecs.json").read_text(encoding="utf-8-sig"))["units"]
    weapons = {f"Item.Weapon.{name}": profile for name, profile in _WEAPONS.items()}
    skills = {
        "BPDA_Strike": _WEAPONS["Sword"], "DA_MeleeAttack": _WEAPONS["Sword"], "DA_DoubleStrike": _WEAPONS["Dagger"],
        "DA_BowShot": _WEAPONS["Bow"], "DA_CrossbowAttack": _WEAPONS["Crossbow"], "DA_ShieldBash": _WEAPONS["Shield"],
        "BPDA_DefaulatAttack": _WEAPONS["Gauntlet"], "DA_TownFist": _WEAPONS["Gauntlet"], "DA_TownClaw": ("Knife", "Claw", 1.07),
        "DA_ShieldCharge": ("Shield", "Blunt", 0.85), "DA_HealthPotion": ("Bell", "Heal", 1.03),
    }
    for spec in spells:
        if not spec.get("destination"):
            continue
        name = Path(spec["destination"]).name
        variant = name.rsplit("VFX_", 1)[-1]
        skills[name] = (_SPELLS.get(spec["profile"]) or _SPELLS.get(variant)
                        or _ELEMENTS[spec["element_tags"][0]])

    actives = {}
    with (root / "DataCatalogs/WEAPON_ACTIVES.csv").open(encoding="utf-8-sig", newline="") as source:
        for row in csv.DictReader(source):
            tag = row["액티브 태그"]
            effects = row["효과 태그"].split(";")
            default = skills[Path(row["연출 에셋"]).name]
            if "Skill.Effect.Heal" in effects:
                default = _SPELLS["heal"]
            elif "Skill.Effect.Shield" in effects:
                default = _SPELLS["shield"]
            actives[tag] = _ACTIVES.get(tag.removeprefix("Skill.Active."), default)

    owners = {unit["id"]: unit for unit in monsters}
    for unit in monsters:
        name = unit["id"]
        template = unit.get("skill_template")
        animation = unit.get("share_animation", name)
        attack = _MONSTER_ATTACKS.get(name)
        if not attack and template == owners[animation].get("skill_template"):
            attack = _MONSTER_ATTACKS.get(animation)
        if not attack and not template:
            raise ValueError(f"몬스터 기본 공격음이 없습니다. {name}")
        skills[f"DA_Monster_{name}"] = attack or skills[Path(template).name]
        owner = unit.get("share_magic", name)
        magic = owners[owner].get("magic")
        if magic:
            skills[f"DA_MonsterMagic_{name}"] = _MONSTER_SPELLS.get(owner) or skills[Path(magic["skill_template"]).name]
        for extra in unit.get("extra_skills", []):
            key = f"{name}_{extra['key']}"
            skills[f"DA_MonsterSkill_{key}"] = _MONSTER_SPELLS.get(key) or skills[Path(extra["skill_template"]).name]
    return actives, skills, weapons
