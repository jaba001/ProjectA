import math


def design(item_id, add):
    theme = item_id.removeprefix("Weapon_Staff_")
    accents = dict(White="teal", Blue_Fire="fire", Blue_Cold="ice", Blue_Lightning="lightning", Blue_Chaos="chaos", Purple="purple", Orange="fire")
    gem = accents[theme]
    trim = "gold" if theme in ("Orange", "Purple") else "brass"

    def band(y, radius, height, material, top=None):
        add(material, f"cyl({radius},{height},r_top={top if top is not None else radius},segs=12) | move(0,{y},0)")

    def facet(x, y, z, radius, height, material, tilt=0, depth=1):
        h = height / 2
        layers = [(-h, 0.065), (-h * 0.23, 0.94), (h * 0.21, 1), (h * 0.64, 0.55), (h, 0.065)]
        shape = ",".join(f"({level:.3f},ngon({radius * width:.3f},6))" for level, width in layers)
        add(material, f"loft([{shape}]) | scale(1,1,{depth}) | rot_z({tilt}) | move({x},{y},{z}) | normals(crease_deg=18)")

    def curve(material, points, radius, end):
        smooth = 2 if len(points) > 10 else 4
        add(material, f"tube({points},{radius},r_end={end},segs=6,smooth={smooth})")

    def halo(y, radius, thickness, material, angle=0, tilt=0):
        add(material, f'torus({radius},{thickness},segs=36,tube_segs=6,axis="z") | rot_y({angle}) | rot_z({tilt}) | move(0,{y},0)')

    def stud(x, y, z, radius, material):
        add(material, f"sphere({radius},segs=8,rings=4) | move({x},{y},{z})")

    def tendrils(path, outer, inner, radius):
        for side in (-1, 1):
            curve(outer, [(side * x, y, side * z) for x, y, z in path], radius, 0.32)
            for front in (-1, 1):
                inlay = [(side * x, y, round(side * z + front * radius * (1 - 0.77 * i / (len(path) - 1)), 3)) for i, (x, y, z) in enumerate(path)]
                curve(inner, inlay, 0.24, 0.13)

    def cage(y, radius, height, material):
        # Six curved prongs cradle the stone instead of a flat setting.
        # 휘어진 여섯 발이 입체적으로 보석을 감싼다.
        facet(0, y, 0, radius, height, gem)
        for angle in range(0, 360, 60):
            a = math.radians(angle)
            path = [(0.18, -0.56), (0.83, -0.31), (1.06, -0.06), (0.97, 0.16), (0.57, 0.31)]
            points = [(round(math.cos(a) * x * radius, 3), round(y + h * height, 3), round(math.sin(a) * x * radius, 3)) for x, h in path]
            curve(material, points, 0.59, 0.18)
            stud(*points[-1], 0.35, trim)

    # Taper the timber and bind it with leather, brass and steel.
    # 나무 몸체를 위아래로 좁히고 가죽과 황동, 강철로 감싼다.
    band(-27, 1.6, 52, "wood", 1.95)
    band(34, 1.85, 72, "wood", 2.35)
    band(0, 2.04, 23, "leather")
    for side in (-1, 1):
        band(side * 11.5, 2.43, 1.45, trim)
        band(side * 13.1, 2.1, 0.75, "silver")
        band(side * 15, 2.18, 1.8, "dark")
        band(side * 16.2, 2.28, 0.65, trim)
    for start in (-42, -18.5, 17, 48):
        band(start + 0.9, 2.06 if start < 0 else 2.37, 2.54, "leather")
        for offset in (0, 0.79, 1.58):
            band(start + offset, 2.19 if start < 0 else 2.5, 0.46, "steel" if offset else trim)
    for y, height, radius, revolutions, material in [(0, 20, 2.02, 8, "dark"), (43, 35, 2.12, 1, trim)]:
        for start in ([0, math.pi] if y else [0]):
            steps = revolutions * 10
            helix = []
            for i in range(steps + 1):
                a = start + math.tau * revolutions * i / steps
                helix.append((round(radius * math.cos(a), 3), round(y + height * (i / steps - 0.5), 3), round(radius * math.sin(a), 3)))
            curve(material, helix, 0.21, 0.21)
    band(-47, 2.68, 9, "navy", 1.88)
    band(-42.5, 2.25, 1.4, trim)
    band(-50.5, 2.98, 2.5, trim, 2.83)
    band(-52.4, 1.9, 1.6, "silver", 2.95)
    facet(0, -54.6, 0, 2.15, 6.9, "steel")
    band(-54.5, 2.31, 0.64, trim)
    band(24.6, 2.45, 1.75, trim, 2.21)
    band(61, 2.65, 2.3, trim, 3.03)
    band(64.8, 2.97, 5.3, "dark", 3.56)
    band(66.4, 3.66, 0.6, trim)
    band(68.6, 3.6, 3.1, "steel", 4.65)
    band(70.6, 4.71, 1.12, trim, 4.5)
    band(73.1, 4.32, 4.2, "navy", 3.15)
    band(75.9, 3.3, 1.8, trim, 4.5)
    for angle in range(0, 360, 45):
        a = math.radians(angle)
        stud(4.41 * math.cos(a), 70.6, 4.41 * math.sin(a), 0.51, "steel")
    for side in (-1, 1):
        facet(0, 71, side * 3.92, 2.03, 10, trim, depth=0.47)
        facet(0, 71, side * 4.7, 1.14, 4.8, gem, depth=0.54)
    if theme != "White":
        band(-39, 2.06, 2.2, "leather")
        band(-36.9, 2.34, 1.5, "steel")
        band(27.2, 2.38, 1.5, "silver")
        band(54, 2.34, 10, "steel", 3.13)
        band(59, 3.22, 1.55, "leather")
        for side in (-1, 1):
            facet(0, 56.7, side * 2.62, 1.95, 16.6, trim, depth=0.56)
            facet(0, 56.7, side * 3.38, 0.85, 9, "navy", depth=0.61)
    if theme in ("Orange", "Purple"):
        band(-27, 2.65, 17, "steel", 1.95)
        band(-35, 2.99, 1.77, trim)
        band(-19, 2.53, 1.11, trim)
        for side in (-1, 1):
            facet(0, -28.7, side * 2.65, 1.12, 12, trim, depth=0.52)
            facet(side * 3.43, 66, 0, 1.3, 16, trim, 16 * side)
            curve(trim, [(side * 2, -51, 0), (side * 3.7, -47, 0), (side * 2.5, -40, 0), (side * 2, -35, 0)], 0.83, 0.33)

    if theme == "White":
        tendrils([(1.5, 73, 0), (6.8, 79, 0.4), (8.4, 86, 1.5), (5.6, 93, 0), (1.7, 96, 0), (0, 95, 0)], "wood", "brass", 1.58)
        cage(84, 3.48, 14.3, "steel")
        for side in (-1, 1):
            stud(side * 7.7, 83, side, 1.25, "brass")
            curve("brass", [(side * 2, 73, 0), (side * 4.7, 81, 0), (side * 3, 87, 0)], 0.57, 0.21)
        stud(0, 95, 0, 1.3, "steel")
    elif theme == "Blue_Fire":
        # A twisted openwork brazier with a garnet core.
        # 가넷을 감싸는 화로 모양의 꼬임 투각 장식이다.
        cage(84.5, 4.98, 17.7, "steel")
        for angle in range(0, 360, 60):
            path = []
            for r, y, turn in [(2, 74, 0), (6.2, 79, 6), (7.2, 85, 34), (5, 91, 59), (4.5, 95, 67), (6.2, 98, 76)]:
                a = math.radians(angle + turn)
                path.append((round(r * math.cos(a), 3), y + (angle % 120) / 24, round(r * math.sin(a), 3)))
            curve(trim if angle % 120 else "dark", path, 1.42, 0.15)
            stud(*path[2], 0.92, "gold")
        tendrils([(0, 74, 0), (8, 80, 0), (10.8, 86, 0), (10.7, 91, -1), (9, 93, -1.9)], "steel", trim, 1.27)
    elif theme == "Blue_Cold":
        halo(87, 10.42, 0.78, "steel")
        halo(87, 9.25, 0.32, "silver")
        cage(87, 4.54, 21.44, "silver")
        for index in range(6):
            angle = index * 60
            a = math.radians(angle)
            x, y = -10.34 * math.sin(a), 87 + 10.34 * math.cos(a)
            facet(x, y, 0, 2.24, 12.35, "steel", angle)
            facet(x, y, 0, 1.39, 14.95, "silver", angle)
            for front in (-1, 1):
                facet(x, y, front * 1.74, 1.02, 6.42, "ice", angle, 0.68)
            curve("silver", [(x, y, 0), (0.7 * x, 87 + 0.68 * (y - 87), 1), (0, 87, 0)], 0.57, 0.21)
    elif theme == "Blue_Lightning":
        cage(85, 3.85, 16.34, "brass")
        tendrils([(2.3, 73, 0), (6, 79, 0), (8.6, 87, 1.2), (6, 96, 0), (1, 100, 0)], "steel", "gold", 1.48)
        facet(0, 99, 0, 2.7, 12.77, trim)
        for side in (-1, 1):
            facet(0, 99, side * 2, 1.17, 5, gem, depth=0.67)
            curve(trim, [(side * 4, 76, 0), (side * 10, 82, 0), (side * 12, 90, 0), (side * 9, 88, side)], 0.98, 0.23)
            arc = [(1.5, 98, 2), (-2.15, 91, 3.2), (1.05, 91, 3.2), (-1.65, 85, 4)]
            curve("gold", [(x * side, y, z * side) for x, y, z in arc], 0.44, 0.19)
            stud(8.4 * side, 87, 1.2 * side, 1.46, "brass")
    elif theme == "Blue_Chaos":
        halo(87, 10.21, 0.64, "brass")
        cage(86, 4.08, 17.95, "dark")
        for side in (-1, 1):
            curl = [(1, -11, 0), (9, -8, 0.7), (11, 0, 0), (7, 7, 0), (-1, 10, 0.7), (-6, 13, 1), (-7, 16, 0.7)]
            curve("navy", [(side * x, 87 + side * y, side * z) for x, y, z in curl], 1.91, 0.24)
            curve(trim, [(side * x, 87 + side * y, side * (z + 1.1)) for x, y, z in curl[:-1]], 0.61, 0.19)
            facet(side * 10.86, 87, 0, 1.38, 7.36, "brass", 45)
            facet(side * 10.31, 77.5, 0, 1.16, 5.97, gem)
            curve(trim, [(side * 10.31, 79.5, 0), (side * 10.31, 84, 0)], 0.26, 0.26)
            for level in (80.25, 81.48, 82.71):
                stud(side * 10.31, level, 0, 0.49, "brass")
    elif theme == "Purple":
        cage(87.8, 4.67, 22.58, "steel")
        tendrils([(2.3, 73, 0), (5.3, 80, 0), (7, 88, 0), (4.2, 96, 0), (0, 101, 0)], "steel", trim, 1.55)
        facet(0, 100, 0, 1.94, 10, trim)
        for angle in range(0, 360, 90):
            a = math.radians(angle)
            x, z = round(math.cos(a), 3), round(math.sin(a), 3)
            scroll = [(4.1, 76), (10, 84), (10.8, 91), (9.1, 93), (7.2, 91), (8.64, 88.92)]
            curve("steel", [(r * x, y, r * z) for r, y in scroll], 1.35, 0.43)
            stud(8.64 * x, 88.92, 8.64 * z, 1.13, trim)
            curve("brass", [(r * x, y, r * z) for r, y in [(6, 80), (12.7, 87), (11.14, 95), (9.4, 98.4)]], 0.93, 0.16)
    elif theme == "Orange":
        # A brass armillary sphere with an oblique meridian and garnet settings.
        # 기울어진 자오선과 가넷 세팅을 갖춘 황동 혼천의다.
        halo(89, 12.34, 1.14, "brass")
        halo(89, 10.92, 0.45, trim)
        halo(89, 10.15, 0.63, "steel", 61, 32)
        halo(89, 9.32, 0.56, "gold", -65, -43)
        cage(89, 5.12, 14.86, "gold")
        for index in range(8):
            angle = index * 45
            a = math.radians(angle)
            x, y = -12.34 * math.sin(a), 89 + 12.34 * math.cos(a)
            facet(x, y, 0, 1.76, 8.65 if index % 2 == 0 else 5.7, "steel", angle)
            for front in (-1, 1):
                stud(x, y, front * 1.28, 0.96, trim)
                stud(x, y, front * 1.93, 0.54, "red")
        tendrils([(1, 74, 0), (9.3, 76, 0), (14.4, 83, 0.8), (13.86, 90.33, 0), (12.54, 94.12, 0)], "steel", trim, 1.32)
