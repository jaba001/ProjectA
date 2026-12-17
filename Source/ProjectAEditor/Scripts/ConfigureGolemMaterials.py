import math
import sys
from pathlib import Path

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from ConfigureEnvironmentSurfaces import check_input, clear_surface_graph, connect, require, sampler_type


ROOT = "/Game/User_JeHoon/Assets/Fantasy_Pack/Characters/Golem/Material"
SOURCE = "/Game/Fantasy_Pack/Characters/Golem/Textures/T_Golem_"
MASTER = "M_Monster_Golem"
OWNER = unreal.Name("ProjectA.GolemMaterials")
VERSION = "1"
ASSETS = unreal.EditorAssetLibrary
EDIT = unreal.MaterialEditingLibrary
USAGE = unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH
ARGS = unreal.SystemLibrary.get_command_line().split()
VERIFY = "-GolemMaterialsVerifyOnly" in ARGS
OVERWRITE = not VERIFY and "-GolemMaterialsOverwrite" in ARGS
PRESETS = {
    "MI_Monster_FrostGolem": {
        "ShadowTint": (0.008, 0.068, 0.115), "RockTint": (0.33, 0.88, 1.0), "GlowColor": (0.055, 0.59, 0.91),
        "Roughness": 0.27, "RimWeight": 0.34,
    },
    "MI_Monster_MagmaGolem": {
        "ShadowTint": (0.012, 0.002, 0.001), "RockTint": (0.29, 0.035, 0.012), "GlowColor": (1.75, 0.24, 0.014),
        "Roughness": 0.73, "RimWeight": 0.065,
    },
}


def matches(actual, value):
    if isinstance(value, tuple):
        return all(math.isclose(getattr(actual, key), expected, abs_tol=0.0001) for key, expected in zip("rgba", (*value, 1.0)))
    if isinstance(value, float):
        return math.isclose(actual, value, abs_tol=0.0001)
    return actual == value


