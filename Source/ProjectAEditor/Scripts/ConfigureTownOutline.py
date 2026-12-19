"""Draw the town focus outline once around the whole shop, without the jagged rings that leaves produced.
마을 포커스 테두리를 잎이 만들던 자글자글한 고리 없이 상점 전체 둘레에 한 번만 그립니다.

M_Town_Outline rings the pixels just outside the focus stencil, so every gap inside a shop got its own ring.
- A pixel outside the stencil that the stencil encloses in nearly every direction within FocusClosing pixels is a gap:
  it gets no ring and takes the light fill, so the ring follows only the outer edge.
- Leaves (masked two-sided foliage) are removed from every town's HighlightActors (TownThemeLib.is_foliage), since their
  outer edge is jagged too. New town bakes leave them out the same way.
M_Town_Outline은 포커스 스텐실 바로 바깥 픽셀에 고리를 그려 상점 안의 틈마다 고리가 생겼습니다.
- 스텐실 밖이지만 FocusClosing 픽셀 안에서 거의 모든 방향이 스텐실로 둘러싸인 픽셀은 틈으로 보아
  고리 없이 옅은 채움만 받으며 고리는 바깥 가장자리만 따라갑니다.
- 잎(마스크드 양면 식생)은 바깥 가장자리도 자글자글하므로 모든 마을 HighlightActors에서 뺍니다(TownThemeLib.is_foliage).
  새 마을 굽기도 같은 방식으로 뺍니다.

The node code is replaced only while it lacks FocusClosing unless -TownOutlineOverwrite is given; foliage is only ever removed.
-TownOutlineVerifyOnly saves nothing. -TownOutlineCapture=<Key> needs a rendering editor (-ExecCmds="py ...") and writes
every shop of that town, focused, to Saved/Automation/TownOutline/<Key>/<Shop>.png; -TownOutlineQuit closes it afterward.
노드 코드는 FocusClosing이 없을 때만 바꾸며 -TownOutlineOverwrite면 항상 바꿉니다. 식생은 빼기만 합니다.
-TownOutlineVerifyOnly는 저장하지 않습니다. -TownOutlineCapture=<Key>는 렌더링 에디터(-ExecCmds="py ...")가 필요하며
그 마을 상점마다 포커스한 모습을 Saved/Automation/TownOutline/<Key>/<Shop>.png로 남기고, -TownOutlineQuit면 끝난 뒤 닫습니다.
"""
import json
import re
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import TownThemeLib as L

MATERIAL = "/Game/User_JeHoon/Town/Materials/M_Town_Outline"
TOWN_DIR = "/Game/User_JeHoon/LEVEL/Towns"
ROOT = Path(unreal.Paths.project_dir()).resolve()
REPORT = ROOT / "Saved/Automation/TownOutline.json"
MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.EditorAssetLibrary
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
COMMAND_LINE = unreal.SystemLibrary.get_command_line()
SWITCHES = unreal.SystemLibrary.parse_command_line(COMMAND_LINE)[1]
VERIFY_ONLY = "-TownOutlineVerifyOnly" in COMMAND_LINE
OVERWRITE = "TownOutlineOverwrite" in SWITCHES
CAPTURE = re.search(r"-TownOutlineCapture=(\w+)", COMMAND_LINE)
CLOSING_PIXELS = 48.0
# Seconds of editor ticks before the first capture, so the outline and scene shaders are compiled.
# 첫 캡처 전 에디터 틱 시간(초)이며 테두리·장면 셰이더가 컴파일되도록 기다립니다.
CAPTURE_WAIT = 45.0

INPUTS = ["Base", "Stencil", "Thickness", "Threshold", "OutlineColor", "Opacity", "FocusStencil", "FocusThickness", "FocusOpacity", "FocusFill", "FocusColor", "FocusClosing"]

