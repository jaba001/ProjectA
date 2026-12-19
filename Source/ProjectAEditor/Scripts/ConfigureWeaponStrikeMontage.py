"""Give the basic weapon strike a weapon swing instead of the unarmed punch.
기본 무기 타격이 비무장 주먹 대신 무기를 휘두르도록 연결합니다.

Creates AM_WeaponStrike from the Greystone medium attack and its Skeleton Guard copy when missing,
fills CastMontage of BPDA_Strike and DA_MeleeAttack only while it is empty or still the punch,
and adds the Skeleton Guard override to the units that use the guard skeleton.
Greystone 중간 공격으로 AM_WeaponStrike와 Skeleton Guard 사본을 없을 때만 만들고,
BPDA_Strike·DA_MeleeAttack의 CastMontage가 비었거나 주먹일 때만 채우며,
Skeleton Guard 골격 유닛에 대응 몽타주 교체를 추가합니다.

Options: -WeaponStrikeOverwrite replaces a designer-chosen montage, -WeaponStrikeVerifyOnly saves nothing.
옵션: -WeaponStrikeOverwrite는 디자이너가 고른 몽타주도 교체하고, -WeaponStrikeVerifyOnly는 저장하지 않고 검사만 합니다.
"""
import json
from pathlib import Path

import unreal

ROOT = "/Game/User_JeHoon"
FOLDER = ROOT + "/Assets/ParagonAnimationsRetargetedToManny/GreystoneManny/Attack"
SOURCES = {"AM_WeaponStrike": FOLDER + "/Attack_A_Med", "AM_WeaponStrike_SkeletonGuard": FOLDER + "/Attack_A_Med_SkeletonGuard"}
PUNCH = ROOT + "/Blueprint/Unit/Animation/Montage/MM_Attack_01_Montage"
SKILLS = [ROOT + "/Blueprint/DataAsset/Skills/BPDA_Strike", ROOT + "/Blueprint/DataAsset/Skills/Weapons/DA_MeleeAttack"]
GUARD_UNITS = [ROOT + "/Blueprint/Unit/BP_EnemyUnit", ROOT + "/Blueprint/Unit/BP_SnapshotOpponent"]
REPORT = Path(unreal.Paths.project_dir()).resolve() / "Saved/Automation/WeaponStrikeMontage.json"
ASSETS = unreal.EditorAssetLibrary
COMMAND_LINE = unreal.SystemLibrary.get_command_line()
SWITCHES = unreal.SystemLibrary.parse_command_line(COMMAND_LINE)[1]
VERIFY_ONLY = "-WeaponStrikeVerifyOnly" in COMMAND_LINE
OVERWRITE = "WeaponStrikeOverwrite" in SWITCHES


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def load(path):
    return require(unreal.load_asset(path), "Missing asset: " + path)


def save(asset):
    require(asset.get_path_name().startswith(ROOT + "/"), "Refusing to save outside " + ROOT + ": " + asset.get_path_name())
    require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), "Could not save " + asset.get_path_name())


def montage(name):
    path = FOLDER + "/" + name
    if ASSETS.does_asset_exist(path):
        return load(path)
    require(not VERIFY_ONLY, "Montage missing: " + path)
    source = load(SOURCES[name])
    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("target_skeleton", source.get_editor_property("skeleton"))
    factory.set_editor_property("source_animation", source)
    created = require(unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.AnimMontage, factory), "Could not create " + path)
    save(created)
    return created


def configure():
    report = {"verify_only": VERIFY_ONLY, "skills": {}, "units": {}}
    strike = montage("AM_WeaponStrike")
    guard = montage("AM_WeaponStrike_SkeletonGuard")
    punch = load(PUNCH)
    report["montage_seconds"] = strike.get_play_length()
    for path in SKILLS:
        skill = load(path)
        profile = skill.get_editor_property("round_definition")
        current = profile.get_editor_property("cast_montage")
        replace = current is None or current == punch or OVERWRITE
        if replace and current != strike and not VERIFY_ONLY:
            profile.set_editor_property("cast_montage", strike)
            skill.set_editor_property("round_definition", profile)
            save(skill)
            current = strike
        report["skills"][path] = current.get_path_name() if current else None
        require(skill.get_editor_property("use_round_definition"), path + " must use its round definition for the montage to apply")
        require(current == strike or not replace, path + " still plays the punch")
        windup = profile.get_editor_property("windup_seconds")
        require(windup * strike.get_editor_property("rate_scale") < strike.get_play_length(), path + " windup outlasts the swing")
    for path in GUARD_UNITS:
        blueprint = load(path)
        defaults = unreal.get_default_object(blueprint.generated_class())
        overrides = dict(defaults.get_editor_property("round_montage_overrides"))
        if overrides.get(strike) != guard and not VERIFY_ONLY:
            overrides[strike] = guard
            defaults.set_editor_property("round_montage_overrides", overrides)
            unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
            save(blueprint)
            overrides = dict(unreal.get_default_object(blueprint.generated_class()).get_editor_property("round_montage_overrides"))
        require(overrides.get(strike) == guard, path + " lacks the Skeleton Guard strike override")
        report["units"][path] = guard.get_path_name()
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("[WeaponStrikeMontage] " + json.dumps(report, ensure_ascii=False))


configure()
