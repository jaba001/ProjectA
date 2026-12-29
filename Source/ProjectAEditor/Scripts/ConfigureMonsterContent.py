import csv
import json
import math
import re
import sys
from pathlib import Path

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from RetargetContentLibrary import pelvis_motion_span, retarget, verify_retarget_motion
from WarriorContentPaths import mirrored_path


ROOT = "/Game/User_JeHoon"
DIRECTORY = Path(unreal.Paths.project_dir()).resolve() / "Saved/Automation/Monsters"
SPEC = json.loads(Path(__file__).with_name("MonsterContentSpecs.json").read_text(encoding="utf-8-sig"))
ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
HELPER = unreal.MonsterAssetLibrary
ARGS = [token.strip('"') for token in unreal.SystemLibrary.get_command_line().split()]
VERIFY = "-MonsterVerifyOnly" in ARGS
OVERWRITE = not VERIFY and "-MonsterOverwrite" in ARGS
UPDATE_CATALOG = "-MonsterUpdateCatalog" in ARGS
EXTRA_ONLY = "-MonsterExtraOnly" in ARGS
OWNER_KEY = "ProjectA.MonsterContent"
OWNER = "MonsterContent.v1"
BASE_SKILL = ROOT + "/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack"
ENCOUNTER = ROOT + "/Blueprint/DataAsset/Encounters/DA_DefaultEncounter"
REVIEW_SKILLS = Path(unreal.Paths.project_dir()).resolve() / "DataCatalogs/MONSTER_REVIEW_SKILLS.csv"
LEGACY_ENEMY = ROOT + "/Blueprint/Unit/BP_EnemyUnit"
REPORT = {"mode": "reload" if VERIFY else "author", "gameplay_test": "not run", "sources": SPEC["sources"], "units": [], "retargeted": []}


def require(value, reason):
    if not value:
        raise RuntimeError(reason)
    return value


def load(path):
    return require(unreal.load_asset(path), "Missing asset: " + path)


def selected_ids():
    ids = [spec["id"] for spec in SPEC["units"]]
    require(len(ids) == len(set(ids)), "Duplicate monster ID in spec")
    selections = [arg for arg in ARGS if arg.partition("=")[0] == "-MonsterOnly"]
    if not selections:
        return None
    require(len(selections) == 1, "Use one -MonsterOnly=ID,ID argument")
    selected = set(selections[0].partition("=")[2].strip('"').split(","))
    require("" not in selected and selected.issubset(ids), "Unknown or empty -MonsterOnly ID: " + selections[0])
    return selected


def require_clean(path):
    require(not any(package.get_name() == path for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()), "Unsaved asset: " + path)


def save(asset):
    require(asset.get_path_name().startswith(ROOT + "/"), "Refusing external source save")
    require(not VERIFY, "Verification must not save")
    require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), "Save failed: " + asset.get_path_name())


def obtain(path, cls, factory):
    require(path.startswith(ROOT + "/"), "Destination must be project-owned")
    if ASSETS.does_asset_exist(path):
        asset = load(path)
        require(isinstance(asset, cls) and ASSETS.get_metadata_tag(asset, OWNER_KEY) == OWNER, "Unowned destination: " + path)
        if OVERWRITE:
            require_clean(path)
        return asset, OVERWRITE
    require(not VERIFY, "Missing generated asset: " + path)
    directory, name = path.rsplit("/", 1)
    factory.set_editor_property("edit_after_new", False)
    asset = require(TOOLS.create_asset(name, directory, cls, factory), "Factory failed: " + path)
    ASSETS.set_metadata_tag(asset, OWNER_KEY, OWNER)
    return asset, True


def near(actual, expected):
    return math.isclose(float(actual), float(expected), abs_tol=0.001)


def normalized(value):
    if isinstance(value, unreal.Object):
        return value.get_path_name()
    if isinstance(value, unreal.StructBase):
        # A serialized identity quaternion can change the sign of zero. 단위 회전 저장 시 0의 부호가 바뀔 수 있습니다.
        return re.sub(r"(?<==)-0\.000000(?=[,)])", "0.000000", value.export_text())
    return value


def check_sequence(sequence, skeleton):
    require(sequence.get_editor_property("skeleton") == skeleton, "Animation skeleton mismatch: " + sequence.get_path_name())
    require(sequence.get_play_length() > 0.0, "Empty animation")
    # Source notifies must never introduce a second damage path through an imported Blueprint.
    # 원본 Notify가 외부 Blueprint를 통해 별도 피해 경로를 만들지 않도록 확인합니다.
    events = list(unreal.AnimationLibrary.get_animation_notify_events(sequence))
    require(not events, "Inspect source notifies before use: " + sequence.get_path_name())


