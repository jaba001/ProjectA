import importlib
import json
import math
import sys
import zlib
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import TownThemeLib as L
importlib.reload(L)


# Bake one combat level per town theme: keep the town's lighting and terrain, then compose a new arena around the fixed combat grid from the town's own pieces.
# Existing combat levels are kept (designer edits survive) unless -TownArenaOverwrite is given; runtime only streams the result.
# 마을 테마마다 전투 레벨을 구우며 마을의 조명·지형은 유지하고 마을 자체 조각으로 고정 전투 그리드 주위에 새 전투장을 꾸밉니다.
# 기존 전투 레벨은 유지하며(디자이너 수정 보존) -TownArenaOverwrite일 때만 다시 굽고 런타임은 결과를 스트리밍만 합니다.
CORE = "/Game/User_JeHoon/LEVEL/Core/Town"
ARENA_DIR = "/Game/User_JeHoon/LEVEL/Arenas"
COMMAND_LINE = unreal.SystemLibrary.get_command_line()
OVERWRITE = "-TownArenaOverwrite" in COMMAND_LINE
CAPTURE = "-TownArenaCapture" in COMMAND_LINE
ONLY = next((token.split("=", 1)[1].split(",") for token in COMMAND_LINE.split() if token.startswith("-TownArenaOnly=")), None)
ASSETS = unreal.EditorAssetLibrary
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
FLOOR_TAG = "CombatFloor"

# Fixed combat core of Core/Town (same values as the arena environment bake): grid clearance, sample points and grid centre.
# Core/Town의 고정 전투 코어(전투장 환경 굽기와 같은 값)이며 그리드 여유 공간·표본점·그리드 중심입니다.
CLEARANCE_MIN = (-790.0, -190.0, 3.0)
CLEARANCE_MAX = (190.0, 990.0, 600.0)
GRID_CENTER = ((CLEARANCE_MIN[0] + CLEARANCE_MAX[0]) / 2.0, (CLEARANCE_MIN[1] + CLEARANCE_MAX[1]) / 2.0)
# Units step slightly past the tiles while fighting, so props keep this much extra distance.
# 유닛이 싸우며 타일 밖으로 조금 나가므로 소품은 이만큼 더 떨어뜨립니다.
MARGIN = 150.0
SAMPLES = [(-row * 200.0, column * 200.0 + (200.0 if column >= 2 else 0.0), height) for row in range(4) for column in range(4) for height in (5.0, 150.0, 300.0)]

# People and click volumes belong to the town visit only.
# 사람과 클릭 범위는 마을 방문에만 속합니다.
REMOVED_FOLDERS = ("Npcs", "Quest")
FLAT_HEIGHT = 30.0
FLAT_TOP = 20.0
SURROUNDING_SPAN = 5000.0
# Cliff walls and rock rings wider than this stay in the town; the near backdrop takes pieces up to BACKDROP_WIDTH.
# 이보다 넓은 절벽 벽·바위 고리는 마을에만 두며 가까운 배경에는 BACKDROP_WIDTH 이하 조각만 놓습니다.
GIANT_WIDTH = 4000.0
BACKDROP_WIDTH = 2000.0
LOW_SUN = 20.0


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def folder_group(actor):
    parts = str(actor.get_folder_path()).split("/")
    return parts[1] if parts[0] == L.GENERATED and len(parts) > 1 else parts[0]


def is_visual(actor):
    # Lights, sky and post process keep their own placement; only meshes, creatures and effects can block the battle.
    # 조명·하늘·후처리는 그대로 두며 메시·생물·효과만 전투를 가릴 수 있습니다.
    if folder_group(actor) == "Lighting" or isinstance(actor, (unreal.Light, unreal.PostProcessVolume, unreal.SkyAtmosphere, unreal.SkyLight, unreal.ExponentialHeightFog, unreal.VolumetricCloud)):
        return False
    return isinstance(actor, (unreal.StaticMeshActor, unreal.SkeletalMeshActor, unreal.NiagaraActor, unreal.Emitter))


