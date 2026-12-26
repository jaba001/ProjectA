from typing import NamedTuple

import unreal
from TownThemeLib import require

CATALOG = "/Game/User_JeHoon/Assets/ROG_Modular_Armor/DA_MannyAppearance"
PACK = "/Game/ROG_Modular_Armor/"
IDLE = "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"
WHEAT_SMITH = "/Game/User_JeHoon/Town/Residents/WheatField/"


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
    idle: str = IDLE

    @property
    def rig(self):
        return "Manny" if self.face in ("Rune", "Oak", "Flint", "Ash", "Rowan", "Elm") else "Quinn"

    def leader(self):
        return PACK + f"Characters/UE5_Mannequins/{self.rig}/SK_{self.rig}", self.idle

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
        if self.robe.startswith("/Game/"):
            yield self.robe
        elif self.robe == "Hunt":
            yield cloth + "Chests/SkeletalMeshes/SK_Chest1_Hunt_T4"
        else:
            yield robe + "Robes/SkeletalMeshes/SK_Chest" + self.robe
        yield robe + "Gloves/SkeletalMeshes/SK_Gloves1_" + self.gloves
        if self.shoulders:
            yield robe + "Shoulders/SkeletalMeshes/SK_Shoulders_" + self.shoulders
        if self.cloak:
            # The 1_T1 cape family uses Quinn's skeleton even under Manny.
            # Manny 경로의 1_T1 망토도 Quinn 뼈대를 쓰므로 남성용은 같은 색의 0_T2를 쓴다.
            cloak = self.cloak.replace("1_T1", "0_T2") if self.rig == "Manny" else self.cloak
            yield robe + "Cloaks/SkeletalMeshes/SK_Cloak" + cloak


PEOPLE = {
    "WheatSmith": Human("Oak", "Full", "Raven", WHEAT_SMITH + "SK_Smith", skin="Tan", idle=WHEAT_SMITH + "AS_Smith_Inspect"),
    "Armorer": Human("Ash", "Short", "Raven", "3_Light_T3", "Heavy_T5", "Heavy_T5", skin="Tan"),
    "MoonInn": Human("Rose", "Wave", "Raven", "3_Light_T7", cloak="0_T1_Black", skin="Fair"),
    "Quayside": Human("Ember", "Pony", "Walnut", "3_Light_T3", skin="Tan"),
    "Weaver": Human("Ember", "Bun", "Raven", "3_Light_T3", "Light_T3", skin="Warm"),
    "Tracker": Human("Elm", "Full", "Walnut", "Hunt", "Medium_T1", "Medium_T1", skin="Tan", helmet="Hunter"),
    "Captain": Human("Oak", "Full", "Ash", "3_Light_T3", "Medium_T1", "Medium_T4", "0_T2_Red", "Tan"),
}


