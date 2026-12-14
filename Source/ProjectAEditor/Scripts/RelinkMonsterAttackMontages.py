import json
from pathlib import Path

import unreal

# Reconnect each monster attack skill to its own skeleton's montage after the reference was lost in a folder move.
# 폴더 이동 중 끊긴 몬스터 공격 스킬의 몽타주 참조를 각 몬스터 골격용 몽타주로 다시 연결합니다.
ROOT = "/Game/User_JeHoon"
SPEC = json.loads(Path(__file__).with_name("MonsterContentSpecs.json").read_text(encoding="utf-8-sig"))
VERIFY = "-MonsterMontageVerifyOnly" in unreal.SystemLibrary.get_command_line()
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
    for spec in SPEC["units"]:
        owner = spec.get("share_animation") or spec["id"]
        montage = load(SPEC_PATHS[owner])
        skill = load(ROOT + "/Blueprint/DataAsset/Skills/Monsters/DA_Monster_" + spec["id"])
        unit = load(spec["output"] + "/BP_Monster_" + spec["id"])
        mesh = unreal.get_default_object(unit.generated_class()).get_editor_property("mesh").get_editor_property("skeletal_mesh_asset")
        skeleton = mesh.get_editor_property("skeleton")
        # A montage authored for another skeleton plays as a distorted pose, so the skeletons must match exactly.
        # 다른 골격용 몽타주는 자세가 깨진 채 재생되므로 골격이 정확히 같아야 합니다.
        require(montage.get_editor_property("skeleton") == skeleton, "Montage skeleton mismatch: " + spec["id"])
        require(spec["windup"] < montage.get_play_length(), "Attack release exceeds montage: " + spec["id"])
        profile = skill.get_editor_property("round_definition")
        if not VERIFY and profile.get_editor_property("cast_montage") != montage:
            profile.set_editor_property("cast_montage", montage)
            skill.set_editor_property("round_definition", profile)
            require(ASSETS.save_loaded_asset(skill, only_if_is_dirty=False), "Save failed: " + skill.get_path_name())
        profile = skill.get_editor_property("round_definition")
        require(profile.get_editor_property("cast_montage") == montage, "Skill montage not connected: " + spec["id"])
        require(HELPER.validate_monster_skill(skill), "Invalid monster skill contract: " + spec["id"])
        result["units"].append({"id": spec["id"], "skill": skill.get_path_name(), "montage": montage.get_path_name(), "length": montage.get_play_length(), "windup": profile.get_editor_property("windup_seconds")})
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps(result, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    unreal.log("MONSTER_MONTAGE_RELINK_COMPLETE " + str(len(result["units"])))


SPEC_PATHS = {
    "Orc": ROOT + "/Assets/Fantasy_Pack/Characters/Orc_Hummer/Animations/AM_Monster_Orc",
    "Troll": ROOT + "/Assets/Fantasy_Pack/Characters/Troll/Animations/AM_Monster_Troll",
    "Werewolf": ROOT + "/Assets/Fantasy_Pack/Characters/Werewolf/Animations/AM_Monster_Werewolf",
    "Golem": ROOT + "/Assets/Fantasy_Pack/Characters/Golem/Animations/AM_Monster_Golem",
    "Wolf": ROOT + "/Assets/StylizedCreaturesBundle/Animations/Wolf/AM_Monster_Wolf",
    "Bear": ROOT + "/Assets/StylizedCreaturesBundle/Animations/Bear/AM_Monster_Bear",
    "Boar": ROOT + "/Assets/StylizedCreaturesBundle/Animations/Boar/AM_Monster_Boar",
    "Spider": ROOT + "/Assets/StylizedCreaturesBundle/Animations/Spider/AM_Monster_Spider",
    "Crocodile": ROOT + "/Assets/StylizedCreaturesBundle/Animations/Crocodile/AM_Monster_Crocodile",
    "Toad": ROOT + "/Assets/StylizedCreaturesBundle/Animations/Toad/AM_Monster_Toad",
}


if __name__ == "__main__":
    main()
