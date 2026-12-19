import json
import math
import sys
from collections import Counter
from pathlib import Path

import unreal

sys.dont_write_bytecode = True


# Build spell cast montages from imported Paragon caster animations and fill them into DrGame spell skills.
# 임포트한 Paragon 시전자 애니메이션으로 마법 시전 몽타주를 만들고 DrGame 마법 스킬에 채웁니다.
# Usage / 사용법
# UnrealEditor-Cmd ProjectA.uproject -run=pythonscript -script=<this file> [-MagicCastVerifyOnly | -MagicCastAddRelease]
# Import the sources first: ImportParagonAnimations.py -ParagonAnimationPaths=gideonManny/Attack/Primary_Attack_A_Medium,MurielManny/ConsecratedGround_Cast,MurielManny/LifeLock_Fire
ROOT = "/Game/User_JeHoon"
PARAGON = ROOT + "/Assets/ParagonAnimationsRetargetedToManny"
# At 30 fps the right hand reaches forward on frames 6 and 5, and both hands peak on frame 8.
# 30fps 기준 투사체와 지원은 각각 6·5프레임에 오른손을 뻗고 범위는 8프레임에 양손이 정점에 이릅니다.
MONTAGES = {
    "projectile": {"source": PARAGON + "/gideonManny/Attack/Primary_Attack_A_Medium", "montage": PARAGON + "/gideonManny/Attack/AM_MagicProjectileCast", "release_frame": 6},
    "area": {"source": PARAGON + "/MurielManny/ConsecratedGround_Cast", "montage": PARAGON + "/MurielManny/AM_MagicAreaCast", "release_frame": 8},
    "support": {"source": PARAGON + "/MurielManny/LifeLock_Fire", "montage": PARAGON + "/MurielManny/AM_MagicSupportCast", "release_frame": 5},
}
# Slash skills keep their sword montage; every other DrGame profile is a spell.
# 참격 스킬은 검 몽타주를 유지하며 나머지 DrGame 프로필은 모두 마법입니다.
PROFILE_MONTAGE = {"projectile": "projectile", "line": "projectile", "link": "projectile", "area": "area", "heal": "support", "shield": "support"}
# Bow skills draw a bow instead; ConfigureBowAttackMontage.py owns their cast montage.
# 활 스킬은 활 당기기 동작을 쓰며 시전 몽타주는 ConfigureBowAttackMontage.py가 관리합니다.
BOW_SKILLS = {ROOT + "/Blueprint/DataAsset/Skills/DrGame/ProjectileHitVFX/DA_DrGame_ProjectileHitVFX_Arrow", ROOT + "/Blueprint/DataAsset/Skills/DrGame/__AoeVFX/DA_DrGame_AoeVFX_AOE_FireArrow"}
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
SPEC = json.loads(Path(__file__).with_name("DrGameSkillSpecs.json").read_text(encoding="utf-8"))
REPORT = Path(unreal.Paths.project_dir()).resolve() / "Saved/Automation/MagicCastMontages.json"
ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
COMMAND_LINE = unreal.SystemLibrary.get_command_line()
SWITCHES = unreal.SystemLibrary.parse_command_line(COMMAND_LINE)[1]
VERIFY = "-MagicCastVerifyOnly" in COMMAND_LINE
ADD_RELEASE = not VERIFY and "MagicCastAddRelease" in SWITCHES
OWNER_KEY = "ProjectA.MagicCastMontages"
OWNER = "MagicCastMontages.v1"
SKILL_OWNER_KEY = "ProjectA.DrGameSkills"
SKILL_OWNER = "DrGameSkills.v1"


def require(value, reason):
    if not value:
        raise RuntimeError(reason)
    return value


def load(path):
    return require(unreal.load_asset(path), "Missing asset: " + path)


def save(asset):
    require(not VERIFY and asset.get_path_name().startswith(ROOT + "/"), "Save scope rejected: " + asset.get_path_name())
    require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), "Save failed: " + asset.get_path_name())


