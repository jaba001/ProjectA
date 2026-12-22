from itertools import pairwise
from math import cos, hypot, sin, tau

import TownArchitecture as kit
from TownArchitecture import block, face, rod


SHOPS = (("무기", "amber"), ("투구", "circuit"), ("장신구", "optic"), ("갑옷", "circuit"), ("물약", "circuit"), ("장갑", "optic"), ("신발", "amber"), ("여관", "amber"))


def oval(x, y, w, h):
    points = [(x + w * cos(i * tau / 20), y + h * sin(i * tau / 20)) for i in range(20)]
    return points + points[:1]


# Letter paths use a 100-unit square viewed from the front. Repeated endpoints form a closed tube.
# 글자마다 정면 기준 100칸 정사각형 안에 획을 배치한다. 처음과 끝이 같으면 고리로 연결한다.
VOWEL_U = [[(6, 68), (94, 68)], [(50, 68), (50, 94)]]
IEUNG = oval(50, 21, 29, 15)
VOWEL_O = [[(50, 46), (50, 58)], [(6, 58), (94, 58)]]
VOWEL_I = [(88, 7), (88, 93)]
BIEUP = [(9, 8), (9, 46), (51, 46), (51, 8)]
VOWEL_A = [[(74, 6), (74, 49)], [(74, 26), (94, 26)]]
GLYPHS = {
    "무": [[(14, 9), (86, 9), (86, 48), (14, 48), (14, 9)], *VOWEL_U],
    "기": [[(8, 14), (56, 14), (56, 39), (48, 61), (30, 78), (8, 87)], VOWEL_I],
    "투": [[(86, 9), (14, 9), (14, 49), (86, 49)], [(14, 29), (83, 29)], *VOWEL_U],
    "구": [[(14, 10), (85, 10), (85, 31), (79, 53)], *VOWEL_U],
    "장": [[(7, 9), (55, 9)], [(31, 9), (31, 21), (24, 35), (6, 49)], [(30, 25), (53, 46)], [(74, 6), (74, 51)], [(74, 26), (94, 26)], oval(51, 77, 32, 16)],
    "신": [[(33, 7), (33, 23), (26, 39), (7, 56)], [(32, 26), (43, 42), (59, 53)], [(86, 6), (86, 66)], [(17, 69), (17, 92), (88, 92)]],
    "갑": [[(7, 9), (51, 9), (48, 25), (35, 38), (8, 47)], *VOWEL_A, [(17, 58), (17, 93), (78, 93), (78, 58)], [(17, 75), (78, 75)]],
    "옷": [IEUNG, *VOWEL_O, [(12, 94), (39, 82), (50, 70), (61, 82), (88, 94)]],
    "물": [[(14, 6), (86, 6), (86, 29), (14, 29), (14, 6)], [(6, 42), (94, 42)], [(50, 42), (50, 52)], [(16, 64), (84, 64), (84, 78), (16, 78), (16, 93), (87, 93)]],
    "약": [oval(30, 32, 23, 22), [(75, 6), (75, 60)], [(75, 19), (94, 19)], [(75, 45), (94, 45)], [(16, 72), (75, 72), (75, 94)]],
    "발": [BIEUP, [(9, 26), (51, 26)], *VOWEL_A, [(16, 60), (78, 60), (78, 76), (16, 76), (16, 93), (82, 93)]],
    "여": [oval(27, 49, 21, 34), VOWEL_I, [(46, 33), (88, 33)], [(46, 65), (88, 65)]],
    "관": [[(9, 9), (52, 9), (48, 40)], [(26, 31), (26, 54)], [(6, 54), (59, 54)], [(74, 6), (74, 65)], [(74, 31), (94, 31)], [(17, 69), (17, 92), (82, 92)]],
    "네": [[(8, 14), (8, 79), (43, 79)], [(59, 9), (59, 89)], [(34, 43), (59, 43)], VOWEL_I],
    "온": [IEUNG, *VOWEL_O, [(16, 70), (16, 93), (86, 93)]],
    "시": [[(34, 10), (34, 38), (25, 64), (6, 85)], [(33, 41), (44, 65), (62, 82)], VOWEL_I],
    "티": [[(58, 14), (10, 14), (10, 84), (59, 84)], [(10, 48), (55, 48)], VOWEL_I],
}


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
    width, step, radius = (60, 68, 3) if len(text) == 3 else (76, 88, 3.65)
    for index, char in enumerate(text):
        letter(char, (index - (len(text) - 1) / 2) * step, 53, width, 72, 15, radius, color)
    for side in (-1, 1):
        y = 104 * side
        for z in (15, 91):
            rod("signEdge", (8, y, z), (10, y, z), 2.2, n=6)
        if len(text) == 2:
            for z in (40, 52, 64):
                block(color, 9, side * 96, z - 1.7, 2.6, 7, 3.4)
        block("signSteel", -12, 84 * side, 10, 6, 14, 86, 2)


def marquee():
    plate(220, 960, 24, 20, "optic")
    for index, char in enumerate("네온시티"):
        z = 480 + (1.5 - index) * 203
        letter(char, 0, z, 148, 158, 36, 8, "circuit" if index < 2 else "optic")
    for side in (-1, 1):
        for z in (58, 902):
            for j in range(3):
                block("circuit" if z > 480 else "optic", 23, side * (28 + j * 21), z - 4, 5, 13, 8)
        for z in (64, 277, 480, 683, 896):
            block("signSteel", -30, side * 66, z - 13, 12, 38, 26, 3)
        for z in (277, 480, 683):
            block("signEdge", 22, side * 62, z - 1.5, 3, 68, 3)
        for z in (98, 301, 504, 707):
            block("circuit" if z > 480 else "optic", 22, side * 94, z, 3, 3.5, 155)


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
    for index, (text, color) in enumerate(SHOPS):
        lightbox(text, color)
        yield kit.save("ArcadeSign" + str(index))
    marquee()
    yield kit.save("ArcadeMarquee")
    bull_emblem()
    yield kit.save("ArcadeBull")
    charging_bay()
    yield kit.save("ArcadeBay")
