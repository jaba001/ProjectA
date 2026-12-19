#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunEncounterPoolDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRouteRulesTest, "ProjectA.Run.Progress.RouteDefinitionBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRouteRulesTest::RunTest(const FString& Parameters)
{
    const FRunRouteDefinition& Prototype = RunProgressRules::GetPrototypeRoute();
    const FRunRouteDefinition& Legacy = RunProgressRules::GetLegacyPrototypeRoute();
    if (!TestEqual(TEXT("The production prototype contains ten combat nodes"), Prototype.Nodes.Num(), 10)) return false;
    TestEqual(TEXT("Historical saves retain the original two-node definition"), Legacy.Nodes.Num(), 2);
    TestTrue(TEXT("New and historical saved routes resolve by their preserved lengths"), RunProgressRules::GetRouteForNodes(Prototype.Nodes) == &Prototype && RunProgressRules::GetRouteForNodes(Legacy.Nodes) == &Legacy);
    TestTrue(TEXT("Only the new route repeats shops between victories"), Prototype.bRepeatEncounters && !Legacy.bRepeatEncounters);
    for (const FRunRouteDefinition* Route : {&Legacy, &Prototype})
    {
        TestEqual(TEXT("첫 승리 뒤 조우"), Route->EncounterAfterCompletedNodes, 1);
        TestEqual(TEXT("조우 후보 수 유지"), Route->EncounterOfferCount, 3);
        for (int32 Index = 0; Index < Route->Nodes.Num(); ++Index)
        {
            const FRunNodeDefinition& Node = Route->Nodes[Index];
            TestEqual(TEXT("저장한 전투 식별자 유지"), Node.NodeId.ToString(), FString::Printf(TEXT("Combat_%02d"), Index + 1));
            TestEqual(TEXT("전투 순서 표시"), Node.DisplayName.ToString(), FString::Printf(TEXT("전투 %d"), Index + 1));
            TestEqual(TEXT("기본 조우 유지"), Node.EncounterId, FName(TEXT("DefaultEncounter")));
            TestEqual(TEXT("전투 노드 유지"), Node.NodeType, ERunNodeType::Combat);
        }
    }
    FRunRouteDefinition Alternate = Legacy;
    FRunNodeDefinition Extra;
    Extra.NodeId = TEXT("Fixture_Final");
    Extra.EncounterId = TEXT("Fixture_FinalEncounter");
    Alternate.Nodes.Add(Extra);
    Alternate.Nodes[1].EncounterId = TEXT("Fixture_MiddleEncounter");
    Alternate.EncounterAfterCompletedNodes = 2;
    TArray<FRunNodeDefinition> Nodes = Alternate.Nodes;
    TArray<FName> Completed;
    FRunProgressView Progress{Nodes, Completed, NAME_None, NAME_None, ERunPhase::Map, ECombatResult::None};
    TestTrue(TEXT("A different definition controls node count and encounter identity without changing production content"), RunProgressRules::ValidateNodes(Alternate, Progress));
    TestFalse(TEXT("Existing prototype saves cannot silently acquire the alternate route"), RunProgressRules::ValidateNodes(Prototype, Progress));
    TestNull(TEXT("An unsupported saved route length cannot acquire a known route"), RunProgressRules::GetRouteForNodes(Nodes));
    TestTrue(TEXT("The alternate route starts from its empty map boundary"), RunProgressRules::ValidatePhase(Progress, true, true));
    FRunEncounterProgress Encounter;
    Encounter.SchemaVersion = 1;
    FText Error;
    if (!GetDefault<URunEncounterPoolDataAsset>()->BuildFixedOffers(Encounter.Offers, Error)) return false;
    Completed.Add(Nodes[0].NodeId);
    Progress.CurrentNode = Nodes[0].NodeId;
    Progress.CurrentEncounter = Nodes[0].EncounterId;
    Progress.Phase = ERunPhase::Result;
    Progress.Result = ECombatResult::Victory;
    TestTrue(TEXT("A result before the configured encounter boundary remains valid"), RunProgressRules::ValidatePhase(Progress, true, true) && RunProgressRules::ValidateEncounterProgress(Alternate, Progress, Encounter));
    TestTrue(TEXT("The first victory does not invent an early shop on the alternate route"), RunProgressRules::GetContinuationPhase(Alternate, Completed.Num(), Encounter) == ERunPhase::Map);
    Completed.Add(Nodes[1].NodeId);
    Progress.CurrentNode = Nodes[1].NodeId;
    Progress.CurrentEncounter = Nodes[1].EncounterId;
    TestTrue(TEXT("Result validation uses the completed node's actual encounter identifier"), RunProgressRules::ValidatePhase(Progress, true, true));
    Progress.CurrentEncounter = TEXT("DefaultEncounter");
    TestFalse(TEXT("A mismatched encounter cannot masquerade as the current result"), RunProgressRules::ValidatePhase(Progress, true, true));
    Progress.CurrentEncounter = NAME_None;
    Progress.Phase = RunProgressRules::GetContinuationPhase(Alternate, Completed.Num(), Encounter);
    TestTrue(TEXT("The configured second victory opens encounter choices"), Progress.Phase == ERunPhase::EncounterChoice && RunProgressRules::ValidateEncounterProgress(Alternate, Progress, Encounter));
    Encounter.SelectedEncounterId = Encounter.Offers[0].EncounterId;
    Progress.Phase = ERunPhase::Shop;
    TestTrue(TEXT("The chosen encounter is valid at its configured boundary"), RunProgressRules::ValidateEncounterProgress(Alternate, Progress, Encounter));
    Encounter.bCompleted = true;
    Progress.Phase = ERunPhase::Map;
    TestTrue(TEXT("Completed encounters permit the following map"), RunProgressRules::ValidatePhase(Progress, true, true) && RunProgressRules::ValidateEncounterProgress(Alternate, Progress, Encounter));
    Completed.Add(Nodes.Last().NodeId);
    Progress.CurrentNode = Nodes.Last().NodeId;
    Progress.Phase = RunProgressRules::GetContinuationPhase(Alternate, Completed.Num(), Encounter);
    TestTrue(TEXT("Completion follows the supplied route length"), Progress.Phase == ERunPhase::Complete && RunProgressRules::ValidatePhase(Progress, true, true));
    Completed[1] = TEXT("SkippedNode");
    TestFalse(TEXT("Progress must still be the exact prefix of the supplied route"), RunProgressRules::ValidateNodes(Alternate, Progress));
    TestEqual(TEXT("The alternate fixture never changes production route content"), RunProgressRules::GetPrototypeRoute().Nodes.Num(), 10);
    // A target route grows by one tier per passed PvP loss, and only whole tiers within the life bound resolve.
    // 목표 경로는 넘긴 PvP 패배마다 구간 하나씩 늘며 목숨 상한 안의 온전한 구간 수만 해석됩니다.
    const FRunRouteDefinition& Target = RunProgressRules::GetTargetRoute();
    const FRunRouteDefinition& Extended = RunProgressRules::GetTargetRoute(2);
    if (!TestTrue(TEXT("The target route starts with one tier per PvP win and adds whole tiers"), Target.Nodes.Num() == FRunTargetState::PvpWinGoal * 2 && Extended.Nodes.Num() == Target.Nodes.Num() + 4 && Extended.bTargetRun)) return false;
    TestEqual(TEXT("기본 구간에 목표 승수 표시"), Target.Nodes[0].DisplayName.ToString(), FString::Printf(TEXT("1/%d · PvE"), FRunTargetState::PvpWinGoal));
    TestEqual(TEXT("마지막 추가 구간의 상대 표시"), Extended.Nodes.Last().DisplayName.ToString(), FString(TEXT("추가 2 · 로컬 스냅샷")));
    TestTrue(TEXT("Added tiers continue the PvE and Snapshot order and identifiers"), Extended.Nodes[20].NodeId == TEXT("TargetCombat_21") && Extended.Nodes[20].EncounterId == TEXT("TargetPvE") && Extended.Nodes[23].NodeId == TEXT("TargetCombat_24") && Extended.Nodes[23].EncounterId == TEXT("TargetSnapshot"));
    TestTrue(TEXT("Saved target routes resolve by their extended lengths"), RunProgressRules::GetRouteForNodes(Target.Nodes) == &Target && RunProgressRules::GetRouteForNodes(Extended.Nodes) == &Extended);
    TArray<FRunNodeDefinition> HalfTier = Target.Nodes;
    HalfTier.Add(Extended.Nodes[20]);
    TestNull(TEXT("A route holding half a tier cannot acquire a target route"), RunProgressRules::GetRouteForNodes(HalfTier));
    TArray<FRunNodeDefinition> TooLong;
    TooLong.SetNum(FRunTargetState::MaxRouteNodeCount + 2);
    TestNull(TEXT("A route longer than every life could add cannot acquire a target route"), RunProgressRules::GetRouteForNodes(TooLong));
    FRunTargetState Lost;
    Lost.LostCombats = {1, 4, 7};
    TestTrue(TEXT("Only lost PvP battles add tiers to the expected route length"), Lost.GetExtraTiers() == 2 && Lost.GetRouteNodeCount() == Extended.Nodes.Num());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRepeatedEncounterBoundaryTest, "ProjectA.Run.Progress.RepeatedEncounterBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRepeatedEncounterBoundaryTest::RunTest(const FString& Parameters)
{
    const FRunRouteDefinition& Route = RunProgressRules::GetPrototypeRoute();
    TArray<FRunNodeDefinition> Nodes = Route.Nodes;
    TArray<FName> Completed;
    FRunProgressView Progress{Nodes, Completed, NAME_None, NAME_None, ERunPhase::Map, ECombatResult::None};
    FRunEncounterProgress Encounter;
    Encounter.SchemaVersion = 1;
    FText Error;
    if (!GetDefault<URunEncounterPoolDataAsset>()->BuildFixedOffers(Encounter.Offers, Error)) return false;
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    {
        Completed.Add(Nodes[Index].NodeId);
        Progress.CurrentNode = Nodes[Index].NodeId;
        Progress.CurrentEncounter = Nodes[Index].EncounterId;
        Progress.Phase = ERunPhase::Result;
        Progress.Result = ECombatResult::Victory;
        TestTrue(TEXT("Each result retains the completed previous shop boundary"), RunProgressRules::ValidatePhase(Progress, true, true) && RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        if (Index + 1 == Nodes.Num())
        {
            Progress.CurrentEncounter = NAME_None;
            Progress.Phase = RunProgressRules::GetContinuationPhase(Route, Completed.Num(), Encounter);
            TestTrue(TEXT("The tenth result ends with the ninth shop completed"), Progress.Phase == ERunPhase::Complete && Encounter.AfterCompletedNodeCount == 9 && RunProgressRules::ValidatePhase(Progress, true, true) && RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
            continue;
        }
        Encounter.AfterCompletedNodeCount = Completed.Num();
        Encounter.SelectedEncounterId = NAME_None;
        Encounter.bCompleted = false;
        Progress.CurrentEncounter = NAME_None;
        Progress.Phase = RunProgressRules::GetContinuationPhase(Route, Completed.Num(), Encounter);
        TestTrue(TEXT("Each of the first nine results opens its own fresh choices"), Progress.Phase == ERunPhase::EncounterChoice && RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        --Encounter.AfterCompletedNodeCount;
        TestFalse(TEXT("A stale shop boundary cannot validate the next choice screen"), RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        ++Encounter.AfterCompletedNodeCount;
        Encounter.SelectedEncounterId = Encounter.Offers[Index % Encounter.Offers.Num()].EncounterId;
        TestFalse(TEXT("A choice screen cannot contain a previously selected shop"), RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        Progress.Phase = ERunPhase::Shop;
        TestTrue(TEXT("A selection belongs to the current victory boundary"), RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        Progress.Phase = ERunPhase::Map;
        TestFalse(TEXT("The map cannot bypass leaving the selected shop"), RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
        Encounter.bCompleted = true;
        TestTrue(TEXT("Leaving each shop unlocks the following map boundary"), RunProgressRules::ValidatePhase(Progress, true, true) && RunProgressRules::ValidateEncounterProgress(Route, Progress, Encounter));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunCandidatePublicationTest, "ProjectA.Run.Persistence.CandidatePublicationPreservesAllFields", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunCandidatePublicationTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
    TStrongObjectPtr<URunStateSubsystem> Run(NewObject<URunStateSubsystem>(Instance.Get()));
    const FString Slot = TEXT("RunCandidate_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT { Run->OnRunStateChanged.Clear(); UGameplayStatics::DeleteGameInSlot(Slot, 0); };
    Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    if (!TestNotNull(TEXT("Transaction coverage uses the real party catalog"), Run->PartyDefinition.Get())) return false;
    Run->EnableCheckpointSaving(Slot);
    FRunPartyMember Member;
    Member.SlotIndex = 0;
    Member.ClassId = TEXT("Archer");
    Member.CharacterName = FText::FromString(TEXT("Candidate Archer"));
    Member.bCreated = Member.bPlayerControlled = true;
    FText Error;
    if (!Run->InitializeRun({Member}, Error) || !Run->GetSaveError().IsEmpty()) return false;
    const auto CaptureRuntime = [&Run]()
    {
        TStrongObjectPtr<URunSaveGame> Save(Run->CreateSaveData());
        TArray<uint8> Bytes;
        // Persistent editor archives mint unstored localization keys for unkeyed text; compare all runtime properties without that side effect.
        // 에디터 영속 아카이브는 키 없는 텍스트에 미반영 키를 생성하므로 그 부작용 없이 모든 런타임 속성을 비교합니다.
        FMemoryWriter Writer(Bytes, false);
        FObjectAndNameAsStringProxyArchive Archive(Writer, false);
        Archive.ArNoDelta = true;
        Save->Serialize(Archive);
        return Bytes;
    };
    const auto ReadDisk = [&Slot]()
    {
        TArray<uint8> Bytes;
        UGameplayStatics::LoadDataFromSlot(Bytes, Slot, 0);
        return Bytes;
    };
    int32 Events = 0;
    bool bObservedDurableState = false;
    bool bVerifyDurablePublication = false;
    Run->OnRunStateChanged.AddLambda([&]()
    {
        ++Events;
        if (!bVerifyDurablePublication) return;
        TStrongObjectPtr<URunSaveGame> Durable(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(ReadDisk())));
        TStrongObjectPtr<URunSaveGame> Published(Run->CreateSaveData());
        bObservedDurableState = TestNotNull(TEXT("Published state already has a readable durable record"), Durable.Get());
        if (!bObservedDurableState) return;
        // Engine property equality compares editor text values while retaining string-table and invariant distinctions.
        // 엔진 속성 비교는 문자열 테이블과 불변 텍스트 구분을 유지하며 에디터 텍스트 값을 비교합니다.
        for (TFieldIterator<FProperty> Property(URunSaveGame::StaticClass()); Property; ++Property)
        {
            bObservedDurableState &= TestTrue(FString::Printf(TEXT("Published %s agrees with the durable record before notification"), *Property->GetName()), Property->Identical_InContainer(Published.Get(), Durable.Get()));
        }
    });
    const auto VerifyTransaction = [&](const TCHAR* Label, TFunctionRef<bool()> Action)
    {
        // Preparation and combat-start notifications are transient; require durable publication only for persistence transactions.
        // 준비와 전투 시작 알림은 임시 상태이므로 저장 트랜잭션에서만 영속 기록 발행을 요구합니다.
        bVerifyDurablePublication = true;
        bObservedDurableState = false;
        ON_SCOPE_EXIT { bVerifyDurablePublication = false; };
        const TArray<uint8> BeforeRuntime = CaptureRuntime();
        const TArray<uint8> BeforeDisk = ReadDisk();
        const int32 BeforeEvents = Events;
        FRunCheckpointStorage::FailNextWriteForTesting();
        if (!TestFalse(FString(Label) + TEXT(" rejects failed persistence"), Action())) return false;
        TestTrue(FString(Label) + TEXT(" preserves every serialized runtime value and all durable bytes"), CaptureRuntime() == BeforeRuntime && ReadDisk() == BeforeDisk);
        TestTrue(FString(Label) + TEXT(" keeps saving enabled and publishes no failed state"), Run->IsCheckpointSavingEnabled() && Events == BeforeEvents && !Run->GetSaveError().IsEmpty());
        if (!TestTrue(FString(Label) + TEXT(" retries successfully after storage recovers"), Action())) return false;
        TestTrue(FString(Label) + TEXT(" publishes exactly once after disk and memory agree"), Events == BeforeEvents + 1 && bObservedDurableState && Run->GetSaveError().IsEmpty());
        return true;
    };
    if (!Run->BeginEncounter(TEXT("Combat_01"))) return false;
    if (!VerifyTransaction(TEXT("Preparation cancellation"), [&]() { return Run->AbortEncounter(); })) return false;
    if (!Run->BeginEncounter(TEXT("Combat_01")) || !Run->MarkCombatStarted()) return false;
    const TArray<uint8> BeforeVictoryRuntime = CaptureRuntime();
    const TArray<uint8> BeforeVictoryDisk = ReadDisk();
    const int32 BeforeVictoryEvents = Events;
    TestFalse(TEXT("Final HP cannot target an unknown party slot"), Run->CompleteEncounter(ECombatResult::Victory, {{4, 1.0f}}));
    TestFalse(TEXT("Negative final HP is rejected without changing the party"), Run->CompleteEncounter(ECombatResult::Victory, {{0, -1.0f}}));
    TestTrue(TEXT("Invalid final HP preserves every runtime value disk byte and publication count"), CaptureRuntime() == BeforeVictoryRuntime && ReadDisk() == BeforeVictoryDisk && Events == BeforeVictoryEvents);
    if (!VerifyTransaction(TEXT("Victory and final HP publication"), [&]() { return Run->CompleteEncounter(ECombatResult::Victory, {{0, 1.0f}}); })) return false;
    TestTrue(TEXT("A durable victory commits HP and progress without prematurely awarding gold"), Run->GetPartyMembers()[0].CurrentHP == 1.0f && Run->GetPartyMembers()[0].Gold == 10 && Run->GetCompletedNodes() == TArray<FName>{TEXT("Combat_01")} && Run->GetLastResult() == ECombatResult::Victory && Run->GetGoldRewardState().Claims.IsEmpty());
    const TArray<uint8> VictoryRuntime = CaptureRuntime();
    const TArray<uint8> VictoryDisk = ReadDisk();
    const int32 VictoryEvents = Events;
    TestFalse(TEXT("A duplicate result cannot replace committed HP or reroll rewards"), Run->CompleteEncounter(ECombatResult::Victory, {{0, 99.0f}}));
    TestTrue(TEXT("Duplicate victory preserves HP rewards progress and durable bytes"), CaptureRuntime() == VictoryRuntime && ReadDisk() == VictoryDisk && Events == VictoryEvents);
    const FRunAccountId Account = Run->GetPartyMembers()[0].OwnerAccountId;
    const FGuid CharacterId = Run->GetPartyMembers()[0].CharacterId;
    if (!VerifyTransaction(TEXT("Reward claim"), [&]() { return Run->SelectGoldReward(Account, CharacterId, TEXT("Combat_01"), 0, Error); })) return false;
    if (!VerifyTransaction(TEXT("Continue"), [&]() { return Run->ContinueRun(); })) return false;
    if (!VerifyTransaction(TEXT("Shop selection"), [&]() { return Run->SelectRunEncounter(TEXT("Shop_01")); })) return false;
    const FName SkillOffer = Run->GetSkillShopState().Offers[0].OfferId;
    if (!VerifyTransaction(TEXT("Skill purchase"), [&]() { return Run->PurchaseShopOffer(Account, CharacterId, SkillOffer, Error, Run->GetSkillShopState().Revision); })) return false;
    if (!VerifyTransaction(TEXT("Recovery purchase"), [&]() { return Run->PurchaseShopOffer(Account, CharacterId, FRunSkillShopState::GetRecoveryOfferId(), Error, Run->GetSkillShopState().Revision); })) return false;
    if (!VerifyTransaction(TEXT("Shop departure"), [&]() { return Run->LeaveRunEncounter(); })) return false;
    if (!Run->BeginEncounter(TEXT("Combat_02")) || !Run->MarkCombatStarted()) return false;
    const int32 GoldBeforeDefeat = Run->GetPartyMembers()[0].Gold;
    if (!VerifyTransaction(TEXT("Defeat and final HP publication"), [&]() { return Run->CompleteEncounter(ECombatResult::Defeat, {{0, 0.0f}}); })) return false;
    TestTrue(TEXT("A durable defeat commits death without gold rewards or additional completed nodes"), Run->GetPartyMembers()[0].CurrentHP == 0.0f && Run->GetPartyMembers()[0].Gold == GoldBeforeDefeat && Run->GetCompletedNodes() == TArray<FName>{TEXT("Combat_01")} && Run->GetLastResult() == ECombatResult::Defeat && Run->GetGoldRewardState().GoldChoices.IsEmpty() && Run->GetGoldRewardState().Claims.IsEmpty());
    return true;
}

#endif
