import unreal

root = "/Game/User_JeHoon/Town/"
area = root + "Walks"
name = "DA_TownWalks"
path = area + "/" + name
lib = unreal.EditorAssetLibrary
verify = "-VerifyWalks" in unreal.SystemLibrary.get_command_line()
create = not lib.does_asset_exist(path)
replace = "-ReplaceWalks" in unreal.SystemLibrary.get_command_line()
assert not (verify and create)
if create:
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.TownWalkRoutes)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, area, unreal.TownWalkRoutes, factory)
else:
    asset = unreal.load_asset(path)
assert asset
tags = {}
for entry in lib.list_assets(root+"Themes",recursive=False,include_folder=False):
    if "DA_TownTheme_" not in entry:
        continue
    theme = unreal.load_asset(entry)
    tags[theme.get_name().replace("DA_TownTheme_", "")] = theme.get_editor_property("town_tag")
routes = []

def route(group,body,walk,center,radius,speed,rate,yaw,scale,angle,clockwise):
    mesh = unreal.load_asset(body)
    motion = unreal.load_asset(walk)
    assert mesh and motion,body
    assert mesh.get_editor_property("skeleton") == motion.get_editor_property("skeleton"),body
    data = unreal.TownWalkRoute()
    for field, value in dict(towns=[tags[n] for n in sorted(group)],body=mesh,walk=motion,center=unreal.Vector(*center),radius=unreal.Vector2D(*radius),
                             speed=speed,animation_rate=rate,mesh_yaw=yaw,scale=scale,start_angle=angle,clockwise=clockwise).items():
        data.set_editor_property(field,value)
    routes.append(data)

if (create or replace) and not verify:
    # Baked paths keep the shop entrances clear and leave the center of the square free for events.
    # 상점 입구와 사건용 광장 중심을 비워 두도록 산책 경로를 미리 굽습니다.
    def grouped(variants):
        taken=set()
        for kind,keys in variants:
            group = set(keys.split()) if keys else set(tags)-taken
            assert group <= set(tags) and not group.intersection(taken)
            taken.update(group)
            yield kind,group
    people=[("Barbarian/Mesh/SK_Barbarian_Full","OrcTribe Giant GoblinJunk Lava"),("RPG_Knight/Mesh/SK_Knight_Full","Capital KnightFortress Sanctuary DragonBones Colosseum"),
            ("Viking_Ulf/Mesh/SK_Ulf_Full","WhiteOrbit Glacier PirateHarbor SaltLake Outlaw"),("Dwarf/Mesh/SK_Dwarf","")]
    for mesh,group in grouped(people):
        route(group,"/Game/Fantasy_Pack/Characters/"+mesh,"/Game/Fantasy_Pack/Animations/2Without_Weapon/Anim_Walk_Without_Weapon",(-180,0,3),(260,590),113,0.88,-90,1.08,42,True)
    animals=[("Wolf","OrcTribe Glacier Giant DragonBones WhiteOrbit"),("Pig","WheatField HotSpring GoblinJunk Caravan Festival Steam"),
             ("Crow","Skeleton Vampire Witch Abyss Spider Clockwork Cyberpunk ThiefAlley Outlaw"),("Fox","")]
    for kind,group in grouped(animals):
        pack="/Game/AnimalVarietyPack/"+kind
        route(group,pack+"/Meshes/SK_"+kind,pack+"/Animations/ANIM_"+kind+"_Walk",(-180,0,3),(115,322),66,0.94,-90,1.25,160,False)
    asset.set_editor_property("routes",routes)
    assert lib.save_loaded_asset(asset,False)

saved=asset.get_editor_property("routes")
for town,tag in tags.items():
    selections=[r for r in saved if tag in r.get_editor_property("towns")]
    assert len(selections)==2,(town,len(selections))
    for row in selections:
        assert row.get_editor_property('body') and row.get_editor_property('walk') and row.get_editor_property("speed")>0
unreal.log("TownWalksReady %d %d"%(len(tags),len(saved)))
