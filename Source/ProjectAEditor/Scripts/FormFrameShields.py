from math import cos, radians, sin


def design(item_id, add):
    def radial(count, radii, start=0):
        angles = [radians(start + 360 * i / (count * len(radii))) for i in range(count * len(radii))]
        return [(radii[i % len(radii)] * cos(a), radii[i % len(radii)] * sin(a)) for i, a in enumerate(angles)]

    def plate(material, points, bottom, top, scale=1, bevel=0.06, x=0, y=0, angle=0):
        # Z-axis sections in FormFrame use downward local Y.
        # FormFrame에서 Z축 단면의 로컬 Y는 아래쪽을 향한다.
        def section(z, factor):
            outline = [(round(px * factor, 3), round(-py * factor, 3)) for px, py in points]
            return f"({z},poly2d({outline}))"

        shoulder = top - min(0.75, (top - bottom) * 0.65)
        sections = [section(bottom, scale), section(shoulder, scale), section(top, scale * (1 - bevel))]
        add(material, f'loft([{",".join(sections)}],axis="z") | rot_z({angle}) | move({x},{y},0)')

    def ring(material, radius, thickness, z):
        add(material, f'ring({radius},{radius - thickness},1.1,segs=48,axis="z") | move(0,0,{z})')

    def rivet(x, y, z, radius=0.95, material="silver"):
        add(material, f'sphere({radius},scale=(1,1,0.68),segs=8,rings=4) | move({x},{y},{z})')

    def jewel(x, y, z, width, height, gem, trim="brass"):
        cut = [(0, height), (-width, 0), (0, -height), (width, 0)]
        plate("dark", cut, z - 0.8, z + 0.25, x=x, y=y)
        plate(trim, cut, z + 0.16, z + 0.65, 0.91, 0.14, x, y)
        plate("steel", cut, z + 0.6, z + 0.86, 0.73, 0.13, x, y)
        plate("brass", cut, z + 0.8, z + 1.12, 0.51, x=x, y=y)
        plate(gem, cut, z + 1, z + 1.95, 0.38, 0.76, x, y)

    def mirror(points):
        return points + [(-x, y) for x, y in reversed(points) if x != 0]

    def pair(material, points, z, height=1.2, **kwargs):
        cx = sum(px for px, py in points) / len(points)
        cy = sum(py for px, py in points) / len(points)
        plate(material, [(px - cx, py - cy) for px, py in points], z, z + height, x=cx, y=cy, **kwargs)
        plate(material, [(cx - px, py - cy) for px, py in reversed(points)], z, z + height, x=-cx, y=cy, **kwargs)

    def feathers(points, z, color):
        pair("dark", points, 10.8, z - 10.8, bevel=0.025)
        pair("silver" if color == "steel" else "gold", points, z - 0.1, 0.62, scale=0.91)
        pair(color, points, z + 0.47, 0.48, scale=0.79, bevel=0.19)
        pair("dark", points, z + 0.88, 0.21, scale=0.59, bevel=0.06)
        pair(color, points, z + 1.02, 0.16, scale=0.51, bevel=0.17)

    def frame(outline, field, trim):
        plate("leather", outline, 4.8, 6.8, 0.98)
        plate("dark", outline, 6.2, 9.1, 1, 0.025)
        plate(trim, outline, 8.7, 10.2, 0.966, 0.035)
        plate("leather", outline, 10.1, 10.6, 0.89, 0.02)
        plate("brass", outline, 10.55, 10.78, 0.846, 0.014)
        plate(field, outline, 10.5, 11, 0.83, 0.025)
        # The reverse remains visible in the party camera.
        # 파티 카메라에서도 뒷면의 문양이 보이도록 한다.
        plate("brass", outline, 4.45, 4.9, 0.88)
        plate("dark", outline, 4.15, 4.6, 0.82)
        plate("leather", outline, 3.85, 4.3, 0.75)
        plate("brass", radial(4, [18, 8]), 3.38, 4)
        plate("dark", radial(4, [15, 7]), 2.95, 3.75)
        for x, y in radial(8, [16], 22.5):
            rivet(x, y, 3.86, 0.72, "brass")
        for y in (-9, 9):
            add("steel", f"box(5.8,3.2,6.3,bevel=0.6) | move(0,{y},1.6)")
        add("leather", "cyl(1.65,16,segs=12)")
        for y in (-7, 7):
            add("brass", f"cyl(1.96,1.05,segs=12) | move(0,{y},0)")

    def roundel():
        frame(radial(40, [29]), "wood", "steel")
        for x in range(-20, 21, 5):
            length = 2 * (24 ** 2 - x ** 2) ** 0.5
            add("dark", f"box(0.25,{length},0.3) | move({x},0,11)")
            for i in range(2):
                offset = x + (i * 2 - 1) * 1.3
                y = 3 * sin(x + i)
                h = 0.32 * length
                grain = [(-0.09, -h), (0.14, -0.4 * h), (0.04, h), (-0.12, 0.35 * h)]
                plate("leather", grain, 10.94, 11.12, x=offset, y=y)
        ring("brass", 24.7, 1, 11)
        ring("brass", 18.5, 0.7, 11)
        for x, y in radial(16, [26.6], 11.25):
            rivet(x, y, 10.25)
        plate("dark", radial(8, [20, 9]), 11, 11.9)
        plate("brass", radial(8, [19, 8]), 11.7, 12.45, bevel=0.08)
        plate("steel", radial(8, [17, 7]), 12.4, 12.85)
        plate("brass", radial(24, [10.7]), 12.7, 13.5)
        plate("steel", radial(24, [10]), 13.4, 14.1)
        add("dark", "sphere(8,scale=(1,1,0.6),segs=24,rings=8) | move(0,0,13.6)")
        ring("silver", 8.5, 0.36, 14)
        for x, y in radial(8, [9.2], 22.5):
            rivet(x, y, 14.1, 0.64, "brass")
        for x, y in radial(4, [14]):
            rivet(x, y, 12.85, 0.84, "brass")

    def kite():
        outline = mirror([(0, 43), (11, 36), (29, 32), (32, 20), (28, -7), (20, -24), (0, -47)])
        frame(outline, "leather", "steel")
        plate("steel", outline, 10.9, 11.5, 0.74)
        plate("navy", outline, 11.45, 12.1, 0.69)
        for side in (-1, 1):
            for x, y in [(14, 32.3), (25, 29), (28, 18), (26, 5), (24, -7), (18, -21), (10, -30)]:
                rivet(x * side, y, 10.25, 0.85, "brass")
        for i in range(3):
            tip = 23 - i * 2
            y = 24 - i * 9
            wing = [(5, y - 18), (tip - 5, y - 11), (tip, y), (14, y - 6), (5, y - 8)]
            feathers(wing, 12.45 + i * 0.54, "steel")
        plate("brass", [(0, 36), (-6, 5), (0, -35), (6, 5)], 12.4, 14.75, bevel=0.18)
        plate("steel", [(0, 31), (-5, 5), (0, -30), (5, 5)], 14.6, 15.35, bevel=0.6)
        for y in (-21, -16, 22):
            rivet(0, y, 15.4, 0.76, "brass")
        jewel(0, 5, 15.45, 8, 11, "blue")

    def tower():
        outline = mirror([(0, 58), (14, 47), (22, 47), (27, 55), (35, 50), (35, -42), (25, -52), (10, -52), (0, -59)])
        frame(outline, "wood", "steel")
        for side in (-1, 1):
            for y in range(-40, 41, 10):
                rivet(side * 32.3, y, 10.2, 0.83, "brass")
            for x in (19, 25):
                add("leather", f"box(3.9,77,1.4,bevel=0.4) | move({side * x},0,11.4)")
                for y in (-19, -10, 10, 19):
                    rivet(side * x, y, 12, 0.76, "steel")
        arch = mirror([(0, 42), (11, 32), (16, 21), (16, -33), (0, -42)])
        plate("brass", arch, 11, 12.4)
        plate("dark", arch, 12.35, 13, 0.92)
        plate("steel", arch, 12.95, 13.55, 0.82)
        plate("navy", arch, 13.5, 14.1, 0.74)
        for y in (-29, 27):
            wings = [(10, y + 1), (29, y + 9), (27, y), (10, y - 6)]
            pair("steel", wings, 11.5, 2.4)
            pair("dark", wings, 13.8, 0.6, scale=0.81)
            for x in (-21, 21):
                rivet(x, y + 2, 14.4, 1.25, "brass")
        for sign in (-1, 1):
            for i in range(3):
                y = (15 + 6 * i) * sign
                chevron = [(0, y + 4 * sign), (-8, y - 2 * sign), (-7, y - 5 * sign), (0, y - sign), (7, y - 5 * sign), (8, y - 2 * sign)]
                plate("silver" if i == 0 else "brass", chevron, 14, 15 + 0.12 * i)
        plate("steel", radial(4, [27, 11]), 13.6, 16.4, bevel=0.2)
        plate("dark", radial(4, [21, 9]), 16.3, 17)
        jewel(0, 0, 17, 8.6, 12.4, "purple")
        for x in (-18, 18):
            rivet(x, 0, 17, 1.28, "brass")

    def citadel():
        outline = mirror([(0, 46), (12, 29), (24, 25), (36, 34), (34, 9), (28, -11), (18, -27), (0, -46)])
        frame(outline, "leather", "brass")
        ring("gold", 21, 0.85, 11.4)
        ring("brass", 18, 1.5, 11.5)
        for x, y in radial(12, [19.5], 15):
            rivet(x, y, 11.35, 0.82, "steel")
        for sign in (-1, 1):
            for x, y in [(8, 32), (19, 24), (31, 26), (30, 4), (26, -6), (20, -16), (14, -26), (6, -35)]:
                rivet(sign * x, y, 10.2, 0.86, "dark")
        for i in range(4):
            tip = 32 - i * 4.2
            y = 25 - i * 12
            wing = [(6, y - 20), (tip - 6, y - 12), (tip, y), (tip - 8, y - 5), (6, y - 10)]
            feathers(wing, 12.25 + i * 0.52, "brass")
        crown = mirror([(0, 29), (6, 17), (6, 9), (10, 9), (10, 15), (15, 15), (14, 2), (8, -2), (9, -12), (0, -27)])
        plate("gold", crown, 12.3, 15.6, bevel=0.09)
        plate("steel", crown, 15.55, 16, 0.87)
        gate = mirror([(0, 11), (6, 4), (6, -10), (0, -20)])
        plate("navy", gate, 15.95, 16.7)
        jewel(0, -3, 16.7, 5.5, 11.5, "fire", "gold")
        jewel(0, 33.5, 11.4, 3.7, 6, "ivory")
        plate("gold", radial(4, [4, 1.5]), 16, 16.7, y=16)
        jewel(0, -34, 11.5, 3, 5, "ivory")

    def thorns():
        frame(radial(8, [29, 26], 22.5), "leather", "steel")
        ring("steel", 21.7, 2, 11.15)
        for index in range(8):
            angle = index * 45
            leaf = [(12, -1), (23, -5), (29, -4), (33, 2), (27, 1), (22, 5)]
            plate("dark", leaf, 8.5, 12.8, angle=angle)
            plate("steel", [(17, -1), (26, -3), (33, 2), (26, 0)], 12.7, 13.65, angle=angle)
            plate("brass", [(3, 0), (12, -5.8), (20, 0), (12, 5.8)], 11.4, 13.2, angle=angle)
            plate("leather", [(5, 0), (12, -4.5), (18, 0), (12, 4.5)], 13, 14, angle=angle)
        for x, y in radial(8, [13]):
            rivet(x, y, 14, 1.04, "brass")
        for x, y in radial(8, [26], 22.5):
            rivet(x, y, 10.2, 1.15)
        plate("dark", radial(8, [10, 7], 22.5), 13.8, 15)
        jewel(0, 0, 15, 7.5, 8.5, "red")

    designs = {"Shield_White": roundel, "Shield_Blue": kite, "Shield_Purple": tower, "Shield_Orange": citadel, "Shield_Thorns": thorns}
    designs[item_id]()