def bounds(actor):
    origin, extent = actor.get_actor_bounds(False)
    return (origin.x - extent.x, origin.y - extent.y, origin.z - extent.z), (origin.x + extent.x, origin.y + extent.y, origin.z + extent.z)


def is_flat(lo, hi):
    return hi[2] - lo[2] <= FLAT_HEIGHT and hi[2] <= FLAT_TOP


def is_surrounding(lo, hi):
    # Ground planes, cliff rings and sky domes span the whole town; their box always covers the grid without blocking it.
    # 지면·절벽 고리·하늘 돔은 마을 전체를 덮어 상자가 항상 그리드를 포함하지만 실제로 가리지는 않습니다.
    return hi[0] - lo[0] >= SURROUNDING_SPAN and hi[1] - lo[1] >= SURROUNDING_SPAN


def box_hits_segment(lo, hi, start, end):
    # Slab test of a segment against an axis-aligned box.
    # 축 정렬 상자와 선분의 슬랩 교차 검사입니다.
    t0, t1 = 0.0, 1.0
    for axis in range(3):
        delta = end[axis] - start[axis]
        if abs(delta) < 1e-6:
            if start[axis] < lo[axis] or start[axis] > hi[axis]:
                return False
            continue
        a = (lo[axis] - start[axis]) / delta
        b = (hi[axis] - start[axis]) / delta
        t0, t1 = max(t0, min(a, b)), min(t1, max(a, b))
        if t0 > t1:
            return False
    return True


def overlap_area(lo, hi, box_lo, box_hi):
    dx = min(hi[0], box_hi[0]) - max(lo[0], box_lo[0])
    dy = min(hi[1], box_hi[1]) - max(lo[1], box_lo[1])
    return dx * dy if dx > 0 and dy > 0 else 0.0


def read_core():
    # Tag the plain floor so the town combat level can hide it, and read the combat camera the arena activates.
    # 마을 전투 레벨이 숨길 수 있게 기본 바닥에 태그를 달고 전투장이 쓰는 전투 카메라를 읽습니다.
    require(unreal.EditorLoadingAndSavingUtils.load_map(CORE), "Cannot load " + CORE)
    arena = require(next((actor for actor in ACTORS.get_all_level_actors() if isinstance(actor, unreal.CombatArena)), None), "Combat arena missing")
    camera = arena.get_editor_property("camera_anchor")
    require(camera and isinstance(camera, unreal.CameraActor), "Combat camera anchor missing")
    floor = require(next((actor for actor in ACTORS.get_all_level_actors() if actor.get_actor_label() == "Floor"), None), "Combat floor missing")
    if not any(str(tag) == FLOOR_TAG for tag in floor.tags):
        floor.modify()
        floor.tags = list(floor.tags) + [unreal.Name(FLOOR_TAG)]
        require(unreal.EditorLoadingAndSavingUtils.save_map(floor.get_world(), CORE), "Cannot save floor tag")
    location = camera.get_actor_location()
    return {"location": (location.x, location.y, location.z), "rotation": camera.get_actor_rotation(), "fov": camera.get_editor_property("camera_component").field_of_view}


def make_scenery_safe(actors):
    # Scenery never collides or changes navigation, and drops the town outline post process that would outline combat units.
    # Applied to every bake, kept levels included, so designer-added actors follow the same rule.
    # 배경은 충돌하거나 내비게이션을 바꾸지 않으며 전투 유닛을 강조할 수 있는 마을 외곽선 후처리를 뺍니다.
    # 유지한 레벨을 포함해 굽기마다 적용하므로 디자이너가 추가한 액터도 같은 규칙을 따릅니다.
    changed = 0
    for actor in actors:
        for component in actor.get_components_by_class(unreal.PrimitiveComponent):
            # The profile is what gets saved; a bare collision switch is replaced by the profile on load.
            # 저장되는 것은 프로필이며 충돌 설정만 바꾸면 로드 때 프로필 값으로 돌아갑니다.
            if str(component.get_collision_profile_name()) != "NoCollision" or component.get_editor_property("can_ever_affect_navigation"):
                component.set_collision_profile_name("NoCollision")
                component.set_editor_property("can_ever_affect_navigation", False)
                changed += 1
        if isinstance(actor, unreal.PostProcessVolume):
            settings = actor.get_editor_property("settings")
            if len(settings.get_editor_property("weighted_blendables").get_editor_property("array")):
                settings.set_editor_property("weighted_blendables", unreal.WeightedBlendables())
                actor.set_editor_property("settings", settings)
                changed += 1
    return changed


