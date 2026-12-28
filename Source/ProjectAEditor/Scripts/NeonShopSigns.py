from itertools import pairwise
from math import cos, hypot, sin, tau

import TownArchitecture as kit
from TownArchitecture import block, face, rod


# The order follows the shared town slots, then the inn.
# 공통 마을 슬롯 순서를 따르고 마지막은 여관이다.
SHOPS = (("WEAPONS", "amber"), ("HELMETS", "circuit"), ("JEWELS", "optic"), ("ARMOR", "circuit"), ("GUILD", "circuit"), ("GLOVES", "optic"), ("BOOTS", "amber"), ("INN", "amber"))


# Stroke coordinates run from 0 to 100 inside the face of each letter. Flat corners leave room for the bent tubes.
# 각 글자의 앞면을 0~100으로 나눠 획을 배치하고 꺾인 관이 겹치지 않도록 모서리를 평평하게 둔다.
GLYPHS = {
    "A": [[(0, 100), (0, 23), (28, 0), (72, 0), (100, 23), (100, 100)], [(0, 56), (100, 56)]],
    "B": [[(0, 0), (76, 0), (100, 12), (100, 38), (78, 50), (100, 62), (100, 88), (76, 100), (0, 100), (0, 0)], [(0, 50), (78, 50)]],
    "C": [[(100, 22), (100, 14), (78, 0), (22, 0), (0, 14), (0, 86), (22, 100), (78, 100), (100, 86), (100, 78)]],
    "D": [[(0, 0), (70, 0), (100, 18), (100, 82), (70, 100), (0, 100), (0, 0)]],
    "E": [[(100, 0), (0, 0), (0, 100), (100, 100)], [(0, 49), (83, 49)]],
    "G": [[(100, 19), (100, 12), (77, 0), (23, 0), (0, 12), (0, 88), (23, 100), (77, 100), (100, 88), (100, 53), (48, 53)]],
    "H": [[(0, 0), (0, 100)], [(100, 0), (100, 100)], [(0, 50), (100, 50)]],
    "I": [[(0, 0), (100, 0)], [(50, 0), (50, 100)], [(0, 100), (100, 100)]],
    "J": [[(100, 0), (100, 85), (75, 100), (22, 100), (0, 85), (0, 65)]],
    "L": [[(0, 0), (0, 100), (100, 100)]],
    "M": [[(0, 100), (0, 0), (12, 0), (50, 55), (88, 0), (100, 0), (100, 100)]],
    "N": [[(0, 100), (0, 0), (9, 0), (91, 100), (100, 100), (100, 0)]],
    "O": [[(22, 0), (78, 0), (100, 13), (100, 87), (78, 100), (22, 100), (0, 87), (0, 13), (22, 0)]],
    "P": [[(0, 100), (0, 0), (76, 0), (100, 12), (100, 43), (76, 55), (0, 55)]],
    "R": [[(0, 100), (0, 0), (76, 0), (100, 12), (100, 40), (76, 52), (0, 52)], [(43, 52), (100, 100)]],
    "S": [[(100, 13), (78, 0), (22, 0), (0, 12), (0, 38), (22, 50), (78, 50), (100, 62), (100, 88), (78, 100), (22, 100), (0, 87)]],
    "T": [[(0, 0), (100, 0)], [(50, 0), (50, 100)]],
    "U": [[(0, 0), (0, 86), (22, 100), (78, 100), (100, 86), (100, 0)]],
    "V": [[(0, 0), (0, 31), (42, 100), (58, 100), (100, 31), (100, 0)]],
    "W": [[(0, 0), (0, 100), (12, 100), (50, 45), (88, 100), (100, 100), (100, 0)]],
    "Y": [[(0, 0), (0, 20), (50, 53), (100, 20), (100, 0)], [(50, 53), (50, 100)]],
}
WIDTHS = {"E": 0.85, "I": 0.58, "J": 0.84, "L": 0.8, "M": 1.25, "W": 1.3}


