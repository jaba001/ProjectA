import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/dieselpunk/Geometries/KB3D_DPK_"
PROP = PACK + "Prop"
PLANT = PACK + "BldgSMRefinery_A_"
STACK = PROP + "LargeChimney_D_Main"
FLUE = PROP + "MediumChimney_G_Main"
LAMP = PROP + "Lamp_E_Main"
POLE = PROP + "ElectricalPole_D_Main"
KIOSK = PACK + "BldgMDHotelNoir_A_NewsStandA"
SHELTER = PROP + "BusStop_A_Main"
BOOTH = PROP + "PhoneBooth_A_Main"
BARREL = PROP + "Barrel_A_Main"
DRUMS = PROP + "Barrel_F_Main"
CRATE = PROP + "WoodenCrate_A_Main"
PALLET = PROP + "Pallet_A_Main"
OIL = PROP + "OilWasteStorage_A_Main"
TANK = PROP + "Tank_I_Main"
PIPES = PROP + "Pipes_G_Main"
SIGNS = [PROP + "Billboard_B_Main", PROP + "Billboard_E_Main"]
TRAM = PACK + "VehicleTramCar_A_Main"
SPHERE = PLANT + "TankTowerA"
WORKS = PLANT + "BuildingB"
ROW = PACK + "BldgSMFactoryApartments_A_BuildingA"
SMOKE = "/Game/Wild_West/VFX/Niagara/NS_Chimney_Smoke"
STEAM = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"
RUST = "/Game/dieselpunk/Textures/KB3D_DPK_MetalIndustrialFloor_basecolor"
CUBE = "/Engine/BasicShapes/Cube"
AMBER = (255, 158, 78)

# Soot browns the daylight while sodium lamps burn all day.
# 매연이 햇빛을 갈색으로 물들이고 주황 전등은 낮에도 켜져 있다.
LOOK = {"sky": (4.4, (255, 206, 160), (0.23, 0.18, 0.14), -34, 46), "exposure": 0.80, "saturation": 0.80, "fog_density": 0.13, "fog_falloff": 0.09, "fog_start": 4700}
OVERVIEW = ((-5060, 0, 4060), (1000, 0, 700), 60)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [BARREL, CRATE, DRUMS]
SHOP_LIGHTS = ((548, 62, 196, 40, 412, (255, 204, 150)), (300, -150, 236, 26, 460, AMBER))

# Two works stand on the near side, a terrace faces the camera beyond the tram line, and the last tram waits on the right.
# 앞쪽에 공장 두 채, 선로 너머에 정면을 보는 상가 줄이 서고 오른쪽 정류장에는 막차가 기다린다.
RAIL = 1560
LAYOUT = ([(-420, -1850, 146), (680, -2380, 150), (2860, -2050, 168), (3000, -800, 177), (3000, 480, 184), (2880, 1720, 192), (220, 2380, 214)], (-360, 1300))
EXIT = (RAIL + 40, 2850, 200)
QUEST = (-120, -480, 184)

# Each building gives its front axis, footprint depth and width, height and scale. All are centred on their own pivot.
# 건물마다 정면 축과 깊이, 너비, 높이, 배율을 적는다. 모두 피벗이 중심에 있다.
HOUSES = {
    "motel": (PACK + "BldgSMAceMotel_A_BuildingA", 180, 530, 927, 655, 0.74),
    "works": (PLANT + "BuildingC", 90, 1286, 712, 626, 0.88),
    "office": (PLANT + "BuildingC", -90, 1286, 712, 626, 0.88),
    "mill": (PLANT + "BuildingA", 180, 670, 1218, 727, 0.62),
    "row": (PACK + "BldgSMApartments_A_BuildingA", 90, 1673, 924, 703, 0.70),
}
FRONTS = ("motel", "row", "mill", "works", "office", "motel", "mill", "motel")


def half(slot):
    height = HOUSES[FRONTS[slot]][4] * HOUSES[FRONTS[slot]][5]
    return (303 if slot == 7 else 438, 306, height / 2)


def raise_house(b, name, reach, z=-10):
    path, angle, depth, width, height, scale = HOUSES[name]
    b.part(path, reach - depth * scale / 2, 0, z, (scale, scale, scale), angle)
    return z + height * scale


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    inn = slot == 7
    name = FRONTS[slot]
    reach = 190 if inn else 316
    top = raise_house(b, name, reach)
    # A smoking flue and rusted tanks turn every shop into a small factory.
    # 연기 나는 굴뚝과 녹슨 탱크로 상점마다 작은 공장처럼 꾸민다.
    side = 210 if slot % 2 else -210
    b.part(FLUE, reach - 330, side, top - 160, (0.62, 0.62, 0.52))
    d.t.fx(SMOKE, *d.t.offset(*location, reach - 330, side), top + 310, 0.9)
    for s in (-1, 1):
        b.part((TANK, DRUMS, PALLET)[(slot + (s > 0)) % 3], reach - 40, s * 404, -14, (1, 1, 1), 90 * s)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        return b.actors
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [HOUSES[FRONTS[slot]][0]])


def prepare():
    pieces.seal("Steam")


def iron():
    return L.ground_instance("MI_SteamRail", RUST, (0.17, 0.15, 0.14), 500, 0.6, 0.42)


def slab(d, x, y, length, width, top, material, folder="Tramway"):
    d.place(CUBE, x, y, 0, stretch=(length / 100, width / 100, 0.6), z=top - 60, folder=folder, material=material)