def attack_for(spec, mesh):
    source = load(spec["attack"])
    if not spec["retarget"]:
        return source
    suffix = "_Monster" + spec["id"]
    rigs = spec["output"].rsplit("/", 1)[0] + "/Rigs"
    source_mesh = load("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    destination = mirrored_path(source.get_path_name(), suffix)
    if not VERIFY and not ASSETS.does_asset_exist(destination):
        require(OVERWRITE or not ASSETS.does_asset_exist(rigs + "/RTG" + suffix), "Existing retargeter requires -MonsterOverwrite: " + suffix)
        require_clean(rigs + "/RTG" + suffix)
        retarget(source_mesh, mesh, rigs, suffix, [source], report=REPORT, force_rebuild=False, anim_blueprint_sources=[], mirror_path=mirrored_path,
                 output_path=lambda name, selected_suffix, inputs: destination, save_asset=save)
    target = load(destination)
    if ASSETS.does_asset_exist(rigs + "/RTG" + suffix):
        verify_retarget_motion(source_mesh, mesh, rigs, suffix, [source], report=REPORT, anim_blueprint_sources=[], mirror_path=mirrored_path)
    else:
        # A shipped sequence can outlive its authoring rig. Check the baked motion without regenerating intermediates.
        # 제작용 리그가 정리된 경우 중간 에셋을 재생성하지 않고 구운 동작을 검증합니다.
        for flag in ("enable_root_motion", "force_root_lock", "root_motion_root_lock"):
            require(target.get_editor_property(flag) == source.get_editor_property(flag), "Retargeted root motion policy changed: " + destination)
        require(near(target.get_play_length(), source.get_play_length()), "Retargeted animation length changed: " + destination)
        source_span = pelvis_motion_span(source, source_mesh)
        target_span = pelvis_motion_span(target, mesh)
        require(target_span <= source_span * 2.0 + 20.0, "Excessive retargeted pelvis travel: " + destination)
        REPORT.setdefault("retarget_motion", []).append({"asset": target.get_path_name(), "source_pelvis_span_cm": source_span, "target_pelvis_span_cm": target_span})
    return target


def in_place(spec, source):
    bone = spec.get("in_place", {}).get(source.get_name())
    if not bone:
        return source
    path = mirrored_path(source.get_path_name(), "_MonsterInPlace")
    create = not ASSETS.does_asset_exist(path)
    if create:
        require(not VERIFY, "제자리 동작이 없습니다. " + path)
        directory, name = path.rsplit("/", 1)
        target = require(TOOLS.duplicate_asset(name, directory, source), "제자리 동작 생성 실패 " + path)
        ASSETS.set_metadata_tag(target, OWNER_KEY, OWNER)
    else:
        target = load(path)
        require(ASSETS.get_metadata_tag(target, OWNER_KEY) == OWNER, "외부 동작을 보존합니다. " + path)
    # Remove forward travel but preserve lateral hip sway and vertical motion.
    # 전진 이동을 제거하되 골반의 좌우 흔들림과 상하 움직임을 보존합니다.
    require(HELPER.bake_monster_in_place(source, target, bone, bone.lower() in ("pelvis", "hips"), create), "제자리 보정 검증 실패 " + path)
    if create:
        save(target)
    return target


def physics_for(spec, mesh):
    if not spec.get("generate_physics"):
        return None
    path = mirrored_path(mesh.get_path_name(), "_MonsterPhysics")
    if ASSETS.does_asset_exist(path):
        physics = load(path)
        require(ASSETS.get_metadata_tag(physics, OWNER_KEY) == OWNER, "수동 제작 물리 에셋을 보존합니다. " + path)
        return physics
    require(not VERIFY, "전투용 물리 에셋이 없습니다. " + path)
    # Generate only the missing ragdoll on the unit component. The pack mesh remains untouched.
    # 원본 팩 메시는 그대로 두고 유닛 컴포넌트에 필요한 래그돌만 생성합니다.
    unreal.load_module("PhysicsAssetEditor")
    editor = unreal.get_editor_subsystem(unreal.PhysicsAssetEditorSubsystem)
    physics = require(editor.create_physics_asset(path, mesh), "물리 에셋 생성 실패 " + path)
    options = unreal.PhysicsAssetCreateBodyOptions()
    options.set_editor_property("min_bone_size", spec.get("min_bone_size", 8.0))
    require(editor.create_all_bodies(physics, mesh, options), "물리 바디 생성 실패 " + path)
    for bone in spec.get("hidden_bones", []):
        # Remove collision from the unused branch. 사용하지 않는 본과 하위 본의 충돌도 제외합니다.
        for index in sorted(editor.get_body_indices_below(physics, mesh, bone, True), reverse=True):
            require(editor.delete_body(physics, index), "숨김 본 물리 바디 제거 실패 " + path)
    if "physics_link" in spec:
        # Join independent skeleton branches at their idle offset. 독립된 두 골격을 대기 자세의 간격으로 연결합니다.
        child, parent = spec["physics_link"]
        sequence = load(spec["locomotion"][0])
        poses = unreal.AnimPoseExtensions
        pose = poses.get_anim_pose_at_time(sequence, 0.3, unreal.AnimPoseEvaluationOptions())
        child_pose = poses.get_bone_pose(pose, child, unreal.AnimPoseSpaces.WORLD)
        parent_pose = poses.get_bone_pose(pose, parent, unreal.AnimPoseSpaces.WORLD)
        index = editor.create_constraint(physics, child, parent)
        require(index >= 0, "물리 골격 연결 실패 " + path)
        editor.set_constraint_ref_frame(physics, index, unreal.ConstraintFrame.FRAME1, unreal.Transform())
        editor.set_constraint_ref_frame(physics, index, unreal.ConstraintFrame.FRAME2, unreal.MathLibrary.make_relative_transform(child_pose, parent_pose))
    require(unreal.WarriorAssetLibrary.validate_character_physics(mesh, physics), "래그돌 연결 오류 " + path)
    ASSETS.set_metadata_tag(physics, OWNER_KEY, OWNER)
    save(physics)
    return physics


def sync_motion(spec, montage, source, writable):
    speed = spec["motion_speed"]
    split = spec.get("motion_split", 0.0)
    end_speed = spec.get("motion_end_speed", speed)
    release = spec["windup"] if spec.get("projectile_socket") or spec.get("cast_origin") else 0.0
    require(HELPER.ensure_monster_motion(montage, source, speed, split, end_speed, release, writable), "몬스터 동작과 발동 시점 불일치 " + montage.get_name())
    require(spec["windup"] < montage.get_play_length(), "공격 시점이 몽타주를 벗어납니다. " + montage.get_name())


def apply_profile(spec, profile):
    if spec.get("strike_delay"):
        profile.set_editor_property("melee_strikes", [unreal.CombatMeleeStrike(delay_seconds=delay) for delay in (0.0, spec["strike_delay"])])
    if spec.get("cast_origin"):
        profile.set_editor_property("cast_origin_socket", spec["cast_origin"])
        profile.set_editor_property("cast_origin_offset", unreal.Vector(*spec.get("cast_offset", [0, 0, 0])))
    if spec.get("aim_at_head"):
        profile.set_editor_property("aim_at_head", True)
    if spec.get("flight_scale"):
        factor = spec["flight_scale"]
        profile.set_editor_property("projectile_speed", profile.get_editor_property("projectile_speed") * factor)
        profile.set_editor_property("projectile_lifetime", profile.get_editor_property("projectile_lifetime") / factor)
    if spec.get("projectile_mesh"):
        profile.set_editor_property("projectile_mesh", load(spec["projectile_mesh"]))
        size = spec["mesh_scale"]
        transform = unreal.Transform(rotation=unreal.Rotator(yaw=90), scale=unreal.Vector(size, size, size))
        profile.set_editor_property("projectile_mesh_transform", transform)
    for field in ("vfx", "impact_vfx"):
        if field not in spec:
            continue
        visual = unreal.CombatSkillVfx()
        if spec[field]:
            visual.set_editor_property("cascade", load(spec[field]))
            size = spec.get(field + "_scale", 1.0)
            offset = unreal.Vector(*spec.get(field + "_offset", [0, 0, 0]))
            visual.set_editor_property("relative_transform", unreal.Transform(location=offset, scale=unreal.Vector(size, size, size)))
        profile.set_editor_property(field, visual)
    if spec.get("radius"):
        # A roar or shockwave surrounds the caster instead of extending forward.
        # 포효와 충격파는 전방이 아니라 시전자 주위를 감쌉니다.
        radius = spec["radius"]
        profile.set_editor_property("effect_offset", unreal.Vector())
        profile.set_editor_property("effect_travel", unreal.Vector())
        profile.set_editor_property("effect_half_extent", unreal.Vector(radius, radius, 130))
        profile.set_editor_property("effect_sphere", True)


def animations_for(spec, mesh):
    skeleton = mesh.get_editor_property("skeleton")
    if spec.get("share_animation"):
        # Shared animation assets are read-only dependencies, even when the owner is outside the selection.
        # 공유 애니메이션은 소유 종의 선택 여부와 무관하게 읽기 전용으로 참조합니다.
        owner = next((item for item in SPEC["units"] if item["id"] == spec["share_animation"]), None)
        require(owner and not owner.get("share_animation"), "Invalid animation owner: " + spec["share_animation"])
        directory = owner["animation_output"]
        graph = owner.get("share_locomotion", owner["id"])
        blueprint = load(directory + "/ABP_Monster_" + graph)
        blend = load(directory + "/BS_Monster_" + graph)
        montage = load(directory + "/AM_Monster_" + owner["id"])
        require(HELPER.validate_locomotion_anim_blueprint(blueprint, blend, "DefaultSlot"), "Invalid shared animation graph: " + spec["id"])
        require(blend.get_editor_property("skeleton") == skeleton and montage.get_editor_property("skeleton") == skeleton, "Shared skeleton mismatch: " + spec["id"])
        require(spec["windup"] < montage.get_play_length(), "Attack release exceeds shared montage: " + spec["id"])
        return blueprint, montage
    idle, walk, run = [in_place(spec, load(path)) for path in spec["locomotion"]]
    attack = in_place(spec, attack_for(spec, mesh))
    for sequence in [idle, walk, run, attack]:
        check_sequence(sequence, skeleton)
    # Armed variants share a locomotion graph even when their attack montages differ.
    # 무장한 변형은 공격 몽타주가 달라도 이동 그래프를 공유합니다.
    if spec.get("share_locomotion"):
        owner = next(item for item in SPEC["units"] if item["id"] == spec["share_locomotion"])
        require(owner["locomotion"] == spec["locomotion"], "Mismatched locomotion: " + spec["id"])
        directory = owner["animation_output"]
        blueprint = load(directory + "/ABP_Monster_" + owner["id"])
        blend = load(directory + "/BS_Monster_" + owner["id"])
        write_blueprint = write_blend = False
        require(HELPER.validate_monster_blend_space(blend, idle, walk, run, 250.0, 700.0), "Invalid shared blend")
        require(HELPER.validate_locomotion_anim_blueprint(blueprint, blend, "DefaultSlot"), "Invalid shared graph")
    else:
        factory = unreal.BlendSpaceFactory1D()
        factory.set_editor_property("target_skeleton", skeleton)
        factory.set_editor_property("preview_skeletal_mesh", mesh)
        blend, write_blend = obtain(spec["animation_output"] + "/BS_Monster_" + spec["id"], unreal.BlendSpace1D, factory)
        operation = HELPER.configure_monster_blend_space if write_blend else HELPER.validate_monster_blend_space
        if write_blend and spec.get("replace_locomotion"):
            require(operation(blend, idle, walk, run, 250.0, 700.0, OVERWRITE), "이동 동작 변경 실패 " + spec["id"])
        else:
            require(operation(blend, idle, walk, run, 250.0, 700.0), "Invalid locomotion blend: " + spec["id"])
        factory = unreal.AnimBlueprintFactory()
        factory.set_editor_property("parent_class", unreal.MonsterAnimInstance)
        factory.set_editor_property("target_skeleton", skeleton)
        factory.set_editor_property("preview_skeletal_mesh", mesh)
        blueprint, write_blueprint = obtain(spec["animation_output"] + "/ABP_Monster_" + spec["id"], unreal.AnimBlueprint, factory)
        operation = HELPER.configure_locomotion_anim_blueprint if write_blueprint else HELPER.validate_locomotion_anim_blueprint
        require(operation(blueprint, blend, "DefaultSlot"), "Invalid animation graph: " + spec["id"])
    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("target_skeleton", skeleton)
    factory.set_editor_property("source_animation", attack)
    montage, write_montage = obtain(spec["animation_output"] + "/AM_Monster_" + spec["id"], unreal.AnimMontage, factory)
    if "motion_speed" in spec:
        sync_motion(spec, montage, attack, write_montage)
    else:
        require(list(unreal.WarriorAssetLibrary.get_montage_animations(montage)) == [attack], "Attack montage source changed")
    if "blend_out" in spec:
        # Let a short attack reach the hit pose before easing back to locomotion.
        # 짧은 공격이 타격 자세에 도달한 다음 이동 자세로 돌아가게 합니다.
        blend_out = montage.get_editor_property("blend_out")
        if write_montage:
            blend_out.set_editor_property("blend_time", spec["blend_out"])
            montage.set_editor_property("blend_out", blend_out)
        require(near(montage.get_editor_property("blend_out").get_editor_property("blend_time"), spec["blend_out"]), "Attack blend changed: " + spec["id"])
    if "motion_speed" not in spec:
        if spec.get("projectile_socket"):
            require(unreal.WarriorAssetLibrary.ensure_spell_release_section(montage, attack, spec["windup"], write_montage), "Invalid release marker: " + spec["id"])
        else:
            require(HELPER.validate_monster_montage(montage, attack), "Attack montage must use one non-looping DefaultSlot segment")
        require(near(montage.get_play_length(), attack.get_play_length()), "Attack montage length changed")
    require(spec["windup"] < montage.get_play_length(), "Attack release exceeds montage")
    for asset, writable in ((blend, write_blend), (blueprint, write_blueprint), (montage, write_montage)):
        if writable:
            save(asset)
    return blueprint, montage


def skill_for(spec, montage, base, magic=False, key=None):
    # Resolve the template before overriding presentation so its GAS tags and projectile behaviour stay intact.
    # 원본의 GAS 태그와 투사체 동작이 유지되도록 템플릿을 해석한 다음 연출을 지정합니다.
    if spec.get("skill_template"):
        base = load(spec["skill_template"])
    reference = HELPER.get_resolved_monster_skill(base)
    if magic or spec.get("extra_effect_tags"):
        # Retain shape and element tags but let monster spells scale only with Intelligence.
        # 범위와 속성 태그는 보존하되 몬스터 주문에는 지능 보정만 적용합니다.
        tag_pattern = r'TagName="?([A-Za-z0-9_.]+)"?'
        original = re.findall(tag_pattern, reference.get_editor_property("effect_tags").export_text())
        names = list(dict.fromkeys(original + spec.get("extra_effect_tags", [])))
        if magic:
            names = [tag for tag in names if not tag.startswith("Skill.Attack.")] + ["Skill.Attack.Magic"]
        tags = unreal.GameplayTagContainer()
        require(tags.import_text("(GameplayTags=(" + ",".join('(TagName="' + name + '")' for name in names) + "))"), "Effect tag import failed")
        require(sorted(re.findall(tag_pattern, tags.export_text())) == sorted(names), "Unregistered monster effect tag: " + spec["id"])
        reference.set_editor_property("effect_tags", tags)
    if magic:
        require(spec["mp_cost"] > 0, "주문 MP 소모량이 없습니다. " + spec["id"])
        reference.set_editor_property("mp_cost", spec["mp_cost"])
    apply_profile(spec, reference)
    power = spec.get("power", reference.get_editor_property("power"))
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.SkillDefinitionDataAsset)
    path = extra_path(spec["id"], key) if key else ROOT + "/Blueprint/DataAsset/Skills/Monsters/" + ("DA_MonsterMagic_" if magic else "DA_Monster_") + spec["id"]
    asset, writable = obtain(path, unreal.SkillDefinitionDataAsset, factory)
    skill_id = "Monster_" + spec["id"] + (key or ("Magic" if magic else "Attack"))
    if writable:
        profile = reference.copy()
        profile.set_editor_property("cast_montage", montage)
        profile.set_editor_property("windup_seconds", spec["windup"])
        profile.set_editor_property("power", power)
        profile.set_editor_property("mp_cost", reference.get_editor_property("mp_cost"))
        asset.set_editor_property("skill_id", skill_id)
        asset.set_editor_property("skill_name", spec.get("skill_name", spec["name"] + " 공격"))
        asset.set_editor_property("skill_description", spec.get("skill_description", "기본 근접 공격"))
        asset.set_editor_property("skill_icon", base.get_editor_property("skill_icon"))
        asset.set_editor_property("ability_class", base.get_editor_property("ability_class"))
        asset.set_editor_property("move_to_target", profile.get_editor_property("approach") == unreal.CombatRoundApproach.UNIT)
        asset.set_editor_property("use_round_definition", True)
        asset.set_editor_property("round_definition", profile)
        save(asset)
    require(str(asset.get_editor_property("skill_id")) == skill_id, "몬스터 스킬 ID 불일치 " + skill_id)
    require(HELPER.validate_monster_skill(asset), "Invalid GAS skill contract")
    for field in ("skill_name", "skill_description"):
        if field in spec:
            require(str(asset.get_editor_property(field)) == spec[field], "Monster skill text mismatch: " + field)
    profile = HELPER.get_resolved_monster_skill(asset)
    require(near(profile.get_editor_property("power"), power), "Attack power mismatch")
    for field in ["required_equipment", "target_only", "homing", "projectile_speed", "projectile_radius", "projectile_lifetime", "mp_cost", "ammo_cost", "cooldown_seconds",
                  "effect_class", "effect_tags", "source_tag_query", "target_tag_query", "source_required_tags", "source_blocked_tags", "target_required_tags", "target_blocked_tags",
                  "hit_range", "melee_radius", "target_rule", "kind", "approach", "melee_area", "move_speed", "use_weapon_trace", "use_melee_area_collision", "use_effect_collision",
                  "effect_half_extent", "effect_offset", "effect_travel", "effect_hit_delay_seconds", "effect_duration", "effect_sphere",
                  "target_loss", "vfx", "impact_vfx", "cast_origin_socket", "cast_origin_offset", "aim_at_head", "projectile_mesh", "projectile_mesh_transform", "melee_strikes"]:
        require(normalized(profile.get_editor_property(field)) == normalized(reference.get_editor_property(field)), "Basic attack contract changed: " + field)
    require(asset.get_editor_property("ability_class") == base.get_editor_property("ability_class") and asset.get_editor_property("use_round_definition"), "GAS ability contract source changed")
    require(profile.get_editor_property("cast_montage") == montage and near(profile.get_editor_property("windup_seconds"), spec["windup"]), "Attack presentation mismatch")
    return asset


