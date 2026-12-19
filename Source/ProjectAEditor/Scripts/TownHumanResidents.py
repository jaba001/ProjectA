from typing import NamedTuple

import unreal
from TownThemeLib import require

CATALOG = "/Game/User_JeHoon/Assets/ROG_Modular_Armor/DA_MannyAppearance"
PACK = "/Game/ROG_Modular_Armor/"
IDLE = "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"


class Human(NamedTuple):
    face: str
    hair: str
    color: str
    robe: str
    gloves: str = "Light_T2"
    shoulders: str = ""
    cloak: str = ""
    skin: str = "Neutral"
    helmet: str = ""

    @property
    def rig(self):
        return "Manny" if self.face in ("Rune", "Oak", "Flint", "Ash", "Rowan", "Elm") else "Quinn"

    def leader(self):
        return PACK + f"Characters/UE5_Mannequins/{self.rig}/SK_{self.rig}", IDLE

    def selection(self):
        value = unreal.CharacterAppearanceSelection()
        value.body_id = "Male" if self.rig == "Manny" else "Female"
        value.face_id = self.face
        value.hair_id = self.hair
        value.hair_color_id = self.color
        value.skin_tone_id = self.skin
        if self.helmet:
            value.helmet_id = self.helmet
        return value

    def garments(self):
        root = f"UE5_Mannequins/{self.rig}/"
        cloth = PACK + "Armor_Cloth/" + root
        robe = PACK + "Accessories_Robes/" + root
        yield cloth + "Pants/SkeletalMeshes/SK_Pants_Light_T2"
        yield cloth + "Boots/SkeletalMeshes/SK_Boots2_Light_T7_1"
        if self.robe == "Hunt":
            yield cloth + "Chests/SkeletalMeshes/SK_Chest1_Hunt_T4"
        else:
            yield robe + "Robes/SkeletalMeshes/SK_Chest" + self.robe
        yield robe + "Gloves/SkeletalMeshes/SK_Gloves1_" + self.gloves
        if self.shoulders:
            yield robe + "Shoulders/SkeletalMeshes/SK_Shoulders_" + self.shoulders
        if self.cloak:
            yield robe + "Cloaks/SkeletalMeshes/SK_Cloak" + self.cloak


