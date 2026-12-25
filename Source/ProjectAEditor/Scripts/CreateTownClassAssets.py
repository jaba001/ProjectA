# Author the skills, materials and light that town classes and constraints use. Existing assets are kept unless -TownClassOverwrite is given.
# 마을 전직과 제약이 쓰는 스킬·재질·조명을 만듭니다. -TownClassOverwrite를 주지 않으면 이미 있는 에셋을 유지합니다.
import unreal


ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDIT = unreal.MaterialEditingLibrary
OVERWRITE = "-TownClassOverwrite" in unreal.SystemLibrary.get_command_line()
SKILLS = "/Game/User_JeHoon/Blueprint/DataAsset/Skills/Towns"
MATERIALS = "/Game/User_JeHoon/Blueprint/Environment/Towns"
MONTAGE = "/Game/User_JeHoon/Blueprint/Unit/Animation/Montage/MM_Attack_01_Montage"
UNARMED = "/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack"


def require(value, reason):
    if not value:
        raise RuntimeError(reason)
    return value


def make(folder, name, cls, factory):
    path = folder + "/" + name
    if ASSETS.does_asset_exist(path):
        return unreal.load_asset(path), OVERWRITE
    return require(TOOLS.create_asset(name, folder, cls, factory), "에셋을 만들 수 없습니다. " + path), True


def skill(name, skill_id, title, description, tag, strikes):
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.SkillDefinitionDataAsset)
    asset, write = make(SKILLS, name, unreal.SkillDefinitionDataAsset, factory)
    if not write:
        return
    base = require(unreal.load_asset(UNARMED), "기본 비무장 스킬이 없습니다.")
    profile = base.get_editor_property("round_definition").copy()
    tags = unreal.GameplayTagContainer()
    names = [tag, "Skill.Attack.Melee", "Skill.Element.Physical"]
    require(tags.import_text("(GameplayTags=(" + ",".join('(TagName="' + entry + '")' for entry in names) + "))"), "스킬 태그를 읽을 수 없습니다.")
    profile.set_editor_property("effect_tags", tags)
    profile.set_editor_property("cast_montage", require(unreal.load_asset(MONTAGE), "주먹 몽타주가 없습니다."))
    profile.set_editor_property("melee_strikes", [unreal.CombatMeleeStrike(delay_seconds=delay) for delay in strikes])
    values = {
        "use_round_definition": True,
        "round_definition": profile,
        "skill_id": unreal.Name(skill_id),
        "skill_name": unreal.Text(title),
        "skill_description": unreal.Text(description),
        "target_rule": unreal.SkillTargetRule.ENEMY_UNIT,
        "skill_icon": base.get_editor_property("skill_icon"),
    }
    for key, value in values.items():
        asset.set_editor_property(key, value)
    require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), "저장하지 못했습니다. " + name)


def icons():
    # Point each class skill at an unused picture of the shared attack sheet, as (left, top, right, bottom) pixels.
    # 직업 스킬마다 공용 공격 그림판에서 쓰지 않던 그림의 왼쪽·위·오른쪽·아래 픽셀을 연결합니다.
    path = "/Game/User_JeHoon/UI/Shared/SkillIcons/DA_SkillIcons"
    asset = require(unreal.load_asset(path), "스킬 아이콘 모음이 없습니다.")
    sheet = require(unreal.load_asset("/Game/User_JeHoon/UI/Shared/SkillIcons/T_SkillAttacks"), "공격 아이콘 그림판이 없습니다.")
    tiles = asset.get_editor_property("definition_icons")
    changed = False
    for name, box in {"DA_TownFist": (797, 782, 931, 892), "DA_TownClaw": (1181, 782, 1315, 892)}.items():
        definition = require(unreal.load_asset(SKILLS + "/" + name), "스킬이 없습니다. " + name)
        if definition in tiles and not OVERWRITE:
            continue
        tile = unreal.SkillIconTile()
        tile.set_editor_property("texture", sheet)
        tile.set_editor_property("uv_min", unreal.Vector2D(box[0] / 1536.0, box[1] / 1024.0))
        tile.set_editor_property("uv_max", unreal.Vector2D(box[2] / 1536.0, box[3] / 1024.0))
        tiles[definition] = tile
        changed = True
    if changed:
        asset.set_editor_property("definition_icons", tiles)
        require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), "스킬 아이콘 모음을 저장하지 못했습니다.")