# Join the octagonal glass sections at the angle bisector so the lit centreline continues around each bend.
# 팔각 유리관 단면을 모서리의 각도 이등분선에서 이어 꺾인 획의 밝은 중심선이 끊기지 않게 한다.
def tube(points, x, radius, color):
    normals = []
    for (u, v), (a, b) in pairwise(points):
        length = hypot(a - u, b - v)
        normals.append(((b - v) / length, (u - a) / length))
    closed = points[0] == points[-1]
    rings = []
    for i, (u, v) in enumerate(points[:-1] if closed else points):
        a, b = normals[i - 1] if closed or i else normals[0]
        c, d = normals[min(i, len(normals) - 1)]
        miter = radius / (1 + a * c + b * d)
        ring = []
        for j in range(8):
            angle = tau * (j - 0.5) / 8
            k = miter * sin(angle)
            ring.append((x + radius * cos(angle), -u - k * (a + c), -v - k * (b + d)))
        rings.append(ring)
    if closed:
        rings.append(rings[0])
    else:
        face(rings[0][::-1], color)
        face(rings[-1], color)
    for first, second in pairwise(rings):
        for i, shade in enumerate((1, 1, 1, 0.48, 0.2, 0.2, 0.2, 0.48)):
            face([first[i - 1], first[i], second[i], second[i - 1]], color + "Core" if i == 1 else color, shade)


def letter(char, u, z, width, height, front, radius, color):
    # Local +X faces the street. Screen right follows -Y and the glyph drawing axis points down.
    # 로컬 +X가 길을 향하며 화면 오른쪽은 -Y, 글자 도안의 세로축은 아래 방향이다.
    x = front - radius * cos(tau / 16)
    for i, stroke in enumerate(GLYPHS[char]):
        points = [(u + (a - 50) * width / 100, -z + (b - 50) * height / 100) for a, b in stroke]
        tube(points, x - 0.07 * i, radius, color)


def plate(width, height, depth, bevel, color):
    def ring(x, inset):
        w = width / 2 - inset
        h = height - inset
        b = bevel - 0.45 * inset
        outline = [(-w + b, inset), (-w, inset + b), (-w, h - b), (-w + b, h), (w - b, h), (w, h - b), (w, inset + b), (w - b, inset)]
        return [(x, -u, z) for u, z in outline]

    previous = ring(-depth, 0)
    face(previous[::-1], "signSteel")
    for x, inset, mat in ((depth - 4, 0, "signSteel"), (depth - 2, 2, "signEdge"), (depth - 2, 5, "signSteel"), (depth - 2, 7, color), (depth - 3, 8, "signEdge")):
        current = ring(x, inset)
        kit.connect(previous, current, mat, start=1)
        previous = current
    face(previous, "signMatte")


def lightbox(text, color):
    plate(235, 106, 11, 10, color)
    # Fix the clear space between tubes and fit each word to the existing sign and its click volume.
    # 네온관 사이를 띄우고 기존 간판과 클릭 범위 안에 단어별로 글자 폭을 맞춘다.
    weights = [WIDTHS.get(char, 1) for char in text]
    gap = 11 if len(text) > 5 else 14
    width = min(43, (197 - (len(text) - 1) * gap) / sum(weights))
    height = min(62, width * 2.8)
    radius = min(3.55, width * 0.15)
    cursor = -(width * sum(weights) + gap * (len(text) - 1)) / 2
    for char, weight in zip(text, weights):
        span = width * weight
        letter(char, cursor + span / 2, 53, span, height, 15, radius, color)
        cursor += span + gap
    for side in (-1, 1):
        y = 104 * side
        for z in (15, 91):
            rod("signEdge", (8, y, z), (10, y, z), 2.2, n=6)
        if len(text) <= 3:
            for z in (40, 52, 64):
                block(color, 9, side * 96, z - 1.7, 2.6, 7, 3.4)
        block("signSteel", -12, 84 * side, 10, 6, 14, 86, 2)


def marquee():
    plate(220, 960, 24, 20, "optic")
    # Keep the last letter above the streetlight in the town overview.
    # 마을 전경에서 마지막 글자가 가로등 위에 보이도록 여백을 둔다.
    for word, top, color in (("NEON", 875, "circuit"), ("CITY", 519, "optic")):
        for index, char in enumerate(word):
            letter(char, 0, top - index * 82, 46 if char == "I" else 78, 56, 36, 6.5, color)
    for z in (104, 150, 196):
        tube([(-44, -z), (0, 21 - z), (44, -z)], 32, 4, "optic")
    for side in (-1, 1):
        for z in (40, 931):
            for j in range(3):
                block("circuit" if z > 480 else "optic", 23, side * (28 + j * 21), z - 4, 5, 13, 8)
        for z in (64, 277, 480, 683, 896):
            block("signSteel", -30, side * 66, z - 13, 12, 38, 26, 3)
        for z in (396, 574, 752):
            block("signEdge", 22, side * 62, z - 1.5, 3, 68, 3)
        for z in (160, 348, 566, 754):
            block("circuit" if z > 480 else "optic", 22, side * 94, z, 3, 3.5, 153)


