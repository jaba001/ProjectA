import argparse
from math import cos, sin, tau

import FormFrameEquipment as E
from TownResidentRig import Rig

WORK = E.PROJECT / "Saved/FormFrame/Residents"
DYES = {
    "ink": "181321", "umber": "3f2230", "saddle": "653828", "nut": "925032", "russet": "c05a2b", "wheat": "dda049", "apricot": "eb9564",
    "linen": "f4dab1", "milk": "fff1d3", "rose": "bf4f44", "wine": "80243a", "garnet": "af2636", "pine": "1e503f", "moss": "709842",
    "petrol": "15454a", "lagoon": "14787c", "mint": "76cfbb", "indigo": "292747", "plum": "593060", "orchid": "975782", "marine": "2d4a76",
    "snow": "d5dfed", "storm": "596078", "silverfur": "8795a5", "peach": "e5897b", "cocoa": "422a2d", "oak": "844628",
}
E.FINISH.update({key: (color, 0, 0.79, 0) for key, color in DYES.items()})
E.FINISH.update({
    "gilt": ("ecad49", 0.56, 0.34, 0), "jet": ("160f19", 0.02, 0.21, 0), "glint": ("fff8e1", 0, 0.23, 0.32),
    "elixir": ("23daba", 0.18, 0.21, 0.35), "amber": ("e98224", 0.18, 0.29, 0.14), "opal": ("8ba1fa", 0.16, 0.31, 0.32),
})

# Face, trade, coat, lining, accent, fur and light markings.
# 얼굴, 직업, 겉감, 안감, 강조색, 털과 밝은 무늬 색을 지정한다.
PATTERNS = {
    "Hearth": ("fox", "host", "wine", "linen", "garnet", "russet", "linen"),
    "SnowInn": ("bear", "host", "marine", "milk", "lagoon", "snow", "linen"),
    "Tavern": ("bear", "host", "saddle", "wheat", "pine", "nut", "linen"),
    "TeaHouse": ("hare", "host", "petrol", "linen", "rose", "linen", "milk"),
    "MoonInn": ("cat", "host", "plum", "snow", "indigo", "storm", "snow"),
    "Quayside": ("otter", "host", "indigo", "milk", "marine", "nut", "linen"),
    "Honey": ("badger", "host", "pine", "linen", "wheat", "storm", "milk"),
    "Elixir": ("cat", "brew", "petrol", "mint", "indigo", "indigo", "storm"),
    "Hemlock": ("cat", "brew", "plum", "orchid", "wine", "ink", "storm"),
    "Fern": ("fox", "brew", "pine", "linen", "moss", "nut", "linen"),
    "Coral": ("otter", "brew", "marine", "mint", "lagoon", "nut", "linen"),
    "Cinder": ("bear", "brew", "wine", "wheat", "saddle", "cocoa", "wheat"),
    "Morel": ("hare", "mushroom", "pine", "milk", "garnet", "wheat", "linen"),
    "Frost": ("owl", "brew", "marine", "snow", "petrol", "snow", "milk"),
    "Lapidary": ("owl", "gem", "indigo", "wheat", "lagoon", "nut", "linen"),
    "Pearl": ("otter", "gem", "petrol", "snow", "lagoon", "nut", "linen"),
    "Jade": ("hare", "gem", "pine", "linen", "rose", "snow", "milk"),
    "Amethyst": ("cat", "gem", "plum", "snow", "orchid", "silverfur", "milk"),
    "Goldsmith": ("badger", "gem", "wine", "wheat", "saddle", "storm", "linen"),
    "Sewing": ("hare", "tailor", "lagoon", "linen", "rose", "linen", "milk"),
    "Velvet": ("fox", "tailor", "wine", "linen", "plum", "cocoa", "wheat"),
    "Weaver": ("otter", "tailor", "marine", "milk", "lagoon", "nut", "linen"),
    "Tanner": ("badger", "boots", "saddle", "linen", "pine", "storm", "snow"),
    "Tracker": ("fox", "boots", "pine", "wheat", "saddle", "russet", "linen"),
    "Furrier": ("bear", "boots", "indigo", "milk", "marine", "silverfur", "snow"),
    "Elder": ("owl", "straw", "petrol", "linen", "wine", "silverfur", "milk"),
    "Harvest": ("hare", "straw", "pine", "milk", "saddle", "nut", "linen"),
    "Sage": ("owl", "reed", "ink", "linen", "pine", "cocoa", "milk"),
    "Captain": ("otter", "captain", "indigo", "linen", "wine", "nut", "linen"),
    "Mechanic": ("badger", "gear", "petrol", "wheat", "saddle", "cocoa", "linen"),
    "Dean": ("owl", "wizard", "indigo", "snow", "plum", "nut", "milk"),
    "Briar": ("fox", "antlers", "pine", "milk", "moss", "nut", "linen"),
    "Luna": ("cat", "antlers", "marine", "snow", "indigo", "snow", "milk"),
    "Baron": ("cat", "crown", "ink", "rose", "wine", "storm", "snow"),
    "Regent": ("bear", "crown", "marine", "linen", "wine", "nut", "wheat"),
    "Abbot": ("owl", "crown", "linen", "wheat", "wine", "nut", "milk"),
    "Ringmaster": ("fox", "gear", "wine", "wheat", "indigo", "russet", "linen"),
    "Nomad": ("fox", "wrap", "petrol", "linen", "lagoon", "wheat", "linen"),
    "Blossom": ("hare", "flowers", "wine", "linen", "rose", "linen", "milk"),
    "Magus": ("owl", "wizard", "plum", "mint", "indigo", "indigo", "storm"),
    "Scholar": ("badger", "reed", "wine", "linen", "petrol", "cocoa", "linen"),
}


