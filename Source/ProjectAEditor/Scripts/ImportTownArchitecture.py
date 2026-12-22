import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import BakeFormFrameEquipment as importer
import NeonArchitecture
import NeonShopSigns
import TownArchitecture as kit
import TownCraft
import TownThemeLib as lib
import TownWorkshops

FOLDER = "/Game/User_JeHoon/Town/Architecture"


def run():
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    lib.require("WardrobeOnly" not in switches, "주민 제작에는 BakeTownServices.py의 -TownResidents를 사용하세요.")
    replace = "ArchitectureOverwrite" in switches
    chosen = options.get("ArchitectureOnly", "").split(",")
    surface = lib.tint_instance("MI_TownAlloy", importer.FOLDER + "/M_Armory", scalar_values={"보석 발광": 2.3})
    batches = [TownCraft.generate]
    if "DistrictsOnly" not in switches:
        batches.extend([kit.generate, TownWorkshops.generate, NeonArchitecture.generate, NeonShopSigns.generate])
    if "WorkshopsOnly" in switches:
        batches = [TownWorkshops.generate]
    for generate in batches:
        for name in generate():
            if chosen != [""] and name not in chosen:
                continue
            path = FOLDER + "/" + name
            if lib.ASSETS.does_asset_exist(path) and not replace:
                continue
            mesh = importer.import_mesh(name[3:], surface, replace, FOLDER, kit.WORK)
            unreal.log(f"{path} {mesh.get_bounding_box()}")


if __name__ == "__main__":
    run()
