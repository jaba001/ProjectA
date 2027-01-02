#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunBagItemRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunSkillDependencies.h"
#include "Kismet/GameplayStatics.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UObject/StrongObjectPtr.h"

namespace RunItemComparisonTests
{
    struct FFixture
    {
        TArray<FRunItemDefinition> Catalog;
        TMap<FName, const FRunItemDefinition*> Items;
        FText Error;

        bool Load(FAutomationTestBase& Test, std::initializer_list<FName> Required)
        {
            if (!RunItemShopCatalog::Load(Catalog, Error))
            {
                Test.AddError(Error.ToString());
                return false;
            }
            for (const FRunItemDefinition& Item : Catalog) Items.Add(Item.ItemId, &Item);
            for (FName Id : Required) if (!Test.TestTrue(Id.ToString(), Items.Contains(Id))) return false;
            return true;
        }

        const FRunItemDefinition& Get(FName Id) const { return *Items.FindChecked(Id); }

        FRunPartyMember Create(FName ClassId) const
        {
            FRunPartyMember Member;
            Member.CharacterId = FGuid::NewGuid();
            Member.bCreated = true;
            Member.bHasSkillLoadout = true;
            Member.ClassId = ClassId;
            Member.SlotIndex = 0;
            Member.CurrentHP = 100.f;
            Member.InnateSkills.Add(GetDefault<UPartyDefinitionDataAsset>()->UnarmedStartingSkill.ToSoftObjectPath());
            RunEquipmentRules::InitializeStartingEquipment(Member, Catalog);
            return Member;
        }

