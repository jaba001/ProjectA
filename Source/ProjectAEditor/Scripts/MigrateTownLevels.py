import unreal


# One-time move of the three towns authored inside Core/Town into their own streamed levels.
# The actors are moved (not rebuilt), so hand edits survive; each town is re-centred on its own origin.
# Core/Town 안에 제작된 세 마을을 각자의 스트리밍 레벨로 한 번 옮깁니다.
# 액터를 다시 만들지 않고 옮기므로 직접 수정한 내용이 남으며 각 마을은 자기 원점 기준으로 다시 맞춥니다.
TOWN_MAP = "/Game/User_JeHoon/LEVEL/Core/Town"
LEVEL_DIR = "/Game/User_JeHoon/LEVEL/Towns"
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
# (new level, former town origin) in Core/Town; the town row was at Y=40000.
# (새 레벨, Core/Town의 이전 마을 원점)이며 마을 줄은 Y=40000에 있었습니다.
TOWNS = (("Town_WheatField", 0.0), ("Town_HotSpring", 30000.0), ("Town_Lava", -30000.0))
ROW_Y = 40000.0
WORLD_LIGHTING_TAG = "WorldLighting"


def belongs(actor, origin_x):
    if str(actor.get_folder_path()) == "Lighting":
        return False
    location = actor.get_actor_location()
    return abs(location.x - origin_x) < 9000.0 and abs(location.y - ROW_Y) < 9000.0


def migrate():
    world = unreal.EditorLoadingAndSavingUtils.load_map(TOWN_MAP)
    if not world:
        raise RuntimeError("Could not load " + TOWN_MAP)
    moved = {}
    for level_name, origin_x in TOWNS:
        path = LEVEL_DIR + "/" + level_name
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            raise RuntimeError(path + " already exists; migration runs only once")
        actors = [actor for actor in ACTORS.get_all_level_actors() if belongs(actor, origin_x)]
        for actor in actors:
            location = actor.get_actor_location()
            actor.set_actor_location(unreal.Vector(location.x - origin_x, location.y - ROW_Y, location.z), False, False)
        ACTORS.set_selected_level_actors(actors)
        streaming = unreal.EditorLevelUtils.create_new_streaming_level(unreal.LevelStreamingAlwaysLoaded, path, True)
        if not streaming:
            raise RuntimeError("Could not create " + path)
        unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
        unreal.EditorLevelUtils.remove_level_from_world(streaming.get_loaded_level())
        moved[level_name] = len(actors)
    # The persistent sun, sky and fog light only the combat grid now; towns bring their own lighting.
    # 퍼시스턴트 태양·하늘·안개는 이제 전투 그리드만 비추며 마을은 자체 조명을 가집니다.
    tagged = []
    for actor in ACTORS.get_all_level_actors():
        if str(actor.get_folder_path()) == "Lighting" and unreal.Name(WORLD_LIGHTING_TAG) not in actor.tags:
            actor.tags = list(actor.tags) + [unreal.Name(WORLD_LIGHTING_TAG)]
            tagged.append(actor.get_actor_label())
    unreal.EditorLoadingAndSavingUtils.save_map(unreal.EditorLevelLibrary.get_editor_world(), TOWN_MAP)
    return {"moved": moved, "world_lighting": tagged}
