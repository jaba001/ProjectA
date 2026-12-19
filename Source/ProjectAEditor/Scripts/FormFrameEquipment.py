import argparse
import csv
import json
from pathlib import Path
import struct
import subprocess


PROJECT = Path(__file__).resolve().parents[3]
OUTPUT = PROJECT / "Saved/FormFrame/Atelier"

# Each finish pairs an sRGB tint with metalness, roughness and gem light.
# 각 표면은 sRGB 색상, 금속성, 거칠기, 보석 발광량을 갖는다.
FINISH = {
    "dark": ("302c2b", 0.58, 0.54, 0),
    "navy": ("444c54", 0.60, 0.49, 0),
    "leather": ("523529", 0.01, 0.73, 0),
    "wood": ("835735", 0.02, 0.59, 0),
    "steel": ("899099", 0.75, 0.42, 0),
    "silver": ("c5c5bf", 0.80, 0.32, 0),
    "brass": ("a17b50", 0.69, 0.44, 0),
    "gold": ("cea66b", 0.71, 0.36, 0),
    "ivory": ("c7b79d", 0.12, 0.52, 0),
    "teal": ("387b7b", 0.32, 0.28, 0.13),
    "blue": ("3d6083", 0.32, 0.29, 0.13),
    "ice": ("76b4bd", 0.28, 0.22, 0.21),
    "fire": ("c56132", 0.19, 0.32, 0.34),
    "red": ("942c30", 0.27, 0.28, 0.20),
    "lightning": ("d2b164", 0.35, 0.28, 0.30),
    "chaos": ("758e49", 0.24, 0.30, 0.19),
    "purple": ("765982", 0.27, 0.27, 0.20),
    "glow": ("edd2a0", 0.21, 0.22, 0.46)
}


def item_ids():
    with (PROJECT / "DataCatalogs/ITEM_DESIGN_DRAFT.csv").open(encoding="utf-8-sig", newline="") as stream:
        return [row["아이템 ID"] for row in csv.DictReader(stream) if row["분류"] == "무기"]