def mesh_entry(actor, lo, hi):
    # What a town prop looks like (mesh, materials, scale, tilt) so the arena can place the same piece in a new spot.
    # 마을 소품의 모습(메시·머티리얼·크기·기울기)을 기록해 전투장이 같은 조각을 새 자리에 놓을 수 있게 합니다.
    component = actor.static_mesh_component
    mesh = component.get_editor_property("static_mesh")
    if not mesh:
        return None
    rotation = actor.get_actor_rotation()
    scale = actor.get_actor_scale3d()
    return {"mesh": mesh, "materials": [component.get_material(index) for index in range(component.get_num_materials())], "scale": (scale.x, scale.y, scale.z),
            "pitch": rotation.pitch, "roll": rotation.roll, "height": hi[2] - lo[2], "width": max(hi[0] - lo[0], hi[1] - lo[1]), "group": folder_group(actor)}


def collect_palette(entry, strip):
    # Read the open level's style (props, flat ground patches, effects, lamps, creatures); with strip, also remove everything that is not lighting or surrounding terrain.
    # 열린 레벨의 양식(소품·평면 바닥·효과·조명·생물)을 읽으며 strip이면 조명과 주변 지형이 아닌 것도 모두 지웁니다.
    palette = {"big": [], "mid": [], "small": [], "landmark": [], "floor": [], "plaza": None, "pools": [], "fx": [], "lights": [], "creatures": []}
    seen = set()
    for actor in ACTORS.get_all_level_actors():
        group = folder_group(actor)
        if isinstance(actor, (unreal.TownBuilding, unreal.CameraActor, unreal.TextRenderActor)) or group in REMOVED_FOLDERS:
            if strip:
                ACTORS.destroy_actor(actor)
            continue
        if group == "Lighting" or not isinstance(actor, (unreal.StaticMeshActor, unreal.SkeletalMeshActor, unreal.NiagaraActor, unreal.Emitter, unreal.PointLight, unreal.SpotLight)):
            continue
        if isinstance(actor, (unreal.PointLight, unreal.SpotLight)):
            component = actor.get_component_by_class(unreal.LocalLightComponent)
            color = component.get_editor_property("light_color")
            palette["lights"].append({"color": (color.r, color.g, color.b), "intensity": component.get_editor_property("intensity"), "radius": component.get_editor_property("attenuation_radius")})
        elif isinstance(actor, unreal.NiagaraActor):
            palette["fx"].append({"asset": actor.get_component_by_class(unreal.NiagaraComponent).get_asset(), "scale": actor.get_actor_scale3d().x})
        elif isinstance(actor, unreal.Emitter):
            palette["fx"].append({"asset": actor.get_component_by_class(unreal.ParticleSystemComponent).get_editor_property("template"), "scale": actor.get_actor_scale3d().x})
        elif isinstance(actor, unreal.SkeletalMeshActor):
            if group == "Creatures":
                component = actor.skeletal_mesh_component
                animation = component.get_editor_property("animation_data").get_editor_property("anim_to_play")
                palette["creatures"].append({"mesh": component.get_skinned_asset(), "animation": animation, "scale": actor.get_actor_scale3d().x})
        else:
            lo, hi = bounds(actor)
            if is_surrounding(lo, hi):
                continue
            item = mesh_entry(actor, lo, hi)
            if item and is_flat(lo, hi):
                # Ground patches keep only their material: the plaza becomes the arena floor, the others (lava, bog, water) become pools around it.
                # 바닥 조각은 머티리얼만 기록하며 광장은 전투장 바닥이 되고 나머지(용암·늪·물)는 주변 웅덩이가 됩니다.
                material = item["materials"][0] if item["materials"] else None
                if material and str(actor.get_actor_label()).endswith("_Plaza"):
                    palette["plaza"] = material
                elif material and "Road" not in str(actor.get_actor_label()) and all(material != pool for pool in palette["pools"]):
                    palette["pools"].append(material)
                if material:
                    palette["floor"].append((item["width"], material))
            elif item and lo[2] < 40.0 and item["width"] <= GIANT_WIDTH and group not in ("Fields",):
                key = (item["mesh"].get_path_name(), tuple(m.get_path_name() if m else "" for m in item["materials"]), tuple(round(v, 2) for v in item["scale"]), round(item["pitch"]), round(item["roll"]))
                if key not in seen:
                    seen.add(key)
                    if group == "Landmark":
                        palette["landmark"].append(item)
                    if item["height"] >= 500.0 or item["width"] >= 700.0:
                        palette["big"].append(item)
                    elif group != "Shops" and item["height"] >= 150.0:
                        palette["mid"].append(item)
                    elif group != "Shops" and item["height"] >= 25.0:
                        palette["small"].append(item)
        if strip:
            ACTORS.destroy_actor(actor)
    # Fall back between sizes so every theme fills each ring with its own pieces.
    # 테마마다 자기 조각으로 모든 고리를 채우도록 크기 분류끼리 서로 보충합니다.
    if not palette["mid"]:
        palette["mid"] = [item for item in palette["big"] if item["height"] < 900.0] or palette["small"]
    if not palette["small"]:
        palette["small"] = palette["mid"]
    if not palette["big"]:
        palette["big"] = palette["mid"]
    entry["palette"] = {key: len(value) if isinstance(value, list) else (value.get_name() if value else None) for key, value in palette.items()}
    return palette


