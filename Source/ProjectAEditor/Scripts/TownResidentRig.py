from math import cos, radians, sin, tau


class Rig:
    # The coat overlaps the boot tops. Move it from the waist and turn the whole head above the collar.
    # 외투 자락은 장화 윗부분과 겹친다. 허리에서 몸을 움직이고 목깃 위에서 머리 전체를 돌린다.
    BONES = [("root", 0), ("chest", 0.78), ("head", 1.35)]

    def __init__(self, animate):
        self.animate = animate
        self.parts = {}
        self.joints = []

    def bind(self, name, count):
        joint = self.parts.pop(name)
        self.joints.extend([(joint, 0, 0, 0)] * count)

    def attach(self, asset, store, accessors):
        mesh = asset["meshes"][0]["primitives"][0]["attributes"]
        if self.parts or len(self.joints) != accessors[mesh["POSITION"]]["count"]:
            raise ValueError("메시와 관절의 정점 수가 다릅니다.")
        mesh["JOINTS_0"] = store(self.joints, "<4H", "VEC4", 5123)
        mesh["WEIGHTS_0"] = store([(1, 0, 0, 0)] * len(self.joints), "<4f", "VEC4")
        inverse = []
        nodes = asset["nodes"]
        for i, (name, height) in enumerate(self.BONES):
            parent_height = self.BONES[i - 1][1] if i else 0
            if i:
                nodes[-1]["children"] = [len(nodes)]
            nodes.append(dict(name=name, translation=[0, height - parent_height, 0]))
            inverse.append((1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -height, 0, 1))
        asset["scenes"][0]["nodes"].append(1)
        nodes[0]["skin"] = 0
        asset["skins"] = [dict(skeleton=1, joints=list(range(1, len(nodes))), inverseBindMatrices=store(inverse, "<16f", "MAT4"))]
        if not self.animate:
            return
        frames = [(n / 10,) for n in range(61)]
        times = store(frames, "<f", "SCALAR")
        accessors[times].update(min=[0], max=[6])
        channels, samplers = [], []

        def track(node, path, values, fmt, field):
            channels.append(dict(sampler=len(samplers), target=dict(node=node, path=path)))
            samplers.append(dict(input=times, output=store(values, fmt, field), interpolation="LINEAR"))

        phases = [tau * n / 60 for n in range(61)]
        track(2, "translation", [(0, 0.78 + 0.009 * sin(2 * a), 0) for a in phases], "<3f", "VEC3")
        turns = []
        for a in phases:
            pitch = radians(1.6 * sin(2 * a + 0.5) + 0.7 * sin(3 * a)) / 2
            yaw = radians(5 * sin(a) - 1.2 * sin(2 * a)) / 2
            turns.append((sin(pitch) * cos(yaw), cos(pitch) * sin(yaw), -sin(pitch) * sin(yaw), cos(pitch) * cos(yaw)))
        track(3, "rotation", turns, "<4f", "VEC4")
        asset["animations"] = [dict(name="Idle", channels=channels, samplers=samplers)]
