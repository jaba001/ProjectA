import json
import struct
import sys
from math import cos, pi, sin
from pathlib import Path
from types import SimpleNamespace

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import BakeAdversaryMotion as anim
from TownResidents import CAST, WHEAT_SMITH
from TownThemeLib import require

# Bake the textured TripoSG export with GeometryScripting and -AllowCommandletRendering.
# GeometryScripting과 -AllowCommandletRendering을 켜고 텍스처가 포함된 TripoSG 전신 모델을 굽는다.
MESH, CLIP, _ = CAST["WheatSmith"]
MATERIAL = WHEAT_SMITH + "M_Smith"
TEXTURE = WHEAT_SMITH + "T_WheatSmith"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
A = u.EditorAssetLibrary
E = u.MaterialEditingLibrary


def create(path, cls, factory):
    folder, name = path.rsplit("/", 1)
    return require(u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory), path)


def read_smith(path):
    # Accept the packed triangle buffers and embedded PNG from this specific single-mesh export.
    # 단일 전신 모델 내보내기 결과의 연속 삼각형 버퍼와 내장 PNG만 읽는다.
    raw = path.read_bytes()
    magic, version, size, count, kind = struct.unpack_from("<4sIII4s", raw)
    require((magic, version, size, kind) == (b"glTF", 2, len(raw), b"JSON"), str(path))
    gltf = json.loads(raw[20 : 20 + count])
    length, kind = struct.unpack_from("<I4s", raw, 20 + count)
    require(kind == b"BIN\x00" and len(raw) == 28 + count + length, "바이너리 데이터 오류")
    binary = memoryview(raw)[28 + count :]
    (mesh,) = gltf["meshes"]
    (primitive,) = mesh["primitives"]
    require(primitive.get("mode", 4) == 4, "삼각형 메시 필요")

    def view(index):
        section = gltf["bufferViews"][index]
        require(section["buffer"] == 0 and "byteStride" not in section, "연속 버퍼 필요")
        start = section.get("byteOffset", 0)
        return binary[start : start + section["byteLength"]]

    def read(index, component, shape, fmt):
        accessor = gltf["accessors"][index]
        require((accessor["componentType"], accessor["type"]) == (component, shape), shape)
        data = view(accessor["bufferView"])[accessor.get("byteOffset", 0) :]
        require(len(data) == accessor["count"] * struct.calcsize(fmt), shape)
        return data

    attributes = primitive["attributes"]
    positions = list(struct.iter_unpack("<3f", read(attributes["POSITION"], 5126, "VEC3", "<3f")))
    uv = list(struct.iter_unpack("<2f", read(attributes["TEXCOORD_0"], 5126, "VEC2", "<2f")))
    triangles = list(struct.iter_unpack("<3I", read(primitive["indices"], 5125, "SCALAR", "<I")))
    require(len(positions) == len(uv) and max(max(face) for face in triangles) < len(positions), "전신 메시 정점 오류")
    (image,) = gltf["images"]
    require(image["mimeType"] == "image/png", "내장 PNG 필요")
    return positions, uv, triangles, view(image["bufferView"])


def make_material(png, replace):
    if not A.does_asset_exist(TEXTURE) or replace:
        file = Path(u.Paths.project_saved_dir()).resolve() / "SmithAI" / "T_WheatSmith.png"
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(png)
        task = u.AssetImportTask()
        task.set_editor_property("filename", str(file))
        task.set_editor_property("destination_path", WHEAT_SMITH.rstrip("/"))
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", replace)
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        (texture,) = task.get_objects()
        require(texture.get_path_name().split(".")[0] == TEXTURE, TEXTURE)
        texture.set_editor_property("lod_group", u.TextureGroup.TEXTUREGROUP_CHARACTER)
        require(A.save_loaded_asset(texture, False), TEXTURE)
    if A.does_asset_exist(MATERIAL):
        material = anim.asset(MATERIAL)
        if not replace:
            return material
        E.delete_all_material_expressions(material)
    else:
        material = create(MATERIAL, u.Material, u.MaterialFactoryNew())
    E.set_base_material_usage(material, u.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    material.set_editor_property("two_sided", False)
    color = E.create_material_expression(material, u.MaterialExpressionTextureSample, -590, -100)
    color.set_editor_property("texture", anim.asset(TEXTURE))
    rough = E.create_material_expression(material, u.MaterialExpressionConstant, -220, 40)
    rough.set_editor_property("r", 0.74)
    require(E.connect_material_property(color, "RGB", u.MaterialProperty.MP_BASE_COLOR), MATERIAL)
    require(E.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS), MATERIAL)
    E.recompile_material(material)
    require(A.save_loaded_asset(material, False), MATERIAL)
    return material


def smooth(value):
    t = min(1, max(0, value))
    return t * t * (3 - 2 * t)


def bindings(x, y, z):
    # The grip and blade are sculpted in place. Keep their motion together and isolate the neck behind the blade.
    # 검을 쥔 자세로 생성된 모델이므로 양손과 검을 함께 움직이고 칼날 뒤쪽 목만 따로 회전시킨다.
    upper = smooth((z - 104) / 29)
    head = smooth((z - 144) / 15) * smooth((31 - abs(x)) / 11) * smooth((29 - y) / 9)
    return {"pelvis": 1 - upper, "spine_05": upper - head, "head": head}