def extra_path(owner, key):
    return ROOT + "/Blueprint/DataAsset/Skills/Monsters/DA_MonsterSkill_" + owner + "_" + key


def magic_for(spec, mesh, primary, extra=None):
    key = extra["key"] if extra else None
    magic = dict(extra or spec["magic"], id=spec["id"], name=spec["name"])
    require(magic.get("skill_template"), "주문 템플릿이 없습니다. " + spec["id"])
    if magic.get("retarget_from"):
        from BakeMonsterMagicMotion import bake
        bake(spec, VERIFY)
    if "sequence" in magic:
        # A separate cast must retain the same skeleton and stay in place. 별도 시전 모션도 본체의 골격을 사용하고 제자리에서 재생합니다.
        source = in_place(magic, load(magic["sequence"]))
        skeleton = mesh.get_editor_property("skeleton")
        check_sequence(source, skeleton)
        require(source not in unreal.WarriorAssetLibrary.get_montage_animations(primary), "기본 공격 동작 중복 " + spec["id"])
        factory = unreal.AnimMontageFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        factory.set_editor_property("source_animation", source)
        name = "/AM_MonsterSkill_" + spec["id"] + "_" + key if key else "/AM_MonsterMagic_" + spec["id"]
        montage, writable = obtain(spec["animation_output"] + name, unreal.AnimMontage, factory)
        if "motion_speed" in magic:
            sync_motion(magic, montage, source, writable)
        else:
            require(list(unreal.WarriorAssetLibrary.get_montage_animations(montage)) == [source], "시전 원본 불일치 " + spec["id"])
        # Give extended casting poses time to return to idle without changing the release or the montage duration.
        # 팔을 크게 뻗는 시전 자세는 발동 시점과 몽타주 길이를 유지하면서 대기 자세로 부드럽게 복귀합니다.
        blend_out = magic.get("blend_out", 0.1)
        require(0 < blend_out < montage.get_play_length() - magic["windup"], "잘못된 시전 복귀 시간 " + spec["id"])
        if writable:
            blend = montage.get_editor_property("blend_out")
            blend.set_editor_property("blend_time", blend_out)
            montage.set_editor_property("blend_out", blend)
        require(near(montage.get_editor_property("blend_out").get_editor_property("blend_time"), blend_out), "시전 복귀 시간 불일치 " + spec["id"])
        if "motion_speed" not in magic:
            require(HELPER.validate_monster_montage(montage, source), "잘못된 전용 시전 몽타주 " + spec["id"])
        if writable:
            save(montage)
    else:
        raise RuntimeError("전용 주문 동작이 없습니다. " + spec["id"])
    require(montage != primary, "기본 공격과 동일한 시전 동작 " + spec["id"])
    require(0.0 < magic["windup"] < montage.get_play_length(), "시전 선딜을 확인하세요 " + spec["id"])
    return skill_for(magic, montage, None, magic=True, key=key)


