import math
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CombatAudioProfiles import build_profiles
from SoundWaveTools import check_asset, check_wave, import_wave, save, source_duration


ROOT = "/Game/User_JeHoon/Audio/Combat"
CATALOG = f"{ROOT}/DA_CombatSounds"
WAVES = f"{ROOT}/Sounds"
ASSETS = unreal.EditorAssetLibrary
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
BY_WEAPON = {"Skill.Active.Strike", "BPDA_Strike", "DA_MeleeAttack", "DA_DoubleStrike"}


def tag(name):
    value = unreal.GameplayTag()
    if not value.import_text(f'(TagName="{name}")') or name not in value.export_text():
        raise ValueError(f"미등록 태그 {name}")
    return value


def profiles(group, items):
    by_asset = group == "skills"
    result = unreal.Map(unreal.Name if by_asset else unreal.GameplayTag, unreal.CombatSoundProfile)
    for name, (release, impact, pitch) in items.items():
        profile = unreal.CombatSoundProfile()
        profile.set_editor_property("release", release)
        profile.set_editor_property("impact", impact)
        profile.set_editor_property("pitch", pitch)
        profile.set_editor_property("use_weapon", name in BY_WEAPON)
        result[unreal.Name(name) if by_asset else tag(name)] = profile
    return result


def verify(catalog, groups, events, durations):
    sounds = catalog.get_editor_property("sounds")
    if len(sounds) != len(events):
        raise RuntimeError(f"전투 음원 수가 다릅니다. {len(sounds)} / {len(events)}")
    for cue, name in events.items():
        check_wave(sounds.get(unreal.Name(cue)), WAVES, name, durations.get(name))
    for group, expected in groups.items():
        actual = catalog.get_editor_property(group)
        if len(actual) != len(expected):
            raise RuntimeError(f"전투음 매핑 개수가 다릅니다. {group}")
        for key, profile in expected.items():
            current = actual.get(key)
            if not current or any(current.get_editor_property(field) != profile.get_editor_property(field) for field in ("release", "impact", "use_weapon")):
                raise RuntimeError(f"전투음 매핑이 다릅니다. {group} {key}")
            if not math.isclose(current.get_editor_property("pitch"), profile.get_editor_property("pitch"), abs_tol=0.0001):
                raise RuntimeError(f"음높이가 다릅니다. {group} {key}")
    unreal.log(f"전투음 {len(sounds)}개, 액티브 {len(groups['actions'])}개, 스킬 {len(groups['skills'])}개, 무기 {len(groups['weapons'])}종 연결 확인 완료")


def main():
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    overwrite = "OverwriteCombatSounds" in switches
    verify_only = "VerifyCombatSounds" in switches
    catalog = check_asset(unreal.load_asset(CATALOG), CATALOG, unreal.CombatSoundSet) if ASSETS.does_asset_exist(CATALOG) else None
    if (catalog and not overwrite
            and not verify_only):
        raise RuntimeError("기존 설정을 보존합니다. 덮어쓰려면 -OverwriteCombatSounds를 지정하세요.")
    source = options.get("CombatSoundDir")
    directory = Path(source) if source else None
    if (not directory and not verify_only
            or directory and (not directory.is_absolute() or not directory.is_dir())):
        raise ValueError("-CombatSoundDir에 WAV 폴더의 절대 경로를 지정하세요.")
    actions, skills, weapons = build_profiles(PROJECT)
    assets = {file.stem for file in (PROJECT / "Content/User_JeHoon/Blueprint/DataAsset/Skills").rglob("*.uasset")}
    if assets != set(skills):
        raise ValueError(f"스킬 에셋과 음원 설정 불일치 {sorted(assets.symmetric_difference(skills))}")
    groups = {key: profiles(key, items) for key, items in (("actions", actions), ("skills", skills), ("weapons", weapons))}
    cues = {"BodyA", "BodyB", "BodyC", "Fall", "Heal", "Ward", "Block", "Blunt", "Flare", "Shatter", "Thunder", "Acid", "Claw", "ArcHit"}
    for items in (actions, skills, weapons):
        for release, impact, _ in items.values():
            cues.update((release, impact))
    events = {cue: f"S_Combat_{cue}" for cue in sorted(cues)}
    if verify_only:
        if not catalog:
            raise RuntimeError(f"전투 음원 설정이 없습니다. {CATALOG}")
        verify(catalog, groups, events, {name: source_duration(directory / f"{name}.wav") for name in events.values()} if directory else {})
        return

    dirty = {package.get_name() for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    conflicts = dirty.intersection({CATALOG, *(f"{WAVES}/{name}" for name in events.values())})
    if conflicts:
        raise RuntimeError(f"저장하지 않은 변경이 있습니다. {sorted(conflicts)}")
    sounds = {}
    durations = {}
    for cue, name in events.items():
        package = f"{WAVES}/{name}"
        if ASSETS.does_asset_exist(package):
            sound = check_asset(unreal.load_asset(package), package, unreal.SoundWave)
            if not overwrite:
                check_wave(sound, WAVES, name)
                sounds[cue] = sound
                continue
        durations[name] = source_duration(directory / f"{name}.wav")

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for cue, name in events.items():
        if name in durations:
            sounds[cue] = import_wave(tools, WAVES, directory, name, durations[name], overwrite)
    if not catalog:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.CombatSoundSet)
        catalog = check_asset(tools.create_asset("DA_CombatSounds", ROOT, None, factory), CATALOG, unreal.CombatSoundSet)
    catalog.set_editor_property("sounds", sounds)
    for group, data in groups.items():
        catalog.set_editor_property(group, data)
    verify(catalog, groups, events, durations)
    save(catalog)


main()
