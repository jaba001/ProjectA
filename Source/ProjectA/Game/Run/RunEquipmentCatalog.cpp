#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopTypes.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EquipmentMainHand, "Equipment.Slot.Weapon.MainHand");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EquipmentOffHand, "Equipment.Slot.Weapon.OffHand");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EquipmentHead, "Equipment.Slot.Head");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EquipmentHands, "Equipment.Slot.Hands");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EquipmentFeet, "Equipment.Slot.Feet");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EquipmentBody, "Equipment.Slot.Body");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EquipmentAccessory, "Equipment.Slot.Accessory");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemArmorBody, "Item.Armor.Body");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemArmorHands, "Item.Armor.Hands");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemAccessory, "Item.Accessory");

namespace
{
    // Category queries match child tags, so bracers and cloaks share their parent slot profile.
    // 분류 조건은 하위 태그도 일치하므로 팔목 보호대와 망토는 상위 분류의 슬롯 프로필을 공유합니다.
    FRunEquipmentProfile MakeWornProfile(FName ProfileId, FGameplayTag CategoryTag, FGameplayTag SlotTag)
    {
        FRunEquipmentProfile Profile;
        Profile.ProfileId = ProfileId;
        Profile.RequiredTags = FGameplayTagQuery::MakeQuery_MatchTag(CategoryTag);
        Profile.AllowedSlots.AddTag(SlotTag);
        FRunEquipmentAttachment& Attachment = Profile.Attachments.AddDefaulted_GetRef();
        Attachment.SlotTag = SlotTag;
        Attachment.bFollowBodyPose = true;
        return Profile;
    }

    FRunEquipmentProfile MakeWeaponProfile(FName ProfileId, FName CategoryTag)
    {
        FRunEquipmentProfile Profile;
        Profile.ProfileId = ProfileId;
        Profile.RequiredTags = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(CategoryTag));
        Profile.AllowedSlots.AddTag(TAG_EquipmentMainHand);
        Profile.AllowedSlots.AddTag(TAG_EquipmentOffHand);
        FRunEquipmentAttachment& MainAttachment = Profile.Attachments.AddDefaulted_GetRef();
        MainAttachment.SlotTag = TAG_EquipmentMainHand;
        MainAttachment.SocketName = TEXT("hand_r");
        FRunEquipmentAttachment& OffAttachment = Profile.Attachments.AddDefaulted_GetRef();
        OffAttachment.SlotTag = TAG_EquipmentOffHand;
        OffAttachment.SocketName = TEXT("hand_l");
        return Profile;
    }

    void AddAssetGrip(FRunEquipmentProfile& Profile, const TCHAR* Asset, FGameplayTag SlotTag, FName SocketName, const FTransform& Transform)
    {
        FRunEquipmentAttachment& Attachment = Profile.Attachments.AddDefaulted_GetRef();
        Attachment.SlotTag = SlotTag;
        Attachment.SocketName = SocketName;
        Attachment.RelativeTransform = Transform;
        Attachment.ItemAsset = FSoftObjectPath(Asset);
    }

    // The closed right-hand grip matches the casting staff: weapon +Z runs through the fist and +X faces the knuckles.
    // 쥔 오른손 그립은 시전 지팡이와 같으며 무기 +Z가 주먹을 관통하고 +X가 손가락 마디를 향합니다.
    FTransform RightFist()
    {
        return FTransform(FQuat(0.289771769, -0.026343001, 0.954720189, -0.062026727).GetNormalized(), FVector(-8.471887, 2.925897, 1.059226));
    }

    // The original-design staves reach 105 cm above the grip, so they lean off the fist axis to clear the torso and head through the cast, strike and idle poses.
    // 자체 제작 스태프는 손 위로 105cm가 뻗으므로 시전·타격·대기 자세에서 몸통과 머리를 비켜 가도록 주먹 축에서 기울입니다.
    FTransform StaffFist()
    {
        const FTransform Right = RightFist();
        const FQuat Lean = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-30.0)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(10.0));
        return FTransform(Right.GetRotation() * Lean, Right.GetTranslation());
    }

    // hand_l is hand_r mirrored with every local axis negated, so the mirrored grip negates the offset and turns the weapon about its flat normal.
    // hand_l은 모든 로컬 축이 반전된 hand_r의 거울상이므로 오프셋을 반전하고 무기를 칼면 법선(Y)축으로 돌립니다.
    FTransform LeftFist()
    {
        const FTransform Right = RightFist();
        return FTransform(Right.GetRotation() * FQuat(FVector::YAxisVector, PI), -Right.GetTranslation());
    }

    // Each source mesh is first turned to blade +Z and edge +X, then its measured grip centre is moved to the fist.
    // 원본 메시를 칼날 +Z·날 +X로 돌린 뒤 측정한 손잡이 중심을 주먹 위치로 옮깁니다.
    void AddBladeGrips(FRunEquipmentProfile& Profile, const TCHAR* Asset, const FQuat& SourceRotation, double GripCenterZ, double Scale)
    {
        const FTransform Source(SourceRotation, -Scale * SourceRotation.RotateVector(FVector(0.0, 0.0, GripCenterZ)), FVector(Scale));
        AddAssetGrip(Profile, Asset, TAG_EquipmentMainHand, TEXT("hand_r"), Source * RightFist());
        AddAssetGrip(Profile, Asset, TAG_EquipmentOffHand, TEXT("hand_l"), Source * LeftFist());
    }
}

