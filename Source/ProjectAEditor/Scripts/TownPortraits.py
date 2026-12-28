import TownResidents as residents
import TownThemeLib as L
import unreal
from TownThemeLib import require, vec


def frame(building, keeper, body, apply):
    point = building.get_actor_transform().inverse_transform_location(keeper.get_actor_location())
    scale = keeper.get_actor_scale3d().z
    if building.get_editor_property("inn") and building.get_editor_property("town_tag").export_text() == L.make_tag("Town.Theme.Snow").export_text():
        # Look past the attendant toward the water, leaving the left side for the bath menu.
        # 안내인 너머로 탕을 내려다보고 왼쪽은 입욕 메뉴를 위해 비운다.
        eye = point + vec(252, 98, 214)
        target = point + vec(0, 56, 141)
        fov, exposure = 54, -0.35
    elif building.get_editor_property("inn"):
        # Leave the left half of the frame for the service menu.
        # 왼쪽 절반을 여관 메뉴에 내주고 오른쪽에 주인을 배치한다.
        lift = {"troll": 28, "dwarf": 11, "orc": 9, "scrapInn": -16, "bones": -9}.get(body, 0)
        eye = point + vec(217 + lift, 20, 163 + lift)
        target = point + vec(0, 43 + lift * 0.2, 149 + lift)
        fov, exposure = 54, -0.35
    elif body == "WheatSmith":
        # Stay behind the display axe and frame both the blade and the smith's tool belt.
        # 진열 도끼 안쪽에서 검날과 대장장이 공구 벨트가 함께 보이게 한다.
        eye = point + vec(129, 2, 139 * scale)
        target = point + vec(0, 2, 135 * scale)
        fov, exposure = 84, -1.45
    elif residents.humans.portrait(body):
        # Keep the face between the shop panels with space for shoulders and headgear.
        # 양쪽 상점 메뉴 사이에 얼굴을 두고 어깨와 투구의 여백을 남긴다.
        eye = point + vec(113, 3, 165 * scale)
        target = point + vec(0, 3, 146 * scale)
        fov, exposure = 87, -0.55 if building.get_editor_property("slot_index") == 0 else 0.05
    else:
        # Stay inside the display rack. Perched animals lean further forward than humanoids.
        # 진열대 안쪽에서 촬영한다. 발판 위 동물은 사람보다 머리가 앞으로 나온다.
        height = {"orc": 155, "troll": 176, "dwarf": 174, "golem": 150, "wolf": 176}.get(body, 162)
        distance, side, drop, fov = 114, 3, 17, 92
        if body in residents.CAST:
            height = 162 / residents.CAST[body][2]
            if body in residents.GEAR:
                height, distance, fov = 137 if body == "scrapBrew" else 123, 137, 99
            elif body in residents.DRONES:
                height, distance, fov = 130, 128, 100
            elif body in ("iceGuard", "iceSeer", "iceScout"):
                height, distance, fov = 272, 175, 101
            elif body == "titan":
                height, distance, fov = 181, 142, 100
            elif body in ("skull5", "lich"):
                height, distance, fov = 183 / residents.CAST[body][2], 125, 95
        elif body in ("orc", "troll"):
            height += 22 if body == "orc" else 31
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
    if building.get_editor_property("encounter_site"):
        # Step back to match the enlarged plaza figure.
        # 크게 세운 광장 인물에 맞춰 카메라를 물린다.
        eye.x = point.x + (eye.x - point.x) * residents.HOST_SCALE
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
            body = residents.resident(district.key, 8)
        elif building.get_editor_property("quest_giver"):
            label = district.key + "_QuestNpc"
            body = residents.resident(district.key, 0)
        elif building.get_editor_property("departure") or building.get_editor_property("village_chief"):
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