def extras_for(spec, mesh):
    # Original pack skills beyond the battle pair. Only the review level lists them, so the unit Blueprint stays as it is.
    # 전투에 쓰는 두 스킬 외의 원본 팩 스킬입니다. 검수 레벨에서만 보여 주므로 유닛 Blueprint는 바꾸지 않습니다.
    extras = spec.get("extra_skills", [])
    if not extras:
        return
    keys = [extra["key"] for extra in extras]
    require(len(keys) == len(set(keys)) and not {"Attack", "Magic"} & set(keys), "추가 스킬 키 중복 " + spec["id"])
    require(not spec.get("share_animation"), "추가 스킬은 동작 소유자에 적습니다. " + spec["id"])
    primary = load(spec["animation_output"] + "/AM_Monster_" + spec["id"])
    component = unreal.get_default_object(load(spec["output"] + "/BP_Monster_" + spec["id"]).generated_class()).get_editor_property("mesh")
    for extra in extras:
        if extra.get("cast_origin"):
            require(component.does_socket_exist(extra["cast_origin"]), "스킬 발사 본 누락 " + spec["id"] + " " + extra["key"])
        skill = magic_for(spec, mesh, primary, extra)
        REPORT.setdefault("extra_skills", []).append(skill.get_path_name())


def sync_review_skills():
    # Skin variants reuse the owner's skeleton, so they list the same skill assets.
    # 스킨 변형은 본체와 골격이 같으므로 같은 스킬 에셋을 사용합니다.
    rows = [["몬스터 ID", "스킬"]]
    for spec in SPEC["units"]:
        ids = [spec["id"]] + [unit["id"] for unit in SPEC["units"] if unit.get("share_animation") == spec["id"]]
        for extra in spec.get("extra_skills", []):
            path = extra_path(spec["id"], extra["key"])
            rows.append(["|".join(ids), path + "." + path.rsplit("/", 1)[1]])
    if not VERIFY:
        with REVIEW_SKILLS.open("w", encoding="utf-8-sig", newline="") as stream:
            csv.writer(stream, quoting=csv.QUOTE_ALL, lineterminator="\n").writerows(rows)
    with REVIEW_SKILLS.open(encoding="utf-8-sig", newline="") as stream:
        require(list(csv.reader(stream)) == rows, "검수 스킬 표가 명세와 다릅니다.")


