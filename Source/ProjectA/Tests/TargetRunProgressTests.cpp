#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/RunRewardTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunEncounterPoolDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunTownEffects.h"
#include "UObject/UnrealType.h"
#include "Tests/RunCheckpointTestHelpers.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunPvpMatch.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Snapshot/PartySnapshotMatchRules.h"
#include "Game/Rating/PlayerRatingRules.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"
#include "Tests/SnapshotTestHelpers.h"
#include "UI/Gameplay/EncounterResultWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunProgressTest, "ProjectA.Run.Target.SixtyChoicesTwentyCombats", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunProgressTest::RunTest(const FString& Parameters)
{
    const FRunRouteDefinition& Route = RunProgressRules::GetTargetRoute();
    TestEqual(TEXT("Target route has twenty combats"), Route.Nodes.Num(), 20);
    TestEqual(TEXT("Old prototype remains ten combats"), RunProgressRules::GetPrototypeRoute().Nodes.Num(), 10);
    TestEqual(TEXT("Old legacy remains two combats"), RunProgressRules::GetLegacyPrototypeRoute().Nodes.Num(), 2);
    FRunTargetState Target;
    Target.SchemaVersion = 1;
    Target.Groups = GetDefault<UTargetRunDefinitionDataAsset>()->Groups;
    Target.EncounterPool = GetDefault<UTargetRunDefinitionDataAsset>()->EncounterPool;
    Target.EncounterQuery = GetDefault<UTargetRunDefinitionDataAsset>()->EncounterQuery;
    TArray<FName> Completed;
    FRunProgressView Progress{Route.Nodes, Completed, NAME_None, NAME_None, ERunPhase::EncounterChoice, ECombatResult::None};
    FRunEncounterProgress Encounter;
    Encounter.SchemaVersion = 2;
    int32 Pve = 0;
    int32 Snapshot = 0;
    for (int32 CombatIndex = 0; CombatIndex < 20; ++CombatIndex)
    {
        Encounter.AfterCompletedNodeCount = CombatIndex;
        for (int32 VisitIndex = 0; VisitIndex < 3; ++VisitIndex)
        {
            Encounter.VisitIndex = VisitIndex;
            Encounter.SelectedEncounterId = NAME_None;
            Encounter.bCompleted = false;
            Progress.Phase = ERunPhase::EncounterChoice;
            if (!TestTrue(TEXT("Each visit has three eligible candidates"), UTargetRunDefinitionDataAsset::BuildOffers(Target, CombatIndex, VisitIndex, Encounter.Offers) && Encounter.Offers.Num() == 3)) return false;
            if (!TestTrue(TEXT("Initial and later choice boundaries validate"), RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter) && RunProgressRules::ValidatePhase(Progress, true, true))) return false;
            TestFalse(TEXT("Target choices cannot be loaded as a prototype visit"), RunProgressRules::ValidateEncounterProgress(RunProgressRules::GetPrototypeRoute(), Progress, Encounter));
            Encounter.SelectedEncounterId = Encounter.Offers[VisitIndex].EncounterId;
            Progress.Phase = ERunPhase::Shop;
            TestTrue(TEXT("Selected service or shop validates"), RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
            Target.CompletedEncounterChoices.Add(Encounter.SelectedEncounterId);
        }
        Encounter.bCompleted = true;
        Progress.Phase = ERunPhase::Map;
        TestTrue(TEXT("Only the third completed visit opens combat"), RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        FRunEncounterProgress TooEarly = Encounter;
        TooEarly.VisitIndex = 1;
        TestFalse(TEXT("Skipping the third encounter is rejected"), RunProgressRules::ValidateEncounterProgress(Route, Progress, TooEarly));
        Progress.CurrentNode = Route.Nodes[CombatIndex].NodeId;
        Progress.CurrentEncounter = Route.Nodes[CombatIndex].EncounterId;
        Progress.Phase = ERunPhase::Combat;
        Progress.Result = ECombatResult::None;
        TestTrue(TEXT("Next combat identity matches the route"), RunProgressRules::ValidatePhase(Progress, true, true));
        if (Progress.CurrentEncounter == TEXT("TargetPvE")) ++Pve;
        else if (Progress.CurrentEncounter == TEXT("TargetSnapshot")) ++Snapshot;
        Completed.Add(Progress.CurrentNode);
        Progress.Phase = ERunPhase::Result;
        Progress.Result = ECombatResult::Victory;
        TestTrue(TEXT("Combat result retains its preceding three choices"), RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        Progress.CurrentEncounter = NAME_None;
        if (Completed.Num() == 20)
        {
            Progress.Phase = RunProgressRules::GetContinuationPhase(Route, Completed.Num(), Encounter);
            TestTrue(TEXT("Final snapshot ends after exactly sixty choices"), Progress.Phase == ERunPhase::Complete && RunProgressRules::ValidatePhase(Progress, true, true) && RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        }
    }
    TestEqual(TEXT("Exactly sixty selections"), Target.CompletedEncounterChoices.Num(), 60);
    TestEqual(TEXT("Exactly ten PvE combats"), Pve, 10);
    TestEqual(TEXT("Exactly ten local Snapshot combats"), Snapshot, 10);
    FProfessionDefinition AfterPve;
    FProfessionDefinition AfterSnapshot;
    UTargetRunDefinitionDataAsset::ApplyGrowth(Target, 1, AfterPve);
    UTargetRunDefinitionDataAsset::ApplyGrowth(Target, 2, AfterSnapshot);
    TestEqual(TEXT("PvE grants the trial HP growth"), AfterPve.MaxHP, 105.0f);
    TestEqual(TEXT("PvE grants direct speed growth"), AfterPve.Speed, 11.0f);
    TestEqual(TEXT("Snapshot grants no additional HP growth"), AfterSnapshot.MaxHP, AfterPve.MaxHP);
    TestEqual(TEXT("Snapshot grants no additional speed growth"), AfterSnapshot.Speed, AfterPve.Speed);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunSaveValuesTest, "ProjectA.Run.Target.FrozenValuesSerialization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunSaveValuesTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->TargetRun.SchemaVersion = 1;
    Save->TargetRun.Groups = GetDefault<UTargetRunDefinitionDataAsset>()->Groups;
    Save->TargetRun.Groups[0].SpeedGrowth = 1.25f;
    Save->TargetRun.Groups[0].Opponent.Members.AddDefaulted();
    Save->TargetRun.EncounterPool = GetDefault<UTargetRunDefinitionDataAsset>()->EncounterPool;
    Save->TargetRun.EncounterQuery = GetDefault<UTargetRunDefinitionDataAsset>()->EncounterQuery;
    Save->TargetRun.CompletedEncounterChoices = {TEXT("TargetOffer_01"), TEXT("TargetOffer_02"), TEXT("TargetOffer_03")};
    Save->Nodes = RunProgressRules::GetTargetRoute().Nodes;
    Save->EncounterProgress.SchemaVersion = 2;
    Save->EncounterProgress.VisitIndex = 2;
    Save->EncounterProgress.AfterCompletedNodeCount = 0;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Serialize frozen target data"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("Deserialize the same SaveGame class"), Restored.Get())) return false;
    TestTrue(TEXT("All fixed lineups, snapshots, rewards, growth and history survive serialization"), FRunTargetState::StaticStruct()->CompareScriptStruct(&Save->TargetRun, &Restored->TargetRun, 0));
    TestEqual(TEXT("Frozen fractional speed growth survives serialization"), Restored->TargetRun.Groups[0].SpeedGrowth, 1.25f);
    TestEqual(TEXT("Visit index survives serialization"), Restored->EncounterProgress.VisitIndex, 2);
    Save->TargetRun.Groups[0].Opponent.Members[0].Stats.MaxHP += 99.0f;
    TestEqual(TEXT("Restored snapshot owns its frozen value independently"), Restored->TargetRun.Groups[0].Opponent.Members[0].Stats.MaxHP, 100.0f);
    const FRunTargetState Empty;
    TStrongObjectPtr<URunSaveGame> Legacy(NewObject<URunSaveGame>());
    TestTrue(TEXT("Default additional target fields preserve historical saves"), FRunTargetState::StaticStruct()->CompareScriptStruct(&Legacy->TargetRun, &Empty, 0));
    return true;
}

namespace
{
    void AddFrozenTestOpponents(FRunTargetState& State)
    {
        const UOpponentSnapshotCatalogDataAsset* Catalog = CastChecked<UOpponentSnapshotCatalogDataAsset>(State.OpponentCatalog.TryLoad());
        State.SnapshotSkills.Add(TEXT("DefaultAttack"), FSoftObjectPath(Catalog->Skills.FindRef(TEXT("DefaultAttack"))));
        for (int32 Index = 0; Index < State.Groups.Num(); ++Index)
        {
            FPartySnapshot& Opponent = State.Groups[Index].Opponent;
            Opponent.ContentVersion = Catalog->ContentVersion;
            Opponent.SnapshotId = FName(*FString::Printf(TEXT("TargetLocalOpponent_%02d"), Index + 1));
            FPartySnapshotMember& Member = Opponent.Members.AddDefaulted_GetRef();
            Member.MemberId = TEXT("Opponent_01");
            Member.CharacterName = TEXT("기존 상대");
            Member.ClassId = TEXT("Warrior");
            Member.SkillIds.Add(TEXT("DefaultAttack"));
        }
    }

    bool SameTargetRewards(const FRunGoldRewardState& Left, const FRunGoldRewardState& Right)
    {
        if (Left.SchemaVersion != Right.SchemaVersion || Left.NodeId != Right.NodeId || Left.GoldChoices != Right.GoldChoices || Left.BonusGold != Right.BonusGold || Left.ItemChoices.Num() != Right.ItemChoices.Num() || Left.Claims.Num() != Right.Claims.Num()) return false;
        for (int32 Index = 0; Index < Left.ItemChoices.Num(); ++Index)
        {
            if (!RunItemShopCatalog::IsSameDefinition(Left.ItemChoices[Index], Right.ItemChoices[Index])) return false;
        }
        for (int32 Index = 0; Index < Left.Claims.Num(); ++Index)
        {
            if (Left.Claims[Index].CharacterId != Right.Claims[Index].CharacterId || Left.Claims[Index].ChoiceIndex != Right.Claims[Index].ChoiceIndex || Left.Claims[Index].bItemSold != Right.Claims[Index].bItemSold) return false;
        }
        return true;
    }

    bool SameTargetTransactionParty(const TArray<FRunPartyMember>& Left, const TArray<FRunPartyMember>& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FRunPartyMember::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    }

    bool SameTargetTransactionState(const URunSaveGame& Saved, const URunStateSubsystem& Run)
    {
        return Saved.Phase == Run.GetPhase() && Saved.Result == Run.GetLastResult() && Saved.CurrentNode == Run.GetCurrentNodeId() && Saved.CurrentEncounter == Run.GetCurrentEncounterId() && Saved.CompletedNodes == Run.GetCompletedNodes() && Saved.WeaponSkillAcquisitionVersion == (Run.UsesWeaponSkills() ? 1 : 0) && FRunWeaponSkillRulesState::StaticStruct()->CompareScriptStruct(&Saved.WeaponSkillRules, &Run.GetWeaponSkillRules(), 0) && SameTargetTransactionParty(Saved.Party, Run.GetPartyMembers()) && FRunIdentityData::StaticStruct()->CompareScriptStruct(&Saved.Identity, &Run.GetRunIdentity(), 0) && FRunTargetState::StaticStruct()->CompareScriptStruct(&Saved.TargetRun, &Run.GetTargetRunState(), 0) && FRunEncounterProgress::StaticStruct()->CompareScriptStruct(&Saved.EncounterProgress, &Run.GetEncounterProgress(), 0) && SameTargetRewards(Saved.GoldRewardState, Run.GetGoldRewardState()) && FRunSkillShopState::StaticStruct()->CompareScriptStruct(&Saved.SkillShopState, &Run.GetSkillShopState(), 0) && FRunItemShopState::StaticStruct()->CompareScriptStruct(&Saved.ItemShopState, &Run.GetItemShopState(), 0);
    }

    bool SameTargetOpponentMembers(const TArray<FPartySnapshotMember>& Left, const TArray<FPartySnapshotMember>& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FPartySnapshotMember::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    }

    struct FTargetRunTransactionFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        FString Slot = TEXT("TargetTxn_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FText Error;
        int32 ReloadedBoundaries = 0;

        FTargetRunTransactionFixture()
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            Run->EnableCheckpointSaving(Slot);
        }

        ~FTargetRunTransactionFixture()
        {
            Run->OnRunStateChanged.Clear();
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
        }

        bool InitializeEveryProfession(int32 Count = 4)
        {
            if (!Run->PartyDefinition) return false;
            TArray<FRunPartyMember> Party;
            const FName Classes[] = {TEXT("Warrior"), TEXT("Archer"), TEXT("Mage"), TEXT("Rogue")};
            if (!FMath::IsWithinInclusive(Count, 1, 4)) return false;
            for (int32 Index = 0; Index < Count; ++Index)
            {
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.ClassId = Classes[Index];
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("Weapon transaction %d"), Index));
                Member.bCreated = true;
                Member.bPlayerControlled = Index == 0;
            }
            return Run->InitializeTargetRun(Party, Error);
        }

        TArray<uint8> ReadBytes() const
        {
            TArray<uint8> Bytes;
            UGameplayStatics::LoadDataFromSlot(Bytes, Slot, 0);
            return Bytes;
        }

        bool BeginNextSyntheticCombat()
        {
            while (Run->GetPhase() == ERunPhase::EncounterChoice)
            {
                // A town visit departs straight from its overview.
                // 마을 방문은 전경에서 바로 출발합니다.
                if (!Run->GetEncounterProgress().IsTownVisit() || Run->GetEncounterProgress().Offers.Num() != RunTownLayout::SlotCount || !Run->LeaveRunEncounter()) return false;
            }
            const FGameplayTag Difficulty = Run->GetTargetRunState().PveDifficulty.SchemaVersion == 1 && Run->GetCompletedNodes().Num() % 2 == 0 ? RunPveDifficulty::GetMediumTag() : FGameplayTag();
            return Run->GetPhase() == ERunPhase::Map && Run->GetNodes().IsValidIndex(Run->GetCompletedNodes().Num()) && Run->BeginEncounter(Run->GetNodes()[Run->GetCompletedNodes().Num()].NodeId, Difficulty) && Run->MarkCombatStarted();
        }

        // Publish one synthetic combat result through the public commands; a negative HP keeps each winner's current HP.
        // 공개 명령으로 합성 전투 결과 하나를 확정하며 음수 HP는 승리한 파티원의 현재 HP를 유지합니다.
        bool Fight(bool bWin, float WinnerHP = -1.f)
        {
            if (!BeginNextSyntheticCombat()) return false;
            TMap<int32, float> FinalHP;
            TMap<int32, TArray<FRunConsumableStack>> FinalStock;
            for (const FRunPartyMember& Member : Run->GetPartyMembers())
            {
                const float WonHP = WinnerHP < 0.f ? Member.CurrentHP : WinnerHP;
                FinalHP.Add(Member.SlotIndex, bWin ? WonHP : 0.f);
                FinalStock.Add(Member.SlotIndex, Member.Consumables);
            }
            return Run->CompleteEncounter(bWin ? ECombatResult::Victory : ECombatResult::Defeat, FinalHP, FinalStock);
        }

        // A won PvE waits for its reward before the Run can continue.
        // 이긴 PvE는 보상을 받아야 Run을 이어 갈 수 있습니다.
        bool Advance()
        {
            const FRunGoldRewardState Reward = Run->GetGoldRewardState();
            const FRunPartyMember Buyer = Run->GetPartyMembers()[0];
            if (Reward.SchemaVersion != 0 && !Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, Reward.NodeId, 0, Error)) return false;
            return RunRewardTests::ContinueWithFirstTown(*Run);
        }

        FGameplayViewState View() const { return FGameplayViewState::FromRun(Run.Get(), FText::GetEmpty()); }

        bool FreezeInitialBasicShop()
        {
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Saved || Saved->ItemShopState.Revision != 0 || !Saved->TargetRun.CompletedEncounterChoices.IsEmpty()) return false;
            // Every town keeps its weapon shop in the first slot, so the saved visit is already deterministic.
            // 모든 마을은 첫 슬롯에 무기상점을 두므로 저장된 방문이 이미 결정적입니다.
            return Saved->TargetRun.IsTownRun() && Saved->EncounterProgress.Offers.ContainsByPredicate([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag(); });
        }

        bool ReloadBoundary(FAutomationTestBase& Test)
        {
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test.TestTrue(TEXT("The durable target boundary equals the published transaction"), Saved.IsValid() && SameTargetTransactionState(*Saved.Get(), *Run.Get()))) return false;
            const TArray<uint8> Before = ReadBytes();
            TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Instance.Get()));
            Restored->PartyDefinition = Run->PartyDefinition;
            Restored->EnableCheckpointSaving(Slot);
            if (!Test.TestTrue(TEXT("A fresh subsystem validates and reloads the real target file: ") + Error.ToString(), Restored->LoadStandaloneCheckpoint(Error))) return false;
            if (!Test.TestTrue(TEXT("Reload preserves every published target, ownership, party, shop and reward value without rewriting the file"), SameTargetTransactionState(*Saved.Get(), *Restored.Get()) && Before == ReadBytes())) return false;
            Run.Reset(Restored.Get());
            ++ReloadedBoundaries;
            return true;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetShopViewTest, "ProjectA.Run.Target.ShopView", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetShopViewTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("직업별 파티원과 상점 목록을 준비한다"), Fixture.InitializeEveryProfession())) return false;
    const auto CheckView = [this, &Fixture]()
    {
        const FGameplayViewState View = Fixture.View();
        FRunItemShopState Items = Fixture.Run->GetItemShopState();
        FRunSkillShopState Skills = Fixture.Run->GetSkillShopState();
        TestFalse(TEXT("게임 진행에는 상품 후보가 있다"), Items.Catalog.IsEmpty());
        Items.Catalog.Empty();
        Items.DropRules.Empty();
        Items.DropRates.Empty();
        Skills.Catalog.Empty();
        Skills.Query = FGameplayTagQuery();
        TestTrue(TEXT("후보를 제외한 상품과 상점 조건이 일치한다"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&Items, &View.ItemShopState, 0));
        TestTrue(TEXT("후보와 선별 조건을 제외한 스킬 상점 정보가 일치한다"), FRunSkillShopState::StaticStruct()->CompareScriptStruct(&Skills, &View.SkillShopState, 0));
        TestEqual(TEXT("표시용 상품 목록에 후보 배열 공간을 할당하지 않는다"), View.ItemShopState.Catalog.Max(), 0);
        TestEqual(TEXT("표시용 스킬 목록에 후보 배열 공간을 할당하지 않는다"), View.SkillShopState.Catalog.Max(), 0);
        const double Started = FPlatformTime::Seconds();
        constexpr int32 Samples = 30;
        for (int32 Index = 0; Index < Samples; ++Index) Fixture.View();
        const double AverageUs = (FPlatformTime::Seconds() - Started) * 1000000.0 / Samples;
        AddInfo(FString::Printf(TEXT("[ShopView] Phase=%d AverageUs=%.2f CatalogBytes=%llu"), static_cast<int32>(View.Phase), AverageUs,
            static_cast<uint64>(View.ItemShopState.Catalog.GetAllocatedSize() + View.SkillShopState.Catalog.GetAllocatedSize())));
    };
    CheckView();
    const FRunEncounterOffer* Shop = Fixture.Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsItemShop(); });
    if (!TestTrue(TEXT("실제 상점에 입장한다"), Shop && Fixture.Run->SelectRunEncounter(Shop->EncounterId))) return false;
    CheckView();
    if (!TestTrue(TEXT("일반 장비 상점은 진열을 갱신할 수 있다"), Fixture.View().bCanRerollItemShop)) return false;
    TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestNotNull(TEXT("방문 중인 상점 저장을 읽는다"), Saved.Get())) return false;
    const int32 OriginalRevision = Saved->ItemShopState.Revision;
    const auto ReloadStock = [&Fixture, &Saved](int32 Revision)
    {
        Saved->ItemShopState.Revision = Revision;
        return FRunCheckpointStorage::Save(Saved.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error);
    };
    if (!TestTrue(TEXT("갱신 한도에 도달한 상점을 불러온다"), ReloadStock(MAX_int32))) return false;
    TestFalse(TEXT("이전 상점의 갱신 가능 표시가 남지 않는다"), Fixture.View().bCanRerollItemShop);
    if (!TestTrue(TEXT("원래 상점으로 돌아간다"), ReloadStock(OriginalRevision))) return false;
    TestTrue(TEXT("복구한 진열을 다시 갱신할 수 있다"), Fixture.View().bCanRerollItemShop);
    if (!TestTrue(TEXT("상점에서 나간다"), Fixture.Run->LeaveRunEncounter())) return false;
    return TestFalse(TEXT("마을에서는 갱신할 수 없다"), Fixture.View().bCanRerollItemShop);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunDurableSyntheticResultsTest, "ProjectA.Run.Target.SyntheticResultsAllEightyStagesDurableTransactions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunDurableSyntheticResultsTest::RunTest(const FString& Parameters)
{
    // Supply synthetic victory/HP inputs only to verify durable progression; no actor combat, Ready replay or normal-difficulty completion is claimed.
    // 영속 진행 검증에만 합성 승리/HP를 입력하며 액터 전투·Ready 재실행·정상 난이도 완주를 검증한 것으로 취급하지 않습니다.
    FTargetRunTransactionFixture Fixture;
    if (!TestNotNull(TEXT("The real project party catalog is available"), Fixture.Run->PartyDefinition.Get())) return false;
    TArray<FRunPartyMember> Party;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FRunPartyMember& Member = Party.AddDefaulted_GetRef();
        Member.SlotIndex = Index;
        Member.ClassId = TEXT("Warrior");
        Member.CharacterName = FText::FromString(FString::Printf(TEXT("Synthetic transaction %d"), Index));
        Member.bCreated = true;
        Member.bPlayerControlled = Index == 0;
    }
    if (!TestTrue(TEXT("Public initialization commits a fresh target Run and its real consumable asset"), Fixture.Run->InitializeTargetRun(Party, Fixture.Error) && Fixture.ReloadBoundary(*this))) return false;
    const FRunIdentityData OriginalIdentity = Fixture.Run->GetRunIdentity();
    TestTrue(TEXT("Fresh target Runs freeze their town catalog."), Fixture.Run->GetTargetRunState().IsTownRun());
    const FRunTargetState FrozenTarget = Fixture.Run->GetTargetRunState();
    const FRunWeaponSkillRulesState FrozenWeaponRules = Fixture.Run->GetWeaponSkillRules();
    TestTrue(TEXT("New target Runs freeze weapon acquisition and exclude every skill-shop candidate"), Fixture.Run->UsesWeaponSkills() && Fixture.Run->GetSkillShopState().SchemaVersion == 0 && !FrozenTarget.EncounterPool.ContainsByPredicate([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag().MatchesTag(FRunEncounterOffer::GetSkillShopTag()); }));
    const FGuid BuyerId = Fixture.Run->GetPartyMembers()[0].CharacterId;
    const FRunAccountId BuyerAccount = Fixture.Run->GetPartyMembers()[0].OwnerAccountId;
    int32 ExpectedGold = Fixture.Run->GetPartyMembers()[0].Gold;
    int32 PveResults = 0;
    int32 SnapshotResults = 0;
    for (int32 CombatIndex = 0; CombatIndex < 20; ++CombatIndex)
    {
        const FName Node = Fixture.Run->GetNodes()[CombatIndex].NodeId;
        // Each combat boundary is one town visit: enter a building, return to the overview, then depart.
        // 전투 경계마다 마을 한 곳을 방문하며 건물에 들어갔다가 전경으로 돌아온 뒤 출발합니다.
        const FRunEncounterProgress& Town = Fixture.Run->GetEncounterProgress();
        TestFalse(TEXT("No town reintroduces the retired skill shop"), Town.Offers.ContainsByPredicate([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag().MatchesTag(FRunEncounterOffer::GetSkillShopTag()); }));
        if (!TestTrue(TEXT("Every combat requires its next persisted five-building town"), Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && Town.IsTownVisit() && Town.Offers.Num() == RunTownLayout::SlotCount && !Town.TownId.IsNone() && Fixture.Run->GetTargetRunState().CompletedEncounterChoices.Num() == CombatIndex && !Fixture.Run->CanStartNode(Node))) return false;
        const FName TownId = Town.TownId;
        // The special encounter has its own command, so step past it to an ordinary shop or inn.
        // 특수 인카운터는 전용 요청으로 이용하므로 다음 상점이나 여관을 고릅니다.
        int32 Door = CombatIndex % RunTownLayout::SlotCount;
        if (RunTownEncounters::IsClosedSlot(Town.Offers[Door])) Door = (Door + 1) % RunTownLayout::SlotCount;
        const FName Building = Town.Offers[Door].EncounterId;
        if (!TestTrue(TEXT("Entering a town building is durable: ") + TownId.ToString(), Fixture.Run->SelectRunEncounter(Building) && Fixture.Run->GetPhase() == ERunPhase::Shop && Fixture.ReloadBoundary(*this))) return false;
        if (!TestTrue(TEXT("Leaving a building returns to the same town overview without completing the visit"), Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && Fixture.Run->GetTargetRunState().CompletedEncounterChoices.Num() == CombatIndex && Fixture.ReloadBoundary(*this))) return false;
        if (!TestTrue(TEXT("Departing from the overview is durable"), Fixture.Run->LeaveRunEncounter() && Fixture.ReloadBoundary(*this))) return false;
        if (!TestTrue(TEXT("Exactly the visited town is appended per departure"), Fixture.Run->GetTargetRunState().CompletedEncounterChoices.Num() == CombatIndex + 1 && Fixture.Run->GetTargetRunState().CompletedEncounterChoices.Last() == TownId)) return false;
        if (!TestTrue(TEXT("Departure opens only the expected node"), Fixture.Run->GetPhase() == ERunPhase::Map && Fixture.Run->CanStartNode(Node))) return false;
        FProfessionDefinition BeforeGrowth;
        if (!Fixture.Run->ResolveMemberProfession(Fixture.Run->GetPartyMembers()[0], BeforeGrowth, Fixture.Error)) return false;
        TMap<int32, float> FinalHP;
        TMap<int32, TArray<FRunConsumableStack>> FinalStock;
        for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers())
        {
            FinalHP.Add(Member.SlotIndex, Member.CurrentHP - 1.f);
            FinalStock.Add(Member.SlotIndex, Member.Consumables);
        }
        const FGameplayTag Difficulty = Fixture.Run->GetTargetRunState().PveDifficulty.SchemaVersion == 1 && CombatIndex % 2 == 0 ? RunPveDifficulty::GetMediumTag() : FGameplayTag();
        if (!TestTrue(TEXT("The public API explicitly selects medium PvE before synthetic combat without creating actor or Ready evidence"), Fixture.Run->BeginEncounter(Node, Difficulty) && Fixture.Run->MarkCombatStarted())) return false;
        if (FrozenTarget.PveDifficulty.SchemaVersion == 1)
        {
            const TArray<FGameplayTag>& Selected = Fixture.Run->GetTargetRunState().PveDifficulty.SelectedTags;
            TestTrue(TEXT("Each PvE appends one explicit medium choice while Snapshot adds no choice"), Selected.Num() == CombatIndex / 2 + 1 && Selected.Last() == RunPveDifficulty::GetMediumTag());
        }
        if (CombatIndex == 19)
        {
            const TArray<uint8> BeforeWrite = Fixture.ReadBytes();
            const TArray<FRunPartyMember> BeforeParty = Fixture.Run->GetPartyMembers();
            int32 Publications = 0;
            Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
            FRunCheckpointStorage::FailNextWriteForTesting();
            TestFalse(TEXT("The final synthetic Snapshot result rejects an injected durable-write failure"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, FinalStock));
            TestTrue(TEXT("A failed final write retains the previous bytes, combat, nineteen wins, twenty town visits, party and publication count"), BeforeWrite == Fixture.ReadBytes() && Fixture.Run->GetPhase() == ERunPhase::Combat && Fixture.Run->GetCompletedNodes().Num() == 19 && Fixture.Run->GetTargetRunState().CompletedEncounterChoices.Num() == 20 && SameTargetTransactionParty(BeforeParty, Fixture.Run->GetPartyMembers()) && Publications == 0);
            const bool bRetried = Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, FinalStock);
            Fixture.Run->OnRunStateChanged.Clear();
            if (!TestTrue(TEXT("An identical result retry commits once after the failed write"), bRetried && Publications == 1)) return false;
        }
        else if (!TestTrue(TEXT("The explicit synthetic victory passes the production result/save validators"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, FinalStock))) return false;
        if (!Fixture.ReloadBoundary(*this)) return false;
        TestEqual(TEXT("Each result persists exactly one new combat completion"), Fixture.Run->GetCompletedNodes().Num(), CombatIndex + 1);
        FProfessionDefinition AfterGrowth;
        if (!Fixture.Run->ResolveMemberProfession(Fixture.Run->GetPartyMembers()[0], AfterGrowth, Fixture.Error)) return false;
        const bool bPve = CombatIndex % 2 == 0;
        const FTargetRunGroup& Group = FrozenTarget.Groups[CombatIndex / 2];
        TestEqual(TEXT("A result keeps the survivor's final HP until the next town"), Fixture.Run->GetPartyMembers()[0].CurrentHP, FinalHP[0]);
        TestEqual(TEXT("Only PvE results add the frozen maximum-HP growth"), AfterGrowth.MaxHP, BeforeGrowth.MaxHP + (bPve ? Group.MaxHPGrowth : 0.f));
        TestEqual(TEXT("Only PvE results add the frozen speed growth"), AfterGrowth.Speed, BeforeGrowth.Speed + (bPve ? Group.SpeedGrowth : 0.f));
        if (bPve)
        {
            ++PveResults;
            const FRunGoldRewardState Rewards = Fixture.Run->GetGoldRewardState();
            const FRunPartyMember BeforeClaim = Fixture.Run->GetPartyMembers()[0];
            if (!TestTrue(TEXT("PvE는 전리품과 고정 범위의 골드를 받아야 계속할 수 있다"), Rewards.IsLoot() && Rewards.GoldChoices.IsEmpty() && Rewards.HasValidChoiceCount() && Rewards.BonusGold >= FMath::Min3(Group.GoldChoices[0], Group.GoldChoices[1], Group.GoldChoices[2]) && Rewards.BonusGold <= FMath::Max3(Group.GoldChoices[0], Group.GoldChoices[1], Group.GoldChoices[2]) && !Fixture.Run->CanContinueAfterRewards() && !Fixture.Run->ContinueRun())) return false;
            const int32 Choice = 0;
            if (!TestTrue(TEXT("The original human claims the public PvE reward"), Fixture.Run->SelectGoldReward(BuyerAccount, BuyerId, Node, Choice, Fixture.Error) && Fixture.ReloadBoundary(*this))) return false;
            const FRunPartyMember& AfterClaim = Fixture.Run->GetPartyMembers()[0];
            TestTrue(TEXT("전리품을 모두 가방에 넣고 장착한 스킬과 슬롯은 유지한다"), AfterClaim.Items.Num() == BeforeClaim.Items.Num() + Rewards.ItemChoices.Num() && RunItemShopCatalog::IsSameDefinition(AfterClaim.Items.Last(), Rewards.ItemChoices.Last()) && AfterClaim.Skills == BeforeClaim.Skills && AfterClaim.InnateSkills == BeforeClaim.InnateSkills && FRunEquipmentState::StaticStruct()->CompareScriptStruct(&BeforeClaim.Equipment, &AfterClaim.Equipment, 0));
            ExpectedGold += Rewards.BonusGold;
            TestFalse(TEXT("An accepted reward cannot be claimed twice after reloading"), Fixture.Run->SelectGoldReward(BuyerAccount, BuyerId, Node, Choice, Fixture.Error));
        }
        else
        {
            ++SnapshotResults;
            const FRunGoldRewardState Empty;
            TestTrue(TEXT("Snapshot results have no reward state or recipients and may Continue immediately"), FRunGoldRewardState::StaticStruct()->CompareScriptStruct(&Empty, &Fixture.Run->GetGoldRewardState(), 0) && Fixture.Run->GetGoldRewardRecipientIds().IsEmpty() && Fixture.Run->CanContinueAfterRewards());
            TestFalse(TEXT("Snapshot results reject a fabricated gold reward request"), Fixture.Run->SelectGoldReward(BuyerAccount, BuyerId, Node, 0, Fixture.Error));
        }
        TestEqual(TEXT("다음 마을로 이동하기 전에는 선택한 퀘스트 보상만 지급한다"), Fixture.Run->GetPartyMembers()[0].Gold, ExpectedGold);
        if (!TestTrue(TEXT("Public Continue commits the next target boundary"), Fixture.Run->CanContinueAfterRewards() && RunRewardTests::ContinueWithFirstTown(*Fixture.Run))) return false;
        if (CombatIndex < 19) TestEqual(TEXT("Every town arrival restores full HP"), Fixture.Run->GetPartyMembers()[0].CurrentHP, AfterGrowth.MaxHP);
        if (!bPve && CombatIndex < 19) ExpectedGold += FMath::Min(ExpectedGold / 10, 5);
        TestEqual(TEXT("PvP 후 다음 마을에서만 이자를 지급하고 최종 종료 시 지급하지 않는다"), Fixture.Run->GetPartyMembers()[0].Gold, ExpectedGold);
        TestTrue(TEXT("Every Continue retains the frozen generation rules"), FRunWeaponSkillRulesState::StaticStruct()->CompareScriptStruct(&FrozenWeaponRules, &Fixture.Run->GetWeaponSkillRules(), 0));
        if (CombatIndex < 19 && !Fixture.ReloadBoundary(*this)) return false;
    }
    TestEqual(TEXT("The durable route includes ten synthetic PvE results"), PveResults, 10);
    TestEqual(TEXT("The durable route includes ten synthetic local Snapshot results"), SnapshotResults, 10);
    TestEqual(TEXT("Every resumable stable boundary was reloaded in a fresh subsystem"), Fixture.ReloadedBoundaries, 110);
    TestTrue(TEXT("Completion requires all twenty town visits and twenty results with original identity intact"), Fixture.Run->GetPhase() == ERunPhase::Complete && Fixture.Run->GetCompletedNodes().Num() == 20 && Fixture.Run->GetTargetRunState().CompletedEncounterChoices.Num() == 20 && FRunIdentityData::StaticStruct()->CompareScriptStruct(&OriginalIdentity, &Fixture.Run->GetRunIdentity(), 0));
    TStrongObjectPtr<URunSaveGame> Completed(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    TestTrue(TEXT("The terminal SaveGame deserializes to the complete published state"), Completed.IsValid() && SameTargetTransactionState(*Completed.Get(), *Fixture.Run.Get()));
    const TArray<uint8> CompletedBytes = Fixture.ReadBytes();
    TestFalse(TEXT("The finished Run cannot execute another Continue"), Fixture.Run->ContinueRun());
    TestFalse(TEXT("Menu Continue rejects the completed Run"), Fixture.Run->CanContinueStandaloneSavedRun(Fixture.Error));
    TestFalse(TEXT("Direct standalone loading also rejects completed progress"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
    TestTrue(TEXT("Rejected completion requests preserve the terminal bytes and in-memory completion"), CompletedBytes == Fixture.ReadBytes() && Fixture.Run->GetPhase() == ERunPhase::Complete);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunLevelRestTest, "ProjectA.Run.Target.LevelDesign.TownRecoveryAndAtomicRetry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunLevelRestTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("A default four-person target freezes a new level policy before its first PvE"), Fixture.InitializeEveryProfession() && Fixture.Run->GetTargetRunState().LevelDesign.SchemaVersion == 1 && Fixture.BeginNextSyntheticCombat())) return false;
    const FRunTargetState FrozenTarget = Fixture.Run->GetTargetRunState();
    const TArray<FRunPartyMember> BeforeParty = Fixture.Run->GetPartyMembers();
    const TArray<uint8> BeforeBytes = Fixture.ReadBytes();
    TMap<int32, float> FinalHP;
    TMap<int32, TArray<FRunConsumableStack>> FinalStock;
    for (const FRunPartyMember& Member : BeforeParty)
    {
        FProfessionDefinition Profession;
        if (!Fixture.Run->ResolveMemberProfession(Member, Profession, Fixture.Error)) return false;
        const float HP = Member.SlotIndex == 1 ? 0.f : Member.SlotIndex == 2 ? Profession.MaxHP - 1.f : 40.f;
        FinalHP.Add(Member.SlotIndex, HP);
        FinalStock.Add(Member.SlotIndex, Member.Consumables);
    }
    FProfessionDefinition BeforeGrowth;
    if (!Fixture.Run->ResolveMemberProfession(BeforeParty[0], BeforeGrowth, Fixture.Error)) return false;
    TMap<int32, float> InvalidHP = FinalHP;
    InvalidHP[0] = BeforeGrowth.MaxHP + 1.f;
    TestFalse(TEXT("Final HP above the pre-victory maximum is rejected"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, InvalidHP, FinalStock));
    TestTrue(TEXT("Invalid final HP preserves the party save bytes and combat boundary"), SameTargetTransactionParty(BeforeParty, Fixture.Run->GetPartyMembers()) && BeforeBytes == Fixture.ReadBytes() && Fixture.Run->GetPhase() == ERunPhase::Combat);
    int32 Publications = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Result and reward publication reject an injected write failure together"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, FinalStock));
    TestTrue(TEXT("A failed result leaves every human and AI HP value, previous bytes and publication count unchanged"), SameTargetTransactionParty(BeforeParty, Fixture.Run->GetPartyMembers()) && BeforeBytes == Fixture.ReadBytes() && Fixture.Run->GetCompletedNodes().IsEmpty() && Publications == 0);
    const bool bRetried = Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, FinalStock);
    Fixture.Run->OnRunStateChanged.Clear();
    if (!TestTrue(TEXT("The same final-HP input retries as one durable result"), bRetried && Publications == 1)) return false;
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers())
    {
        TestEqual(TEXT("The result keeps every final HP including the fallen"), Member.CurrentHP, FinalHP[Member.SlotIndex]);
    }
    TestTrue(TEXT("The result does not alter the frozen original party size or future lineups"), FrozenTarget.LevelDesign.PartySize == 4 && FRunLevelDesignState::StaticStruct()->CompareScriptStruct(&FrozenTarget.LevelDesign, &Fixture.Run->GetTargetRunState().LevelDesign, 0));
    if (!Fixture.ReloadBoundary(*this)) return false;
    const TArray<FRunPartyMember> AfterResult = Fixture.Run->GetPartyMembers();
    TestEqual(TEXT("A town Run's PvE result view advertises no rest"), FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).VictoryRestHP, 0.f);
    TestFalse(TEXT("An already accepted combat result cannot repeat"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, FinalStock));
    TestTrue(TEXT("Duplicate result rejection preserves the entire party"), SameTargetTransactionParty(AfterResult, Fixture.Run->GetPartyMembers()));
    const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
    const FRunGoldRewardState Reward = Fixture.Run->GetGoldRewardState();
    if (!TestTrue(TEXT("The normal reward and Continue flow reaches the following Snapshot"), Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, Reward.NodeId, 0, Fixture.Error) && Fixture.Run->ContinueRun())) return false;
    // Companions may change equipment and its maximum HP on departure, so compare while the party is still in town.
    // 동료가 출발하면서 장비를 바꾸면 최대 HP도 달라지므로 마을에 있을 때 비교합니다.
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers())
    {
        FProfessionDefinition Grown;
        if (!Fixture.Run->ResolveMemberProfession(Member, Grown, Fixture.Error)) return false;
        TestEqual(TEXT("The return to town restored every member, including the fallen and AI, to the grown maximum"), Member.CurrentHP, Grown.MaxHP);
        FinalHP[Member.SlotIndex] = 20.f;
    }
    if (!TestTrue(TEXT("The party departs for the Snapshot"), Fixture.BeginNextSyntheticCombat())) return false;
    if (!TestTrue(TEXT("The subsequent synthetic Snapshot victory is accepted"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, FinalStock) && Fixture.ReloadBoundary(*this))) return false;
    TestEqual(TEXT("The public Snapshot result view does not advertise rest"), FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).VictoryRestHP, 0.f);
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers()) TestEqual(TEXT("A Snapshot result keeps the final HP of human and AI survivors"), Member.CurrentHP, FinalHP[Member.SlotIndex]);
    if (!TestTrue(TEXT("The Run continues to the next town"), RunRewardTests::ContinueWithFirstTown(*Fixture.Run))) return false;
    // Lives granted during the Run add to the three base lives, so one bonus life survives a third wipe below.
    // Run 중 얻은 목숨은 기본 목숨 세 개에 더해지므로 추가 목숨 하나로 아래의 세 번째 전멸까지 견딥니다.
    TStrongObjectPtr<URunSaveGame> Granted(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("A Run without wipes holds its three base lives and no bonus"), Granted.IsValid() && Granted->TargetRun.BonusLives == 0 && Fixture.Run->GetTargetRunState().GetMaxLives() == 3 && Fixture.Run->GetTargetRunState().GetLivesRemaining() == 3)) return false;
    Granted->TargetRun.BonusLives = FRunTargetState::MaxBonusLives + 1;
    TestFalse(TEXT("A bonus above the save bound is rejected"), FRunCheckpointStorage::Save(Granted.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
    Granted->TargetRun.BonusLives = 0;
    Granted->TargetRun.LostCombats = {Granted->CompletedNodes.Num()};
    TestFalse(TEXT("A lost combat that is not a completed node is rejected"), FRunCheckpointStorage::Save(Granted.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
    Granted->TargetRun.LostCombats.Reset();
    Granted->TargetRun.BonusLives = 1;
    if (!TestTrue(TEXT("Bonus lives save and reload with the Run"), FRunCheckpointStorage::Save(Granted.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    const FGameplayViewState LivesView = FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty());
    TestTrue(TEXT("The view reports base and bonus lives together"), Fixture.Run->GetTargetRunState().GetLivesRemaining() == 4 && LivesView.MaxLives == 4 && LivesView.LivesRemaining == 4);
    if (!TestTrue(TEXT("The next PvE remains accessible with the original frozen party-size policy"), Fixture.BeginNextSyntheticCombat())) return false;
    for (TPair<int32, float>& Entry : FinalHP) Entry.Value = 0.f;
    TMap<int32, float> MaxHPBeforeWipe;
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers())
    {
        FProfessionDefinition Before;
        if (!Fixture.Run->ResolveMemberProfession(Member, Before, Fixture.Error)) return false;
        MaxHPBeforeWipe.Add(Member.SlotIndex, Before.MaxHP);
    }
    // Three wipes are revived while a life remains; the fourth takes the last life and ends the Run.
    // 목숨이 남는 세 번의 전멸은 부활하고 네 번째 전멸은 마지막 목숨을 잃어 Run이 끝납니다.
    if (!TestTrue(TEXT("A PvE wipe with lives left spends one life and passes the combat"), Fixture.Run->CompleteEncounter(ECombatResult::Defeat, FinalHP, FinalStock) && Fixture.Run->GetPhase() == ERunPhase::Result && Fixture.Run->GetCompletedNodes().Num() == 3 && Fixture.Run->GetTargetRunState().GetLivesRemaining() == 3)) return false;
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers())
    {
        FProfessionDefinition After;
        if (!Fixture.Run->ResolveMemberProfession(Member, After, Fixture.Error)) return false;
        TestEqual(TEXT("A lost PvE grants no growth"), After.MaxHP, MaxHPBeforeWipe[Member.SlotIndex]);
        TestEqual(TEXT("Revival restores everyone to full HP"), Member.CurrentHP, After.MaxHP);
    }
    const FGameplayViewState RevivedView = FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty());
    TestTrue(TEXT("The revive shows no reward or rest and reports the remaining lives"), Fixture.Run->GetGoldRewardState().SchemaVersion == 0 && RevivedView.bRevived && RevivedView.LivesRemaining == 3 && RevivedView.VictoryRestHP == 0.f);
    if (!Fixture.ReloadBoundary(*this)) return false;
    // A lost PvP passes like a lost PvE: no win is counted and the party moves on to the next town and tier.
    // 진 PvP도 진 PvE처럼 넘기며 승수 없이 다음 마을·다음 구간으로 갑니다.
    if (!TestTrue(TEXT("The Run continues to the PvP after the PvE revive"), Fixture.Run->ContinueRun() && Fixture.BeginNextSyntheticCombat())) return false;
    if (!TestTrue(TEXT("A PvP wipe with lives left passes the combat"), Fixture.Run->CompleteEncounter(ECombatResult::Defeat, FinalHP, FinalStock) && Fixture.Run->GetPhase() == ERunPhase::Result && Fixture.Run->GetCompletedNodes().Num() == 4)) return false;
    const FGameplayViewState LostPvpView = FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty());
    TestTrue(TEXT("The lost PvP revives without a win or reward"), LostPvpView.bRevived && LostPvpView.PvpWins == 1 && LostPvpView.LivesRemaining == 2 && Fixture.Run->GetGoldRewardState().SchemaVersion == 0);
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers()) TestTrue(TEXT("The PvP revive restores HP"), Member.CurrentHP > 0.f);
    if (!TestTrue(TEXT("The passed PvP reloads and continues"), Fixture.ReloadBoundary(*this) && Fixture.Run->ContinueRun())) return false;
    if (!TestTrue(TEXT("목숨이 남은 PvP 패배도 다음 목적지를 선택한다"), Fixture.Run->GetTargetRunState().IsChoosingTown())) return false;
    const TArray<FGameplayTag> Offered = Fixture.Run->GetTargetRunState().Destinations.Last().Candidates;
    if (!TestTrue(TEXT("저장한 후보를 재추첨하지 않는다"), Offered.Num() >= 3
        && Fixture.ReloadBoundary(*this)
        && Fixture.Run->GetTargetRunState().Destinations.Last().Candidates == Offered)) return false;
    const FName Node = Fixture.Run->GetCurrentNodeId();
    const FRunAccountId Voter = Fixture.Run->GetRunIdentity().HostAccountId;
    TestFalse(TEXT("재요청으로 후보를 바꾸지 않는다"), Fixture.Run->ContinueRun());
    TestFalse(TEXT("이전 전투의 투표를 거절한다"), Fixture.Run->VoteTown(Voter, NAME_None, Offered[1]));
    TestFalse(TEXT("후보 밖의 마을을 거절한다"), Fixture.Run->VoteTown(Voter, Node, FGameplayTag()));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 도착을 공개하지 않는다"), Fixture.Run->VoteTown(Voter, Node, Offered[1]));
    if (!TestTrue(TEXT("두 번째 후보로 이동하고 이어한다"), Fixture.Run->VoteTown(Voter, Node, Offered[1]) && Fixture.ReloadBoundary(*this))) return false;
    TestTrue(TEXT("도착한 마을은 두 번째 후보"), Fixture.Run->GetEncounterProgress().TownTag == Offered[1]);
    TestFalse(TEXT("도착한 뒤 중복 투표 거절"), Fixture.Run->VoteTown(Voter, Node, Offered[0]));
    const FRunEncounterProgress& NextTown = Fixture.Run->GetEncounterProgress();
    TestTrue(TEXT("The next town offers the next tier's quest"), Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && NextTown.IsTownVisit() && !NextTown.bCompleted && NextTown.AfterCompletedNodeCount == 4 && Fixture.Run->GetTargetRunState().CompletedEncounterChoices.Num() == 4 && Fixture.Run->IsPveQuestAvailable());
    if (!TestTrue(TEXT("The third wipe on the next PvE leaves the last life"), Fixture.ReloadBoundary(*this) && Fixture.BeginNextSyntheticCombat() && Fixture.Run->CompleteEncounter(ECombatResult::Defeat, FinalHP, FinalStock) && Fixture.Run->GetPhase() == ERunPhase::Result && Fixture.Run->GetTargetRunState().GetLivesRemaining() == 1)) return false;
    if (!TestTrue(TEXT("The following PvP wipe is accepted"), Fixture.Run->ContinueRun() && Fixture.BeginNextSyntheticCombat() && Fixture.Run->CompleteEncounter(ECombatResult::Defeat, FinalHP, FinalStock))) return false;
    TestTrue(TEXT("The fourth wipe ends the Run without a revive"), Fixture.Run->GetPhase() == ERunPhase::Defeat && Fixture.View().LivesRemaining == 0 && Fixture.Run->GetCompletedNodes().Num() == 5 && FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).PvpWins == 1);
    TestEqual(TEXT("The public defeat view does not advertise rest"), FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).VictoryRestHP, 0.f);
    FTargetRunTransactionFixture LegacyFixture;
    if (!LegacyFixture.InitializeEveryProfession()) return false;
    TStrongObjectPtr<URunSaveGame> Legacy(Cast<URunSaveGame>(FRunCheckpointStorage::Load(LegacyFixture.Slot, LegacyFixture.Error)));
    if (!Legacy) return false;
    Legacy->TargetRun.LevelDesign = FRunLevelDesignState();
    Legacy->TargetRun.PveDifficulty = FRunPveDifficultyState();
    // Per-round matching needs the level policy, so a Run without one keeps its group opponents.
    // 회차별 매칭에는 레벨 정책이 필요하므로 레벨 정책이 없는 Run은 묶음의 상대를 유지합니다.
    Legacy->TargetRun.PvpMatch = FRunPvpMatchState();
    for (FTargetRunGroup& Group : Legacy->TargetRun.Groups) Group.EnemyRoster.Reset();
    AddFrozenTestOpponents(Legacy->TargetRun);
    if (!TestTrue(TEXT("An old target policy reloads without adopting CSV levels or difficulty selection"), FRunCheckpointStorage::Save(Legacy.Get(), LegacyFixture.Slot, LegacyFixture.Error) && LegacyFixture.Run->LoadStandaloneCheckpoint(LegacyFixture.Error) && LegacyFixture.Run->GetTargetRunState().LevelDesign.SchemaVersion == 0 && LegacyFixture.Run->GetTargetRunState().PveDifficulty.SchemaVersion == 0 && LegacyFixture.BeginNextSyntheticCombat())) return false;
    TMap<int32, float> LegacyHP;
    for (const FRunPartyMember& Member : LegacyFixture.Run->GetPartyMembers()) LegacyHP.Add(Member.SlotIndex, 40.f);
    if (!TestTrue(TEXT("A legacy PvE victory remains valid without the new rest policy"), LegacyFixture.Run->CompleteEncounter(ECombatResult::Victory, LegacyHP))) return false;
    for (const FRunPartyMember& Member : LegacyFixture.Run->GetPartyMembers()) TestEqual(TEXT("Legacy PvE victory preserves supplied HP without retroactive rest"), Member.CurrentHP, 40.f);
    TestEqual(TEXT("Legacy result views do not advertise new rest"), FGameplayViewState::FromRun(LegacyFixture.Run.Get(), FText::GetEmpty()).VictoryRestHP, 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunTownRevivalTest, "ProjectA.Run.Target.Lives.ReviveFallenOnTownArrival", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunTownRevivalTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("네 명으로 마을에서 시작한다"), Fixture.InitializeEveryProfession())) return false;
    const TMap<int32, float> FinalHP{{0, 0.f}, {1, 0.f}, {2, 20.f}, {3, 5.f}};
    const TMap<int32, float> FinalMP{{0, 0.f}, {1, 3.f}};
    const TMap<int32, int32> FinalAmmo{{1, 0}};
    for (const bool bQuest : {true, false})
    {
        if (!TestTrue(TEXT("전투를 시작한다"), Fixture.BeginNextSyntheticCombat())) return false;
        // The archer may trade equipment on departure, so find its quiver after that.
        // 궁수가 출발하면서 장비를 사고팔 수 있으므로 그 뒤에 화살통을 찾습니다.
        const int32 Quiver = RunEquipmentRules::FindItemIndexAtSlot(Fixture.Run->GetPartyMembers()[1], URunEquipmentCatalog::GetWeaponSlot(1));
        if (!TestTrue(TEXT("부활할 궁수가 화살통을 장착한다"), Fixture.Run->GetPartyMembers()[1].Items.IsValidIndex(Quiver))) return false;
        const int32 Capacity = Fixture.Run->GetPartyMembers()[1].Items[Quiver].AmmoCapacity;
        if (!TestTrue(TEXT("두 명이 쓰러진 채 승리한다"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, {}, &FinalMP, nullptr, FinalAmmo))) return false;
        if (bQuest)
        {
            const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
            if (!TestTrue(TEXT("쓰러진 캐릭터도 퀘스트 보상을 받는다"), Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, Fixture.Run->GetCurrentNodeId(), 0, Fixture.Error))) return false;
        }
        const TArray<FRunPartyMember> ResultParty = Fixture.Run->GetPartyMembers();
        TestEqual(TEXT("결과 화면에서 플레이어는 사망 상태다"), ResultParty[0].CurrentHP, 0.f);
        TestEqual(TEXT("결과 화면에서 동료도 사망 상태다"), ResultParty[1].CurrentHP, 0.f);
        TestEqual(TEXT("쓰러진 궁수의 화살통도 마을에 도착하기 전까지 비어 있다"), ResultParty[1].Items[Quiver].AmmoSpent, Capacity);
        FRunCheckpointStorage::FailNextWriteForTesting();
        TestFalse(TEXT("저장 실패 시 마을에 진입하지 않는다"), Fixture.Run->ContinueRun());
        TestTrue(TEXT("저장 실패 시 부활하지 않는다"), SameTargetTransactionParty(ResultParty, Fixture.Run->GetPartyMembers()));
        if (!Fixture.ReloadBoundary(*this)) return false;
        if (!TestTrue(bQuest ? TEXT("퀘스트 후 마을로 돌아온다") : TEXT("PvP 후 다음 마을로 간다"), RunRewardTests::ContinueWithFirstTown(*Fixture.Run))) return false;
        if (!Fixture.ReloadBoundary(*this)) return false;
        TestEqual(TEXT("목숨을 소모하지 않는다"), Fixture.Run->GetTargetRunState().GetLivesRemaining(), FRunTargetState::BaseLives);
        TArray<FRunPartyMember> ExpectedParty = ResultParty;
        const int32 Completed = Fixture.Run->GetCompletedNodes().Num();
        const bool bReroll = !bQuest && Fixture.Run->UsesWeaponSkills() && Fixture.Run->UsesPersonalSpoils()
            && RunCombatRewards::GrantsFreeReroll(Fixture.Run->GetTargetRunState(), Completed - 1, Fixture.Run->GetItemShopState());
        for (FRunPartyMember& Member : ExpectedParty)
        {
            RunEquipmentRules::RefillQuivers(Member);
            if (!bQuest)
            {
                Member.Gold += RunTownEffects::GoldInterest(Member);
                Member.bFreeTownReroll = bReroll;
            }
            if (!Member.TownGrowth.Effects.IsEmpty()) Member.TownGrowth.Zone = RunTownServices::VisitNumber(Completed);
            FProfessionDefinition Profession;
            if (!Fixture.Run->ResolveMemberProfession(Member, Profession, Fixture.Error)) return false;
            Member.CurrentHP = Profession.MaxHP;
            Member.CurrentMP = static_cast<float>(Profession.MaxMP);
        }
        if (bQuest)
        {
            // Companions are paid for the quest on the return, each from the same range as people.
            // 동료는 퀘스트에서 돌아올 때 인간과 같은 범위에서 각자 골드를 받습니다.
            TArray<FRunMonsterDefinition> Roster;
            TArray<int32> Range;
            if (!TestTrue(TEXT("퀘스트 골드 범위를 읽는다"), RunPveDifficulty::Resolve(Fixture.Run->GetTargetRunState(), 0, Roster, Range, Fixture.Error))) return false;
            for (int32 Index = 1; Index < ExpectedParty.Num(); ++Index)
            {
                const int32 Paid = Fixture.Run->GetPartyMembers()[Index].Gold - ExpectedParty[Index].Gold;
                TestTrue(TEXT("쓰러진 동료도 퀘스트 골드를 받는다"), Paid >= FMath::Min(Range) && Paid <= FMath::Max(Range));
                ExpectedParty[Index].Gold += Paid;
                const TArray<FRunItemDefinition>& Bag = Fixture.Run->GetPartyMembers()[Index].Items;
                const int32 Owned = ExpectedParty[Index].Items.Num();
                TestTrue(TEXT("쓰러진 동료도 전리품을 받는다"), Bag.Num() > Owned && Bag.Num() <= Owned + 2);
                for (int32 Item = Owned; Item < Bag.Num(); ++Item) ExpectedParty[Index].Items.Add(Bag[Item]);
            }
        }
        const auto& ActualParty = Fixture.Run->GetPartyMembers();
        if (!TestEqual(TEXT("귀환한 파티원 수"), ActualParty.Num(), ExpectedParty.Num())) return false;
        if (!TestTrue(TEXT("귀환한 궁수의 화살통 유지"), ActualParty[1].Items.IsValidIndex(Quiver))) return false;
        TestEqual(TEXT("쓰러진 궁수의 화살통 재보충"), ActualParty[1].Items[Quiver].AmmoSpent, 0);
        for (int32 Index = 0; Index < ExpectedParty.Num(); ++Index)
        {
            for (TFieldIterator<FProperty> Field(FRunPartyMember::StaticStruct()); Field; ++Field)
            {
                if (Field->Identical_InContainer(&ExpectedParty[Index], &ActualParty[Index])) continue;
                AddError(FString::Printf(TEXT("%s 후 %d번 파티원의 %s 값 불일치"), bQuest ? TEXT("퀘스트") : TEXT("PvP"), Index + 1, *Field->GetName()));
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunBaseLivesTest, "ProjectA.Run.Target.Lives.ThirdWipeEndsRun", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunBaseLivesTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("A new target Run starts"), Fixture.InitializeEveryProfession())) return false;
    const FGameplayViewState StartView = FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty());
    TestTrue(TEXT("A new Run shows its three base lives"), StartView.MaxLives == FRunTargetState::BaseLives && StartView.MaxLives == 3 && StartView.LivesRemaining == 3);
    TMap<int32, float> FinalHP;
    TMap<int32, TArray<FRunConsumableStack>> FinalConsumables;
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers())
    {
        FinalHP.Add(Member.SlotIndex, 0.f);
        FinalConsumables.Add(Member.SlotIndex, Member.Consumables);
    }
    for (int32 Remaining = 2; Remaining > 0; --Remaining)
    {
        if (!TestTrue(TEXT("A wipe with a life left revives the party"), Fixture.BeginNextSyntheticCombat() && Fixture.Run->CompleteEncounter(ECombatResult::Defeat, FinalHP, FinalConsumables) && Fixture.Run->GetPhase() == ERunPhase::Result)) return false;
        const FGameplayViewState RevivedView = Fixture.View();
        TestTrue(TEXT("Each wipe takes one life"), RevivedView.bRevived && RevivedView.MaxLives == 3 && RevivedView.LivesRemaining == Remaining);
        for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers()) TestTrue(TEXT("The revive restores HP"), Member.CurrentHP > 0.f);
        if (!TestTrue(TEXT("The Run goes on after the revive"), Fixture.ReloadBoundary(*this) && RunRewardTests::ContinueWithFirstTown(*Fixture.Run))) return false;
    }
    if (!TestTrue(TEXT("The third wipe is accepted"), Fixture.BeginNextSyntheticCombat() && Fixture.Run->CompleteEncounter(ECombatResult::Defeat, FinalHP, FinalConsumables))) return false;
    TestTrue(TEXT("The third wipe ends the Run without a revive and shows no life"), Fixture.Run->GetPhase() == ERunPhase::Defeat && Fixture.View().LivesRemaining == 0 && Fixture.Run->GetCompletedNodes().Num() == 2);
    TStrongObjectPtr<URunSaveGame> Overspent(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestNotNull(TEXT("The defeated save loads"), Overspent.Get())) return false;
    Overspent->TargetRun.LostCombats.Add(2);
    Overspent->CompletedNodes.Add(Overspent->Nodes[2].NodeId);
    TestFalse(TEXT("A save that passed as many wipes as it had lives is rejected"), FRunCheckpointStorage::Save(Overspent.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunExtraTierTest, "ProjectA.Run.Target.ExtraTier.LostPvpAddsTierUntilTenWins", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunExtraTierTest::RunTest(const FString& Parameters)
{
    const int32 BaseNodes = FRunTargetState::PvpWinGoal * 2;

    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("A new target Run starts with one tier per PvP win it needs"), Fixture.InitializeEveryProfession() && Fixture.Run->GetNodes().Num() == BaseNodes && Fixture.View().PvpWinsTarget == FRunTargetState::PvpWinGoal && Fixture.View().GetTargetTotalSteps() == BaseNodes * 2)) return false;
    const FRunTargetState FrozenTarget = Fixture.Run->GetTargetRunState();
    if (!TestTrue(TEXT("The default Run freezes ten level-designed groups"), FrozenTarget.LevelDesign.SchemaVersion == 1 && FrozenTarget.Groups.Num() == FRunTargetState::PvpWinGoal && FrozenTarget.LevelDesign.Rules.Num() == FrozenTarget.Groups.Num())) return false;
    const FTargetRunGroup& LastGroup = FrozenTarget.Groups.Last();
    const FRunLevelRule& LastRule = FrozenTarget.LevelDesign.Rules.Last();

    // One life passes the first PvP without a win, and the missed win adds one tier to the route.
    // 목숨 하나로 첫 PvP를 승수 없이 넘기며 놓친 승리만큼 경로에 구간이 하나 늘어납니다.
    if (!TestTrue(TEXT("The first PvE is won and its PvP is lost with one life"), Fixture.Fight(true) && Fixture.Advance() && Fixture.Fight(false) && Fixture.Run->GetPhase() == ERunPhase::Result)) return false;
    const TArray<FRunNodeDefinition> ExtendedNodes = Fixture.Run->GetNodes();
    if (!TestEqual(TEXT("A lost PvP adds one tier of two nodes"), ExtendedNodes.Num(), BaseNodes + 2)) return false;
    TestTrue(TEXT("The added tier is a PvE and a Snapshot battle continuing the route ids"), ExtendedNodes[BaseNodes].NodeId == TEXT("TargetCombat_21") && ExtendedNodes[BaseNodes].EncounterId == TEXT("TargetPvE") && ExtendedNodes[BaseNodes + 1].NodeId == TEXT("TargetCombat_22") && ExtendedNodes[BaseNodes + 1].EncounterId == TEXT("TargetSnapshot"));
    TestTrue(TEXT("The added tier is named after the last tier with its own extra number"), ExtendedNodes[BaseNodes].DisplayName.ToString().Contains(LastRule.Name.ToString()) && ExtendedNodes[BaseNodes].DisplayName.ToString().Contains(TEXT("추가 1")));
    const FGameplayViewState LostView = Fixture.View();
    TestTrue(TEXT("The lost PvP counts no win and keeps the ten-win goal"), LostView.bRevived && LostView.PvpWins == 0 && LostView.PvpWinsTarget == FRunTargetState::PvpWinGoal && LostView.LivesRemaining == 2 && LostView.GetTargetTotalSteps() == (BaseNodes + 2) * 2);
    if (!TestTrue(TEXT("The extended route reloads"), Fixture.ReloadBoundary(*this) && Fixture.Run->GetNodes().Num() == BaseNodes + 2)) return false;

    // The saved route length must follow the passed PvP losses exactly.
    // 저장된 경로 길이는 넘긴 PvP 패배 수를 정확히 따라야 합니다.
    TStrongObjectPtr<URunSaveGame> Tampered(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("The extended save deserializes with its added tier"), Tampered.IsValid() && Tampered->Nodes.Num() == BaseNodes + 2)) return false;
    Tampered->Nodes.SetNum(BaseNodes);
    TestFalse(TEXT("A route missing the tier its lost PvP added is rejected"), FRunCheckpointStorage::Save(Tampered.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
    Tampered->Nodes = RunProgressRules::GetTargetRoute(2).Nodes;
    TestFalse(TEXT("A route longer than its lost PvPs allow is rejected"), FRunCheckpointStorage::Save(Tampered.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
    Tampered->Nodes = ExtendedNodes;
    if (!TestTrue(TEXT("The untampered extended route loads again"), FRunCheckpointStorage::Save(Tampered.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error) && Fixture.Run->GetNodes().Num() == BaseNodes + 2)) return false;

    // Winning every remaining authored tier leaves the Run one win short, so it goes on instead of ending.
    // 남은 기본 구간을 모두 이겨도 1승이 모자라므로 Run은 끝나지 않고 이어집니다.
    if (!TestTrue(TEXT("The Run moves on to the second tier's town"), Fixture.Advance() && Fixture.Run->GetPhase() == ERunPhase::EncounterChoice)) return false;
    for (int32 CombatIndex = 2; CombatIndex < BaseNodes; ++CombatIndex)
    {
        if (!TestTrue(FString::Printf(TEXT("Authored combat %d is won and the Run continues"), CombatIndex + 1), Fixture.Fight(true) && Fixture.Advance())) return false;
    }
    const FRunEncounterProgress& ExtraTown = Fixture.Run->GetEncounterProgress();
    if (!TestTrue(TEXT("Nine wins after the tenth tier lead to another town and quest"), Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && Fixture.Run->GetCompletedNodes().Num() == BaseNodes && ExtraTown.IsTownVisit() && !ExtraTown.TownId.IsNone() && ExtraTown.AfterCompletedNodeCount == BaseNodes && Fixture.Run->IsPveQuestAvailable() && Fixture.View().PvpWins == FRunTargetState::PvpWinGoal - 1)) return false;
    if (!Fixture.ReloadBoundary(*this)) return false;

    // The extra visit redraws its own board under the final tier's rules, rewards and growth.
    // 추가 마을의 편성은 최종 구간 규칙으로 다시 추첨하고 보상·성장을 유지합니다.
    TArray<FRunPveDifficultyOffer> ExtraCards;
    if (!TestTrue(TEXT("연장 마을의 세 퀘스트 확인"), RunPveDifficulty::BuildOffers(Fixture.Run->GetTargetRunState(), BaseNodes, ExtraCards, Fixture.Error) && ExtraCards.Num() == 3)) return false;
    const TArray<FRunMonsterDefinition>& Preview = ExtraCards[1].EnemyRoster;
    FProfessionDefinition BeforeGrowth;
    if (!Fixture.Run->ResolveMemberProfession(Fixture.Run->GetPartyMembers()[0], BeforeGrowth, Fixture.Error)) return false;
    if (!TestTrue(TEXT("The extra PvE is won"), Fixture.Fight(true, 1.f) && Fixture.Run->GetPhase() == ERunPhase::Result && Fixture.Run->GetCompletedNodes().Last() == ExtendedNodes[BaseNodes].NodeId)) return false;
    TArray<FRunMonsterDefinition> ExtraRoster;
    TArray<FRunMonsterDefinition> LastRoster;
    TArray<int32> ExtraGold;
    TArray<int32> LastGold;
    if (!TestTrue(TEXT("Both the last authored PvE and the extra PvE resolve"), RunPveDifficulty::Resolve(Fixture.Run->GetTargetRunState(), BaseNodes, ExtraRoster, ExtraGold, Fixture.Error) && RunPveDifficulty::Resolve(Fixture.Run->GetTargetRunState(), BaseNodes - 2, LastRoster, LastGold, Fixture.Error))) return false;
    if (!TestTrue(TEXT("연장 전투는 미리 본 인원과 마지막 구간 보상 유지"), !ExtraRoster.IsEmpty()
        && !LastRoster.IsEmpty()
        && ExtraRoster.Num() == Preview.Num()
        && ExtraGold == LastGold)) return false;
    float ExtraHP = 0.f;
    for (const FRunMonsterDefinition& Monster : ExtraRoster) ExtraHP += Monster.MaxHP;
    TestEqual(TEXT("연장 구간의 중급 스쿼드는 마지막 구간의 총 체력을 쓴다"), ExtraHP, 248.f);
    for (int32 Index = 0; Index < Preview.Num(); ++Index)
    {
        TestTrue(TEXT("연장 마을의 중급 카드와 출전 몬스터 일치"), FRunMonsterDefinition::StaticStruct()->CompareScriptStruct(&ExtraRoster[Index], &Preview[Index], 0));
    }
    FProfessionDefinition AfterGrowth;
    if (!Fixture.Run->ResolveMemberProfession(Fixture.Run->GetPartyMembers()[0], AfterGrowth, Fixture.Error)) return false;
    TestEqual(TEXT("The extra PvE grants the last tier's maximum-HP growth"), AfterGrowth.MaxHP, BeforeGrowth.MaxHP + LastGroup.MaxHPGrowth);
    TestEqual(TEXT("The extra PvE grants the last tier's speed growth"), AfterGrowth.Speed, BeforeGrowth.Speed + LastGroup.SpeedGrowth);
    TestEqual(TEXT("The extra PvE result keeps the final HP"), Fixture.Run->GetPartyMembers()[0].CurrentHP, 1.f);
    const FRunGoldRewardState ExtraReward = Fixture.Run->GetGoldRewardState();
    TestTrue(TEXT("The extra PvE offers the last tier's reward"), ExtraReward.IsLoot() && ExtraReward.HasValidChoiceCount() && ExtraReward.BonusGold >= FMath::Min3(LastGroup.GoldChoices[0], LastGroup.GoldChoices[1], LastGroup.GoldChoices[2]) && ExtraReward.BonusGold <= FMath::Max3(LastGroup.GoldChoices[0], LastGroup.GoldChoices[1], LastGroup.GoldChoices[2]));
    if (!TestTrue(TEXT("The extra PvE result reloads and continues to its Snapshot town"), Fixture.ReloadBoundary(*this) && Fixture.Advance() && Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && Fixture.Run->GetEncounterProgress().AfterCompletedNodeCount == BaseNodes + 1)) return false;

    // The extra Snapshot is its own round matched at the last tier's stage, and winning it reaches the goal and ends the Run.
    // 추가 Snapshot은 마지막 구간의 회차로 매칭하는 별도 회차이며 이기면 목표 승수에 닿아 Run이 끝납니다.
    if (!TestTrue(TEXT("Leaving the town opens the extra Snapshot battle"), Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetPhase() == ERunPhase::Map && Fixture.Run->CanStartNode(ExtendedNodes[BaseNodes + 1].NodeId) && Fixture.ReloadBoundary(*this))) return false;
    const TArray<FPartySnapshotMatch>& Rounds = Fixture.Run->GetTargetRunState().PvpMatch.Rounds;
    if (!TestEqual(TEXT("The extra Snapshot is the eleventh round of the Run"), Rounds.Num(), FRunTargetState::PvpWinGoal + 1)) return false;
    TestEqual(TEXT("The extra round is matched at the last tier's stage"), Rounds.Last().ProgressStage, FRunTargetState::PvpWinGoal);
    TestTrue(TEXT("The lost first round stays recorded as lost"), Fixture.Run->GetPvpRoundResult(1) == ERunPvpRoundResult::Lost);
    const FGameplayViewState PreviewView = Fixture.View();
    TestTrue(TEXT("연장 회차도 출전 시 확정한 상대를 표시한다"), PreviewView.bSnapshotPreview && SameTargetOpponentMembers(PreviewView.SnapshotOpponentMembers, Rounds.Last().Snapshot.Members));
    if (!TestTrue(TEXT("The extra Snapshot is won"), Fixture.Fight(true) && Fixture.Run->GetPhase() == ERunPhase::Result && Fixture.Run->GetCompletedNodes().Num() == BaseNodes + 2 && Fixture.ReloadBoundary(*this))) return false;
    TestEqual(TEXT("The tenth PvP win is counted on the extra tier"), Fixture.View().PvpWins, FRunTargetState::PvpWinGoal);
    if (!TestTrue(TEXT("The Run completes exactly at ten PvP wins"), Fixture.Advance() && Fixture.Run->GetPhase() == ERunPhase::Complete && Fixture.Run->GetCompletedNodes().Num() == BaseNodes + 2 && Fixture.Run->GetNodes().Num() == BaseNodes + 2 && Fixture.View().PvpWins == FRunTargetState::PvpWinGoal)) return false;
    TStrongObjectPtr<URunSaveGame> Completed(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    TestTrue(TEXT("The terminal save holds the complete extended route"), Completed.IsValid() && Completed->Phase == ERunPhase::Complete && Completed->Nodes.Num() == BaseNodes + 2 && SameTargetTransactionState(*Completed.Get(), *Fixture.Run.Get()));
    TestFalse(TEXT("The finished Run cannot continue into another tier"), Fixture.Run->ContinueRun());

    // Losing the last life still ends the Run after lost PvPs extended the route to its longest base length.
    // 진 PvP로 경로가 기본 최대 길이까지 늘어난 뒤에도 마지막 목숨을 잃으면 Run이 끝납니다.
    FTargetRunTransactionFixture LastLife;
    if (!TestTrue(TEXT("A second Run starts"), LastLife.InitializeEveryProfession())) return false;
    for (int32 Loss = 0; Loss < 2; ++Loss)
    {
        if (!TestTrue(TEXT("A PvP is lost with a life left"), LastLife.Fight(true) && LastLife.Advance() && LastLife.Fight(false) && LastLife.Advance())) return false;
    }
    TestTrue(TEXT("Two lost PvPs give the longest route without bonus lives"), LastLife.Run->GetNodes().Num() == FRunTargetState::MaxBaseTiers * 2 && LastLife.Run->GetTargetRunState().GetLivesRemaining() == 1);
    if (!TestTrue(TEXT("The third PvP is lost with the last life"), LastLife.Fight(true) && LastLife.Advance() && LastLife.Fight(false))) return false;
    TestTrue(TEXT("Losing the last life ends the Run and adds no tier"), LastLife.Run->GetPhase() == ERunPhase::Defeat && LastLife.Run->GetCompletedNodes().Num() == 5 && LastLife.Run->GetNodes().Num() == FRunTargetState::MaxBaseTiers * 2 && LastLife.View().PvpWins == 0);
    return true;
}

namespace
{
    bool SameTargetRunState(const FRunTargetState& Left, const FRunTargetState& Right)
    {
        return FRunTargetState::StaticStruct()->CompareScriptStruct(&Left, &Right, 0);
    }

    bool MakeTargetPublishedOpponent(const FRunTargetState& Target, FName SnapshotId, int32 ProgressStage, int32 Rating, FPartySnapshotCandidate& OutCandidate)
    {
        const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(Target.OpponentCatalog.TryLoad());
        if (!Catalog) return false;
        FPartySnapshotCandidate Candidate;
        Candidate.Snapshot.SnapshotId = SnapshotId;
        Candidate.Snapshot.ContentVersion = Catalog->ContentVersion;
        Candidate.ProgressStage = ProgressStage;
        Candidate.Rating = Rating;
        FPartySnapshotMember& Member = Candidate.Snapshot.Members.AddDefaulted_GetRef();
        Member.MemberId = TEXT("Published_01");
        Member.ClassId = TEXT("Warrior");
        Member.CharacterName = TEXT("게시 전사");
        Member.SkillIds.Add(TEXT("DefaultAttack"));
        OutCandidate = MoveTemp(Candidate);
        return true;
    }

    // A rating inside the nearest band of the Run's frozen numbers, so the candidate is matched whatever the provisional settings are.
    // Run이 고정한 수치에서 가장 가까운 밴드 안의 평점이며 임시 설정값과 무관하게 후보가 매칭됩니다.
    int32 GetTargetNearRating(const FRunPvpMatchState& Policy)
    {
        return Policy.Rating + (Policy.Rules.RatingBands.IsEmpty() ? 50 : Policy.Rules.RatingBands[0].MaxDistance);
    }

    // The target state of a new native Run without a subsystem or a save: definition, level design and matching policy.
    // 서브시스템·저장 없이 만든 새 기본 Run의 목표 상태이며 정의·레벨 디자인·매칭 정책을 갖습니다.
    bool MakeTargetMatchState(FRunTargetState& OutState, FText& OutError)
    {
        FRunTargetState State;
        if (!GetDefault<UTargetRunDefinitionDataAsset>()->BuildState(State, OutError) || !RunLevelDesign::Load(State, 4, OutError)) return false;
        if (!RunPvpMatch::Load(State, OutError)) return false;
        OutState = MoveTemp(State);
        return true;
    }

    // Take a new Run through its first PvE to the town before its first PvP.
    // 새 Run을 첫 PvE를 지나 첫 PvP 앞 마을까지 진행합니다.
    bool ReachTargetFirstPvpTown(FTargetRunTransactionFixture& Fixture)
    {
        if (!Fixture.InitializeEveryProfession() || !Fixture.Fight(true)) return false;
        return Fixture.Advance() && Fixture.Run->GetPhase() == ERunPhase::EncounterChoice;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpMatchDepartureTest, "ProjectA.Run.Target.PvpMatch.RoundMatchedAtDeparture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpMatchDepartureTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("A new target Run starts"), Fixture.InitializeEveryProfession())) return false;
    const FRunPvpMatchState Policy = Fixture.Run->GetTargetRunState().PvpMatch;
    const FPartySnapshotMatchRules& Settings = GetDefault<UProjectASnapshotMatchSettings>()->Rules;
    TestEqual(TEXT("A new Run matches an opponent for every round"), Policy.SchemaVersion, 1);
    TestTrue(TEXT("A new Run freezes the matching numbers of the project settings"), FPartySnapshotMatchRules::StaticStruct()->CompareScriptStruct(&Policy.Rules, &Settings, 0));
    TestEqual(TEXT("평점이 없는 Run은 시작 평점을 쓴다"), Policy.Rating, GetDefault<UProjectAPlayerRatingSettings>()->Rules.InitialRating);
    TestTrue(TEXT("No round is matched when the Run starts"), Policy.Rounds.IsEmpty());
    TestTrue(TEXT("The first PvP has no opponent before the party sets out for it"), Fixture.Run->GetTargetRunState().FindPvpOpponent(1) == nullptr);

    // The quest departure and the PvE battle match nothing, and neither does staying in the town before the PvP.
    // 퀘스트 출발과 PvE 전투는 아무것도 배정하지 않으며 PvP 앞 마을에 머무는 동안에도 배정하지 않습니다.
    if (!TestTrue(TEXT("The first PvE is won and the Run continues"), Fixture.Fight(true) && Fixture.Advance())) return false;
    TestTrue(TEXT("The party waits in the town before the PvP"), Fixture.Run->GetPhase() == ERunPhase::EncounterChoice);
    TestTrue(TEXT("Staying in the town matches no round"), Fixture.Run->GetTargetRunState().PvpMatch.Rounds.IsEmpty());
    if (!Fixture.ReloadBoundary(*this)) return false;

    // Leaving that town matches the round in the same save as the departure.
    // 그 마을을 떠나면 출발과 같은 저장에서 회차를 배정합니다.
    if (!TestTrue(TEXT("Leaving the town opens the PvP board"), Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetPhase() == ERunPhase::Map)) return false;
    const FRunTargetState Departed = Fixture.Run->GetTargetRunState();
    if (!TestEqual(TEXT("The departure matches the first round"), Departed.PvpMatch.Rounds.Num(), 1)) return false;
    const FPartySnapshotMatch& Round = Departed.PvpMatch.Rounds[0];
    TestTrue(TEXT("게시 상대가 없으면 생존 파티를 복제한다"), Round.IsPartyMirror());
    TestEqual(TEXT("첫 회차"), Round.ProgressStage, 1);
    TestEqual(TEXT("복제 상대는 같은 평점으로 기록한다"), Round.Rating, Policy.Rating);
    TestEqual(TEXT("첫 상대의 회차별 ID"), Round.Snapshot.SnapshotId, FName(TEXT("PartyMirror_01")));
    const TArray<FRunPartyMember>& Party = Fixture.Run->GetPartyMembers();
    if (!TestEqual(TEXT("출전 인원과 동일"), Round.Snapshot.Members.Num(), Party.Num())) return false;
    const UOpponentSnapshotCatalogDataAsset* Catalog = CastChecked<UOpponentSnapshotCatalogDataAsset>(Departed.OpponentCatalog.TryLoad());
    FSnapshotItemCatalog Items(Party);
    for (const FPartySnapshotMember& Member : Round.Snapshot.Members)
    {
        const FRunPartyMember& Source = Party[Member.FormationSlot];
        FProfessionDefinition Profession;
        FSnapshotResolvedBuild Build;
        TArray<FRunEquipmentVisual> Visuals;
        if (!Fixture.Run->ResolveMemberProfession(Source, Profession, Fixture.Error)
            || !Catalog->ResolveBuild(Member, Build, Fixture.Error, &Items, false)
            || !RunEquipmentRules::BuildVisuals(Source, Visuals, Fixture.Error, false)) return false;
        TestEqual(TEXT("출전 직업"), Member.ClassId, Source.ClassId);
        TestEqual(TEXT("출전 이름"), Member.CharacterName, Source.CharacterName.ToString());
        TestTrue(TEXT("출전 외형"), FCharacterAppearanceSelection::StaticStruct()->CompareScriptStruct(&Member.Appearance, &Source.Appearance, 0));
        TestEqual(TEXT("현재 체력"), Build.Stats.CurrentHP, FMath::Min(Profession.MaxHP, Source.CurrentHP));
        TestEqual(TEXT("최대 체력"), Build.Stats.MaxHP, Profession.MaxHP);
        TestEqual(TEXT("최대 마나"), Build.Stats.MaxMP, Profession.MaxMP);
        TestEqual(TEXT("현재 마나"), Build.Stats.CurrentMP, FMath::RoundToInt(Source.CurrentMP));
        TestEqual(TEXT("힘"), Build.Stats.Strength, Profession.Strength);
        TestEqual(TEXT("지능"), Build.Stats.Intelligence, Profession.Intelligence);
        TestEqual(TEXT("속도"), Build.Stats.Speed, Profession.Speed);
        TestEqual(TEXT("실제 장착 수만 복제"), Member.EquipmentIds.Num(), Source.Equipment.Slots.Num());
        if (!TestEqual(TEXT("장비와 속옷 레이어 수"), Build.Visuals.Num(), Visuals.Num())) return false;
        for (int32 Index = 0; Index < Visuals.Num(); ++Index)
        {
            TestTrue(TEXT("슬롯·메시·재질·장비 효과 일치"), FRunEquipmentVisual::StaticStruct()->CompareScriptStruct(&Visuals[Index], &Build.Visuals[Index], 0));
        }
        if (!TestEqual(TEXT("현재 장착 스킬 수"), Build.Skills.Num(), Source.Skills.Num())) return false;
        for (int32 Index = 0; Index < Build.Skills.Num(); ++Index) TestEqual(TEXT("스킬 순서"), FSoftObjectPath(Build.Skills[Index]), Source.Skills[Index]);
    }
    TestFalse(TEXT("파티가 없는 외부 후보는 로컬 복제를 사용할 수 없다"), Catalog->ValidateForEncounter(Round.Snapshot, 4, Fixture.Error));
    TestTrue(TEXT("The battle reads the round's opponent"), Departed.FindPvpOpponent(1) == &Round.Snapshot);
    const FGameplayViewState Preview = Fixture.View();
    TestTrue(TEXT("The board previews the matched opponent"), Preview.bSnapshotPreview && SameTargetOpponentMembers(Preview.SnapshotOpponentMembers, Round.Snapshot.Members));
    TestTrue(TEXT("A matched round is pending until its battle ends"), Fixture.Run->GetPvpRoundResult(1) == ERunPvpRoundResult::Pending);
    if (!TestTrue(TEXT("The matched round reloads unchanged"), Fixture.ReloadBoundary(*this) && SameTargetRunState(Departed, Fixture.Run->GetTargetRunState()))) return false;

    // Backing out of the preparation returns to the board without matching again.
    // 전투 준비에서 물러나면 다시 배정하지 않고 보드로 돌아옵니다.
    const FName PvpNode = Fixture.Run->GetNodes()[1].NodeId;
    if (!TestTrue(TEXT("The PvP can be prepared and backed out of"), Fixture.Run->BeginEncounter(PvpNode, FGameplayTag()) && Fixture.Run->AbortEncounter())) return false;
    TestTrue(TEXT("Backing out keeps the matched opponent"), SameTargetRunState(Departed, Fixture.Run->GetTargetRunState()));
    if (!TestTrue(TEXT("The first PvP is won"), Fixture.Fight(true) && Fixture.ReloadBoundary(*this))) return false;
    TestEqual(TEXT("A finished battle keeps its round and matches no new one"), Fixture.Run->GetTargetRunState().PvpMatch.Rounds.Num(), 1);

    // The second tier's quest matches nothing; its PvP is the second round, matched at the second stage.
    // 두 번째 구간의 퀘스트는 아무것도 배정하지 않으며 그 PvP가 두 번째 회차로 2회차에 매칭됩니다.
    if (!TestTrue(TEXT("The second PvE is won"), Fixture.Advance() && Fixture.Fight(true))) return false;
    TestEqual(TEXT("The quest departure and the PvE battle match no round"), Fixture.Run->GetTargetRunState().PvpMatch.Rounds.Num(), 1);
    if (!TestTrue(TEXT("The party leaves the town before the second PvP"), Fixture.Advance() && Fixture.Run->LeaveRunEncounter())) return false;
    if (!Fixture.ReloadBoundary(*this)) return false;
    const TArray<FPartySnapshotMatch>& Rounds = Fixture.Run->GetTargetRunState().PvpMatch.Rounds;
    if (!TestEqual(TEXT("Two rounds are recorded in order"), Rounds.Num(), 2)) return false;
    TestTrue(TEXT("The first round stays as it was matched"), FPartySnapshotMatch::StaticStruct()->CompareScriptStruct(&Rounds[0], &Round, 0));
    TestEqual(TEXT("The second round is matched at the second stage"), Rounds[1].ProgressStage, 2);
    TestEqual(TEXT("두 번째 상대의 회차별 ID"), Rounds[1].Snapshot.SnapshotId, FName(TEXT("PartyMirror_02")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunFourOpponentsTest, "ProjectA.Run.Target.PvpMatch.FullPartyBalance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunFourOpponentsTest::RunTest(const FString& Parameters)
{
    for (int32 Count = 1; Count <= 3; ++Count)
    {
        FTargetRunTransactionFixture Fixture;
        if (!Fixture.InitializeEveryProfession(Count)
            || !Fixture.Fight(true)
            || !Fixture.Advance()
            || !Fixture.Run->LeaveRunEncounter()
            || !Fixture.ReloadBoundary(*this)) return false;
        const FRunTargetState Expected = Fixture.Run->GetTargetRunState();
        const FPartySnapshot* Opponent = Expected.FindPvpOpponent(1);
        if (!TestNotNull(TEXT("출발 시 생성한 상대"), Opponent) || !TestEqual(TEXT("고정 상대 수"), Opponent->Members.Num(), 4)) return false;
        for (int32 Index = 0; Index < 4; ++Index)
        {
            const FPartySnapshotMember& Member = Opponent->Members[Index];
            TestEqual(TEXT("아군 슬롯 순으로 반복"), Member.GetMirrorSourceSlot(), Index % Count);
            TestEqual(TEXT("복제한 이름"), Member.CharacterName, Fixture.Run->GetPartyMembers()[Index % Count].CharacterName.ToString());
        }

        // Recreate a smaller saved roster and a pending mirror before the four-member policy.
        // 4인 기준 도입 전에 저장한 소규모 몬스터 편성과 전투 전 복제 상대를 재현합니다.
        TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
        if (!Saved.IsValid()) return false;
        Saved->TargetRun.LevelDesign.bFixedPartyBalance = false;
        if (!RunLevelDesign::Build(Saved->TargetRun, Fixture.Error)) return false;
        TArray<FPartySnapshotMember>& Previous = Saved->TargetRun.PvpMatch.Rounds[0].Snapshot.Members;
        Previous.SetNum(Count);
        for (FPartySnapshotMember& Member : Previous) Member.MirrorSourceSlot = INDEX_NONE;
        if (!FRunCheckpointStorage::Save(Saved.Get(), Fixture.Slot, Fixture.Error) || !Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error)) return false;
        TestTrue(TEXT("이전 저장을 4인 기준으로 전환해도 아군 수와 시드는 그대로 유지"), SameTargetRunState(Fixture.Run->GetTargetRunState(), Expected));
        if (!Fixture.Fight(true) || !Fixture.ReloadBoundary(*this)) return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpTreasureBladeTest, "ProjectA.Run.Target.PvpMatch.TreasureBlade", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpTreasureBladeTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("두 명이 첫 PvP에 출발한다"), Fixture.InitializeEveryProfession(2) && Fixture.Run->SkipPveQuest())) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("출발한 두 명의 저장"), Save.IsValid() && Save->Party.Num() == 2)) return false;

    // Rebuild the first match after the companion has finished shopping, with two fixed balances and independent swords.
    // 동료의 장보기가 끝난 뒤 서로 다른 두 잔액과 각자 만든 검으로 첫 매칭을 다시 구성합니다.
    const FRunItemDefinition* Base = Save->ItemShopState.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Local_TreasureSword"); });
    if (!TestNotNull(TEXT("만금의 검 원본"), Base)) return false;
    const FGameplayTag MainHand = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag TreasureBlade = FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.TreasureBlade"));
    FRandomStream Random(31);
    for (FRunPartyMember& Source : Save->Party)
    {
        Source.Gold = Source.SlotIndex == 0 ? 27 : 63;
        Source.CurrentHP = 1.f;
        Source.CurrentMP = 0.f;
        FRunItemDefinition Sword;
        if (!TestTrue(TEXT("착용자별 만금의 검 생성"), RunWeaponSkillRules::Generate(*Base, Save->WeaponSkillRules, Random, Sword, Fixture.Error))) return false;
        FRunEquipmentCommand Command;
        Command.CharacterId = Source.CharacterId;
        Command.ItemIndex = Source.Items.Add(Sword);
        Command.TargetSlot = MainHand;
        Command.ExpectedRevision = Source.Equipment.Revision;
        if (!TestTrue(TEXT("각자 주무기에 장착"), RunEquipmentRules::Apply(Source, Command, Fixture.Error))) return false;
    }
    Save->TargetRun.PvpMatch.Rounds.Reset();
    if (!TestTrue(TEXT("착용자 두 명을 반복 복제"), RunPvpMatch::Assign(Save->TargetRun, 1, {}, Save->Party, *Fixture.Run->PartyDefinition, Fixture.Error))) return false;
    if (!FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error)
        || !Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error)
        || !Fixture.ReloadBoundary(*this)) return false;
    const FRunTargetState Departed = Fixture.Run->GetTargetRunState();
    const FPartySnapshot* Opponent = Departed.FindPvpOpponent(1);
    if (!TestTrue(TEXT("저장 복원 후 상대 네 명"), Opponent && Opponent->Members.Num() == 4)) return false;
    const UOpponentSnapshotCatalogDataAsset* Catalog = CastChecked<UOpponentSnapshotCatalogDataAsset>(Departed.OpponentCatalog.TryLoad());
    FSnapshotItemCatalog Items(Fixture.Run->GetPartyMembers());
    for (int32 Index = 0; Index < Opponent->Members.Num(); ++Index)
    {
        const FPartySnapshotMember& Copy = Opponent->Members[Index];
        const FRunPartyMember& Source = Save->Party[Index % 2];
        TestEqual(TEXT("본래 착용자의 슬롯"), Copy.GetMirrorSourceSlot(), Source.SlotIndex);
        TestEqual(TEXT("복제된 출발 잔액"), Copy.OpeningGold, Source.Gold);
        FSnapshotResolvedBuild Build;
        if (!TestTrue(TEXT("저장된 상대의 전투 장비 구성"), Catalog->ResolveBuild(Copy, Build, Fixture.Error, &Items, false))) return false;
        const FRunEquipmentVisual* Sword = Build.Visuals.FindByPredicate([TreasureBlade](const FRunEquipmentVisual& Visual) { return Visual.ItemTags.HasTagExact(TreasureBlade); });
        if (!TestNotNull(TEXT("복제한 검의 장비 효과"), Sword)) return false;
        TestEqual(TEXT("검의 기본 피해 유지"), Sword->WeaponDamage, 12.f);
        TestEqual(TEXT("검에 전달된 전투 시작 잔액"), Sword->OpeningGold, Source.Gold);
        float Damage = 0.f;
        if (!TestTrue(TEXT("복제한 검 단독 일반 피해"), EquipmentCombatRules::ResolveDamage({*Sword}, MainHand, Damage))) return false;
        TestEqual(TEXT("각자 보유한 골드만 한 번 가산"), Damage, Index % 2 == 0 ? 17.f : 24.f);
    }

    FPartySnapshotMember& Last = Save->TargetRun.PvpMatch.Rounds[0].Snapshot.Members.Last();
    const int32 Balance = Last.OpeningGold;
    RunCheckpointTests::ExpectRejections(*this, 2);
    for (const int32 Invalid : {Balance + 1, 0})
    {
        Last.OpeningGold = Invalid;
        const TCHAR* Label = Invalid == 0 ? TEXT("검을 든 복제본의 출발 잔액 누락") : TEXT("피해량이 같은 1G 차이의 출발 잔액 변조");
        if (!FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error) || !RunCheckpointTests::CheckRejectedCheckpoint(*this, Fixture, Label)) return false;
    }
    Last.OpeningGold = Balance;
    if (!FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error) || !Fixture.ReloadBoundary(*this)) return false;
    if (!TestTrue(TEXT("PvP 승리 뒤 다음 마을에서 이자를 받고 복원"), Fixture.Fight(true) && Fixture.Advance() && Fixture.ReloadBoundary(*this))) return false;
    for (const FRunPartyMember& Source : Fixture.Run->GetPartyMembers())
    {
        TestTrue(TEXT("원본 잔액은 이자로 증가"), Source.Gold > Save->Party[Source.SlotIndex].Gold);
    }
    const int32 BeforeReward = Fixture.Run->GetPartyMembers()[0].Gold;
    if (!TestTrue(TEXT("퀘스트 승리 보상을 받고 다음 PvP 출발"), Fixture.Fight(true) && Fixture.Advance()
        && Fixture.Run->LeaveRunEncounter() && Fixture.ReloadBoundary(*this))) return false;
    const int32 AfterReward = Fixture.Run->GetPartyMembers()[0].Gold;
    TestTrue(TEXT("본인 퀘스트 보상으로 잔액 증가"), AfterReward > BeforeReward);
    const FPartySnapshot* Next = Fixture.Run->GetTargetRunState().FindPvpOpponent(3);
    if (!TestTrue(TEXT("다음 회차의 복제 상대"), Next && Next->Members.Num() == 4)) return false;
    TestEqual(TEXT("새 회차부터 보상 후 잔액 사용"), Next->Members[0].OpeningGold, AfterReward);
    TestEqual(TEXT("두 번째 사본도 새 잔액 사용"), Next->Members[2].OpeningGold, AfterReward);
    const FPartySnapshot* History = Fixture.Run->GetTargetRunState().FindPvpOpponent(1);
    return TestTrue(TEXT("보상 후에도 종료된 회차의 출발 잔액과 장비 유지"), History && SameTargetOpponentMembers(History->Members, Opponent->Members));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpSkillPriorityTest, "ProjectA.Run.Target.PvpMatch.SkillPriority", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpSkillPriorityTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("첫 마을에서 한 명으로 시작"), Fixture.InitializeEveryProfession(1))) return false;
    TStrongObjectPtr<URunSaveGame> Town(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestNotNull(TEXT("마을 저장"), Town.Get())) return false;
    FRunSkillPriority& Priority = Town->Party[0].SkillPriority;
    Priority.Mode = ERunSkillMode::Cycle;
    Priority.Order = {TEXT("Skill.Active.Sweep"), TEXT("Skill.Active.Shot")};
    if (!FRunCheckpointStorage::Save(Town.Get(), Fixture.Slot, Fixture.Error) || !Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error)) return false;
    if (!Fixture.Fight(true) || !Fixture.Advance()
        || !Fixture.Run->LeaveRunEncounter() || !Fixture.ReloadBoundary(*this)) return false;
    TestTrue(TEXT("장착하지 않은 스킬도 우선순위에 유지"), Fixture.Run->GetPartyMembers()[0].SkillPriority == Priority);
    const FPartySnapshot* Opponent = Fixture.Run->GetTargetRunState().FindPvpOpponent(1);
    if (!TestTrue(TEXT("저장된 복제 상대 네 명"), Opponent && Opponent->Members.Num() == 4)) return false;
    for (const FPartySnapshotMember& Member : Opponent->Members)
    {
        if (!TestTrue(TEXT("복제 상대마다 같은 순환 순서 유지"), Member.SkillPriority == Priority)) return false;
    }

    TStrongObjectPtr<URunSaveGame> Departed(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("출발 시점의 복제 상대 저장"), Departed.IsValid() && Departed->TargetRun.PvpMatch.Rounds.Num() == 1)) return false;
    TArray<FPartySnapshotMember>& Mirrors = Departed->TargetRun.PvpMatch.Rounds[0].Snapshot.Members;
    if (!TestEqual(TEXT("출발 저장의 상대 수"), Mirrors.Num(), 4)) return false;
    RunCheckpointTests::ExpectRejections(*this, 2);
    Mirrors.Last().SkillPriority.Order = {Priority.Order[1], Priority.Order[0]};
    if (!FRunCheckpointStorage::Save(Departed.Get(), Fixture.Slot, Fixture.Error)) return false;
    if (!RunCheckpointTests::CheckRejectedCheckpoint(*this, Fixture, TEXT("원본과 순서가 다른 복제 상대"))) return false;
    Priority.Order[1] = Priority.Order[0];
    if (!FRunCheckpointStorage::Save(Town.Get(), Fixture.Slot, Fixture.Error)) return false;
    return RunCheckpointTests::CheckRejectedCheckpoint(*this, Fixture, TEXT("중복된 스킬 우선순위"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpEquippedOnlyTest, "ProjectA.Run.Target.PvpMatch.EquippedCopiesOnly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpEquippedOnlyTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!Fixture.InitializeEveryProfession()) return false;
    TArray<FRunPartyMember> Party = Fixture.Run->GetPartyMembers();
    for (FRunPartyMember& Member : Party) Member.CurrentHP = 0.f;
    FRunPartyMember& Rogue = Party.Last();
    Rogue.CurrentHP = 17.f;
    Rogue.CurrentMP = 0.f;
    TArray<FRunItemDefinition> Items;
    if (!RunItemShopCatalog::Load(Items, Fixture.Error)) return false;
    const FRunItemDefinition* Mask = Items.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Armor_Head_Green_Plague"); });
    if (!TestNotNull(TEXT("역병 의사의 가면"), Mask)) return false;
    FRunEquipmentCommand Command;
    Command.CharacterId = Rogue.CharacterId;
    Command.ItemIndex = Rogue.Items.Add(*Mask);
    Command.ExpectedRevision = Rogue.Equipment.Revision;
    Command.TargetSlot = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"));

    FRunTargetState Unworn = Fixture.Run->GetTargetRunState();
    if (!TestTrue(TEXT("가방에만 있는 상태로 출발"), RunPvpMatch::Assign(Unworn, 1, {}, Party, *Fixture.Run->PartyDefinition, Fixture.Error))) return false;
    const TArray<FPartySnapshotMember>& Survivors = Unworn.PvpMatch.Rounds[0].Snapshot.Members;
    if (!TestEqual(TEXT("생존자 한 명으로도 상대 4명 편성"), Survivors.Num(), 4)) return false;
    for (int32 Index = 0; Index < Survivors.Num(); ++Index)
    {
        TestEqual(TEXT("고유 상대 위치"), Survivors[Index].FormationSlot, Index);
        TestEqual(TEXT("생존한 원본 슬롯"), Survivors[Index].GetMirrorSourceSlot(), Rogue.SlotIndex);
        TestEqual(TEXT("생존자의 직업"), Survivors[Index].ClassId, Rogue.ClassId);
    }
    TestEqual(TEXT("부상 유지"), Survivors[0].Stats.CurrentHP, Rogue.CurrentHP);
    TestEqual(TEXT("소진한 마나 유지"), Survivors[0].Stats.CurrentMP, 0);
    TestFalse(TEXT("가방에 든 가면 제외"), Survivors[0].EquipmentIds.Contains(Mask->ItemId));

    FRunTargetState Worn = Fixture.Run->GetTargetRunState();
    if (!TestTrue(TEXT("가면 장착"), RunEquipmentRules::Apply(Rogue, Command, Fixture.Error))) return false;
    if (!TestTrue(TEXT("가면을 장착하고 출발"), RunPvpMatch::Assign(Worn, 1, {}, Party, *Fixture.Run->PartyDefinition, Fixture.Error))) return false;
    const FPartySnapshotMember& Opponent = Worn.PvpMatch.Rounds[0].Snapshot.Members[0];
    const int32 Slot = Opponent.EquipmentSlots.IndexOfByKey(Command.TargetSlot);
    TestTrue(TEXT("장착한 가면만 머리 슬롯에 반영"), Opponent.EquipmentIds.IsValidIndex(Slot) && Opponent.EquipmentIds[Slot] == Mask->ItemId);
    FProfessionDefinition Profession;
    if (!URunStateSubsystem::ResolveProfessionAt(*Fixture.Run->PartyDefinition, Worn, 1, Rogue, Profession, Fixture.Error)) return false;
    TestEqual(TEXT("가면의 최대 체력 옵션을 한 번만 적용"), Opponent.Stats.MaxHP, Profession.MaxHP);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpRoundResultTest, "ProjectA.Run.Target.PvpMatch.RoundResults", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpRoundResultTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("The Run reaches the town before its first PvP"), ReachTargetFirstPvpTown(Fixture))) return false;
    TestTrue(TEXT("Round numbers start at one"), Fixture.Run->GetPvpRoundResult(0) == ERunPvpRoundResult::Pending);
    TestTrue(TEXT("A round is pending before its battle"), Fixture.Run->GetPvpRoundResult(1) == ERunPvpRoundResult::Pending);

    // A PvP passed with a life is a lost round, and it stays lost while later rounds are fought.
    // 목숨을 써서 넘긴 PvP는 패배한 회차이며 이후 회차를 치르는 동안에도 패배로 남습니다.
    if (!TestTrue(TEXT("The first PvP is lost"), Fixture.Fight(false) && Fixture.Run->GetPhase() == ERunPhase::Result)) return false;
    TestTrue(TEXT("A PvP passed with a life is a lost round"), Fixture.Run->GetPvpRoundResult(1) == ERunPvpRoundResult::Lost);
    TestTrue(TEXT("The round after it is pending"), Fixture.Run->GetPvpRoundResult(2) == ERunPvpRoundResult::Pending);
    if (!TestTrue(TEXT("The second tier's PvE is won"), Fixture.Advance() && Fixture.Fight(true))) return false;
    if (!TestTrue(TEXT("The second tier's PvP is won"), Fixture.Advance() && Fixture.Fight(true))) return false;
    if (!Fixture.ReloadBoundary(*this)) return false;
    TestTrue(TEXT("The lost round stays lost"), Fixture.Run->GetPvpRoundResult(1) == ERunPvpRoundResult::Lost);
    TestTrue(TEXT("The won round is recorded as won"), Fixture.Run->GetPvpRoundResult(2) == ERunPvpRoundResult::Won);
    TestTrue(TEXT("A round not fought yet is pending"), Fixture.Run->GetPvpRoundResult(3) == ERunPvpRoundResult::Pending);

    // The wipe that ends the Run loses the round it happened in.
    // Run을 끝낸 전멸은 그 전멸이 일어난 회차의 패배입니다.
    if (!TestTrue(TEXT("The third tier's PvE spends the second life"), Fixture.Advance() && Fixture.Fight(false))) return false;
    if (!TestTrue(TEXT("The third PvP is lost with the last life"), Fixture.Advance() && Fixture.Fight(false))) return false;
    TestTrue(TEXT("The wipe ends the Run"), Fixture.Run->GetPhase() == ERunPhase::Defeat);
    TestEqual(TEXT("The ended Run keeps the round it lost"), Fixture.Run->GetTargetRunState().PvpMatch.Rounds.Num(), 3);
    TestTrue(TEXT("The round the Run ended in is lost"), Fixture.Run->GetPvpRoundResult(3) == ERunPvpRoundResult::Lost);
    TestTrue(TEXT("The ending leaves the first round lost"), Fixture.Run->GetPvpRoundResult(1) == ERunPvpRoundResult::Lost);
    TestTrue(TEXT("The ending leaves the second round won"), Fixture.Run->GetPvpRoundResult(2) == ERunPvpRoundResult::Won);
    TestTrue(TEXT("No round follows the ended Run"), Fixture.Run->GetPvpRoundResult(4) == ERunPvpRoundResult::Pending);

    // A wipe in a PvE ends the Run between rounds, so it loses no PvP round.
    // PvE에서의 전멸은 회차 사이에서 Run을 끝내므로 PvP 회차를 패배로 만들지 않습니다.
    FTargetRunTransactionFixture PveWipe;
    if (!TestTrue(TEXT("A second Run reaches the town before its first PvP"), ReachTargetFirstPvpTown(PveWipe))) return false;
    if (!TestTrue(TEXT("It loses the first PvP and the next PvE"), PveWipe.Fight(false) && PveWipe.Advance() && PveWipe.Fight(false) && PveWipe.Advance())) return false;
    if (!TestTrue(TEXT("It wins the second PvP and loses its last life in the third PvE"), PveWipe.Fight(true) && PveWipe.Advance() && PveWipe.Fight(false))) return false;
    TestTrue(TEXT("The PvE wipe ends the Run"), PveWipe.Run->GetPhase() == ERunPhase::Defeat);
    TestEqual(TEXT("Only the fought rounds are recorded"), PveWipe.Run->GetTargetRunState().PvpMatch.Rounds.Num(), 2);
    TestTrue(TEXT("The passed PvP stays a lost round"), PveWipe.Run->GetPvpRoundResult(1) == ERunPvpRoundResult::Lost);
    TestTrue(TEXT("The round the party never set out for is pending"), PveWipe.Run->GetPvpRoundResult(3) == ERunPvpRoundResult::Pending);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpMatchPublishedTest, "ProjectA.Run.Target.PvpMatch.PublishedOpponentSaved", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpMatchPublishedTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("The Run reaches the town before its first PvP"), ReachTargetFirstPvpTown(Fixture))) return false;
    const FRunTargetState Start = Fixture.Run->GetTargetRunState();
    // Published at both stages under one ID, so only having met it can keep it out of the second round.
    // 두 회차에 같은 ID로 게시해 두 번째 회차에서 빠질 이유가 이미 만났다는 것뿐이게 합니다.
    const int32 PublishedRating = GetTargetNearRating(Start.PvpMatch);
    FPartySnapshotCandidate FirstStage;
    FPartySnapshotCandidate SecondStage;
    const bool bFirstBuilt = MakeTargetPublishedOpponent(Start, TEXT("PublishedRival"), 1, PublishedRating, FirstStage);
    const bool bSecondBuilt = MakeTargetPublishedOpponent(Start, TEXT("PublishedRival"), 2, PublishedRating, SecondStage);
    if (!TestTrue(TEXT("Publishable opponents build for both stages"), bFirstBuilt && bSecondBuilt)) return false;
    const TArray<FPartySnapshotCandidate> Pool = {FirstStage, SecondStage};
    Fixture.Run->SetLocalSnapshotCandidates(Pool);

    if (!TestTrue(TEXT("Leaving the town matches the first round"), Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetTargetRunState().PvpMatch.Rounds.Num() == 1)) return false;
    const FPartySnapshotMatch First = Fixture.Run->GetTargetRunState().PvpMatch.Rounds[0];
    TestFalse(TEXT("같은 회차의 게시 상대 우선"), First.IsPartyMirror());
    TestEqual(TEXT("The round records the published rating"), First.Rating, PublishedRating);
    TestTrue(TEXT("The round keeps a value copy of the published party"), SnapshotTests::SameSnapshot(First.Snapshot, FirstStage.Snapshot));
    TestTrue(TEXT("The board previews the published party"), SameTargetOpponentMembers(Fixture.View().SnapshotOpponentMembers, FirstStage.Snapshot.Members));

    // The opponent is saved with the Run, so a fresh subsystem with an empty pool meets the same one.
    // 상대는 Run과 함께 저장하므로 후보가 없는 새 서브시스템도 같은 상대를 만납니다.
    if (!TestTrue(TEXT("The matched published opponent reloads without its pool"), Fixture.ReloadBoundary(*this))) return false;
    TestTrue(TEXT("The reloaded round is the same published party"), SnapshotTests::SameSnapshot(Fixture.Run->GetTargetRunState().PvpMatch.Rounds[0].Snapshot, FirstStage.Snapshot));

    Fixture.Run->SetLocalSnapshotCandidates(Pool);
    if (!TestTrue(TEXT("The first PvP is won"), Fixture.Fight(true) && Fixture.Advance())) return false;
    if (!TestTrue(TEXT("The second PvE is won"), Fixture.Fight(true) && Fixture.Advance())) return false;
    if (!TestTrue(TEXT("The party leaves the town before the second PvP"), Fixture.Run->LeaveRunEncounter() && Fixture.ReloadBoundary(*this))) return false;
    const TArray<FPartySnapshotMatch>& Rounds = Fixture.Run->GetTargetRunState().PvpMatch.Rounds;
    if (!TestEqual(TEXT("Two rounds are recorded"), Rounds.Num(), 2)) return false;
    TestTrue(TEXT("A published Snapshot already met in this Run is not matched again"), Rounds[1].IsPartyMirror());
    TestEqual(TEXT("두 번째 출발의 파티를 복제한다"), Rounds[1].Snapshot.SnapshotId, FName(TEXT("PartyMirror_02")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpMatchAssignTest, "ProjectA.Run.Target.PvpMatch.AssignRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpMatchAssignTest::RunTest(const FString& Parameters)
{
    FRunTargetState Start;
    FText Error;
    if (!TestTrue(TEXT("A new native target state builds with its matching policy"), MakeTargetMatchState(Start, Error))) return false;
    const int32 NearRating = GetTargetNearRating(Start.PvpMatch);
    FPartySnapshotCandidate Rival;
    FPartySnapshotCandidate LaterRival;
    FPartySnapshotCandidate OtherRival;
    const bool bRivalBuilt = MakeTargetPublishedOpponent(Start, TEXT("PublishedRival"), 1, NearRating, Rival);
    const bool bLaterBuilt = MakeTargetPublishedOpponent(Start, TEXT("PublishedRival"), 2, NearRating, LaterRival) && MakeTargetPublishedOpponent(Start, TEXT("OtherRival"), 2, NearRating, OtherRival);
    if (!TestTrue(TEXT("Publishable opponents build"), bRivalBuilt && bLaterBuilt)) return false;

    FTargetRunTransactionFixture Fixture;
    if (!Fixture.InitializeEveryProfession()) return false;
    const auto Assign = [&Fixture, &Error](FRunTargetState& Target, int32 Index, const TArray<FPartySnapshotCandidate>& Pool)
    {
        return RunPvpMatch::Assign(Target, Index, Pool, Fixture.Run->GetPartyMembers(), *Fixture.Run->PartyDefinition, Error);
    };

    // Only the next unmatched Snapshot battle is matched; anything else leaves the state as it was.
    // 아직 배정하지 않은 바로 다음 Snapshot 전투만 배정하며 그 밖에는 상태를 그대로 둡니다.
    FRunTargetState State = Start;
    TestTrue(TEXT("A PvE battle needs no opponent"), Assign(State, 0, {Rival}) && SameTargetRunState(State, Start));
    TestFalse(TEXT("A round cannot be matched before the rounds ahead of it"), Assign(State, 3, {}));
    TestTrue(TEXT("A rejected round reports why and changes nothing"), !Error.IsEmpty() && SameTargetRunState(State, Start));
    if (!TestTrue(TEXT("The first round is matched"), Assign(State, 1, {}) && State.PvpMatch.Rounds.Num() == 1)) return false;
    TestTrue(TEXT("A successful match clears the error"), Error.IsEmpty());
    const FRunTargetState Matched = State;
    TestTrue(TEXT("A matched round is never matched again"), Assign(State, 1, {Rival}) && SameTargetRunState(State, Matched));

    // A Run meets a published Snapshot once; another one published at the same stage is still matched.
    // Run은 게시 Snapshot을 한 번만 만나며 같은 회차에 게시된 다른 Snapshot은 그대로 매칭합니다.
    FRunTargetState Met = Start;
    if (!TestTrue(TEXT("The published opponent is matched for the first round"), Assign(Met, 1, {Rival}) && Met.PvpMatch.Rounds.Num() == 1)) return false;
    TestFalse(TEXT("The first round met the published opponent"), Met.PvpMatch.Rounds[0].IsPartyMirror());
    FRunTargetState MetAgain = Met;
    const bool bMetAgainMatched = Assign(MetAgain, 3, {LaterRival}) && MetAgain.PvpMatch.Rounds.Num() == 2;
    if (!TestTrue(TEXT("The second round is matched from a pool holding only the met opponent"), bMetAgainMatched)) return false;
    TestTrue(TEXT("이미 만난 상대 대신 출전 파티를 복제한다"), MetAgain.PvpMatch.Rounds[1].IsPartyMirror());
    FRunTargetState MetOther = Met;
    const bool bMetOtherMatched = Assign(MetOther, 3, {LaterRival, OtherRival}) && MetOther.PvpMatch.Rounds.Num() == 2;
    if (!TestTrue(TEXT("The second round is matched from a pool holding another opponent too"), bMetOtherMatched)) return false;
    TestEqual(TEXT("The opponent not met before is matched"), MetOther.PvpMatch.Rounds[1].Snapshot.SnapshotId, FName(TEXT("OtherRival")));

    // The draw comes from the Run's own seed and the round, so repeating a departure meets the same opponent.
    // 추첨은 Run의 시드와 회차에서 나오므로 같은 출발을 반복하면 같은 상대를 만납니다.
    FPartySnapshotCandidate SecondRival = Rival;
    SecondRival.Snapshot.SnapshotId = TEXT("SecondRival");
    const TArray<FPartySnapshotCandidate> Pair = {Rival, SecondRival};
    FRunTargetState FirstDraw = Start;
    FRunTargetState SecondDraw = Start;
    const bool bBothDrawn = Assign(FirstDraw, 1, Pair) && Assign(SecondDraw, 1, Pair);
    TestTrue(TEXT("The same Run, round and pool draw the same opponent"), bBothDrawn && SameTargetRunState(FirstDraw, SecondDraw));

    FRunTargetState Rated = Start;
    Rated.PvpMatch.Rating = 1500;
    if (!TestTrue(TEXT("평점이 높은 Run의 첫 회차"), Assign(Rated, 1, {}) && Rated.PvpMatch.Rounds.Num() == 1)) return false;
    const FPartySnapshotMatch& Raised = Rated.PvpMatch.Rounds[0];
    TestEqual(TEXT("상대 평점은 Run과 같다"), Raised.Rating, 1500);
    TestTrue(TEXT("평점이 높아도 장비와 능력치는 변하지 않는다"), SnapshotTests::SameSnapshot(Matched.PvpMatch.Rounds[0].Snapshot, Raised.Snapshot));

    // Content a new opponent brings is frozen when the Run first meets it.
    // 새 상대가 가져온 콘텐츠는 Run이 처음 만날 때 고정합니다.
    FRunTargetState Unfrozen = Start;
    Unfrozen.SnapshotSkills.Remove(TEXT("DefaultAttack"));
    Unfrozen.SnapshotClasses.Remove(TEXT("Warrior"));
    if (!TestTrue(TEXT("A round is matched for a Run that has not frozen the opponent's content"), Assign(Unfrozen, 1, {Rival}))) return false;
    TestTrue(TEXT("The opponent's skills are frozen with the round"), Unfrozen.SnapshotSkills.Contains(TEXT("DefaultAttack")));
    TestTrue(TEXT("The opponent's classes are frozen with the round"), Unfrozen.SnapshotClasses.OrderIndependentCompareEqual(Start.SnapshotClasses));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpMatchPolicyTest, "ProjectA.Run.Target.PvpMatch.PolicyAndLegacyRuns", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpMatchPolicyTest::RunTest(const FString& Parameters)
{
    FRunTargetState Start;
    FText Error;
    if (!TestTrue(TEXT("A new native target state builds with its matching policy"), MakeTargetMatchState(Start, Error))) return false;
    FPartySnapshotCandidate Rival;
    if (!TestTrue(TEXT("A publishable opponent builds"), MakeTargetPublishedOpponent(Start, TEXT("PublishedRival"), 1, GetTargetNearRating(Start.PvpMatch), Rival))) return false;

    // A Run that predates matching has no policy and keeps the opponents frozen in its groups, also on tiers a lost PvP added.
    // 매칭 이전 Run은 정책이 없으며 진 PvP로 늘어난 구간에서도 묶음에 고정한 상대를 유지합니다.
    FRunTargetState Legacy = Start;
    Legacy.PvpMatch = FRunPvpMatchState();
    Legacy.LevelDesign.SnapshotMirrorVersion = 1;
    AddFrozenTestOpponents(Legacy);
    const FRunTargetState LegacyBefore = Legacy;
    const bool bLegacy = RunPvpMatch::Assign(Legacy, 1, {Rival}, {}, *GetDefault<UPartyDefinitionDataAsset>(), Error);
    TestTrue(TEXT("매칭 정책이 없으면 상대 배정 생략"), bLegacy && SameTargetRunState(Legacy, LegacyBefore));
    TestTrue(TEXT("It fights the opponent frozen in its first group"), Legacy.FindPvpOpponent(1) == &Legacy.Groups[0].Opponent);
    TestTrue(TEXT("A tier past its groups repeats the last group's opponent"), Legacy.FindPvpOpponent(21) == &Legacy.Groups.Last().Opponent);
    TestTrue(TEXT("A PvE battle has no opponent in either kind of Run"), Legacy.FindPvpOpponent(0) == nullptr && Start.FindPvpOpponent(0) == nullptr);
    TestTrue(TEXT("A matching Run has no opponent before the round is matched"), Start.FindPvpOpponent(1) == nullptr);

    // The policy is frozen once, with valid numbers, and only into a Run whose opponents mirror the party.
    // 정책은 올바른 수치로 한 번만 고정하며 상대가 파티를 따르는 Run에만 고정합니다.
    FRunTargetState Frozen = Legacy;
    if (!TestTrue(TEXT("The policy loads into a Run that has none"), RunPvpMatch::LoadFromRules(SnapshotTests::MakeMatchRules(), 1234, Frozen, Error))) return false;
    TestEqual(TEXT("The loaded policy matches per round"), Frozen.PvpMatch.SchemaVersion, 1);
    TestEqual(TEXT("The loaded policy keeps the given rating"), Frozen.PvpMatch.Rating, 1234);
    const FRunTargetState FrozenBefore = Frozen;
    TestFalse(TEXT("A frozen policy is never replaced"), RunPvpMatch::LoadFromRules(SnapshotTests::MakeMatchRules(), 1000, Frozen, Error));
    TestTrue(TEXT("The rejected replacement changes nothing"), !Error.IsEmpty() && SameTargetRunState(Frozen, FrozenBefore));
    FPartySnapshotMatchRules Broken = SnapshotTests::MakeMatchRules();
    Broken.RatingBands[0].Weight = -1.f;
    FRunTargetState Rejected = Legacy;
    TestFalse(TEXT("Invalid matching numbers are rejected"), RunPvpMatch::LoadFromRules(Broken, 1000, Rejected, Error));
    TestTrue(TEXT("The rejected numbers change nothing"), SameTargetRunState(Rejected, Legacy));
    FRunTargetState Unmirrored = Legacy;
    Unmirrored.LevelDesign.SnapshotMirrorVersion = 0;
    TestFalse(TEXT("A Run whose opponents do not mirror the party keeps its group opponents"), RunPvpMatch::LoadFromRules(SnapshotTests::MakeMatchRules(), 1000, Unmirrored, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPvpMatchSaveTest, "ProjectA.Run.Target.PvpMatch.SavedRoundsFollowProgress", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPvpMatchSaveTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("The Run reaches the town before its first PvP"), ReachTargetFirstPvpTown(Fixture))) return false;
    TStrongObjectPtr<URunSaveGame> Town(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("The town save holds no round yet"), Town.IsValid() && Town->TargetRun.PvpMatch.Rounds.IsEmpty())) return false;
    if (!TestTrue(TEXT("Leaving the town saves the matched round"), Fixture.Run->LeaveRunEncounter() && Fixture.ReloadBoundary(*this))) return false;
    TStrongObjectPtr<URunSaveGame> Valid(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("The board save holds exactly the departed round"), Valid.IsValid() && Valid->TargetRun.PvpMatch.Rounds.Num() == 1)) return false;

    // Saved rounds must follow the progress exactly and stay spawnable from the catalog.
    // 저장된 회차는 진행 상태를 정확히 따르고 카탈로그로 생성할 수 있어야 합니다.
    const TCHAR* Cases[] =
    {
        TEXT("the departed round is missing"),
        TEXT("a round nobody set out for is recorded"),
        TEXT("a round is matched at another stage"),
        TEXT("the matching numbers are invalid"),
        TEXT("the opponent's class is unknown to the catalog"),
        TEXT("a Run without the policy still holds rounds"),
        TEXT("the policy version is unknown"),
        TEXT("a round is recorded while the party is still in town")
    };
    RunCheckpointTests::ExpectRejections(*this, UE_ARRAY_COUNT(Cases) + 1);
    for (int32 Case = 0; Case < UE_ARRAY_COUNT(Cases); ++Case)
    {
        TStrongObjectPtr<URunSaveGame> Invalid(DuplicateObject<URunSaveGame>(Case == 7 ? Town.Get() : Valid.Get(), GetTransientPackage()));
        FRunPvpMatchState& Match = Invalid->TargetRun.PvpMatch;
        if (Case == 0) Match.Rounds.Reset();
        else if (Case == 1) Match.Rounds.Add(FPartySnapshotMatch(Match.Rounds[0]));
        else if (Case == 2) Match.Rounds[0].ProgressStage = 2;
        else if (Case == 3) Match.Rules.RatingBands.AddDefaulted_GetRef().Weight = -1.f;
        else if (Case == 4) Match.Rounds[0].Snapshot.Members[0].ClassId = TEXT("UnknownClass");
        else if (Case == 5) Match.SchemaVersion = 0;
        else if (Case == 6) Match.SchemaVersion = 2;
        else Match.Rounds = Valid->TargetRun.PvpMatch.Rounds;
        if (!TestTrue(TEXT("A malformed disposable match fixture can be serialized for the loader"), FRunCheckpointStorage::Save(Invalid.Get(), Fixture.Slot, Fixture.Error))) return false;
        if (!RunCheckpointTests::CheckRejectedCheckpoint(*this, Fixture, Cases[Case])) return false;
        TestTrue(TEXT("잘못된 상대 기록을 거절한 뒤 현재 여정 보존"), SameTargetTransactionState(*Valid.Get(), *Fixture.Run.Get()));
    }
    if (!TestTrue(TEXT("Restoring the valid save allows a fresh reload"), FRunCheckpointStorage::Save(Valid.Get(), Fixture.Slot, Fixture.Error) && Fixture.ReloadBoundary(*this))) return false;

    // A finished round is kept as a record, and a record that is no longer a party is rejected too.
    // 끝난 회차는 기록으로 남으며 더는 파티가 아닌 기록도 거절합니다.
    if (!TestTrue(TEXT("The first PvP is won and its result reloads"), Fixture.Fight(true) && Fixture.ReloadBoundary(*this))) return false;
    TStrongObjectPtr<URunSaveGame> Fought(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("The result save keeps the fought round"), Fought.IsValid() && Fought->TargetRun.PvpMatch.Rounds.Num() == 1)) return false;
    TStrongObjectPtr<URunSaveGame> Emptied(DuplicateObject<URunSaveGame>(Fought.Get(), GetTransientPackage()));
    Emptied->TargetRun.PvpMatch.Rounds[0].Snapshot.Members.Reset();
    if (!TestTrue(TEXT("A fought round without its party can be serialized for the loader"), FRunCheckpointStorage::Save(Emptied.Get(), Fixture.Slot, Fixture.Error))) return false;
    if (!RunCheckpointTests::CheckRejectedCheckpoint(*this, Fixture, TEXT("파티가 비어 있는 종료 회차"))) return false;
    TestTrue(TEXT("The rejected record preserves the active Run"), SameTargetTransactionState(*Fought.Get(), *Fixture.Run.Get()));

    // Reload a pending generated opponent and a Run that predates per-round matching.
    // 전투 전에 저장한 자동 생성 상대와 회차별 매칭 도입 전 Run을 각각 불러옵니다.
    for (const bool bMatched : {false, true})
    {
        TStrongObjectPtr<URunSaveGame> Legacy(DuplicateObject<URunSaveGame>(Valid.Get(), GetTransientPackage()));
        Legacy->TargetRun.LevelDesign.SnapshotMirrorVersion = 1;
        AddFrozenTestOpponents(Legacy->TargetRun);
        if (bMatched)
        {
            FPartySnapshotMatch& Previous = Legacy->TargetRun.PvpMatch.Rounds[0];
            Previous.Snapshot = Legacy->TargetRun.Groups[0].Opponent;
            Previous.Snapshot.Members[0].EquipmentIds.Add(TEXT("Armor_Head_Green_Plague"));
            Previous.bDummy = true;
        }
        else Legacy->TargetRun.PvpMatch = FRunPvpMatchState();
        if (!FRunCheckpointStorage::Save(Legacy.Get(), Fixture.Slot, Fixture.Error) || !Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error)) return false;
        const FPartySnapshot* Opponent = Fixture.Run->GetTargetRunState().FindPvpOpponent(1);
        TestTrue(TEXT("저장된 방독면 상대를 현재 파티로 교체"), Opponent && SnapshotTests::SameSnapshot(*Opponent, Valid->TargetRun.PvpMatch.Rounds[0].Snapshot));
    }
    return true;
}

