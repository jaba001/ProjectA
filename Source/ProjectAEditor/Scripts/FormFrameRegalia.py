from math import cos, pi, sin


def points(values):
    return "[" + ",".join("(" + ",".join(f"{v:.5f}" for v in p) + ")" for p in values) + "]"


def panel(add, key, xy, z, depth):
    profile = points((x, -y) for x, y in xy)
    add(key, f'extrude({profile},{z-depth/2},{z+depth/2},axis="z")')


def line(add, key, xy, z, radius):
    path = points((x, y, z) for x, y in xy)
    add(key, f"tube({path},{radius},segs=7,smooth=1)")


def jewel(add, key, x, y, z, radius, height):
    for material, scale, offset in [("dark", 1.23, 0.0), ("gold", 1.11, 0.22), (key, 0.90, 0.45)]:
        shape = f"sphere(1,segs=6,rings=4) | scale({abs(radius)*scale},{height*scale},{abs(radius)*0.53})"
        add(material, f"{shape} | move({x},{y},{z+radius*offset})")


def grip(add, low, high, width, trim, wrap):
    add("dark", f"cyl({width},{high-low},segs=12) | move(0,{(high+low)/2},0)")
    count = round((high - low) / 1.65)
    for i in range(count):
        pos = low + (high - low) * (i + 0.5) / count
        add(wrap, f"cyl({width+0.08},{(high-low)/count*0.88},segs=12) | rot_z(-11) | move(0,{pos},0)")
    for y in (low, high):
        add(trim, f"cyl({width+0.4},1.35,segs=12) | move(0,{y},0)")


