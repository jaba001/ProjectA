from math import atan2, degrees, hypot
from pathlib import Path
import json

import unreal as ue

ROOT = "/Game/User_JeHoon/Blueprint/Environment/TownReveals"
CLI = ue.SystemLibrary.get_command_line()
VERIFY = "-VerifyTownReveals" in CLI
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
ASSETS = ue.EditorAssetLibrary
ACTORS = ue.get_editor_subsystem(ue.EditorActorSubsystem)
SUB = ue.get_engine_subsystem(ue.SubobjectDataSubsystem)
LIB = ue.SubobjectDataBlueprintFunctionLibrary
MEL = ue.MaterialEditingLibrary
CUBE = "/Engine/BasicShapes/Cube"
ORB = "/Engine/BasicShapes/Sphere"
DISC = "/Engine/BasicShapes/Cylinder"
CLOWN = "/Game/Atlantis_Ruins/Meshes/SK_ClownFish_00"
ANGEL = "/Game/Atlantis_Ruins/Meshes/SK_AngelFish_00"
CASES = {
    "Fish_Plump": (CLOWN, 49, None),
    "Fish_Blue": (ANGEL, 42, None),
    "Fish_Silver": (CLOWN, 46, "Silver"),
    "Fish_Golden": (ANGEL, 46, "Gold"),
    "Fish_Chest": ("/Game/Dungeon_Modular_V1/Meshes/SM_Chest_02", 40, None),
    "Fish_Boot": ("/Game/Adventures_Pack/Mesh/Adventure_03/Mesh_UE5/Separate/SK_UE5_Adventure_03_Shoes", 36, None),
    "Fish_WetGear": ("/Game/Fantastic_Dungeon_Pack/meshes/props/tools/SM_PROP_weapon_shield_dungeon_01", 44, None)
}
PALETTE = {
    "Gold": ((1.0, 0.49, 0.04), 0.42),
    "Silver": ((0.72, 0.84, 1.0), 0.45),
    "Ruby": ((0.83, 0.024, 0.037), 0.12),
    "Ivory": ((0.97, 0.88, 0.65), 0.04),
    "Ink": ((0.013, 0.009, 0.037), 0.16),
    "Sea": ((0.007, 0.18, 0.18), 0.08),
    "Foam": ((0.47, 0.97, 1.00), 0.08)
}