class Composer:
    # Places palette pieces around the fixed grid in a new arena layout: floor, low inner ring, backdrop rings, landmark, effects and lamps.
    # 고정 그리드 주위에 새 전투장 배치로 팔레트 조각을 놓으며 바닥·낮은 안쪽 고리·배경 고리·랜드마크·효과·등불 순입니다.
    def __init__(self, key, camera):
        self.key = key
        self.seed = zlib.crc32(key.encode("utf-8"))
        self.count = 0
        self.camera = camera
        # Angle of the camera seen from the grid centre; that side stays open so the overview and third-person views see the fight.
        # 그리드 중심에서 본 카메라 방향이며 이쪽을 비워 전경·3인칭 시점이 전투를 보게 합니다.
        self.front = math.degrees(math.atan2(camera["location"][1] - GRID_CENTER[1], camera["location"][0] - GRID_CENTER[0]))
        self.clear_lo = (CLEARANCE_MIN[0] - MARGIN, CLEARANCE_MIN[1] - MARGIN)
        self.clear_hi = (CLEARANCE_MAX[0] + MARGIN, CLEARANCE_MAX[1] + MARGIN)
        # Under a sun lower than LOW_SUN degrees even the inner ring would shade the grid, so it casts no shadow there.
        # 해가 LOW_SUN도보다 낮으면 안쪽 고리도 그리드에 그림자를 드리우므로 그때는 그림자를 끕니다.
        sun = next((actor for actor in ACTORS.get_all_level_actors() if isinstance(actor, unreal.DirectionalLight)), None)
        self.ring_shadow = not sun or abs(sun.get_actor_rotation().pitch) >= LOW_SUN

    def pick(self, items, index):
        return items[((index + 1) * 2654435761 + self.seed) % len(items)]

    def jitter(self, index, spread):
        return ((((index + 7) * 40503 + self.seed * 31) % 1000) / 999.0 - 0.5) * 2.0 * spread

    def point(self, angle, radius_x, radius_y):
        radians = math.radians(self.front + angle)
        return (GRID_CENTER[0] + math.cos(radians) * radius_x, GRID_CENTER[1] + math.sin(radians) * radius_y)

    def place(self, item, x, y, yaw, folder, shadow=True):
        actor = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, L.vec(x, y, 0.0), unreal.Rotator(roll=item["roll"], pitch=item["pitch"], yaw=yaw))
        component = actor.static_mesh_component
        component.set_static_mesh(item["mesh"])
        for index, material in enumerate(item["materials"]):
            if material:
                component.set_material(index, material)
        actor.set_actor_scale3d(L.vec(*item["scale"]))
        component.set_editor_property("cast_shadow", shadow)
        self.settle(actor, x, y)
        # Push a piece outward until it leaves the battle box; the camera pass later drops what still blocks the view.
        # 전투 상자를 벗어날 때까지 조각을 바깥으로 밀며 시야를 가리는 것은 이후 카메라 검사에서 뺍니다.
        dx, dy = x - GRID_CENTER[0], y - GRID_CENTER[1]
        length = max(math.hypot(dx, dy), 1.0)
        for _ in range(12):
            lo, hi = bounds(actor)
            if overlap_area(lo, hi, self.clear_lo, self.clear_hi) <= 0.0:
                break
            x, y = x + dx / length * 200.0, y + dy / length * 200.0
            self.settle(actor, x, y)
        self.count += 1
        actor.set_actor_label("%s_Arena_%s_%d" % (self.key, item["mesh"].get_name(), self.count))
        actor.set_folder_path(L.GENERATED + "/Arena/" + folder)
        return actor

    def settle(self, actor, x, y):
        # Centre the footprint on (x, y) and rest the lowest point on the ground whatever the pivot.
        # 피벗과 관계없이 바닥 면적 중심을 (x, y)에 두고 가장 낮은 점을 지면에 올립니다.
        lo, hi = bounds(actor)
        location = actor.get_actor_location()
        actor.set_actor_location(L.vec(location.x + x - (lo[0] + hi[0]) / 2.0, location.y + y - (lo[1] + hi[1]) / 2.0, location.z - lo[2]), False, False)

    def patch(self, material, x, y, radius, z, folder):
        actor = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, L.vec(x, y, z))
        actor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cylinder"))
        actor.static_mesh_component.set_material(0, material)
        actor.static_mesh_component.set_editor_property("cast_shadow", False)
        actor.set_actor_scale3d(L.vec(radius / 50.0, radius / 50.0, 0.01))
        self.count += 1
        actor.set_actor_label("%s_Arena_%s_%d" % (self.key, folder, self.count))
        actor.set_folder_path(L.GENERATED + "/Arena/" + folder)
        return actor

    def facing(self, x, y, index, spread=25.0):
        return math.degrees(math.atan2(GRID_CENTER[1] - y, GRID_CENTER[0] - x)) + self.jitter(index, spread)

    def arc(self, items, start, end, radius_x, radius_y, spacing, folder, radial=0.08, shadow=True):
        placed = []
        if not items:
            return placed
        length = math.radians(end - start) * (radius_x + radius_y) / 2.0
        count = max(int(length / spacing), 1)
        for index in range(count):
            angle = start + (end - start) * (index + 0.5) / count + self.jitter(index + count, 4.0)
            scale = 1.0 + self.jitter(index * 3 + 1, radial)
            x, y = self.point(angle, radius_x * scale, radius_y * scale)
            placed.append(self.place(self.pick(items, index + int(start)), x, y, self.facing(x, y, index), folder, shadow))
        return placed

    def compose(self, palette, entry):
        floors = sorted(palette["floor"], key=lambda floor: -floor[0])
        plaza = palette["plaza"] or (floors[0][1] if floors else None)
        if plaza:
            self.patch(plaza, GRID_CENTER[0], GRID_CENTER[1], 1250.0, 1.5, "Floor")
        # The town's other ground features (lava, bog, water, grass) return as pools outside the fight.
        # 마을의 다른 바닥 특징(용암·늪·물·풀밭)은 전투 밖 웅덩이로 다시 놓습니다.
        pools = [material for material in palette["pools"] if material != plaza]
        for index, angle in enumerate((150.0, 210.0, 105.0, 255.0, 180.0)[:len(pools) and 5]):
            x, y = self.point(angle + self.jitter(index, 10.0), 2600.0, 2750.0)
            self.patch(pools[index % len(pools)], x, y, 650.0 + self.jitter(index + 3, 200.0), 2.0 + index * 0.1, "Pools")
        # The open camera side spans about 110 degrees; low pieces may still close it.
        # 열린 카메라 쪽은 약 110도이며 낮은 조각은 그쪽에도 놓을 수 있습니다.
        near_big = [item for item in palette["big"] if item["width"] <= BACKDROP_WIDTH] or palette["mid"]
        self.arc(palette["mid"], 55.0, 305.0, 1000.0, 1080.0, 330.0, "Ring", shadow=self.ring_shadow)
        self.arc(palette["small"], -50.0, 50.0, 1050.0, 1100.0, 260.0, "Front")
        self.arc(palette["small"], 70.0, 290.0, 1350.0, 1450.0, 420.0, "Scatter", radial=0.15)
        # Backdrop pieces cast no shadow: under a low sun their shadows would darken the grid.
        # 해가 낮으면 배경 조각의 그림자가 그리드를 어둡게 하므로 배경은 그림자를 드리우지 않습니다.
        self.arc(near_big, 75.0, 285.0, 2000.0, 2150.0, 650.0, "Backdrop", shadow=False)
        self.arc(palette["big"], 45.0, 315.0, 3600.0, 3800.0, 800.0, "Far", radial=0.12, shadow=False)
        landmarks = sorted(palette["landmark"] or palette["big"], key=lambda item: -item["height"])
        if landmarks:
            x, y = self.point(180.0, 2500.0, 2600.0)
            self.place(landmarks[0], x, y, self.facing(x, y, 0, 0.0), "Landmark", False)
        for index, angle in enumerate((125.0, 235.0, 95.0, 265.0)[:len(palette["fx"])]):
            fx = palette["fx"][index]
            x, y = self.point(angle, 1150.0, 1230.0)
            actor = ACTORS.spawn_actor_from_class(unreal.NiagaraActor if isinstance(fx["asset"], unreal.NiagaraSystem) else unreal.Emitter, L.vec(x, y, 0.0))
            if isinstance(fx["asset"], unreal.NiagaraSystem):
                actor.get_component_by_class(unreal.NiagaraComponent).set_asset(fx["asset"])
            else:
                actor.get_component_by_class(unreal.ParticleSystemComponent).set_editor_property("template", fx["asset"])
            actor.set_actor_scale3d(L.vec(fx["scale"], fx["scale"], fx["scale"]))
            actor.set_actor_label("%s_Arena_FX_%d" % (self.key, index))
            actor.set_folder_path(L.GENERATED + "/Arena/FX")
        for index, angle in enumerate((125.0, 235.0, 180.0, 80.0, 280.0, 30.0, 330.0)[:len(palette["lights"])]):
            light = palette["lights"][index]
            x, y = self.point(angle, 1150.0, 1230.0)
            actor = ACTORS.spawn_actor_from_class(unreal.PointLight, L.vec(x, y, 260.0))
            component = actor.get_component_by_class(unreal.PointLightComponent)
            component.set_editor_property("light_color", unreal.Color(r=light["color"][0], g=light["color"][1], b=light["color"][2], a=255))
            component.set_editor_property("intensity", light["intensity"])
            component.set_editor_property("attenuation_radius", max(light["radius"], 1200.0))
            component.set_editor_property("cast_shadows", False)
            actor.set_actor_label("%s_Arena_Light_%d" % (self.key, index))
            actor.set_folder_path(L.GENERATED + "/Arena/Lights")
        for index, angle in enumerate((110.0, 250.0)[:len(palette["creatures"])]):
            creature = palette["creatures"][index]
            x, y = self.point(angle, 1700.0, 1800.0)
            actor = ACTORS.spawn_actor_from_class(unreal.SkeletalMeshActor, L.vec(x, y, 0.0), unreal.Rotator(0.0, 0.0, self.facing(x, y, index, 0.0) - 90.0))
            actor.skeletal_mesh_component.set_skinned_asset_and_update(creature["mesh"], True)
            actor.set_actor_scale3d(L.vec(creature["scale"], creature["scale"], creature["scale"]))
            if creature["animation"]:
                actor.skeletal_mesh_component.override_animation_data(creature["animation"], True, True, index * 0.4, 1.0)
            actor.set_actor_label("%s_Arena_Creature_%d" % (self.key, index))
            actor.set_folder_path(L.GENERATED + "/Arena/Creatures")
        entry["placed"] = self.count


