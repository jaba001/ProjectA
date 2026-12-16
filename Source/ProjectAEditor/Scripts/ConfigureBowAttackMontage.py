import json
import math
import sys
from pathlib import Path

import unreal

sys.dont_write_bytecode = True


# Verify the Sparrow bow montage and fill it into the bow attack skills.
# Sparrow 활 몽타주를 검증하고 활 공격 스킬에 채웁니다.
# Usage: UnrealEditor-Cmd ProjectA.uproject -run=pythonscript -script=<this file> [-BowAttackVerifyOnly]
ROOT = "/Game/User_JeHoon"
SPARROW = ROOT + "/Assets/ParagonAnimationsRetargetedToManny/SparrowManny/Attack"
SOURCE = SPARROW + "/Primary_Fire_Slow"
MONTAGE = SPARROW + "/AM_BowAttack"
# Generic spell casts that ConfigureMagicCastMontages.py filled into bow skills before it skipped them.
# ConfigureMagicCastMontages.py가 활 스킬을 건너뛰기 전에 채워 둔 공통 마법 시전입니다.
MAGIC_CASTS = {
    ROOT + "/Assets/ParagonAnimationsRetargetedToManny/gideonManny/Attack/AM_MagicProjectileCast",
    ROOT + "/Assets/ParagonAnimationsRetargetedToManny/MurielManny/AM_MagicAreaCast",
}
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
# Draw 0.5~1.0s is fitted into the 0.3s windup, then the release 0.0~0.4s plays at its own rate.
# 당기기 0.5~1.0초를 선딜 0.3초에 맞추고 이어서 놓기 0.0~0.4초를 원래 속도로 재생합니다.
DRAW_START, DRAW_END, RELEASE_START, RELEASE_END, DRAW_DURATION = 0.5, 1.0, 0.0, 0.4, 0.3
# The common bow shot plus the two bow-only skills from the Run weapon skill pool.
# 일반 활 사격과 Run 무기 스킬 풀의 활 전용 스킬 2개입니다.
SKILLS = [
    ROOT + "/Blueprint/DataAsset/Skills/Weapons/DA_BowShot",
    ROOT + "/Blueprint/DataAsset/Skills/DrGame/ProjectileHitVFX/DA_DrGame_ProjectileHitVFX_Arrow",
    ROOT + "/Blueprint/DataAsset/Skills/DrGame/__AoeVFX/DA_DrGame_AoeVFX_AOE_FireArrow",
]
REPORT = Path(unreal.Paths.project_dir()).resolve() / "Saved/Automation/BowAttackMontage.json"
ASSETS = unreal.EditorAssetLibrary
VERIFY = "-BowAttackVerifyOnly" in unreal.SystemLibrary.get_command_line()
OWNER_KEY = "ProjectA.BowAnimation"
OWNER = "BowAnimation.v1"


def require(value, reason):
    if not value:
        raise RuntimeError(reason)
    return value


def load(path):
    return require(unreal.load_asset(path), "Missing asset: " + path)


def path_of(asset):
    return asset.get_path_name().split(".")[0] if asset else None


def timing(source):
    return [source, source, DRAW_START, DRAW_END, RELEASE_START, RELEASE_END, DRAW_DURATION]


def verify_montage():
    skeleton = load(SKELETON)
    source = load(SOURCE)
    require(isinstance(source, unreal.AnimSequence) and source.get_editor_property("skeleton") == skeleton, "Source must be a Manny animation: " + SOURCE)
    montage = load(MONTAGE)
    require(isinstance(montage, unreal.AnimMontage) and ASSETS.get_metadata_tag(montage, OWNER_KEY) == OWNER, "Unowned bow montage: " + MONTAGE)
    require(unreal.WarriorAssetLibrary.validate_timed_attack_montage(montage, *timing(source)), "Bow montage segments differ from the draw/release timing: " + MONTAGE)
    return montage


def assign(montage):
    updated, unchanged = [], []
    for path in SKILLS:
        skill = load(path)
        require(isinstance(skill, unreal.SkillDefinitionDataAsset) and skill.get_editor_property("use_round_definition"), "Bow skill must use its round definition: " + path)
        profile = skill.get_editor_property("round_definition")
        # The draw segment ends exactly at release, so the skill windup must match it.
        # 당기기 구간이 발사 시점에 끝나므로 스킬 선딜이 같아야 합니다.
        require(math.isclose(profile.get_editor_property("windup_seconds"), DRAW_DURATION, abs_tol=0.0001), "Skill windup differs from the bow draw: " + path)
        current = profile.get_editor_property("cast_montage")
        if current == montage:
            unchanged.append(path)
            continue
        # Replace only an empty slot or the generic spell cast filled in earlier; other editor choices are preserved.
        # 비어 있거나 이전에 채운 공통 마법 시전만 교체하며 에디터에서 고른 다른 몽타주는 보존합니다.
        require(current is None or path_of(current) in MAGIC_CASTS,"Existing cast montage differs; review without overwriting: " + path + " / " + str(path_of(current)))
        require(not VERIFY, "Bow skill has no bow montage: " + path)
        profile.set_editor_property("cast_montage", montage)
        skill.set_editor_property("round_definition", profile)
        require(skill.get_editor_property("round_definition").get_editor_property("cast_montage") == montage, "Cast montage did not persist: " + path)
        validator = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
        result, errors, _ = validator.is_object_valid(skill, unreal.DataValidationUsecase.SCRIPT)
        require(result == unreal.DataValidationResult.VALID and not errors, "Skill data validation failed: " + path)
        require(path.startswith(ROOT + "/") and ASSETS.save_loaded_asset(skill, only_if_is_dirty=False), "Save failed: " + path)
        updated.append({"skill": path, "previous": path_of(current)})
    return updated, unchanged


def main():
    montage = verify_montage()
    updated, unchanged = assign(montage)
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps({"mode": "reload" if VERIFY else "author", "montage": MONTAGE, "seconds": round(montage.get_play_length(), 3), "updated": updated, "unchanged": unchanged, "visual_review": "user verification pending"}, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("BOW_ATTACK_MONTAGE " + str(REPORT))


if __name__ == "__main__":
    main()