def obtain_montage(path, source, skeleton):
    if ASSETS.does_asset_exist(path):
        asset = load(path)
        require(isinstance(asset, unreal.AnimMontage) and ASSETS.get_metadata_tag(asset, OWNER_KEY) == OWNER, "Unowned destination: " + path)
        return asset, False
    require(not VERIFY, "Missing generated montage: " + path)
    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("target_skeleton", skeleton)
    factory.set_editor_property("source_animation", source)
    directory, name = path.rsplit("/", 1)
    asset = require(TOOLS.create_asset(name, directory, unreal.AnimMontage, factory), "Montage factory failed: " + path)
    ASSETS.set_metadata_tag(asset, OWNER_KEY, OWNER)
    return asset, True


def build_montages():
    skeleton = load(SKELETON)
    montages, results = {}, []
    for key, entry in MONTAGES.items():
        source = load(entry["source"])
        require(isinstance(source, unreal.AnimSequence) and source.get_editor_property("skeleton") == skeleton, "Source must be a Manny animation: " + entry["source"])
        montage, created = obtain_montage(entry["montage"], source, skeleton)
        require(math.isclose(montage.get_play_length(), source.get_play_length(), abs_tol=0.001), "Montage length changed: " + entry["montage"])
        release = entry["release_frame"] / 30.0
        add_missing = created or (ADD_RELEASE and montage.get_num_sections() == 1)
        require(unreal.WarriorAssetLibrary.ensure_spell_release_section(montage, source, release, add_missing), "Check DefaultSlot and SpellRelease timing: " + entry["montage"])
        if add_missing:
            save(montage)
        montages[key] = montage
        results.append({"montage": montage.get_path_name(), "source": entry["source"], "seconds": round(montage.get_play_length(), 3), "release_seconds": round(release, 3), "created": created})
    return montages, results


def assign(montages):
    updated, unchanged, profiles = [], 0, Counter()
    for entry in SPEC["entries"]:
        key = PROFILE_MONTAGE.get(entry["profile"])
        if key is None or entry["destination"] in BOW_SKILLS:
            continue
        skill = load(entry["destination"])
        require(isinstance(skill, unreal.SkillDefinitionDataAsset) and ASSETS.get_metadata_tag(skill, SKILL_OWNER_KEY) == SKILL_OWNER, "Unowned DrGame skill: " + entry["destination"])
        require(skill.get_editor_property("use_round_definition"), "DrGame skill must use its round definition: " + entry["destination"])
        profile = skill.get_editor_property("round_definition")
        current, desired = profile.get_editor_property("cast_montage"), montages[key]
        profiles[entry["profile"]] += 1
        if current == desired:
            unchanged += 1
            continue
        # Fill only an empty montage; a montage chosen in the editor is preserved for review.
        # 빈 몽타주만 채우며 에디터에서 고른 몽타주는 검토를 위해 보존합니다.
        require(current is None, "Existing cast montage differs; review without overwriting: " + entry["destination"] + " / " + (current.get_path_name() if current else "None"))
        require(not VERIFY, "Spell skill has no cast montage: " + entry["destination"])
        profile.set_editor_property("cast_montage", desired)
        skill.set_editor_property("round_definition", profile)
        require(skill.get_editor_property("round_definition").get_editor_property("cast_montage") == desired, "Cast montage did not persist: " + entry["destination"])
        validator = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
        result, errors, _ = validator.is_object_valid(skill, unreal.DataValidationUsecase.SCRIPT)
        require(result == unreal.DataValidationResult.VALID and not errors, "Skill data validation failed: " + entry["destination"])
        save(skill)
        updated.append(skill.get_path_name())
    return updated, unchanged, dict(profiles)


def main():
    montages, results = build_montages()
    updated, unchanged, profiles = assign(montages)
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps({"mode": "reload" if VERIFY else "author", "montages": results, "updated_skills": len(updated), "unchanged_skills": unchanged, "profiles": profiles, "updated": updated, "visual_review": "user verification pending"}, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("MAGIC_CAST_MONTAGES " + str(REPORT))


if __name__ == "__main__":
    main()