# Each portrait lists face, hair, hair colour and complexion in catalog order.
# 인물별로 외형 카탈로그의 얼굴, 머리 모양, 머리색, 피부색을 지정한다.
PORTRAITS = {
    "Rune": ("Rune", "Full", "Silver", "Fair"),
    "Pine": ("Rune", "Full", "Walnut", "Tan"),
    "Duke": ("Rune", "Moustache", "Ash", "Neutral"),
    "Oak": ("Oak", "Full", "Copper", "Warm"),
    "Bear": ("Oak", "Full", "Raven", "Deep"),
    "Lion": ("Oak", "Moustache", "Honey", "Tan"),
    "Flint": ("Flint", "Moustache", "Raven", "Neutral"),
    "Fox": ("Flint", "Tie", "Copper", "Fair"),
    "Crow": ("Flint", "Tie", "Silver", "Fair"),
    "Ash": ("Ash", "Short", "Ash", "Warm"),
    "Reed": ("Ash", "Wave", "Raven", "Tan"),
    "Ram": ("Ash", "Full", "Raven", "Deep"),
    "Rowan": ("Rowan", "Tie", "Walnut", "Warm"),
    "Hawk": ("Rowan", "Moustache", "Copper", "Tan"),
    "Wolf": ("Rowan", "Tie", "Silver", "Fair"),
    "Elm": ("Elm", "Full", "Ash", "Neutral"),
    "Stag": ("Elm", "Moustache", "Walnut", "Warm"),
    "Finch": ("Elm", "Wave", "Honey", "Fair"),
    "Ember": ("Ember", "Crop", "Copper", "Tan"),
    "Rosefinch": ("Ember", "Bun", "Raven", "Fair"),
    "Dawn": ("Ember", "Pony", "Honey", "Warm"),
    "Hazel": ("Hazel", "Wave", "Honey", "Warm"),
    "Pearl": ("Hazel", "Bun", "Silver", "Fair"),
    "Kite": ("Hazel", "Pony", "Raven", "Deep"),
    "Ivy": ("Ivy", "Wave", "Raven", "Fair"),
    "Lily": ("Ivy", "Bun", "Walnut", "Warm"),
    "Mist": ("Ivy", "Pony", "Silver", "Neutral"),
    "Laurel": ("Laurel", "Pony", "Copper", "Fair"),
    "Dove": ("Laurel", "Wave", "Silver", "Fair"),
    "Olive": ("Laurel", "Bun", "Raven", "Tan"),
    "Rose": ("Rose", "Bun", "Walnut", "Neutral"),
    "Poppy": ("Rose", "Pony", "Copper", "Warm"),
    "Swan": ("Rose", "Wave", "Honey", "Fair"),
    "Briar": ("Briar", "Bun", "Walnut", "Tan"),
    "Frost": ("Briar", "Crop", "Silver", "Fair"),
    "Wren": ("Briar", "Pony", "Raven", "Warm"),
}


class Outfit(NamedTuple):
    robe: str
    gloves: str
    shoulders: str = ""
    cloak: str = ""
    helmet: str = ""


