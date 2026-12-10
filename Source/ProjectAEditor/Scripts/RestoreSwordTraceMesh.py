# Restore the trace-only Sword component mesh.
# 궤적 판정 전용 Sword 컴포넌트 메시를 복구합니다.
#
# The Sword component is hidden whenever an equipment loadout draws the weapon (AUnitBase::RefreshSkillPresentation),
# but the server blade trace still reads its BladeBase/BladeTip sockets, so it must keep SM_Sword.
# 장비 외형이 무기를 그리면 Sword 컴포넌트는 숨겨지지만 서버 칼날 판정은 BladeBase/BladeTip 소켓을 읽으므로 SM_Sword를 유지해야 합니다.
import json
from pathlib import Path

import unreal

ROOT = "/Game/User_JeHoon"
SWORD_MESH = ROOT + "/Assets/Weapon_Pack/Mesh/Weapons/Weapons_Kit/SM_Sword"
UNITS = ["BP_PlayerUnit", "BP_WarriorUnit", "BP_MageUnit", "BP_ArcherUnit", "BP_RogueUnit", "BP_EnemyUnit", "BP_SnapshotOpponent"]
ASSETS = unreal.EditorAssetLibrary
REPORT = {"units": []}


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def restore_units(mesh):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for name in UNITS:
        path = ROOT + "/Blueprint/Unit/" + name
        if not ASSETS.does_asset_exist(path):
            continue
        blueprint = unreal.load_asset(path)
        for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
            data = library.get_data(handle)
            if str(library.get_variable_name(data)) != "Sword":
                continue
            component = library.get_object_for_blueprint(data, blueprint)
            if component.get_editor_property("static_mesh") != mesh:
                component.set_static_mesh(mesh)
                unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
                require(ASSETS.save_loaded_asset(blueprint, only_if_is_dirty=False), "Could not save " + path)
                REPORT["units"].append(name)


restore_units(require(unreal.load_asset(SWORD_MESH), "Missing " + SWORD_MESH))
Path(unreal.Paths.project_saved_dir(), "RestoreSwordTraceMesh.json").write_text(json.dumps(REPORT, indent=2), encoding="utf-8")
unreal.log_warning("RESTORE " + json.dumps(REPORT))