namespace
{
    // Matches against opponents of equal rating.
    // 같은 평점의 상대와 치른 판들입니다.
    TArray<FPlayerRatedMatch> MakeTargetRatedMatches(int32 OpponentRating, int32 Wins, int32 Losses)
    {
        TArray<FPlayerRatedMatch> Matches;
        for (int32 Index = 0; Index < Wins + Losses; ++Index)
        {
            FPlayerRatedMatch& Match = Matches.AddDefaulted_GetRef();
            Match.OpponentRating = OpponentRating;
            Match.bWon = Index < Wins;
        }
        return Matches;
    }

    FPlayerRankTier MakeTargetRankTier(const TCHAR* Name, int32 MinRating)
    {
        FPlayerRankTier Tier;
        Tier.Name = FText::FromString(Name);
        Tier.MinRating = MinRating;
        return Tier;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunRatingRulesTest, "ProjectA.Run.Rating.RulesAndRanks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunRatingRulesTest::RunTest(const FString& Parameters)
{
    const FPlayerRatingRules& Settings = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
    if (!TestTrue(TEXT("The project rating rules are valid"), Settings.IsValid())) return false;
    TestEqual(TEXT("Seven tiers: iron to legend"), Settings.Tiers.Num(), 7);
    TestEqual(TEXT("Every tier below legend has five divisions"), Settings.DivisionCount, 5);
    TestEqual(TEXT("The last tier has no division"), Settings.GetRank(FPlayerRatingRules::MaxRating).Division, 0);
    TestEqual(TEXT("A new profile starts in the lowest tier"), Settings.GetRank(Settings.InitialRating).TierIndex, 0);
    TestEqual(TEXT("A new profile starts in the lowest division"), Settings.GetRank(Settings.InitialRating).Division, Settings.DivisionCount);

    // Hand-made numbers keep the formula checks independent of the provisional settings.
    // 직접 만든 수치로 계산식 검증이 임시 설정값에 의존하지 않게 합니다.
    FPlayerRatingRules Rules;
    Rules.InitialRating = 100;
    Rules.MatchFactor = 32.0f;
    Rules.RatingScale = 400.0f;
    Rules.DivisionCount = 5;
    Rules.Tiers = {MakeTargetRankTier(TEXT("A"), 0), MakeTargetRankTier(TEXT("B"), 100), MakeTargetRankTier(TEXT("C"), 200)};
    if (!TestTrue(TEXT("The hand-made rules are valid"), Rules.IsValid())) return false;

    TestTrue(TEXT("An even win moves half the factor up"), FMath::IsNearlyEqual(Rules.GetMatchDelta(1000, 1000, true), 16.0));
    TestTrue(TEXT("An even loss moves half the factor down"), FMath::IsNearlyEqual(Rules.GetMatchDelta(1000, 1000, false), -16.0));
    TestTrue(TEXT("Beating a stronger opponent gains more"), Rules.GetMatchDelta(1000, 1400, true) > 16.0);
    TestTrue(TEXT("Losing to a stronger opponent costs less"), Rules.GetMatchDelta(1000, 1400, false) > -16.0);
    TestTrue(TEXT("A ten-times favourite gains one eleventh of the factor"), FMath::IsNearlyEqual(Rules.GetMatchDelta(1400, 1000, true), 32.0 / 11.0));
    TestEqual(TEXT("A Run sums its matches"), Rules.GetRunDelta(1000, MakeTargetRatedMatches(1000, 3, 1)), 32);
    TestEqual(TEXT("An even split changes nothing"), Rules.GetRunDelta(1000, MakeTargetRatedMatches(1000, 2, 2)), 0);
    TestEqual(TEXT("A Run without a finished PvP changes nothing"), Rules.GetRunDelta(1000, {}), 0);
    TestEqual(TEXT("The sum is rounded once"), Rules.GetRunDelta(1400, MakeTargetRatedMatches(1000, 2, 0)), 6);

    TestEqual(TEXT("The floor is the lowest division"), Rules.GetRank(0).Division, 5);
    TestEqual(TEXT("A division lasts its whole step"), Rules.GetRank(19).Division, 5);
    TestEqual(TEXT("The next step is the next division"), Rules.GetRank(20).Division, 4);
    TestEqual(TEXT("The top of a tier is division one"), Rules.GetRank(99).Division, 1);
    TestEqual(TEXT("The next tier starts at its own floor"), Rules.GetRank(100).TierIndex, 1);
    TestEqual(TEXT("A new tier starts in its lowest division"), Rules.GetRank(100).Division, 5);
    TestEqual(TEXT("The last tier is reached at its floor"), Rules.GetRank(200).TierIndex, 2);
    TestEqual(TEXT("The last tier is ranked by standing, not division"), Rules.GetRank(5000).Division, 0);
    TestEqual(TEXT("최고 계급은 진입 점수를 유지한다"), Rules.GetRank(5000).MinRating, 200);
    TestEqual(TEXT("최고 계급에는 다음 승급 목표가 없다"), Rules.GetRank(5000).NextRating, INDEX_NONE);
    FPlayerRatingRules Uneven = Rules;
    Uneven.Tiers[1].MinRating = 103;
    for (int32 Score = 0; Score < 200; ++Score)
    {
        const FPlayerRank Rank = Uneven.GetRank(Score);
        if (!TestTrue(TEXT("진행 막대의 점수 범위가 현재 등급을 포함한다"), Rank.MinRating <= Score && Score < Rank.NextRating)) return false;
        const FText Label = Uneven.GetRankText(Score);
        TestTrue(TEXT("등급 시작점이 현재 등급이다"), Label.EqualTo(Uneven.GetRankText(Rank.MinRating)));
        TestTrue(TEXT("승급 직전까지 같은 등급이다"), Label.EqualTo(Uneven.GetRankText(Rank.NextRating - 1)));
        TestFalse(TEXT("목표 점수에서 계급이나 등급이 바뀐다"), Label.EqualTo(Uneven.GetRankText(Rank.NextRating)));
    }
    TestEqual(TEXT("A rating below the floor reads as the lowest rank"), Rules.GetRank(-5).Division, 5);
    TestEqual(TEXT("A division is written as a numeral"), Rules.GetRankText(20).ToString(), FString(TEXT("A IV")));
    TestEqual(TEXT("The last tier is written by name only"), Rules.GetRankText(200).ToString(), FString(TEXT("C")));
    TestEqual(TEXT("A rating is clamped to the floor"), Rules.ClampRating(-40), 0);
    TestEqual(TEXT("A rating is clamped to the sanity bound"), Rules.ClampRating(static_cast<int64>(FPlayerRatingRules::MaxRating) + 1), FPlayerRatingRules::MaxRating);

    FPlayerRatingRules Narrow = Rules;
    Narrow.Tiers[1].MinRating = 4;
    TestFalse(TEXT("A tier narrower than its divisions is rejected"), Narrow.IsValid());
    FPlayerRatingRules Empty = Rules;
    Empty.Tiers.Reset();
    TestFalse(TEXT("Rules without tiers are rejected"), Empty.IsValid());
    FPlayerRatingRules LowStart = Rules;
    LowStart.Tiers[0].MinRating = 150;
    TestFalse(TEXT("Tiers out of order are rejected"), LowStart.IsValid());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunRatingProfileTest, "ProjectA.Run.Rating.ProfileSettlesEachRunOnce", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunRatingProfileTest::RunTest(const FString& Parameters)
{
    const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
    const FString Slot = TEXT("RatingProfileTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(Slot, 0); };
    FPlayerRatingProfile Profile;
    FText Error;

    if (!TestTrue(TEXT("A missing file is a new profile"), PlayerRatingProfile::Load(Slot, Rules, Profile, Error))) return false;
    TestEqual(TEXT("A new profile starts at the initial rating"), Profile.Rating, Rules.InitialRating);
    TestFalse(TEXT("Reading a new profile writes nothing"), UGameplayStatics::DoesSaveGameExist(Slot, 0));

    const FGuid FirstRun = FGuid::NewGuid();
    if (!TestTrue(TEXT("The first Run settles"), PlayerRatingProfile::Settle(Slot, Rules, FirstRun, 30, Profile, Error))) return false;
    TestEqual(TEXT("The change is applied"), Profile.Rating, Rules.InitialRating + 30);
    TestEqual(TEXT("The settlement keeps the rating before it"), Profile.LastBefore, Rules.InitialRating);
    TestEqual(TEXT("The settlement keeps the rating after it"), Profile.LastAfter, Rules.InitialRating + 30);
    TestTrue(TEXT("The settlement names its Run"), Profile.LastRunId == FirstRun);

    if (!TestTrue(TEXT("Settling the same Run again succeeds"), PlayerRatingProfile::Settle(Slot, Rules, FirstRun, -500, Profile, Error))) return false;
    TestEqual(TEXT("A Run is applied once"), Profile.Rating, Rules.InitialRating + 30);
    FPlayerRatingProfile Reloaded;
    if (!TestTrue(TEXT("The saved profile loads"), PlayerRatingProfile::Load(Slot, Rules, Reloaded, Error))) return false;
    TestEqual(TEXT("The saved rating is the applied one"), Reloaded.Rating, Rules.InitialRating + 30);
    TestTrue(TEXT("The saved profile remembers the Run"), Reloaded.SettledRuns.Contains(FirstRun));

#if PLATFORM_WINDOWS
    const FGuid RetryRun = FGuid::NewGuid();
    const FString Path = FRunCheckpointStorage::GetSlotPath(Slot);
    TArray<uint8> BeforeRetry;
    TArray<uint8> AfterRetry;
    if (!TestTrue(TEXT("정산 전 프로필 읽기"), FFileHelper::LoadFileToArray(BeforeRetry, *Path))) return false;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("파일 교체 실패 시 평점 정산 실패"), PlayerRatingProfile::Settle(Slot, Rules, RetryRun, 10, Profile, Error));
    TestTrue(TEXT("기존 프로필 파일 보존"), FFileHelper::LoadFileToArray(AfterRetry, *Path) && BeforeRetry == AfterRetry);
    TestTrue(TEXT("정산 재시도"), PlayerRatingProfile::Settle(Slot, Rules, RetryRun, 10, Profile, Error));
    TestTrue(TEXT("이미 처리된 정산 재요청"), PlayerRatingProfile::Settle(Slot, Rules, RetryRun, 10, Profile, Error));
    TestEqual(TEXT("재시도 후 한 번만 반영"), Profile.Rating, Rules.InitialRating + 40);
    const FString BrokenSlot = Slot + TEXT("_Invalid");
    ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(BrokenSlot, 0); };
    const FString BrokenPath = FRunCheckpointStorage::GetSlotPath(BrokenSlot);
    for (int32 Case = 0; Case < 5; ++Case)
    {
        TStrongObjectPtr<UPlayerRatingSaveGame> Invalid(NewObject<UPlayerRatingSaveGame>());
        Invalid->Profile = Profile;
        if (Case == 0) Invalid->Profile.SettledRuns.Add(RetryRun);
        else if (Case == 1) Invalid->Profile.LastRunId = FirstRun;
        else if (Case == 2) Invalid->Profile.LastBefore = MIN_int32;
        else if (Case == 3) ++Invalid->Profile.LastAfter;
        else
        {
            Invalid->Profile.SettledRuns.Reset();
            Invalid->Profile.LastRunId.Invalidate();
        }
        if (!TestTrue(TEXT("손상된 정산 정보 재현"), FRunCheckpointStorage::Save(Invalid.Get(), BrokenSlot, Error))) return false;
        if (!TestTrue(TEXT("손상된 원본 읽기"), FFileHelper::LoadFileToArray(BeforeRetry, *BrokenPath))) return false;
        TestFalse(TEXT("잘못된 정산 기록이 있으면 새 정산 거부"), PlayerRatingProfile::Settle(BrokenSlot, Rules, FGuid::NewGuid(), 10, Reloaded, Error));
        TestTrue(TEXT("기존 기록을 덮어쓰지 않음"), FFileHelper::LoadFileToArray(AfterRetry, *BrokenPath) && BeforeRetry == AfterRetry);
    }
#endif
    TestFalse(TEXT("A Run without an identity is rejected"), PlayerRatingProfile::Settle(Slot, Rules, FGuid(), 10, Profile, Error));
    if (!TestTrue(TEXT("A huge loss settles"), PlayerRatingProfile::Settle(Slot, Rules, FGuid::NewGuid(), -2 * FPlayerRatingRules::MaxRating, Profile, Error))) return false;
    TestEqual(TEXT("The rating never drops below the floor"), Profile.Rating, Rules.Tiers[0].MinRating);

    // Only recent Runs are remembered, so the file stays bounded.
    // 최근 Run만 기억하므로 파일 크기가 늘지 않습니다.
    FGuid LastRun;
    for (int32 Index = 0; Index < FPlayerRatingProfile::MaxSettledRuns; ++Index)
    {
        LastRun = FGuid::NewGuid();
        if (!TestTrue(TEXT("Another Run settles"), PlayerRatingProfile::Settle(Slot, Rules, LastRun, 1, Profile, Error))) return false;
    }
    TestEqual(TEXT("The remembered Runs are bounded"), Profile.SettledRuns.Num(), FPlayerRatingProfile::MaxSettledRuns);
    TestFalse(TEXT("The oldest Run drops off"), Profile.SettledRuns.Contains(FirstRun));
    TestTrue(TEXT("The latest Run is the last settlement"), Profile.LastRunId == LastRun);

    // A file that is not a rating profile is never replaced.
    // 평점 프로필이 아닌 파일은 덮어쓰지 않습니다.
    const FString Foreign = Slot + TEXT("_Foreign");
    ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(Foreign, 0); };
    if (!TestTrue(TEXT("A foreign save is written"), UGameplayStatics::SaveGameToSlot(NewObject<URunSaveGame>(), Foreign, 0))) return false;
    TArray<uint8> Before;
    UGameplayStatics::LoadDataFromSlot(Before, Foreign, 0);
    TestFalse(TEXT("A foreign file does not load as a profile"), PlayerRatingProfile::Load(Foreign, Rules, Reloaded, Error));
    TestFalse(TEXT("A foreign file is not settled into"), PlayerRatingProfile::Settle(Foreign, Rules, FGuid::NewGuid(), 5, Reloaded, Error));
    TArray<uint8> After;
    UGameplayStatics::LoadDataFromSlot(After, Foreign, 0);
    TestTrue(TEXT("The foreign file is left untouched"), Before == After);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunRatingSettlementTest, "ProjectA.Run.Target.Rating.SettledOnceWhenRunEnds", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunRatingSettlementTest::RunTest(const FString& Parameters)
{
    const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
    const FString RatingSlot = TEXT("RatingRunTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(RatingSlot, 0); };
    FPlayerRatingProfile Profile;
    FText Error;

    // A Run without a profile is unrated and keeps the initial rating.
    // 프로필이 없는 Run은 평점을 매기지 않으며 시작 평점을 유지합니다.
    FTargetRunTransactionFixture Unrated;
    if (!TestTrue(TEXT("An unrated Run reaches the town before its first PvP"), ReachTargetFirstPvpTown(Unrated))) return false;
    TestFalse(TEXT("A Run without a profile is unrated"), Unrated.View().Rating.bRated);
    TestEqual(TEXT("An unrated Run is matched at the initial rating"), Unrated.Run->GetTargetRunState().PvpMatch.Rating, GetDefault<UProjectAPlayerRatingSettings>()->Rules.InitialRating);

    // A rated Run uses the profile for matching and hides the rating until settlement.
    // 평점을 매기는 Run은 매칭에 프로필을 사용하고 정산 전까지 평점을 숨깁니다.
    FTargetRunTransactionFixture Lost;
    Lost.Run->SetRatingProfileSlot(RatingSlot);
    if (!TestTrue(TEXT("A rated Run reaches the town before its first PvP"), ReachTargetFirstPvpTown(Lost))) return false;
    const int32 Start = Lost.Run->GetTargetRunState().PvpMatch.Rating;
    TestEqual(TEXT("A first Run starts at the initial rating"), Start, Rules.InitialRating);
    if (!TestTrue(TEXT("The first PvP is lost"), Lost.Fight(false) && Lost.Run->GetPhase() == ERunPhase::Result)) return false;
    FRunRatingView Rating = Lost.View().Rating;
    TestTrue(TEXT("The Run is rated"), Rating.bRated);
    TestFalse(TEXT("A Run in progress is not settled"), Rating.bSettled);
    TestEqual(TEXT("정산 전에는 평점 변동을 전달하지 않는다"), Rating.Delta, 0);
    TestTrue(TEXT("PvP 패배 후 부활하면 MMR을 숨긴다"), UEncounterResultWidget::MakeRatingSummary(Lost.View()).Record.IsEmpty());
    TestFalse(TEXT("Nothing is written while the Run goes on"), UGameplayStatics::DoesSaveGameExist(RatingSlot, 0));
    if (!TestTrue(TEXT("The second tier's PvE spends the second life"), Lost.Advance() && Lost.Fight(false))) return false;
    TestTrue(TEXT("A mid-Run PvE result shows no rating"), UEncounterResultWidget::MakeRatingSummary(Lost.View()).Record.IsEmpty());

    // The wipe that ends the Run applies the whole Run once.
    // Run을 끝낸 전멸이 Run 전체를 한 번 반영합니다.
    const FGuid LostRunId = Lost.Run->GetRunIdentity().RunId;
    if (!TestTrue(TEXT("The second PvP is lost with the last life"), Lost.Advance() && Lost.Fight(false))) return false;
    if (!TestTrue(TEXT("The wipe ends the Run"), Lost.Run->GetPhase() == ERunPhase::Defeat)) return false;
    const int32 LostDelta = Rules.GetRunDelta(Start, MakeTargetRatedMatches(Start, 0, 2));
    Rating = Lost.View().Rating;
    TestTrue(TEXT("An ended Run is settled"), Rating.bSettled);
    TestEqual(TEXT("The settlement starts from the profile's rating"), Rating.Before, Start);
    TestEqual(TEXT("Both lost rounds are applied down to the rating floor"), Rating.Delta, Rules.ClampRating(static_cast<int64>(Start) + LostDelta) - Start);
    const FRunRatingSummary LostSummary = UEncounterResultWidget::MakeRatingSummary(Lost.View());
    TestEqual(TEXT("전멸 결과에 부활한 패배와 마지막 패배를 모두 표시한다"), LostSummary.Record.ToString(), FString(TEXT("PvP 0승 2패")));
    TestTrue(TEXT("전멸 결과에 정산 전 평점을 표시한다"), LostSummary.Previous.ToString().Contains(FText::AsNumber(Start).ToString()));
    if (Rating.Delta == 0) TestEqual(TEXT("평점 하한에서는 실제 변동이 0임을 표시한다"), LostSummary.Change.ToString(), FString(TEXT("±0")));
    if (!TestTrue(TEXT("The profile was written"), PlayerRatingProfile::Load(RatingSlot, Rules, Profile, Error))) return false;
    TestEqual(TEXT("The profile holds the new rating"), Profile.Rating, Rules.ClampRating(static_cast<int64>(Start) + LostDelta));
    TestTrue(TEXT("The profile remembers the Run"), Profile.SettledRuns.Contains(LostRunId));

    const TArray<uint8> BeforeReplacement = Lost.ReadBytes();
    if (!TestFalse(TEXT("기존 진행 파일이 비어 있지 않다"), BeforeReplacement.IsEmpty())) return false;
    FRunPartyMember Replacement;
    Replacement.SlotIndex = 0;
    Replacement.CharacterName = FText::FromString(TEXT("새 파티원"));
    Replacement.ClassId = TEXT("Archer");
    Replacement.bCreated = true;
    Replacement.bPlayerControlled = true;
    FRunCheckpointStorage::FailNextWriteForTesting();
    if (!TestFalse(TEXT("새 게임의 첫 저장 실패를 메뉴에 알린다"), Lost.Run->StartSavedStandaloneRun({Replacement}, true, Error))) return false;
    TestTrue(TEXT("이전 진행 파일과 식별자를 유지한다"), BeforeReplacement == Lost.ReadBytes() && Lost.Run->GetRunIdentity().RunId == LostRunId);
    TestTrue(TEXT("이전 패배 결과와 자동 저장 설정을 유지한다"), Lost.Run->GetPhase() == ERunPhase::Defeat && Lost.Run->IsCheckpointSavingEnabled());
    const FRunRatingView Preserved = Lost.Run->GetRunRatingView();
    TestTrue(TEXT("기존 평점 정산을 계속 표시한다"), Preserved.bSettled && Preserved.Before == Rating.Before
        && Preserved.Delta == Rating.Delta);

    // The next Run starts from the settled rating and is applied at the result of its tenth win, not again when it is continued.
    // 다음 Run은 정산한 평점에서 시작하며 10번째 승리 결과에서 반영하고 계속하기에서 다시 반영하지 않습니다.
    FTargetRunTransactionFixture Won;
    Won.Run->SetRatingProfileSlot(RatingSlot);
    if (!TestTrue(TEXT("The next Run starts"), Won.InitializeEveryProfession())) return false;
    const int32 NextStart = Won.Run->GetTargetRunState().PvpMatch.Rating;
    TestEqual(TEXT("The next Run starts at the settled rating"), NextStart, Profile.Rating);
    const int32 CombatCount = FRunTargetState::PvpWinGoal * 2;
    for (int32 CombatIndex = 0; CombatIndex < CombatCount; ++CombatIndex)
    {
        if (!TestTrue(TEXT("Every combat of the next Run is won"), Won.Fight(true))) return false;
        if (CombatIndex == 3)
        {
            // A reloaded Run keeps its starting rating and is rated again once the profile is named.
            // 다시 불러온 Run은 시작 평점을 유지하며 프로필을 지정하면 다시 평점을 매깁니다.
            if (!Won.ReloadBoundary(*this)) return false;
            TestFalse(TEXT("A reloaded Run is unrated until its profile is named"), Won.View().Rating.bRated);
            Won.Run->SetRatingProfileSlot(RatingSlot);
            TestEqual(TEXT("이어하기 후에도 누적 승리의 예상 변동을 전달하지 않는다"), Won.View().Rating.Delta, 0);
        }
        if (CombatIndex + 1 < CombatCount) TestTrue(TEXT("마지막 승리 전까지 모든 전투 결과에서 MMR을 숨긴다"), UEncounterResultWidget::MakeRatingSummary(Won.View()).Record.IsEmpty());
        if (CombatIndex + 1 < CombatCount && !TestTrue(TEXT("The next Run continues"), Won.Advance())) return false;
    }
    const int32 WonDelta = Rules.GetRunDelta(NextStart, MakeTargetRatedMatches(NextStart, FRunTargetState::PvpWinGoal, 0));
    Rating = Won.View().Rating;
    TestTrue(TEXT("The tenth win's result is the last one"), Won.Run->GetPhase() == ERunPhase::Result);
    TestTrue(TEXT("The Run is settled at its last result"), Rating.bSettled);
    TestEqual(TEXT("Ten wins are applied"), Rating.Delta, WonDelta);
    const FRunRatingSummary WonSummary = UEncounterResultWidget::MakeRatingSummary(Won.View());
    TestEqual(TEXT("완주 결과에 전적을 표시한다"), WonSummary.Record.ToString(), FString(TEXT("PvP 10승 0패")));
    TestEqual(TEXT("완주 결과에 실제 상승량을 표시한다"), WonSummary.Change.ToString(), FString(TEXT("+")) + FText::AsNumber(WonDelta).ToString());
    if (!TestTrue(TEXT("The finished Run completes"), Won.Advance() && Won.Run->GetPhase() == ERunPhase::Complete)) return false;
    if (!TestTrue(TEXT("The profile loads after the Run"), PlayerRatingProfile::Load(RatingSlot, Rules, Profile, Error))) return false;
    TestEqual(TEXT("Completing does not apply the Run again"), Profile.Rating, Rules.ClampRating(static_cast<int64>(NextStart) + WonDelta));
    TestEqual(TEXT("Two Runs are settled"), Profile.SettledRuns.Num(), 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunRatingWipeTest, "ProjectA.Run.Target.Rating.WinsBeforeWipe", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunRatingWipeTest::RunTest(const FString& Parameters)
{
    const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
    for (const bool bPvpWipe : {false, true})
    {
        const FString RatingSlot = TEXT("RatingWipeTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        ON_SCOPE_EXIT
        {
            UGameplayStatics::DeleteGameInSlot(RatingSlot, 0);
        };
        FTargetRunTransactionFixture Fixture;
        Fixture.Run->SetRatingProfileSlot(RatingSlot);
        if (!TestTrue(TEXT("첫 PvP에서 목숨을 소모한다"), ReachTargetFirstPvpTown(Fixture) && Fixture.Fight(false))) return false;
        for (int32 Win = 0; Win < 3; ++Win)
        {
            // The first quest spends the second life, which the rating must not count as a PvP loss.
            // 첫 퀘스트에서 두 번째 목숨을 쓰며 평점은 이를 PvP 패배로 세지 않아야 합니다.
            if (!TestTrue(TEXT("PvE를 마친다"), Fixture.Advance() && Fixture.Fight(Win > 0))) return false;
            if (!TestTrue(TEXT("PvP에서 승리한다"), Fixture.Advance() && Fixture.Fight(true))) return false;
        }
        if (bPvpWipe && !TestTrue(TEXT("마지막 PvP 앞의 PvE에서 승리한다"), Fixture.Advance() && Fixture.Fight(true))) return false;
        if (!TestTrue(TEXT("마지막 목숨을 잃는다"), Fixture.Advance() && Fixture.Fight(false))) return false;
        const FGameplayViewState View = Fixture.View();
        const int32 Losses = bPvpWipe ? 2 : 1;
        const int32 Delta = Rules.GetRunDelta(Rules.InitialRating, MakeTargetRatedMatches(Rules.InitialRating, 3, Losses));
        TestTrue(TEXT("전멸로 끝난 Run을 정산한다"), View.Phase == ERunPhase::Defeat && View.Rating.bSettled);
        TestEqual(TEXT("전멸 전 승리와 PvP 패배만 평점에 반영한다"), View.Rating.Delta, Delta);
        const FRunRatingSummary Summary = UEncounterResultWidget::MakeRatingSummary(View);
        TestEqual(TEXT("최종 전멸이 PvP일 때만 패배가 늘어난다"), Summary.Record.ToString(), FString(bPvpWipe ? TEXT("PvP 3승 2패") : TEXT("PvP 3승 1패")));
        FPlayerRatingProfile Profile;
        FText Error;
        if (!TestTrue(TEXT("정산한 프로필을 불러온다"), PlayerRatingProfile::Load(RatingSlot, Rules, Profile, Error))) return false;
        TestEqual(TEXT("프로필에 전멸 전 승수를 포함한 평점이 저장된다"), Profile.Rating, Rules.InitialRating + Delta);
    }
    return true;
}

namespace
{
    // Stand in for a profile that cannot be updated: a file of another kind is never overwritten, so settling fails until it is put back.
    // 갱신할 수 없는 프로필을 재현합니다. 다른 종류의 파일은 덮어쓰지 않으므로 원래 파일을 되돌릴 때까지 정산에 실패합니다.
    struct FBlockedRatingProfile
    {
        FString Slot = TEXT("RatingPendingTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        TArray<uint8> Original;

        ~FBlockedRatingProfile() { UGameplayStatics::DeleteGameInSlot(Slot, 0); }

        bool Start(const FPlayerRatingRules& Rules, int32 Delta)
        {
            FPlayerRatingProfile Profile;
            FText Error;
            return PlayerRatingProfile::Settle(Slot, Rules, FGuid::NewGuid(), Delta, Profile, Error);
        }
        bool Block() { return UGameplayStatics::LoadDataFromSlot(Original, Slot, 0) && UGameplayStatics::SaveGameToSlot(NewObject<URunSaveGame>(), Slot, 0); }
        bool Restore() const { return UGameplayStatics::SaveDataToSlot(Original, Slot, 0); }
        int32 Read(const FPlayerRatingRules& Rules) const
        {
            FPlayerRatingProfile Profile;
            FText Error;
            return PlayerRatingProfile::Load(Slot, Rules, Profile, Error) ? Profile.Rating : INDEX_NONE;
        }
    };

    FRunRatingSettlement ReadPendingRating(const FString& Slot)
    {
        FText Error;
        TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
        return Save ? Save->PendingRating : FRunRatingSettlement();
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunRatingPendingDefeatTest, "ProjectA.Run.Target.Rating.PendingDefeatRetriedFromMenu", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunRatingPendingDefeatTest::RunTest(const FString& Parameters)
{
    const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
    FBlockedRatingProfile Blocked;
    // Start above the floor so a loss visibly lowers the rating.
    // 패배로 평점이 실제로 내려가도록 하한보다 높게 시작합니다.
    if (!TestTrue(TEXT("하한보다 높은 프로필을 준비한다"), Blocked.Start(Rules, 1000))) return false;
    const int32 Start = Blocked.Read(Rules);
    FTargetRunTransactionFixture Fixture;
    Fixture.Run->SetRatingProfileSlot(Blocked.Slot);
    if (!TestTrue(TEXT("마지막 목숨까지 진행한다"), ReachTargetFirstPvpTown(Fixture) && Fixture.Fight(false) && Fixture.Advance() && Fixture.Fight(false) && Fixture.Advance())) return false;
    TestFalse(TEXT("진행 중에는 정산 대기를 남기지 않는다"), ReadPendingRating(Fixture.Slot).IsPending());
    if (!TestTrue(TEXT("프로필을 갱신할 수 없게 한다"), Blocked.Block())) return false;
    if (!TestTrue(TEXT("전멸로 Run이 끝난다"), Fixture.Fight(false) && Fixture.Run->GetPhase() == ERunPhase::Defeat)) return false;

    const FGuid RunId = Fixture.Run->GetRunIdentity().RunId;
    const int32 Delta = Rules.GetRunDelta(Start, MakeTargetRatedMatches(Start, 0, 2));
    const FRunRatingSettlement Pending = ReadPendingRating(Fixture.Slot);
    TestTrue(TEXT("종료 저장에 Run ID와 변동량을 남긴다"), Pending.IsPending() && Pending.RunId == RunId && Pending.Delta == Delta && Delta < 0);
    TestFalse(TEXT("반영하지 못한 결과는 정산됐다고 표시하지 않는다"), Fixture.View().Rating.bSettled);

    const TArray<uint8> PendingBytes = Fixture.ReadBytes();
    FRunPartyMember Member;
    Member.SlotIndex = 0;
    Member.CharacterName = FText::FromString(TEXT("새 파티원"));
    Member.ClassId = TEXT("Archer");
    Member.bCreated = true;
    Member.bPlayerControlled = true;
    FText Error;
    TestFalse(TEXT("정산이 남아 있으면 새 게임을 시작하지 않는다"), Fixture.Run->StartSavedStandaloneRun({Member}, true, Error));
    TestTrue(TEXT("이유를 알리고 이전 저장을 그대로 둔다"), !Error.IsEmpty() && PendingBytes == Fixture.ReadBytes() && Fixture.Run->GetRunIdentity().RunId == RunId);

    // A restarted game owes the same settlement although the ended Run cannot be continued.
    // 다시 실행한 게임은 끝난 Run을 이어갈 수 없어도 같은 정산을 이어받습니다.
    TStrongObjectPtr<URunStateSubsystem> Restarted(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Restarted->PartyDefinition = Fixture.Run->PartyDefinition;
    Restarted->EnableCheckpointSaving(Fixture.Slot);
    TestTrue(TEXT("프로필이 없는 분리 슬롯은 새 게임을 막지 않는다"), Restarted->RetryPendingRating(Error) && PendingBytes == Fixture.ReadBytes());
    Restarted->SetRatingProfileSlot(Blocked.Slot);
    TestFalse(TEXT("끝난 Run은 이어갈 수 없다"), Restarted->CanContinueStandaloneSavedRun(Error));
    TestFalse(TEXT("프로필이 그대로면 재시도도 실패한다"), Restarted->RetryPendingRating(Error));
    TestTrue(TEXT("실패한 재시도는 정산 대기를 유지한다"), !Error.IsEmpty() && PendingBytes == Fixture.ReadBytes());

    if (!TestTrue(TEXT("프로필을 되돌린다"), Blocked.Restore())) return false;
    TestTrue(TEXT("메뉴에서 재시도해 반영한다"), Restarted->RetryPendingRating(Error) && Error.IsEmpty());
    const int32 Settled = Rules.ClampRating(static_cast<int64>(Start) + Delta);
    TestEqual(TEXT("남긴 변동량을 반영한다"), Blocked.Read(Rules), Settled);
    TestFalse(TEXT("반영하면 정산 대기를 지운다"), ReadPendingRating(Fixture.Slot).IsPending());

    // The game may stop after the profile was written and before the record was cleared.
    // 프로필을 쓴 뒤 대기 기록을 지우기 전에 게임이 멈출 수 있습니다.
    if (!TestTrue(TEXT("지우기 전 상태를 재현한다"), UGameplayStatics::SaveDataToSlot(PendingBytes, Fixture.Slot, 0))) return false;
    TestTrue(TEXT("같은 Run을 다시 정산해도 성공한다"), Restarted->RetryPendingRating(Error));
    TestEqual(TEXT("같은 Run은 한 번만 반영한다"), Blocked.Read(Rules), Settled);
    TestFalse(TEXT("남은 기록도 지운다"), ReadPendingRating(Fixture.Slot).IsPending());

    // A record naming another Run is damaged data and must not move the rating.
    // 다른 Run을 가리키는 기록은 손상된 데이터이므로 평점을 바꾸지 않습니다.
    TStrongObjectPtr<URunSaveGame> Damaged(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Error)));
    if (!TestNotNull(TEXT("종료 저장을 읽는다"), Damaged.Get())) return false;
    Damaged->PendingRating.SchemaVersion = FRunRatingSettlement::CurrentSchemaVersion;
    Damaged->PendingRating.RunId = FGuid::NewGuid();
    Damaged->PendingRating.Delta = 500;
    if (!TestTrue(TEXT("잘못된 기록을 저장한다"), FRunCheckpointStorage::Save(Damaged.Get(), Fixture.Slot, Error))) return false;
    TestTrue(TEXT("잘못된 기록은 무시하고 새 게임을 막지 않는다"), Restarted->RetryPendingRating(Error));
    TestEqual(TEXT("잘못된 기록은 평점을 바꾸지 않는다"), Blocked.Read(Rules), Settled);

    if (!TestTrue(TEXT("정산이 남은 저장을 다시 둔다"), UGameplayStatics::SaveDataToSlot(PendingBytes, Fixture.Slot, 0))) return false;
    TestTrue(TEXT("새 게임은 정산을 마친 뒤 시작한다"), Fixture.Run->StartSavedStandaloneRun({Member}, true, Error));
    TestTrue(TEXT("새 Run에는 지난 정산이 남지 않는다"), Fixture.Run->GetRunIdentity().RunId != RunId && !ReadPendingRating(Fixture.Slot).IsPending());
    TestEqual(TEXT("새 게임 시작이 평점을 다시 바꾸지 않는다"), Blocked.Read(Rules), Settled);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunRatingPendingResultTest, "ProjectA.Run.Target.Rating.PendingLastResultSettledByContinueAndSurrender", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunRatingPendingResultTest::RunTest(const FString& Parameters)
{
    const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
    FBlockedRatingProfile Blocked;
    if (!TestTrue(TEXT("프로필을 준비한다"), Blocked.Start(Rules, 100))) return false;
    const int32 Start = Blocked.Read(Rules);
    FTargetRunTransactionFixture Fixture;
    Fixture.Run->SetRatingProfileSlot(Blocked.Slot);
    if (!TestTrue(TEXT("Run을 시작한다"), Fixture.InitializeEveryProfession())) return false;
    const int32 CombatCount = FRunTargetState::PvpWinGoal * 2;
    for (int32 CombatIndex = 0; CombatIndex + 1 < CombatCount; ++CombatIndex)
    {
        if (!TestTrue(TEXT("마지막 전투 전까지 이긴다"), Fixture.Fight(true) && Fixture.Advance())) return false;
    }
    if (!TestTrue(TEXT("마지막 승리를 반영하지 못한다"), Blocked.Block() && Fixture.Fight(true) && Fixture.Run->GetPhase() == ERunPhase::Result)) return false;
    const int32 Settled = Rules.ClampRating(static_cast<int64>(Start) + Rules.GetRunDelta(Start, MakeTargetRatedMatches(Start, FRunTargetState::PvpWinGoal, 0)));
    TestTrue(TEXT("마지막 결과 저장에 정산 대기를 남긴다"), ReadPendingRating(Fixture.Slot).IsPending() && Settled > Start);
    const TArray<uint8> PendingBytes = Fixture.ReadBytes();

    FString Token;
    FText Error;
    if (!TestTrue(TEXT("마지막 결과는 항복할 수 있다"), Fixture.Run->GetStandaloneSurrenderToken(Token, Error))) return false;
    TestFalse(TEXT("정산하지 못하면 항복으로 저장을 지우지 않는다"), Fixture.Run->SurrenderStandaloneSavedRun(Token, Error));
    TestTrue(TEXT("항복 실패는 저장을 유지하고 이유를 알린다"), !Error.IsEmpty() && PendingBytes == Fixture.ReadBytes());
    if (!TestTrue(TEXT("프로필을 되돌린다"), Blocked.Restore())) return false;
    TestTrue(TEXT("정산한 뒤 항복한다"), Fixture.Run->SurrenderStandaloneSavedRun(Token, Error) && !UGameplayStatics::DoesSaveGameExist(Fixture.Slot, 0));
    TestEqual(TEXT("항복해도 정해진 결과를 반영한다"), Blocked.Read(Rules), Settled);

    if (!TestTrue(TEXT("항복 전 저장과 프로필을 되돌린다"), Blocked.Restore() && UGameplayStatics::SaveDataToSlot(PendingBytes, Fixture.Slot, 0))) return false;
    TStrongObjectPtr<URunStateSubsystem> Continued(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Continued->PartyDefinition = Fixture.Run->PartyDefinition;
    Continued->EnableCheckpointSaving(Fixture.Slot);
    Continued->SetRatingProfileSlot(Blocked.Slot);
    if (!TestTrue(TEXT("마지막 결과를 이어간다"), Continued->LoadStandaloneCheckpoint(Error))) return false;
    TestTrue(TEXT("이어하면 결과창에 정산을 표시한다"), Continued->GetRunRatingView().bSettled);
    TestEqual(TEXT("이어하기가 남긴 변동을 반영한다"), Blocked.Read(Rules), Settled);
    TestFalse(TEXT("이어하기로 정산하면 대기를 지운다"), ReadPendingRating(Fixture.Slot).IsPending());
    Fixture.Run.Reset(Continued.Get());
    TestTrue(TEXT("완주를 마친다"), Fixture.Advance() && Fixture.Run->GetPhase() == ERunPhase::Complete);
    TestEqual(TEXT("완주가 다시 반영하지 않는다"), Blocked.Read(Rules), Settled);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPveQuestSkipTest,"ProjectA.Run.Target.PveQuest.SkipPassesToPvP", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPveQuestSkipTest::RunTest(const FString& Parameters)
{
    for (const bool bFromBoard : {false, true})
    {
        FTargetRunTransactionFixture Fixture;
        if (!TestTrue(TEXT("The first town offers the PvE quest"), Fixture.InitializeEveryProfession() && Fixture.Run->GetTargetRunState().IsTownRun() && Fixture.Run->IsPveQuestAvailable() && FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).bPveQuestAvailable)) return false;
        if (bFromBoard && !TestTrue(TEXT("Taking the quest opens the board"), Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetPhase() == ERunPhase::Map)) return false;
        const int32 GoldBefore = Fixture.Run->GetPartyMembers()[0].Gold;
        const FGameplayTag QuestTown = Fixture.Run->GetEncounterProgress().TownTag;
        if (!TestTrue(TEXT("Skipping the quest passes the PvE node without combat"), Fixture.Run->SkipPveQuest())) return false;
        // The PvP boundary shares the quest's town, so the scenery and battle stay in the town the party left.
        // PvP 경계는 퀘스트와 같은 마을을 쓰므로 풍경과 전투는 파티가 떠난 마을에 머뭅니다.
        TestEqual(TEXT("The PvP boundary keeps the quest's town"), Fixture.Run->GetEncounterProgress().TownTag, QuestTown);
        TestEqual(TEXT("The skipped quest keeps presenting the town just left"), FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).PresentedTownTag, QuestTown);
        const FRunTargetState& Target = Fixture.Run->GetTargetRunState();
        TestTrue(TEXT("The skipped PvE is recorded and the next node is PvP"), Fixture.Run->GetCompletedNodes().Num() == 1 && Target.PveDifficulty.SelectedTags == TArray<FGameplayTag>{RunPveDifficulty::GetSkippedTag()} && RunPveDifficulty::IsSkipped(Target, 0));
        TestTrue(TEXT("Skipping lands on the PvP map with both towns visited"), Fixture.Run->GetPhase() == ERunPhase::Map && Fixture.Run->CanStartNode(Fixture.Run->GetNodes()[1].NodeId) && Target.CompletedEncounterChoices.Num() == 2 && !Fixture.Run->IsPveQuestAvailable());
        // Skipping sets out for the PvP at once, so its round is matched in the same save.
        // 건너뛰면 곧바로 PvP로 출발하므로 같은 저장에서 회차를 배정합니다.
        TestTrue(TEXT("Skipping matches the first round"), Target.PvpMatch.Rounds.Num() == 1 && Target.FindPvpOpponent(1) != nullptr);
        TestTrue(TEXT("A skipped quest grants no reward"), Fixture.Run->GetGoldRewardState().SchemaVersion == 0 && Fixture.Run->GetPartyMembers()[0].Gold == GoldBefore);
        TestFalse(TEXT("A skip cannot repeat"), Fixture.Run->SkipPveQuest());
        if (!TestTrue(TEXT("The skipped state reloads"), Fixture.ReloadBoundary(*this) && RunPveDifficulty::IsSkipped(Fixture.Run->GetTargetRunState(), 0) && Fixture.Run->GetPhase() == ERunPhase::Map)) return false;
        TestEqual(TEXT("A reload keeps presenting the town just left"), FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).PresentedTownTag, QuestTown);
        TStrongObjectPtr<URunSaveGame> Invalid(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
        if (!TestNotNull(TEXT("건너뛴 퀘스트 저장"), Invalid.Get())) return false;
        Invalid->TargetRun.LostCombats.Add(0);
        if (!TestTrue(TEXT("건너뛴 전투에 패배를 기록한 파일 생성"), FRunCheckpointStorage::Save(Invalid.Get(), Fixture.Slot, Fixture.Error))) return false;
        const TArray<uint8> Bytes = Fixture.ReadBytes();
        TestFalse(TEXT("건너뛴 전투의 목숨 차감 기록 거절"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
        TestTrue(TEXT("현재 여정과 원본 파일 유지"), Fixture.Run->GetTargetRunState().LostCombats.IsEmpty() && Fixture.ReadBytes() == Bytes);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPveQuestReturnTest, "ProjectA.Run.Target.PveQuest.BoardReturnsToTown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPveQuestReturnTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("The first town offers the PvE quest"), Fixture.InitializeEveryProfession() && Fixture.Run->IsPveQuestAvailable())) return false;
    const FName TownId = Fixture.Run->GetEncounterProgress().TownId;
    TestFalse(TEXT("The town overview has no board to return from"), Fixture.Run->CanReturnToTown());
    if (!TestTrue(TEXT("Taking the quest opens the board"), Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetPhase() == ERunPhase::Map && Fixture.Run->CanReturnToTown() && FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).bCanReturnToTown)) return false;
    if (!TestTrue(TEXT("The board state reloads"), Fixture.ReloadBoundary(*this) && Fixture.Run->CanReturnToTown())) return false;
    if (!TestTrue(TEXT("Returning reopens the same town without a recorded visit"), Fixture.Run->ReturnToTown())) return false;
    const FRunEncounterProgress& Progress = Fixture.Run->GetEncounterProgress();
    TestTrue(TEXT("The town overview is back with its quest"), Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && !Progress.bCompleted && Progress.TownId == TownId && Fixture.Run->GetTargetRunState().CompletedEncounterChoices.IsEmpty() && Fixture.Run->IsPveQuestAvailable() && Fixture.Run->GetCompletedNodes().IsEmpty());
    TestFalse(TEXT("A return cannot repeat"), Fixture.Run->ReturnToTown());
    if (!TestTrue(TEXT("The returned town reloads"), Fixture.ReloadBoundary(*this) && Fixture.Run->GetPhase() == ERunPhase::EncounterChoice)) return false;
    TestTrue(TEXT("The quest can be taken again"), Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetPhase() == ERunPhase::Map && Fixture.Run->GetTargetRunState().CompletedEncounterChoices.Num() == 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunAbortedQuestReturnTest, "ProjectA.Run.Target.PveQuest.AbortAndReturnAfterSnapshot", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunAbortedQuestReturnTest::RunTest(const FString& Parameters)
{
    for (const bool bWon : {true, false})
    {
        FTargetRunTransactionFixture Fixture;
        if (!TestTrue(TEXT("첫 퀘스트 건너뛰기"), Fixture.InitializeEveryProfession() && Fixture.Run->SkipPveQuest())) return false;
        if (!TestTrue(TEXT("승리 또는 목숨 소모 후 두 번째 마을 진입"), Fixture.Fight(bWon) && RunRewardTests::ContinueWithFirstTown(*Fixture.Run))) return false;
        const FName Town = Fixture.Run->GetEncounterProgress().TownId;
        const int32 Gold = Fixture.Run->GetPartyMembers()[0].Gold;
        const FRunTargetState Before = Fixture.Run->GetTargetRunState();
        for (int32 Attempt = 0; Attempt < 2; ++Attempt)
        {
            if (!TestTrue(TEXT("두 번째 퀘스트 출발"), Fixture.Run->LeaveRunEncounter())) return false;
            const FRunTargetState Departed = Fixture.Run->GetTargetRunState();
            if (!TestTrue(TEXT("전투 준비 시작"), Fixture.Run->BeginEncounter(Fixture.Run->GetNodes()[2].NodeId, RunPveDifficulty::GetMediumTag()))) return false;
            if (!TestTrue(TEXT("준비 취소 후 저장 복원"), Fixture.Run->AbortEncounter() && Fixture.ReloadBoundary(*this))) return false;
            if (!TestTrue(TEXT("취소한 의뢰의 마을로 복귀"), Fixture.Run->CanReturnToTown() && Fixture.Run->ReturnToTown())) return false;
            if (!Fixture.ReloadBoundary(*this)) return false;
            TestEqual(TEXT("같은 마을 유지"), Fixture.Run->GetEncounterProgress().TownId, Town);
            TestEqual(TEXT("추가 골드 없음"), Fixture.Run->GetPartyMembers()[0].Gold, Gold);
            // Keep any event or bath used by companions at departure, including after a second cancellation.
            // 출발 때 동료가 쓴 사건과 입욕 기록은 두 번째 취소 뒤에도 보존합니다.
            FRunTargetState After = Fixture.Run->GetTargetRunState();
            FRunTargetState Expected = Before;
            Expected.TownEncounter = Departed.TownEncounter;
            Expected.InnVisit = Departed.InnVisit;
            Expected.HotSpringGuests = Departed.HotSpringGuests;
            TestTrue(TEXT("승패·목숨·난이도와 출발 때 확정한 마을 기록 유지"), SameTargetRunState(Expected, After));
            TestFalse(TEXT("복귀 중복 요청 거부"), Fixture.Run->ReturnToTown());
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetTownRarityTest, "ProjectA.Run.Target.TownStockVisitRarities", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetTownRarityTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("실제 마을과 상점 조건으로 시작"), Fixture.InitializeEveryProfession(1))) return false;
    const FRunTargetState& Target = Fixture.Run->GetTargetRunState();
    const FRunWeaponSkillRulesState* Rules = &Fixture.Run->GetWeaponSkillRules();
    FRunItemShopState Shop = Fixture.Run->GetItemShopState();
    const FGameplayTag Orange = RunItemShopCatalog::ResolveRarityTag(TEXT("주황색"));
    const FGameplayTag Purple = RunItemShopCatalog::ResolveRarityTag(TEXT("보라색"));
    const FGameplayTag Blue = RunItemShopCatalog::ResolveRarityTag(TEXT("파란색"));
    TestTrue(TEXT("전투 보상은 주황색 유지"), RunItemRarityProbabilities::AllowsRarity(Shop.RarityProbabilities, Orange));
    TSet<FName> AvailableSpecialties;
    // Towns can be switched off in TOWNS.csv, so expect only the specialties sold by an active town.
    // TOWNS.csv에서 마을을 끌 수 있으므로 활성 마을에서 파는 특산품만 기대합니다.
    TArray<FRunTownDefinition> ActiveTowns;
    if (!TestTrue(TEXT("활성 마을 목록을 읽는다"), RunTownLayout::LoadDefinitions(ActiveTowns, Fixture.Error))) return false;
    TestEqual(TEXT("활성 마을을 모두 런에 고정한다"), Target.Towns.Num(), ActiveTowns.Num());
    FGameplayTagContainer ActiveTags;
    for (const FRunTownDefinition& Town : ActiveTowns) ActiveTags.AddTag(Town.TownTag);
    TSet<FName> ExpectedSpecialties;
    for (const FRunItemDefinition& Item : Shop.Catalog)
    {
        if (Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag()) && Item.Tags.HasAnyExact(ActiveTags)) ExpectedSpecialties.Add(Item.ItemId);
    }
    TestFalse(TEXT("활성 마을의 특산품이 있다"), ExpectedSpecialties.IsEmpty());
    for (const FRunTownShopRarity& Phase : Fixture.Run->GetItemShopState().TownRarities)
    {
        TestFalse(TEXT("마을 주황색 제외"), RunItemRarityProbabilities::AllowsRarity(Phase.Probabilities, Orange));
        TestEqual(TEXT("두 번째 마을부터 파랑"), RunItemRarityProbabilities::AllowsRarity(Phase.Probabilities, Blue), Phase.VisitTag != RunTownLayout::GetVisitTag(1));
        const bool bPurple = Phase.VisitTag == RunTownLayout::GetVisitTag(5) || Phase.VisitTag == RunTownLayout::GetVisitTag(9);
        TestEqual(TEXT("다섯 번째 마을부터 보라"), RunItemRarityProbabilities::AllowsRarity(Phase.Probabilities, Purple), bPurple);
        for (const FRunTownDefinition& Town : Target.Towns)
        {
            if (!Town.VisitTags.HasTagExact(Phase.VisitTag)) continue;
            int32 ShopCount = 0;
            for (const FRunEncounterOffer& Profile : Target.EncounterPool)
            {
                if (!Profile.IsItemShop()) continue;
                const FString Label = Town.TownName.ToString() + TEXT(" · ") + Profile.DisplayName.ToString();
                const bool bOpened = RunItemShopCatalog::BeginVisit(Shop, Profile.EncounterId, Profile.ItemQuery, Profile.ItemStockPolicyVersion, Fixture.Error, Rules, Town.TownTag, Phase.VisitTag);
                if (!TestTrue(Label + TEXT(" 첫 진열 5개"), bOpened && Shop.Offers.Num() == 5)) return false;
                TArray<int32> Candidates;
                TArray<FGameplayTagContainer> Tags;
                if (!RunItemRarityProbabilities::GetEligibleShopTags(Shop, Tags, Fixture.Error, Rules, &Candidates)) return false;
                for (int32 Index : Candidates)
                {
                    const FRunItemDefinition& Item = Shop.Catalog[Index];
                    if (!TestTrue(Label, RunItemRarityProbabilities::AllowsRarity(*RunItemRarityProbabilities::FindStockProbabilities(Shop, Phase.VisitTag, Town.TownTag), Item.CatalogRarityTag))) return false;
                    if (Item.Tags.HasTag(RunItemCatalog::GetCommonTag())) continue;
                    if (!TestTrue(Label, Item.Tags.HasTagExact(Town.TownTag) && Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag()))) return false;
                    AvailableSpecialties.Add(Item.ItemId);
                }
                if (!TestTrue(Label + TEXT(" 리롤 5개"), RunItemShopCatalog::Reroll(Shop, Fixture.Error, Rules) && Shop.Offers.Num() == 5)) return false;
                ++ShopCount;
            }
            TestEqual(Town.TownName.ToString(), ShopCount, 6);
        }
    }
    for (const FName Id : ExpectedSpecialties) TestTrue(Id.ToString() + TEXT(" 원산지에서 구매 가능"), AvailableSpecialties.Contains(Id));
    return TestEqual(TEXT("활성 마을의 특산품만 구매 가능"), AvailableSpecialties.Num(), ExpectedSpecialties.Num());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetTownSpecialtySaveTest, "ProjectA.Run.Target.TownStockSpecialtySave", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetTownSpecialtySaveTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!Fixture.InitializeEveryProfession(1)) return false;
    TStrongObjectPtr<URunSaveGame> Legacy(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Legacy) return false;
    Legacy->ItemShopState.TownRarities.Reset();
    if (!FRunCheckpointStorage::Save(Legacy.Get(), Fixture.Slot, Fixture.Error) || !Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error)) return false;
    const FName ShopId(TEXT("Shop_Item_Hands"));
    if (!Fixture.Run->SelectRunEncounter(ShopId) || !Fixture.Run->LeaveRunEncounter()) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Save || Save->EncounterProgress.TownStocks.Num() != 1) return false;
    FRunItemShopState& Shop = Save->ItemShopState;
    FRunTownShopStock& Stock = Save->EncounterProgress.TownStocks[0];
    if (!TestEqual(TEXT("기본 장갑 진열"), Shop.Offers.Num(), 5)) return false;
    const FRunItemDefinition* Gloves = Shop.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Local_Basic"); });
    if (!TestNotNull(TEXT("보유 가능한 특산 장갑"), Gloves)) return false;

    // Recreate a purchased specialty and a sold regular slot in both copies of the old shop.
    // 기존 상점의 두 진열에 구매한 특산품과 판매 완료된 공통 상품을 재현합니다.
    FRandomStream Random(37);
    FRunItemShopOffer Specialty;
    Specialty.OfferId = TEXT("OldSpecialty");
    Specialty.bSold = true;
    if (!RunWeaponSkillRules::Generate(*Gloves, Save->WeaponSkillRules, Random, Specialty.Item, Fixture.Error)) return false;
    Save->Party[0].Items.Add(Specialty.Item);
    Shop.Offers[0].bSold = true;
    Save->Party[0].Items.Add(Shop.Offers[0].Item);
    Shop.Offers.Add(Specialty);
    Stock.Offers = Shop.Offers;
    Stock.RerollPrice = Shop.RerollPrice = 3;
    if (!FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error)) return false;
    if (!TestTrue(TEXT("특산품이 있던 마을 저장 복원"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    const FRunItemShopState& Restored = Fixture.Run->GetItemShopState();
    TestEqual(TEXT("마지막 진열에서 특산품 제외"), Restored.Offers.Num(), 5);
    TestEqual(TEXT("진열 변경 시 이전 구매 요청 무효화"), Restored.Revision, Shop.Revision + 1);
    TestEqual(TEXT("전체 카탈로그 보존"), Restored.Catalog.Num(), Shop.Catalog.Num());
    const FRunPartyMember& Member = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("구매한 특산품은 소지품에 유지"), Member.Items.ContainsByPredicate([&Specialty](const FRunItemDefinition& Item)
    {
        return RunItemShopCatalog::IsSameDefinition(Item, Specialty.Item);
    }));
    if (!TestTrue(TEXT("저장해 둔 상점 재입장"), Fixture.Run->SelectRunEncounter(ShopId))) return false;
    const FRunItemShopState& Reopened = Fixture.Run->GetItemShopState();
    if (!TestEqual(TEXT("보관한 진열에서도 특산품 제외"), Reopened.Offers.Num(), 5)) return false;
    TestEqual(TEXT("리롤 비용 유지"), Reopened.RerollPrice, 3);
    for (int32 Index = 0; Index < Reopened.Offers.Num(); ++Index)
    {
        const FRunItemShopOffer& Offer = Reopened.Offers[Index];
        TestEqual(TEXT("판매 식별자 유지"), Offer.OfferId, Stock.Offers[Index].OfferId);
        TestEqual(TEXT("상품 사본 유지"), Offer.Item.ItemInstanceId, Stock.Offers[Index].Item.ItemInstanceId);
        TestEqual(TEXT("판매 상태 유지"), Offer.bSold, Stock.Offers[Index].bSold);
    }
    return Fixture.ReloadBoundary(*this);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunGoldInterestTest, "ProjectA.Run.Target.GoldInterest", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunGoldInterestTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("0G 이자"), RunTownServices::GoldInterest(0), 0);
    TestEqual(TEXT("10G 이자"), RunTownServices::GoldInterest(10), 1);
    TestEqual(TEXT("49G 이자"), RunTownServices::GoldInterest(49), 4);
    TestEqual(TEXT("50G 이자"), RunTownServices::GoldInterest(50), 5);
    TestEqual(TEXT("보유 한도에서 넘치지 않는다"), RunTownServices::GoldInterest(MAX_int32), 0);
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("네 캐릭터가 첫 마을에 도착한다"), Fixture.InitializeEveryProfession())) return false;
    // Companions spend gold when they leave a town, so the balances are set after the battle.
    // 동료는 마을을 떠날 때 골드를 쓰므로 전투가 끝난 뒤 잔액을 정합니다.
    if (!TestTrue(TEXT("퀘스트를 건너뛰고 PvP에서 승리한다"), Fixture.Run->SkipPveQuest() && Fixture.Fight(true))) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("개인 잔액을 설정할 저장을 읽는다"), Save.IsValid() && Save->Party.Num() == 4)) return false;
    const int32 Before[] = {27, 9, 63, MAX_int32 - 2};
    const int32 After[] = {29, 9, 68, MAX_int32};
    for (int32 Index = 0; Index < Save->Party.Num(); ++Index) Save->Party[Index].Gold = Before[Index];
    if (!TestTrue(TEXT("각자 다른 잔액으로 이어한다"), FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    const TArray<uint8> BeforeWrite = Fixture.ReadBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("다음 마을 저장 실패 시 이동을 취소한다"), Fixture.Run->ContinueRun());
    TestTrue(TEXT("다시 시도하기 전에는 저장 파일도 바뀌지 않는다"), BeforeWrite == Fixture.ReadBytes());
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers()) TestEqual(TEXT("저장 실패 시 잔액 유지"), Member.Gold, Before[Member.SlotIndex]);
    if (!TestTrue(TEXT("다음 마을로 다시 이동하고 이어한다"), RunRewardTests::ContinueWithFirstTown(*Fixture.Run) && Fixture.ReloadBoundary(*this))) return false;
    TestFalse(TEXT("마을 도착 후 계속하기 중복 요청을 거부한다"), Fixture.Run->ContinueRun());
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers()) TestEqual(TEXT("각자 잔액에 따른 이자 한 번 지급"), Member.Gold, After[Member.SlotIndex]);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunTownStockTest, "ProjectA.Run.Target.TownStockKeptUntilNextTown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunTownStockTest::RunTest(const FString& Parameters)
{
    const auto SameStock = [](const TArray<FRunItemShopOffer>& Left, const TArray<FRunItemShopOffer>& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FRunItemShopOffer::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    };
    for (int32 Case = 0; Case < 4; ++Case)
    {
        const bool bSkipQuest = Case % 2 != 0;
        const bool bLosePvp = Case >= 2;
        FTargetRunTransactionFixture Fixture;
        if (!TestTrue(TEXT("The first town offers the PvE quest"), Fixture.InitializeEveryProfession() && Fixture.Run->IsPveQuestAvailable())) return false;
        const FName TownId = Fixture.Run->GetEncounterProgress().TownId;
        int32 ExpectedGold = Fixture.Run->GetPartyMembers()[0].Gold;
        // Enter the town's first item shop through the public commands and report what it displays.
        // 공개 명령으로 마을의 첫 아이템 상점에 들어가 진열을 확인하고 나옵니다.
        const auto VisitShop = [&Fixture](TArray<FRunItemShopOffer>& OutStock)
        {
            const FRunEncounterOffer* Shop = Fixture.Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsItemShop(); });
            if (!Shop || !Fixture.Run->SelectRunEncounter(Shop->EncounterId)) return false;
            OutStock = Fixture.Run->GetItemShopState().Offers;
            return !OutStock.IsEmpty() && Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetPhase() == ERunPhase::EncounterChoice;
        };
        TArray<FRunItemShopOffer> Stock;
        if (!TestTrue(TEXT("The quest town shows its shop stock"), VisitShop(Stock))) return false;
        TMap<int32, float> FinalHP;
        TMap<int32, TArray<FRunConsumableStack>> FinalConsumables;
        for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers())
        {
            FinalHP.Add(Member.SlotIndex, 40.f);
            FinalConsumables.Add(Member.SlotIndex, Member.Consumables);
        }
        if (bSkipQuest)
        {
            if (!TestTrue(TEXT("Leaving without the quest passes straight to PvP"), Fixture.Run->SkipPveQuest() && Fixture.Run->GetPhase() == ERunPhase::Map)) return false;
        }
        else
        {
            // The stock stays saved through the quest battle, its result and the return to the same town.
            // 진열은 퀘스트 전투와 결과를 거쳐 같은 마을로 돌아올 때까지 저장에 남습니다.
            if (!TestTrue(TEXT("The quest PvE is won with the stock still saved"), Fixture.BeginNextSyntheticCombat() && Fixture.Run->CompleteEncounter(ECombatResult::Victory, FinalHP, FinalConsumables) && Fixture.ReloadBoundary(*this))) return false;
            const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
            const FName RewardNode = Fixture.Run->GetGoldRewardState().NodeId;
            ExpectedGold += Fixture.Run->GetGoldRewardState().BonusGold;
            if (!TestTrue(TEXT("The reward is claimed and the Run continues"), Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, RewardNode, 0, Fixture.Error) && Fixture.Run->ContinueRun())) return false;
            const FRunEncounterProgress& Returned = Fixture.Run->GetEncounterProgress();
            if (!TestTrue(TEXT("The party is back in the quest town before PvP"), Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && Returned.TownId == TownId && Returned.AfterCompletedNodeCount == 1 && !Returned.bCompleted)) return false;
            TArray<FRunItemShopOffer> AfterQuest;
            if (!TestTrue(TEXT("The returned town reloads and reopens its shop"), Fixture.ReloadBoundary(*this) && VisitShop(AfterQuest))) return false;
            TestTrue(TEXT("Clearing the quest does not restock the town"), SameStock(Stock, AfterQuest));
        }
        TestEqual(TEXT("퀘스트 복귀와 건너뛰기에는 이자가 없다"), Fixture.Run->GetPartyMembers()[0].Gold, ExpectedGold);
        // The PvP ends the stay whether it is won or lost with a life left, and only a win is counted.
        // PvP는 이기든 목숨이 남은 채 지든 머무름을 끝내며 승리만 승수로 셉니다.
        for (TPair<int32, float>& Entry : FinalHP) Entry.Value = bLosePvp ? 0.f : 40.f;
        if (!TestTrue(TEXT("The PvP result is published"), Fixture.BeginNextSyntheticCombat() && Fixture.Run->CompleteEncounter(bLosePvp ? ECombatResult::Defeat : ECombatResult::Victory, FinalHP, FinalConsumables) && Fixture.Run->GetPhase() == ERunPhase::Result && Fixture.ReloadBoundary(*this))) return false;
        if (!TestTrue(TEXT("Either PvP result moves on to the next town"), RunRewardTests::ContinueWithFirstTown(*Fixture.Run)
            && Fixture.Run->GetPhase() == ERunPhase::EncounterChoice
            && Fixture.Run->GetEncounterProgress().AfterCompletedNodeCount == 2)) return false;
        TestEqual(TEXT("Only a won PvP counts as a win"), FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty()).PvpWins, bLosePvp ? 0 : 1);
        TestTrue(TEXT("The next town starts without kept stock and offers the next quest"), Fixture.Run->GetEncounterProgress().TownStocks.IsEmpty() && Fixture.Run->IsPveQuestAvailable());
        TArray<FRunItemShopOffer> NextTown;
        if (!TestTrue(TEXT("The next town opens a shop"), Fixture.ReloadBoundary(*this) && VisitShop(NextTown))) return false;
        TestEqual(TEXT("승패와 관계없이 다음 마을에 한 번만 이자를 지급한다"), Fixture.Run->GetPartyMembers()[0].Gold, ExpectedGold + FMath::Min(ExpectedGold / 10, 5));
        TestFalse(TEXT("The next town draws new stock"), SameStock(Stock, NextTown));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunPveDifficultyTransactionTest,"ProjectA.Run.Target.PveDifficulty.ChoiceAbortAndFrozenSave", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunPveDifficultyTransactionTest::RunTest(const FString& Parameters)
{
    for (FGameplayTag SelectedTag : {RunPveDifficulty::GetLowTag(), RunPveDifficulty::GetMediumTag(), RunPveDifficulty::GetHighTag()})
    {
        FTargetRunTransactionFixture Fixture;
        if (!TestTrue(TEXT("새 파티의 체력·피해 곡선을 저장한다"), Fixture.InitializeEveryProfession()
            && Fixture.Run->GetTargetRunState().PveDifficulty.SchemaVersion == 1
            && Fixture.Run->GetTargetRunState().PveDifficulty.HealthCurveVersion == 2)) return false;
        const FRunEncounterProgress& Progress = Fixture.Run->GetEncounterProgress();
        if (!TestTrue(TEXT("A public town visit and departure precede the difficulty choice"), Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && Progress.IsTownVisit() && Fixture.Run->SelectRunEncounter(Progress.Offers[0].EncounterId) && Fixture.Run->LeaveRunEncounter() && Fixture.Run->LeaveRunEncounter() && Fixture.Run->GetPhase() == ERunPhase::Map)) return false;
        // Town Runs fight on the plain grid for now, so the difficulty card's arena is saved but not staged.
        // 마을 Run은 당분간 기본 그리드에서 싸우므로 난이도 카드의 무대는 저장만 하고 배치하지 않습니다.
        const bool bGridArena = Fixture.Run->GetTargetRunState().IsTownRun();
        const FName Node = Fixture.Run->GetNodes()[0].NodeId;
        TStrongObjectPtr<URunSaveGame> BeforeMap(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
        if (!TestNotNull(TEXT("The stable pre-combat Map is durable"), BeforeMap.Get())) return false;
        const TArray<uint8> BeforeMapBytes = Fixture.ReadBytes();
        int32 Publications = 0;
        Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
        TestFalse(TEXT("A new PvE cannot silently choose medium when its tag is missing"), Fixture.Run->BeginEncounter(Node));
        TestFalse(TEXT("A registered non-difficulty content tag cannot start PvE"), Fixture.Run->BeginEncounter(Node, FRunEncounterOffer::GetRecoveryTag()));
        TestTrue(TEXT("Rejected choices preserve phase history rewards party bytes and publication count"), SameTargetTransactionState(*BeforeMap.Get(), *Fixture.Run.Get()) && BeforeMapBytes == Fixture.ReadBytes() && Publications == 0);
        if (!TestTrue(TEXT("An explicit high choice atomically enters preparation"), Fixture.Run->BeginEncounter(Node, RunPveDifficulty::GetHighTag()) && Fixture.Run->GetPhase() == ERunPhase::Preparing && Fixture.Run->GetTargetRunState().PveDifficulty.SelectedTags == TArray<FGameplayTag>{RunPveDifficulty::GetHighTag()})) return false;
        FName PreparedArena;
        if (!TestTrue(TEXT("Preparation resolves the high card's frozen environment before spawning"), Fixture.Run->GetCurrentCombatArenaId(PreparedArena, Fixture.Error) && (bGridArena ? PreparedArena.IsNone() : PreparedArena == Fixture.Run->GetTargetRunState().PveDifficulty.Rules[2].ArenaId && !PreparedArena.IsNone()))) return false;
        TestTrue(TEXT("Preparation retains the previous durable Map until a supported checkpoint"), BeforeMapBytes == Fixture.ReadBytes());
        const FRunTargetState BeforeAbort = Fixture.Run->GetTargetRunState();
        Publications = 0;
        FRunCheckpointStorage::FailNextWriteForTesting();
        TestFalse(TEXT("Failed cancellation cannot discard the selected difficulty from memory"), Fixture.Run->AbortEncounter());
        TestTrue(TEXT("Rejected Abort retains the selected high policy phase and original file"), Fixture.Run->GetPhase() == ERunPhase::Preparing && FRunTargetState::StaticStruct()->CompareScriptStruct(&BeforeAbort, &Fixture.Run->GetTargetRunState(), 0) && BeforeMapBytes == Fixture.ReadBytes() && Publications == 0);
        FName RetainedArena;
        TestTrue(TEXT("Failed preparation cancellation retains the same frozen environment for retry"), Fixture.Run->GetCurrentCombatArenaId(RetainedArena, Fixture.Error) && RetainedArena == PreparedArena);
        if (!TestTrue(TEXT("Abort retry commits one Map transition and removes only the unfinished choice"), Fixture.Run->AbortEncounter() && Fixture.Run->GetPhase() == ERunPhase::Map && Fixture.Run->GetTargetRunState().PveDifficulty.SelectedTags.IsEmpty() && Publications == 1)) return false;
        TestFalse(TEXT("A successfully cancelled battle cannot resolve a stale active arena on Map"), Fixture.Run->GetCurrentCombatArenaId(RetainedArena, Fixture.Error));
        Fixture.Run->OnRunStateChanged.Clear();
        if (!TestTrue(TEXT("The same node accepts a new explicit choice after a successful Abort"), Fixture.Run->BeginEncounter(Node, SelectedTag) && Fixture.Run->MarkCombatStarted())) return false;
        const FRunTargetState& Target = Fixture.Run->GetTargetRunState();
        const FRunPveDifficultyRule* Rule = Target.PveDifficulty.Rules.FindByPredicate([SelectedTag](const FRunPveDifficultyRule& Entry) { return Entry.DifficultyTag == SelectedTag; });
        TArray<FRunMonsterDefinition> Roster;
        TArray<int32> GoldChoices;
        if (!TestTrue(TEXT("선택한 난이도로 실제 편성과 보상 범위를 결정"), Rule
            && RunPveDifficulty::Resolve(Target, 0, Roster, GoldChoices, Fixture.Error)
            && !Roster.IsEmpty()
            && GoldChoices.Num() == 3)) return false;
        const FName SelectedArena = Rule->ArenaId;
        TestTrue(TEXT("Reselection resolves only the newly selected card's saved arena"), Fixture.Run->GetCurrentCombatArenaId(RetainedArena, Fixture.Error) && RetainedArena == (bGridArena ? NAME_None : SelectedArena));
        if (!TestEqual(TEXT("The selected saved curve retains all ten group references"), Rule->ReferenceHPByGroup.Num(), 10)) return false;
        const int32 Card = Target.PveDifficulty.Rules.IndexOfByPredicate([SelectedTag](const FRunPveDifficultyRule& Entry) { return Entry.DifficultyTag == SelectedTag; });
        constexpr float ExpectedTotals[] = {90.f, 176.f, 150.f};
        TArray<FRunPveDifficultyOffer> Preview;
        if (!TestTrue(TEXT("취소 전 저장으로 같은 황금밀밭 카드를 복원한다"), RunPveDifficulty::BuildOffers(BeforeMap->TargetRun, 0, Preview, Fixture.Error)
            && Preview.IsValidIndex(Card)
            && Preview[Card].EnemyCount == Roster.Num())) return false;
        float ActualTotal = 0.f;
        for (int32 Index = 0; Index < Roster.Num(); ++Index)
        {
            const FRunMonsterDefinition& Actual = Roster[Index];
            TestTrue(TEXT("표시한 개체별 능력치와 일치"), FRunMonsterDefinition::StaticStruct()->CompareScriptStruct(&Actual, &Preview[Card].EnemyRoster[Index], 0));
            ActualTotal += Actual.MaxHP;
        }
        TestEqual(TEXT("스쿼드와 관계없이 난이도별 총 체력을 유지"), ActualTotal, ExpectedTotals[Card]);
        int32 MinimumGold = MAX_int32;
        int32 MaximumGold = 0;
        for (int32 Index = 0; Index < GoldChoices.Num(); ++Index)
        {
            const int32 ExpectedGold = FMath::Max(1, FMath::RoundToInt(static_cast<double>(Target.Groups[0].GoldChoices[Index]) * Rule->GoldScale));
            TestEqual(TEXT("Gold uses the selected frozen multiplier and integer rounding"), GoldChoices[Index], ExpectedGold);
            MinimumGold = FMath::Min(MinimumGold, GoldChoices[Index]);
            MaximumGold = FMath::Max(MaximumGold, GoldChoices[Index]);
        }
        // Synthetic victory checks transaction and reward policy only, without asserting spawned combat or play quality.
        // 합성 승리는 거래와 보상 정책만 검사하며 생성된 전투나 플레이 품질을 검증했다고 취급하지 않습니다.
        if (!TestTrue(TEXT("The public result path persists the chosen difficulty and bounded common gold"), Fixture.Run->CompleteEncounter(ECombatResult::Victory) && Fixture.Run->GetGoldRewardState().BonusGold >= MinimumGold && Fixture.Run->GetGoldRewardState().BonusGold <= MaximumGold && Fixture.ReloadBoundary(*this))) return false;
        TestTrue(TEXT("Continue data retains exactly the chosen PvE difficulty"), Fixture.Run->GetTargetRunState().PveDifficulty.SelectedTags == TArray<FGameplayTag>{SelectedTag});
        TArray<FRunPveDifficultyOffer> Restored;
        if (!TestTrue(TEXT("이어하기에서도 선택한 황금밀밭 카드와 전투 정보가 같다"), RunPveDifficulty::BuildOffers(Fixture.Run->GetTargetRunState(), 0, Restored, Fixture.Error)
            && Restored.IsValidIndex(Card)
            && FRunPveDifficultyOffer::StaticStruct()->CompareScriptStruct(&Preview[Card], &Restored[Card], 0))) return false;
        TestTrue(TEXT("A saved result retains the chosen arena without consulting new creation defaults"), RunPveDifficulty::ResolveArena(Fixture.Run->GetTargetRunState(), 0, RetainedArena, Fixture.Error) && RetainedArena == SelectedArena);
        TStrongObjectPtr<URunSaveGame> Valid(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
        TStrongObjectPtr<URunSaveGame> Forged(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
        if (!Valid || !Forged) return false;
        Forged->TargetRun.PveDifficulty.SelectedTags.Add(RunPveDifficulty::GetHighTag());
        if (!TestTrue(TEXT("Only the disposable fixture file receives a fabricated future difficulty choice"), UGameplayStatics::SaveGameToSlot(Forged.Get(), Fixture.Slot, 0))) return false;
        const TArray<uint8> ForgedBytes = Fixture.ReadBytes();
        TestFalse(TEXT("A future selected difficulty cannot be accepted by saved progression validation"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
        TestTrue(TEXT("Rejected continuation preserves the active valid Run and never rewrites the malformed file"), !Fixture.Error.IsEmpty() && SameTargetTransactionState(*Valid.Get(), *Fixture.Run.Get()) && ForgedBytes == Fixture.ReadBytes());
        Forged->TargetRun = Valid->TargetRun;
        Forged->TargetRun.PveDifficulty.Rules[0].ArenaId = TEXT("UntrustedMap");
        if (!TestTrue(TEXT("Only the disposable save receives an unsupported arena ID"), UGameplayStatics::SaveGameToSlot(Forged.Get(), Fixture.Slot, 0))) return false;
        const TArray<uint8> ForgedArenaBytes = Fixture.ReadBytes();
        TestFalse(TEXT("Continue rejects a forged map reference before preparing an environment"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error));
        TestTrue(TEXT("Unsupported saved map rejection preserves active state and the supplied file"), !Fixture.Error.IsEmpty() && SameTargetTransactionState(*Valid.Get(), *Fixture.Run.Get()) && ForgedArenaBytes == Fixture.ReadBytes());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunItemRewardAtomicTest, "ProjectA.Run.Target.ItemRewards.AtomicResultAndClaimRetry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunItemRewardAtomicTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("A normal weapon-based Target Run reaches its first synthetic PvE"), Fixture.InitializeEveryProfession() && Fixture.BeginNextSyntheticCombat())) return false;
    TStrongObjectPtr<URunSaveGame> BeforeResult(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestNotNull(TEXT("The preceding stable boundary remains durable before result generation"), BeforeResult.Get())) return false;
    // Synthetic combat has no confirmed turn checkpoint, so retain the stable file separately from its current public state.
    // 합성 전투에는 확정 턴 체크포인트가 없으므로 안정된 파일과 현재 공개 상태를 따로 보관합니다.
    BeforeResult->Phase = Fixture.Run->GetPhase();
    BeforeResult->Result = Fixture.Run->GetLastResult();
    BeforeResult->CurrentNode = Fixture.Run->GetCurrentNodeId();
    BeforeResult->CurrentEncounter = Fixture.Run->GetCurrentEncounterId();
    BeforeResult->GoldRewardState = Fixture.Run->GetGoldRewardState();
    BeforeResult->TargetRun = Fixture.Run->GetTargetRunState();
    const TArray<uint8> BeforeResultBytes = Fixture.ReadBytes();
    int32 Publications = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("An injected result write failure rejects the new item and gold offer"), Fixture.Run->CompleteEncounter(ECombatResult::Victory));
    TestTrue(TEXT("Failed result publication preserves every public value, previous save bytes and event count"), SameTargetTransactionState(*BeforeResult.Get(), *Fixture.Run.Get()) && BeforeResultBytes == Fixture.ReadBytes() && Publications == 0);
    // Inspect only the unpublished test fixture value; production does not expose a reroll or pending-reward API.
    // 테스트 fixture의 미공개 값만 조회하며 운영 코드에 재추첨·대기 보상 API를 노출하지 않습니다.
    const FStructProperty* PendingProperty = FindFProperty<FStructProperty>(URunStateSubsystem::StaticClass(), TEXT("PendingGoldRewardState"));
    if (!TestTrue(TEXT("The private pending reward is reflected with its expected structure"), PendingProperty && PendingProperty->Struct == FRunGoldRewardState::StaticStruct())) return false;
    const FRunGoldRewardState Pending = *PendingProperty->ContainerPtrToValuePtr<FRunGoldRewardState>(Fixture.Run.Get());
    if (!TestTrue(TEXT("거절된 결과는 추첨한 전리품과 골드를 내부에 유지한다"), Pending.IsLoot() && Pending.HasValidChoiceCount() && Pending.BonusGold > 0)) return false;
    if (!TestTrue(TEXT("Result retry publishes the exact pending IDs grades skills and gold once"), Fixture.Run->CompleteEncounter(ECombatResult::Victory) && SameTargetRewards(Pending, Fixture.Run->GetGoldRewardState()) && Publications == 1)) return false;
    Fixture.Run->OnRunStateChanged.Clear();
    if (!Fixture.ReloadBoundary(*this)) return false;
    const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
    const FRunGoldRewardState Rewards = Fixture.Run->GetGoldRewardState();
    const TArray<uint8> BeforeClaimBytes = Fixture.ReadBytes();
    TStrongObjectPtr<URunSaveGame> BeforeClaim(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!BeforeClaim) return false;
    Publications = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("An injected claim write failure rejects the item gold and receipt together"), Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, Rewards.NodeId, 0, Fixture.Error));
    TestTrue(TEXT("Failed claim preserves inventory skills equipment balance receipt offers and save bytes"), SameTargetTransactionState(*BeforeClaim.Get(), *Fixture.Run.Get()) && BeforeClaimBytes == Fixture.ReadBytes() && Publications == 0);
    if (!TestTrue(TEXT("The same claim retries with one successful publication"), Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, Rewards.NodeId, 0, Fixture.Error) && Publications == 1)) return false;
    Fixture.Run->OnRunStateChanged.Clear();
    const FRunPartyMember& Awarded = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("재시도는 전리품 전부와 골드를 한 번만 지급하고 장착 상태를 유지한다"), Awarded.Items.Num() == Buyer.Items.Num() + Rewards.ItemChoices.Num() && RunItemShopCatalog::IsSameDefinition(Awarded.Items.Last(), Rewards.ItemChoices.Last()) && Awarded.Gold == Buyer.Gold + Rewards.BonusGold && Awarded.Skills == Buyer.Skills && Awarded.InnateSkills == Buyer.InnateSkills && FRunEquipmentState::StaticStruct()->CompareScriptStruct(&Awarded.Equipment, &Buyer.Equipment, 0));
    TestTrue(TEXT("전리품마다 같은 캐릭터의 수령 내역을 하나씩 남긴다"), Fixture.Run->GetGoldRewardState().Claims.Num() == Rewards.ItemChoices.Num() && Fixture.Run->GetGoldRewardState().Claims[0].CharacterId == Buyer.CharacterId && Fixture.Run->GetGoldRewardState().Claims.Last().ChoiceIndex == Rewards.ItemChoices.Num() - 1 && Fixture.Run->GetGoldRewardState().BonusGold == Rewards.BonusGold);
    for (int32 Index = 0; Index < Rewards.ItemChoices.Num(); ++Index)
    {
        TestTrue(TEXT("The displayed card retains its original generated copy after claiming"), RunItemShopCatalog::IsSameDefinition(Rewards.ItemChoices[Index], Fixture.Run->GetGoldRewardState().ItemChoices[Index]));
    }
    if (!Fixture.ReloadBoundary(*this)) return false;
    TStrongObjectPtr<URunSaveGame> Claimed(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Claimed) return false;
    const TArray<uint8> ClaimedBytes = Fixture.ReadBytes();
    for (int32 Choice = 0; Choice < 3; ++Choice)
    {
        TestFalse(TEXT("No card can claim another item or gold after reloading the receipt"), Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, Rewards.NodeId, Choice, Fixture.Error));
    }
    TestTrue(TEXT("Duplicate requests preserve the complete durable claim and allow Continue"), SameTargetTransactionState(*Claimed.Get(), *Fixture.Run.Get()) && ClaimedBytes == Fixture.ReadBytes() && Fixture.Run->CanContinueAfterRewards());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunItemRewardCompatibilityTest, "ProjectA.Run.Target.ItemRewards.LegacyGoldAndMalformedCopies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunItemRewardCompatibilityTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("A weapon-based target fixture creates its first PvE result"), Fixture.InitializeEveryProfession() && Fixture.BeginNextSyntheticCombat() && Fixture.Run->CompleteEncounter(ECombatResult::Victory))) return false;
    TStrongObjectPtr<URunSaveGame> Legacy(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Legacy) return false;
    // Reconstruct a saved gold-only result without changing the existing Run's weapon acquisition contract.
    // 기존 Run의 무기 획득 계약을 바꾸지 않고 저장된 골드 전용 결과를 구성합니다.
    Legacy->GoldRewardState = FRunGoldRewardState();
    Legacy->GoldRewardState.SchemaVersion = 1;
    Legacy->GoldRewardState.NodeId = Legacy->CurrentNode;
    Legacy->GoldRewardState.GoldChoices = Legacy->TargetRun.Groups[0].GoldChoices;
    const FRunPartyMember Buyer = Legacy->Party[0];
    const FRunGoldRewardState OldOffers = Legacy->GoldRewardState;
    if (!TestTrue(TEXT("Already saved gold choices load unchanged on a weapon-based Run"), FRunCheckpointStorage::Save(Legacy.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error) && SameTargetRewards(OldOffers, Fixture.Run->GetGoldRewardState()) && Fixture.ReloadBoundary(*this))) return false;
    if (!TestTrue(TEXT("A saved gold-only choice still grants its exact gold without adding an item"), Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, OldOffers.NodeId, 2, Fixture.Error) && Fixture.ReloadBoundary(*this))) return false;
    const FRunGoldRewardState OldClaim = Fixture.Run->GetGoldRewardState();
    TestTrue(TEXT("The historical offer and receipt remain schema one with no retroactive item grant"), OldClaim.SchemaVersion == 1 && OldClaim.GoldChoices == OldOffers.GoldChoices && OldClaim.ItemChoices.IsEmpty() && OldClaim.BonusGold == 0 && OldClaim.Claims.Num() == 1 && OldClaim.Claims[0].ChoiceIndex == 2 && Fixture.Run->GetPartyMembers()[0].Items.Num() == Buyer.Items.Num() && Fixture.Run->GetPartyMembers()[0].Gold == Buyer.Gold + OldOffers.GoldChoices[2]);
    TestFalse(TEXT("The historical receipt also rejects duplicate collection"), Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, OldOffers.NodeId, 0, Fixture.Error));
    if (!TestTrue(TEXT("Continue keeps the previous offer and receipt until the next combat begins"), Fixture.Run->ContinueRun() && SameTargetRewards(OldClaim, Fixture.Run->GetGoldRewardState()) && Fixture.ReloadBoundary(*this) && Fixture.BeginNextSyntheticCombat() && Fixture.Run->CompleteEncounter(ECombatResult::Victory) && Fixture.ReloadBoundary(*this))) return false;
    const FRunGoldRewardState Empty;
    TestTrue(TEXT("The intervening Snapshot offers no items gold recipients or claim requirement"), SameTargetRewards(Empty, Fixture.Run->GetGoldRewardState()) && Fixture.Run->GetGoldRewardRecipientIds().IsEmpty() && Fixture.Run->CanContinueAfterRewards() && Fixture.Run->GetPartyMembers()[0].Items.Num() == Buyer.Items.Num());
    if (!TestTrue(TEXT("Only the next PvE result adopts the new item and common-gold reward"), RunRewardTests::ContinueWithFirstTown(*Fixture.Run)
        && Fixture.BeginNextSyntheticCombat()
        && Fixture.Run->CompleteEncounter(ECombatResult::Victory)
        && Fixture.Run->GetGoldRewardState().IsLoot()
        && Fixture.ReloadBoundary(*this))) return false;
    TStrongObjectPtr<URunSaveGame> Valid(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("새 PvE 저장에 고정된 전리품이 있다"), Valid.IsValid() && Valid->GoldRewardState.HasValidChoiceCount())) return false;
    const TArray<int32>& Range = Valid->TargetRun.Groups[1].GoldChoices;
    constexpr int32 CaseCount = 5;
    RunCheckpointTests::ExpectRejections(*this, CaseCount);
    for (int32 Case = 0; Case < CaseCount; ++Case)
    {
        TStrongObjectPtr<URunSaveGame> Invalid(DuplicateObject<URunSaveGame>(Valid.Get(), GetTransientPackage()));
        FRunGoldRewardState& Rewards = Invalid->GoldRewardState;
        if (Case == 0) Rewards.BonusGold = FMath::Min3(Range[0], Range[1], Range[2]) - 1;
        else if (Case == 1) Rewards.BonusGold = FMath::Max3(Range[0], Range[1], Range[2]) + 1;
        else if (Case == 2) Rewards.ItemChoices = {Rewards.ItemChoices[0], Rewards.ItemChoices[0]};
        else if (Case == 3) Rewards.ItemChoices[0].GrantedSkills.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Validation/T12/UnknownRewardSkill.UnknownRewardSkill")));
        else
        {
            FRunGoldRewardClaim& Claim = Rewards.Claims.AddDefaulted_GetRef();
            Claim.CharacterId = Buyer.CharacterId;
            Claim.ChoiceIndex = 0;
        }
        if (!TestTrue(TEXT("A malformed disposable reward fixture can be serialized for the loader"), FRunCheckpointStorage::Save(Invalid.Get(), Fixture.Slot, Fixture.Error))) return false;
        if (!RunCheckpointTests::CheckRejectedCheckpoint(*this, Fixture, FString::Printf(TEXT("아이템 보상 저장 %d"), Case + 1))) return false;
        TestTrue(TEXT("보상 로드 거절 후 진행·소지품·잔액·진열 보존"), SameTargetTransactionState(*Valid.Get(), *Fixture.Run.Get()));
    }
    return TestTrue(TEXT("Restoring the valid frozen reward fixture allows a fresh reload"), FRunCheckpointStorage::Save(Valid.Get(), Fixture.Slot, Fixture.Error) && Fixture.ReloadBoundary(*this));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunArmorHealthTest, "ProjectA.Run.Target.Equipment.ArmorHealthAtomicRetry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunArmorHealthTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("임시 슬롯에 새 여정을 저장한다"), Fixture.InitializeEveryProfession())) return false;
    // Seed the bag from the frozen catalog so the test never relies on a random shop roll.
    // 상점 추첨에 의존하지 않도록 저장된 카탈로그에서 갑옷을 생성해 가방에 넣습니다.
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!TestTrue(TEXT("초기 저장을 읽는다"), Save.IsValid())) return false;
    const FRunItemDefinition* Base = Save->ItemShopState.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Armor_Chest_White"); });
    FRandomStream Random(1);
    FRunItemDefinition Armor;
    if (!TestTrue(TEXT("최대 체력이 증가하는 갑옷을 생성한다"), Base && RunWeaponSkillRules::Generate(*Base, Save->WeaponSkillRules, Random, Armor, Fixture.Error))) return false;
    const FGameplayTag Body = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Body"));
    FRunPartyMember& Owner = Save->Party[0];
    FRunEquipmentCommand Command;
    Command.CharacterId = Owner.CharacterId;
    Command.ItemIndex = Owner.Items.Add(Armor);
    const FRunItemDefinition* Gloves = Save->ItemShopState.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Armor_Hands_Blue_Brute"); });
    FRunItemDefinition Penalty;
    if (!TestTrue(TEXT("최대 체력 감소 장갑을 생성한다"), Gloves && RunWeaponSkillRules::Generate(*Gloves, Save->WeaponSkillRules, Random, Penalty, Fixture.Error))) return false;
    const int32 GloveIndex = Owner.Items.Add(Penalty);
    Command.TargetSlot = Body;
    Command.ExpectedRevision = Owner.Equipment.Revision;
    if (!TestTrue(TEXT("갑옷을 가진 여정을 불러온다"), FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    const FRunEncounterOffer* Shop = Fixture.Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsItemShop(); });
    if (!TestNotNull(TEXT("장비 상점이 있다"), Shop)) return false;
    const FName ShopId = Shop->EncounterId;
    if (!TestTrue(TEXT("상점에 들어간다"), Fixture.Run->SelectRunEncounter(ShopId))) return false;
    FProfessionDefinition Unarmored;
    if (!Fixture.Run->ResolveMemberProfession(Owner, Unarmored, Fixture.Error)) return false;
    if (!TestTrue(TEXT("갑옷을 장착한다"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Command, Fixture.Error))) return false;
    FProfessionDefinition Armored;
    if (!Fixture.Run->ResolveMemberProfession(Fixture.Run->GetPartyMembers()[0], Armored, Fixture.Error)) return false;
    if (!TestTrue(TEXT("갑옷은 최대 체력만 높인다"), Armored.MaxHP > Unarmored.MaxHP && Fixture.Run->GetPartyMembers()[0].CurrentHP == Owner.CurrentHP)) return false;

    // Revival fills the equipped maximum without granting PvE growth or rewards.
    // 부활로 PvE 성장과 보상 없이 장착 상태의 최대 체력까지 회복합니다.
    if (!TestTrue(TEXT("전멸 후 부활한다"), Fixture.Run->LeaveRunEncounter() && Fixture.Fight(false))) return false;
    if (!TestTrue(TEXT("같은 상점을 다시 연다"), Fixture.Advance() && Fixture.Run->SelectRunEncounter(ShopId))) return false;
    if (!Fixture.ReloadBoundary(*this)) return false;
    const TArray<FRunPartyMember> Before = Fixture.Run->GetPartyMembers();
    if (!TestEqual(TEXT("장착 후 최대 체력으로 저장된다"), Before[0].CurrentHP, Armored.MaxHP)) return false;
    Command.ExpectedRevision = Before[0].Equipment.Revision;
    Command.TargetSlot = FGameplayTag();
    const TArray<uint8> Bytes = Fixture.ReadBytes();
    int32 Publications = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 갑옷 해제를 거부한다"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Command, Fixture.Error));
    TestTrue(TEXT("실패 시 체력과 장비, 저장 파일을 보존한다"), SameTargetTransactionParty(Before, Fixture.Run->GetPartyMembers()) && Fixture.ReadBytes() == Bytes);
    TestEqual(TEXT("저장에 실패한 변경은 공개하지 않는다"), Publications, 0);
    const bool bRetried = Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Command, Fixture.Error);
    Fixture.Run->OnRunStateChanged.Clear();
    if (!TestTrue(TEXT("동일한 해제 요청을 재시도하면 한 번만 반영한다"), bRetried && Publications == 1)) return false;
    if (!Fixture.ReloadBoundary(*this)) return false;
    const FRunPartyMember Removed = Fixture.Run->GetPartyMembers()[0];
    TestFalse(TEXT("갑옷이 해제된다"), RunEquipmentRules::IsItemEquipped(Removed, Command.ItemIndex));
    TestEqual(TEXT("해제 후 초과 체력만 줄어든다"), Removed.CurrentHP, Unarmored.MaxHP);
    TestEqual(TEXT("장비 변경 횟수는 한 번만 증가한다"), Removed.Equipment.Revision, Command.ExpectedRevision + 1);
    Command.ExpectedRevision = Removed.Equipment.Revision;
    Command.TargetSlot = Body;
    FRunEquipmentCommand Stale = Command;
    Stale.ExpectedRevision = Before[0].Equipment.Revision;
    TestFalse(TEXT("이전 장비 상태에서 보낸 재장착 요청은 거부한다"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Stale, Fixture.Error));
    if (!TestTrue(TEXT("같은 갑옷을 다시 장착한다"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Command, Fixture.Error))) return false;
    if (!Fixture.ReloadBoundary(*this)) return false;
    const FRunPartyMember& Restored = Fixture.Run->GetPartyMembers()[0];
    TestEqual(TEXT("동일한 갑옷을 장착한 상태로 복원한다"), RunEquipmentRules::FindItemIndexAtSlot(Restored, Body), Command.ItemIndex);
    TestEqual(TEXT("재장착으로 체력을 회복하지 않는다"), Restored.CurrentHP, Unarmored.MaxHP);
    Command.ExpectedRevision = Restored.Equipment.Revision;
    Command.TargetSlot = FGameplayTag();
    if (!TestTrue(TEXT("다시 갑옷을 해제한다"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Command, Fixture.Error))) return false;
    Command.ExpectedRevision = Fixture.Run->GetPartyMembers()[0].Equipment.Revision;
    Command.ItemIndex = GloveIndex;
    Command.TargetSlot = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Hands"));
    if (!TestTrue(TEXT("체력 감소 장갑을 장착한다"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Command, Fixture.Error))) return false;
    FProfessionDefinition Gloved;
    if (!Fixture.Run->ResolveMemberProfession(Fixture.Run->GetPartyMembers()[0], Gloved, Fixture.Error)) return false;
    TestTrue(TEXT("장갑의 전투 체력 감소 효과는 유지한다"), Gloved.MaxHP < Unarmored.MaxHP);
    if (!Fixture.ReloadBoundary(*this)) return false;
    Command.ExpectedRevision = Fixture.Run->GetPartyMembers()[0].Equipment.Revision;
    Command.TargetSlot = FGameplayTag();
    if (!TestTrue(TEXT("체력 감소 장갑을 해제한다"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Command, Fixture.Error))) return false;
    TestEqual(TEXT("체력 감소 장비를 입었다 벗어도 체력을 잃지 않는다"), Fixture.Run->GetPartyMembers()[0].CurrentHP, Unarmored.MaxHP);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunWeaponTransactionsTest, "ProjectA.Run.Target.WeaponCopiesPurchaseEquipmentAtomicAndContinue", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunWeaponTransactionsTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!TestTrue(TEXT("Every profession initializes with the new frozen weapon contract"), Fixture.InitializeEveryProfession() && Fixture.FreezeInitialBasicShop() && Fixture.ReloadBoundary(*this))) return false;
    const FRunWeaponSkillRulesState Rules = Fixture.Run->GetWeaponSkillRules();
    TestTrue(TEXT("The delegated trial data freezes one skill and five equally weighted grades"), Fixture.Run->UsesWeaponSkills() && Rules.SchemaVersion == 1 && Rules.SkillCount == 1 && Rules.Rarities.Num() == 5 && Rules.Rarities.ContainsByPredicate([](const FRunWeaponRarityRule& Rarity) { return Rarity.BaseWeight == 1.f; }));
    for (const FRunWeaponRarityRule& Rarity : Rules.Rarities) TestEqual(TEXT("Each development grade has the same weight"), Rarity.BaseWeight, 1.f);
    TSet<FGuid> StartingIds;
    const FSoftObjectPath Unarmed = Fixture.Run->PartyDefinition->UnarmedStartingSkill.ToSoftObjectPath();
    for (const FRunPartyMember& Member : Fixture.Run->GetPartyMembers())
    {
        if (!TestTrue(TEXT("Every profession keeps innate unarmed but its equipped starting weapon replaces it"), Member.InnateSkills.Contains(Unarmed) && !Member.Skills.Contains(Unarmed) && !Member.Skills.IsEmpty() && !Member.Items.IsEmpty())) return false;
        for (const FRunItemDefinition& Item : Member.Items)
        {
            TestTrue(TEXT("All starting copies have independent persistent identities"), Item.GenerationVersion == 1
                && Item.ItemInstanceId.IsValid()
                && !StartingIds.Contains(Item.ItemInstanceId));
            if (RunEquipmentRules::IsStartingOutfit(Item))
            {
                TestTrue(TEXT("Gray clothing skips the weapon draw"), Item.RarityTag == FGameplayTag::RequestGameplayTag(TEXT("Item.Rarity.Gray")) && Item.GrantedSkills.IsEmpty());
            }
            else
            {
                TestTrue(TEXT("Starting weapons have tag-compatible fixed results"), RunWeaponSkillRules::ValidateGeneratedCopy(Item, Rules, Fixture.Error));
            }
            // Designed catalog items keep their authored skills; only legacy items draw the delegated count.
            // 기획 카탈로그 아이템은 작성된 스킬을 유지하며 기존 아이템만 위임된 개수를 추첨합니다.
            if (!Item.ItemId.IsNone()) TestTrue(TEXT("A designed starting item keeps exactly its authored skills"), Item.GrantedSkills == Item.FixedSkills);
            else TestEqual(TEXT("Only a matching legacy starting weapon receives the delegated skill count"), Item.GrantedSkills.Num(), Rules.WeaponQuery.Matches(Item.Tags) ? 1 : 0);
            StartingIds.Add(Item.ItemInstanceId);
            for (const FSoftObjectPath& Skill : Item.GrantedSkills) TestTrue(TEXT("An equipped starting weapon exposes its fixed skill"), Member.Skills.Contains(Skill));
            if (Item.Tags.HasTag(EquipmentCombatRules::CommonBowTag))
            {
                const FSoftObjectPath Shot(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Weapons/DA_BowShot.DA_BowShot"));
                TestTrue(TEXT("The common bow grants Shot without drawing another skill"), Item.GrantedSkills.IsEmpty() && Member.Skills.Contains(Shot));
            }
        }
    }
    const FRunEncounterOffer* ItemVisit = Fixture.Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag(); });
    if (!TestTrue(TEXT("The deterministic fixture opens its initial basic shop"), ItemVisit && Fixture.Run->SelectRunEncounter(ItemVisit->EncounterId) && Fixture.ReloadBoundary(*this))) return false;
    const FRunItemShopState Displayed = Fixture.Run->GetItemShopState();
    if (!TestEqual(TEXT("The new shop displays five generated fixed copies"), Displayed.Offers.Num(), 5)) return false;
    const FRunItemShopOffer Offer = Displayed.Offers[0];
    const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
    const TArray<FRunPartyMember> BeforePurchase = Fixture.Run->GetPartyMembers();
    const TArray<uint8> BeforeBytes = Fixture.ReadBytes();
    int32 Publications = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
    FRunAccountId Stranger = Buyer.OwnerAccountId;
    Stranger.Subject += TEXT("-weapon-stranger");
    TestFalse(TEXT("Generated items retain original buyer ownership checks"), Fixture.Run->PurchaseShopOffer(Stranger, Buyer.CharacterId, Offer.OfferId, Fixture.Error, Displayed.Revision));
    TestFalse(TEXT("An AI companion cannot purchase a generated copy"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, BeforePurchase[1].CharacterId, Offer.OfferId, Fixture.Error, Displayed.Revision));
    TestFalse(TEXT("A stale displayed-copy revision cannot purchase"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, Offer.OfferId, Fixture.Error, Displayed.Revision - 1));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("A failed generated-item purchase rejects its durable write"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, Offer.OfferId, Fixture.Error, Displayed.Revision));
    TestTrue(TEXT("Purchase failure preserves exact displayed results stock party balances bytes and publication count"), BeforeBytes == Fixture.ReadBytes() && SameTargetTransactionParty(BeforePurchase, Fixture.Run->GetPartyMembers()) && FRunItemShopState::StaticStruct()->CompareScriptStruct(&Displayed, &Fixture.Run->GetItemShopState(), 0) && Publications == 0);
    if (!TestTrue(TEXT("The same generated-copy purchase can retry once"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, Offer.OfferId, Fixture.Error, Displayed.Revision) && Publications == 1)) return false;
    Fixture.Run->OnRunStateChanged.Clear();
    const FRunPartyMember Purchased = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("Buying copies the displayed ID grade and skill result without granting bag skills"), Purchased.Items.Num() == Buyer.Items.Num() + 1 && RunItemShopCatalog::IsSameDefinition(Purchased.Items.Last(), Offer.Item) && Purchased.Skills == Buyer.Skills && Purchased.Gold == Buyer.Gold - Offer.Item.Price && Offer.Item.Price > 0);
    TestFalse(TEXT("An accepted displayed copy cannot be bought twice"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, Offer.OfferId, Fixture.Error, Fixture.Run->GetItemShopState().Revision));
    if (!Fixture.ReloadBoundary(*this)) return false;
    const FRunPartyMember Equipped = Fixture.Run->GetPartyMembers()[0];
    const FRunEquipmentSlot* WeaponSlot = Equipped.Equipment.Slots.FindByPredicate([&Equipped](const FRunEquipmentSlot& Slot) { return !Equipped.Items[Slot.ItemIndex].GrantedSkills.IsEmpty(); });
    if (!TestNotNull(TEXT("The initial human owns an equipped skill-bearing weapon"), WeaponSlot)) return false;
    const FGameplayTag OriginalSlot = WeaponSlot->SlotTag;
    FRunEquipmentCommand Command;
    Command.CharacterId = Buyer.CharacterId;
    Command.ItemIndex = WeaponSlot->ItemIndex;
    Command.ExpectedRevision = Equipped.Equipment.Revision;
    const TArray<FRunPartyMember> BeforeUnequip = Fixture.Run->GetPartyMembers();
    const TArray<uint8> BeforeUnequipBytes = Fixture.ReadBytes();
    Publications = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("A failed unequip cannot revoke a weapon skill"), Fixture.Run->ChangeEquipment(Buyer.OwnerAccountId, Command, Fixture.Error));
    TestTrue(TEXT("Equipment failure preserves every owned result skill revision save byte and publication"), BeforeUnequipBytes == Fixture.ReadBytes() && SameTargetTransactionParty(BeforeUnequip, Fixture.Run->GetPartyMembers()) && Publications == 0);
    if (!TestTrue(TEXT("Unequip retry commits exactly one equipment change"), Fixture.Run->ChangeEquipment(Buyer.OwnerAccountId, Command, Fixture.Error) && Publications == 1)) return false;
    const FRunPartyMember& ObservedUnequipped = Fixture.Run->GetPartyMembers()[0];
    TArray<FSoftObjectPath> RemainingSkills;
    TestTrue(TEXT("Unequip removes the requested weapon source and retains only authored innate or still-equipped skills"),
        !ObservedUnequipped.Equipment.Slots.ContainsByPredicate([&Command](const FRunEquipmentSlot& Slot) { return Slot.ItemIndex == Command.ItemIndex; })
        && RunEquipmentRules::BuildEquippedSkills(ObservedUnequipped, RemainingSkills, Fixture.Error) && ObservedUnequipped.Skills == RemainingSkills);
    TestFalse(TEXT("An accepted equipment revision cannot execute again"), Fixture.Run->ChangeEquipment(Buyer.OwnerAccountId, Command, Fixture.Error));
    Fixture.Run->OnRunStateChanged.Clear();
    if (!Fixture.ReloadBoundary(*this)) return false;
    const FRunPartyMember Unequipped = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("Unequip preserves the copy result independently of its active skill right"), RunItemShopCatalog::IsSameDefinition(Unequipped.Items[Command.ItemIndex], Equipped.Items[Command.ItemIndex]) && Unequipped.Gold == Equipped.Gold);
    Command.TargetSlot = OriginalSlot;
    Command.ExpectedRevision = Unequipped.Equipment.Revision;
    if (!TestTrue(TEXT("Re-equipping the same copy succeeds: ") + Fixture.Error.ToString(), Fixture.Run->ChangeEquipment(Buyer.OwnerAccountId, Command, Fixture.Error))) return false;
    TArray<FSoftObjectPath> ExpectedRestoredSkills;
    RunEquipmentRules::BuildEquippedSkills(Equipped, ExpectedRestoredSkills, Fixture.Error);
    TArray<FSoftObjectPath> ActualRestoredSkills = Fixture.Run->GetPartyMembers()[0].Skills;
    const auto OrderSkills = [](const FSoftObjectPath& Left, const FSoftObjectPath& Right) { return Left.ToString() < Right.ToString(); };
    ExpectedRestoredSkills.Sort(OrderSkills);
    ActualRestoredSkills.Sort(OrderSkills);
    if (!TestTrue(TEXT("Re-equipping restores the same deduplicated fixed skill set without another generation"), ActualRestoredSkills == ExpectedRestoredSkills && Fixture.ReloadBoundary(*this))) return false;
    const FRunItemShopState BeforeReroll = Fixture.Run->GetItemShopState();
    const TArray<FRunPartyMember> BeforeRerollParty = Fixture.Run->GetPartyMembers();
    const TArray<uint8> BeforeRerollBytes = Fixture.ReadBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("A failed item reroll cannot replace fixed displayed copies"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, FRunItemShopState::GetRerollOfferId(), Fixture.Error, BeforeReroll.Revision));
    TestTrue(TEXT("Reroll failure retains saved displayed copies and buyer balance"), BeforeRerollBytes == Fixture.ReadBytes() && SameTargetTransactionParty(BeforeRerollParty, Fixture.Run->GetPartyMembers()) && FRunItemShopState::StaticStruct()->CompareScriptStruct(&BeforeReroll, &Fixture.Run->GetItemShopState(), 0));
    if (!TestTrue(TEXT("A successful reroll publishes new generated copies with the frozen rules"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, FRunItemShopState::GetRerollOfferId(), Fixture.Error, BeforeReroll.Revision) && Fixture.ReloadBoundary(*this))) return false;
    for (const FRunItemShopOffer& NewOffer : Fixture.Run->GetItemShopState().Offers) TestFalse(TEXT("A reroll creates fresh display identities while acquired copies remain owned"), BeforeReroll.Offers.ContainsByPredicate([&NewOffer](const FRunItemShopOffer& OldOffer) { return OldOffer.Item.ItemInstanceId == NewOffer.Item.ItemInstanceId; }));
    TestTrue(TEXT("Continue preserves frozen rules and the purchased copy through every transaction"), FRunWeaponSkillRulesState::StaticStruct()->CompareScriptStruct(&Rules, &Fixture.Run->GetWeaponSkillRules(), 0) && RunItemShopCatalog::IsSameDefinition(Fixture.Run->GetPartyMembers()[0].Items.Last(), Offer.Item));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTargetRunRetiredMazeSaveTest, "ProjectA.Run.Target.RetiredMazeSavesAreRejected", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTargetRunRetiredMazeSaveTest::RunTest(const FString& Parameters)
{
    FTargetRunTransactionFixture Fixture;
    if (!Fixture.InitializeEveryProfession()) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Save) return false;
    // Reconstruct a saved target Run without towns, which relied on the removed encounter maze.
    // 삭제된 인카운터 미궁을 사용하던 마을 없는 목표 Run 저장을 구성합니다.
    Save->TargetRun.Towns.Reset();
    Save->EncounterProgress.SchemaVersion = 2;
    if (!TestTrue(TEXT("The disposable maze save is written"), FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error))) return false;
    TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Restored->PartyDefinition = Fixture.Run->PartyDefinition;
    Restored->EnableCheckpointSaving(Fixture.Slot);
    FText Error;
    TestFalse(TEXT("Continue rejects a saved encounter-maze Run instead of opening a level"), Restored->LoadStandaloneCheckpoint(Error));
    TestTrue(TEXT("The rejection explains that the encounter-maze Run can no longer be continued"), Error.ToString().Contains(TEXT("인카운터 미궁")));
    TestTrue(TEXT("The rejected Run is not applied to memory"), Restored->GetPhase() == ERunPhase::None && Restored->GetPartyMembers().IsEmpty());
    return true;
}

#endif
