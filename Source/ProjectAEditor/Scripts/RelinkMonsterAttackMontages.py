import json
from pathlib import Path

import unreal

# Verify by default and repair a selected skill only with -MonsterMontageOverwrite.
# 기본은 검증이며 -MonsterMontageOverwrite가 있을 때만 선택한 스킬의 몽타주를 복구합니다.
ROOT = "/Game/User_JeHoon"
SPEC = json.loads(Path(__file__).with_name("MonsterContentSpecs.json").read_text(encoding="utf-8-sig"))
ARGS = [token.strip('"') for token in unreal.SystemLibrary.get_command_line().split()]
VERIFY = "-MonsterMontageOverwrite" not in ARGS or bool({"-MonsterMontageVerifyOnly", "-MonsterVerifyOnly"}.intersection(ARGS))
REPORT = Path(unreal.Paths.project_dir()).resolve() / "Saved/Automation/MonsterAttackMontages.json"
ASSETS = unreal.EditorAssetLibrary
HELPER = unreal.MonsterAssetLibrary


def require(value, reason):
    if not value:
        raise RuntimeError(reason)
    return value


def load(path):
    return require(unreal.load_asset(path), "Missing asset: " + path)


def main():
    result = {"mode": "verify" if VERIFY else "author", "units": []}
    owners = {unit["id"]: unit for unit in SPEC["units"] if not unit.get("share_animation")}
    selections = [arg for arg in ARGS if arg.partition("=")[0] == "-MonsterOnly"]
    require(len(selections) <= 1, "Use one -MonsterOnly=ID,ID argument")
    ids = {unit["id"] for unit in SPEC["units"]}
    require(len(ids) == len(SPEC["units"]), "Duplicate monster ID in spec")
    selected = set(selections[0].partition("=")[2].strip('"').split(",")) if selections else ids
    require("" not in selected and selected.issubset(ids), "Unknown or empty -MonsterOnly ID")
    for spec in SPEC["units"]:
        if spec["id"] not in selected:
            continue
        owner = require(owners.get(spec.get("share_animation") or spec["id"]), "Invalid animation owner: " + spec["id"])
        montage = load(owner["animation_output"] + "/AM_Monster_" + owner["id"])
        skill_path = ROOT + "/Blueprint/DataAsset/Skills/Monsters/DA_Monster_" + spec["id"]
        skill = load(skill_path)
        unit = load(spec["output"] + "/BP_Monster_" + spec["id"])
        mesh = unreal.get_default_object(unit.generated_class()).get_editor_property("mesh").get_editor_property("skeletal_mesh_asset")
        skeleton = mesh.get_editor_property("skeleton")
        # A montage authored for another skeleton plays as a distorted pose, so the skeletons must match exactly.
        # 다른 골격용 몽타주는 자세가 깨진 채 재생되므로 골격이 정확히 같아야 합니다.
        require(montage.get_editor_property("skeleton") == skeleton, "Montage skeleton mismatch: " + spec["id"])
        require(spec["windup"] < montage.get_play_length(), "Attack release exceeds montage: " + spec["id"])
        profile = skill.get_editor_property("round_definition")
        if not VERIFY and profile.get_editor_property("cast_montage") != montage:
            require(not any(package.get_name() == skill_path for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()), "Unsaved skill: " + skill_path)
            profile.set_editor_property("cast_montage", montage)
            skill.set_editor_property("round_definition", profile)
            require(ASSETS.save_loaded_asset(skill, only_if_is_dirty=False), "Save failed: " + skill.get_path_name())
        profile = skill.get_editor_property("round_definition")
        require(profile.get_editor_property("cast_montage") == montage, "Skill montage not connected: " + spec["id"])
        require(HELPER.validate_monster_skill(skill), "Invalid monster skill contract: " + spec["id"])
        result["units"].append({"id": spec["id"], "skill": skill.get_path_name(), "montage": montage.get_path_name(),
                                "length": montage.get_play_length(), "windup": profile.get_editor_property("windup_seconds")})
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps(result, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    unreal.log("MONSTER_MONTAGE_RELINK_COMPLETE " + str(len(result["units"])))


if __name__ == "__main__":
    main()