def blade(item_id, add):
    short = "Dagger" in item_id
    tier = ["White", "Blue", "Purple", "Orange"].index(item_id.split("_")[-1])
    large = tier == 2 and not short
    gem = ("steel", "teal", "chaos" if short else "purple", "purple" if short else "red")[tier]
    trim = ("brass", "silver", "gold", "gold")[tier]
    mid = ("steel", "navy", "navy", "dark")[tier]
    edge = ("silver", "silver", "silver", "steel" if short else "silver")[tier]
    start = 12 if large else 7.5
    low = -17 if large else -7.5
    grip(add, low, start, 1.72, trim, "leather")
    height = (25, 29, 32, 33)[tier] if short else (71, 79, 105, 85)[tier]
    width = (2.9, 3.3, 3.8, 4.4)[tier] if short else (3.4, 4.9, 7.3, 5.2)[tier]
    # Vary the silhouette and the path of the inlay with each crest.
    # 문장마다 외곽선과 상감 장식이 흐르는 선을 다르게 구성한다.
    shapes = [
        [(0, 0.94, 0), (0.14, 1, 0), (0.76, 0.73, 0), (0.9, 0.48, 0), (1, 0.012, 0)],
        [(0, 0.73, 0), (0.12, 1.1, 0), (0.19, 0.95, 0), (0.67, 0.72, 0), (0.79, 0.85, 0), (1, 0.012, 0)],
        [(0, 0.9, 0), (0.09, 1.06, 0), (0.18, 0.77, 0), (0.23, 0.9, 0), (0.77, 0.86, 0), (0.91, 0.6, 0), (1, 0.012, 0)],
        [(0, 0.72, 0), (0.16, 1.05, 0), (0.26, 0.72, 0), (0.56, 0.61, 0), (0.77, 1, 0), (0.81, 0.76, 0), (1, 0.012, 0)]
    ]
    if short:
        shapes[1] = [(0, 0.8, 0), (0.22, 1.0, -0.1), (0.51, 0.74, 0.05), (0.72, 0.63, 0.42), (1, 0.01, 1.52)]
        shapes[2] = [(0, 0.99, 0), (0.26, 0.72, -0.23), (0.4, 0.97, -0.19), (0.66, 0.62, 0.1), (0.88, 0.4, 0.72), (1, 0.01, 1.35)]
        shapes[3] = [(0, 0.89, 0), (0.15, 1.03, 0), (0.28, 0.63, 0.22), (0.61, 0.86, 0.56), (0.76, 0.48, 0.22), (1, 0.01, -0.6)]
    rows = shapes[tier]
    for material, breadth, depth, reach in [(edge, 1, 0.94, 1), (mid, 0.59, 1.17, 0.99), (gem if tier else "silver", 0.13, 1.32, 0.94)]:
        sections = []
        for t, span, shift in rows:
            x = shift * width
            w = width * span * breadth
            d = depth * (1 - t * 0.4) * min(1, span * 4)
            profile = points([(x - w, 0), (x, -d), (x + w, 0), (x, d)])
            sections.append(f"({start+t*height*reach},poly2d({profile}))")
        add(material, "loft([" + ",".join(sections) + "]) | normals(crease_deg=20)")
    radius = (6.5 if short else 11.5) + tier * 1.25 + (4.3 if large else 0)
    for side in (-1, 1):
        wing = [(0, -2), (0.46, -1.7), (0.9, -2.9), (1, 0.3), (0.55, 2.6), (0, 3)]
        if tier:
            wing = [(0, -2.5), (0.58, -1), (0.88, 2), (1, 8 + tier), (0.57, 4.2), (0.20, 3), (0, 4)]
        factor = (0.64 if short else 1) * (-1 if short and side < 0 and tier == 1 else 1)
        panel(add, trim, [(x * side * radius, start + y * factor) for x, y in wing], 0, 3.6)
        if tier > 1:
            plume = [(0.15, 1), (0.49, 0), (0.82, -4), (0.68, 2), (0.45, 3)]
            panel(add, "brass", [(x * side * radius, start - y * factor - 1) for x, y in plume], 0, 2.4)
        for face in (-1, 1):
            if tier:
                detail = [(0.2, 0.6), (0.71, 1.2), (0.91, 6.8), (0.58, 3)]
                panel(add, mid, [(x * side * radius, start + y * factor) for x, y in detail], face * 1.85, 0.28)
            if tier > 1:
                line(add, gem, [(side * radius * 0.38, start + factor * 1.45), (side * radius * 0.78, start + factor * 3.4)], face * 2.05, 0.27)
    add(trim, f"sphere(1,segs=8,rings=6) | scale(2.65,3.1,2.4) | move(0,{low-2.5},0)")
    for face in (-1, 1):
        jewel(add, gem, 0, start + 1.1, face * 1.7, face * (1.48 if short else 2.1), 2.5 if short else 3.7)
        for s in (-1, 1):
            for k in (0.44, 0.63):
                add("brass" if tier != 1 else "steel", f"sphere(0.38,segs=8,rings=5) | move({radius*s*k},{start+0.48},{face*1.84})")
        if tier:
            jewel(add, gem, 0, low - 2.5, face * 1.7, face * 1.1, 1.45)
        if tier:
            for dy, r in [(9, 1.52), (14.1, 0.92), (17.7, 0.5)] if not short else [(6.7, 0.71)]:
                jewel(add, gem, 0, start + dy, face, face * r, r * 1.62)
            if not short:
                filigree = [(0, start + 18), (-1.1, start + 24), (0, start + 32), (1.1, start + 24), (0, start + 18)]
                line(add, trim, filigree, face * 1.16, 0.23)
                line(add, gem, [(0, start + 31), (0, start + height * 0.77)], face * 0.99, 0.26)
        if tier == 3:
            for s in [-1, 1]:
                feather = [(0.22, 0), (0.67, -2), (1.1, -7), (0.76, -1), (0.32, 2)]
                panel(add, "brass", [(s * radius * x, start + y * (0.56 if short else 1.0)) for x, y in feather], face * 1.44, 0.48)
                jewel(add, "gold", s * radius * 0.78, start + 3.4 * (0.64 if short else 1), face * 1.98, face * 0.51, 0.93)