        bool Equip(FRunPartyMember& Member, FName Id, FGameplayTag Slot)
        {
            FRunEquipmentCommand Command;
            Command.CharacterId = Member.CharacterId;
            Command.ItemIndex = Member.Items.Add(Get(Id));
            Command.ExpectedRevision = Member.Equipment.Revision;
            Command.TargetSlot = Slot;
            return RunEquipmentRules::Apply(Member, Command, Error);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunEquipmentComparisonTest, "ProjectA.Run.Equipment.Comparison.Loadout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunEquipmentComparisonTest::RunTest(const FString& Parameters)
{
    using RunItemPresentation::CompareEquipment;
    RunItemComparisonTests::FFixture Fixture;
    if (!Fixture.Load(*this, {"Common_Quiver_Pair", "Common_Hands_Pierce", "Common_Hands_Furrow", "Weapon_Sword_Blue", "Shield_White",
        "Common_Feet_Bow", "Common_Head_Bastion", "Common_Feet_Int"})) return false;
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    const FGameplayTag Hands = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Hands"));
    const FGameplayTag Feet = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Feet"));
    const FGameplayTag Head = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"));
    FRunPartyMember Archer = Fixture.Create("Archer");
    const FRunPartyMember Original = Archer;
    const FString Slippers = CompareEquipment(Archer, Fixture.Get("Common_Feet_Int"), Feet).After.ToString();
    TestTrue(TEXT("서고 실내화의 원호 이동과 재사용 시간 표시"), Slippers.Contains(TEXT("원호 이동")) && Slippers.Contains(TEXT("재사용 2초")));
    TestFalse(TEXT("서고 실내화에 전투당 횟수 표시 없음"), Slippers.Contains(TEXT("전투당")));
    const auto Pair = CompareEquipment(Archer, Fixture.Get("Common_Quiver_Pair"), Off);
    TestTrue(TEXT("기본 사격의 발사 수와 관통"), Pair.Before.ToString().Contains(TEXT("발사 1발 · 관통 0회")));
    TestTrue(TEXT("화살통으로 한 발 추가"), Pair.After.ToString().Contains(TEXT("발사 2발 · 관통 0회")));
    TestTrue(TEXT("추가 화살의 비용과 사거리 유지"), Pair.After.ToString().Contains(TEXT("사격 · MP 0 · 탄약 1발")) && Pair.After.ToString().Contains(TEXT("사거리 8m")));
    const auto Shield = CompareEquipment(Archer, Fixture.Get("Shield_White"), Off);
    TestTrue(TEXT("활과 방패의 동시 장착 거절"), Shield.Warning.ToString().Contains(TEXT("화살통만")) && Shield.After.IsEmpty());
    TestTrue(TEXT("상점 비교는 실제 장비와 보유 목록을 유지"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Archer, &Original, 0));
    if (!TestTrue(TEXT("쌍둥이 깃통 장착"), Fixture.Equip(Archer, "Common_Quiver_Pair", Off))) return false;
    const auto Pierce = CompareEquipment(Archer, Fixture.Get("Common_Hands_Pierce"), Hands);
    TestTrue(TEXT("화살통과 장갑의 변형을 함께 반영"), Pierce.After.ToString().Contains(TEXT("발사 2발 · 관통 1회")));
    const int32 Spare = Archer.Items.Add(Fixture.Get("Common_Quiver_Pair"));
    Archer.Items[Spare].AmmoSpent = RunEquipmentRules::GetQuiverCapacity(Archer.Items[Spare]);
    const auto Empty = CompareEquipment(Archer, Archer.Items[Spare], Off, Spare);
    TestTrue(TEXT("같은 종류라도 가방의 빈 사본은 사격 불가"), Empty.After.ToString().Contains(TEXT("비활성 · 탄약 부족")) && Empty.Warning.ToString().Contains(TEXT("사격")));
    TestTrue(TEXT("근접 대체 행동의 조건 안내"), Empty.After.ToString().Contains(TEXT("탄약이 없을 때만 사용")));
    if (!TestTrue(TEXT("사격 후 후퇴하는 신발 장착"), Fixture.Equip(Archer, "Common_Feet_Bow", Feet))) return false;
    const auto Hold = CompareEquipment(Archer, Fixture.Get("Common_Head_Bastion"), Head);
    TestTrue(TEXT("투구 착용 전 가장 가까운 적을 우선"), Hold.Before.ToString().Contains(TEXT("가장 가까운 적 우선")));
    TestTrue(TEXT("호위 대상과 미지정 시 기본 대상 안내"), Hold.After.ToString().Contains(TEXT("지정 동료의 공격자 우선")) && Hold.After.ToString().Contains(TEXT("가장 가까운 아군의 공격자")));
    TestTrue(TEXT("신발과 투구의 충돌 표시"), Hold.Before.ToString().Contains(TEXT("후퇴")) && Hold.After.ToString().Contains(TEXT("투구가 회피 외 이동기 차단")));

    FRunPartyMember Warrior = Fixture.Create("Warrior");
    const auto Shoes = CompareEquipment(Warrior, Fixture.Get("Common_Feet_Bow"), Feet);
    TestTrue(TEXT("투사체 없는 전사는 발사 후 이동 불가"), Shoes.After.ToString().Contains(TEXT("투사체 스킬 없음")));
    TestTrue(TEXT("투사체 없는 전사는 서고 실내화 기동 불가"), CompareEquipment(Warrior, Fixture.Get("Common_Feet_Int"), Feet).After.ToString().Contains(TEXT("투사체 스킬 없음")));
    if (!TestTrue(TEXT("휩쓸기 장검 장착"), Fixture.Equip(Warrior, "Weapon_Sword_Blue", Main))) return false;
    const auto Sweep = CompareEquipment(Warrior, Fixture.Get("Common_Hands_Furrow"), Hands);
    TestTrue(TEXT("부채꼴이 직선으로 변하는 범위 비교"), Sweep.Before.ToString().Contains(TEXT("전방 2.5m 100°")) && Sweep.After.ToString().Contains(TEXT("길이 5m 폭 1.6m")));
    TestTrue(TEXT("장검과 함께 장착한 방패 가격의 사용 조건"), Sweep.After.ToString().Contains(TEXT("공격 무기 해제 필요")));

    const FRunPartyMember Rogue = Fixture.Create("Rogue");
    const int32 Dagger = RunEquipmentRules::FindItemIndexAtSlot(Rogue, Off);
    if (!TestTrue(TEXT("보조 손 단검 보유"), Rogue.Items.IsValidIndex(Dagger))) return false;
    const auto Single = CompareEquipment(Rogue, Rogue.Items[Dagger], FGameplayTag(), Dagger);
    TestTrue(TEXT("쌍수 해제 시 이중타격이 비활성으로 변경"), Single.Before.ToString().Contains(TEXT("이중타격 · MP")) && Single.After.ToString().Contains(TEXT("단검 2자루 필요")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunEquipmentComparisonGiftTest, "ProjectA.Run.Equipment.Comparison.Gift", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunEquipmentComparisonGiftTest::RunTest(const FString& Parameters)
{
    RunItemComparisonTests::FFixture Fixture;
    if (!Fixture.Load(*this, {"Common_Hands_Shot", "Common_Hands_Hide", "Common_Hands_Bridge", "Common_Staff_Ward", "Common_Staff_Hymn",
        "Common_Hands_Guardian", "Common_Hands_LongBlade", "Common_Acc_Bond", "Weapon_Dagger_Purple", "Common_Hands_Weld"})) return false;
    const FGameplayTag Hands = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Hands"));
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const auto Check = [&](const FRunPartyMember& Member, FName Id, bool bExpected, const TCHAR* Expected)
    {
        const FRunItemDefinition& Gift = Fixture.Get(Id);
        const FString Label = Member.ClassId.ToString() + TEXT(" · ") + Gift.DisplayName.ToString();
        const FString Summary = RunSkillDependencies::PreviewGift(Member, Gift).ToString();
        TestTrue(Label + TEXT(" 적용 대상과 사유 · ") + Summary, Summary.Contains(Expected));
        TestEqual(Label + TEXT(" 미발동 구분"), Summary.Contains(TEXT("미발동")), !bExpected);
        FRunPartyMember Trial;
        if (!TestEqual(Label + TEXT(" 동료 장착 판단 · ") + Summary, RunBagItemRules::FindUpgrade(Member, Gift, Trial), bExpected) || !bExpected) return;
        const int32 Index = RunEquipmentRules::FindItemIndexAtSlot(Trial, Hands);
        TestTrue(Label + TEXT(" 실제 장착 결과"), Trial.Items.IsValidIndex(Index) && Trial.Items[Index].ItemId == Gift.ItemId);
    };
    const FRunPartyMember Archer = Fixture.Create("Archer");
    const FRunPartyMember Warrior = Fixture.Create("Warrior");
    FRunPartyMember Mage = Fixture.Create("Mage");
    Check(Archer, "Common_Hands_Shot", true, TEXT("사격"));
    Check(Warrior, "Common_Hands_Shot", false, TEXT("미발동"));
    Check(Mage, "Common_Hands_Shot", false, TEXT("미발동"));
    Check(Warrior, "Common_Hands_Hide", true, TEXT("최대 HP"));
    Check(Archer, "Common_Hands_Bridge", false, TEXT("미발동"));
    Check(Mage, "Common_Hands_Bridge", false, TEXT("미발동"));
    Check(Mage, "Common_Hands_Guardian", false, TEXT("아군 보호막 스킬 또는 장비 필요"));
    FRunPartyMember Support = Mage;
    if (!TestTrue(TEXT("돌봄의 고리 착용"), Fixture.Equip(Support, "Common_Acc_Bond", FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Accessory"))))) return false;
    Check(Support, "Common_Hands_Guardian", true, TEXT("전투 시작 시 아군 보호막"));
    FRunPartyMember Rogue = Fixture.Create("Rogue");
    if (!TestTrue(TEXT("쌍수 맹독 찌르기 준비"), Fixture.Equip(Rogue, "Weapon_Dagger_Purple", Main))) return false;
    Check(Rogue, "Common_Hands_Weld", true, TEXT("맹독 찌르기"));
    if (!TestTrue(TEXT("보호막이 있는 지팡이 장착"), Fixture.Equip(Mage, "Common_Staff_Ward", Main))) return false;
    Check(Mage, "Common_Hands_Bridge", true, TEXT("보호막"));
    FRunPartyMember Inactive = Mage;
    if (!TestTrue(TEXT("참격이 없는 마법사의 장갑"), Fixture.Equip(Inactive, "Common_Hands_LongBlade", Hands))) return false;
    TestFalse(TEXT("참격이 없으면 기존 장갑 미발동"), RunSkillDependencies::EvaluateEquipped(Inactive, RunEquipmentRules::FindItemIndexAtSlot(Inactive, Hands)).bCompatible);
    Check(Inactive, "Common_Hands_Guardian", true, TEXT("보호막"));
    if (!TestTrue(TEXT("치유가 있는 지팡이로 교체"), Fixture.Equip(Mage, "Common_Staff_Hymn", Main))) return false;
    Check(Mage, "Common_Hands_Bridge", true, TEXT("치유"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunShieldLinkSaveTest, "ProjectA.Run.Equipment.Comparison.LinkedGearSave", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunShieldLinkSaveTest::RunTest(const FString& Parameters)
{
    RunItemComparisonTests::FFixture Fixture;
    if (!Fixture.Load(*this, {"Common_Dagger_Blessed", "Common_Hands_Guardian", "Common_Staff_Ward"})) return false;
    TStrongObjectPtr<URunSaveGame> Original(NewObject<URunSaveGame>());
    Original->Party = {Fixture.Create("Rogue"), Fixture.Create("Mage")};
    Original->Party[1].SlotIndex = 1;
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Hands = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Hands"));
    if (!TestTrue(TEXT("축복받은 단검 장착"), Fixture.Equip(Original->Party[0], "Common_Dagger_Blessed", Main))) return false;
    if (!TestTrue(TEXT("수호의 지팡이 장착"), Fixture.Equip(Original->Party[1], "Common_Staff_Ward", Main))) return false;
    if (!TestTrue(TEXT("수호자의 장갑 장착"), Fixture.Equip(Original->Party[1], "Common_Hands_Guardian", Hands))) return false;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("장비를 포함한 여정 저장"), UGameplayStatics::SaveGameToMemory(Original.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestTrue(TEXT("두 캐릭터 복원"), Restored.IsValid() && Restored->Party.Num() == 2)) return false;
    const auto Check = [&](int32 Index, FGameplayTag Slot, FName Passive)
    {
        const FRunPartyMember& Member = Restored->Party[Index];
        TArray<FRunEquipmentVisual> Equipment;
        if (!TestTrue(TEXT("저장한 장비에서 전투 구성 복구"), RunEquipmentRules::BuildVisuals(Member, Equipment, Fixture.Error, false))) return;
        const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(Passive);
        TestTrue(Passive.ToString(), Equipment.ContainsByPredicate([&](const FRunEquipmentVisual& Item) { return Item.SlotTag == Slot && Item.ItemTags.HasTagExact(Tag); }));
    };
    Check(0, Main, "Item.Passive.BlessedTwin");
    Check(1, Hands, "Item.Passive.GuardianGloves");
    return true;
}

#endif