def generate(item_id, design, folder, overwrite=False):
    folder.mkdir(parents=True, exist_ok=True)
    lines = []

    def add(key, expression):
        color, metal, roughness, _ = FINISH[key]
        rgb = ",".join(f"{value / 255:.5f}" for value in bytes.fromhex(color))
        surface = f'mat("PA_{key}",color=({rgb}),metallic={metal},roughness={roughness})'
        lines.append(f"p{len(lines):03d} = {expression} | scale(0.01) | {surface}")

    design(item_id, add)
    spec = folder / (item_id + ".mm")
    with spec.open("w" if overwrite else "x", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    command = ["formframe", "make-model", "eval", spec.name, "-o", item_id + ".glb", "--preview", item_id + ".png", "--size", "1024", "--summary", item_id + ".json"]
    if overwrite:
        command.append("--overwrite")
    result = subprocess.run(command, cwd=folder, capture_output=True, encoding="utf-8", errors="replace", timeout=180)
    if result.returncode:
        raise RuntimeError(f"{item_id}\n{result.stdout}\n{result.stderr}")
    return json.loads(spec.with_suffix(".json").read_text(encoding="utf-8"))


def flatten(item_id, report, folder, overwrite, rig=None):
    # FormFrame exports one node per ornament with baked positions. Group them into one draw per equipped item.
    # FormFrame은 장식별 노드에 좌표를 구워 출력한다. 장착 아이템 하나를 한 번에 그리도록 합친다.
    with (folder / (item_id + ".glb")).open("rb") as stream:
        stream.seek(12)
        length, kind = struct.unpack("<I4s", stream.read(8))
        if kind != b"JSON":
            raise ValueError(item_id)
        doc = json.loads(stream.read(length))
        length, kind = struct.unpack("<I4s", stream.read(8))
        data = stream.read(length)
    if kind != b"BIN\0" or any({"matrix", "translation", "rotation", "scale"}.intersection(n) for n in doc["nodes"]):
        raise ValueError(f"{item_id}의 GLB 변환 형식을 확인하세요.")

    def read(index, fmt):
        accessor = doc["accessors"][index]
        view = doc["bufferViews"][accessor["bufferView"]]
        offset = view.get("byteOffset", 0)
        stride = struct.calcsize(fmt)
        if view["byteLength"] != stride * accessor["count"] or accessor.get("byteOffset", 0):
            raise ValueError("FormFrame 정점 형식이 다릅니다.")
        return struct.iter_unpack(fmt, data[offset:offset + view["byteLength"]])

    vertices, normals, uv, finishes, colors, faces = [], [], [], [], [], []
    bounds = report["bbox"]
    for mesh in doc["meshes"]:
        for part in mesh["primitives"]:
            material = doc["materials"][part["material"]]
            shade = material["pbrMetallicRoughness"]["baseColorFactor"][:3]
            _, metal, rough, light = FINISH[material["name"].removeprefix("PA_")]
            attrs = part["attributes"]
            base = len(vertices)
            positions = read(attrs["POSITION"], "<3f")
            vectors = read(attrs["NORMAL"], "<3f")
            textures = read(attrs["TEXCOORD_0"], "<2f")
            for (x, y, z), (nx, ny, nz), (u, v) in zip(positions, vectors, textures, strict=True):
                if item_id.startswith("Weapon_Bow_"):
                    x, z, nx, nz = z, -x, nz, -nx
                vertices.append((x, y, z))
                normals.append((nx, ny, nz))
                # Use a common grain scale in object space and retain the part UVs to break up repeated details.
                # 오브젝트 공간의 무늬 크기를 통일하고 부품 UV를 섞어 반복을 완화한다.
                uv.append(((x + z * 0.63) * 3.4 + u * 0.39, (y - z * 0.37) * 3.4 + v * 0.39))
                finishes.append((metal, rough))
                tint = 0.71 + 0.29 * (y - bounds["min"][1]) / bounds["size_m"][1]
                colors.append((*[channel * tint for channel in shade], light))
            faces.extend((base + i,) for i, in read(part["indices"], "<I"))
            if rig:
                rig.bind(mesh["name"], len(vertices) - base)
    if len(faces) != report["totals"]["tris"] * 3 or max(faces)[0] >= len(vertices):
        raise ValueError(item_id)
    binary = bytearray()
    views, accessors = [], []

    def store(values, fmt, field, component=5126):
        start = len(binary)
        pack = struct.Struct(fmt).pack
        for value in values:
            binary.extend(pack(*value))
        views.append(dict(buffer=0, byteLength=len(binary) - start, byteOffset=start))
        accessors.append(dict(bufferView=len(views) - 1, componentType=component, count=len(values), type=field))
        return len(accessors) - 1

    store(vertices, "<3f", "VEC3")
    accessors[0].update(min=list(map(min, zip(*vertices))), max=list(map(max, zip(*vertices))))
    store(normals, "<3f", "VEC3")
    store(uv, "<2f", "VEC2")
    store(colors, "<4f", "VEC4")
    store(finishes, "<2f", "VEC2")
    store(faces, "<I", "SCALAR", 5125)
    name = ("SK_" if rig else "SM_") + item_id
    primitive = dict(attributes=dict(POSITION=0, NORMAL=1, TEXCOORD_0=2, COLOR_0=3, TEXCOORD_1=4), indices=5, material=0)
    asset = dict(asset=doc["asset"], scene=0, scenes=[dict(nodes=[0])], nodes=[dict(mesh=0, name=name)], meshes=[dict(name=name, primitives=[primitive])])
    if rig:
        rig.attach(asset, store, accessors)
    asset.update(buffers=[dict(byteLength=len(binary))], bufferViews=views, accessors=accessors, materials=[dict(name="M_Armory")])
    header = json.dumps(asset).encode()
    header += b" " * (-len(header) % 4)
    with (folder / (name + ".glb")).open("wb" if overwrite else "xb") as stream:
        stream.write(struct.pack("<4sIII4s", b"glTF", 2, 28 + len(header) + len(binary), len(header), b"JSON"))
        stream.write(header)
        stream.write(struct.pack("<I4s", len(binary), b"BIN\0"))
        stream.write(binary)


if __name__ == "__main__":
    import FormFrameRegalia
    import FormFrameShields
    import FormFrameStaves

    parser = argparse.ArgumentParser()
    parser.add_argument("--overwrite", action="store_true")
    parser.add_argument("--item", choices=item_ids())
    args = parser.parse_args()
    families = {"Sword": FormFrameRegalia.blade, "Dagger": FormFrameRegalia.blade, "Bow": FormFrameRegalia.bow, "Quiver": FormFrameRegalia.quiver, "Shield": FormFrameShields.design}
    families["Staff"] = FormFrameStaves.design
    for item in [args.item] if args.item else item_ids():
        family = item.removeprefix("Weapon_").split("_")[0]
        report = generate(item, families[family], OUTPUT, args.overwrite)
        flatten(item, report, OUTPUT, args.overwrite)
        print(item, report["totals"]["tris"])
