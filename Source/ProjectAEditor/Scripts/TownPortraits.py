import unreal

import TownResidents as residents
import TownThemeLib as L
from TownThemeLib import require, vec


def frame(building, keeper, body, apply):
    point = building.get_actor_transform().inverse_transform_location(keeper.get_actor_location())
    scale = keeper.get_actor_scale3d().z
    if building.get_editor_property("inn"):
        # Leave the left half of the frame for the service menu.
        # 왼쪽 절반을 여관 메뉴에 내주고 오른쪽에 주인을 배치한다.
        top = keeper.skeletal_mesh_component.get_skinned_asset().get_bounds().box_extent.z * 2 * scale
        margin = max(top - 204, 0)
        eye = point + vec(249 + margin, 22, 157)
        target = point + vec(0, 50, 142 + margin * 0.55)
        fov, exposure = 54, -0.35
    elif body in residents.PATTERNS:
        # Keep handheld tools inside the gap between the two menus and leave room for the tallest hat.
        # 양쪽 메뉴 사이에 손의 도구가 들어오게 하고 가장 높은 모자까지 여백을 확보한다.
        top = residents.assets(body)[0].get_bounds().box_extent.z * 2 * scale
        eye = point + vec(139, 0, 151 * scale)
        target = point + vec(0, 0, (top + 76 * scale) / 2)
        fov, exposure = 100, -0.65
    else:
        # Stay inside the display rack. Perched animals lean further forward than humanoids.
        # 진열대 안쪽에서 촬영한다. 발판 위 동물은 사람보다 머리가 앞으로 나온다.
        height = {"orc": 155, "troll": 176, "dwarf": 174, "golem": 150}.get(body, 162)
        distance, side, drop, fov = 114, 3, 17, 92
        if body in ("orc", "troll"):
            side, drop, fov = 9, 24, 104
        elif body in ("dwarf", "golem", "wolf"):
            drop, fov = 26, 98
        elif body in residents.CATS:
            height, distance, side, fov = 104, 175, 0, 108
        elif body in residents.TURTLES:
            height, distance, side, fov = 75, 175, 0, 103
        face = point + vec(0, 0, height * scale)
        eye = face + vec(distance, side, -drop)
        target = face + vec(0, side, -20)
        exposure = -0.55 if building.get_editor_property("slot_index") == 0 else 0.2
    rotation = L.look_rotation(eye, target)
    camera = require(building.get_component_by_class(unreal.CameraComponent), building.get_actor_label() + " 카메라 누락")
    settings = camera.get_editor_property("post_process_settings")
    if (camera.get_editor_property("relative_location").is_near_equal(eye, 0.01)
            and camera.get_editor_property("relative_rotation").is_near_equal(rotation, 0.01)
            and abs(camera.field_of_view - fov) < 0.01
            and settings.get_editor_property("override_auto_exposure_bias")
            and abs(settings.get_editor_property("auto_exposure_bias") - exposure) < 0.01):
        return False
    if apply:
        camera.set_relative_location(eye, False, False)
        camera.set_relative_rotation(rotation, False, False)
        camera.set_editor_property("field_of_view", fov)
        settings.set_editor_property("override_auto_exposure_bias", True)
        settings.set_editor_property("auto_exposure_bias", exposure)
        camera.set_editor_property("post_process_settings", settings)
    return True


def update(district, apply):
    changed = []
    for building in L.ACTORS.get_all_level_actors():
        if not isinstance(building, unreal.TownBuilding):
            continue
        if building.get_editor_property("inn"):
            label = district.key + "_Inn_Npc"
            body = None
        elif (building.get_editor_property("departure") or building.get_editor_property("quest_giver")
                or building.get_editor_property("village_chief")):
            continue
        else:
            slot = building.get_editor_property("slot_index")
            label = f"{district.key}_Slot{slot}_Keeper"
            body = residents.ROSTERS[district.key][slot + 1]
        keepers = [actor for actor in building.get_editor_property("highlight_actors") if isinstance(actor, unreal.SkeletalMeshActor) and actor.get_actor_label() == label]
        require(len(keepers) == 1, label + " 주인 확인 필요")
        if frame(building, keepers[0], body, apply):
            changed.append(label)
    district.t.report["portraits"] = changed
    return bool(changed)
