import json
import math
import shutil
import subprocess
import tempfile
import uuid
from pathlib import Path

import unreal


ROOT = Path(unreal.Paths.project_saved_dir()).resolve() / "FormFrame"


def inspect_meshes(model):
    # Keep the import in memory under a unique temporary mount.
    # 검증용 임포트는 고유 임시 경로의 메모리에만 둔다.
    destination = "/Temp/FormFrame_" + uuid.uuid4().hex
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(model))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("async_", False)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    meshes = []
    for asset in task.get_objects():
        if not isinstance(asset, unreal.StaticMesh):
            continue
        bounds = asset.get_bounding_box()
        size = bounds.max - bounds.min
        dimensions = [size.x, size.y, size.z]
        if not all(math.isfinite(value) for value in dimensions) or max(dimensions) <= 0:
            raise RuntimeError(f"메시 크기가 올바르지 않습니다. {asset.get_name()}")
        meshes.append(dict(name=asset.get_name(), size_cm=dimensions, materials=len(asset.get_editor_property("static_materials"))))
    if not meshes:
        raise RuntimeError("GLB에서 스태틱 메시를 가져오지 못했습니다.")
    return meshes


def check_formframe(source):
    path = (ROOT / source).resolve()
    if (not path.is_relative_to(ROOT) or
            path.suffix.lower() != ".mm" or
            not path.is_file()):
        raise ValueError("Saved/FormFrame 안의 .mm 파일을 지정하세요.")
    executable = shutil.which("formframe")
    if not executable:
        raise RuntimeError("PATH에서 FormFrame 실행 파일을 찾지 못했습니다.")
    # Each run gets new outputs so manual edits survive repeated checks.
    # 매번 새 폴더에 출력하여 재검사할 때 수동 수정본을 보존한다.
    output = Path(tempfile.mkdtemp(prefix=path.stem + "_", dir=ROOT))
    model = output / (path.stem + ".glb")
    preview = model.with_suffix(".png")
    command = [executable, "make-model", "eval", str(path), "-o", str(model), "--preview", str(preview), "--summary", str(output / "model.json")]
    result = subprocess.run(command, cwd=output, capture_output=True, encoding="utf-8", errors="replace", timeout=180)
    if result.returncode:
        raise RuntimeError(f"FormFrame 실행 실패\n{result.stderr}\n{result.stdout}")
    if not model.is_file() or not preview.is_file():
        raise RuntimeError("GLB 또는 미리보기 파일이 없습니다.")
    meshes = inspect_meshes(model)
    report = output / "unreal.json"
    report.write_text(json.dumps(meshes, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log(f"FormFrame 스태틱 메시 {len(meshes)}개 검사 완료 {report}")
    return report


if __name__ == "__main__":
    _, _, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    check_formframe(options.get("FormFrameSource", ""))