OUTFITS = {
    "Barley": Outfit("2_Light_T1", "Light_T2", cloak="0_T1_Yellow"),
    "Cider": Outfit("2_Light_T2_red", "Light_T2", cloak="1_T1"),
    "Hay": Outfit("2_Light_T1_white", "Medium_T1", "Light_T1"),
    "Smith": Outfit("Hunt", "Heavy_T3", "Barb_T2"),
    "Mill": Outfit("2_Light_T2", "Medium_T1", "Medium_T1", helmet="Hunter"),
    "Rider": Outfit("Hunt", "Medium_T4", "Medium_T4", "0_T1_Red"),
    "Bloom": Outfit("3_Light_T3_red", "Light_T3", "Light_T3", "1_T1_Rich"),
    "Silk": Outfit("2_Light_T1_red", "Light_T2", cloak="1_T1_Red"),
    "Petal": Outfit("2_Light_T2_white", "Light_T4", "Light_T1", "0_T1_Red"),
    "Fern": Outfit("2_Light_T1_green", "Light_T4", "Light_T2"),
    "Moss": Outfit("2_Light_T2_green", "Medium_T2", "Medium_T1", "1_T1"),
    "Leaf": Outfit("3_Light_T7_1_green", "Light_T5", "Light_T7_1", "1_T2_Rich"),
    "Ranger": Outfit("3_Light_T3_green", "Medium_T1", "Medium_T3", helmet="Hunter"),
    "Bark": Outfit("3_Light_T3_green", "Heavy_T3", "Barb_T5", "0_T2_Dark_Grey"),
    "Fox": Outfit("Hunt", "Medium_T2", "Barb_T1", "1_T7_Fox"),
    "Fur": Outfit("3_Light_T3", "Heavy_T2", "Barb_T3", "1_T7_Wolf"),
    "Snow": Outfit("3_Light_T3_white", "Light_T4", cloak="1_T7_Fox"),
    "Ice": Outfit("3_Light_T7_white", "Heavy_T5", "Heavy_T6_Light", "1_T7_Wolf"),
    "Winter": Outfit("2_Light_T2_white", "Medium_T2", "Medium_T4", "1_T7_Wolf"),
    "Iron": Outfit("Hunt", "Heavy_T4", "Heavy_T4_2", helmet="Hunter"),
    "Coal": Outfit("3_Light_T7", "Heavy_T5", "Heavy_T6_Dark"),
    "Ember": Outfit("3_Light_T3_red", "Heavy_T4", "Heavy_T1", "0_T2_Black"),
    "Forge": Outfit("Hunt", "Heavy_T5", "Heavy_T6", "0_T2_Red"),
    "Brass": Outfit("2_Light_T2", "Heavy_T3", "Heavy_T3", "0_T1_Yellow"),
    "Ore": Outfit("2_Light_T1_red", "Heavy_T2", "Medium_T3_2", helmet="Hunter"),
    "Dune": Outfit("3_Light_T3_white", "Medium_T2", "Light_T3", "0_T2_Yellow"),
    "Sun": Outfit("2_Light_T2_white", "Light_T3", cloak="0_T1_Yellow"),
    "Sand": Outfit("2_Light_T1", "Medium_T3", "Medium_T2", "0_T1_Rich_1", "Hunter"),
    "Sail": Outfit("2_Light_T1_white", "Medium_T1", cloak="0_T1_Dark_Grey"),
    "Tide": Outfit("3_Light_T3", "Medium_T4", "Medium_T5", "1_T1_Black"),
    "Pearl": Outfit("3_Light_T7_white", "Light_T5", "Light_T7_1", "1_T2_Rich1"),
    "Glass": Outfit("3_Light_T7_1", "Light_T4", "Light_T7", "0_T1_Rich"),
    "Mist": Outfit("3_Light_T7_white", "Light_T3", "Light_T5", "0_T2_Dark_Grey"),
    "Moon": Outfit("3_Light_T7", "Light_T5", "Light_T7_1", "1_T2_Rich2"),
    "Ink": Outfit("3_Light_T7", "Light_T4", "Light_T4", "1_T2_Black"),
    "Crow": Outfit("3_Light_T7_1", "Light_T5", "Light_T6", "0_T7_Crow"),
    "Venom": Outfit("3_Light_T7_1_green", "Light_T4", "Light_T6", "0_T1_Black"),
    "Veil": Outfit("3_Light_T7", "Medium_T2", "Medium_T6", "0_T2_Black", "Hunter"),
    "Bat": Outfit("3_Light_T3_red", "Heavy_T2", "Heavy_T6_Dark", "0_T7_Crow"),
    "Blood": Outfit("3_Light_T7", "Light_T5", "Light_T5", "0_T2_Red"),
    "Fang": Outfit("Hunt", "Heavy_T2", "Barb_T4", "0_T2_Black"),
    "Scale": Outfit("3_Light_T3", "Heavy_T3", "Barb_T5", "1_T7_Fox"),
    "Guard": Outfit("3_Light_T3_red", "Heavy_T5", "Heavy_T5", "1_T2_Rich", "Hunter"),
    "Steel": Outfit("3_Light_T3", "Heavy_T5", "Heavy_T7", "1_T1_Black"),
    "Lion": Outfit("3_Light_T3_red", "Heavy_T4", "Heavy_T7_2", "0_T2_Rich"),
    "Crown": Outfit("3_Light_T7_1", "Heavy_T4", "Heavy_T7_3", "1_T2_Rich2"),
    "Gold": Outfit("2_Light_T2_red", "Light_T4", "Light_T5", "0_T1_Rich"),
    "Chapel": Outfit("3_Light_T3_white", "Light_T4", "Light_T7", "1_T1_Rich"),
    "Halo": Outfit("3_Light_T7_white", "Heavy_T3", "Heavy_T6_Light", "0_T2_Rich1"),
    "Page": Outfit("2_Light_T2", "Light_T2", "Light_T1", "1_T2_Rich1"),
    "Quill": Outfit("3_Light_T7_1", "Light_T4", "Light_T4", "0_T2_Rich"),
    "Star": Outfit("3_Light_T7_1", "Light_T5", "Light_T7", "1_T1_Red"),
    "Ribbon": Outfit("2_Light_T2_red", "Light_T3", "Light_T2", "0_T2_Yellow"),
}