def graph(material, textures, author):
    if author:
        clear_surface_graph(material)
        EDIT.set_base_material_usage(material, USAGE)
    require(EDIT.has_material_usage(material, USAGE), "골렘 머티리얼의 스켈레탈 메시 지원이 꺼져 있습니다.")
    saved = {str(expr.get_editor_property("desc")): expr for expr in EDIT.get_material_expressions(material)}

    # Use the same graph description to author the material and check its disk reload.
    # 같은 그래프 명세로 머티리얼을 만들고 저장 후 다시 읽은 연결도 검사합니다.
    def node(role, cls, x, y, **properties):
        expr = EDIT.create_material_expression(material, cls, x, y) if author else saved.get(role)
        require(isinstance(expr, cls), "골렘 머티리얼 노드 확인 실패 " + role)
        if author:
            expr.set_editor_property("desc", role)
        for field, value in properties.items():
            if author:
                expr.set_editor_property(field, unreal.LinearColor(*value, 1.0) if isinstance(value, tuple) else value)
            require(matches(expr.get_editor_property(field), value), "골렘 머티리얼 속성 불일치 " + role + "." + field)
        return expr

    def wire(source, target, pin="", index=0, output=""):
        if author:
            connect(source, target, pin, output)
        else:
            check_input(material, target, index, source, output)

    def output(source, prop, channel=""):
        if author:
            require(EDIT.connect_material_property(source, channel, prop), "골렘 머티리얼 출력 연결 실패 " + str(prop))
        require(EDIT.get_material_property_input_node(material, prop) == source, "골렘 머티리얼 출력 불일치 " + str(prop))
        if channel:
            require(EDIT.get_material_property_input_node_output_name(material, prop) == channel, "골렘 머티리얼 채널 불일치 " + channel)

    def sample(name, x, y):
        tex = textures[name]
        return node(name, unreal.MaterialExpressionTextureSample, x, y, texture=tex, sampler_type=sampler_type(tex))

    def parameter(name, x, y):
        default = PRESETS["MI_Monster_FrostGolem"][name]
        cls = unreal.MaterialExpressionVectorParameter if isinstance(default, tuple) else unreal.MaterialExpressionScalarParameter
        return node(name, cls, x, y, parameter_name=unreal.Name(name), default_value=default)

    def binary(role, cls, left, right, x, y):
        expr = node(role, cls, x, y)
        wire(left, expr, "A")
        wire(right, expr, "B", 1)
        return expr

    # Remap linear albedo luminance into two mineral tones while preserving the original UVs and normal detail.
    # 원본 UV와 법선 디테일을 유지하고 알베도의 선형 휘도를 두 광물색 사이로 변환합니다.
    albedo = sample("Albedo", -1550, -380)
    weights = node("LumaWeights", unreal.MaterialExpressionConstant3Vector, -1550, -50, constant=(0.2126, 0.7152, 0.0722))
    luma = binary("Luminance", unreal.MaterialExpressionDotProduct, albedo, weights, -1250, -250)
    contrast = node("Contrast", unreal.MaterialExpressionConstant, -1250, -75, r=2.25)
    level = binary("StoneValue", unreal.MaterialExpressionMultiply, luma, contrast, -1050, -250)
    alpha = node("StoneRange", unreal.MaterialExpressionSaturate, -850, -250)
    wire(level, alpha)
    base = node("StonePalette", unreal.MaterialExpressionLinearInterpolate, -300, -330)
    wire(parameter("ShadowTint", -610, -650), base, "A")
    wire(parameter("RockTint", -610, -450), base, "B", 1)
    wire(alpha, base, "Alpha", 2)
    output(base, unreal.MaterialProperty.MP_BASE_COLOR)
    output(parameter("Roughness", -300, -100), unreal.MaterialProperty.MP_ROUGHNESS)
    output(sample("Normals", -300, 900), unreal.MaterialProperty.MP_NORMAL)
    output(sample("Metallic", -300, 100), unreal.MaterialProperty.MP_METALLIC, "R")

    # Concentrate glow in the authored cavities and give the polished ice a stronger grazing reflection.
    # 원본의 깊은 틈에 발광을 집중하고 매끈한 빙정 가장자리에 더 강한 빛을 줍니다.
    ao = sample("Ao", -1550, 350)
    output(ao, unreal.MaterialProperty.MP_AMBIENT_OCCLUSION, "R")
    cavity = node("Cavity", unreal.MaterialExpressionOneMinus, -1250, 360)
    wire(ao, cavity, output="R")
    cracks = node("DeepCrevices", unreal.MaterialExpressionPower, -1020, 360, const_exponent=3.0)
    wire(cavity, cracks)
    rim = node("Fresnel", unreal.MaterialExpressionFresnel, -1220, 655)
    edge = binary("EdgeLight", unreal.MaterialExpressionMultiply, rim, parameter("RimWeight", -1220, 905), -940, 660)
    mask = binary("GlowMask", unreal.MaterialExpressionAdd, cracks, edge, -685, 465)
    glow = binary("Glow", unreal.MaterialExpressionMultiply, mask, parameter("GlowColor", -685, 710), -300, 510)
    output(glow, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if author:
        errors = list(EDIT.recompile_material(material) or [])
        require(not errors, "골렘 머티리얼 컴파일 오류 " + str(errors))


def instance(asset, parent, preset, author):
    if author:
        EDIT.set_material_instance_parent(asset, parent)
        EDIT.clear_all_material_instance_parameters(asset)
        for key, value in preset.items():
            if isinstance(value, tuple):
                EDIT.set_material_instance_vector_parameter_value(asset, unreal.Name(key), unreal.LinearColor(*value, 1.0))
            else:
                EDIT.set_material_instance_scalar_parameter_value(asset, unreal.Name(key), value)
        EDIT.update_material_instance(asset)
    require(asset.get_editor_property("parent") == parent, "골렘 인스턴스 부모 불일치 " + asset.get_name())
    for key, value in preset.items():
        name = unreal.Name(key)
        getter = EDIT.get_material_instance_vector_parameter_value if isinstance(value, tuple) else EDIT.get_material_instance_scalar_parameter_value
        require(EDIT.is_material_instance_parameter_overridden(asset, name) and matches(getter(asset, name), value), "골렘 인스턴스 인자 불일치 " + asset.get_name() + "." + key)


def main():
    textures = {suffix: unreal.load_asset(SOURCE + suffix) for suffix in ("Albedo", "Normals", "Ao", "Metallic")}
    for suffix, tex in textures.items():
        require(isinstance(tex, unreal.Texture2D) and tex.get_path_name().split(".")[0] == SOURCE + suffix, "골렘 원본 텍스처 확인 실패 " + suffix)
    outputs = {}
    dirty = {package.get_name() for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    # Check all destinations before touching any package. Existing assets are read-only by default.
    # 작업 전에 모든 저장 경로를 검사하고 기존 에셋은 기본적으로 읽기만 합니다.
    for name in (MASTER, *PRESETS):
        path = ROOT + "/" + name
        require(path not in dirty, "저장하지 않은 변경이 있습니다. " + path)
        cls = unreal.Material if name == MASTER else unreal.MaterialInstanceConstant
        asset = None
        if ASSETS.does_asset_exist(path):
            asset = unreal.load_asset(path)
            require(isinstance(asset, cls) and asset.get_path_name().split(".")[0] == path, "골렘 에셋 경로 또는 종류 불일치 " + path)
            require(ASSETS.get_metadata_tag(asset, OWNER) == VERSION, "다른 제작자의 에셋을 보존합니다. " + path)
        require(not VERIFY or asset, "검증할 에셋이 없습니다. " + path)
        outputs[name] = asset
    for name, asset in outputs.items():
        author = asset is None or OVERWRITE
        if asset is None:
            cls, factory = (unreal.Material, unreal.MaterialFactoryNew()) if name == MASTER else (unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            asset = require(unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, ROOT, cls, factory), "골렘 에셋 생성 실패 " + name)
            ASSETS.set_metadata_tag(asset, OWNER, VERSION)
            outputs[name] = asset
        if name == MASTER:
            graph(asset, textures, author)
        else:
            instance(asset, outputs[MASTER], PRESETS[name], author)
        if author:
            require(asset.get_path_name().split(".")[0] == ROOT + "/" + name, "골렘 저장 경로 불일치 " + name)
            require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), "골렘 에셋 저장 실패 " + name)
        unreal.log(("GOLEM_MATERIAL_SAVED " if author else "GOLEM_MATERIAL_VERIFIED ") + name)
    unreal.log("GOLEM_MATERIALS_COMPLETE")


if __name__ == "__main__":
    main()
