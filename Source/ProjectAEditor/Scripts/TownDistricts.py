import NeonMarket as neon
import TownThemeLib as L
import unreal

# Shop halls and sky. X marks a town-specific guild house among the local workshops.
# 점포 건물과 하늘이다. X는 지역 공방 사이에 섞는 마을 전용 길드 건물이다.
DISTRICTS = {
    "TurtleShell": ("XIXGXHX", "clear"),
    "PopupBook": ("XXXXXXX", "gold"),
    "Cyberpunk": ("XXXXXXX", "neon"),
}
AWNINGS = {"TurtleShell": ("Sea", "Indigo"), "PopupBook": ("Ruby", "Indigo")}
GATES = {"TurtleShell": "SeaTurtle", "PopupBook": "Cutout", "WorldTree": "Bower", "Cyberpunk": "NeonGate"}
BARREL = L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02"
BOOK = L.DUNGEON + "/small_deco/SM_PROP_book_dungeon_0"


def waterfront(d):
    for j in range(4):
        d.place("Pier", (j - 1.5) * 442, 0, 0, 0.37, -8, "Harbor")
    d.light(1026, 253, 741, 121, 1261, (157, 232, 255))
    for s in (-1, 1):
        d.place("Sail", 3310, s * 2419, 168, 1.15, -643, "Harbor")
        d.place("Sail", 4703, s * 1226, 219, 0.75, -642, "Harbor")
        d.place("Bridge", 1798, s * 1174, s * 40, 0.64, -35, "Harbor")
        for j in range(3):
            d.place(BARREL, 1472 + j * 88, s * (578 + 71 * j), j * 29, height=117, z=-12, folder="Casks")
            d.place(L.KOBO + f"/SM-Palm/SM-Palm-0{[1, 3, 5][j]}", 577 - j * 878, s * 2561, j * 87, height=1028 - j * 85, z=-31, folder="Shore")
        d.t.creature("eagle", *d.point(1445, s * 1461), d.turn + 237, 1.42, 731)


def spin(actor, roll=0, yaw=0):
    # Instance components retain their local axes and rates in the level without a runtime spawner.
    # 액터별 컴포넌트에 로컬 회전축과 속도를 저장해 런타임 생성 없이 동작시킨다.
    actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    actor.static_mesh_component.set_collision_profile_name("NoCollision")
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = subsystem.k2_gather_subobject_data_for_instance(actor)[0]
    _, reason = subsystem.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.RotatingMovementComponent))
    rotor = L.require(actor.get_component_by_class(unreal.RotatingMovementComponent), str(reason))
    rotor.set_editor_property("rotation_rate", unreal.Rotator(roll, 0, yaw))
    rotor.set_editor_property("rotation_in_local_space", True)


def ground(d):
    surface, depth, base, scale, folder = ("Tidal", -594, "Carapace", 0.76, "Harbor") if d.key == "TurtleShell" else ("Cinder", -321, "Folio", 0.66, "Binding")
    path = L.MATERIAL_DIR + "/MI_" + surface
    d.t.ground(L.require(unreal.load_asset(path), path), 50000, depth)
    d.place(base, 0, 0, 0, scale if d.battle else 1, folder=folder)
    d.place("Plaza" + d.key, 0, 0, 0, 1 if d.battle else 0.89, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.12 if d.battle else 1, 2.11, "Inlay")


def library(d):
    for s in (-1, 1):
        d.place("Cutout", 3396, s * 2079, 180 + s * 28, 1.28, -325, "Archives")
        d.place(BOOK + "2", 3146, s * 2214, 125, size=2441, z=-324, folder="Library")
        for i in range(4):
            d.place(BOOK + str(1 + i % 3), 1154, s * 463, 29 * i, size=142, z=30 * i - 7, folder="Archives")


def gateway(d):
    if d.key == "TurtleShell":
        return d.place(GATES[d.key], 2028, 0, 155, 1.18, -207, "Waygate")
    return d.place(GATES[d.key], 1681 if d.battle else 1775, 0, 180, 1.03, -11, "Waygate")


def compose(d):
    if d.key == "Cyberpunk":
        neon.compose(d)
        return
    ground(d)
    if d.battle:
        gateway(d)
        for s in (-1, 1):
            for i, (x, y) in enumerate([(1553, 1133), (546, 1785), (-691, 1791)]):
                d.place("House" + d.key, x, s * y, 179 + s * (39 + i * 33), 0.91, -38, "Street")
            d.place("Parapet", 78, s * 1242, 0, z=-13, folder="Gallery")
    harbor = d.key == "TurtleShell"
    if harbor:
        waterfront(d)
    else:
        library(d)
    posts = [(-420, 987), (414, 987), (1152, 476)] if d.battle else [(-1418, 412), (895, 423)]
    for s in (-1, 1):
        for x, y in posts:
            d.place("Beacon", x, s * y, 0, 0.75, -14, "Lights")
            d.light(x, s * y, 157, 16, 370)
        if not d.battle:
            for i, (x, y) in enumerate([(-1602, 1500), (260, 2450), (1152, 2260)]):
                for j in range(3):
                    prop = BARREL if harbor else BOOK + str(1 + j)
                    d.place(prop, x + d.rng.randint(-109, 109), s * y + d.rng.randint(-126, 126), i * 63 + 25 * j, size=186 + 47 * j, z=-13, folder="Street")