def unit_for(spec, mesh, animation, skill, physics):
    skills = [skill]
    magic = spec.get("magic", {})
    if spec.get("share_magic"):
        # AI pairs both slots by monster ID. Share the source and montage, retaining each skin's own skill ID.
        # AI는 몬스터 ID로 두 슬롯을 짝지으므로 원본 명세와 몽타주만 공유하고 스킨별 스킬 ID는 유지합니다.
        key = spec["share_magic"]
        require(key == spec.get("share_animation") and not magic, "공유 특수기와 동작 소유자가 다릅니다. " + spec["id"])
        owner = next((unit for unit in SPEC["units"] if unit["id"] == key), None)
        require(owner and owner.get("magic"), "공유할 특수기가 없습니다. " + key)
        magic = owner["magic"]
        shared = load(ROOT + "/Blueprint/DataAsset/Skills/Monsters/DA_MonsterMagic_" + key)
        montage = HELPER.get_resolved_monster_skill(shared).get_editor_property("cast_montage")
        require(HELPER.validate_monster_skill(shared) and montage.get_editor_property("skeleton") == mesh.get_editor_property("skeleton"), "공유 특수기 검증 실패 " + spec["id"])
        skills.append(skill_for(dict(magic, id=spec["id"], name=spec["name"]), montage, None, magic=True))
    elif magic:
        skills.append(magic_for(spec, mesh, HELPER.get_resolved_monster_skill(skill).get_editor_property("cast_montage")))
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.EnemyUnit)
    blueprint, writable = obtain(spec["output"] + "/BP_Monster_" + spec["id"], unreal.Blueprint, factory)
    defaults = unreal.get_default_object(blueprint.generated_class())
    component = defaults.get_editor_property("mesh")
    capsule = defaults.get_editor_property("capsule_component")
    bounds = mesh.get_bounds()
    scale = spec.get("scale", spec.get("height_cm", 180.0) / (bounds.box_extent.z * 2.0))
    # Giant source meshes can exceed forty metres before normalization.
    # 키가 40미터를 넘는 원본 거수도 전투 크기에 맞춰 축소합니다.
    require(0.01 <= scale <= 2.0, "Invalid monster scale")
    hover = spec.get("hover_cm", 0.0)
    require(math.isfinite(hover) and hover >= 0.0, "Invalid hover height: " + spec["id"])
    # Some reference poses extend below the floor even though the walking animation uses the origin.
    # 기준 자세가 지면 아래까지 내려가는 메시에는 보행 동작의 원점을 사용합니다.
    bottom = 0.0 if spec.get("ground_at_origin") else bounds.origin.z - bounds.box_extent.z
    ground = -spec["capsule_half_height"] - bottom * scale + hover
    material = load(spec["material"]) if spec["material"] else None
    yaw = spec.get("yaw", -90.0)
    launch = spec.get("projectile_socket") or magic.get("projectile_socket")
    launch_offset = unreal.Vector(*spec.get("projectile_offset", [0, 0, 0]))
    parts = [(path, "None", unreal.Transform(), None, False, False) for path in spec.get("parts", [])]
    for part in spec.get("attachments", []):
        part_scale = part.get("scale", 1.0)
        rotation = unreal.Rotator(*part.get("rotation", [0, 0, 0]))
        offset = unreal.Transform(location=unreal.Vector(*part.get("location", [0, 0, 0])), rotation=rotation, scale=unreal.Vector(part_scale, part_scale, part_scale))
        sequence = part.get("cast") or part.get("loop")
        motion = load(sequence) if sequence else None
        if motion:
            check_sequence(motion, load(part["mesh"]).get_editor_property("skeleton"))
        parts.append((part["mesh"], part["socket"], offset, motion, "cast" in part, part.get("ammo", False)))
    if writable:
        component.set_editor_property("skeletal_mesh_asset", mesh)
        component.set_editor_property("physics_asset_override", physics)
        component.set_editor_property("anim_class", animation.generated_class())
        component.set_editor_property("animation_mode", unreal.AnimationMode.ANIMATION_BLUEPRINT)
        component.set_editor_property("relative_location", unreal.Vector(0, 0, ground))
        component.set_editor_property("relative_rotation", unreal.Rotator(pitch=0.0, yaw=yaw, roll=0.0))
        component.set_editor_property("relative_scale3d", unreal.Vector(scale, scale, scale))
        component.set_editor_property("can_ever_affect_navigation", False)
        component.set_editor_property("enable_update_rate_optimizations", True)
        component.set_editor_property("visibility_based_anim_tick_option", unreal.VisibilityBasedAnimTickOption.ONLY_TICK_MONTAGES_WHEN_NOT_RENDERED)
        component.set_editor_property("override_materials", [material] if material else [])
        for slot, path in spec.get("slot_materials", {}).items():
            component.set_material(int(slot), load(path))
        capsule.set_capsule_size(spec["capsule_radius"], spec["capsule_half_height"])
        defaults.set_editor_property("projectile_visual_socket", launch or "None")
        defaults.set_editor_property("projectile_visual_socket_offset", launch_offset)
        if "hidden_bones" in spec:
            # Hide unused weapon extensions while preserving the normal attack. 기본 공격은 유지하고 사용하지 않는 연장 무기만 숨깁니다.
            defaults.get_editor_property("character_appearance").set_editor_property("hidden_mesh_bones", spec["hidden_bones"])
        defaults.set_editor_property("runtime_character_name", spec["name"])
        defaults.set_editor_property("equipped_skill_data_assets", skills)
        defaults.set_editor_property("default_attack_ability_class", None)
        defaults.set_editor_property("round_montage_overrides", {})
        defaults.set_editor_property("weapon_presentation_skills", [])
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        for index, (part, socket, offset, motion, cast, ammo) in enumerate(parts):
            require(HELPER.ensure_monster_part(blueprint, load(part), "MonsterPart" + str(index), socket, offset, True, motion, cast, ammo), "Cannot attach monster part: " + part)
        if parts:
            unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        save(blueprint)
    for index, (part, socket, offset, motion, cast, ammo) in enumerate(parts):
        require(HELPER.ensure_monster_part(blueprint, load(part), "MonsterPart" + str(index), socket, offset, False, motion, cast, ammo), "Monster part mismatch: " + part)
    defaults = unreal.get_default_object(blueprint.generated_class())
    component = defaults.get_editor_property("mesh")
    capsule = defaults.get_editor_property("capsule_component")
    for slot, path in spec.get("slot_materials", {}).items():
        require(component.get_material(int(slot)) == load(path), "몬스터 재질 불일치 " + spec["id"])
    for definition in (spec, magic):
        if definition.get("cast_origin"):
            require(component.does_socket_exist(definition["cast_origin"]), "스킬 발사 본 누락 " + spec["id"])
    if launch:
        require(str(defaults.get_editor_property("projectile_visual_socket")) == launch and component.does_socket_exist(launch), "Missing projectile socket: " + spec["id"])
        stored = defaults.get_editor_property("projectile_visual_socket_offset")
        require(all(near(getattr(stored, axis), getattr(launch_offset, axis)) for axis in ("x", "y", "z")), "Projectile offset mismatch: " + spec["id"])
    if "hidden_bones" in spec:
        hidden = defaults.get_editor_property("character_appearance").get_editor_property("hidden_mesh_bones")
        require(list(map(str, hidden)) == spec["hidden_bones"] and all(component.get_bone_index(bone) >= 0 for bone in hidden), "숨김 본 불일치 " + spec["id"])
    require(isinstance(defaults, unreal.EnemyUnit), "Monster must remain an EnemyUnit")
    require(component.get_editor_property("skeletal_mesh_asset") == mesh, "Original mesh reference changed")
    require(component.get_editor_property("anim_class") == animation.generated_class(), "Monster animation class changed")
    require(list(defaults.get_editor_property("equipped_skill_data_assets")) == skills, "Monster skill connection changed")
    require(str(defaults.get_editor_property("runtime_character_name")) == spec["name"], "Monster name changed")
    require(near(capsule.get_unscaled_capsule_radius(), spec["capsule_radius"]) and near(capsule.get_unscaled_capsule_half_height(), spec["capsule_half_height"]), "Monster capsule changed")
    require(near(component.get_editor_property("relative_scale3d").x, scale) and near(component.get_editor_property("relative_location").z, ground), "Monster scale/ground placement changed")
    require(all(near(axis, scale) for axis in [component.get_editor_property("relative_scale3d").y, component.get_editor_property("relative_scale3d").z]), "Nonuniform monster scale")
    rotation = component.get_editor_property("relative_rotation")
    location = component.get_editor_property("relative_location")
    require(near(rotation.pitch, 0.0) and near(rotation.yaw, yaw) and near(rotation.roll, 0.0)
            and near(location.x, 0.0) and near(location.y, 0.0), "Monster mesh orientation changed: " + rotation.export_text() + " " + location.export_text())
    require(component.get_editor_property("animation_mode") == unreal.AnimationMode.ANIMATION_BLUEPRINT
            and not component.get_editor_property("can_ever_affect_navigation")
            and component.get_editor_property("enable_update_rate_optimizations"), "Monster component policy changed")
    require(near(defaults.get_editor_property("init_max_hp"), 150.0), "Existing enemy balance changed")
    require(not defaults.get_editor_property("character_appearance").get_editor_property("appearance_catalog"), "Unexpected player appearance catalog")
    require(component.get_editor_property("physics_asset_override") == physics, "물리 에셋 연결 오류 " + spec["id"])
    ragdoll = physics or mesh.get_editor_property("physics_asset")
    require(not material or component.get_material(0) == material, "Original material override changed")
    REPORT["units"].append({"id": spec["id"], "name": spec["name"], "blueprint": blueprint.get_path_name(), "mesh": mesh.get_path_name(),
                            "skeleton": mesh.get_editor_property("skeleton").get_path_name(), "physics": ragdoll.get_path_name(),
                            "animation": animation.get_path_name(), "skill": skill.get_path_name(), "skills": [item.get_path_name() for item in skills], "scale": scale, "mesh_ground_offset": ground, "hover_cm": hover,
                            "material": material.get_path_name() if material else None, "hp": defaults.get_editor_property("init_max_hp"), "source_copies": 0})