# A single village uses distinct faces for its trades. Color and cut follow each guild or region.
# 한 마을의 직업마다 얼굴을 구분하고, 길드와 지역에 맞게 옷감 색과 재단을 정한다.
PEOPLE = {
    "Elder": Human("Rune", "Full", "Silver", "3_Light_T3", cloak="1_T2_Rich"),
    "Harvest": Human("Rowan", "Tie", "Walnut", "3_Light_T3_green", "Medium_T1", "Medium_T1"),
    "Smith": Human("Oak", "Full", "Ash", "Hunt", "Heavy_T3", skin="Tan"),
    "Helmer": Human("Flint", "Moustache", "Walnut", "3_Light_T3_red", "Heavy_T2", "Heavy_T2", helmet="Hunter"),
    "Lapidary": Human("Laurel", "Bun", "Raven", "3_Light_T7_white", "Light_T3", "Light_T3", skin="Warm"),
    "Guard": Human("Flint", "Tie", "Ash", "3_Light_T3", "Heavy_T4", "Heavy_T4", "0_T2_Red"),
    "North": Human("Rune", "Full", "Ash", "Hunt", "Heavy_T2", "Medium_T4", "1_T7_Wolf"),
    "Warden": Human("Oak", "Moustache", "Walnut", "3_Light_T3_red", "Heavy_T4", "Heavy_T5", "0_T2_Black"),
    "Quartermaster": Human("Ember", "Crop", "Raven", "Hunt", "Medium_T2", "Medium_T1", skin="Tan"),
    "Armorer": Human("Ash", "Short", "Raven", "3_Light_T3", "Heavy_T5", "Heavy_T5", skin="Tan"),
    "Elixir": Human("Briar", "Pony", "Copper", "3_Light_T7_1_green", "Light_T4", "Light_T2", skin="Fair"),
    "Sewing": Human("Hazel", "Wave", "Walnut", "3_Light_T3_red", skin="Warm"),
    "Tanner": Human("Elm", "Wave", "Walnut", "Hunt", "Medium_T1", "Medium_T2", skin="Warm"),
    "Hearth": Human("Rose", "Bun", "Copper", "3_Light_T3_white", skin="Warm"),
    "SnowInn": Human("Elm", "Full", "Ash", "3_Light_T3", "Medium_T2", cloak="1_T7_Wolf"),
    "Tavern": Human("Rowan", "Moustache", "Copper", "Hunt", "Medium_T2", skin="Tan"),
    "TeaHouse": Human("Ivy", "Bun", "Raven", "3_Light_T3_red", skin="Fair"),
    "MoonInn": Human("Rose", "Wave", "Raven", "3_Light_T7", cloak="0_T1_Black", skin="Fair"),
    "Quayside": Human("Ember", "Pony", "Walnut", "3_Light_T3", skin="Tan"),
    "Honey": Human("Rose", "Pony", "Honey", "3_Light_T3_white", skin="Warm"),
    "Hemlock": Human("Laurel", "Wave", "Silver", "3_Light_T7", "Light_T5", "Light_T7", "0_T7_Crow", "Fair"),
    "Fern": Human("Briar", "Bun", "Walnut", "3_Light_T3_green", "Light_T4", "Light_T1", skin="Warm"),
    "Coral": Human("Ivy", "Wave", "Honey", "3_Light_T3_white", "Light_T3", "Light_T3", skin="Tan"),
    "Cinder": Human("Briar", "Crop", "Copper", "3_Light_T7", "Light_T5", "Light_T4", skin="Tan"),
    "Morel": Human("Ember", "Bun", "Copper", "3_Light_T3_red", "Light_T4", "Light_T2"),
    "Frost": Human("Laurel", "Pony", "Silver", "3_Light_T7_white", "Light_T3", "Light_T7", skin="Fair"),
    "Pearl": Human("Hazel", "Bun", "Raven", "3_Light_T7_white", "Light_T3", "Light_T1", skin="Warm"),
    "Jade": Human("Laurel", "Bun", "Raven", "3_Light_T3_green", "Light_T4", "Light_T3"),
    "Amethyst": Human("Ivy", "Bun", "Raven", "3_Light_T3", "Light_T5", "Light_T6", skin="Fair"),
    "Goldsmith": Human("Rune", "Moustache", "Silver", "3_Light_T3_red", "Medium_T2", "Light_T3"),
    "Velvet": Human("Hazel", "Pony", "Honey", "3_Light_T7", "Light_T5"),
    "Weaver": Human("Ember", "Bun", "Raven", "3_Light_T3", "Light_T3", skin="Warm"),
    "Tracker": Human("Elm", "Full", "Walnut", "Hunt", "Medium_T1", "Medium_T1", skin="Tan", helmet="Hunter"),
    "Furrier": Human("Oak", "Tie", "Walnut", "Hunt", "Medium_T2", "Medium_T2", "1_T7_Wolf"),
    "Sage": Human("Elm", "Full", "Silver", "3_Light_T3_green", cloak="0_T1_Dark_Grey"),
    "Captain": Human("Oak", "Full", "Ash", "3_Light_T3", "Medium_T1", "Medium_T4", "0_T2_Red", "Tan"),
    "Mechanic": Human("Flint", "Moustache", "Copper", "Hunt", "Medium_T3", "Medium_T3", skin="Warm"),
    "Dean": Human("Elm", "Full", "Silver", "3_Light_T7_white", "Light_T5", "Light_T7", "1_T2_Rich2"),
    "Briar": Human("Ivy", "Pony", "Honey", "3_Light_T3_green", "Light_T3", "Light_T7", "1_T2_Rich2"),
    "Luna": Human("Briar", "Bun", "Silver", "3_Light_T7_white", "Light_T5", "Light_T7", "1_T2_Rich2", "Fair"),
    "Baron": Human("Flint", "Tie", "Raven", "3_Light_T7", "Heavy_T2", "Heavy_T6_Dark", "0_T7_Crow", "Fair"),
    "Regent": Human("Elm", "Moustache", "Ash", "3_Light_T3_red", "Heavy_T3", "Heavy_T5", "1_T2_Rich"),
    "Abbot": Human("Rune", "Full", "Silver", "3_Light_T7_white", "Light_T5", "Light_T7", "1_T2_Rich2"),
    "Ringmaster": Human("Oak", "Moustache", "Raven", "3_Light_T7", "Light_T4", "Light_T6", "0_T1_Rich"),
    "Nomad": Human("Ash", "Full", "Raven", "3_Light_T3_white", "Medium_T1", "Medium_T1", "0_T1_Yellow", "Deep", "Hunter"),
    "Blossom": Human("Ember", "Bun", "Raven", "3_Light_T3_red", "Light_T3", "Light_T1", "1_T1_Red", "Fair"),
    "Magus": Human("Rune", "Full", "Ash", "3_Light_T3", "Light_T4", "Light_T7", "0_T7_Crow"),
    "Scholar": Human("Ash", "Wave", "Walnut", "3_Light_T3", "Light_T2", cloak="0_T2_Rich"),
}


def bake(person, body, apply):
    style = PEOPLE.get(body)
    catalog = require(unreal.load_asset(CATALOG), CATALOG) if style else None
    selection = style.selection() if style else unreal.CharacterAppearanceSelection()
    layers = [require(unreal.load_asset(path), path) for path in style.garments()] if style else []
    result = unreal.CharacterAppearanceAssetLibrary.bake_town_resident(person, catalog, selection, layers, apply)
    require(result >= 0, person.get_actor_label() + " 주민 외형 검사 실패 " + body)
    return result == 1
