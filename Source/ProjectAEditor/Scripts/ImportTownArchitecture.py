import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import BakeFormFrameEquipment as importer
import TownArchitecture as kit
import TownCraft
import TownRegalia
import TownThemeLib as lib
import TownWardrobe
import TownWorkshops

FOLDER = "/Game/User_JeHoon/Town/Architecture"
WARDROBE = "/Game/User_JeHoon/Town/Wardrobe"


def run():
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    replace = "ArchitectureOverwrite" in switches
    chosen = options.get("ArchitectureOnly", "").split(",")
    surface = lib.tint_instance("MI_TownAlloy", importer.FOLDER + "/M_Armory", scalar_values={"보석 발광": 2.3})
    batches = [(WARDROBE, TownRegalia.generate)]
    if "DistrictsOnly" not in switches:
        batches.append((WARDROBE, TownWardrobe.generate))
    if "WardrobeOnly" not in switches:
        batches.append((FOLDER, TownCraft.generate))
        if "DistrictsOnly" not in switches:
            batches.append((FOLDER, kit.generate))
            batches.append((FOLDER, TownWorkshops.generate))
    if "WorkshopsOnly" in switches:
        batches = [(FOLDER, TownWorkshops.generate)]
    for folder, generate in batches:
        for name in generate():
            if chosen != [""] and name not in chosen:
                continue
            path = folder + "/" + name
            if lib.ASSETS.does_asset_exist(path) and not replace:
                continue
            mesh = importer.import_mesh(name[3:], surface, replace, folder, kit.WORK)
            unreal.log(f"{path} {mesh.get_bounding_box()}")


if __name__ == "__main__":
    run()
