#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/RunRewardTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunPvpDummies.h"
#include "Game/Run/RunPvpMatch.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Misc/ScopeExit.h"
#include "SnapshotTestHelpers.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    UPartyDefinitionDataAsset* LoadDummyTestParty()
    {
        return LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    }

    bool MakeDummyTestState(int32 Rating, FRunTargetState& OutState, FText& OutError)
    {
        return GetDefault<UTargetRunDefinitionDataAsset>()->BuildState(OutState, OutError)
            && RunLevelDesign::Load(OutState, 4, OutError)
            && RunPvpMatch::LoadFromRules(SnapshotTests::MakeMatchRules(), Rating, OutState, OutError);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunPvpDummyTableTest, "ProjectA.Run.PvpDummies.EveryDummyCanFight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunPvpDummyTableTest::RunTest(const FString& Parameters)
{
    FText Error;
    FRunTargetState State;
    const UPartyDefinitionDataAsset* Party = LoadDummyTestParty();
    TArray<FRunItemDefinition> Items;
    if (!TestNotNull(TEXT("파티 카탈로그"), Party)
        || !TestTrue(TEXT("Run 상태 준비"), MakeDummyTestState(1000, State, Error))
        || !TestTrue(TEXT("장비 카탈로그"), RunItemShopCatalog::Load(Items, Error))) return false;
    const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(State.OpponentCatalog.TryLoad());
    if (!TestNotNull(TEXT("상대 카탈로그"), Catalog)) return false;

    TSet<FName> Ids;
    TSet<FString> Owners;
    FSnapshotItemCatalog Shared;
    for (int32 Stage = 1; Stage <= 10; ++Stage)
    {
        TArray<FPartySnapshotCandidate> Candidates;
        if (!TestTrue(TEXT("더미 표 읽기 ") + Error.ToString(), RunPvpDummies::BuildCandidates(State, Stage, *Party, Candidates, Error))) return false;
        TestEqual(FString::Printf(TEXT("%d회차 유저 수"), Stage), Candidates.Num(), 20);
        for (const FPartySnapshotCandidate& Candidate : Candidates)
        {
            const FPartySnapshot& Snapshot = Candidate.Snapshot;
            const FString Label = Snapshot.SnapshotId.ToString();
            Ids.Add(Snapshot.SnapshotId);
            Owners.Add(Snapshot.OwnerName);
            TestEqual(Label + TEXT(" 파티원 수"), Snapshot.Members.Num(), 4);
            TestTrue(Label + TEXT(" 출전 가능 ") + Error.ToString(), Catalog->ValidateForEncounter(Snapshot, 4, Error, &Shared));
            for (const FPartySnapshotMember& Member : Snapshot.Members)
            {
                FRunPartyMember Wearer;
                SnapshotLoadout::BuildMember(Member, {}, Items, Wearer);
                TestEqual(Label + TEXT(" 저장 장비 전부 착용 ") + Member.CharacterName, Wearer.Equipment.Slots.Num(), Member.EquipmentIds.Num());
                FSnapshotResolvedBuild Build;
                if (!TestTrue(Label + TEXT(" 장비 해석"), Catalog->ResolveBuild(Member, Build, Error, &Shared, false))) continue;
                const float Expected = Member.Stats.CurrentHP / Member.Stats.MaxHP;
                TestTrue(Label + TEXT(" 장비를 더해도 체력 비율 유지"), FMath::IsNearlyEqual(Build.Stats.CurrentHP / Build.Stats.MaxHP, Expected, 0.01f));
                TestFalse(Label + TEXT(" 무기 스킬 사용"), Build.Skills.Contains(Catalog->Skills.FindRef(TEXT("DefaultAttack"))));
            }
        }
    }
    TestEqual(TEXT("서로 다른 더미"), Ids.Num(), 200);
    TestEqual(TEXT("서로 다른 유저 이름"), Owners.Num(), 200);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunPvpDummyMatchTest, "ProjectA.Run.PvpDummies.MatchedAtEveryRating", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunPvpDummyMatchTest::RunTest(const FString& Parameters)
{
    const UPartyDefinitionDataAsset* Party = LoadDummyTestParty();
    if (!TestNotNull(TEXT("파티 카탈로그"), Party)) return false;
    for (const int32 Rating : {1000, 1130, 2600})
    {
        FText Error;
        FRunTargetState State;
        if (!TestTrue(TEXT("Run 상태 준비"), MakeDummyTestState(Rating, State, Error))) return false;
        TSet<FName> Met;
        double Longest = 0.0;
        for (int32 Round = 0; Round < 12; ++Round)
        {
            const int32 CombatIndex = Round * 2 + 1;
            const double Started = FPlatformTime::Seconds();
            TArray<FPartySnapshotCandidate> Candidates;
            const bool bAssigned = RunPvpDummies::BuildCandidates(State, State.GetPvpStage(CombatIndex), *Party, Candidates, Error)
                && RunPvpMatch::Assign(State, CombatIndex, Candidates, {}, *Party, Error);
            Longest = FMath::Max(Longest, FPlatformTime::Seconds() - Started);
            if (!TestTrue(TEXT("파티 복제 없이 상대 배정 ") + Error.ToString(), bAssigned && State.PvpMatch.Rounds.Num() == Round + 1)) return false;
            const FPartySnapshotMatch& Match = State.PvpMatch.Rounds.Last();
            TestFalse(TEXT("한 Run에서 같은 유저를 다시 만나지 않음"), Met.Contains(Match.Snapshot.SnapshotId));
            Met.Add(Match.Snapshot.SnapshotId);
            TestFalse(TEXT("상대 유저 이름 기록"), Match.Snapshot.OwnerName.IsEmpty());
            TestTrue(TEXT("상대 평점이 매칭 범위 안"), Match.Rating >= 1000 && FMath::Abs(Match.Rating - Rating) <= 400);
        }
        AddInfo(FString::Printf(TEXT("[PvpDummies] Rating=%d LongestAssignMs=%.1f"), Rating, Longest * 1000.0));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunPvpDummyDepartureTest, "ProjectA.Run.PvpDummies.MetAndSavedAtDeparture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunPvpDummyDepartureTest::RunTest(const FString& Parameters)
{
    const FString Slot = TEXT("PvpDummyTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(Slot, 0); };
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
    TStrongObjectPtr<URunStateSubsystem> Run(NewObject<URunStateSubsystem>(Instance.Get()));
    Run->PartyDefinition = LoadDummyTestParty();
    Run->EnableCheckpointSaving(Slot);
    Run->EnablePvpDummies();
    TArray<FRunPartyMember> Party;
    for (const FName ClassId : {FName(TEXT("Warrior")), FName(TEXT("Mage"))})
    {
        FRunPartyMember& Member = Party.AddDefaulted_GetRef();
        Member.SlotIndex = Party.Num() - 1;
        Member.ClassId = ClassId;
        Member.CharacterName = FText::FromName(ClassId);
        Member.bCreated = true;
        Member.bPlayerControlled = Member.SlotIndex == 0;
    }
    FText Error;
    if (!TestTrue(TEXT("Run 시작 ") + Error.ToString(), Run->InitializeTargetRun(Party, Error))) return false;
    // Skipping the first quest sets out for the first PvP at once.
    // 첫 퀘스트를 건너뛰면 곧바로 첫 PvP로 출발합니다.
    if (!TestTrue(TEXT("첫 PvP로 출발 ") + Run->GetSaveError().ToString(), Run->SkipPveQuest())) return false;
    const TArray<FPartySnapshotMatch>& Rounds = Run->GetTargetRunState().PvpMatch.Rounds;
    if (!TestEqual(TEXT("상대 배정"), Rounds.Num(), 1)) return false;
    const FPartySnapshot Met = Rounds[0].Snapshot;
    TestTrue(TEXT("내 파티 복제가 아닌 더미 유저"), !Rounds[0].IsPartyMirror() && Met.SnapshotId.ToString().StartsWith(TEXT("Dummy_")));
    TestEqual(TEXT("대전 화면에 유저 이름 전달"), FGameplayViewState::FromRun(Run.Get(), FText::GetEmpty()).SnapshotOpponentName, Met.OwnerName);

    TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Instance.Get()));
    Restored->PartyDefinition = Run->PartyDefinition;
    Restored->EnableCheckpointSaving(Slot);
    if (!TestTrue(TEXT("저장 복원 ") + Error.ToString(), Restored->LoadStandaloneCheckpoint(Error))) return false;
    TestTrue(TEXT("복원 후 같은 상대"), SnapshotTests::SameSnapshot(Restored->GetTargetRunState().PvpMatch.Rounds[0].Snapshot, Met));

    // Win against the saved opponent, take one worn item and carry the result across a reload.
    // 저장된 상대를 이기고 착용 장비 하나를 약탈한 뒤 다시 불러와도 유지되는지 확인합니다.
    const FName Node = Run->GetNodes()[1].NodeId;
    if (!TestTrue(TEXT("첫 PvP 승리 ") + Run->GetSaveError().ToString(), Run->BeginEncounter(Node) && Run->MarkCombatStarted() && Run->CompleteEncounter(ECombatResult::Victory))) return false;
    const FRunGoldRewardState Plunder = Run->GetGoldRewardState();
    if (!TestTrue(TEXT("상대 장비를 약탈 후보로 제시하고 선택 전에는 계속할 수 없다"), Plunder.IsPlunder() && Plunder.HasValidChoiceCount() && !Run->CanContinueAfterRewards())) return false;
    if (!TestTrue(TEXT("선택 전 저장 복원 ") + Error.ToString(), Restored->LoadStandaloneCheckpoint(Error))) return false;
    TestTrue(TEXT("재접속해도 후보를 다시 뽑지 않는다"), FRunGoldRewardState::StaticStruct()->CompareScriptStruct(&Plunder, &Restored->GetGoldRewardState(), 0));
    const FRunPartyMember Owner = Restored->GetPartyMembers()[0];
    const FRunPartyMember AllyBefore = Restored->GetPartyMembers()[1];
    const int32 Choice = Plunder.ItemChoices.Num() - 1;
    if (!TestTrue(TEXT("약탈 선택 ") + Error.ToString(), Restored->SelectGoldReward(Owner.OwnerAccountId, Owner.CharacterId, Node, Choice, Error))) return false;
    TestFalse(TEXT("두 번 약탈할 수 없다"), Restored->SelectGoldReward(Owner.OwnerAccountId, Owner.CharacterId, Node, 0, Error));
    const FRunPartyMember& Looted = Restored->GetPartyMembers()[0];
    TestTrue(TEXT("고른 장비 하나만 새 사본으로 받고 골드는 그대로다"), Looted.Items.Num() == Owner.Items.Num() + 1 && RunItemShopCatalog::IsSameDefinition(Looted.Items.Last(), Plunder.ItemChoices[Choice]) && Looted.Gold == Owner.Gold);
    TestTrue(TEXT("상대 기록 보존"), SnapshotTests::SameSnapshot(Restored->GetTargetRunState().PvpMatch.Rounds[0].Snapshot, Met));
    if (!TestTrue(TEXT("다음 마을로 진행 ") + Restored->GetSaveError().ToString(), RunRewardTests::ContinueWithFirstTown(*Restored) && Run->LoadStandaloneCheckpoint(Error))) return false;
    // The companion takes one worn item of its own when the party moves on, with no gold beyond interest.
    // 동료는 다음 마을로 갈 때 상대 착용 장비 하나를 따로 약탈하며 이자 외의 골드는 받지 않습니다.
    const FRunPartyMember& Ally = Run->GetPartyMembers()[1];
    TestTrue(TEXT("동료도 상대 착용 장비 하나를 약탈한다"), Ally.Items.Num() == AllyBefore.Items.Num() + 1 && Met.Members.ContainsByPredicate([&Ally](const FPartySnapshotMember& Member) { return Member.EquipmentIds.Contains(Ally.Items.Last().ItemId); }));
    TestEqual(TEXT("동료의 약탈에는 골드가 없다"), Ally.Gold, AllyBefore.Gold + RunTownEffects::GoldInterest(AllyBefore));
    TestTrue(TEXT("진행 후에도 약탈품과 수령 내역이 저장된다"), Run->GetPartyMembers()[0].Items.Num() == Looted.Items.Num() && Run->GetGoldRewardState().Claims.Num() == 1);
    TestTrue(TEXT("약탈 뒤 퀘스트를 건너뛸 수 있다"), Run->SkipPveQuest() && Run->GetGoldRewardState().SchemaVersion == 0);
    return true;
}

#endif