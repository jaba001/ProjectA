#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatReport.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/RunRewardTestHelpers.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    struct FTownServiceFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        FString Slot = TEXT("TownService_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FText Error;

        ~FTownServiceFixture()
        {
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
        }

        bool Initialize()
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            if (!Run->PartyDefinition) return false;
            Run->EnableCheckpointSaving(Slot);
            TArray<FRunPartyMember> Party;
            const FName Classes[] = {TEXT("Mage"), TEXT("Archer"), TEXT("Warrior"), TEXT("Rogue")};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Classes); ++Index)
            {
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.ClassId = Classes[Index];
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("마을 방문자 %d"), Index));
                Member.bCreated = true;
                Member.bPlayerControlled = Index == 0;
            }
            return Run->InitializeTargetRun(Party, Error) && Run->GetEncounterProgress().TownTag == RunTownLayout::GetBasicTownTag();
        }

        bool ChooseSecondTown(bool bHotSpring)
        {
            TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Save) return false;
            for (int32 Seed = 1; Seed <= 10000; ++Seed)
            {
                Save->TargetRun.EncounterSeed = Seed;
                const FRunTownDefinition* Town = RunTownLayout::SelectTown(Save->TargetRun, 2);
                if (!Town || RunTownServices::IsHotSpring(Town->TownTag) != bHotSpring) continue;
                if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, 0, 0, Save->EncounterProgress.Offers)
                    || !RunTownLayout::ApplyVisit(Save->TargetRun, 0, Save->EncounterProgress)) return false;
                return FRunCheckpointStorage::Save(Save.Get(), Slot, Error) && Run->LoadStandaloneCheckpoint(Error);
            }
            return false;
        }

        // Injure companions too, so a party-wide heal cannot pass as a personal purchase.
        // 동료도 다치게 해 파티 전체 회복이 개인 결제로 잘못 통과하지 않도록 합니다.
        bool PrepareGuests(float HP, float MP, int32 Gold)
        {
            TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Save) return false;
            for (FRunPartyMember& Member : Save->Party)
            {
                Member.CurrentHP = Member.bPlayerControlled ? HP : 1.f;
                Member.CurrentMP = Member.bPlayerControlled ? MP : 0.f;
                Member.Gold = Gold;
            }
            return FRunCheckpointStorage::Save(Save.Get(), Slot, Error) && Run->LoadStandaloneCheckpoint(Error);
        }

        FRunTownServiceCommand Command(ETownService Service, int32 Index = 0) const
        {
            FRunTownServiceCommand Result;
            Result.Service = Service;
            Result.CharacterId = Run->GetPartyMembers()[Index].CharacterId;
            Result.TownTag = Run->GetEncounterProgress().TownTag;
            Result.Visit = Run->GetCompletedNodes().Num() / 2 + 1;
            if (Service == ETownService::HotSpring) Result.ExpectedBathCount = Run->GetTargetRunState().BathCount(Result.CharacterId, Result.Visit);
            if (Service == ETownService::InnTable)
            {
                if (const auto* Meal = RunInnTable::Meals().Find(Result.TownTag)) Result.Selection.Option = Meal->Tag;
            }
            return Result;
        }

        bool Use(ETownService Service)
        {
            const FRunAccountId Account = Run->GetPartyMembers()[0].OwnerAccountId;
            return Run->UseTownService(Account, Command(Service), Error);
        }

        TArray<uint8> Bytes() const
        {
            TArray<uint8> Result;
            UGameplayStatics::LoadDataFromSlot(Result, Slot, 0);
            return Result;
        }

        bool MatchesParty(const TArray<FRunPartyMember>& Expected) const
        {
            const TArray<FRunPartyMember>& Actual = Run->GetPartyMembers();
            if (Expected.Num() != Actual.Num()) return false;
            for (int32 Index = 0; Index < Expected.Num(); ++Index)
            {
                if (!FRunPartyMember::StaticStruct()->CompareScriptStruct(&Expected[Index], &Actual[Index], 0)) return false;
            }
            return true;
        }

        bool WinNextCombat()
        {
            const int32 Index = Run->GetCompletedNodes().Num();
            const FGameplayTag Difficulty = Index % 2 == 0 ? RunPveDifficulty::GetMediumTag() : FGameplayTag();
            if (!Run->LeaveRunEncounter() || !Run->GetNodes().IsValidIndex(Index)) return false;
            if (!Run->BeginEncounter(Run->GetNodes()[Index].NodeId, Difficulty) || !Run->MarkCombatStarted()) return false;
            TMap<int32, float> FinalMP;
            FinalMP.Add(0, 0.f);
            if (!Run->CompleteEncounter(ECombatResult::Victory, {}, {}, &FinalMP) || !RunRewardTests::CollectPendingGoldRewards(Run.Get())) return false;
            return RunRewardTests::ContinueWithFirstTown(*Run);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownStayTest, "ProjectA.Run.TownStay.PauseAndDeparture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownStayTest::RunTest(const FString& Parameters)
{
    const float Full = GetDefault<UProjectATownSettings>()->StaySeconds;
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("새 여정 시작"), Fixture.Initialize())) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    TestEqual(TEXT("첫 마을은 전체 시간으로 시작한다"), Run.GetTownSecondsLeft(), Full);
    TestFalse(TEXT("시간이 남아 있다"), Run.AdvanceTownStay(40.f));

    // The board still belongs to the stay, so waiting there cannot stop the clock.
    // 게시판도 체류에 포함되므로 그곳에서 기다려도 시계가 멈추지 않습니다.
    if (!TestTrue(TEXT("퀘스트 게시판으로 이동"), Run.LeaveRunEncounter() && Run.CanReturnToTown())) return false;
    Run.AdvanceTownStay(10.f);
    TestEqual(TEXT("게시판에서도 시간이 흐른다"), Run.GetTownSecondsLeft(), Full - 50.f);
    if (!TestTrue(TEXT("이어하기"), Run.ReturnToTown() && Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestEqual(TEXT("이어하기는 저장한 시간을 유지한다"), Run.GetTownSecondsLeft(), Full - 50.f);

    if (!TestTrue(TEXT("PvE 전투 시작"), Run.LeaveRunEncounter() && Run.BeginEncounter(Run.GetNodes()[0].NodeId, RunPveDifficulty::GetMediumTag()) && Run.MarkCombatStarted())) return false;
    TestFalse(TEXT("전투 중에는 체류가 아니다"), Run.IsTownStayOpen());
    Run.AdvanceTownStay(1000.f);
    TestEqual(TEXT("전투 중에는 시간이 멈춘다"), Run.GetTownSecondsLeft(), Full - 50.f);
    if (!TestTrue(TEXT("PvE 승리"), Run.CompleteEncounter(ECombatResult::Victory, {}))) return false;
    Run.AdvanceTownStay(1000.f);
    TestEqual(TEXT("결과창에서도 시간이 멈춘다"), Run.GetTownSecondsLeft(), Full - 50.f);
    if (!TestTrue(TEXT("마을 복귀"), RunRewardTests::CollectPendingGoldRewards(&Run) && Run.ContinueRun() && Run.IsTownStayOpen())) return false;
    const float Returned = Full - 50.f + GetDefault<UProjectATownSettings>()->QuestVictorySeconds;
    TestEqual(TEXT("이기고 돌아오면 남은 시간이 늘어난다"), Run.GetTownSecondsLeft(), Returned);
    TestTrue(TEXT("이어하기로 시간을 다시 받지 않는다"), Run.LoadStandaloneCheckpoint(Fixture.Error) && Run.GetTownSecondsLeft() == Returned);

    // An open shop closes before the forced departure.
    // 강제로 출발하기 전에 열린 상점을 닫습니다.
    const FRunEncounterOffer* Shop = Run.GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsItemShop(); });
    if (!TestTrue(TEXT("상점 입장"), Shop && Run.SelectRunEncounter(Shop->EncounterId))) return false;
    TestTrue(TEXT("시간이 끝난다"), Run.AdvanceTownStay(Full));
    TestTrue(TEXT("PvP로 출발한다"), Run.EndTownStay() && Run.GetPhase() == ERunPhase::Map && Run.GetCompletedNodes().Num() == 1);
    TestNotNull(TEXT("PvP 상대를 배정한다"), Run.GetTargetRunState().FindPvpOpponent(1));
    TestFalse(TEXT("출발하면 체류가 끝난다"), Run.IsTownStayOpen() || Run.EndTownStay());
    if (!TestTrue(TEXT("다음 마을 도착"), Run.BeginEncounter(Run.GetNodes()[1].NodeId, FGameplayTag()) && Run.MarkCombatStarted() && Run.CompleteEncounter(ECombatResult::Victory, {})
        && RunRewardTests::CollectPendingGoldRewards(&Run) && RunRewardTests::ContinueWithFirstTown(Run))) return false;
    TestEqual(TEXT("다음 마을은 전체 시간으로 다시 시작한다"), Run.GetTownSecondsLeft(), Full);

    for (const bool bOnBoard : {false, true})
    {
        FTownServiceFixture Idle;
        if (!TestTrue(TEXT("퀘스트를 받지 않은 여정"), Idle.Initialize() && (!bOnBoard || Idle.Run->LeaveRunEncounter()))) return false;
        TestTrue(TEXT("시간이 끝난다"), Idle.Run->AdvanceTownStay(Full));
        TestTrue(TEXT("퀘스트를 건너뛰고 출발한다"), Idle.Run->EndTownStay() && RunPveDifficulty::IsSkipped(Idle.Run->GetTargetRunState(), 0) && Idle.Run->GetPhase() == ERunPhase::Map);
        TestNotNull(TEXT("건너뛴 뒤 PvP 상대를 배정한다"), Idle.Run->GetTargetRunState().FindPvpOpponent(1));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunSkillPriorityCommandTest, "ProjectA.Run.SkillPriority.OwnerAndPersistence", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunSkillPriorityCommandTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("마법사가 이끄는 새 여정 시작"), Fixture.Initialize())) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    const FRunPartyMember Initial = Run.GetPartyMembers()[0];
    const FRunAccountId Owner = Initial.OwnerAccountId;
    FRunAccountId Stranger = Owner;
    Stranger.Subject += TEXT("-other");
    FRunSkillCommand Command;
    Command.CharacterId = Initial.CharacterId;
    Command.ExpectedRevision = Initial.Equipment.Revision;
    Command.Mode = ERunSkillMode::Priority;
    TestTrue(TEXT("기본 설정은 자동"), Initial.SkillPriority.Mode == ERunSkillMode::Auto);
    TestFalse(TEXT("다른 계정으로 변경 거절"), Run.ChangeSkillPriority(Stranger, Command, Fixture.Error));
    if (!TestTrue(TEXT("소유자의 우선순위 모드 전환"), Run.ChangeSkillPriority(Owner, Command, Fixture.Error))) return false;
    const TArray<FRunPartyMember> Before = Run.GetPartyMembers();
    const TArray<uint8> Saved = Fixture.Bytes();
    if (!TestTrue(TEXT("기본 지팡이의 스킬 두 개 이상 등록"), Before[0].SkillPriority.Order.Num() >= 2)) return false;
    TestTrue(TEXT("우선순위 모드 적용"), Before[0].SkillPriority.Mode == ERunSkillMode::Priority);
    TestEqual(TEXT("전환 시 장비 변경 번호 증가"), Before[0].Equipment.Revision, Initial.Equipment.Revision + 1);
    Command.Source = Before[0].SkillPriority.Order[1];
    Command.Destination = Before[0].SkillPriority.Order[0];
    TestFalse(TEXT("이전 장비 변경 번호로 순서 변경 거절"), Run.ChangeSkillPriority(Owner, Command, Fixture.Error));
    Command.ExpectedRevision = Before[0].Equipment.Revision;
    FRunSkillCommand Invalid = Command;
    Invalid.Source = TEXT("Skill.Active.Unknown");
    TestFalse(TEXT("목록에 없는 스킬 이동 거절"), Run.ChangeSkillPriority(Owner, Invalid, Fixture.Error));
    Invalid = Command;
    Invalid.Destination = TEXT("Skill.Active.Unknown");
    TestFalse(TEXT("목록에 없는 위치로 이동 거절"), Run.ChangeSkillPriority(Owner, Invalid, Fixture.Error));
    TestTrue(TEXT("거절 후 파티와 저장 유지"), Fixture.MatchesParty(Before) && Fixture.Bytes() == Saved);
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 순서 변경 거절"), Run.ChangeSkillPriority(Owner, Command, Fixture.Error));
    TestTrue(TEXT("저장 실패 후 파티와 원본 파일 유지"), Fixture.MatchesParty(Before) && Fixture.Bytes() == Saved);
    if (!TestTrue(TEXT("같은 명령을 재시도해 두 번째 스킬을 처음으로 이동"), Run.ChangeSkillPriority(Owner, Command, Fixture.Error))) return false;
    TArray<FRunPartyMember> Expected = Before;
    Expected[0].SkillPriority.Order.Swap(0, 1);
    ++Expected[0].Equipment.Revision;
    TestTrue(TEXT("해당 캐릭터의 순서와 변경 번호만 수정"), Fixture.MatchesParty(Expected));
    Command.Source = Command.Destination = NAME_None;
    Command.Mode = ERunSkillMode::Cycle;
    Command.ExpectedRevision = Expected[0].Equipment.Revision;
    if (!TestTrue(TEXT("순환 모드 전환"), Run.ChangeSkillPriority(Owner, Command, Fixture.Error))) return false;
    Expected[0].SkillPriority.Mode = ERunSkillMode::Cycle;
    ++Expected[0].Equipment.Revision;
    if (!TestTrue(TEXT("이어하기로 순환 모드와 변경한 순서 복원"), Run.LoadStandaloneCheckpoint(Fixture.Error) && Fixture.MatchesParty(Expected))) return false;
    if (!TestTrue(TEXT("전투 출발"), Run.LeaveRunEncounter())) return false;
    Command.Mode = ERunSkillMode::Auto;
    Command.ExpectedRevision = Expected[0].Equipment.Revision;
    return TestFalse(TEXT("출발 후에는 우선순위 변경 거절"), Run.ChangeSkillPriority(Owner, Command, Fixture.Error));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunQuiverCapacityTest, "ProjectA.Run.Equipment.QuiverCapacity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunQuiverCapacityTest::RunTest(const FString& Parameters)
{
    FText Error;
    TArray<FRunItemDefinition> Catalog;
    if (!RunItemShopCatalog::Load(Catalog, Error)) return false;
    FRunPartyMember Member;
    FRunEquipmentSlot& Slot = Member.Equipment.Slots.AddDefaulted_GetRef();
    Slot.SlotTag = URunEquipmentCatalog::GetWeaponSlot(1);
    TestFalse(TEXT("화살통이 없으면 잔탄을 기록하지 않는다"), RunEquipmentRules::SetEquippedAmmo(Member, 1));
    for (const FRunItemDefinition& Item : Catalog)
    {
        if (Item.AmmoCapacity == 0) continue;
        Slot.ItemIndex = Member.Items.Add(Item);
        TestEqual(Item.ItemId.ToString(), RunEquipmentRules::GetQuiverCapacity(Item), Item.AmmoCapacity);
        if (!TestTrue(TEXT("장착한 화살통의 소모량만 기록"), RunEquipmentRules::SetEquippedAmmo(Member, 0))) return false;
        TestEqual(Item.ItemId.ToString(), Member.Items.Last().AmmoSpent, Item.AmmoCapacity == CombatRoundRules::MaximumAmmo ? 0 : Item.AmmoCapacity);
    }
    if (!TestFalse(TEXT("화살통 목록 확인"), Member.Items.IsEmpty())) return false;
    Member.Items[0].AmmoCapacity = 0;
    TestEqual(TEXT("용량이 지정되지 않은 화살통은 기본 프로필 적용"), RunEquipmentRules::GetQuiverCapacity(Member.Items[0]), 30);
    RunEquipmentRules::RefillQuivers(Member);
    for (const FRunItemDefinition& Item : Member.Items) TestEqual(Item.ItemId.ToString(), Item.AmmoSpent, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownQuiverTest, "ProjectA.Run.TownServices.QuiverRefill", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownQuiverTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("궁수가 포함된 파티로 마을에서 시작"), Fixture.Initialize())) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Save) return false;
    const FGameplayTag OffHand = URunEquipmentCatalog::GetWeaponSlot(1);
    // Companion shopping can replace the quiver or shift its bag index when a spare bow is sold.
    // 동료가 화살통을 교체하거나 여분의 활을 팔면 가방 인덱스가 바뀔 수 있어 현재 보조 손을 다시 조회합니다.
    const auto EquippedQuiver = [&Run, OffHand]() -> const FRunItemDefinition*
    {
        const FRunPartyMember& Archer = Run.GetPartyMembers()[1];
        const int32 Index = RunEquipmentRules::FindItemIndexAtSlot(Archer, OffHand);
        return Archer.Items.IsValidIndex(Index) ? &Archer.Items[Index] : nullptr;
    };
    const auto Arrows = [&EquippedQuiver]()
    {
        const FRunItemDefinition* Item = EquippedQuiver();
        const int32 Capacity = Item ? RunEquipmentRules::GetQuiverCapacity(*Item) : 0;
        return Capacity > 0 ? Capacity - Item->AmmoSpent : INDEX_NONE;
    };
    if (!TestNotNull(TEXT("궁수의 기본 화살통 장착"), EquippedQuiver())) return false;
    TestEqual(TEXT("첫 마을의 기본 화살통은 가득 차 있다"), Arrows(), 30);

    // Seed a different party member's bag with a partially used, larger quiver.
    // 다른 파티원의 가방에 일부 사용한 대용량 화살통을 넣습니다.
    const FRunItemDefinition* Blue = Save->ItemShopState.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Quiver_Blue"); });
    FRandomStream Random(51);
    const int32 Spare = Save->Party[0].Items.AddDefaulted();
    FRunItemDefinition& Bag = Save->Party[0].Items[Spare];
    if (!Blue || !RunWeaponSkillRules::Generate(*Blue, Save->WeaponSkillRules, Random, Bag, Fixture.Error)) return false;
    Bag.AmmoSpent = 51;
    if (!FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error)) return false;
    TestFalse(TEXT("용량을 초과한 소모량은 거절"), Run.LoadStandaloneCheckpoint(Fixture.Error));
    Bag.AmmoSpent = 11;
    if (!FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error) || !Run.LoadStandaloneCheckpoint(Fixture.Error)) return false;
    TestEqual(TEXT("이어하기만으로 예비 화살통을 채우지 않는다"), Run.GetPartyMembers()[0].Items[Spare].AmmoSpent, 11);
    if (!Run.LeaveRunEncounter() || !Run.BeginEncounter(Run.GetNodes()[0].NodeId, RunPveDifficulty::GetMediumTag())) return false;
    if (!Run.MarkCombatStarted()) return false;
    if (!TestNotNull(TEXT("퀘스트에 가져간 화살통"), EquippedQuiver())) return false;
    const int32 QuestCapacity = RunEquipmentRules::GetQuiverCapacity(*EquippedQuiver());
    if (!TestTrue(TEXT("퀘스트 출발 시 화살통이 가득 차 있다"), QuestCapacity > 0 && Arrows() == QuestCapacity)) return false;
    TMap<int32, int32> Ammo;
    Ammo.Add(1, QuestCapacity + 1);
    TestFalse(TEXT("잘못된 최종 잔탄으로 전투를 끝낼 수 없다"), Run.CompleteEncounter(ECombatResult::Victory, {}, {}, nullptr, nullptr, Ammo));
    Ammo[1] = 0;
    if (!TestTrue(TEXT("빈 화살통으로 퀘스트 완료"), Run.CompleteEncounter(ECombatResult::Victory, {}, {}, nullptr, nullptr, Ammo))) return false;
    if (!Run.LoadStandaloneCheckpoint(Fixture.Error) || !RunRewardTests::CollectPendingGoldRewards(&Run)) return false;
    TestEqual(TEXT("결과 화면을 다시 열어도 잔탄 유지"), Arrows(), 0);
    TArray<FRunEquipmentVisual> Visuals;
    if (!RunEquipmentRules::BuildVisuals(Run.GetPartyMembers()[1], Visuals, Fixture.Error, false)) return false;
    const FRunEquipmentVisual* Quiver = Visuals.FindByPredicate([OffHand](const FRunEquipmentVisual& Item) { return Item.SlotTag == OffHand; });
    if (!TestNotNull(TEXT("장착된 화살통"), Quiver)) return false;
    TestEqual(TEXT("전투 장비 잔탄 유지"), Quiver->GetRemainingAmmo(), 0);
    TestEqual(TEXT("전투 중 보충 한도 유지"), Quiver->AmmoCapacity, QuestCapacity);
    const FString Details = RunItemPresentation::EquipmentDetails(Bag).ToString();
    TestTrue(TEXT("예비 화살통의 잔탄과 보충 시점 안내"), Details.Contains(TEXT("39/50발")) && Details.Contains(TEXT("마을에 도착")));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("마을 도착 저장 실패"), Run.ContinueRun());
    TestEqual(TEXT("저장 실패 시 빈 화살통 유지"), Arrows(), 0);
    if (!TestTrue(TEXT("같은 마을에 복귀하고 이어하기"), Run.ContinueRun() && Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestEqual(TEXT("궁수가 장착한 화살통 보충"), Arrows(), QuestCapacity);
    const FRunItemDefinition& Refilled = Run.GetPartyMembers()[0].Items[Spare];
    TestTrue(TEXT("다른 파티원의 예비 화살통 유지"), Refilled.ItemInstanceId == Bag.ItemInstanceId);
    TestTrue(TEXT("예비 화살통도 원래 용량으로 보충"), Refilled.AmmoSpent == 0 && Refilled.AmmoCapacity == 50);

    if (!Run.LeaveRunEncounter() || !Run.BeginEncounter(Run.GetNodes()[1].NodeId)) return false;
    if (!Run.MarkCombatStarted()) return false;
    if (!TestNotNull(TEXT("스냅샷 전투에 가져간 화살통"), EquippedQuiver())) return false;
    const int32 PvpCapacity = RunEquipmentRules::GetQuiverCapacity(*EquippedQuiver());
    if (!TestTrue(TEXT("스냅샷 전투 출발 시 화살통이 가득 차 있다"), PvpCapacity > 7 && Arrows() == PvpCapacity)) return false;
    Ammo[1] = 7;
    if (!TestTrue(TEXT("스냅샷 전투 종료"), Run.CompleteEncounter(ECombatResult::Victory, {}, {}, nullptr, nullptr, Ammo))) return false;
    TestEqual(TEXT("전투 결과에 일부 남은 화살 저장"), Arrows(), 7);
    if (!TestTrue(TEXT("다음 마을에 도착"), RunRewardTests::ContinueWithFirstTown(Run))) return false;
    TestEqual(TEXT("마을이 바뀌어도 최대치까지 보충"), Arrows(), PvpCapacity);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownStarterKitTest, "ProjectA.Run.TownServices.StarterKit", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownStarterKitTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("황금밀밭 마을에서 4인 파티 시작"), Fixture.Initialize())) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    const TArray<FRunPartyMember> Before = Run.GetPartyMembers();
    const TArray<uint8> Original = Fixture.Bytes();
    FRunAccountId Stranger = Before[0].OwnerAccountId;
    Stranger.Subject += TEXT("-other");
    const ETownService Kit = ETownService::StarterKit;
    TestFalse(TEXT("타인의 촌장 수령 요청 거절"), Run.UseTownService(Stranger, Fixture.Command(Kit), Fixture.Error));
    TestFalse(TEXT("AI 이름으로 대리 수령 거절"), Run.UseTownService(Before[0].OwnerAccountId, Fixture.Command(Kit, 1), Fixture.Error));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("지원 세트 저장 실패"), Fixture.Use(Kit));
    TestTrue(TEXT("실패 시 수령 표시와 전원 소지품 유지"), !Run.GetTargetRunState().bStarterKitClaimed && Fixture.MatchesParty(Before));
    TestTrue(TEXT("실패 시 원본 저장 유지"), !Original.IsEmpty() && Fixture.Bytes() == Original);
    if (!TestTrue(TEXT("재시도 한 번으로 지원 세트 수령"), Fixture.Use(Kit))) return false;
    const TArray<FRunPartyMember> After = Run.GetPartyMembers();
    if (!TestEqual(TEXT("모든 파티원 유지"), After.Num(), Before.Num())) return false;
    const FGameplayTag White = RunItemShopCatalog::ResolveRarityTag(TEXT("흰색"));
    TSet<FGuid> Copies;
    for (int32 Index = 0; Index < Before.Num(); ++Index)
    {
        const FRunPartyMember& Member = After[Index];
        TestEqual(TEXT("AI 포함 무료 지급"), Member.Gold, Before[Index].Gold);
        TestEqual(TEXT("각자 가방 변경 번호 갱신"), Member.Equipment.Revision, Before[Index].Equipment.Revision + 1);
        if (!TestEqual(TEXT("각 캐릭터의 장비 3개 증가"), Member.Items.Num(), Before[Index].Items.Num() + 3)) return false;
        for (int32 ItemIndex = Before[Index].Items.Num(); ItemIndex < Member.Items.Num(); ++ItemIndex)
        {
            const FRunItemDefinition& Item = Member.Items[ItemIndex];
            TestTrue(TEXT("흰색 공통 장비만 지급"), Item.RarityTag == White
                && Item.Tags.HasTag(RunItemCatalog::GetCommonTag())
                && Item.Tags.HasTag(RunItemCatalog::GetEquipmentTag()));
            TestTrue(TEXT("종류가 겹쳐도 개별 사본 보관"), Item.ItemInstanceId.IsValid() && !Copies.Contains(Item.ItemInstanceId));
            Copies.Add(Item.ItemInstanceId);
        }
    }
    TestEqual(TEXT("파티 지원 장비 사본 12개"), Copies.Num(), 12);
    if (!TestTrue(TEXT("지원 세트 저장 복원"), Run.LoadStandaloneCheckpoint(Fixture.Error) && Fixture.MatchesParty(After))) return false;
    TestTrue(TEXT("수령 여부 복원"), Run.GetTargetRunState().bStarterKitClaimed);
    TestFalse(TEXT("이어하기 후 중복 지급 거절"), Fixture.Use(Kit));
    // Force a three-of-a-kind save without relying on the random draw to hit that case.
    // 무작위 결과에 의존하지 않고 같은 장비 세 개가 나온 저장을 구성합니다.
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestNotNull(TEXT("지원 세트 저장 파일"), Save.Get())) return false;
    TArray<FRunItemDefinition>& Items = Save->Party[0].Items;
    for (int32 Offset = 1; Offset < 3; ++Offset)
    {
        const FGuid Id = Items.Last(Offset).ItemInstanceId;
        Items.Last(Offset) = Items.Last();
        Items.Last(Offset).ItemInstanceId = Id;
    }
    if (!TestTrue(TEXT("같은 장비 세 개 저장"), FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error))) return false;
    TestTrue(TEXT("세 사본을 합치지 않고 복원"), Run.LoadStandaloneCheckpoint(Fixture.Error) && Fixture.MatchesParty(Save->Party));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownSpecialtyTest, "ProjectA.Run.TownServices.StartingTownSpecialties", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownSpecialtyTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("황금밀밭에서 새 Run 저장 후 복원"), Fixture.Initialize() && Fixture.PrepareGuests(10.f, 0.f, 100))) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    const FRunPartyMember Buyer = Run.GetPartyMembers()[0];
    const TArray<FRunEncounterOffer> Shops = Run.GetEncounterProgress().Offers;
    const FGameplayTag White = RunItemShopCatalog::ResolveRarityTag(TEXT("흰색"));
    const FGameplayTag Green = RunItemShopCatalog::ResolveRarityTag(TEXT("초록색"));
    const auto IsStartingStock = [&Run, White, Green]()
    {
        const FRunItemShopState& Shop = Run.GetItemShopState();
        if (Shop.Offers.Num() != 5 || Shop.ActiveVisitTag != RunTownLayout::GetVisitTag(1)) return false;
        for (const FRunItemShopOffer& Offer : Shop.Offers)
        {
            if (Offer.Item.RarityTag != White && Offer.Item.RarityTag != Green) return false;
            if (!RunItemShopCatalog::MatchesStockSource(Offer.Item, RunTownLayout::GetBasicTownTag())) return false;
        }
        return true;
    };
    int32 EquipmentShops = 0;
    for (const FRunEncounterOffer& Shop : Shops)
    {
        if (!Shop.IsItemShop()) continue;
        ++EquipmentShops;
        if (!TestTrue(TEXT("황금밀밭 첫 진열은 흰색·초록 장비 5개"), Run.SelectRunEncounter(Shop.EncounterId) && IsStartingStock())) return false;
        TestEqual(TEXT("각 장비 상점의 첫 리롤은 1G"), Run.GetItemShopState().RerollPrice, 1);
        const int32 Revision = Run.GetItemShopState().Revision;
        if (!TestTrue(TEXT("유료 리롤"), Run.PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, FRunItemShopState::GetRerollOfferId(), Fixture.Error, Revision))) return false;
        TestTrue(TEXT("리롤에도 첫 마을 등급 제한"), IsStartingStock());
        if (!TestTrue(TEXT("상점에서 마을 복귀"), Run.LeaveRunEncounter())) return false;
        if (!TestTrue(TEXT("재방문에도 같은 등급 제한"), Run.SelectRunEncounter(Shop.EncounterId) && IsStartingStock())) return false;
        TestEqual(TEXT("재방문 시 다음 리롤은 2G"), Run.GetItemShopState().RerollPrice, 2);
        if (!Run.LeaveRunEncounter()) return false;
    }
    TestEqual(TEXT("특수 인카운터 부지를 제외한 모든 장비 상점 방문"), EquipmentShops, 6);

    // Put the local gloves in the last slot to catch any trimming of a regular specialty on load.
    // 정상 진열된 특산품이 로드 중 사라지지 않는지 확인하도록 마지막 칸에 장갑을 배치합니다.
    const FName ShopId(TEXT("Shop_Item_Hands"));
    if (!Run.SelectRunEncounter(ShopId)) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Save) return false;
    FRunItemShopState& Items = Save->ItemShopState;
    const FRunItemDefinition* Gloves = Items.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Local_Basic"); });
    if (!Gloves || Gloves->Price != 1
        || Gloves->CatalogRarityTag != White) return false;
    const int32 Existing = Items.Offers.IndexOfByPredicate([Gloves](const FRunItemShopOffer& Offer) { return Offer.Item.ItemId == Gloves->ItemId; });
    if (Existing != INDEX_NONE) Items.Offers.Swap(Existing, Items.Offers.Num() - 1);
    FRandomStream Random(37);
    FRunItemShopOffer& Last = Items.Offers.Last();
    if (!RunWeaponSkillRules::Generate(*Gloves, Save->WeaponSkillRules, Random, Last.Item, Fixture.Error)) return false;
    for (FRunTownShopStock& Stock : Save->EncounterProgress.TownStocks) if (Stock.EncounterId == ShopId) Stock.Offers = Items.Offers;
    if (!FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error) || !Run.LoadStandaloneCheckpoint(Fixture.Error)) return false;
    const int32 Gold = Run.GetPartyMembers()[0].Gold;
    if (!TestTrue(TEXT("마지막 칸 특산품 구매"), Run.PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, Last.OfferId, Fixture.Error, Items.Revision))) return false;
    TestEqual(TEXT("흰색 장갑 가격"), Run.GetPartyMembers()[0].Gold, Gold - 1);
    if (!Run.LeaveRunEncounter() || !Run.LoadStandaloneCheckpoint(Fixture.Error)
        || !Run.SelectRunEncounter(ShopId)) return false;
    const FRunItemShopOffer& Sold = Run.GetItemShopState().Offers.Last();
    return TestTrue(TEXT("재입장 후에도 판매 완료된 특산 장갑 유지"), Sold.bSold && Sold.Item.ItemInstanceId == Last.Item.ItemInstanceId);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownInnTest, "ProjectA.Run.TownServices.Inn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownInnTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("활성 일반 마을별 요리"), RunInnTable::Meals().Num(), 41);
    for (const TCHAR* Town : {TEXT("DragonBones"), TEXT("Atlantis"), TEXT("Outlaw"), TEXT("Steam"), TEXT("Caravan"), TEXT("Cyberpunk")})
    {
        const auto Theme = FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Theme.")) + Town)));
        TestTrue(FString(Town) + TEXT(" 여관 메뉴 등록"), RunInnTable::Meals().Contains(Theme));
    }
    TestEqual(TEXT("거래형과 사연형 손님"), RunInnTable::Guests().Num(), 12);
    TSet<FGameplayTag> Options;
    for (const auto& Guest : RunInnTable::Guests())
    {
        TestEqual(TEXT("한 사람당 제안 두 개"), Guest.Options.Num(), 2);
        for (const auto& Offer : Guest.Options) Options.Add(Offer.Tag);
    }
    TestEqual(TEXT("중복 없는 제안"), Options.Num(), 24);
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("여관 이용 준비"), Fixture.Initialize() && Fixture.PrepareGuests(3.5f, 2.f, 10))) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    const TArray<FRunPartyMember> Before = Run.GetPartyMembers();
    const FRunPartyMember& Buyer = Before[0];
    const TArray<uint8> Original = Fixture.Bytes();
    const auto Command = Fixture.Command(ETownService::InnTable);
    const auto Menu = RunInnTable::Menu(Run.GetTargetRunState(), Run.GetEncounterProgress(), Buyer);
    if (!TestTrue(TEXT("오늘의 요리, 거래 손님, 사연 손님"), Menu.Meal.IsValid() && Menu.Trade.IsValid() && Menu.Story.IsValid())) return false;
    FRunAccountId Stranger = Buyer.OwnerAccountId;
    Stranger.Subject += TEXT("-other");
    TestFalse(TEXT("타인 계정 결제 거절"), Run.UseTownService(Stranger, Command, Fixture.Error));
    TestFalse(TEXT("AI 대리 결제 거절"), Run.UseTownService(Buyer.OwnerAccountId, Fixture.Command(ETownService::InnTable, 1), Fixture.Error));
    FRunTownServiceCommand Invalid = Command;
    Invalid.Selection.Option = FGameplayTag::RequestGameplayTag(TEXT("Town.Meal.Volcano"));
    TestFalse(TEXT("다른 마을 요리 거절"), Run.UseTownService(Buyer.OwnerAccountId, Invalid, Fixture.Error));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("여관 저장 실패"), Fixture.Use(ETownService::InnTable));
    TestTrue(TEXT("실패 시 잔액과 원본 저장 유지"), Fixture.MatchesParty(Before) && Fixture.Bytes() == Original);
    if (!TestTrue(TEXT("식사 확정"), Fixture.Use(ETownService::InnTable))) return false;
    const TArray<FRunPartyMember> After = Run.GetPartyMembers();
    TestEqual(TEXT("본인만 한 번 결제"), After[0].Gold, Buyer.Gold - 1);
    TestEqual(TEXT("즉시 회복 없음"), After[0].CurrentHP, Buyer.CurrentHP);
    for (int32 Index = 1; Index < Before.Num(); ++Index)
    {
        TestTrue(TEXT("동료 골드와 자원 유지"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Before[Index], &After[Index], 0));
    }
    if (!TestTrue(TEXT("식사·잔액 복원"), Run.LoadStandaloneCheckpoint(Fixture.Error) && Fixture.MatchesParty(After))) return false;
    const auto& Seat = Run.GetTargetRunState().InnTable.Seats.FindChecked(Buyer.CharacterId);
    TestTrue(TEXT("요리와 손님 복원"), Seat.Active == Menu.Meal && Seat.Trade == Menu.Trade && Seat.Story == Menu.Story);
    TestFalse(TEXT("같은 방문 결제 재시도 거절"), Fixture.Use(ETownService::InnTable));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunInnPromisesTest, "ProjectA.Run.TownServices.InnPromises", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunInnPromisesTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("식탁 준비"), Fixture.Initialize() && Fixture.PrepareGuests(20.f, 0.f, 100))) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Save) return false;
    auto& Member = Save->Party[0];
    auto& State = Save->TargetRun;
    auto& Seat = State.InnTable.Seats.FindChecked(Member.CharacterId);
    const auto Fresh = Seat;
    const auto Tag = [](const TCHAR* Key) { return FGameplayTag::RequestGameplayTag(FName(Key)); };
    const auto Choose = [&](const TCHAR* Key)
    {
        FRunInnSelection Selection;
        Selection.Option = Tag(Key);
        return RunInnTable::Apply(*Save, 0, Selection, Fixture.Error);
    };
    Seat.Story = Tag(TEXT("Town.Guest.Sori"));
    if (!TestTrue(TEXT("소리와 약속"), Choose(TEXT("Town.Guest.Sori.Two")))) return false;
    FCombatReport Report;
    Report.InnAchievements.Add(Member.SlotIndex, INDEX_NONE);
    RunInnTable::Settle(*Save, &Report, true);
    TestEqual(TEXT("식사비 1G를 내고 공연료 3G 수령"), Member.Gold, 102);
    RunInnTable::Settle(*Save, &Report, true);
    TestEqual(TEXT("정산 재시도 중복 수령 차단"), Member.Gold, 102);
    Seat = Fresh;
    Seat.Story = Tag(TEXT("Town.Guest.Sori"));
    if (!TestTrue(TEXT("소리와 다른 약속"), Choose(TEXT("Town.Guest.Sori.Three")))) return false;
    RunInnTable::Settle(*Save, &Report, false);
    TestEqual(TEXT("전투 패배 시 공연료 미지급"), Member.Gold, 101);
    Seat = Fresh;
    Seat.Story = Tag(TEXT("Town.Guest.Byeol"));
    const auto Weapon = FRunEncounterOffer::GetBasicItemShopTag();
    RunInnTable::Trade(Seat, Weapon, TEXT("Shop_Item_Basic"), true, 0);
    TestFalse(TEXT("별 · 사용한 가게 약속 차단"), Choose(TEXT("Town.Guest.Byeol.Father")));
    if (!TestTrue(TEXT("다른 세 가게 약속 가능"), Choose(TEXT("Town.Guest.Byeol.Mother")))) return false;
    State.PveDifficulty.SelectedTags = {RunPveDifficulty::GetMediumTag()};
    RunInnTable::Settle(*Save, nullptr, true);
    TestTrue(TEXT("중 난이도 승리 할인권"), Seat.bCoupon);
    RunInnTable::Trade(Seat, Tag(TEXT("Encounter.Shop.Item.Feet")), TEXT("Shop_Item_Feet"), false, 1);
    TestFalse(TEXT("1G에 사용해도 잔액 소멸"), Seat.bCoupon);
    State.PveDifficulty.SelectedTags.Reset();
    Seat = Fresh;
    Seat.Story = Tag(TEXT("Town.Guest.Byeol"));
    if (!TestTrue(TEXT("별과 약속"), Choose(TEXT("Town.Guest.Byeol.Father")))) return false;
    RunInnTable::Trade(Seat, Weapon, TEXT("Shop_Item_Basic"), true, 0);
    TestFalse(TEXT("리롤하면 약속 종료"), Seat.Active.IsValid());
    Seat = Fresh;
    Seat.Trade = Tag(TEXT("Town.Guest.Danbi"));
    if (!TestTrue(TEXT("단비의 장갑 꾸러미"), Choose(TEXT("Town.Guest.Danbi.Hands")))) return false;
    TestEqual(TEXT("장갑 두 점"), Seat.ExtraStock.Num(), 2);
    TestTrue(TEXT("진열 저장 가능"), RunInnTable::Validate(*Save, Fixture.Error));
    RunInnTable::Trade(Seat, Weapon, TEXT("Shop_Item_Basic"), true, 0);
    TestEqual(TEXT("다른 가게 리롤은 유지"), Seat.ExtraStock.Num(), 2);
    RunInnTable::Trade(Seat, Tag(TEXT("Encounter.Shop.Item.Hands")), Seat.ExtraShop, true, 0);
    TestTrue(TEXT("장갑 리롤로 추가 진열 종료"), Seat.ExtraStock.IsEmpty());
    Seat = Fresh;
    Seat.Trade = Tag(TEXT("Town.Guest.Roco"));
    if (!TestTrue(TEXT("다음 여관 선결제"), Choose(TEXT("Town.Guest.Roco.Story")))) return false;
    const int32 PaidGold = Member.Gold;
    const auto OriginalTown = Save->EncounterProgress.TownTag;
    Save->EncounterProgress.AfterCompletedNodeCount = 2;
    Save->EncounterProgress.TownTag = RunTownLayout::GetHotSpringTownTag();
    RunInnTable::Prepare(*Save);
    TestTrue(TEXT("온천에서 선결제를 쓰지 않는다"), Seat.bNextStory && !Seat.bPrepaid);
    Save->EncounterProgress.AfterCompletedNodeCount = 4;
    Save->EncounterProgress.TownTag = OriginalTown;
    Save->CompletedNodes.SetNum(4);
    RunInnTable::Prepare(*Save);
    TestTrue(TEXT("다음 일반 여관에서 로코 대신 다른 손님"), Seat.bPrepaid && Seat.Trade != Tag(TEXT("Town.Guest.Roco")));
    TestTrue(TEXT("두 사연형이 서로 다름"), Seat.ExtraStory.IsValid() && Seat.ExtraStory != Seat.Story);
    if (!TestTrue(TEXT("무료 식사"), Choose(TEXT("Town.Meal.Basic")))) return false;
    TestEqual(TEXT("선결제 외 차감 없음"), Member.Gold, PaidGold);
    TestFalse(TEXT("선결제도 한 번만"), Choose(TEXT("Town.Meal.Basic")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownRerollPriceTest, "ProjectA.Run.TownServices.RerollPrice", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownRerollPriceTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("10G로 첫 마을 시작"), Fixture.Initialize() && Fixture.PrepareGuests(10.f, 0.f, 10))) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    const FRunPartyMember Buyer = Run.GetPartyMembers()[0];
    const FName Weapons(TEXT("Shop_Item_Basic"));
    const FName Helmets(TEXT("Shop_Item_Head"));
    const auto Reroll = [&Run, &Buyer, &Fixture]()
    {
        return Run.PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, FRunItemShopState::GetRerollOfferId(), Fixture.Error, Run.GetItemShopState().Revision);
    };
    if (!TestTrue(TEXT("무기 상점에서 첫 리롤"), Run.SelectRunEncounter(Weapons) && Reroll())) return false;
    TestEqual(TEXT("첫 리롤에 1G 차감"), Run.GetPartyMembers()[0].Gold, 9);
    if (!TestTrue(TEXT("무기 상점에서 두 번째 리롤"), Reroll())) return false;
    TestEqual(TEXT("두 번째 리롤에 2G 차감"), Run.GetPartyMembers()[0].Gold, 7);
    TestEqual(TEXT("무기 상점의 다음 리롤은 3G"), Run.GetItemShopState().RerollPrice, 3);
    if (!TestTrue(TEXT("투구 상점으로 이동"), Run.LeaveRunEncounter() && Run.SelectRunEncounter(Helmets))) return false;
    if (!TestTrue(TEXT("투구 상점에서 첫 리롤"), Reroll())) return false;
    TestEqual(TEXT("투구 상점은 별도로 1G 차감"), Run.GetPartyMembers()[0].Gold, 6);
    if (!TestTrue(TEXT("무기 상점 재입장"), Run.LeaveRunEncounter() && Run.SelectRunEncounter(Weapons))) return false;
    if (!TestTrue(TEXT("상점에서 이어하기"), Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestEqual(TEXT("무기 상점은 3G 유지"), Run.GetItemShopState().RerollPrice, 3);
    if (!TestTrue(TEXT("무기 상점에서 세 번째 리롤"), Reroll())) return false;
    const TArray<uint8> Before = Fixture.Bytes();
    TestFalse(TEXT("잔액 3G로 4G 리롤 거절"), Reroll());
    TestEqual(TEXT("거절 시 잔액 유지"), Run.GetPartyMembers()[0].Gold, 3);
    TestEqual(TEXT("거절 시 리롤 비용 유지"), Run.GetItemShopState().RerollPrice, 4);
    TestTrue(TEXT("거절 시 저장 유지"), !Before.IsEmpty() && Before == Fixture.Bytes());
    if (!TestTrue(TEXT("퀘스트 완료 후 같은 마을로 복귀"), Run.LeaveRunEncounter() && Fixture.WinNextCombat())) return false;
    if (!TestTrue(TEXT("투구 상점 재입장"), Run.SelectRunEncounter(Helmets))) return false;
    TestEqual(TEXT("퀘스트 후 투구 상점은 2G 유지"), Run.GetItemShopState().RerollPrice, 2);
    if (!TestTrue(TEXT("퀘스트 후 무기 상점 재입장"), Run.LeaveRunEncounter() && Run.SelectRunEncounter(Weapons))) return false;
    TestEqual(TEXT("퀘스트 후 무기 상점은 4G 유지"), Run.GetItemShopState().RerollPrice, 4);
    if (!TestTrue(TEXT("PvP 후 다음 마을로 이동"), Run.LeaveRunEncounter() && Fixture.WinNextCombat())) return false;
    if (!TestTrue(TEXT("다음 마을의 무기 상점 입장"), Run.SelectRunEncounter(Weapons))) return false;
    TestEqual(TEXT("새 마을의 첫 리롤은 1G"), Run.GetItemShopState().RerollPrice, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownFreeRerollTest, "ProjectA.Run.TownServices.FreeReroll", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownFreeRerollTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("첫 마을에서 시작"), Fixture.Initialize())) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    TestFalse(TEXT("출발 마을은 무료 리롤 없음"), Run.GetPartyMembers()[0].bFreeTownReroll);
    if (!TestTrue(TEXT("첫 퀘스트 승리"), Fixture.WinNextCombat())) return false;
    TestFalse(TEXT("퀘스트 보상과 무료 리롤은 별개"), Run.GetPartyMembers()[0].bFreeTownReroll);
    if (!TestTrue(TEXT("첫 복제전 승리 후 다음 마을로 이동"), Fixture.WinNextCombat() && Fixture.PrepareGuests(1.f, 0.f, 0))) return false;
    if (!TestTrue(TEXT("무료 리롤을 각자 보유한 채 이어하기"), Run.GetPartyMembers()[0].bFreeTownReroll && Run.GetPartyMembers()[1].bFreeTownReroll)) return false;
    const FRunPartyMember Buyer = Run.GetPartyMembers()[0];
    TestEqual(TEXT("스킬 상점 리롤은 유료"), RunTownEffects::RerollPrice(&Buyer, 1, false), 1);
    if (!TestTrue(TEXT("무기 상점 입장"), Run.SelectRunEncounter(TEXT("Shop_Item_Basic")))) return false;
    const int32 Revision = Run.GetItemShopState().Revision;
    const int32 BasePrice = Run.GetItemShopState().RerollPrice;
    const auto Reroll = [&](int32 ExpectedRevision)
    {
        return Run.PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, FRunItemShopState::GetRerollOfferId(), Fixture.Error, ExpectedRevision);
    };
    TestEqual(TEXT("장비 상점은 첫 리롤 무료"), RunTownEffects::RerollPrice(&Buyer, BasePrice), 0);
    const TArray<uint8> Before = Fixture.Bytes();
    TestFalse(TEXT("이전 진열 요청 거절"), Reroll(Revision - 1));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 리롤 취소"), Reroll(Revision));
    TestTrue(TEXT("실패하면 무료 횟수와 저장을 유지"), Run.GetPartyMembers()[0].bFreeTownReroll && Before == Fixture.Bytes());
    if (!TestTrue(TEXT("0G와 HP 1로 무료 리롤 후 이어하기"), Reroll(Revision) && Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    const FRunPartyMember& After = Run.GetPartyMembers()[0];
    TestTrue(TEXT("골드와 HP를 쓰지 않는다"), After.Gold == 0 && After.CurrentHP == 1.f);
    TestTrue(TEXT("본인만 무료 횟수 차감"), !After.bFreeTownReroll && Run.GetPartyMembers()[1].bFreeTownReroll);
    TestEqual(TEXT("다음 리롤은 인상된 정상 비용"), RunTownEffects::RerollPrice(&After, Run.GetItemShopState().RerollPrice), BasePrice + 1);
    TestFalse(TEXT("잔액이 부족하면 두 번째 리롤 거절"), Reroll(Run.GetItemShopState().Revision));
    if (!TestTrue(TEXT("다른 장비 상점으로 이동"), Run.LeaveRunEncounter() && Run.SelectRunEncounter(TEXT("Shop_Item_Head")))) return false;
    TestFalse(TEXT("상점을 바꿔도 무료 횟수는 되살아나지 않는다"), Reroll(Run.GetItemShopState().Revision));
    if (!TestTrue(TEXT("같은 마을의 퀘스트에서 돌아옴"), Run.LeaveRunEncounter() && Fixture.WinNextCombat())) return false;
    TestTrue(TEXT("퀘스트 전의 개인별 무료 횟수 유지"), !Run.GetPartyMembers()[0].bFreeTownReroll && Run.GetPartyMembers()[1].bFreeTownReroll);
    if (!TestTrue(TEXT("다음 PvP로 출발"), Run.LeaveRunEncounter())) return false;
    TestFalse(TEXT("쓰지 않은 무료 리롤은 출발할 때 만료"), Run.GetPartyMembers()[1].bFreeTownReroll);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownServiceVisitTest, "ProjectA.Run.TownServices.Visit", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownServiceVisitTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("일반 여관이 있는 마을 방문 준비"), Fixture.Initialize() && Fixture.ChooseSecondTown(false))) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    const FRunPartyMember Buyer = Run.GetPartyMembers()[0];
    FProfessionDefinition Stats;
    if (!TestTrue(TEXT("회복 상한 조회"), Run.ResolveMemberProfession(Buyer, Stats, Fixture.Error))) return false;
    if (!TestTrue(TEXT("체력과 MP가 가득 찬 상황"), Fixture.PrepareGuests(Stats.MaxHP, static_cast<float>(Stats.MaxMP), 10))) return false;
    TestFalse(TEXT("회복할 자원이 없으면 휴식 거절"), Fixture.Use(ETownService::Rest));
    if (!TestTrue(TEXT("체력이 부족하고 MP가 가득 찬 상황"), Fixture.PrepareGuests(1.f, static_cast<float>(Stats.MaxMP), 3))) return false;
    TestFalse(TEXT("MP가 가득 차면 명상 거절"), Fixture.Use(ETownService::Meditation));
    TestFalse(TEXT("잔액이 부족하면 치료 거절"), Fixture.Use(ETownService::Treatment));
    TestEqual(TEXT("거절 시 골드 유지"), Run.GetPartyMembers()[0].Gold, 3);
    if (!TestTrue(TEXT("거절 후 식사 및 촌장 수령 가능"), Fixture.Use(ETownService::InnTable) && Fixture.Use(ETownService::StarterKit))) return false;
    TestEqual(TEXT("식사는 마나를 바꾸지 않는다"), Run.GetPartyMembers()[0].CurrentMP, static_cast<float>(Stats.MaxMP));
    if (!TestTrue(TEXT("퀘스트 게시판에서 같은 마을로 복귀"), Run.LeaveRunEncounter() && Run.ReturnToTown())) return false;
    TestFalse(TEXT("같은 방문에서 다시 식사할 수 없다"), Fixture.Use(ETownService::InnTable));
    TestEqual(TEXT("식사 한 번만 결제"), Run.GetPartyMembers()[0].Gold, 2);
    TestEqual(TEXT("식사는 체력을 바꾸지 않는다"), Run.GetPartyMembers()[0].CurrentHP, 1.f);
    if (!TestTrue(TEXT("퀘스트 승리 후 마을 복귀 및 저장 복원"), Fixture.WinNextCombat() && Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestFalse(TEXT("퀘스트 복귀 후 지원 세트 재지급 거절"), Fixture.Use(ETownService::StarterKit));
    TestFalse(TEXT("퀘스트 복귀 뒤 같은 식탁 재이용 거절"), Fixture.Use(ETownService::InnTable));
    TestFalse(TEXT("첫 전투에서 요리 소모"), Run.GetTargetRunState().InnTable.Seats.FindChecked(Buyer.CharacterId).Active.IsValid());
    if (!TestTrue(TEXT("PvP 승리 후 두 번째 마을 도착"), Fixture.WinNextCombat() && Run.GetCompletedNodes().Num() == 2)) return false;
    TestTrue(TEXT("지원 세트는 Run 전체에 한 번"), Run.GetTargetRunState().bStarterKitClaimed);
    TestEqual(TEXT("새 마을에서는 최대 HP로 시작"), Run.GetPartyMembers()[0].CurrentHP, Run.ResolveMemberProfession(Run.GetPartyMembers()[0], Stats, Fixture.Error) ? Stats.MaxHP : 0.f);
    if (!TestTrue(TEXT("새 마을에서 다친 상황"), Fixture.PrepareGuests(1.f, 0.f, 3))) return false;
    FRunTownServiceCommand Stale = Fixture.Command(ETownService::InnTable);
    Stale.Visit = 1;
    const int32 Balance = Run.GetPartyMembers()[0].Gold;
    TestFalse(TEXT("이전 구간의 지연 요청 거절"), Run.UseTownService(Buyer.OwnerAccountId, Stale, Fixture.Error));
    if (!TestTrue(TEXT("새 구간에서 여관 이용"), Fixture.Use(ETownService::InnTable))) return false;
    TestEqual(TEXT("두 번째 구간에서도 식사는 1골드"), Run.GetPartyMembers()[0].Gold, Balance - 1);
    TestTrue(TEXT("새 구간 결제 복원"), Run.LoadStandaloneCheckpoint(Fixture.Error) && Run.GetPartyMembers()[0].Gold == Balance - 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunHotSpringTest, "ProjectA.Run.TownServices.HotSpring", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunHotSpringTest::RunTest(const FString& Parameters)
{
    constexpr ETownService Bath = ETownService::HotSpring;
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("온천 마을 경로 준비"), Fixture.Initialize() && Fixture.ChooseSecondTown(true))) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    TestFalse(TEXT("황금밀밭에서는 입욕 불가"), Fixture.Use(Bath));
    if (!TestTrue(TEXT("온천 마을 도착"), Fixture.WinNextCombat() && Fixture.WinNextCombat()
        && RunTownServices::IsHotSpring(Run.GetEncounterProgress().TownTag))) return false;
    if (!TestTrue(TEXT("체력과 마나를 소모한 손님"), Fixture.PrepareGuests(1.f, 0.f, 0))) return false;
    const FRunPartyMember Buyer = Run.GetPartyMembers()[0];
    FProfessionDefinition Stats;
    if (!Run.ResolveMemberProfession(Buyer, Stats, Fixture.Error)) return false;
    const FRunTargetState& State = Run.GetTargetRunState();
    for (ETownService Other : {ETownService::Rest, ETownService::Meditation, ETownService::Treatment})
    {
        TestFalse(TEXT("일반 여관 명령 거절"), Fixture.Use(Other));
    }
    TestFalse(TEXT("AI는 입욕 불가"), Run.UseTownService(Buyer.OwnerAccountId, Fixture.Command(Bath, 1), Fixture.Error));
    const FRunTownServiceCommand First = Fixture.Command(Bath);
    if (!TestTrue(TEXT("첫 입욕"), Fixture.Use(Bath))) return false;
    TestEqual(TEXT("최대 체력 회복"), Run.GetPartyMembers()[0].CurrentHP, Stats.MaxHP);
    TestEqual(TEXT("최대 마나 회복"), Run.GetPartyMembers()[0].CurrentMP, static_cast<float>(Stats.MaxMP));
    TestEqual(TEXT("다른 파티원 HP 보존"), Run.GetPartyMembers()[1].CurrentHP, 1.f);
    TestEqual(TEXT("첫 이용은 중첩 없음"), State.HotSpringStacks(Buyer.CharacterId), 0);
    TestFalse(TEXT("중복 요청으로 HP를 잃지 않음"), Run.UseTownService(Buyer.OwnerAccountId, First, Fixture.Error));
    const TArray<uint8> Before = Fixture.Bytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("재입욕 저장 실패"), Fixture.Use(Bath));
    TestTrue(TEXT("실패 시 체력과 입욕 기록 유지"), Before == Fixture.Bytes()
        && Run.GetPartyMembers()[0].CurrentHP == Stats.MaxHP
        && State.BathCount(Buyer.CharacterId, 2) == 1);
    for (int32 Repeat = 1; Repeat <= 9; ++Repeat)
    {
        if (!TestTrue(TEXT("생존 가능한 동안 재입욕"), Fixture.Use(Bath))) return false;
        TestTrue(TEXT("최대 HP 기준으로 매번 10% 차감"), FMath::IsNearlyEqual(Run.GetPartyMembers()[0].CurrentHP, Stats.MaxHP * (10 - Repeat) / 10.f, 0.001f));
        TestEqual(TEXT("재입욕마다 중첩 한 개"), State.HotSpringStacks(Buyer.CharacterId), Repeat);
    }
    TestFalse(TEXT("치명적인 재입욕 거절"), Fixture.Use(Bath));
    TestEqual(TEXT("골드 없이 이용"), Run.GetPartyMembers()[0].Gold, 0);
    if (!TestTrue(TEXT("온천에서 이어하기"), Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestEqual(TEXT("중첩 복원"), State.HotSpringStacks(Buyer.CharacterId), 9);
    if (!TestTrue(TEXT("회복 후 열 번째 중첩 허용"), Fixture.PrepareGuests(Stats.MaxHP, 1.f, 0) && Fixture.Use(Bath))) return false;
    TestEqual(TEXT("중첩 상한 없음"), State.HotSpringStacks(Buyer.CharacterId), 10);
    if (!TestTrue(TEXT("퀘스트 전투 후 복귀"), Fixture.WinNextCombat() && Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestEqual(TEXT("전투 종료로 중첩 소모"), State.HotSpringStacks(Buyer.CharacterId), 0);
    TestEqual(TEXT("같은 방문의 입욕 기록 유지"), State.BathCount(Buyer.CharacterId, 2), 11);
    if (!TestTrue(TEXT("복귀 후에는 재입욕"), Fixture.Use(Bath))) return false;
    TestEqual(TEXT("다음 전투 중첩은 처음부터"), State.HotSpringStacks(Buyer.CharacterId), 1);
    if (!TestTrue(TEXT("스냅샷 전투 후 다음 마을로 이동"), Fixture.WinNextCombat())) return false;
    TestTrue(TEXT("이전 마을의 중첩과 입욕 기록 정리"), State.HotSpringGuests.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunHotSpringSkipTest, "ProjectA.Run.TownServices.HotSpringSkip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunHotSpringSkipTest::RunTest(const FString& Parameters)
{
    FTownServiceFixture Fixture;
    if (!TestTrue(TEXT("온천 마을로 이동"), Fixture.Initialize() && Fixture.ChooseSecondTown(true)
        && Fixture.WinNextCombat() && Fixture.WinNextCombat())) return false;
    URunStateSubsystem& Run = *Fixture.Run.Get();
    const FGuid Id = Run.GetPartyMembers()[0].CharacterId;
    FProfessionDefinition Stats;
    if (!Run.ResolveMemberProfession(Run.GetPartyMembers()[0], Stats, Fixture.Error)) return false;
    if (!TestTrue(TEXT("체력과 마나가 가득 차도 입욕과 재입욕 가능"), Fixture.PrepareGuests(Stats.MaxHP, Stats.MaxMP, 0)
        && Fixture.Use(ETownService::HotSpring)
        && Fixture.Use(ETownService::HotSpring))) return false;
    if (!TestTrue(TEXT("퀘스트 건너뛰기"), Run.SkipPveQuest() && Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestEqual(TEXT("다음 실제 전투까지 중첩 유지"), Run.GetTargetRunState().HotSpringStacks(Id), 1);
    const FName Node = Run.GetNodes()[Run.GetCompletedNodes().Num()].NodeId;
    if (!Run.BeginEncounter(Node) || !Run.MarkCombatStarted()) return false;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("전투 결과 저장 실패"), Run.CompleteEncounter(ECombatResult::Defeat));
    TestEqual(TEXT("실패한 결과는 중첩 보존"), Run.GetTargetRunState().HotSpringStacks(Id), 1);
    if (!TestTrue(TEXT("패배 결과 재시도"), Run.CompleteEncounter(ECombatResult::Defeat))) return false;
    TestEqual(TEXT("패배하더라도 다음 전투로 이월하지 않음"), Run.GetTargetRunState().HotSpringStacks(Id), 0);
    return true;
}

#endif