def compose_arena(key, camera, palette, entry):
    # Build a new arena from the town's own pieces instead of reusing its layout, then drop what still blocks the battle or camera.
    # 마을 배치를 재사용하지 않고 마을 조각으로 새 전투장을 꾸민 뒤 여전히 전투·카메라를 가리는 것을 뺍니다.
    Composer(key, camera).compose(palette, entry)
    removed = {"battle": 0, "camera": 0}
    clearance_lo = (CLEARANCE_MIN[0] - MARGIN, CLEARANCE_MIN[1] - MARGIN, CLEARANCE_MIN[2])
    clearance_hi = (CLEARANCE_MAX[0] + MARGIN, CLEARANCE_MAX[1] + MARGIN, CLEARANCE_MAX[2])
    for actor in ACTORS.get_all_level_actors():
        if not is_visual(actor):
            continue
        lo, hi = bounds(actor)
        if is_flat(lo, hi) or is_surrounding(lo, hi):
            continue
        if overlap_area(lo, hi, clearance_lo, clearance_hi) > 0.0 and lo[2] < clearance_hi[2] and hi[2] > clearance_lo[2]:
            ACTORS.destroy_actor(actor)
            removed["battle"] += 1
            continue
        padded_lo, padded_hi = (lo[0] - 60.0, lo[1] - 60.0, lo[2]), (hi[0] + 60.0, hi[1] + 60.0, hi[2] + 20.0)
        if any(box_hits_segment(padded_lo, padded_hi, camera["location"], sample) for sample in SAMPLES):
            ACTORS.destroy_actor(actor)
            removed["camera"] += 1
    entry["removed"] = removed