def bow(item_id, add):
    tier = ["White", "Blue", "Purple", "Orange"].index(item_id.split("_")[-1])
    gem = ("steel", "teal", "purple", "ice")[tier]
    trim = ("brass", "silver", "gold", "gold")[tier]
    length = (53, 64, 67, 72)[tier]
    limb = ("wood", "wood", "leather", "navy")[tier]
    grip(add, -8, 8, 1.8, trim, "leather")
    # The feather contours frame a different constellation on each bow.
    # 각 활의 별자리를 서로 다른 깃털 윤곽으로 감싼다.
    for sign in (1, -1):
        def arc(x, y):
            return (x, sign * y * length / 64)

        outer = [arc(-1.8, 7), arc(-5, 15), arc(-6, 22), arc(-4, 30), arc(1, 40), arc(12, 52), arc(13, 58), arc(11, 64)]
        inner = [arc(13.6, 62), arc(16, 56), arc(15.5, 51), arc(7, 38), arc(3.6, 28), arc(2.5, 18), arc(1.7, 7)]
        panel(add, limb, outer + inner, 0, 3.5)
        line(add, trim, outer, 0, 0.78)
        line(add, "dark", inner, 0, 0.48)
        line(add, "silver" if tier < 3 else "ice", [arc(0, 7), arc(-1.8, 20), arc(0, 29), arc(5, 39), arc(14, 52)], 1.78, 0.46)
        line(add, "brass", [arc(0, 7), arc(-1.8, 20), arc(0, 29), arc(5, 39), arc(14, 52)], -1.78, 0.46)
        if tier:
            for index in range(tier + 1):
                root = 14 + index * 6
                reach = 10 + (tier - index) * 2.4
                feather = [arc(-2, root - 3), arc(-reach + 3, root + 2), arc(-reach, root + 12), arc(-9, root + 7), arc(-1, root + 6)]
                panel(add, trim, feather, 0, 2.7)
                for face in (-1, 1):
                    inlay = [arc(-4, root), arc(-reach + 4, root + 3), arc(-reach + 1.8, root + 9), arc(-8, root + 5)]
                    panel(add, ("navy", "teal", "ivory", "ice")[tier], inlay, face * 1.42, 0.22)
        for face in (-1, 1):
            jewel(add, gem, -1.8, sign * length * 0.30, face * 1.7, face * (1.62 + 0.35 * tier), 3.8 + 0.62 * tier)
            if tier > 1:
                jewel(add, gem, 4.3, sign * length * 0.60, face * 1.73, face * 1.34, 2)
                for i in range(3):
                    x, y = arc(-1 + i, 29 + i * 2.65)
                    add("gold", f"sphere(0.65,segs=6,rings=4) | move({x},{y},{face*1.86})")
        cap = [arc(10.5, 50), arc(12, 58), arc(10, 65 + tier), arc(17, 59), arc(17.8, 54), arc(16, 49)]
        panel(add, trim, cap, 0, 3.9)
        if tier >= 2:
            panel(add, gem, [arc(13, 54), arc(9 - tier, 61), arc(6 - tier, 71), arc(15, 61)], 0, 2.25)
    line(add, "ice" if tier == 3 else "ivory", [(16, -length * 0.87), (16, length * 0.87)], 0, 0.22)


def sigil(add, kind, y, z, accent):
    # Keep the element readable without relying on color.
    # 색상과 별개로 속성을 구별할 수 있도록 문양을 새긴다.
    if kind == "Lightning":
        glyph = [(1, 6), (-3.4, -0.7), (-0.5, -0.7), (-1.8, -6), (3.7, 1), (0.6, 1)]
    elif kind == "Fire":
        glyph = [(-3.6, 0), (-2.6, 3.8), (-1.2, 2), (0, 6), (3.3, 0), (3, -2.4), (0, -5), (-3, -2.8)]
    elif kind == "Chaos":
        glyph = [(-4, 0), (-1.7, 2.3), (0, 2.6), (1.7, 2.3), (4, 0), (0, -2.6)]
    elif kind == "Orange":
        loop = [(3.7 * cos(i * pi / 12), y + 2.8 * sin(i * pi / 6)) for i in range(25)]
        line(add, "glow", loop, z, 0.67)
        return
    else:
        glyph = [(0, 5.9), (1.1, 1.35), (3.9, 0), (1.1, -1.35), (0, -5.9), (-1.1, -1.35), (-3.9, 0), (-1.1, 1.35)]
    panel(add, accent, [(x, y + dy) for x, dy in glyph], z, 0.48)
    if kind == "Chaos":
        panel(add, "dark", [(0, y + 2.6), (0.85, y), (0, y - 2.6), (-0.85, y)], z + 0.32, 0.3)
    if kind == "Cold":
        for side in (-1, 1):
            line(add, "ice", [(-2.8, y + side * 3.3), (2.8, y - side * 3.3)], z, 0.36)
    if kind == "Fire":
        panel(add, "glow", [(0, y + 1.2), (1.5, y - 2), (0, y - 4.6), (-1.5, y - 2)], z + 0.32, 0.3)


