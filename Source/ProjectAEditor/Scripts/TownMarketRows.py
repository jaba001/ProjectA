import TownFronts as fronts
import TownThemeLib as L


# Rear, front, inner and outer shop centres. Leave room for the local landmarks and camera framing.
# 뒷줄과 앞줄의 기준선, 안쪽과 바깥쪽 열을 마을의 장식과 전경 화각에 맞춘다.
ROWS = {
    "WheatField": (1280, -700, 900, 1780),
    "HotSpring": (1220, -810, 1090, 2070),
    "Cyberpunk": (1180, -485, 965, 1930),
    "TurtleShell": (1050, -680, 1020, 2090),
    "Circus": (1090, -710, 1000, 2070),
    "PopupBook": (1220, -710, 1020, 2090),
    "Clockwork": (1190, -700, 945, 1900),
}


def layout(key):
    if key == "WorldTree":
        return [(1240, -992, 175), (1395, -2140, 166), (-581, -2012, 170), (-744, -1015, 184), (1258, 1012, 186), (1303, 2130, 195), (-674, 2060, 193)], (-785, 1030)
    back, front, inner, outer = ROWS.get(key, (1230, -700, 1020, 2000))
    # Keep the original slot order. The inn mirrors the glove shop across the central aisle.
    # 기존 슬롯 순서를 유지하고 앞줄 장갑 상점과 대칭인 자리에 여관을 둔다.
    stalls = [(back, -inner, 180), (back, -outer, 180), (front, -outer, 180), (front, -inner, 180), (back, inner, 180), (back, outer, 180), (front, outer, 180)]
    return stalls, (front - fronts.SHOP_ORIGIN, inner)


def clearance(key, group, x, y):
    # These offsets apply only to plaza scenery. Keep the floor, emblem, gate and residents fixed.
    # 광장 장식에만 여유를 두고 바닥, 문장, 출구와 주민의 위치는 유지한다.
    if group == "Foreground":
        return 0, 455
    if group == "Drifts":
        if x < -900 and y > 1800:
            return 0, 490
        if x > 1400 and y > 1500:
            return -200, -240
    if group == "Garden":
        if x < -910 and y > 1850:
            return 0, 465
        if x < -1180 and y < 1100:
            return 0, -315
        if 1400 < x < 1800:
            return 155, -200
    if group == "Gardens" and x < -1200:
        return -100, -248
    if group == "Street":
        if 620 < x < 1480 and y > 1800:
            return 0, 288
        if x < -1300 and 800 < y < 2250:
            return -55, 440 if y > 1780 else 376
    if group == "Geodes":
        if 900 < x < 1680:
            return 495, -180
        if x < -910 and y > 1500:
            return 0, 510
    if group == "Caravan":
        return -1030, 1040
    if group == "Ore":
        return 420, -218
    if group == "Casks" and x > 1300:
        return 341, -120
    if group == "Caps":
        if x > 1750:
            return 420, 340
        if x > 1200:
            return 335, -270
        if x > 550:
            return -370, 475
        if x < -1600:
            return 0, 480
    if group == "Guard":
        if x < -1260:
            return 100, 1510
        if 1150 < x < 1800 and y > 490:
            return 245, -130
    if group == "Fairground":
        if 1780 < x < 1910:
            return 380, 125
        if 1150 < x < 1240 and y < 1000:
            return 485, 0
        if x < -1340 and y < 1500:
            return -100, 285
    if group == "Underworld" and 1900 < x < 2150:
        return 310, 130
    if (group == "Archives" and key == "MageTower"
            and x < 1500):
        return -90, -145
    if group == "Taxi":
        return -125, 167
    if key == "Cyberpunk" and group == "Lights":
        if x < -1200 and y > 1700:
            return -125, 167
    return 0, 0


def clear_storefronts(key, actors):
    if key == "WheatField":
        return
    for actor in actors:
        folder = str(actor.get_folder_path())
        if not folder.startswith(L.GENERATED + "/"):
            continue
        group = folder.removeprefix(L.GENERATED + "/")
        point = actor.get_actor_location()
        dx, dy = clearance(key, group, point.x, abs(point.y))
        if dx or dy:
            actor.set_actor_location(point + L.vec(dx, dy if point.y > 0 else -dy), False, False)
