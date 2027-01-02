import math
import wave

import unreal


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


def check_wave(sound, destination, name, expected=None):
    check_asset(sound, f"{destination}/{name}", unreal.SoundWave)
    if sound.get_editor_property("num_channels") != 1 or sound.get_editor_property("looping"):
        raise RuntimeError(f"반복 재생이 꺼진 모노 음원이 필요합니다. {name}")
    if sound.get_editor_property("loading_behavior") != unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD:
        raise RuntimeError(f"음원의 첫 오디오 청크 유지 설정을 확인하세요. {name}")
    duration = sound.get_editor_property("duration")
    if not math.isfinite(duration) or duration <= 0:
        raise RuntimeError(f"음원 길이를 확인하세요. {name} {duration}초")
    if expected is not None and not math.isclose(duration, expected, abs_tol=0.001):
        raise RuntimeError(f"음원 길이가 원본과 다릅니다. {name} {duration}초, 원본 {expected}초")


def save(asset):
    if not ASSETS.save_loaded_asset(asset, False):
        raise RuntimeError(f"에셋 저장 실패 {asset.get_path_name()}")


def import_wave(tools, destination, directory, name, duration, overwrite):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(directory / f"{name}.wav"))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", overwrite)
    task.set_editor_property("save", False)
    tools.import_asset_tasks([task])
    objects = task.get_objects()
    if len(objects) != 1:
        raise RuntimeError(f"음원 임포트 실패 {name}")
    sound = check_asset(objects[0], f"{destination}/{name}", unreal.SoundWave)
    sound.set_editor_property("looping", False)
    # Keep the short cues resident so the first sound need not wait for disk access.
    # 첫 재생이 디스크 읽기를 기다리지 않도록 짧은 효과음을 메모리에 유지합니다.
    sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD)
    check_wave(sound, destination, name, duration)
    save(sound)
    return sound