CODE = r"""float2 UV = GetDefaultSceneTextureUV(Parameters, 13);
float2 Px = View.BufferSizeAndInvSize.zw;
float2 P = Px * Thickness;
float D = SceneTextureLookup(UV, 13, false).r;
float R = SceneTextureLookup(UV + float2(P.x, 0), 13, false).r;
float L = SceneTextureLookup(UV - float2(P.x, 0), 13, false).r;
float U = SceneTextureLookup(UV + float2(0, P.y), 13, false).r;
float B = SceneTextureLookup(UV - float2(0, P.y), 13, false).r;
float E = max(max(abs(R - D), abs(L - D)), max(abs(U - D), abs(B - D)));
float Near = min(min(D, min(R, L)), min(U, B));
float Visible = step(Near * 0.97, SceneTextureLookup(UV, 1, false).r);
float Edge = saturate((E / max(Near, 1.0) - Threshold) * 40.0) * Visible;
float3 Color = lerp(Base.rgb, OutlineColor.rgb, Edge * Opacity);
float2 F = Px * FocusThickness;
float Inside = step(abs(Stencil - FocusStencil), 0.5);
float Gap = 0.0;
[branch] if (Inside < 0.5)
{
    int Miss = 0;
    [loop] for (int d = 0; d < 16 && Miss < 3; d++)
    {
        float2 Dir = float2(cos(d * 0.3927), sin(d * 0.3927)) * Px * FocusClosing;
        float Hit = 0.0;
        [loop] for (int s = 1; s <= 6 && Hit < 0.5; s++)
        {
            Hit = step(abs(SceneTextureLookup(UV + Dir * (s / 6.0), 25, false).r - FocusStencil), 0.5);
        }
        Miss += Hit < 0.5 ? 1 : 0;
    }
    Gap = Miss < 3 ? 1.0 : 0.0;
}
float Ring = 0.0;
[branch] if (Inside + Gap < 0.5)
{
    [loop] for (int i = 0; i < 12 && Ring < 0.5; i++)
    {
        float2 O = float2(cos(i * 0.5236), sin(i * 0.5236)) * F;
        Ring = step(abs(SceneTextureLookup(UV + O, 25, false).r - FocusStencil), 0.5);
    }
}
float Front = Inside * step(D * 0.97, SceneTextureLookup(UV, 1, false).r) + Gap;
Color = lerp(Color, FocusColor.rgb, Ring * FocusOpacity);
return lerp(Color, FocusColor.rgb, saturate(Front) * FocusFill);"""


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def configure_material(report):
    material = require(unreal.load_asset(MATERIAL), "Missing " + MATERIAL)
    expressions = {}
    custom = None
    for expression in MEL.get_material_expressions(material):
        if isinstance(expression, unreal.MaterialExpressionCustom) and expression.get_editor_property("description") == "TownOutline":
            custom = expression
        elif isinstance(expression, unreal.MaterialExpressionScalarParameter) or isinstance(expression, unreal.MaterialExpressionVectorParameter):
            expressions[str(expression.get_editor_property("parameter_name"))] = expression
        elif isinstance(expression, unreal.MaterialExpressionComponentMask):
            expressions["Stencil"] = expression
        elif isinstance(expression, unreal.MaterialExpressionSceneTexture) and expression.get_editor_property("scene_texture_id") == unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0:
            expressions["Base"] = expression
    require(custom, "M_Town_Outline has no TownOutline custom node")
    if "FocusClosing" in custom.get_editor_property("code") and not OVERWRITE:
        report["material"] = "kept existing"
        return
    report["material"] = "verified" if VERIFY_ONLY else "updated"
    if VERIFY_ONLY:
        return
    if "FocusClosing" not in expressions:
        closing = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -600, 700)
        closing.set_editor_property("parameter_name", "FocusClosing")
        closing.set_editor_property("default_value", CLOSING_PIXELS)
        expressions["FocusClosing"] = closing
    elif OVERWRITE:
        expressions["FocusClosing"].set_editor_property("default_value", CLOSING_PIXELS)
    # Parameters the node no longer reads are removed so the material shows only what it uses.
    # 노드가 더 이상 읽지 않는 파라미터는 지워 머티리얼에 쓰는 것만 보이게 합니다.
    for name in list(expressions):
        if name not in INPUTS and isinstance(expressions[name], unreal.MaterialExpressionScalarParameter):
            MEL.delete_material_expression(material, expressions.pop(name))
    # Rebuild the input list by name and reconnect every input, since a Python copy of an input does not keep its link.
    # Python으로 복사한 입력은 연결을 유지하지 않으므로 입력 목록을 이름으로 다시 만들고 모두 다시 잇습니다.
    inputs = []
    for name in INPUTS:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)
    custom.set_editor_property("code", CODE)
    for name in INPUTS:
        require(name in expressions, "M_Town_Outline is missing input " + name)
        require(MEL.connect_material_expressions(expressions[name], "", custom, name), "Cannot connect " + name)
    MEL.recompile_material(material)
    require(ASSETS.save_loaded_asset(material, False), "Cannot save " + MATERIAL)