def bull_emblem():
    # Double scythes echo the horns and paired blades of the mechanical bull on the turntable.
    # 정비대 위 기계 황소의 뿔과 양팔 칼날을 두 겹의 곡선으로 그린다.
    plate(460, 360, 20, 41, "optic")
    for s in (-1, 1):
        block("signSteel", -36, 124 * s, -328, 30, 33, 682, 5)
        block("signEdge", -28, 124 * s, -224, 32, 40, 35, 6)
        block("optic", -17, 124 * s, -165, 9, 12, 164)
        for j in range(3):
            block("amber", 21, (146 + 21 * j) * s, 52, 4, 9, 11 + j * 9)
        horn = [(76, 228), (121, 231), (161, 257), (188, 303), (192, 277), (184, 233), (148, 195), (98, 179)]
        jaw = [(88, 199), (67, 129), (44, 109), (47, 74), (22, 42), (0, 42)]
        blade = [(135, 155), (111, 106), (65, 63), (101, 136), (135, 155)]
        eye = [(62, 177), (31, 158), (54, 155)]
        for path, radius, color in ((horn, 9, "optic"), (jaw, 7, "circuit"), (blade, 5, "optic"), (eye, 6, "amber")):
            tube([(a * s, -b) for a, b in path], 33, radius, color)
        tube([(s * 14, -79), (s * 27, -87)], 31, 6, "amber")
    tube([(-89, -208), (-49, -259), (49, -259), (89, -208)], 32, 7, "circuit")
    tube([(19, -238), (-10, -201), (10, -201), (-13, -160)], 30, 4, "amber")


def charging_bay():
    # Recessed contacts, segmented guidance lights and hazard paint mark the two vehicle bays.
    # 매립 접점과 유도등, 사선 도색으로 차량 충전 구역 두 곳을 표시한다.
    block("signSteel", 0, 0, -11, 828, 443, 11, 4)
    for x in range(-3, 4):
        block("signGlass", x * 111, 0, 0, 108, 380, 2, 1)
        for s in (-1, 1):
            block("signEdge", x * 111, s * 139, 2, 99, 3, 1)
            block("gold", x * 111, s * 206, 0, 109, 12, 2)
    for s in (-1, 1):
        block("circuit", 0, s * 171, 2, 265, 5, 2)
        for i in range(-4, 5):
            block("amber" if abs(i) == 4 else "gold", s * 382, i * 38, 2, 43, 16, 2, angle=0.48 * s)
        for x in (-268, 268):
            block("amber", x, s * 176, 2, 114, 9, 2)
    kit.band(107, 113, 3, "circuit", 24, joint=0.022)
    kit.band(119, 133, 3, "signEdge", 32)
    for i in range(3):
        for s in (-1, 1):
            block("amber", i * 39 - 39, 21 * s, 3, 14, 57, 2, angle=s * 0.49)


def generate():
    kit.WORK.mkdir(parents=True, exist_ok=True)
    kit.PALETTE.update({
        "signMatte": ("080f21", 0.04, 0.76), "signGlass": ("080f21", 0.16, 0.24), "signSteel": ("26314a", 0.61, 0.39), "signEdge": ("657d9b", 0.68, 0.3),
        "amberCore": ("ffdaa0", 0, 0.18, 1), "circuitCore": ("b6ffff", 0, 0.18, 1), "opticCore": ("ffb0df", 0, 0.18, 1),
    })
    for index, shop in enumerate(SHOPS):
        lightbox(*shop)
        yield kit.save("ArcadeSign" + str(index))
    marquee()
    yield kit.save("ArcadeMarquee")
    bull_emblem()
    yield kit.save("ArcadeBull")
    charging_bay()
    yield kit.save("ArcadeBay")