def configure_encounter():
    classes = {spec["id"]: load(spec["output"] + "/BP_Monster_" + spec["id"]).generated_class() for spec in SPEC["units"]}
    encounter = load(ENCOUNTER)
    legacy = load(LEGACY_ENEMY).generated_class()
    weights = Path(unreal.Paths.project_dir()) / "DataCatalogs/MONSTER_SPAWN_PROBABILITIES.csv"
    with weights.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    require({row["몬스터 ID"] for row in rows} == set(classes) | {"BP_EnemyUnit"}, "Monster catalog IDs differ")
    active = {row["몬스터 ID"] for row in rows if row["활성 여부"] == "1" and float(row["출현 가중치"]) > 0}
    catalog = [unit for key, unit in classes.items() if key in active] + [legacy]
    formation = [classes[key] for key in SPEC["default_formation"]]
    require(str(encounter.get_editor_property("opponent_snapshot_slot")) == "None", "Do not replace Snapshot encounters")
    require(len(formation) == 4 and list(encounter.get_editor_property("enemy_unit_classes")) == formation, "User-authored formation differs; preserving it")
    existing = list(encounter.get_editor_property("enemy_catalog_classes"))
    if (UPDATE_CATALOG and not VERIFY
            and existing != catalog):
        # Only authored entries may be retired. Keep custom classes, ordering and the starting formation intact.
        # 제작 명세에 있는 항목만 제외하며 사용자 클래스와 순서, 초기 편성을 보존합니다.
        authored = list(classes.values()) + [legacy]
        require(existing == [entry for entry in authored if entry in existing], "Catalog contains custom classes or ordering; preserving it")
        require_clean(ENCOUNTER)
        encounter.set_editor_property("enemy_catalog_classes", catalog)
        save(encounter)
    require(list(encounter.get_editor_property("enemy_catalog_classes")) == catalog, "Monster catalog mismatch")
    require(list(encounter.get_editor_property("enemy_unit_classes")) == formation, "Four-unit formation mismatch")
    REPORT["catalog_count"] = len(catalog)
    REPORT["formation"] = SPEC["default_formation"]


