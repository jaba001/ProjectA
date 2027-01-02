import math
import re
import wave
from pathlib import Path

import unreal


ROOT = "/Game/User_JeHoon/UI/Shared"
CATALOG = f"{ROOT}/DA_UISounds"
SOUNDS = f"{ROOT}/Sounds"
NAMES = "Hover Press Select ToggleOn ToggleOff Open Close Page Confirm Error Drag Drop Equip Buy Sell Refresh Notice Reward Battle Victory Defeat".split()
EVENTS = {f"S_UI_{name}": getattr(unreal.ProjectUISound, re.sub(r"(?<!^)(?=[A-Z])", "_", name).upper()) for name in NAMES}
ASSETS = unreal.EditorAssetLibrary


def source_duration(filename):
    with wave.open(str(filename), "rb") as source:
        if source.getnchannels() != 1 or source.getnframes() == 0:
            raise ValueError(f"비어 있지 않은 모노 WAV가 필요합니다. {filename}")
        return source.getnframes() / source.getframerate()


def check_asset(asset, package, asset_type):
    if not isinstance(asset, asset_type) or asset.get_path_name() != f"{package}.{package.rsplit('/', 1)[1]}":
        raise RuntimeError(f"에셋의 경로 또는 자료형을 확인하세요. {package}")
    return asset


def check_wave(sound, name, expected=None):
    check_asset(sound, f"{SOUNDS}/{name}", unreal.SoundWave)
    if sound.get_editor_property("num_channels") != 1 or sound.get_editor_property("looping"):
        raise RuntimeError(f"반복 재생이 꺼진 모노 음원이 필요합니다. {name}")
    if sound.get_editor_property("loading_behavior") != unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD:
        raise RuntimeError(f"UI 음원의 첫 오디오 청크 유지 설정을 확인하세요. {name}")
    duration = sound.get_editor_property("duration")
    if not math.isfinite(duration) or duration <= 0:
        raise RuntimeError(f"음원 길이를 확인하세요. {name} {duration}초")
    if expected is not None and not math.isclose(duration, expected, abs_tol=0.001):
        raise RuntimeError(f"음원 길이가 원본과 다릅니다. {name} {duration}초, 원본 {expected}초")


def verify(catalog, durations):
    sounds = catalog.get_editor_property("sounds")
    if len(sounds) != len(EVENTS):
        raise RuntimeError(f"UI 음원 수를 확인하세요. {len(sounds)}/{len(EVENTS)}")
    for name, event in EVENTS.items():
        check_wave(sounds.get(event), name, durations.get(name))
    unreal.log(f"UI 음원 {len(sounds)}개 참조 및 재생 속성 확인 완료")


def save(asset):
    if not ASSETS.save_loaded_asset(asset, False):
        raise RuntimeError(f"에셋 저장 실패 {asset.get_path_name()}")


def import_wave(tools, directory, name, duration, overwrite):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(directory / f"{name}.wav"))
    task.set_editor_property("destination_path", SOUNDS)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", overwrite)
    task.set_editor_property("save", False)
    tools.import_asset_tasks([task])
    objects = task.get_objects()
    if len(objects) != 1:
        raise RuntimeError(f"음원 임포트 실패 {name}")
    sound = check_asset(objects[0], f"{SOUNDS}/{name}", unreal.SoundWave)
    sound.set_editor_property("looping", False)
    # Keep the short cues resident so the first button press need not wait for disk access.
    # 첫 입력이 디스크 읽기를 기다리지 않도록 짧은 효과음을 메모리에 유지합니다.
    sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD)
    check_wave(sound, name, duration)
    save(sound)
    return sound


def main():
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    overwrite = "OverwriteUISounds" in switches
    verify_only = "VerifyUISounds" in switches
    catalog = check_asset(unreal.load_asset(CATALOG), CATALOG, unreal.ProjectUISoundSet) if ASSETS.does_asset_exist(CATALOG) else None
    if (catalog and not overwrite
            and not verify_only):
        unreal.log("기존 UI 음원 설정을 유지합니다. 다시 임포트하려면 -OverwriteUISounds를 지정하세요.")
        return
    source = options.get("UISoundDir")
    directory = Path(source) if source else None
    if (not directory and not verify_only
            or directory and (not directory.is_absolute() or not directory.is_dir())):
        raise ValueError("-UISoundDir에 WAV 폴더의 절대 경로를 지정하세요.")
    if verify_only:
        if not catalog:
            raise RuntimeError(f"UI 음원 설정이 없습니다. {CATALOG}")
        verify(catalog, {name: source_duration(directory / f"{name}.wav") for name in EVENTS} if directory else {})
        return
    # Check every input and destination before the first write to preserve unsaved edits.
    # 저장하지 않은 편집 내용을 보호하기 위해 쓰기 전에 모든 원본과 대상 경로를 검사합니다.
    dirty = {package.get_name() for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    conflicts = dirty.intersection({CATALOG, *(f"{SOUNDS}/{name}" for name in EVENTS)})
    if conflicts:
        raise RuntimeError(f"저장하지 않은 변경이 있습니다. {sorted(conflicts)}")
    sounds = {}
    durations = {}
    for name, event in EVENTS.items():
        package = f"{SOUNDS}/{name}"
        if ASSETS.does_asset_exist(package):
            sound = check_asset(unreal.load_asset(package), package, unreal.SoundWave)
            if not overwrite:
                check_wave(sound, name)
                sounds[event] = sound
                continue
        durations[name] = source_duration(directory / f"{name}.wav")

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name, duration in durations.items():
        sounds[EVENTS[name]] = import_wave(tools, directory, name, duration, overwrite)
    if not catalog:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.ProjectUISoundSet)
        catalog = check_asset(tools.create_asset("DA_UISounds", ROOT, None, factory), CATALOG, unreal.ProjectUISoundSet)
    catalog.set_editor_property("sounds", sounds)
    verify(catalog, durations)
    save(catalog)
    unreal.log(f"UI 음원 {len(durations)}개 임포트 및 설정 저장 완료")


main()