def gateway(d):
    # The last tram out of the city is the way to leave town.
    # 도시를 떠나는 막차가 출구다.
    b = pieces.Builder(d, EXIT, "Waygate")
    b.actors.append(d.place(TRAM, RAIL, EXIT[1], 0, 0.8, z=8, folder="Waygate"))
    b.actors.append(d.place(SHELTER, RAIL - 420, EXIT[1] - 330, 90, 0.9, z=-10, folder="Waygate"))
    return b.actors


def tramway(d):
    bed = L.ground_instance("MI_SteamTrackBed", "/Game/dieselpunk/Textures/KB3D_DPK_PanelFloorDirty_basecolor", (0.42, 0.38, 0.35), 420, 0.8, 0.9)
    slab(d, RAIL, 0, 520, 13000, 2, bed)
    for s in (-1, 1):
        slab(d, RAIL + s * 86, 0, 16, 13000, 11, iron())
        slab(d, RAIL + s * 268, 0, 26, 13000, 9, iron())
    for y in (-4600, -3100, -1550, 0, 1600, 3700):
        d.place(POLE, RAIL + 330, y, 0, 0.9, z=-14, folder="Tramway")
    for s in (-1, 1):
        d.place(CUBE, RAIL + s * 86, 0, 0, stretch=(0.03, 130, 0.03), z=705, folder="Tramway", material=iron())


def refinery(d):
    # Spherical tanks, brick stacks and pipe racks rise together as one refinery behind the terrace.
    # 상가 뒤로 구형 탱크와 벽돌 굴뚝, 배관이 한 덩어리의 정유소로 솟는다.
    for path, x, y, yaw, scale in ((SPHERE, 4300, -500, 0, 0.92), (SPHERE, 4500, 700, 40, 0.80), (WORKS, 4500, 1800, 90, 0.62), (WORKS, 4350, -1700, -90, 0.56)):
        d.place(path, x, y, yaw, scale, z=-20, folder="Landmark")
    for x, y, scale in ((5000, 100, 0.94), (4900, -1100, 0.80), (5100, 1350, 0.86)):
        d.place(STACK, x, y, 0, scale, z=-20, folder="Landmark")
        d.t.fx(SMOKE, x, y, 2520 * scale, 3.2)
    for y in (-900, 900):
        d.place(PIPES, 3900, y, 90, 1.0, z=260, folder="Landmark")
        d.light(3760, y, 620, 190, 1700, AMBER)
    for x, y, yaw, scale in ((3900, -3500, 200, 0.80), (2500, -4000, 236, 0.74), (4100, 3300, 160, 0.80), (2600, 4300, 120, 0.76), (-300, -3900, 270, 0.72), (600, 4100, 90, 0.72)):
        d.place(ROW, x, y, yaw - 90, scale, z=-20, folder="Skyline")
    for i in range(9):
        # More works fade into the smog, so the city has no edge.
        # 공장 건물이 매연 속으로 이어져 도시의 끝이 보이지 않는다.
        x, y = 6300 + 520 * (i % 3), -5600 + i * 1400
        d.place(ROW, x, y, 90 * (i % 2), 1.0, z=-20, folder="Skyline")
        d.place(STACK, x + 700, y + 620, 0, 0.7, z=-20, folder="Skyline")
    for x, y in ((3400, -3000), (3600, 2700), (300, -3500)):
        d.place(FLUE, x, y, 0, 1.5, z=-20, folder="Skyline")
        d.t.fx(SMOKE, x, y, 1330, 1.8)


def yard(d):
    rng = d.rng
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 3, "Inlay")
    for x, y in ((700, -900), (900, 900), (-700, 420), (2150, -1500), (2150, 1100), (-900, -900)):
        if not d.in_shop_view(x, y, 90):
            # The pack lamp is a pendant, so it hangs from a short pole.
            # 팩 전등은 매다는 형태라 짧은 전신주에 건다.
            d.place(POLE, x, y, 0, 0.5, z=-14, folder="Lamps")
            d.place(LAMP, x + 52, y, 0, 0.5, z=214, folder="Lamps")
            d.light(x + 52, y, 236, 74, 880, AMBER)
    d.place(KIOSK, 820, 1500, 200, 0.9, z=-14, folder="Props")
    d.place(BOOTH, 1060, -1250, 160, 0.9, z=-14, folder="Props")
    d.place(OIL, -900, -2700, 40, 1.0, z=-14, folder="Props")
    for i, (x, y, yaw) in enumerate(((3640, -1450, 180), (3700, 1130, 180))):
        d.place(SIGNS[i], x, y, yaw + 90, 1.1, z=560, folder="Skyline")
    for i in range(34):
        x, y = rng.uniform(-1100, 3300), rng.choice((-1, 1)) * rng.uniform(700, 3000)
        if abs(x - RAIL) > 420:
            d.place(rng.choice((BARREL, DRUMS, CRATE, PALLET)), x, y, rng.randrange(360), z=-14, folder="Market")
    for x, y in ((1230, -500), (1890, 900), (300, 700), (2300, -300)):
        d.t.fx(STEAM, x, y, 4, 1.0)


def compose(d):
    d.t.ground(L.ground_instance("MI_SteamPaving", "/Game/dieselpunk/Textures/KB3D_DPK_PanelFloorDirtyB_basecolor", (0.70, 0.64, 0.58), 1100, 0.8, 0.82), 60000, -14)
    tramway(d)
    refinery(d)
    yard(d)
