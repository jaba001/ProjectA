#include "Profession/ArcherProfession.h"
#include "Game/Run/RunEquipmentCatalog.h"

UArcherProfession::UArcherProfession()
{
    ClassId = TEXT("Archer");
    DisplayName = NSLOCTEXT("Profession", "ArcherName", "궁수");
    Description = NSLOCTEXT("Profession", "ArcherDescription", "궁수 계열");
    // Trial values: balanced Strength and Intelligence with agility (Speed) 7.
    // 시험값: 힘·지능을 고르게 두고 민첩(속도) 7입니다.
    Strength = 5.0f;
    Speed = 7.0f;
    Intelligence = 4.0f;
    StartingEquipment.Add(
    {
        FSoftObjectPath(TEXT("/Game/Fantastic_Dungeon_Pack/meshes/props/tools/SM_PROP_weapon_bow_dungeon.SM_PROP_weapon_bow_dungeon")),
        URunEquipmentCatalog::GetWeaponSlot(0), TEXT("Weapon_Bow_White")
    });
    // The common quiver supplies the bow's ammo from the first combat.
    // 일반 화살통은 첫 전투부터 활의 탄약을 공급합니다.
    StartingEquipment.Add(
    {
        FSoftObjectPath(TEXT("/Game/PurePoly/FreeLowPolyFantasyRPGWeapons/Meshes/SM_PP_Theme_01_Quiver_001.SM_PP_Theme_01_Quiver_001")),
        URunEquipmentCatalog::GetWeaponSlot(1), TEXT("Quiver_White")
    });
}