def prune_foliage(report):
    # Drop leaves from the baked HighlightActors of every town building; other designer choices stay untouched.
    # 모든 마을 건물의 구운 HighlightActors에서 잎만 빼고 다른 디자이너 선택은 건드리지 않습니다.
    removed = {}
    for path in sorted(p.split(".")[0] for p in ASSETS.list_assets(TOWN_DIR, False)):
        if not path.rsplit("/", 1)[1].startswith("Town_"):
            continue
        require(unreal.EditorLoadingAndSavingUtils.load_map(path), "Cannot load " + path)
        count = 0
        for building in ACTORS.get_all_level_actors():
            if not isinstance(building, unreal.TownBuilding):
                continue
            actors = list(building.get_editor_property("highlight_actors"))
            kept = [actor for actor in actors if not actor or not L.is_foliage(actor)]
            if len(kept) != len(actors):
                count += len(actors) - len(kept)
                if not VERIFY_ONLY:
                    building.set_editor_property("highlight_actors", kept)
        removed[path.rsplit("_", 1)[1]] = count
        if count and not VERIFY_ONLY:
            require(LEVELS.save_current_level(), "Cannot save " + path)
    report["foliage_removed"] = removed


class Capturer:
    # Focus each shop the way ATownBuilding does (custom depth with the focus stencil) and capture it from its own camera.
    # ATownBuilding처럼(포커스 스텐실 커스텀 뎁스) 상점마다 포커스하고 그 상점 카메라로 찍습니다.
    def __init__(self, key, report, finish):
        self.key = key
        self.report = report
        self.finish = finish
        self.elapsed = 0.0
        unreal.SystemLibrary.execute_console_command(None, "r.CustomDepth 3")
        require(unreal.EditorLoadingAndSavingUtils.load_map(TOWN_DIR + "/Town_" + key), "Cannot load town " + key)
        self.buildings = [actor for actor in ACTORS.get_all_level_actors() if isinstance(actor, unreal.TownBuilding) and not actor.get_editor_property("departure")]
        if self.buildings:
            self.focus(self.buildings[0], True)
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def focus(self, building, enabled):
        for actor in building.get_editor_property("highlight_actors"):
            if not actor:
                continue
            for component in actor.get_components_by_class(unreal.PrimitiveComponent):
                component.set_render_custom_depth(enabled)
                component.set_custom_depth_stencil_value(building.get_editor_property("focus_stencil_value") if enabled else 0)

    def tick(self, delta):
        self.elapsed += delta
        if self.elapsed < CAPTURE_WAIT:
            return
        unreal.unregister_slate_post_tick_callback(self.handle)
        try:
            written = []
            for building in self.buildings:
                self.focus(building, True)
                camera = building.get_component_by_class(unreal.CameraComponent)
                path = ROOT / "Saved/Automation/TownOutline" / self.key / (building.get_actor_label() + ".png")
                written.append(L.capture(camera.get_world_location(), camera.get_world_rotation(), 55.0, path, 1280, 720))
                self.focus(building, False)
            self.report["captures"] = written
        except Exception as error:
            unreal.log_error("Town outline capture failed: " + str(error))
            self.report["capture_error"] = str(error)
        self.finish()


def main():
    report = {}

    def finish():
        REPORT.parent.mkdir(parents=True, exist_ok=True)
        REPORT.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        unreal.log("TOWN_OUTLINE_DONE " + str(REPORT))
        if "TownOutlineQuit" in SWITCHES:
            unreal.SystemLibrary.quit_editor()

    try:
        configure_material(report)
        prune_foliage(report)
    except Exception as error:
        report["error"] = str(error)
        unreal.log_error("Town outline failed: " + str(error))
        finish()
        return
    if CAPTURE:
        Capturer(CAPTURE.group(1), report, finish)
    else:
        finish()


if __name__ == "__main__":
    main()
