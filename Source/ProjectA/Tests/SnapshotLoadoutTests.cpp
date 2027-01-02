#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunItemPassives.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Snapshot/SnapshotLoadout.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnapshotTreasureSwordTest, "ProjectA.Run.SnapshotLoadout.TreasureSword", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnapshotTreasureSwordTest::RunTest(const FString& Parameters)
{
    FText Error;
    FSnapshotItemCatalog Items;
    const auto* Catalog = Items.Get(Error);
    if (!TestNotNull(TEXT("만금의 검 카탈로그"), Catalog)) return false;
    const FName Sword(TEXT("Local_TreasureSword"));
    const auto* Item = Catalog->FindByPredicate([Sword](const FRunItemDefinition& Entry) { return Entry.ItemId == Sword; });
    if (!TestNotNull(TEXT("만금의 검"), Item)) return false;
    TestEqual(TEXT("파란색 가격"), Item->Price, 3);
    TestTrue(TEXT("보물상자 마을에서만 진열"), RunItemShopCatalog::MatchesStockSource(*Item, FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.TreasureChest")))
        && !RunItemShopCatalog::MatchesStockSource(*Item, FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Capital"))));
    const FGameplayTag Tag = RunItemPassives::Effect("TreasureBlade");
    if (!TestTrue(TEXT("보유 골드 패시브"), Tag.IsValid() && Item->Tags.HasTagExact(Tag))) return false;
    FPartySnapshotMember Member;
    Member.ClassId = TEXT("Warrior");
    Member.Stats.MaxHP = Member.Stats.CurrentHP = 100.f;
    Member.EquipmentIds = {Sword};
    for (const int32 Gold : {0, 4, 5, 9, 10, 149, 5000000})
    {
        Member.OpeningGold = Gold;
        FRunPartyMember Wearer;
        SnapshotLoadout::BuildMember(Member, {}, *Catalog, Wearer);
        TArray<FRunEquipmentVisual> Player;
        FSnapshotResolvedBuild Opponent;
        if (!RunEquipmentRules::BuildVisuals(Wearer, Player, Error, false)
            || !SnapshotLoadout::Resolve(Member, {}, Opponent, Error, &Items, false)
            || Player.IsEmpty() || Opponent.Visuals.IsEmpty()) return TestTrue(TEXT("착용 및 복원 ") + Error.ToString(), false);
        TestEqual(TEXT("전투 준비 중 골드를 쓰지 않음"), Wearer.Gold, Gold);
        Wearer.Gold = 0;
        const float Expected = 12.f + Gold / 5;
        for (auto* Gear : {&Player, &Opponent.Visuals})
        {
            float Physical = 0.f;
            const FGameplayTag Slot = (*Gear)[0].SlotTag;
            TestTrue(TEXT("실제 손의 일반 피해 계산"), EquipmentCombatRules::ResolveDamage(*Gear, Slot, Physical));
            TestEqual(TEXT("5G당 일반 피해 1 증가"), Physical, Expected);
            TestEqual(TEXT("마법 위력은 유지"), EquipmentCombatRules::ChannelPower(*Gear, Slot, ProjectACombatTags::Skill_Attack_Magic), 0.f);
            TestEqual(TEXT("전투 시작 골드 고정"), (*Gear)[0].OpeningGold, Gold);
            (*Gear)[0].ItemTags.RemoveTag(Tag);
            TestTrue(TEXT("태그가 없으면 기본 피해만 적용"), EquipmentCombatRules::ResolveDamage(*Gear, Slot, Physical) && Physical == 12.f);
        }
    }
    TestEqual(TEXT("원본 무기 피해 유지"), Item->WeaponDamage, 12.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnapshotArmorTest, "ProjectA.Run.SnapshotLoadout.ArmorParity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnapshotArmorTest::RunTest(const FString& Parameters)
{
    FText Error;
    FSnapshotItemCatalog Items;
    const TArray<FRunItemDefinition>* Catalog = Items.Get(Error);
    if (!TestNotNull(TEXT("공통 장비 목록"), Catalog)) return false;
    const FGameplayTag Body = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Body"));
    const FGameplayTag Hands = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Hands"));
    for (const FName BodyId : {FName(), FName(TEXT("Male")), FName(TEXT("Female"))})
    {
        const bool bFemale = BodyId == TEXT("Female");
        const auto Check = [&](FName ItemId, FGameplayTag Slot, FName LayerName, FName SkinMaterial = NAME_None)
        {
            const auto* Item = Catalog->FindByPredicate([ItemId](const FRunItemDefinition& Entry) { return Entry.ItemId == ItemId; });
            if (!TestNotNull(ItemId.ToString(), Item)) return false;
            FRunPartyMember Player;
            Player.CharacterId = FGuid::NewGuid();
            Player.ClassId = TEXT("Warrior");
            Player.bCreated = Player.bHasSkillLoadout = Player.Equipment.bHasLoadout = true;
            Player.Appearance.BodyId = BodyId;
            FRunEquipmentCommand Command;
            Command.CharacterId = Player.CharacterId;
            Command.ItemIndex = Player.Items.Add(*Item);
            Command.TargetSlot = Slot;
            Command.ExpectedRevision = Player.Equipment.Revision;
            TArray<FRunEquipmentVisual> Parts;
            if (!RunEquipmentRules::Apply(Player, Command, Error) || !RunEquipmentRules::BuildVisuals(Player, Parts, Error)) return false;
            FPartySnapshotMember Opponent;
            Opponent.ClassId = Player.ClassId;
            Opponent.Appearance = Player.Appearance;
            Opponent.EquipmentIds.Add(ItemId);
            FSnapshotResolvedBuild Build;
            if (!SnapshotLoadout::Resolve(Opponent, {}, Build, Error, &Items, false)) return false;
            const int32 Expected = 1 + Item->ExtraVisualAssets.Num() + (LayerName.IsNone() ? 0 : 1);
            if (Parts.Num() != Expected || Build.Visuals.Num() != Expected) return false;
            for (int32 Index = 0; Index < Expected; ++Index)
            {
                if (!FRunEquipmentVisual::StaticStruct()->CompareScriptStruct(&Parts[Index], &Build.Visuals[Index], 0)) return false;
            }
            if (LayerName.IsNone()) return true;
            const FRunEquipmentVisual& Layer = Parts.Last();
            // Bare arms use the skin material of the worn body and follow the selected tone.
            // 맨팔은 착용한 체형의 피부 재질을 쓰고 선택한 피부색을 따릅니다.
            if (!SkinMaterial.IsNone() && (!Layer.bUseSkinTone || Layer.MeshMaterial.GetAssetFName() != SkinMaterial)) return false;
            return Layer.Asset.GetAssetFName() == LayerName && Layer.bFollowBodyPose
                && Layer.ItemTags.IsEmpty() && Layer.WeaponDamage == 0.f
                && (LayerName == TEXT("SK_Chest3_Light_T7_1") || (Layer.bUseSkinTone && Layer.MeshMaterial.IsNull()) || Layer.MeshMaterial.TryLoad() != nullptr);
        };
        for (const TCHAR* Id : {TEXT("Armor_Chest_White"), TEXT("Armor_Chest_Blue_Agi"), TEXT("Armor_Chest_Purple_Steel")})
        {
            TestTrue(Id, Check(Id, Body, bFemale ? TEXT("SK_Quinn_Arms") : TEXT("SK_Manny_Arms"), bFemale ? TEXT("MI_BareArmSkin_Female") : TEXT("MI_BareArmSkin_Male")));
        }
        for (const TCHAR* Id : {TEXT("Armor_Hands_Blue_AgiHP"), TEXT("Armor_Hands_Blue_IntHP"), TEXT("Armor_Hands_Purple_Bleed"), TEXT("Armor_Hands_Orange_Chaos")})
        {
            TestTrue(Id, Check(Id, Hands, bFemale ? TEXT("f_tal_nrw_body") : TEXT("m_tal_nrw_body")));
        }
        TestTrue(TEXT("조끼 안쪽에 몸통이 있다"), Check(TEXT("Armor_Chest_Blue_Heavy"), Body, TEXT("SK_Chest3_Light_T7_1")));
        TestTrue(TEXT("긴 소매와 일반 장갑에는 겹치는 부위가 없다"), Check(TEXT("Armor_Chest_Purple"), Body, NAME_None) && Check(TEXT("Armor_Hands_White_Agi"), Hands, NAME_None));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnapshotLoadoutTest, "ProjectA.Run.SnapshotLoadout.OpponentsWearItems", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnapshotLoadoutTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Catalog;
    FText Error;
    if (!TestTrue(TEXT("The production item catalog loads"), RunItemShopCatalog::Load(Catalog, Error))) return false;
    USkillDefinitionDataAsset* Unarmed = LoadObject<USkillDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack"));
    if (!TestNotNull(TEXT("The snapshot unarmed attack resolves"), Unarmed)) return false;
    // Older snapshots store equipment IDs without slot information.
    // 이전 스냅샷은 슬롯 정보 없이 장비 ID만 저장합니다.
    struct FSavedWeapons
    {
        FName ClassId;
        TArray<FName> ItemIds;
    };
    const FSavedWeapons Weapons[] =
    {
        {TEXT("Warrior"), {TEXT("Weapon_Sword_White"), TEXT("Shield_White")}},
        {TEXT("Archer"), {TEXT("Weapon_Bow_Blue"), TEXT("Quiver_Blue")}},
        {TEXT("Mage"), {TEXT("Weapon_Staff_Purple")}},
        {TEXT("Rogue"), {TEXT("Weapon_Dagger_Orange"), TEXT("Common_Dagger_Seam")}}
    };
    const TArray<FName> ArmorSets[] =
    {
        {TEXT("Armor_Head_White_HP"), TEXT("Armor_Chest_White"), TEXT("Armor_Hands_White_Str"), TEXT("Armor_Feet_White_Agi")},
        {TEXT("Armor_Head_Blue_Knight"), TEXT("Armor_Chest_Blue_Agi"), TEXT("Armor_Hands_Blue_AgiHP"), TEXT("Armor_Feet_Blue_AgiHP")},
        {TEXT("Armor_Head_Purple_Guardian"), TEXT("Armor_Chest_Purple"), TEXT("Armor_Hands_Purple_Cold"), TEXT("Armor_Feet_Purple_Winter")},
        {TEXT("Armor_Head_Orange_Commander"), TEXT("Armor_Chest_Orange_Bulwark"), TEXT("Armor_Hands_Orange_Oath"), TEXT("Armor_Feet_Orange_Time")}
    };
    FSnapshotItemCatalog Shared;
    for (const FSavedWeapons& Saved : Weapons)
    {
        for (const TArray<FName>& Armor : ArmorSets)
        {
            FPartySnapshotMember Member;
            Member.ClassId = Saved.ClassId;
            Member.Stats.MaxHP = Member.Stats.CurrentHP = 100.f;
            Member.Stats.Speed = 5.f;
            Member.EquipmentIds = Saved.ItemIds;
            Member.EquipmentIds.Append(Armor);
            const FString Label = Member.ClassId.ToString() + TEXT(" ") + Armor[0].ToString();
            FRunPartyMember Wearer;
            SnapshotLoadout::BuildMember(Member, {FSoftObjectPath(Unarmed)}, Catalog, Wearer);
            TestEqual(Label + TEXT(" 저장 장비 전부 착용"), Wearer.Equipment.Slots.Num(), Member.EquipmentIds.Num());
            // Resolved first, while the meshes may still be unloaded, so the check that skips loading is the one exercised.
            // 메시가 아직 로드되지 않았을 수 있는 시점에 먼저 해석하여 로드를 건너뛰는 확인 경로를 실행합니다.
            FSnapshotResolvedBuild CheckedBuild;
            const bool bChecked = SnapshotLoadout::Resolve(Member, {Unarmed}, CheckedBuild, Error, &Shared, false);
            FSnapshotResolvedBuild Build;
            const bool bResolved = SnapshotLoadout::Resolve(Member, {Unarmed}, Build, Error);
            if (!TestTrue(Label + TEXT(" 저장 장비 해석 ") + Error.ToString(), bResolved)) continue;
            TestTrue(Label + TEXT(" 무기 스킬이 맨손 공격을 대체"), Build.bHasLoadout
                && !Build.Skills.IsEmpty()
                && !Build.Skills.Contains(Unarmed));
            TestTrue(TEXT("Worn items are shown as equipment meshes"), Build.Visuals.Num() >= Member.EquipmentIds.Num());
            TestTrue(TEXT("Item bonuses never lower the opponent's health and stay full"), Build.Stats.MaxHP >= Member.Stats.MaxHP && Build.Stats.CurrentHP == Build.Stats.MaxHP);
            FSnapshotResolvedBuild SharedBuild;
            const bool bSameBuild = SnapshotLoadout::Resolve(Member, {Unarmed}, SharedBuild, Error, &Shared)
                && SharedBuild.Skills == Build.Skills
                && SharedBuild.Visuals.Num() == Build.Visuals.Num()
                && FPartySnapshotStats::StaticStruct()->CompareScriptStruct(&SharedBuild.Stats, &Build.Stats, 0);
            TestTrue(Label + TEXT(" 공유 카탈로그와 개별 카탈로그의 장비 적용 결과 일치"), bSameBuild);
            // Validation resolves the build without loading meshes and must reach the same assets and attachments.
            // 검증은 메시를 로드하지 않고 빌드를 해석하며 같은 에셋과 부착 결과에 도달해야 합니다.
            bool bSameVisuals = bChecked
                && CheckedBuild.Skills == Build.Skills
                && CheckedBuild.Visuals.Num() == Build.Visuals.Num();
            for (int32 Index = 0; bSameVisuals && Index < Build.Visuals.Num(); ++Index)
            {
                bSameVisuals = CheckedBuild.Visuals[Index].Asset == Build.Visuals[Index].Asset
                    && CheckedBuild.Visuals[Index].SocketName == Build.Visuals[Index].SocketName
                    && CheckedBuild.Visuals[Index].bFollowBodyPose == Build.Visuals[Index].bFollowBodyPose;
            }
            TestTrue(Label + TEXT(" 메시 로드 여부와 무관하게 같은 외형 적용"), bSameVisuals);
        }
    }
    FPartySnapshotMember SavedMage;
    SavedMage.ClassId = TEXT("Mage");
    SavedMage.EquipmentIds = {TEXT("Common_Staff_Verdure")};
    FRunPartyMember SavedWearer;
    SnapshotLoadout::BuildMember(SavedMage, {}, Catalog, SavedWearer);
    TestTrue(TEXT("이미 저장된 초록 지팡이는 등급을 다시 뽑지 않음"), SavedWearer.Items.Num() == 1 && SavedWearer.Items[0].ItemId == SavedMage.EquipmentIds[0]);
    // Restore restricted items from saved IDs regardless of their acquisition source.
    // 획득 경로와 관계없이 저장된 ID로 특산·유니크 장비를 복원합니다.
    for (FGameplayTag Source : {RunItemCatalog::GetTownSpecialtyTag(), RunItemCatalog::GetMonsterUniqueTag()})
    {
        const FRunItemDefinition* Helmet = Catalog.FindByPredicate([Source](const FRunItemDefinition& Item)
        {
            return Item.Tags.HasTag(Source) && Item.Tags.HasTag(RunItemCatalog::GetHeadTag());
        });
        if (!TestNotNull(TEXT("획득 제한 투구"), Helmet)) return false;
        FPartySnapshotMember Frozen;
        Frozen.ClassId = TEXT("Warrior");
        Frozen.EquipmentIds = {Helmet->ItemId};
        FRunPartyMember Wearer;
        SnapshotLoadout::BuildMember(Frozen, {}, Catalog, Wearer);
        TestTrue(TEXT("저장된 획득 제한 장비 복원"), Wearer.Items.Num() == 1 && Wearer.Items[0].ItemId == Helmet->ItemId);
    }
    FPartySnapshotMember Removed;
    Removed.ClassId = TEXT("Warrior");
    Removed.Stats.MaxHP = Removed.Stats.CurrentHP = 100.f;
    Removed.EquipmentIds = {TEXT("DeletedItemId")};
    FSnapshotResolvedBuild Build;
    const bool bLoaded = SnapshotLoadout::Resolve(Removed, {Unarmed}, Build, Error);
    TestTrue(TEXT("삭제된 장비를 건너뛰고 기존 스냅샷을 복원"), bLoaded && Build.Skills == TArray<TObjectPtr<USkillDefinitionDataAsset>>{Unarmed});
    return true;
}

#endif
