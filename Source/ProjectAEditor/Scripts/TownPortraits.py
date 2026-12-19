import unreal

import TownResidents as residents
import TownThemeLib as L
from TownThemeLib import require, vec


def frame(building, keeper, look, apply):
    point = building.get_actor_transform().inverse_transform_location(keeper.get_actor_location())
    scale = keeper.get_actor_scale3d().z
    if building.get_editor_property("inn"):
        # Leave the left half of the frame for the service menu.
        # 왼쪽 절반을 여관 메뉴에 내주고 오른쪽에 주인을 배치한다.
        eye = point + vec(249, 22, 157)
        target = point + vec(0, 50, 142)
        fov, exposure = 54, -0.35
    else:
        # Stay inside the display rack. Perched animals lean further forward than humanoids.
        # 진열대 안쪽에서 촬영한다. 발판 위 동물은 사람보다 머리가 앞으로 나온다.
        body = look.body
        height = {"orc": 155, "scrapper": 155, "troll": 176, "dwarf": 174, "golem": 150}.get(body, 162)
        distance, side, drop, fov = 114, 3, 17, 92
        if body in ("orc", "scrapper", "troll"):
            side, drop, fov = 9, 24, 104
        elif body in ("dwarf", "golem", "wolf"):
            drop, fov = 26, 98
        elif body in residents.CATS:
            height, distance, side, fov = 104, 175, 0, 108
        elif body in residents.TURTLES:
            height, distance, side, fov = 75, 175, 0, 103
        # Allow for the crown above the hat socket without shifting the lens away from eye level.
        # 눈높이에서 촬영하되 머리 소켓 위 모자 높이만큼 위쪽 여백을 확보한다.
        headroom = 0
        if look.hat:
            hat = require(unreal.load_asset(residents.WARDROBE + "Hat" + look.hat), look.hat)
            headroom = max(0, hat.get_bounding_box().max.z - 12)
            if body in ("orc", "scrapper"):
                headroom += 10
        face = point + vec(0, 0, height * scale)
        eye = face + vec(distance, side, -drop)
        target = face + vec(0, side, min(headroom, 18) - 20)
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
            look = None
        elif (building.get_editor_property("departure") or building.get_editor_property("quest_giver")
                or building.get_editor_property("village_chief")):
            continue
        else:
            slot = building.get_editor_property("slot_index")
            label = f"{district.key}_Slot{slot}_Keeper"
            look = residents.ROSTERS[district.key][slot + 1]
        keepers = [actor for actor in building.get_editor_property("highlight_actors") if isinstance(actor, unreal.SkeletalMeshActor) and actor.get_actor_label() == label]
        require(len(keepers) == 1, label + " 주인 확인 필요")
        if frame(building, keepers[0], look, apply):
            changed.append(label)
    district.t.report["portraits"] = changed
    return bool(changed)