def main():
    selected = selected_ids()
    DIRECTORY.mkdir(parents=True, exist_ok=True)
    base = load(BASE_SKILL)
    require(HELPER.validate_monster_skill(base), "Basic source skill is invalid")
    units = [spec for spec in SPEC["units"] if selected is None or spec["id"] in selected]
    if EXTRA_ONLY:
        units = [spec for spec in units if spec.get("extra_skills")]
    for spec in sorted(units, key=lambda unit: 2 if unit.get("share_animation") else int(bool(unit.get("share_locomotion")))):
        unreal.log("MONSTER_AUTHORING " + spec["id"])
        mesh = load(spec["mesh"])
        if EXTRA_ONLY:
            extras_for(spec, mesh)
            continue
        physics = physics_for(spec, mesh)
        require(unreal.WarriorAssetLibrary.validate_character_physics(mesh, physics), "래그돌 검증 실패 " + spec["id"])
        animation, montage = animations_for(spec, mesh)
        skill = skill_for(spec, montage, base)
        unit_for(spec, mesh, animation, skill, physics)
        extras_for(spec, mesh)
    sync_review_skills()
    if (UPDATE_CATALOG
            or (VERIFY and selected is None)):
        configure_encounter()
    output = DIRECTORY / ("Reload.json" if VERIFY else "Configuration.json")
    output.write_text(json.dumps(REPORT, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    unreal.log("MONSTER_CONTENT_COMPLETE " + str(output))


if __name__ == "__main__":
    main()