def stealth():
    parent, write = make(MATERIALS, "M_TownStealth", unreal.Material, unreal.MaterialFactoryNew())
    if write:
        EDIT.delete_all_material_expressions(parent)
        parent.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        parent.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        parent.set_editor_property("used_with_skeletal_mesh", True)
        color = EDIT.create_material_expression(parent, unreal.MaterialExpressionVectorParameter, -500, -100)
        color.set_editor_property("parameter_name", "Color")
        color.set_editor_property("default_value", unreal.LinearColor(0.25, 0.4, 0.7, 1.0))
        opacity = EDIT.create_material_expression(parent, unreal.MaterialExpressionScalarParameter, -500, 150)
        opacity.set_editor_property("parameter_name", "Opacity")
        opacity.set_editor_property("default_value", 0.45)
        # A brighter rim keeps the outline readable without showing the inside.
        # 가장자리만 밝게 해 안쪽을 드러내지 않고도 윤곽을 알아보게 합니다.
        rim = EDIT.create_material_expression(parent, unreal.MaterialExpressionFresnel, -500, 300)
        blend = EDIT.create_material_expression(parent, unreal.MaterialExpressionLinearInterpolate, -250, 200)
        blend.set_editor_property("const_a", 0.35)
        blend.set_editor_property("const_b", 1.0)
        EDIT.connect_material_expressions(rim, "", blend, "Alpha")
        alpha = EDIT.create_material_expression(parent, unreal.MaterialExpressionMultiply, -80, 150)
        EDIT.connect_material_expressions(opacity, "", alpha, "A")
        EDIT.connect_material_expressions(blend, "", alpha, "B")
        EDIT.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        EDIT.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
        EDIT.recompile_material(parent)
        require(ASSETS.save_loaded_asset(parent, only_if_is_dirty=False), "은신 재질을 저장하지 못했습니다.")
    for name, tint, amount in (("MI_TownStealthAlly", (0.25, 0.4, 0.7), 0.75), ("MI_TownStealthEnemy", (0.02, 0.02, 0.03), 0.25)):
        instance, write = make(MATERIALS, name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        if not write:
            continue
        EDIT.set_material_instance_parent(instance, parent)
        EDIT.set_material_instance_vector_parameter_value(instance, "Color", unreal.LinearColor(*tint, 1.0))
        EDIT.set_material_instance_scalar_parameter_value(instance, "Opacity", amount)
        EDIT.update_material_instance(instance)
        require(ASSETS.save_loaded_asset(instance, only_if_is_dirty=False), "은신 재질을 저장하지 못했습니다. " + name)


def cocoon():
    silk, write = make(MATERIALS, "M_TownCocoon", unreal.Material, unreal.MaterialFactoryNew())
    if not write:
        return
    EDIT.delete_all_material_expressions(silk)

    def node(cls, x, y, **values):
        made = EDIT.create_material_expression(silk, cls, x, y)
        for key, value in values.items():
            made.set_editor_property(key, value)
        return made

    def vector(x, y, z, px, py):
        return node(unreal.MaterialExpressionConstant3Vector, px, py, constant=unreal.LinearColor(x, y, z, 1.0))

    position = node(unreal.MaterialExpressionLocalPosition, -1300, 0)
    drift = node(unreal.MaterialExpressionNoise, -1000, 500, scale=0.02, levels=1, output_min=-0.35, output_max=0.35)
    EDIT.connect_material_expressions(position, "", drift, "Position")
    strands = []
    # Strands wind around the cocoon at crossing angles and wander a little so they look hand-spun.
    # 실이 서로 엇갈린 각도로 고치를 감고, 조금씩 흔들려 자연스럽게 엮인 모양이 됩니다.
    for index, (x, y, z) in enumerate(((0.03, 0.05, 0.16), (0.07, -0.03, 0.11), (-0.06, 0.04, 0.21))):
        row = 150 + index * 220
        tilt = node(unreal.MaterialExpressionDotProduct, -900, row)
        EDIT.connect_material_expressions(position, "", tilt, "A")
        EDIT.connect_material_expressions(vector(x, y, z, -1100, row), "", tilt, "B")
        wind = node(unreal.MaterialExpressionAdd, -750, row)
        EDIT.connect_material_expressions(tilt, "", wind, "A")
        EDIT.connect_material_expressions(drift, "", wind, "B")
        wave = node(unreal.MaterialExpressionSine, -620, row, period=1.0)
        EDIT.connect_material_expressions(wind, "", wave, "")
        strands.append(wave)
    weave = strands[0]
    for index, strand in enumerate(strands[1:]):
        merged = node(unreal.MaterialExpressionMax, -420 + index * 100, 200)
        EDIT.connect_material_expressions(weave, "", merged, "A")
        EDIT.connect_material_expressions(strand, "", merged, "B")
        weave = merged
    contrast = node(unreal.MaterialExpressionSmoothStep, -150, 200, const_min=0.1, const_max=1.0)
    EDIT.connect_material_expressions(weave, "", contrast, "Value")
    color = node(unreal.MaterialExpressionLinearInterpolate, 40, 0)
    EDIT.connect_material_expressions(vector(0.30, 0.30, 0.32, -250, -200), "", color, "A")
    EDIT.connect_material_expressions(vector(0.95, 0.94, 0.90, -250, -60), "", color, "B")
    EDIT.connect_material_expressions(contrast, "", color, "Alpha")
    EDIT.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    EDIT.connect_material_property(node(unreal.MaterialExpressionConstant, 40, 200, r=0.65), "", unreal.MaterialProperty.MP_ROUGHNESS)
    EDIT.recompile_material(silk)
    require(ASSETS.save_loaded_asset(silk, only_if_is_dirty=False), "고치 재질을 저장하지 못했습니다.")


def unlit(name, blend, code, output, **inputs):
    """Unlit two-sided material whose look comes from one HLSL node; a four-channel result also drives the opacity."""
    material, write = make(MATERIALS, name, unreal.Material, unreal.MaterialFactoryNew())
    if not write:
        return material
    EDIT.delete_all_material_expressions(material)
    for key, value in {"blend_mode": blend, "shading_model": unreal.MaterialShadingModel.MSM_UNLIT, "two_sided": True, "used_with_instanced_static_meshes": True}.items():
        material.set_editor_property(key, value)
    custom = EDIT.create_material_expression(material, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", code)
    custom.set_editor_property("output_type", output)
    pins = []
    for key in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    custom.set_editor_property("inputs", pins)
    for row, (key, cls) in enumerate(inputs.items()):
        EDIT.connect_material_expressions(EDIT.create_material_expression(material, cls, -700, row * 150), "", custom, key)
    if output == unreal.CustomMaterialOutputType.CMOT_FLOAT4:
        for row, (channels, target) in enumerate((("rgb", unreal.MaterialProperty.MP_EMISSIVE_COLOR), ("a", unreal.MaterialProperty.MP_OPACITY_MASK if blend == unreal.BlendMode.BLEND_MASKED else unreal.MaterialProperty.MP_OPACITY))):
            mask = EDIT.create_material_expression(material, unreal.MaterialExpressionComponentMask, -150, row * 150)
            for channel in "rgba":
                mask.set_editor_property(channel, channel in channels)
            EDIT.connect_material_expressions(custom, "", mask, "")
            EDIT.connect_material_property(mask, "", target)
    else:
        EDIT.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    EDIT.recompile_material(material)
    require(ASSETS.save_loaded_asset(material, only_if_is_dirty=False), "재질을 저장하지 못했습니다. " + name)
    return material


def constraints():
    four = unreal.CustomMaterialOutputType.CMOT_FLOAT4
    unlit("M_TownThread", unreal.BlendMode.BLEND_OPAQUE, "return float3(1.6, 0.02, 0.05) * (0.8 + 0.2 * sin(T * 3.0));", unreal.CustomMaterialOutputType.CMOT_FLOAT3, T=unreal.MaterialExpressionTime)
    beam = unlit("M_TownStarBeam", unreal.BlendMode.BLEND_TRANSLUCENT, "float h = saturate(P.z / 100.0 + 0.5); return float4(float3(1.8, 1.45, 0.8), 0.015 + 0.1 * h * h * h);", four, P=unreal.MaterialExpressionLocalPosition)
    # Each cell of the scrolling grid holds at most one flake with its own color and tumble.
    # 흘러내리는 격자의 칸마다 색과 회전이 다른 색종이를 많아야 한 장씩 둡니다.
    confetti = unlit("M_TownConfetti", unreal.BlendMode.BLEND_MASKED, """
float2 grid = UV * float2(26.0, 9.0) + float2(sin(T * 0.7 + UV.y * 9.0) * 0.4, -T * 1.1);
float2 cell = floor(grid);
float2 local = frac(grid) - 0.5;
float pick = frac(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453);
float hue = frac(pick * 57.31);
float spin = T * (2.0 + 3.0 * hue) + hue * 6.28;
local = float2(local.x * cos(spin) - local.y * sin(spin), local.x * sin(spin) + local.y * cos(spin));
float3 color = saturate(abs(frac(hue + float3(0.0, 0.667, 0.333)) * 6.0 - 3.0) - 1.0);
float flake = step(0.86, pick) * step(abs(local.x), 0.26) * step(abs(local.y), 0.13) * step(abs(N.z), 0.5);
return float4(color * 1.3 + 0.12, flake);
""", four, UV=unreal.MaterialExpressionTextureCoordinate, T=unreal.MaterialExpressionTime, N=unreal.MaterialExpressionVertexNormalWS)

    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.Actor)
    path = MATERIALS + "/BP_TownStar"
    # The Blueprint is the user's to adjust, so it is only ever created, never rebuilt.
    # Blueprint는 사용자가 직접 고치는 에셋이므로 새로 만들기만 하고 다시 만들지 않습니다.
    if ASSETS.does_asset_exist(path):
        return
    blueprint = require(TOOLS.create_asset("BP_TownStar", MATERIALS, unreal.Blueprint, factory), "축제 조명 Blueprint를 만들 수 없습니다.")
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    root = subsystem.k2_gather_subobject_data_for_blueprint(blueprint)[0]

    def add(cls, name):
        handle, reason = subsystem.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=cls, blueprint_context=blueprint))
        require(library.is_handle_valid(handle), "구성 요소를 추가하지 못했습니다. " + str(reason))
        subsystem.rename_subobject(handle, unreal.Text(name))
        return library.get_object(library.get_data(handle))

    for name, mesh, material, height, scale in (("Beam", "Cone", beam, 190.0, (1.7, 1.7, 3.8)), ("Confetti", "Cylinder", confetti, 130.0, (1.5, 1.5, 2.6))):
        part = add(unreal.StaticMeshComponent, name)
        part.set_editor_property("static_mesh", unreal.load_asset("/Engine/BasicShapes/" + mesh))
        part.set_editor_property("override_materials", [material])
        part.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, height))
        part.set_editor_property("relative_scale3d", unreal.Vector(*scale))
        part.set_editor_property("cast_shadow", False)
        part.set_collision_profile_name("NoCollision")
    lamp = add(unreal.SpotLightComponent, "Lamp")
    lamp.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 380.0))
    lamp.set_editor_property("relative_rotation", unreal.Rotator(roll=0.0, pitch=-90.0, yaw=0.0))
    lamp.set_editor_property("intensity", 6000.0)
    lamp.set_editor_property("light_color", unreal.Color(r=255, g=226, b=170, a=255))
    lamp.set_editor_property("attenuation_radius", 600.0)
    lamp.set_editor_property("outer_cone_angle", 18.0)
    lamp.set_editor_property("cast_shadows", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    require(ASSETS.save_loaded_asset(blueprint, only_if_is_dirty=False), "축제 조명 Blueprint를 저장하지 못했습니다.")


skill("DA_TownFist", "TownFist", "주먹 연타", "두 주먹을 이어서 내지릅니다. 한 대마다 맨손 피해의 60%를 줍니다.", "Skill.Town.Fist", (0.0, 0.3))
skill("DA_TownClaw", "TownClaw", "발톱", "늑대인간으로 변신한 동안 발톱으로 할큅니다. 장비의 일반 피해와 마법 피해 중 큰 값을 씁니다.", "Skill.Town.Claw", ())
icons()
stealth()
cocoon()
constraints()
unreal.log("[TownClassAssets] 완료")