def motion(skeleton, reference):
    # Keep Manny's reference bone lengths and the standing pose baked into the mesh.
    # 매니의 기준 본 길이와 메시 자체의 서 있는 자세를 유지한다.
    rest = anim.extract(skeleton.get_reference_pose())
    axes = {}
    for name in ("spine_03", "spine_05", "neck_01", "head"):
        world = anim.EXT.get_bone_pose(skeleton.get_reference_pose(), name, u.AnimPoseSpaces.WORLD)
        axes[name] = anim.inverse(anim.unpack(world)[1])
    frames = []
    for i in range(121):
        t = 2 * pi * i / 120
        pose = dict(rest)
        for name, axis, angle in (("spine_03", anim.X, 0.85 * sin(t)), ("spine_05", anim.Y, 0.96 * cos(t)), ("neck_01", anim.X, -1.8 + 2.7 * sin(t - 0.5)), ("head", anim.Z, 3.1 * cos(t - 0.25))):
            position, rotation = rest[name]
            pose[name] = position, anim.unit(anim.qmul(rotation, anim.rotation(anim.rotate(axes[name], axis), angle)))
        frames.append(pose)
    if A.does_asset_exist(CLIP):
        clip = anim.asset(CLIP)
        require(clip.get_editor_property("skeleton") == skeleton, CLIP)
    else:
        factory = u.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        factory.set_editor_property("edit_after_new", False)
        factory.set_editor_property("preview_skeletal_mesh", reference)
        clip = create(CLIP, u.AnimSequence, factory)
    if hasattr(clip, "set_preview_mesh"):
        clip.set_preview_mesh(reference)
    anim.write_frames(SimpleNamespace(rest=rest), clip, frames)


def bind_mesh(skeleton, material, positions, uv, triangles):
    # Convert glTF meters (Y up, Z forward) to centimeters and center the stance over Manny's feet.
    # glTF 미터 좌표(Y 위, Z 앞)를 센티미터로 바꾸고 두 발의 중심을 매니에 맞춘다.
    points = [(100 * x, 100 * z + 10, 100 * y) for x, y, z in positions]
    buffers = u.GeometryScriptSimpleMeshBuffers()
    buffers.vertices = [u.Vector(*p) for p in points]
    buffers.triangles = [u.IntVector(*face) for face in triangles]
    buffers.uv0 = [u.Vector2D(*coord) for coord in uv]
    dynamic = u.DynamicMesh()
    dynamic.append_buffers_to_mesh(buffers)
    dynamic.mesh_create_bone_weights()
    indices = {name: i for i, name in enumerate(anim.extract(skeleton.get_reference_pose()))}
    for i, p in enumerate(points):
        weights = [u.GeometryScriptBoneWeight(bone_index=indices[name], weight=w) for name, w in bindings(*p).items() if w > 0.00001]
        require(dynamic.set_vertex_bone_weights(i, weights)[1], str(i))
    dynamic.set_per_vertex_normals()
    dynamic.compute_tangents(u.GeometryScriptTangentsOptions())
    if A.does_asset_exist(MESH):
        result = anim.asset(MESH)
        require(result.get_editor_property("skeleton") == skeleton, MESH)
        options = u.GeometryScriptCopyMeshToAssetOptions()
        options.enable_recompute_normals = True
        options.enable_recompute_tangents = True
        _, outcome = u.GeometryScript_AssetUtils.copy_mesh_to_skeletal_mesh(dynamic, result, options, u.GeometryScriptMeshWriteLOD())
    else:
        options = u.GeometryScriptCreateNewSkeletalMeshAssetOptions()
        options.materials = {"Smith": material}
        options.enable_recompute_normals = True
        options.enable_recompute_tangents = True
        result, outcome = u.GeometryScript_NewAssetUtils.create_new_skeletal_mesh_asset_from_mesh(dynamic, skeleton, MESH, options)
    require(result and outcome == u.GeometryScriptOutcomePins.SUCCESS, MESH)
    require(result.get_editor_property("materials")[0].material_interface == material, MATERIAL)
    require(A.save_loaded_asset(result, False), MESH)
    return result


def run():
    _, switches, options = u.SystemLibrary.parse_command_line(u.SystemLibrary.get_command_line())
    replace = "ReplaceWheatSmith" in switches
    paths = (MESH, MATERIAL, TEXTURE, CLIP)
    if not replace and all(A.does_asset_exist(path) for path in paths):
        u.log("황금밀밭 무기 상인 기존 에셋 유지")
        return
    require(not any(p.get_name() in paths for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()), "저장하지 않은 무기 상인 변경이 있습니다.")
    default = Path(u.Paths.project_dir()).resolve() / "Docs/Models/Npcs/WheatSmith.glb"
    source = Path(options.get("SmithModel", str(default)))
    require(source.is_file(), "전신 모델 경로를 -SmithModel로 지정하세요. " + str(source))
    positions, uv, triangles, png = read_smith(source)
    skeleton = anim.asset(MANNY).get_editor_property("skeleton")
    material = make_material(png, replace)
    if replace or not A.does_asset_exist(MESH):
        bind_mesh(skeleton, material, positions, uv, triangles)
    if replace or not A.does_asset_exist(CLIP):
        motion(skeleton, anim.asset(MESH))
    u.log(f"황금밀밭 무기 상인 {len(positions)}개 정점, {len(triangles)}개 삼각형")


if __name__ == "__main__":
    run()
