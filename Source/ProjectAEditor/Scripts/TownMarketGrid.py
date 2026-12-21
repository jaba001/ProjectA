from TownFronts import SHOP_ORIGIN


# The gate and bridge share the central avenue. Each row leaves two lanes between its four lots.
# 성문과 다리를 잇는 중앙로 양쪽에 두 필지씩 두고 필지 사이로 골목을 낸다.
TOWNS = ("WheatField", "HotSpring")
BACK, FRONT = 1280, -740
INNER, OUTER = 1020, 2150
CROSSING = 110
STALLS = [(BACK, -INNER, 180), (BACK, -OUTER, 180), (FRONT, -OUTER, 180), (FRONT, -INNER, 180), (BACK, INNER, 180), (BACK, OUTER, 180), (FRONT, OUTER, 180)]
LODGE = (FRONT - SHOP_ORIGIN, INNER)
BATH_OFFSET = 70
BATH = (LODGE[0] - BATH_OFFSET, INNER)
QUEST = (-60, -414, 180)
CHIEF = (-60, 414)
LAMPS = [(CROSSING + x, y) for x in (-545, 545) for y in (-568, 568)]
OVERVIEW = ((-7800, 0, 8150), (15, 0, 528), 34)
COURTS = {"WheatField": "Keep", "HotSpring": "Sect"}


def roads(district):
    # Recess the edging and side lanes below the cross street so adjoining stones never share a surface.
    # 길 테두리와 골목을 가로 장터길보다 낮춰 교차점의 포석 면이 겹치지 않게 한다.
    warm = district.key == "WheatField"
    street, edge = ("Cream", "Slate") if warm else ("Slate", "Cream")

    def run(x, y, yaw, width, length, z):
        for material, span, height in ((edge, width + 42, z - 1.6), (street, width, z)):
            district.place("Paving" + material, x, y, yaw, z=height, stretch=(span / 1200, length / 1200, 1), folder="MarketRoads", shadow=False)

    # Tuck the staggered ends under the square and leave straight edges at the walls.
    # 어긋난 포석 끝은 광장 아래로 넣고 외벽 쪽 끝은 반듯하게 맞춘다.
    for sign in (-1, 1):
        run(CROSSING, sign * 1700, 180 if sign > 0 else 0, 408, 2480, -3)
        run(sign * 1090, 0, 90 * sign, 520, 1360, -4)
        for side in (-1, 1):
            run((sign * 1760 + CROSSING) / 2, side * (INNER + OUTER) / 2, 90 * sign, 178, 1760 - sign * CROSSING, -7)


def square(district):
    roads(district)
    district.place("Court" + COURTS[district.key], CROSSING, 0, 0, 0.60, 0, "Inlay")
    district.place("Seal" + district.key, CROSSING, 0, 0, 0.67, 2.1, "Inlay")
