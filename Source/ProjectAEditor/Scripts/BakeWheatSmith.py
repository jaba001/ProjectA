import random
import sys
from itertools import pairwise
from math import atan2, cos, pi, sin
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import BakeAdversaryMotion as anim
from BakeAdversaryMotion import X, Y, Z, add, blend, cross, dot, mul, sub, unit
from TownHumanResidents import IDLE, PEOPLE, WHEAT_SMITH
from TownThemeLib import require

# Run with GeometryScripting and -AllowCommandletRendering. Only -ReplaceWheatSmith replaces existing work.
# GeometryScripting과 -AllowCommandletRendering을 켜고 실행한다. -ReplaceWheatSmith를 명시해야 기존 결과를 다시 굽는다.
SMITH = PEOPLE["WheatSmith"]
MESH = SMITH.robe
CLIP = SMITH.idle
MAT = WHEAT_SMITH + "M_Smith"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
ANGLE = 0.69
GRIP = (0.37, 0.91, -0.24)
E = u.MaterialEditingLibrary


def create(path, cls, factory):
    folder, name = path.rsplit("/", 1)
    return require(u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory), path)


def make_material(overwrite):
    if anim.A.does_asset_exist(MAT):
        m = anim.asset(MAT)
        if not overwrite:
            return m
        E.delete_all_material_expressions(m)
    else:
        m = create(MAT, u.Material, u.MaterialFactoryNew())
    E.set_base_material_usage(m, u.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    m.set_editor_property("two_sided", True)

    def node(c, x, y, **kw):
        n = E.create_material_expression(m, getattr(u, "MaterialExpression" + c), x, y)
        for k, v in kw.items():
            n.set_editor_property(k, v)
        return n

    def connect(a, b, p, s=""):
        require(E.connect_material_expressions(a, s, b, p), str((a, b, p, s)))

    def output(a, p, s=""):
        require(E.connect_material_property(a, s, getattr(u.MaterialProperty, "MP_" + p)), p)

    vert = node("VertexColor", -900, 100)
    tex = node("TextureSample", -880, -260, texture=anim.asset("/Game/AncientTempleRuins/Demo/T_Perlin_Noise_M"))
    if not tex.get_editor_property("texture").get_editor_property("srgb"):
        tex.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    noise = node("Multiply", -615, -230, const_b=1.14)
    connect(tex, noise, "A", "R")
    bias = node("Add", -420, -230, const_b=0.46)
    connect(noise, bias, "A")
    base = node("Multiply", -225, -150)
    connect(vert, base, "A")
    connect(bias, base, "B")
    output(base, "BASE_COLOR")
    output(vert, "METALLIC", "A")
    rough = node("LinearInterpolate", -285, 200, const_a=0.68, const_b=0.26)
    connect(vert, rough, "Alpha", "A")
    output(rough, "ROUGHNESS")
    normal = node("TextureSample", -850, 475, texture=anim.asset("/Game/ParagonHowitzer/Characters/Global/MaterialLayers/Leather/T_Generic_Leather_Detail_N"))
    normal.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    strength = node("LinearInterpolate", -580, 375, const_a=0.37, const_b=0.025)
    connect(vert, strength, "Alpha", "A")
    flat = node("Constant3Vector", -520, 625, constant=u.LinearColor(0, 0, 1, 0))
    grain = node("LinearInterpolate", -230, 530)
    connect(flat, grain, "A")
    connect(normal, grain, "B", "RGB")
    connect(strength, grain, "Alpha")
    output(grain, "NORMAL")
    E.recompile_material(m)
    require(anim.A.save_loaded_asset(m, False), MAT)
    return m


# Author on the stock skeleton and verify the hidden wardrobe driver before binding any vertices.
# 표준 매니 뼈대에서 작업한다. 정점을 연결하기 전에 의상용 숨은 몸체와 관절 위치를 대조한다.
class SmithRig(anim.Rig):
    def __init__(self):
        self.mesh = anim.asset(MANNY)
        self.skeleton = self.mesh.get_editor_property("skeleton")
        self.follow = anim.asset(SMITH.leader()[0]).get_editor_property("skeleton")
        driver = self.follow.get_reference_pose()
        preview = self.skeleton.get_reference_pose()
        self.rest = anim.extract(preview)
        # Manny Simple omits corrective bones. Only walk the chains used by this pose.
        # 단순형 매니 메시에는 보정 본이 없으므로 이 자세에 쓰는 관절의 부모만 찾는다.
        self.parents = {"root": "None"}
        tips = [f"{finger}_03_{side}" for finger in ("thumb", "index", "middle", "ring", "pinky") for side in ("l", "r")]
        for name in ["head", *tips]:
            while name not in self.parents:
                require(name in self.rest, name)
                self.parents[name] = str(self.mesh.get_bone_parent(name))
                name = self.parents[name]
        self.set_pose(self.rest)
        self.reference = {name: self.world(name) for name in self.parents}
        require(anim.extract(driver).keys() == self.rest.keys(), "매니 관절 구성 불일치")
        for name in self.rest:
            other = anim.EXT.get_bone_pose(driver, name, u.AnimPoseSpaces.WORLD)
            t = anim.EXT.get_bone_pose(preview, name, u.AnimPoseSpaces.WORLD)
            require((other.translation - t.translation).length() < 0.001, name)
        self.stance = anim.extract(anim.EXT.get_anim_pose_at_time(anim.asset(IDLE), 0, u.AnimPoseEvaluationOptions()))
        require(self.stance.keys() == self.rest.keys(), "매니 대기 자세 불일치")


def between(a, b, c, d):
    first = anim.shortest(a, b)
    v = anim.rotate(first, c)
    second = anim.rotation(b, atan2(dot(b, cross(v, d)), dot(v, d)) * 180 / pi)
    return unit(anim.qmul(second, first))


# Use the same palm basis for inverse kinematics and for binding the blade to the right hand.
# 팔 역운동학과 오른손 검 바인딩에 같은 손바닥 기준축을 쓴다.
def palm_space(r, side):
    hand = "hand_" + side
    across = unit(sub(r.reference["index_01_" + side][0], r.reference["pinky_01_" + side][0]))
    palm = mul(add(r.reference["middle_02_" + side][0], r.reference["thumb_02_" + side][0]), 0.5)
    wrist = r.reference[hand][0]
    v = sub(r.reference["middle_01_" + side][0], wrist)
    v = unit(sub(v, mul(across, dot(across, v))))
    return palm, wrist, across, v


def hand_pose(r, side, center, axis, along):
    hand = "hand_" + side
    palm, wrist, across, v = palm_space(r, side)
    q = between(across, axis, v, along)
    goal = sub(center, anim.rotate(q, sub(palm, wrist)))
    sign = 1 if side == "l" else -1
    r.solve("upperarm_" + side, "lowerarm_" + side, hand, goal, (sign * 0.8, -0.78 if side == "l" else -0.4, -1))
    r.set_rotation(hand, anim.qmul(q, r.reference[hand][1]))
    require(anim.length(sub(r.pos(hand), goal)) < 0.1, "손잡이 " + str(goal))
    for f in ("index", "middle", "ring", "pinky", "thumb"):
        for i in range(1, 4):
            name = f + "_0" + str(i) + "_" + side
            r.pose[name] = r.rest[name]
        if f != "thumb":
            r.pose[f + "_metacarpal_" + side] = r.rest[f + "_metacarpal_" + side]
    r.cache = {"None": (anim.ZERO, anim.IDENTITY)}
    for f in ("index", "middle", "ring", "pinky"):
        for i, deg in enumerate((36, 59, 36) if side == "r" else (21, 38, 26), 1):
            r.turn(f + "_0" + str(i) + "_" + side, axis, deg * sign)


def motion(r, t):
    phase = 2 * pi * t
    r.set_pose(r.stance)
    r.turn("spine_04", X, 1.3 + 1.05 * sin(phase))
    r.turn("neck_01", X, -7 + 1.5 * sin(phase - 0.2))
    r.turn("head", Z, -35 + 6 * cos(phase))
    r.turn("head", X, -6 + 1.4 * sin(phase + 0.3))
    slope = ANGLE + 0.054 * sin(phase)
    shaft = (cos(slope), 0, sin(slope))
    pivot = (-11 + 0.87 * cos(phase), 32, 130.65 + 1.13 * sin(phase))
    hand_pose(r, "r", pivot, shaft, GRIP)
    hand_pose(r, "l", add(pivot, mul(shaft, 34.0)), shaft, (-0.49, 0.82, 0.25))
    return r.pose


def animate(r, overwrite):
    if anim.A.does_asset_exist(CLIP) and not overwrite:
        return
    frames = [motion(r, i / 120) for i in range(121)]
    if anim.A.does_asset_exist(CLIP):
        seq = anim.asset(CLIP)
    else:
        factory = u.AnimSequenceFactory()
        factory.set_editor_property("edit_after_new", False)
        factory.set_editor_property("target_skeleton", r.skeleton)
        factory.set_editor_property("preview_skeletal_mesh", r.mesh)
        seq = create(CLIP, u.AnimSequence, factory)
    anim.write_frames(r, seq, frames)


# Colors store linear albedo and metalness. Skin weights follow the driver's bone order on export.
# 색상에 선형 기본색과 금속성을 담는다. 저장할 때 의상 몸체의 본 순서로 가중치를 기록한다.
vertices = []
colors = []
uvs = []
weights_by_vertex = []
triangles = []
linen = (0.55, 0.47, 0.41, 0)
hide = (0.17, 0.062, 0.028, 0)
strap = (0.070, 0.023, 0.010, 0)
thread = (0.67, 0.37, 0.12, 0.08)
brass = (0.63, 0.405, 0.158, 0.69)
steel = (0.47, 0.51, 0.57, 0.9)
dark = (0.085, 0.072, 0.055, 0.62)
skin = (0.39, 0.235, 0.146, 0.19)


def tint(c, m):
    return tuple(x * m for x in c[:3]) + (c[3],)


def push(v, c, skin_map, uv):
    vertices.append(u.Vector(*v))
    colors.append(u.LinearColor(*c))
    uvs.append(u.Vector2D(*uv))
    weights_by_vertex.append(skin_map if isinstance(skin_map, dict) else {skin_map: 1.0})
    return len(vertices) - 1


def stitch(a, b):
    for i in range(len(a) - 1):
        triangles.extend([u.IntVector(a[i], b[i], a[i + 1]), u.IntVector(a[i + 1], b[i], b[i + 1])])


def basis(axis):
    u1 = unit(cross(Y if abs(axis[1]) < 0.88 else X, axis))
    return u1, cross(axis, u1)


def tube(p, q, rad, c, bone, n=10, end=None):
    axis = unit(sub(q, p))
    x, y = basis(axis)
    tail = rad if end is None else end
    rings = []
    for pos, r, light in [(p, 0.01, 0.56), (p, rad * 0.83, 0.74), (blend(p, q, 0.07), rad, 1), (blend(p, q, 0.93), tail, 1), (q, tail * 0.8, 0.84), (q, 0.01, 0.65)]:
        ring = []
        for j in range(n + 1):
            a = 2 * pi * j / n
            point = add(pos, add(mul(x, r * cos(a)), mul(y, r * sin(a))))
            ring.append(push(point, tint(c, light), bone, (j / n, len(rings) * 0.5)))
        if rings:
            stitch(rings[-1], ring)
        rings.append(ring)


def stud(p, r, b, c=brass):
    tube(sub(p, (0, 0.2, 0)), add(p, (0, r * 0.6, 0)), r, c, b, 10, r * 0.77)


# Blend the garment across successive spine joints using reference heights in centimeters.
# 기준 자세의 높이(cm)에 따라 옷이 이웃한 척추 관절 사이에서 부드럽게 움직이게 한다.
def clothes(z):
    zones = [(92, "pelvis"), (101, "spine_01"), (110, "spine_02"), (119, "spine_03"), (127, "spine_04"), (138, "spine_05")]
    if z <= 92:
        return "pelvis"
    for (za, ba), (zb, bb) in pairwise(zones):
        if z < zb:
            t = (z - za) / (zb - za)
            return {ba: 1 - t, bb: t}
    return "spine_05"


def torso():
    levels = [
        (88, 19, 13),
        (95, 18, 12.9),
        (99, 18.6, 13.2),
        (103, 18, 13.5),
        (109, 18.5, 13.4),
        (117, 19.5, 14.1),
        (123, 20.2, 14.8),
        (132, 22.9, 15.25),
        (138, 23.8, 15.3),
        (144, 23, 14.5),
        (147, 21, 12.7),
        (150, 16, 10.2),
        (153, 9.8, 8),
        (154, 7, 6.5),
    ]
    prev = []
    for z, rx, ry in levels:
        row = []
        for i in range(65):
            a = i * pi / 32
            d = 0.36 * sin(15 * a + z * 0.08) + 0.21 * cos(21 * a - z * 0.17)
            row.append(push(((rx + d) * cos(a), 1 + (ry + d) * sin(a), z + 0.23 * sin(4 * a)), tint(linen, 1 + d * 0.23), clothes(z), (i / 6, z / 9)))
        if prev:
            stitch(prev, row)
        prev = row
    for z0, z1, ra, rb, depth in [(148, 154.7, 10, 9.5, 9.3), (154.7, 155.4, 9.6, 9.5, 9.6)]:
        prev = []
        for z, rx in [(z0, ra), (z1, rb)]:
            row = []
            for j in range(41):
                a = j * pi / 20
                row.append(push((rx * cos(a), depth * sin(a), z - 2 * sin(a)), tint(linen, 1.12 if z == z1 else 0.63), "spine_05", (j / 5, z / 8)))
            if prev:
                stitch(prev, row)
            prev = row
    for side in [-1, 1]:
        p = (side * 7.5, 7, 153)
        q = (side * 11, 13, 144.3)
        w = (side * 1, 16.7, 147)
        for i, pt in enumerate([p, q, w]):
            push(pt, linen, "spine_05", (i % 2, i // 2))
        triangles.append(u.IntVector(len(vertices) - 3, len(vertices) - 2, len(vertices) - 1))


def sleeve(r, side):
    upper = "upperarm_" + side
    lower = "lowerarm_" + side
    hand = "hand_" + side
    a, b, c = [r.reference[n][0] for n in (upper, lower, hand)]
    for start, finish, bone, rows in [
        (
            a,
            b,
            upper,
            [
                (-8, 1.4, 0.8),
                (-6, 6, 0.94),
                (-3, 9.1, 1.1),
                (1, 10.5, 1.08),
                (5, 10.7, 1),
                (9, 10.4, 0.98),
                (12, 10.1, 0.9),
                (12.9, 9.6, 0.76),
                (13.8, 10.6, 1),
                (15.7, 10.2, 1),
                (16.8, 10.4, 0.83),
                (17.4, 9.5, 0.73),
                (18.5, 10.1, 1),
                (20.6, 10.3, 0.96),
                (21.8, 9.4, 0.84),
                (22, 8, 0.8),
                (25, 7, 0.92),
                (28, 5.8, 0.75),
                (30, 3.4, 0.65),
                (31, 1, 0.53),
            ],
        ),
        (b, c, lower, [(-5.6, 1.8, 0.72), (-4, 4.7, 0.85), (-2, 5.93, 0.92), (1, 6.4, 1), (4, 6.95, 1.03), (8, 6.71, 1), (13, 5.8, 1), (17, 4.9, 0.85), (23, 3.8, 0.8), (27, 3.35, 0.8)]),
    ]:
        axis = unit(sub(finish, start))
        x, y = basis(axis)
        prev = []
        for s, rad, light in rows:
            row = []
            color = linen if bone == upper and s < 22 else skin
            for j in range(33):
                a1 = j * pi / 16
                fold = 0.29 * cos(9 * a1 + 0.21 * s) + 0.33 * sin(6 * a1 - 0.23 * s) if color == linen else 0.07 * sin(5 * a1)
                extra = 0.8 * sin(2 * a1 + s * 0.02) if color == linen else 0
                p = add(add(start, mul(axis, s + extra)), mul(add(mul(x, cos(a1)), mul(y, sin(a1))), rad + fold))
                row.append(push(p, tint(color, light * (1 + 0.19 * fold)), bone, (j / 6, s / 10)))
            if prev:
                stitch(prev, row)
            prev = row
    direction = unit(sub(c, b))
    for d, w, ra, rb, tone in [
        (9, 18.8, 7.28, 4.48, strap),
        (10, 1, 7.32, 7.25, hide),
        (14, 1.5, 6.89, 6.7, hide),
        (20, 1.6, 5.91, 5.77, hide),
        (25, 1.34, 5.2, 5.05, hide),
        (26.16, 0.38, 5.08, 5.02, brass),
    ]:
        tube(add(b, mul(direction, d)), add(b, mul(direction, d + w)), ra, tone, lower, 28, rb)


def apron():
    def bib(x, z, lift=0):
        sag = 0.018 * max(0, z - 135) ** 2
        return (x, 18.6 - 0.0205 * x * x - max(0, 134 - z) * 0.055 - sag + lift, z)

    prev = []
    for j in range(33):
        z = 87 + 57 * j / 32
        width = 20.6 - 7.9 * max(0, (z - 114) / 30) ** 1.6
        row = []
        for i in range(37):
            x = width * (2 * i / 36 - 1)
            d = 0.1 * sin(0.46 * x + 0.12 * z) + 0.12 * cos(z * 0.38 + x * 0.08)
            offset = -0.6 if i == 0 or i == 36 or j == 0 else d
            light = 0.59 if offset < -0.45 else 0.94 + 0.10 * cos(0.35 * x + 0.23 * z) + 0.11 * d
            row.append(push(bib(x, z, offset), tint(hide, light), clothes(z), (x / 8, z / 8)))
        if prev:
            stitch(prev, row)
        prev = row
    for side in [-1, 1]:
        for j in range(22):
            z = 115 + j * 1.27
            x = side * (19.6 - 7.9 * max(0, (z - 114) / 30) ** 1.6)
            tube(bib(x, z, 0.24), bib(x - 0.31 * side, z + 0.75, 0.24), 0.083, thread, clothes(z), 5)
        for j in range(7):
            x = side * (0.6 + 1.6 * j)
            tube(bib(x, 143, 0.2), bib(x + side, 143, 0.2), 0.087, thread, "spine_05", 5)
        prev = []
        for z, xx, y1 in [
            (139, 9.4, 17.6),
            (144, 10.3, 16.6),
            (148, 11, 13.3),
            (151, 12, 10.5),
            (152.5, 13, 5),
            (152.2, 13.6, -1),
            (151, 14, -6),
            (146, 14, -11),
            (135, 13.5, -14),
            (122, 13, -13),
            (109, 12, -12),
        ]:
            row = []
            for i in range(7):
                x = xx * side + (i - 3) * 0.61
                point = (x, y1 - 0.16 * abs(i - 3), z)
                row.append(push(point, tint(strap, 1.5 if i in (0, 6) else 1), clothes(z), (i / 5, z / 8)))
            if prev:
                stitch(prev, row)
            prev = row
        stud((9.4 * side, 17.7, 140.6), 0.61, "spine_05")
        for x in [8.25, 12.6]:
            tube((side * x, 16.9, 143), (side * (x + 0.5), 15, 147), 0.27, brass, "spine_05")
        for z, y1 in [(143, 16.9), (147, 15)]:
            tube((8 * side, y1, z), (13 * side, y1, z), 0.27, brass, "spine_05")
    for x in range(-12, 13):
        for z in (136.5, 137.4):
            tube(bib(x, z, 0.2), bib(x + 1, z, 0.21), 0.19, strap, "spine_05", 6)
        tube(bib(x, 136.5, 0.42), bib(x + 0.6, 136.5, 0.42), 0.076, thread, "spine_05", 5)
    for x in [-12, 12]:
        stud(bib(x, 136.8, 0.28), 0.53, "spine_05")
    for i in range(4):
        a = pi / 4 + i * pi / 2

        def pin(d, w, a=a):
            return bib(4.4 + d * cos(a) - w * sin(a), 122.6 + d * sin(a) + w * cos(a), 0.58)

        tube(pin(0.45, 0), pin(6.6, 0), 0.22, brass, clothes(122.6), 7)
        tube(pin(2, 1.4), pin(6.6, 1.4), 0.16, brass, clothes(122.6), 7)
        for j in range(5):
            tube(pin(2 + j * 1.13, 0), pin(2 + j * 1.13, 1.4), 0.17, brass, clothes(122.6), 7)
    stud(bib(4.4, 122.6, 0.41), 1.04, clothes(122.6))
    for z, width, radius, shade in [(100, 5, 16.7, strap), (100, 0.5, 16.92, hide), (105, 0.5, 16.92, hide)]:
        prev = []
        for h in [z, z + width]:
            row = []
            for j in range(65):
                a = pi * j / 32
                row.append(push((22.5 * cos(a), radius * sin(a), h + 1.8 * cos(a)), shade, "pelvis", (j / 6, h / 10)))
            if prev:
                stitch(prev, row)
            prev = row
    for z in [99, 106]:
        tube((-5, 17.55, z), (5, 17.55, z), 0.54, brass, "pelvis")
    for x in [-5, 5]:
        tube((x, 17.55, 99), (x, 17.55, 106), 0.54, brass, "pelvis")
    tube((-5, 17.6, 102), (1, 17.8, 102), 0.32, brass, "pelvis")
    for x in (-10, -7, 7, 10):
        stud((x, 17.4 - 0.018 * x * x, 102 + x * 0.07), 0.45, "pelvis")
    for x in [-8.6, 8.6]:
        tube((x, 16.53, 99.2), (x, 16.53, 105.85), 0.93, hide, "pelvis", 8)
    tube((-17, 14.6, 82), (-17, 14.6, 109), 1.63, hide, "pelvis")
    tube((-17, 14.6, 95), (-17, 14.6, 101), 2.06, strap, "pelvis")
    tube((-23, 14.6, 107.5), (-10.5, 14.6, 107.5), 3.4, (0.29, 0.26, 0.235, 0.58), "pelvis", 6)
    tube((-24, 14.6, 107.5), (-21, 14.6, 107.5), 3.62, steel, "pelvis", 6)
    for s in (-1, 1):
        tube((13 + s * 2.7, 16, 115), (13, 16, 108), 0.66, dark, "pelvis")
        tube((13, 16, 108), (13 - s * 2.1, 16, 92), 0.66, steel, "pelvis")
    tube((11.4, 16.5, 101), (14.6, 16.5, 101), 1.2, strap, "pelvis")
    stud((13, 16.5, 108), 0.96, "pelvis")


def sword(r):
    palm, _, axis, v = palm_space(r, "r")
    q = between(axis, (cos(ANGLE), 0, sin(ANGLE)), v, GRIP)
    up = anim.rotate(anim.inverse(q), (-sin(ANGLE), 0, cos(ANGLE)))
    front = anim.rotate(anim.inverse(q), Y)

    def pt(d, w=0, f=0):
        return add(palm, add(mul(axis, d), add(mul(up, w), mul(front, f))))

    b = "hand_r"
    tube(pt(-9), pt(8), 1.49, strap, b, 16)
    for i in range(13):
        tube(pt(-7 + i), pt(-6.69 + i), 1.56, hide, b, 16)
    for d in [-8, -6.7, 5, 6.3]:
        tube(pt(d), pt(d + 0.74), 1.73, brass, b, 16)
    tube(pt(-11), pt(-8), 2.35, brass, b, 8, 1.67)
    tube(pt(-12), pt(-10.5), 1.54, dark, b, 8, 2.08)
    for s in [-1, 1]:
        tube(pt(7.4), pt(7.7, s * 6.3), 1.65, brass, b, 10, 0.86)
        tube(pt(7.7, s * 6), pt(8.9, s * 8.2), 1.13, brass, b, 10, 0.94)
        tube(pt(8.86, s * 8.1), pt(9.43, s * 8.73), 1.03, dark, b, 10, 0.94)
    tube(pt(6.2), pt(10), 2.76, brass, b, 8, 2.62)
    tube(pt(7.9, 0, 2.4), pt(7.9, 0, 3), 1.14, dark, b, 8, 0.94)
    tube(pt(7.9, 0, 2.8), pt(7.9, 0, 3.16), 0.74, (0.064, 0.4, 0.37, 0.38), b, 8, 0.57)
    for s in [-1, 1]:
        for side in [-1, 1]:
            for x1, x2, d1, d2, m in [(0, 0.79, 1, 0.49, 0.82 if s < 0 else 1.25), (0.79, 1, 0.49, 0, 1.66)]:
                prev = []
                for d, w, z in [(9.55, 2.48, 0.79), (12.45, 2.37, 0.76), (14, 2.18, 0.72), (34, 1.85, 0.57), (40, 1.57, 0.43), (46, 0.02, 0.01)]:
                    row = [push(pt(d, w * s * x, side * z * depth), tint(steel, m), b, (x, d / 8)) for x, depth in [(x1, d1), (x2, d2)]]
                    if side * s < 0:
                        row.reverse()
                    if prev:
                        stitch(prev, row)
                    prev = row


# Taper locks around the fitted jaw and keep them rigid in head space.
# 보정한 턱선을 따라 끝이 가늘어지는 수염을 만들고 머리 본에 고정한다.
def beard():
    rng = random.Random(11)
    base = (0.018, 0.009, 0.007, 0.21)

    def tuft(points, width, shade):
        prev = []
        for j, p in enumerate(points):
            tangent = unit(sub(points[min(j + 1, len(points) - 1)], points[max(j - 1, 0)]))
            x = unit(cross(Y, tangent))
            y = cross(tangent, x)
            ring = []
            for k in range(8):
                a = 2 * pi * k / 7
                rad = width * [0.48, 1, 0.87, 0.63, 0.03][j] * (0.9 + 0.14 * cos(3 * a))
                point = add(p, mul(add(mul(x, cos(a)), mul(y, sin(a))), rad))
                c = tint(base, shade * [0.42, 0.96, 1.06, 0.98, 0.75][j] * (0.85 + 0.26 * cos(a * 3)))
                ring.append(push(point, c, "head", (k / 7, j / 3)))
            if prev:
                stitch(prev, ring)
            prev = ring

    for i in range(62):
        a = (i - 30.5) * 0.052
        s = sin(a)
        c = cos(a)
        top = 159.12 + 4.84 * s * s + 1.26 * abs(s) + 0.35 * cos(i * 3.7)
        x = 6.62 * s
        y = 1.75 + 9.38 * c
        width = rng.uniform(0.73, 1.27)
        dz = -rng.uniform(6.75, 8.4) + 0.54 * s * s
        f = rng.uniform(0.93, 1.29)
        tuft(
            [(x * 0.92, y - 0.68, top), (x * 1.04, y + 0.2, top - 0.97), (x * 1.09, y + f * 1.52, top + dz * 0.44), (x * 1.09, y + f * 2.02, top + dz * 0.76), (x * 0.90, y + 1.35 * f, top + dz)],
            width,
            rng.uniform(0.41, 1.16),
        )
    for i in range(106):
        a = (i - 52.5) * 0.029
        s = sin(a)
        c = cos(a)
        x = 7.04 * s
        y = 2.64 + 9.75 * c
        top = 159.28 + 4.8 * s * s + 0.77 * abs(s) + 0.49 * cos(i * 2.39)
        dz = -rng.uniform(4.5, 7.24)
        bend = rng.uniform(-0.67, 0.67)
        shade = rng.uniform(0.55, 2.1) if i % 9 else 4.73
        tuft(
            [(x * 0.9, y - 0.9, top), (x, y + 0.26, top - 0.87), (x + bend, y + 1, top + 0.5 * dz), (x - bend, y + 1.43, top + 0.77 * dz), (x - 0.83 * s, y + 1.16, top + dz)],
            rng.uniform(0.24, 0.62),
            shade,
        )
    for s in [-1, 1]:
        for j in range(29):
            x = s * rng.uniform(2.4, 6.6)
            y = 12.35 - 0.117 * x * x
            z = 162.8 + 0.035 * x * x + rng.uniform(-1.05, 0.34)
            tuft(
                [(x, y - 1, z), (x + s * 0.21, y - 0.58, z - 0.7), (x + s * 0.37, y + 0.06, z - 1.71), (x + s * 0.62, y + 0.53, z - 2.38), (x + s * 0.35, y + 1.2, z - 3.89)],
                rng.uniform(0.09, 0.31),
                rng.uniform(0.83, 2.15),
            )
        for j in range(11):
            v = j / 10
            tuft(
                [
                    (0.18 * s, 11.32, 162.63),
                    (s * 1.32, 11.96 + 0.6 * v, 162.4 - v * 0.44),
                    (s * 2.82, 11.68 + 0.67 * v, 161.98 - v),
                    (s * 3.95, 11.2, 160.91 - 1.55 * v),
                    (s * (5 + v), 10, 160.42 - 2.49 * v),
                ],
                0.38 + rng.random() * 0.34,
                rng.uniform(0.48, 1.35),
            )


def bake(r, m, overwrite):
    if anim.A.does_asset_exist(MESH) and not overwrite:
        return
    for data in (vertices, colors, uvs, weights_by_vertex, triangles):
        data.clear()
    torso()
    apron()
    sleeve(r, "r")
    sleeve(r, "l")
    sword(r)
    beard()
    d = u.DynamicMesh()
    buf = u.GeometryScriptSimpleMeshBuffers()
    buf.vertices = vertices
    buf.triangles = triangles
    buf.vertex_colors = colors
    buf.uv0 = uvs
    d.append_buffers_to_mesh(buf)
    d.mesh_create_bone_weights()
    indices = {name: i for i, name in enumerate(anim.extract(r.follow.get_reference_pose()))}
    for i, weights in enumerate(weights_by_vertex):
        w = [u.GeometryScriptBoneWeight(bone_index=indices[n], weight=v) for n, v in weights.items() if v > 0.00001]
        require(d.set_vertex_bone_weights(i, w)[1], str(i))
    d.set_per_vertex_normals()
    d.compute_tangents(u.GeometryScriptTangentsOptions())
    if anim.A.does_asset_exist(MESH):
        sk = anim.asset(MESH)
        options = u.GeometryScriptCopyMeshToAssetOptions()
        options.enable_recompute_normals = True
        options.enable_recompute_tangents = True
        _, outcome = u.GeometryScript_AssetUtils.copy_mesh_to_skeletal_mesh(d, sk, options, u.GeometryScriptMeshWriteLOD())
    else:
        options = u.GeometryScriptCreateNewSkeletalMeshAssetOptions()
        options.materials = {"Smith": m}
        options.enable_recompute_normals = True
        options.enable_recompute_tangents = True
        sk, outcome = u.GeometryScript_NewAssetUtils.create_new_skeletal_mesh_asset_from_mesh(d, r.follow, MESH, options)
    require(sk and outcome == u.GeometryScriptOutcomePins.SUCCESS, MESH)
    require(sk.get_editor_property("skeleton") == r.follow, "뼈대")
    require(sk.get_editor_property("materials")[0].material_interface == m, MAT)
    require(anim.A.save_loaded_asset(sk, False), MESH)


if __name__ == "__main__":
    _, flags, _ = u.SystemLibrary.parse_command_line(u.SystemLibrary.get_command_line())
    replace = "ReplaceWheatSmith" in flags
    rig = SmithRig()
    animate(rig, replace)
    bake(rig, make_material(replace), replace)
    u.log("황금밀밭 무기 상인 " + MESH)