def bake(theme, camera, report):
    town_level = theme.get_editor_property("level").get_path_name().split(".")[0]
    key = town_level.rsplit("/", 1)[1].replace("Town_", "")
    arena_level = ARENA_DIR + "/Arena_" + key
    entry = {"town": town_level, "arena": arena_level}
    report[key] = entry
    if ASSETS.does_asset_exist(arena_level) and not OVERWRITE:
        entry["result"] = "kept existing"
        require(unreal.EditorLoadingAndSavingUtils.load_map(arena_level), "Cannot load " + arena_level)
    else:
        # A new arena starts as a copy of the town for its lighting and terrain; an overwritten one is emptied in place, since a referenced level cannot be deleted.
        # The palette is always read from the town itself, and the town package is never modified.
        # 새 전투장은 조명·지형을 위해 마을 복제로 시작하고, 덮어쓸 전투장은 참조된 레벨을 지울 수 없으므로 그 자리에서 비웁니다.
        # 팔레트는 항상 마을 자체에서 읽으며 마을 패키지는 바꾸지 않습니다.
        if not ASSETS.does_asset_exist(arena_level):
            require(ASSETS.duplicate_asset(town_level, arena_level), "Cannot duplicate " + town_level)
        require(unreal.EditorLoadingAndSavingUtils.load_map(town_level), "Cannot load " + town_level)
        palette = collect_palette(entry, False)
        require(unreal.EditorLoadingAndSavingUtils.load_map(arena_level), "Cannot load " + arena_level)
        collect_palette({}, True)
        compose_arena(key, camera, palette, entry)
        entry["result"] = "baked"
    entry["safety_changes"] = make_scenery_safe(ACTORS.get_all_level_actors())
    if entry["result"] == "baked" or entry["safety_changes"]:
        require(LEVELS.save_current_level(), "Cannot save " + arena_level)
    theme.set_editor_property("combat_level", unreal.load_asset(arena_level))
    require(ASSETS.save_loaded_asset(theme, False), "Cannot save " + theme.get_path_name())