class Resident:
    def __init__(self, name):
        self.rig = Rig(name == "Hearth")
        self.bone = 0
        self.species, self.trade, self.coat, self.lining, self.accent, self.fur, self.light = PATTERNS[name]

    def part(self, dye, shape, x=0, y=0, z=0, tilt=0):
        self.rig.parts[f"p{len(self.rig.parts):03d}"] = self.bone
        if tilt:
            shape += f" | rot_z({tilt})"
        self.add(dye, f"{shape} | move({x},{y},{z})")

    def oval(self, dye, x, y, z, w, h, d, tilt=0, n=14):
        self.part(dye, f"sphere(1,segs={n},rings={n // 2 + 1}) | scale({w},{h},{d})", x, y, z, tilt)

    def band(self, dye, y, w, d, radius, z=0):
        self.part(dye, f"torus({w},{radius},segs=32,tube_segs=8) | scale(1,1,{d / w})", 0, y, z)

    def ring(self, dye, x, y, z, radius, width):
        self.part(dye, f'torus({radius},{width},segs=24,tube_segs=8,axis="z")', x, y, z)

    def line(self, dye, radius, *knots, tip=None):
        end = radius if tip is None else tip
        self.part(dye, f"tube({list(knots)},{radius},r_end={end},segs=9,smooth=3,cap=True)")

    def profile(self, dye, rows, x=0, y=0, z=0, tilt=0):
        sections = ",".join(f"({level},ellipse({width},{depth},segs=28))" for level, width, depth in rows)
        self.part(dye, f"loft([{sections}],closed_caps=True)", x, y, z, tilt)

    def button(self, dye, x, y, z, size):
        self.oval("gilt", x, y, z, size, size, size * 0.48)
        self.oval(dye, x, y, z + size * 0.36, size * 0.72, size * 0.72, size * 0.32)

    def flower(self, x, y, z, size):
        for i in range(5):
            a = tau * i / 5
            self.oval(self.lining, x - size * sin(a), y + size * cos(a), z, size * 0.67, size, size * 0.54, 72 * i, 10)
        self.oval("gilt", x, y, z + 1, size * 0.82, size * 0.82, size * 0.6)

    def clothes(self):
        for s in (-1, 1):
            self.profile("cocoa", [(2, 10, 14), (13, 10, 11), (25, 9, 9), (37, 11, 10), (64, 10, 9)], s * 12)
            self.oval("saddle", s * 12, 10, 6, 11.5, 10, 17)
            self.oval("ink", s * 12, 4, 6, 12, 4, 18)
            self.part("nut", "cyl(11,6,segs=16)", s * 12, 34, 0)
        self.bone = 1
        self.profile(self.coat, [(31, 32, 24), (36, 34, 25), (57, 30, 23), (86, 23, 17), (111, 25, 19), (121, 23, 17), (131, 13, 12), (140, 11, 10)])
        self.band(self.accent, 36, 33, 24, 2)
        self.band("gilt", 40, 33.6, 25.1, 0.8)
        self.oval(self.lining, 0, 106, 10, 16, 24, 10)
        self.profile("saddle", [(78, 26, 20), (87, 25, 19), (89, 24, 18)])
        self.part("gilt", "box(11,9,3,bevel=1)", 0, 84, 19)
        self.part("umber", "box(7,5,2,bevel=0.7)", 0, 84, 20)
        for s in (-1, 1):
            self.oval(self.coat, s * 25, 109, 0, 12, 16, 15, 18 * s)
            self.oval(self.lining, s * 31, 92, 5, 10, 17, 11, 14 * s)
            self.oval(self.lining, s * 31, 85, 14, 10, 10, 15)
            self.oval(self.accent, s * 30, 86, 23, 10, 9, 5)
            self.oval(self.fur, s * 28, 87, 29, 8.4, 8, 9.5)
            self.oval(self.light, s * 22, 90, 32, 4, 4.5, 5)
            self.oval(self.accent, s * 11, 120, 15, 7, 17, 5, -38 * s)
            self.line("gilt", 0.82, (s * 18, 124, 18), (s * 12, 115, 20), (0, 106, 21))
        self.band(self.accent, 129, 18, 16, 5)
        self.band(self.lining, 132, 17, 16, 3)
        self.button("amber", 0, 106, 21, 4.6)

    def eyes(self, x, y, z, radius, iris):
        for s in (-1, 1):
            self.oval("ink", s * x, y, z, radius, radius * 1.15, 3.1, n=20)
            self.oval(iris, s * x, y - 0.5, z + 1, radius * 0.89, radius * 0.99, 2.9, n=20)
            self.oval("jet", s * x, y + 0.25, z + 2, radius * 0.66, radius * 0.91, 2.8, n=20)
            self.oval("glint", s * x - 1.2, y + 1.9, z + 4.6, 1.21, 1.28, 0.65, n=12)
            self.oval("milk", s * x + 1.1, y - 1.8, z + 4.54, 0.44, 0.44, 0.32, n=10)

    def ears(self):
        for s in (-1, 1):
            self.profile(self.fur, [(0, 11, 7), (7, 12, 7), (21, 5, 4), (28, 1, 1)], s * 17, 167, 0, -22 * s)
            self.profile("umber", [(0, 8, 3), (6, 8, 3), (20, 0.7, 0.5)], s * 18, 170, 5, -22 * s)
            self.oval("peach", s * 21, 177, 7, 4.2, 8, 1.8, -21 * s)

    def muzzle(self):
        for s in (-1, 1):
            self.oval(self.light, s * 13.2, 146.5, 14, 14, 8.6, 8.5, 16 * s, 22)
            self.oval(self.light, s * 5.2, 145, 21, 7.5, 6.1, 6.2, 11 * s, 20)
            self.line("umber", 0.62, (0, 144, 27), (s * 3, 142.4, 26.9), (s * 6.5, 143.6, 27.2), tip=0.31)
            for i in range(3):
                self.oval("nut", s * (8.4 + i * 1.7), 147 - i % 2 * 1.7, 26 - i * 1.05, 0.48, 0.52, 0.46, n=8)
        self.oval("jet", 0, 148, 26, 4.1, 2.8, 2.5, n=20)
        self.oval("storm", -1, 149.4, 28, 1.2, 0.44, 0.33, n=10)

    def glasses(self):
        for s in (-1, 1):
            self.ring("gilt", s * 10.7, 155, 25.6, 8.2, 0.89)
            self.line("gilt", 0.82, (s * 19, 156, 25.5), (s * 24, 157, 14), (s * 26, 158, 1))
        self.line("gilt", 0.85, (-3, 156, 25.6), (0, 157, 26), (3, 156, 25.6))

    def owl(self):
        for s in (-1, 1):
            self.oval(self.light, s * 10, 155, 16, 14.2, 14.5, 6, -18 * s, 24)
            self.oval(self.fur, s * 12, 166, 15.5, 13.8, 6.4, 4.9, 21 * s, 20)
            self.oval(self.light, s * 10, 164, 20, 10, 3.4, 3.1, 21 * s)
            for i in range(3):
                self.oval(self.light, s * (4.4 + 5 * i), 141 + 1.1 * i, 15 - 0.7 * i, 3.4, 6.4, 3.5, 10 * s)
        self.eyes(10.7, 155, 21.3, 6.35, "amber")
        self.profile("wheat", [(0, 0.4, 0.3), (7, 4.8, 4.6), (10, 4, 4.4), (12, 1, 1)], 0, 141, 22)
        if self.trade in ("gem", "straw", "wizard"):
            self.glasses()

    def face(self):
        self.bone = 2
        self.oval(self.fur, 0, 156, 0, 26, 23, 22, n=32)
        self.oval(self.light, 0, 143, 10, 18, 10, 12, n=22)
        if self.species == "owl":
            self.owl()
            return
        if self.species in ("cat", "fox") and self.trade not in ("brew", "wrap", "gear"):
            self.ears()
        for s in (-1, 1):
            if self.species == "hare":
                if self.trade not in ("mushroom", "straw"):
                    self.oval(self.fur, s * 17, 182, 0, 7.6, 20, 5, -21 * s, 20)
                    self.oval("peach", s * 18, 184, 3, 4.6, 15, 2.7, -21 * s, 18)
                self.oval("peach", s * 17.5, 150, 17, 4.8, 2.8, 2)
            if self.species in ("bear", "otter", "badger"):
                radius = 10 if self.species == "bear" else 7
                self.oval(self.fur, s * 21, 170, 0, radius, radius, 6, n=20)
                self.oval("umber", s * 21, 170, 3, radius * 0.72, radius * 0.72, 4)
                self.oval("nut", s * 21, 170, 5, radius * 0.5, radius * 0.5, 2.4)
            if self.species in ("cat", "fox"):
                for i in range(2):
                    self.profile(self.light, [(0, 6, 6), (6, 5, 5), (15, 0.4, 0.5)], s * (17 + 2 * i), 141 + 6 * i, 10, -s * (75 - i * 11))
            if self.species == "badger":
                self.oval("ink", s * 12.5, 157, 15, 9.4, 14.1, 6, -36 * s, 22)
                self.oval(self.light, 4.4 * s, 164, 19.6, 3.6, 9, 2.3, -17 * s)
            else:
                self.oval(self.light, s * 11, 165, 18.7, 4.5, 1.6, 1.5, -12 * s)
        if self.species == "cat":
            for i in (-1, 0, 1):
                self.oval("ink", i * 4, 170, 17.5, 1.45, 4.9, 1.75, -i * 13)
        self.eyes(10.7, 156, 19.5, 5.3 if self.species == "cat" else 4.55, "elixir" if self.species == "cat" else "amber")
        self.muzzle()
        if self.trade in ("gear", "reed"):
            self.glasses()

    def host(self):
        self.profile(self.lining, [(40, 21, 5), (45, 22, 5), (59, 21, 5), (79, 16, 4)], 0, 0, 21)
        self.oval(self.coat, 0, 56, 25, 10, 7, 1.9)
        self.line(self.accent, 1, (-10, 59, 26), (0, 58, 27), (10, 59, 26))
        for s in (-1, 1):
            self.oval(self.accent, s * 8, 122, 22, 9, 5.1, 4.1, 15 * s)
        self.button("elixir", 0, 122, 25, 4.3)
        self.ring("gilt", 0, 100.5, 22, 3.1, 0.91)
        self.part("gilt", "cyl(1,7)", 0, 94, 22)
        self.part("gilt", "box(3,2,1.6,bevel=0.4)", 1, 91, 22)
        x = -22
        self.part("saddle", "cyl(8,17,r_top=7,segs=12)", x, 101, 33)
        for y in (94, 106):
            self.part("gilt", "cyl(8.2,2,segs=16)", x, y, 33)
        self.ring("gilt", x - 8, 100, 33, 5, 1.6)
        for dx, dy, dz, size in [(0, 0, 0, 6), (4, -1, 1, 4.3), (-4, -1, 2, 4), (-2, -3, 5, 3)]:
            self.oval("milk", x + dx, 110 + dy, 33 + dz, size, size * 0.8, size)

    def bonnet(self):
        self.oval(self.lining, 0, 176, -2, 18, 9, 18, n=24)
        for i in range(9):
            a = (i - 4) * 0.32
            self.oval(self.lining, 16 * sin(a), 176 - 3 * abs(a), 16 * cos(a), 4.4, 6, 4.4, n=12)
        self.oval(self.accent, 0, 173, 11, 17, 2.8, 11)
        self.flower(12, 174, 19, 3.4)

    def potion(self):
        x = -23
        shade = {"wine": "fire", "plum": "opal", "pine": "amber"}.get(self.coat, "elixir")
        self.oval(shade, x, 104, 33, 10, 10, 10, n=24)
        self.oval("glint", x - 4, 108, 41, 1.4, 2.6, 1, -26)
        self.oval("glint", x - 1, 110, 41, 0.84, 0.84, 0.5)
        self.part("saddle", "cyl(4,13)", x, 117, 33)
        for y, r, h, dye in [(112, 7, 2, "gilt"), (115, 5, 5, shade), (119, 6, 3, "gilt")]:
            self.part(dye, f"cyl({r},{h},segs=16)", x, y, 33)
        self.line("pine", 1.2, (26, 90, 31), (26, 104, 32), (32, 118, 32))
        for i in range(4):
            s = 1 if i % 2 else -1
            self.oval("moss" if s == 1 else "pine", 31 + s * 4, 102 + i * 5, 32, 3, 8, 2, -s * 40)

    def spool(self):
        for y in (95, 113):
            self.part("wheat", "cyl(9,2,segs=16)", -25, y, 32)
        self.part(self.accent, "cyl(7,16,segs=20)", -25, 104, 32)
        for i in range(6):
            self.part(self.accent, "torus(6.9,1.2,segs=20,tube_segs=7)", -25, 97 + i * 2.7, 32, i % 3 - 1)
        self.line("silver", 0.8, (26, 92, 31), (18, 114, 33))
        self.oval("gilt", 18, 114, 33, 1.5, 2.6, 1.3, 17)
        self.line(self.accent, 0.55, (18, 114, 34), (27, 115, 32), (35, 101, 30), (34, 91, 31))
        for s in (-1, 1):
            self.oval(self.accent, s * 8, 123, 22, 9, 6, 4, 20 * s)
        self.flower(0, 123, 26, 3)

    def jewel(self):
        shade = {"plum": "opal", "wine": "amber", "petrol": "ice"}.get(self.coat, "elixir")
        self.part("gilt", "cyl(9,3,segs=16)", -24, 95, 33)
        self.part(shade, "cone(1,11,12,segs=8)", -24, 102, 33)
        self.part(shade, "cone(11,6,5,segs=8)", -24, 110.5, 33)
        self.line("glint", 0.48, (-24, 113, 39), (-24, 108, 44), (-24, 101, 38))
        self.line("gilt", 1, (26, 93, 33), (24, 113, 33))
        self.ring("gilt", 23, 120, 33, 8, 1.5)
        for i in range(11):
            x = (i - 5) * 3.2
            self.oval("milk", x, 115 + x * x / 25, 22 - x * x / 42, 1.7, 1.7, 1.7, n=10)

    def boot(self):
        self.part("saddle", "cyl(7,18,segs=18)", -21, 109, 32)
        self.part(self.lining, "cyl(8.5,5,segs=18)", -21, 117, 32)
        self.oval("nut", -26, 100, 32, 13, 6.3, 8)
        self.oval("ink", -26, 95, 32, 13.5, 2.4, 8.4)
        for i in range(3):
            self.line("wheat", 0.85, (-27, 104 + i * 4, 38), (-21, 106 + i * 4, 39), (-17, 106 + i * 4, 38))
        self.band(self.lining, 128, 21, 18, 5)
        self.oval(self.accent, 13, 110, 19, 6, 17, 4, 15)

    def scroll(self):
        self.part("linen", "cyl(5.2,32,segs=16)", -23, 102, 32, -12)
        self.part(self.accent, "cyl(5.9,7,segs=16)", -23, 102, 32, -12)
        self.button("garnet", -23, 102, 38, 3.3)
        for s in (-1, 1):
            self.part("gilt", "cyl(6,3,segs=16)", -23 + 3.3 * s, 102 + s * 16, 32, -12)
        self.line("saddle", 1.9, (31, 9, 33), (30, 84, 34), (33, 134, 29))
        self.ring("gilt", 33, 139, 29, 6.2, 1.6)
        self.oval("elixir" if self.coat != "wine" else "amber", 33, 139, 29, 3.5, 5, 3.5)

    def brim(self, dye, width):
        self.profile(dye, [(170, 22, 20), (171, width - 1, width * 0.81), (173, width, width * 0.83), (177, 22, 20)])
        self.band("gilt", 172, width - 0.35, width * 0.82, 0.92)

    def hat(self):
        if self.trade == "mushroom":
            self.profile("linen", [(170, 21, 20), (172, 34, 30), (175, 38, 33)])
            self.profile("garnet", [(174, 38, 33), (179, 38, 33), (191, 29, 25), (197, 18, 15), (199, 8, 7)])
            for i in range(11):
                a = tau * i / 11
                self.oval("linen", 32 * sin(a), 182, 28 * cos(a), 4.6, 5 + i % 2, 4.5)
        elif self.trade in ("brew", "wizard"):
            self.brim(self.accent, 38)
            self.profile(self.coat, [(174, 26, 23), (180, 22, 20), (194, 14, 13), (201, 9, 9)])
            self.line(self.coat, 10.5, (0, 196, 0), (5, 205, 0), (16, 210, 1), (26, 206, 4), tip=1.5)
            self.band(self.lining, 180, 22, 20, 2.8)
            self.button("elixir" if self.trade == "brew" else "opal", 0, 181, 22, 5.8)
            self.line("gilt", 0.68, (25, 206, 4), (26, 195, 4))
            self.oval("amber", 26, 194, 4, 2.7, 4.3, 2.7, n=8)
            if self.species in ("cat", "fox"):
                for s in (-1, 1):
                    self.profile(self.fur, [(0, 7, 6), (8, 6, 4), (20, 0.5, 0.4)], s * 22, 173, 8, -19 * s)
                    self.oval("peach", s * 25.3, 182, 11.8, 2.9, 5.8, 1.8, -19 * s)
        elif self.trade == "boots":
            self.oval(self.accent, 0, 174, 0, 25, 9, 21, -7, 24)
            self.oval(self.coat, 0, 170, 16, 21, 3, 12, n=24)
            self.oval(self.lining, 22, 180, 12, 4, 14, 2.5, -36)
            self.button("amber", 15, 172, 19, 3.5)
        elif self.trade in ("straw", "reed"):
            self.brim("wheat", 37)
            if self.trade == "reed":
                self.profile("nut", [(173, 37, 31), (192, 3, 3), (194, 1, 1)])
                for i in range(18):
                    a = tau * i / 18
                    self.line("wheat", 0.6, (37 * sin(a), 173, 31 * cos(a)), (2 * sin(a), 193, 2 * cos(a)))
            else:
                self.profile("wheat", [(174, 23, 21), (186, 21, 18), (190, 16, 15)])
                for y in (181, 184, 187):
                    self.band("nut", y, 22 - (y - 181) / 4, 19 - (y - 181) / 4, 0.66)
                self.band(self.accent, 178, 23, 20, 3.3)
                self.flower(14, 178, 18, 3.9)
        elif self.trade in ("captain", "gear"):
            self.brim("indigo" if self.trade == "captain" else self.coat, 32)
            self.profile(self.coat, [(173, 21, 19), (191, 23, 21), (194, 21, 19)])
            self.band("gilt", 192, 22, 20, 1)
            self.band(self.accent, 179, 22, 20, 3.4)
            if self.trade == "captain":
                for s in (-1, 1):
                    self.oval("indigo", s * 14, 181, 18, 22, 10, 6, -22 * s)
                    self.line("gilt", 1.35, (0, 197, 21), (s * 15, 190, 22), (s * 32, 180, 20))
                self.button("garnet", 0, 185, 24, 6)
            elif self.species == "badger":
                self.button("linen", 0, 183, 22, 9)
                self.line("ink", 0.85, (0, 188, 29), (0, 183, 29.5), (4, 183, 29))
                for i in range(12):
                    a = tau * i / 12
                    self.part("gilt", "box(2,3.6,3,bevel=0.4)", 9 * sin(a), 183 + 9 * cos(a), 24, -30 * i)
            else:
                self.oval("garnet", 20, 194, 18, 5, 15, 3, -20)
                self.flower(16, 180, 21, 4)
        elif self.trade == "antlers":
            for s in (-1, 1):
                self.line("wheat", 3.1, (15 * s, 170, -3), (21 * s, 186, -5), (33 * s, 196, -4), (35 * s, 210, 0), tip=0.7)
                self.line("wheat", 2.3, (25 * s, 190, -5), (23 * s, 200, -4), (25 * s, 207, -3), tip=0.45)
                self.line("wheat", 2.2, (32 * s, 196, -4), (42 * s, 199, -1), (43 * s, 203, 1), tip=0.55)
                self.flower(s * 18, 171, 15, 4.3)
            self.button("opal", 0, 170, 19, 4.2)
        elif self.trade == "crown":
            self.band("gilt", 174, 20, 18, 3)
            for i in range(9):
                a = tau * i / 9
                self.profile("gilt", [(0, 7, 5), (5, 5, 4), (14, 0.75, 1)], 19 * sin(a), 173, 17 * cos(a))
                self.oval("garnet", 19 * sin(a), 187, 17 * cos(a), 1.8, 1.8, 1.8, n=10)
            self.button("opal", 0, 177, 22, 4)
        elif self.trade == "wrap":
            for i in range(3):
                self.oval(self.lining, 0, 174 + i * 4, 0, 28 - i, 9, 24, 11 * (-1) ** i, 24)
            self.button("elixir", 0, 177, 23, 6.3)
        elif self.trade == "gem":
            for i in range(11):
                a = (i - 5) * 0.24
                self.oval("gilt", 23 * sin(a), 170 + abs(a) * 2, 19 * cos(a), 3.2, 3.2, 3, n=12)
            self.button("elixir", 0, 171, 21, 5)
        elif self.trade == "host":
            self.bonnet()
        else:
            self.oval(self.coat, 0, 175, 0, 19, 8, 19, 8, 24)
            self.oval(self.accent, 0, 171, 12, 18, 2, 11)
            for i in range(3):
                self.flower(-13 + 6 * i, 174 + 3 * i, 20, 2.6 + i * 0.6)

    def design(self, name, add):
        self.add = add
        self.clothes()
        props = {"host": self.host, "brew": self.potion, "mushroom": self.potion, "gem": self.jewel, "boots": self.boot, "tailor": self.spool}
        props.get(self.trade, self.scroll)()
        self.face()
        self.hat()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--overwrite", action="store_true")
    parser.add_argument("--only", choices=PATTERNS, nargs="+")
    args = parser.parse_args()
    for name in args.only or PATTERNS:
        figure = Resident(name)
        report = E.generate(name, figure.design, WORK, args.overwrite)
        E.flatten(name, report, WORK, args.overwrite, figure.rig)
        print(name, report["totals"]["tris"])