def quiver(item_id, add):
    kind = item_id.split("_")[-1]
    accents = {"White": "steel", "Blue": "teal", "Cold": "ice", "Fire": "fire", "Lightning": "lightning", "Chaos": "chaos", "Orange": "gold"}
    gem = accents[kind]
    common = kind in ("White", "Blue")
    size = {"White": 7.4, "Blue": 10.0, "Orange": 10.4}.get(kind, 8.8)
    height = 40 if kind == "White" else 46
    trim = "brass" if kind == "White" else "silver" if kind == "Blue" else "gold"
    main = "leather" if kind != "Orange" else "dark"
    add(main, f"cyl({size*0.76},{height},{size},segs=16) | move(0,{height/2},0)")
    add("dark", f"cyl({size},0.9,segs=16) | move(0,{height},0)")
    for i in range(8):
        a = i * pi / 4
        x, z = sin(a) * size, cos(a) * size
        path = points([(x * 0.76, 2, z * 0.76), (x, height, z)])
        add("wood" if common else "brass", f"tube({path},0.24,segs=7,smooth=1)")
        for yy in (5, height - 7):
            s = 0.76 + 0.24 * yy / height
            add(trim, f"sphere(0.57,segs=8,rings=5) | move({x*s},{yy},{z*s})")
    for offset, r in [(1.5, size * 0.82), (height - 3, size + 0.35)]:
        add("dark", f"cyl({r},5,segs=16) | move(0,{offset},0)")
        for y in (offset - 2.2, offset + 2.2):
            add(trim, f"cyl({r+0.3},1.15,segs=16) | move(0,{y},0)")
        add(gem if not common else "wood", f"cyl({r+0.16},1.15,segs=16) | move(0,{offset},0)")
    for i in range(4 if kind == "White" else 6):
        angle = i * pi * 0.76
        x, z = size * 0.6 * sin(angle), size * 0.58 * cos(angle)
        end = height + 15 + 3.4 * sin(i * 4.6)
        add("wood", f"cyl(0.45,{end-height+0.8},segs=7) | move({x},{(height+end)/2},{z})")
        for side in (-1, 1):
            wing = [(x, end - 2), (x + side * 1.8, end - 0.7), (x + side * 1.8, end - 7), (x, end - 10)]
            panel(add, gem if side > 0 else "ivory", wing, z, 0.36)
        add(trim, f"cyl(0.62,1.35,segs=8) | move({x},{end},{z})")
    y = height * 0.58
    for mat, w, h, d, depth in [("leather", 6.8, 13.6, -1.82, 3.68), (trim, 6.6, 13, 0.3, 1.1), ("dark", 5.6, 11, 1.0, 1.1)]:
        panel(add, mat, [(0, y + h), (w, y), (0, y - h), (-w, y)], size + d, depth)
    for side in (-1, 1):
        for i in range(6):
            x = (1 - abs(i - 2.5) / 3) * 4.96
            add(trim, f"sphere(0.27,segs=6,rings=4) | move({x*side},{y+(i-2.5)*3.06},{size+1.55})")
    if not common:
        for side in (-1, 1):
            for i in range(2 if kind == "Orange" else 1):
                rise = y - i * 5
                wing = [(side * 3, rise + 6), (side * 8, rise + 8), (side * 11, rise + 14), (side * 10, rise + 5), (side * 5, rise)]
                panel(add, "brass" if kind == "Orange" else "steel", wing, size * 0.76, 2)
    sigil(add, kind, y, size + 1.72, gem)