def place_markers():
    # Temporary tile markers for previews; they are never saved.
    # 미리보기용 임시 타일 표식이며 저장하지 않습니다.
    markers = []
    for x, y, height in SAMPLES[::3]:
        marker = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, L.vec(x, y, 5.0))
        marker.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
        marker.set_actor_scale3d(L.vec(1.8, 1.8, 0.05))
        markers.append(marker)
    return markers


def capture(key, camera, entry):
    # Preview from the combat camera and from a low view behind the party, close to the third-person combat camera.
    # 전투 카메라 시점과 3인칭 전투 카메라에 가까운 파티 뒤 낮은 시점의 미리보기를 남깁니다.
    folder = L.ROOT / "Saved/Automation/TownArenas"
    entry["capture"] = L.capture(L.vec(*camera["location"]), camera["rotation"], camera["fov"], folder / (key + ".png"))
    eye = L.vec(GRID_CENTER[0], CLEARANCE_MIN[1] - 500.0, 450.0)
    entry["capture_side"] = L.capture(eye, L.look_rotation(eye, L.vec(GRID_CENTER[0], CLEARANCE_MAX[1] + 600.0, 150.0)), 75.0, folder / (key + "_Side.png"))


class Previewer:
    # Captures need a rendering editor that keeps ticking (-ExecCmds="py ..."): each arena is loaded, then shaders compile for WAIT seconds of ticks before the capture.
    # 캡처는 계속 틱하는 렌더링 에디터(-ExecCmds="py ...")가 필요하며 전투장마다 로드 후 WAIT초 동안 틱하며 셰이더를 컴파일한 뒤 찍습니다.
    WAIT = 45.0

    def __init__(self, camera, report, finish):
        self.camera = camera
        self.report = report
        self.keys = list(report.keys())
        self.finish = finish
        self.elapsed = -1.0
        self.markers = []
        for command in ("Editor.AsyncTextureCompilation 0", "r.TextureStreaming 0"):
            unreal.SystemLibrary.execute_console_command(None, command)
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, delta):
        try:
            if self.elapsed < 0.0:
                if not self.keys:
                    unreal.unregister_slate_post_tick_callback(self.handle)
                    self.finish()
                    return
                require(unreal.EditorLoadingAndSavingUtils.load_map(self.report[self.keys[0]]["arena"]), "Cannot load " + self.keys[0])
                self.markers = place_markers()
                self.elapsed = 0.0
                return
            self.elapsed += delta
            if self.elapsed < self.WAIT:
                return
            key = self.keys.pop(0)
            capture(key, self.camera, self.report[key])
            for marker in self.markers:
                ACTORS.destroy_actor(marker)
            self.elapsed = -1.0
        except Exception as error:
            unreal.unregister_slate_post_tick_callback(self.handle)
            unreal.log_error("Town arena preview failed: " + str(error))
            self.finish()


def main():
    camera = read_core()
    report = {}
    themes = sorted(path.split(".")[0] for path in ASSETS.list_assets(L.THEME_DIR, False))
    for path in themes:
        theme = unreal.load_asset(path)
        if not isinstance(theme, unreal.TownThemeDataAsset) or not theme.get_editor_property("level"):
            continue
        if ONLY and not any(path.endswith("_" + name) for name in ONLY):
            continue
        bake(theme, camera, report)

    def finish():
        unreal.EditorLoadingAndSavingUtils.load_map(CORE)
        unreal.log("Town combat arenas: " + L.write_report("../TownArenas.json", report))
        unreal.log("TOWN_COMBAT_ARENAS_DONE")
        if "-TownArenaQuit" in COMMAND_LINE:
            unreal.SystemLibrary.quit_editor()

    if CAPTURE:
        Previewer(camera, report, finish)
    else:
        finish()

if __name__ == "__main__":
    main()
