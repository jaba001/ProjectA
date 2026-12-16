import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import BuildTownThemes as towns
import TownThemeLib as L


class ArenaPreview:
    def __init__(self, keys, quit_after):
        self.keys = list(keys)
        self.quit_after = quit_after
        self.timer = 0
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, delta):
        try:
            if self.keys:
                key = self.keys[0]
                if not self.timer:
                    L.require(unreal.EditorLoadingAndSavingUtils.load_map(towns.ARENAS + key), key)
                    self.timer = 0.001
                    return
                self.timer += delta
                if self.timer < 5:
                    return
                folder = L.ROOT / "Saved/Automation/TownArenas"
                L.capture(L.vec(-300, -1000, 1500), unreal.Rotator(0, -46.97, 90), 55, folder / (key + ".png"))
                eye = L.vec(-300, -690, 450)
                L.capture(eye, L.look_rotation(eye, L.vec(-300, 1590, 150)), 75, folder / (key + "_Side.png"))
                self.keys.pop(0)
                self.timer = 0
                return
        except (RuntimeError, ValueError, OSError) as error:
            unreal.log_error(str(error))
        unreal.unregister_slate_post_tick_callback(self.handle)
        if self.quit_after:
            unreal.SystemLibrary.quit_editor()


if __name__ == "__main__":
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    selected = options["TownArenaOnly"].split(",") if "TownArenaOnly" in options else list(towns.DISTRICTS)
    L.require(set(selected).issubset(towns.DISTRICTS), "마을 이름 오류")
    for name in selected:
        towns.District(name, True).bake("TownArenaOverwrite" in switches)
    if "TownArenaCapture" in switches:
        preview = ArenaPreview(selected, "TownArenaQuit" in switches)