# Each dye keeps the source robe's texture, stitching and material settings.
# 염색별로 원본 로브의 옷감 무늬와 바느질, 재질 설정을 유지한다.
DYES = {
    "Barley": (2.6, 1.8, 0.65),
    "Cider": (3.1, 1.4, 0.6),
    "Bloom": (2.6, 0.95, 1.6),
    "Silk": (3.2, 1.15, 1.8),
    "Petal": (2.7, 1.65, 2.0),
    "Fern": (0.7, 2.9, 1.15),
    "Moss": (0.75, 2.5, 1.35),
    "Leaf": (0.42, 2.2, 1.3),
    "Ranger": (0.72, 1.9, 1.1),
    "Snow": (1.6, 2.15, 3.2),
    "Ice": (0.6, 1.8, 3.1),
    "Winter": (0.58, 1.75, 2.6),
    "Brass": (2.4, 1.7, 0.6),
    "Ore": (1.8, 0.7, 0.45),
    "Dune": (2.5, 1.85, 0.88),
    "Sun": (2.8, 2.0, 1.2),
    "Sail": (0.54, 1.9, 2.5),
    "Tide": (0.37, 1.25, 1.8),
    "Pearl": (1.3, 2.25, 2.6),
    "Glass": (1.7, 1.15, 3.4),
    "Mist": (0.8, 1.35, 2.8),
    "Moon": (0.57, 0.88, 2.2),
    "Crow": (0.85, 0.42, 1.2),
    "Blood": (1.4, 0.36, 0.35),
    "Gold": (2.9, 1.65, 0.55),
    "Chapel": (2.1, 2.25, 2.5),
    "Halo": (2.2, 2.15, 1.6),
    "Page": (2.25, 1.85, 1.25),
    "Quill": (0.55, 1.1, 2.1),
    "Star": (1.7, 0.8, 2.3),
    "Ribbon": (3.1, 0.72, 0.58),
}


def dye(person, name, robe, apply):
    folder = "/Game/User_JeHoon/Assets/ROG_Modular_Armor/Accessories_Robes/Common/Robes/Materials"
    label = "MI_Town_" + name
    path = folder + "/" + label
    parts = [part for part in person.get_components_by_class(unreal.SkeletalMeshComponent) if part.get_skinned_asset() == robe]
    require(len(parts) == 1, person.get_actor_label() + " 로브 확인 필요")
    part = parts[0]
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(path):
        material = require(unreal.load_asset(path), path)
    elif not apply:
        return True
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        material = require(tools.create_asset(label, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()), path)
        edit = unreal.MaterialEditingLibrary
        edit.set_material_instance_parent(material, robe.materials[0].material_interface)
        edit.set_material_instance_vector_parameter_value(material, "Diffuse Color Tint", unreal.LinearColor(*DYES[name], 1.0))
        edit.update_material_instance(material)
        require(assets.save_loaded_asset(material), path)
    changed = False
    for slot in range(part.get_num_materials()):
        if part.get_material(slot) == material:
            continue
        if apply:
            part.set_material(slot, material)
        changed = True
    return changed


def portrait(body):
    if "/" not in body:
        return PEOPLE.get(body)
    face, outfit = body.split("/")
    head, hair, color, skin = PORTRAITS[face]
    clothes = OUTFITS[outfit]
    return Human(head, hair, color, clothes.robe, clothes.gloves, clothes.shoulders, clothes.cloak, skin, clothes.helmet)


def bake(person, body, apply, equipment=()):
    style = portrait(body)
    catalog = require(unreal.load_asset(CATALOG), CATALOG) if style else None
    selection = style.selection() if style else unreal.CharacterAppearanceSelection()
    layers = [require(unreal.load_asset(path), path) for path in (style.garments() if style else equipment)]
    result = unreal.CharacterAppearanceAssetLibrary.bake_town_resident(person, catalog, selection, layers, apply)
    require(result >= 0, person.get_actor_label() + " 주민 외형 검사 실패 " + body)
    if not style or (result and not apply):
        return result == 1
    name = body.partition("/")[2]
    if name not in DYES:
        return result == 1
    return dye(person, name, layers[2], apply) or result == 1