def check(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def props(obj, **values):
    for key, value in values.items():
        obj.set_editor_property(key, value)
    return obj


def save(obj):
    check(ASSETS.save_loaded_asset(obj, False), obj.get_path_name())


def palette():
    name = "M_RevealGlaze"
    path = ROOT + "/" + name
    if ASSETS.does_asset_exist(path):
        master = ue.load_asset(path)
    else:
        master = check(TOOLS.create_asset(name, ROOT, ue.Material, ue.MaterialFactoryNew()), path)
        props(master, used_with_skeletal_mesh=True)
        def node(kind, x, y, **values):
            return props(MEL.create_material_expression(master, kind, x, y), **values)
        tint = node(ue.MaterialExpressionVectorParameter, -650, 0, parameter_name="Glaze", default_value=ue.LinearColor(1, 1, 1, 1))
        metal = node(ue.MaterialExpressionScalarParameter, -350, 120, parameter_name="Metal", default_value=0.2)
        sheen = node(ue.MaterialExpressionConstant, -350, 270, r=0.35)
        glow = node(ue.MaterialExpressionMultiply, -350, 450, const_b=0.16)
        MEL.connect_material_expressions(tint, "", glow, "A")
        MEL.connect_material_property(tint, "", ue.MaterialProperty.MP_BASE_COLOR)
        MEL.connect_material_property(metal, "", ue.MaterialProperty.MP_METALLIC)
        MEL.connect_material_property(sheen, "", ue.MaterialProperty.MP_ROUGHNESS)
        MEL.connect_material_property(glow, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
        if "-nullrhi" not in CLI.lower():
            MEL.recompile_material(master)
        save(master)
    result = {}
    for key, (tint, metal) in PALETTE.items():
        name = "MI_Reveal" + key
        path = ROOT + "/" + name
        if ASSETS.does_asset_exist(path):
            result[key] = ue.load_asset(path)
            continue
        mat = check(TOOLS.create_asset(name, ROOT, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew()), path)
        props(mat, parent=master)
        check(MEL.set_material_instance_vector_parameter_value(mat, "Glaze", ue.LinearColor(*tint, 1)), key)
        check(MEL.set_material_instance_scalar_parameter_value(mat, "Metal", metal), key)
        save(mat)
        result[key] = mat
    return result


class Stage:
    def __init__(self, name, anchor, colors):
        factory = props(ue.BlueprintFactory(), parent_class=ue.Actor)
        self.bp = check(TOOLS.create_asset(name, ROOT, ue.Blueprint, factory), name)
        self.colors = colors
        roots = SUB.k2_gather_subobject_data_for_blueprint(self.bp)
        self.handles = {"Root": roots[-1]}
        self.part("Stage", "Root", anchor)

    def part(self, name, parent, pos=(0, 0, 0), scale=(1, 1, 1), turn=(0, 0, 0), model=None, glaze=None, kind=None):
        mesh = check(ue.load_asset(model), model) if model else None
        if mesh:
            kind = ue.SkeletalMeshComponent if isinstance(mesh, ue.SkeletalMesh) else ue.StaticMeshComponent
        params = props(ue.AddNewSubobjectParams(), blueprint_context=self.bp, parent_handle=self.handles[parent], new_class=kind or ue.SceneComponent)
        handle, error = SUB.add_new_subobject(params)
        check(LIB.is_handle_valid(handle), str(error))
        SUB.rename_subobject(handle, ue.Text(name))
        obj = check(LIB.get_associated_object(LIB.get_data(handle)), name)
        self.handles[name] = handle
        props(obj, component_tags=[ue.Name(name)], mobility=ue.ComponentMobility.MOVABLE)
        props(obj, relative_location=ue.Vector(*pos), relative_rotation=ue.Rotator(pitch=turn[0], yaw=turn[1], roll=turn[2]), relative_scale3d=ue.Vector(*scale))
        if mesh:
            if isinstance(mesh, ue.SkeletalMesh):
                obj.set_skeletal_mesh_asset(mesh)
            else:
                obj.set_static_mesh(mesh)
            obj.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
            props(obj, generate_overlap_events=False, can_ever_affect_navigation=False)
            if glaze:
                props(obj, override_materials=[self.colors[glaze]] * max(1, obj.get_num_materials()))
        return obj

    def camera(self, pos, target_z, width):
        pitch = degrees(atan2(target_z - pos[2], hypot(pos[0], pos[1])))
        yaw = degrees(atan2(-pos[1], -pos[0]))
        cam = self.part("Shot", "Stage", pos, turn=(pitch, yaw, 0), kind=ue.CameraComponent)
        props(cam, field_of_view=width, auto_activate=True, constrain_aspect_ratio=False)

    def finish(self):
        ue.BlueprintEditorLibrary.compile_blueprint(self.bp)
        save(self.bp)


def dice(name, colors):
    s = Stage(name, (-463, -302, 86), colors)
    s.camera((-137, -39, 194), 20, 50)
    for piece, z, size, depth, color in [
        ("Plinth", -48, 105, 86, "Ink"), ("Trim", -6, 176, 8, "Gold"), ("Bowl", -3, 171, 6, "Ruby"),
        ("InnerEdge", -1.6, 160, 4, "Gold"), ("Felt", -0.4, 155, 2, "Sea")
    ]:
        s.part(piece, "Stage", (0, 0, z), (size / 100, size / 100, depth / 100), model=DISC, glaze=color)
    s.part("Die", "Stage", (0, 0, 19))
    s.part("Porcelain", "Die", scale=(0.36, 0.36, 0.36), model=CUBE, glaze="Ivory")
    # The opposing faces sum to seven. Local up, forward and right show 1, 2, 3.
    # 마주 보는 두 면의 합은 7입니다. 로컬 위·앞·오른쪽은 각각 1·2·3입니다.
    for face in range(1, 7):
        offsets = []
        if face % 2:
            offsets += [(0, 0)]
        if face >= 2:
            offsets += [(-9.2, -9.2), (9.2, 9.2)]
        if face >= 4:
            offsets += [(-9.2, 9.2), (9.2, -9.2)]
        if face == 6:
            offsets += [(-9.2, 0), (9.2, 0)]
        side = 18.04 if face < 4 else -18.04
        for index, (u, v) in enumerate(offsets):
            if face in (1, 6):
                pos, axis = (u, v, side), 2
            elif face in (2, 5):
                pos, axis = (side, u, v), 0
            else:
                pos, axis = (u, side, v), 1
            size = [0.085 if face == 1 else 0.065] * 3
            size[axis] = 0.012
            s.part("Pip%d%d" % (face, index), "Die", pos, size, model=ORB, glaze="Ruby" if face == 1 else "Ink")
    s.finish()

def lagoon(name, colors):
    s = Stage(name, (-2250, 40, -150), colors)
    s.camera((-157, -32, 102), 22, 50)
    s.part("Bobber", "Stage")
    s.part("Float", "Bobber", (0, 0, 4), (0.155, 0.155, 0.215), model=ORB, glaze="Ruby")
    s.part("Belt", "Bobber", (0, 0, 4), (0.158, 0.158, 0.057), model=DISC, glaze="Ivory")
    s.part("Mast", "Bobber", (0, 0, 14), (0.024, 0.024, 0.135), model=DISC, glaze="Ink")
    s.part("Tip", "Bobber", (0, 0, 21), (0.049, 0.049, 0.062), model=ORB, glaze="Gold")
    s.part("LineTip", "Stage", (8, -118, 106))
    s.part("Line", "Stage", scale=(0.004, 0.004, 1), model=DISC, glaze="Ivory")
    s.part("Catch", "Stage", (0, 0, 38))
    for key, (model, length, color) in CASES.items():
        bounds = check(ue.load_asset(model), model).get_bounds()
        e, p = bounds.box_extent, bounds.origin
        scale = length / (2 * max(e.x, e.y, e.z))
        obj = s.part(key, "Catch", (-scale*p.x, -scale*p.y, -scale*p.z), (scale, scale, scale), model=model, glaze=color)
        props(obj, hidden_in_game=True)
    for i in range(12):
        s.part("Drop%02d" % i, "Stage", scale=(0.021, 0.021, 0.037), model=ORB, glaze="Foam")
    ring = "/Game/ParagonGreystone/FX/Meshes/Shapes/SM_Torus_Simple"
    e = ue.load_asset(ring).get_bounds().box_extent
    tilt = (0, 0, 0)
    if e.x < min(e.y, e.z):
        tilt = (90, 0, 0)
    elif e.y < min(e.x, e.z):
        tilt = (0, 0, 90)
    for i in range(2):
        size = 10 / max(e.x, e.y, e.z)
        s.part("Ring%d" % i, "Stage", (0, 0, 1.2), (size, size, size), turn=tilt, model=ring, glaze="Foam")
    s.finish()


def stone(name, colors):
    s = Stage(name, (0, 0, 0), colors)
    wall = name.endswith("Wall")
    model = "/Game/ModularLostRuinKit/Models/Nature/Rocks/SM_Medium_Rock_1"
    bounds = check(ue.load_asset(model), model).get_bounds()
    p, e = bounds.origin, bounds.box_extent
    radius = 125 if wall else 200
    height = 146 if wall else 10
    scale = (radius / e.x, radius / e.y, height / e.z)
    s.part("Stone", "Stage", (-p.x * scale[0], -p.y * scale[1], 0.8 * height - p.z * scale[2]), scale, model=model)
    s.finish()


def audit(name):
    path = ROOT + "/" + name
    klass = check(ASSETS.load_blueprint_class(path), path)
    actor = check(ACTORS.spawn_actor_from_class(klass, ue.Vector()), name)
    try:
        pieces = {}
        for c in actor.get_components_by_class(ue.SceneComponent):
            tags = list(c.get_editor_property("component_tags"))
            if tags:
                pieces[str(tags[0])] = c
            if isinstance(c, ue.MeshComponent):
                check(c.get_collision_enabled() == ue.CollisionEnabled.NO_COLLISION, c.get_name())
                check(not c.get_editor_property("can_ever_affect_navigation"), c.get_name())
        if name.startswith("BP_GiantStone"):
            check("Stone" in pieces, "Missing stepping stone")
            return {"path": path, "parts": len(pieces)}
        check(isinstance(pieces["Shot"], ue.CameraComponent), "Missing camera")
        if name.endswith("Dice"):
            for face in range(1, 7):
                dots = [c for k, c in pieces.items() if k.startswith("Pip" + str(face))]
                check(len(dots) == face, "Incorrect dice face")
                for c in dots:
                    p = c.get_world_location() - pieces["Die"].get_world_location()
                    normal = (p.z, p.x, p.y, -p.y, -p.x, -p.z)[face-1]
                    check(abs(normal - 18.04) < 0.1, "Dice face orientation")
        else:
            check(all(k in pieces for k in [*CASES, "Line", "LineTip", "Bobber", "Catch", "Ring0", "Ring1"]), "Missing fishing part")
            for key, (model_path, _, color) in CASES.items():
                part = pieces[key]
                model = part.get_skeletal_mesh_asset() if isinstance(part, ue.SkeletalMeshComponent) else part.get_editor_property("static_mesh")
                check(model == ue.load_asset(model_path), "Catch model changed " + key)
                check(part.get_editor_property("hidden_in_game"), "Unselected prize is visible " + key)
                if color:
                    check(part.get_material(0) == ue.load_asset(ROOT + "/MI_Reveal" + color), "Prize material changed " + key)
            check(len([k for k in pieces if k.startswith("Drop")]) == 12, "Missing splashes")
            check(abs(pieces["Bobber"].get_world_location().z + 150) < 0.1, "Float is off water level")
        return {"path": path, "camera": str(pieces["Shot"].get_world_location()), "stage": str(pieces["Stage"].get_world_location()), "parts": len(pieces)}
    finally:
        ACTORS.destroy_actor(actor)


def main():
    # Keep edited Blueprints intact. A second run verifies their serialized components.
    # 편집한 블루프린트를 보존하며 두 번째 실행은 저장한 컴포넌트를 검증합니다.
    records = []
    for name, recipe in [("BP_CircusDice", dice), ("BP_LagoonFishing", lagoon), ("BP_GiantStoneWall", stone), ("BP_GiantStoneRoad", stone)]:
        if not VERIFY and not ASSETS.does_asset_exist(ROOT + "/" + name):
            recipe(name, palette())
        records.append(audit(name))
    target = Path(ue.Paths.project_saved_dir()).resolve() / "BalanceProbes" / "TownReveals.json"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(records, ensure_ascii=False, indent=2), encoding="utf8")
    ue.log("TownReveals verified " + str(records))


main()