URunEquipmentCatalog::URunEquipmentCatalog()
{
    // Grip centres and blade directions come from each mesh's measured cross-section along its long axis.
    // 손잡이 중심과 칼날 방향은 각 메시의 긴 축 단면을 측정해 정했습니다.
    const FQuat EdgeFromY(FVector::ZAxisVector, -HALF_PI);
    FRunEquipmentProfile Dagger = MakeWeaponProfile(TEXT("Dagger"), TEXT("Item.Weapon.Dagger"));
    // The original designs share a palm-centred pivot. Keep the previous corrections for items without design IDs.
    // 자체 제작 모델은 손바닥 중심 피벗을 공유하며 기획 ID가 없는 아이템에는 기존 보정을 유지합니다.
    AddBladeGrips(Dagger, TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Dagger_White.SM_Weapon_Dagger_White"), FQuat::Identity, 0.0, 1.0);
    AddBladeGrips(Dagger, TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Dagger_Blue.SM_Weapon_Dagger_Blue"), FQuat::Identity, 0.0, 1.0);
    AddBladeGrips(Dagger, TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Dagger_Purple.SM_Weapon_Dagger_Purple"), FQuat::Identity, 0.0, 1.0);
    AddBladeGrips(Dagger, TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Dagger_Orange.SM_Weapon_Dagger_Orange"), FQuat::Identity, 0.0, 1.0);
    AddBladeGrips(Dagger, TEXT("/Game/Weapon_Pack/Mesh/Weapons/Weapons_Kit/SM_Dagger_1.SM_Dagger_1"), FQuat::Identity, 0.0, 1.0);
    AddBladeGrips(Dagger, TEXT("/Game/Weapon_Pack/Mesh/Weapons/Weapons_Kit/SM_Dagger_2.SM_Dagger_2"), FQuat::Identity, -3.0, 1.0);
    AddBladeGrips(Dagger, TEXT("/Game/Assassin/Mesh/Separated_Mesh/Weapon/SM_dagger_Mesh.SM_dagger_Mesh"), FQuat::Identity, -2.0, 1.0);
    AddBladeGrips(Dagger, TEXT("/Game/Adventures_Pack/Mesh/Adventure_01/Mesh_UE4/Separate/SM_Adventure_01_Knife.SM_Adventure_01_Knife"), EdgeFromY, 7.0, 1.0);
    Profiles.Add(MoveTemp(Dagger));

    FRunEquipmentProfile Shield = MakeWeaponProfile(TEXT("Shield"), TEXT("Item.Weapon.Shield"));
    Shield.AllowedSlots.RemoveTag(TAG_EquipmentMainHand);
    // Keep the crest upright in the mannequin's idle pose.
    // 마네킹의 대기 자세에서 방패 문장이 똑바로 서도록 맞춥니다.
    const FTransform CrestUp(FRotator(90.0, 0.0, 0.0));
    AddAssetGrip(Shield, TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Shield_White.SM_Shield_White"), TAG_EquipmentOffHand, TEXT("hand_l"), CrestUp);
    AddAssetGrip(Shield, TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Shield_Blue.SM_Shield_Blue"), TAG_EquipmentOffHand, TEXT("hand_l"), CrestUp);
    AddAssetGrip(Shield, TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Shield_Orange.SM_Shield_Orange"), TAG_EquipmentOffHand, TEXT("hand_l"), CrestUp);
    AddAssetGrip(Shield, TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Shield_Thorns.SM_Shield_Thorns"), TAG_EquipmentOffHand, TEXT("hand_l"), CrestUp);
    // These shields lie flat in XY; turn them upright like the original shield (face in XZ, body toward +Y) and fit its size.
    // 이 방패들은 XY 평면에 누워 있으므로 기존 방패처럼 세우고(면 XZ, 몸체 +Y) 크기를 맞춥니다.
    const FTransform UprightShield(FQuat(FMatrix(FVector(1.0, 0.0, 0.0), FVector(0.0, 0.0, -1.0), FVector(0.0, 1.0, 0.0), FVector::ZeroVector)), FVector::ZeroVector, FVector(0.8));
    AddAssetGrip(Shield, TEXT("/Game/Fantastic_Dungeon_Pack/meshes/props/tools/SM_PROP_weapon_shield_dungeon_03.SM_PROP_weapon_shield_dungeon_03"), TAG_EquipmentOffHand, TEXT("hand_l"), UprightShield);
    AddAssetGrip(Shield, TEXT("/Game/Fantastic_Dungeon_Pack/meshes/props/tools/SM_PROP_weapon_shield_dungeon_02.SM_PROP_weapon_shield_dungeon_02"), TAG_EquipmentOffHand, TEXT("hand_l"), UprightShield);
    // The modular shield is already upright but 94 cm wide with its rim 9 cm behind the origin; shrink it to the original shield and pull its face off the forearm.
    // 모듈 방패는 이미 서 있지만 지름 94cm에 테두리가 원점 뒤 9cm에 있으므로 기존 방패 크기로 줄이고 면을 팔뚝 밖으로 뺍니다.
    AddAssetGrip(Shield, TEXT("/Game/Dungeon_Modular_V1/Meshes/SM_Shield_01.SM_Shield_01"), TAG_EquipmentOffHand, TEXT("hand_l"), FTransform(FQuat::Identity, FVector(0.0, -8.5, 0.0), FVector(0.75)));
    Profiles.Add(MoveTemp(Shield));

    FRunEquipmentProfile CommonBow = MakeWeaponProfile(TEXT("CommonBow"), EquipmentCombatRules::CommonBowTag.GetTag().GetTagName());
    CommonBow.AllowedSlots.RemoveTag(TAG_EquipmentOffHand);
    // The main equipment slot retains the left-hand grip expected by the shared bow montage.
    // 주 손 장비 슬롯을 사용하되 공통 활 몽타주가 사용하는 왼손 그립을 유지합니다.
    CommonBow.Attachments[0].SocketName = TEXT("hand_l");
    // The dungeon bow lies along Y with its limbs toward +X; match the original bow (length Z, limbs -Y) and shorten it.
    // 던전 활은 Y축으로 누워 있고 활대가 +X를 향하므로 기존 활(길이 Z, 활대 -Y)에 맞추고 길이를 줄입니다.
    AddAssetGrip(CommonBow, TEXT("/Game/Fantastic_Dungeon_Pack/meshes/props/tools/SM_PROP_weapon_bow_dungeon.SM_PROP_weapon_bow_dungeon"), TAG_EquipmentMainHand, TEXT("hand_l"), FTransform(FQuat(FMatrix(FVector(0.0, -1.0, 0.0), FVector(0.0, 0.0, 1.0), FVector(-1.0, 0.0, 0.0), FVector::ZeroVector)), FVector::ZeroVector, FVector(0.85)));
    // The Ravi bows stand along Z with the grip at the origin but bend their limbs toward -X; turn them so the limbs bend toward -Y like the original bow.
    // Ravi 활은 Z축으로 서 있고 손잡이가 원점이지만 활대가 -X로 휘므로 기존 활처럼 -Y로 휘도록 돌립니다.
    const FTransform RaviBow(FQuat(FVector::ZAxisVector, HALF_PI));
    for (const TCHAR* Asset : { TEXT("/Game/CR/LQ/Weapon/Weapon_001_Ravi/Mesh/SM_Bow_001_01.SM_Bow_001_01"), TEXT("/Game/CR/LQ/Weapon/Weapon_001_Ravi/Mesh/SM_Bow_001_02.SM_Bow_001_02"), TEXT("/Game/CR/LQ/Weapon/Weapon_001_Ravi/Mesh/SM_Bow_001_03.SM_Bow_001_03") })
    {
        AddAssetGrip(CommonBow, Asset, TAG_EquipmentMainHand, TEXT("hand_l"), RaviBow);
    }
    // In the drawn pose, -Y points from the left palm to the drawing hand and +Z follows the upper limb of the bow.
    // 활을 당긴 자세에서 왼손바닥부터 오른손까지의 방향에 시위(-Y)를, 위쪽 활대에 +Z를 맞춥니다.
    const FQuat BowRotation = FRotationMatrix::MakeFromYZ(FVector(89.0, -19.0, 12.0), FVector(0.14, 0.45, -0.88)).ToQuat();
    const FTransform StringToArcher(BowRotation, FVector(8.5, -3.0, -1.0));
    const TCHAR* DesignBows[] =
    {
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Bow_White.SM_Weapon_Bow_White"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Bow_Blue.SM_Weapon_Bow_Blue"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Bow_Purple.SM_Weapon_Bow_Purple"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Bow_Orange.SM_Weapon_Bow_Orange")
    };
    for (const TCHAR* Asset : DesignBows) AddAssetGrip(CommonBow, Asset, TAG_EquipmentMainHand, TEXT("hand_l"), StringToArcher);
    Profiles.Add(MoveTemp(CommonBow));

    FRunEquipmentProfile Quiver = MakeWeaponProfile(TEXT("Quiver"), EquipmentCombatRules::QuiverTag.GetTag().GetTagName());
    Quiver.AllowedSlots.RemoveTag(TAG_EquipmentMainHand);
    Quiver.Attachments[1].SocketName = TEXT("spine_03");
    // spine_03 has X up, Y forward and Z sideways; stand the quiver (+Z) up the back with a slight diagonal.
    // spine_03은 X가 위, Y가 앞, Z가 옆이므로 화살통(+Z)을 등 뒤에 약간 비스듬히 세웁니다.
    const FQuat UprightQuiver(FMatrix(FVector(0.0, 0.0, 1.0), FVector(0.0, -1.0, 0.0), FVector(1.0, 0.0, 0.0), FVector::ZeroVector));
    Quiver.Attachments[1].RelativeTransform = FTransform(FQuat(FVector::YAxisVector, FMath::DegreesToRadians(20.0)) * UprightQuiver, FVector(-25.0, -16.0, 0.0));
    Quiver.AmmoCapacity = 30;
    Profiles.Add(MoveTemp(Quiver));

    FRunEquipmentProfile Bow = MakeWeaponProfile(TEXT("Bow"), TEXT("Item.Weapon.Bow"));
    Bow.OccupiedSlots = Bow.AllowedSlots;
    Bow.PreferredSlot = TAG_EquipmentOffHand;
    Profiles.Add(MoveTemp(Bow));

    FRunEquipmentProfile Pistol = MakeWeaponProfile(TEXT("Firearm"), TEXT("Item.Weapon.Firearm"));
    Pistol.Attachments[0].RelativeTransform = RightFist();
    Pistol.Attachments[1].RelativeTransform = LeftFist();
    Profiles.Add(MoveTemp(Pistol));

    FRunEquipmentProfile OneHandedSword = MakeWeaponProfile(TEXT("OneHandedSword"), TEXT("Item.Weapon.Sword"));
    const TCHAR* CenteredSwords[] =
    {
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Sword_White.SM_Weapon_Sword_White"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Sword_Blue.SM_Weapon_Sword_Blue"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Sword_Orange.SM_Weapon_Sword_Orange")
    };
    for (const TCHAR* Asset : CenteredSwords)
    {
        OneHandedSword.ItemAssets.Add(FSoftObjectPath(Asset));
        AddBladeGrips(OneHandedSword, Asset, FQuat::Identity, 0.0, 1.0);
    }
    OneHandedSword.ItemAssets.Add(FSoftObjectPath(TEXT("/Game/Weapon_Pack/Mesh/Weapons/Weapons_Kit/SM_Sword.SM_Sword")));
    OneHandedSword.ItemAssets.Add(FSoftObjectPath(TEXT("/Game/InfinityBladeWeapons/Weapons/Blade/Swords/Blade_SwordA/SK_Blade_SwordA.SK_Blade_SwordA")));
    OneHandedSword.ItemAssets.Add(FSoftObjectPath(TEXT("/Game/InfinityBladeWeapons/Weapons/Blade/Swords/Blade_DragonSword/SK_Blade_DragonSword.SK_Blade_DragonSword")));
    // Keep the retired low-poly swords so saved Runs can still equip them.
    // 저장된 Run이 계속 장착할 수 있도록 퇴역한 로우폴리 검 경로를 유지합니다.
    OneHandedSword.ItemAssets.Add(FSoftObjectPath(TEXT("/Game/PurePoly/FreeLowPolyFantasyRPGWeapons/Meshes/SM_PP_Theme_11_Sword_One-Handed_003.SM_PP_Theme_11_Sword_One-Handed_003")));
    // The longsword points its blade down -Z and is longer than a one-handed sword, so it is flipped and scaled.
    // 롱소드는 칼날이 -Z를 향하고 한손검보다 길어 뒤집고 축소합니다.
    AddBladeGrips(OneHandedSword, TEXT("/Game/Weapon_Pack/Mesh/Weapons/Weapons_Kit/SM_Sword.SM_Sword"), FQuat(FVector::YAxisVector, PI), -2.0, 0.75);
    AddBladeGrips(OneHandedSword, TEXT("/Game/InfinityBladeWeapons/Weapons/Blade/Swords/Blade_SwordA/SK_Blade_SwordA.SK_Blade_SwordA"), EdgeFromY, -6.0, 1.0);
    AddBladeGrips(OneHandedSword, TEXT("/Game/InfinityBladeWeapons/Weapons/Blade/Swords/Blade_DragonSword/SK_Blade_DragonSword.SK_Blade_DragonSword"), EdgeFromY, -10.0, 1.0);
    Profiles.Add(MoveTemp(OneHandedSword));

    FRunEquipmentProfile TwoHandedSword = MakeWeaponProfile(TEXT("TwoHandedSword"), TEXT("Item.Weapon.Sword"));
    TwoHandedSword.ItemAssets.Add(FSoftObjectPath(TEXT("/Game/PurePoly/FreeLowPolyFantasyRPGWeapons/Meshes/SM_PP_Theme_06_Sword_Two-Handed_001.SM_PP_Theme_06_Sword_Two-Handed_001")));
    TwoHandedSword.OccupiedSlots = TwoHandedSword.AllowedSlots;
    TwoHandedSword.PreferredSlot = TAG_EquipmentMainHand;
    Profiles.Add(MoveTemp(TwoHandedSword));

    FRunEquipmentProfile StartingStaff = MakeWeaponProfile(TEXT("StartingStaff"), TEXT("Item.Weapon.StaffWand"));
    StartingStaff.ItemAssets.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_White.SM_Weapon_Staff_White")));
    StartingStaff.ItemAssets.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_White.SM_Weapon_Staff_White")));
    StartingStaff.ItemAssets.Add(FSoftObjectPath(TEXT("/Game/MageStaff_FreeWeapons/SM_Staff_01.SM_Staff_01")));
    StartingStaff.OccupiedSlots = StartingStaff.AllowedSlots;
    StartingStaff.PreferredSlot = TAG_EquipmentMainHand;
    // Align the original staff shaft with the closed right palm used by the authored casting animations.
    // 작성한 시전 애니메이션의 쥔 오른손 손바닥에 원본 지팡이 축을 맞춥니다.
    StartingStaff.Attachments[0].RelativeTransform = RightFist();
    // Saved items may resolve either staff profile, so both carry the grips of every original-design staff.
    // 저장 아이템은 두 스태프 프로필 어느 쪽으로도 결정될 수 있으므로 자체 제작 스태프 그립을 양쪽에 모두 둡니다.
    const TCHAR* DesignStaves[] =
    {
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_White.SM_Weapon_Staff_White"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_Blue_Fire.SM_Weapon_Staff_Blue_Fire"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_Blue_Cold.SM_Weapon_Staff_Blue_Cold"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_Blue_Lightning.SM_Weapon_Staff_Blue_Lightning"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_Blue_Chaos.SM_Weapon_Staff_Blue_Chaos"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_Purple.SM_Weapon_Staff_Purple"),
        TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Weapon_Staff_Orange.SM_Weapon_Staff_Orange")
    };
    for (const TCHAR* Asset : DesignStaves) AddAssetGrip(StartingStaff, Asset, TAG_EquipmentMainHand, TEXT("hand_r"), StaffFist());
    Profiles.Add(MoveTemp(StartingStaff));

    Profiles.Add(MakeWornProfile(TEXT("BodyArmor"), TAG_ItemArmorBody, TAG_EquipmentBody));
    Profiles.Add(MakeWornProfile(TEXT("HandArmor"), TAG_ItemArmorHands, TAG_EquipmentHands));
    Profiles.Add(MakeWornProfile(TEXT("HeadArmor"), RunItemCatalog::GetHeadTag(), TAG_EquipmentHead));
    Profiles.Add(MakeWornProfile(TEXT("FootArmor"), RunItemCatalog::GetFeetTag(), TAG_EquipmentFeet));
    Profiles.Add(MakeWornProfile(TEXT("Accessory"), TAG_ItemAccessory, TAG_EquipmentAccessory));

    // Design items marked two-handed occupy both hands; these general profiles precede the one-handed ones.
    // 두손으로 표시한 기획 아이템은 양손을 점유하며 이 일반 프로필이 한손 프로필보다 먼저 일치합니다.
    const auto MakeTwoHanded = [](FName ProfileId, FName CategoryTag, FGameplayTag PreferredSlot)
    {
        FRunEquipmentProfile Profile = MakeWeaponProfile(ProfileId, CategoryTag);
        FGameplayTagContainer Required;
        Required.AddTag(FGameplayTag::RequestGameplayTag(CategoryTag));
        Required.AddTag(RunItemCatalog::GetTwoHandedTag());
        Profile.RequiredTags = FGameplayTagQuery::MakeQuery_MatchAllTags(Required);
        Profile.OccupiedSlots = Profile.AllowedSlots;
        Profile.PreferredSlot = PreferredSlot;
        Profile.Attachments[0].RelativeTransform = RightFist();
        return Profile;
    };
    TArray<FRunEquipmentProfile> TwoHanded;
    TwoHanded.Add(MakeTwoHanded(TEXT("DesignTwoHandedSword"), TEXT("Item.Weapon.Sword"), TAG_EquipmentMainHand));
    TwoHanded.Add(MakeTwoHanded(TEXT("DesignStaff"), TEXT("Item.Weapon.StaffWand"), TAG_EquipmentMainHand));
    TwoHanded.Add(MakeTwoHanded(TEXT("DesignTowerShield"), TEXT("Item.Weapon.Shield"), TAG_EquipmentOffHand));
    TwoHanded.Add(MakeTwoHanded(TEXT("LongFirearm"), TEXT("Item.Weapon.Firearm"), TAG_EquipmentMainHand));
    const FTransform TowerGrip = GetShieldHand(true).Inverse();
    AddAssetGrip(TwoHanded[2], TEXT("/Game/User_JeHoon/Assets/Weapons/SM_Shield_Purple.SM_Shield_Purple"), TAG_EquipmentOffHand, TEXT("hand_l"), TowerGrip);
    for (const TCHAR* Asset : DesignStaves) AddAssetGrip(TwoHanded[1], Asset, TAG_EquipmentMainHand, TEXT("hand_r"), StaffFist());
    // The Staff of Ancients starts at its butt (Z 0~157); move its shaft below the head (Z 60) into the fist.
    // 고대의 지팡이는 원점이 밑동(Z 0~157)이므로 머리 아래 자루(Z 60)를 주먹으로 옮깁니다.
    AddBladeGrips(TwoHanded[1], TEXT("/Game/InfinityBladeWeapons/Weapons/Staff/StaticMesh/SM_Stf_StaffofAncients.SM_Stf_StaffofAncients"), FQuat::Identity, 60.0, 1.0);
    // The tower shield lies flat like the other dungeon shields, so it shares their upright grip.
    // 탑 방패도 다른 던전 방패처럼 누워 있으므로 같은 세우기 그립을 씁니다.
    AddAssetGrip(TwoHanded[2], TEXT("/Game/Fantastic_Dungeon_Pack/meshes/props/tools/SM_PROP_weapon_shield_dungeon_01.SM_PROP_weapon_shield_dungeon_01"), TAG_EquipmentOffHand, TEXT("hand_l"), UprightShield);
    Profiles.Insert(TwoHanded, 0);
}

const URunEquipmentCatalog& URunEquipmentCatalog::Get()
{
    return *GetDefault<URunEquipmentCatalog>();
}

FTransform URunEquipmentCatalog::GetShieldHand(bool bLeft)
{
    // The grip runs vertically along the shield. Its face and the knuckles point forward in mesh space.
    // 방패 손잡이는 수직이며 방패 앞면과 손가락 마디가 메시 전방을 향합니다.
    const FTransform Facing(FQuat(FVector::ZAxisVector, HALF_PI));
    return (bLeft ? LeftFist() : RightFist()).Inverse() * Facing;
}

FGameplayTag URunEquipmentCatalog::GetWeaponSlot(int32 Index)
{
    if (Index == 0) return TAG_EquipmentMainHand;
    if (Index == 1) return TAG_EquipmentOffHand;
    return FGameplayTag();
}

TArray<FGameplayTag> URunEquipmentCatalog::GetSlotTags()
{
    return { TAG_EquipmentMainHand, TAG_EquipmentOffHand, TAG_EquipmentHead, TAG_EquipmentHands, TAG_EquipmentFeet, TAG_EquipmentBody, TAG_EquipmentAccessory };
}

const FRunEquipmentProfile* URunEquipmentCatalog::ResolveProfile(const FRunItemDefinition& Item) const
{
    const FRunEquipmentProfile* GeneralProfile = nullptr;
    for (const FRunEquipmentProfile& Profile : Profiles)
    {
        if (!Profile.bEnabled || Profile.RequiredTags.IsEmpty() || !Profile.RequiredTags.Matches(Item.Tags)) continue;
        if (Profile.ItemAssets.Contains(Item.Asset)) return &Profile;
        if (!GeneralProfile && Profile.ItemAssets.IsEmpty()) GeneralProfile = &Profile;
    }
    return GeneralProfile;
}

FGameplayTag URunEquipmentCatalog::ResolveSlot(const FRunEquipmentProfile& Profile, FGameplayTag RequestedSlot)
{
    if (!Profile.bEnabled || !Profile.AllowedSlots.HasTagExact(RequestedSlot)) return FGameplayTag();
    const FGameplayTag ResolvedSlot = Profile.PreferredSlot.IsValid() ? Profile.PreferredSlot : RequestedSlot;
    return Profile.AllowedSlots.HasTagExact(ResolvedSlot) ? ResolvedSlot : FGameplayTag();
}

FSoftObjectPath URunEquipmentCatalog::ResolveBodyMesh(const FSoftObjectPath& ItemAsset, FName BodyId) const
{
    const FRunEquipmentBodyMesh* Variant = BodyMeshes.FindByPredicate([&ItemAsset, BodyId](const FRunEquipmentBodyMesh& Entry) { return Entry.BodyId == BodyId && Entry.ItemAsset == ItemAsset; });
    return Variant ? Variant->MeshAsset : ItemAsset;
}

TArray<FSoftObjectPath> URunEquipmentCatalog::ResolveBodyMaterials(const FSoftObjectPath& ItemAsset, FName BodyId) const
{
    const FRunEquipmentBodyMesh* Variant = BodyMeshes.FindByPredicate([&ItemAsset, BodyId](const FRunEquipmentBodyMesh& Entry) { return Entry.BodyId == BodyId && Entry.ItemAsset == ItemAsset; });
    return Variant ? Variant->BodyMaterials : TArray<FSoftObjectPath>();
}

FGameplayTagContainer URunEquipmentCatalog::GetOccupiedSlots(const FRunEquipmentProfile& Profile, FGameplayTag AnchorSlot)
{
    FGameplayTagContainer OccupiedSlots;
    if (ResolveSlot(Profile, AnchorSlot) != AnchorSlot) return OccupiedSlots;
    OccupiedSlots = Profile.OccupiedSlots;
    OccupiedSlots.AddTag(AnchorSlot);
    return OccupiedSlots;
}

bool URunEquipmentCatalog::GetAttachment(const FRunEquipmentProfile& Profile, FGameplayTag SlotTag, FName& OutSocketName, FTransform& OutRelativeTransform)
{
    bool bFollowBodyPose = false;
    return GetAttachment(Profile, SlotTag, OutSocketName, OutRelativeTransform, bFollowBodyPose);
}

bool URunEquipmentCatalog::GetAttachment(const FRunEquipmentProfile& Profile, FGameplayTag SlotTag, FName& OutSocketName, FTransform& OutRelativeTransform, bool& bOutFollowBodyPose)
{
    return GetAttachment(Profile, FSoftObjectPath(), SlotTag, OutSocketName, OutRelativeTransform, bOutFollowBodyPose);
}

bool URunEquipmentCatalog::GetAttachment(const FRunEquipmentProfile& Profile, const FSoftObjectPath& ItemAsset, FGameplayTag SlotTag, FName& OutSocketName, FTransform& OutRelativeTransform, bool& bOutFollowBodyPose)
{
    OutSocketName = NAME_None;
    OutRelativeTransform = FTransform::Identity;
    bOutFollowBodyPose = false;
    if (ResolveSlot(Profile, SlotTag) != SlotTag) return false;
    const FRunEquipmentAttachment* Attachment = ItemAsset.IsNull() ? nullptr : Profile.Attachments.FindByPredicate([SlotTag, &ItemAsset](const FRunEquipmentAttachment& Candidate) { return Candidate.SlotTag == SlotTag && Candidate.ItemAsset == ItemAsset; });
    if (!Attachment) Attachment = Profile.Attachments.FindByPredicate([SlotTag](const FRunEquipmentAttachment& Candidate) { return Candidate.SlotTag == SlotTag && Candidate.ItemAsset.IsNull(); });
    if (!Attachment || (Attachment->SocketName.IsNone() && !Attachment->bFollowBodyPose) || !Attachment->RelativeTransform.IsValid() || Attachment->RelativeTransform.GetScale3D().GetAbsMin() <= SMALL_NUMBER) return false;
    OutSocketName = Attachment->SocketName;
    OutRelativeTransform = Attachment->RelativeTransform;
    bOutFollowBodyPose = Attachment->bFollowBodyPose;
    return true;
}
