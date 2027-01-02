#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunPersonalScope.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Engine/World.h"
#include "Types/ProjectARandom.h"
#include "UObject/StrongObjectPtr.h"

bool URunStateSubsystem::UsesPersonalTown() const
{
    return RunPersonalRules::Uses(RunIdentity, TargetRun);
}

const FRunPersonalState* URunStateSubsystem::FindPersonalState(FGuid CharacterId) const
{
    return PersonalStates.FindByPredicate([CharacterId](const FRunPersonalState& State) { return State.CharacterId == CharacterId; });
}

bool URunStateSubsystem::ReadPersonal(FGuid CharacterId, TFunctionRef<void()> Reader)
{
    const FPersonalScope Personal(*this, CharacterId);
    if (!Personal.IsOpen()) return false;
    Reader();
    return true;
}

TArray<FRunAccountId> URunStateSubsystem::GetHumanAccounts() const
{
    TArray<FRunAccountId> Accounts;
    for (const FGuid& CharacterId : GetHumanLoadoutCharacterIds())
    {
        const FRunPartyMember* Member = PartyMembers.FindByPredicate([&CharacterId](const FRunPartyMember& Entry) { return Entry.CharacterId == CharacterId; });
        if (Member) Accounts.AddUnique(Member->OwnerAccountId);
    }
    return Accounts;
}

bool URunStateSubsystem::SuspendTownFor(const FRunAccountId& AccountId)
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !UsesPersonalTown()
        || (!IsTownStayOpen() && Phase != ERunPhase::Result)
        || AccountId == RunIdentity.HostAccountId
        || !GetHumanAccounts().Contains(AccountId)) return false;
    MissingTownAccounts.AddUnique(AccountId);
    bTownPaused = true;
    // A failed checkpoint must never let the clock start running again.
    // 체크포인트 기록이 실패해도 체류 시계는 멈춘 상태를 유지합니다.
    if (bCheckpointSaving)
    {
        FText Error;
        SaveCheckpoint(Error);
    }
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ConfirmTownReturn(const FRunAccountId& AccountId)
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || (!IsTownStayOpen() && Phase != ERunPhase::Result)
        || !MissingTownAccounts.Remove(AccountId)) return false;
    if (MissingTownAccounts.IsEmpty()) bTownPaused = false;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ResumeTown(const FRunAccountId& Host)
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !bTownPaused
        || !IsTownStayOpen()
        || Host != RunIdentity.HostAccountId
        || (bManagedRun && !HasManagedLease())) return false;
    bTownPaused = false;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ConvertMissingToAI(const FRunAccountId& Host, const FRunAccountId& AccountId, FText& OutError)
{
    OutError = FText::FromString(TEXT("방장만 연결이 끊긴 참가자를 AI로 전환할 수 있습니다."));
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !IsTownStayOpen()
        || Host != RunIdentity.HostAccountId
        || Host == AccountId
        || !MissingTownAccounts.Contains(AccountId)
        || !Participation.HumanParticipants.Contains(AccountId)
        || (bManagedRun && !HasManagedLease())) return false;

    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->Participation.HumanParticipants.Remove(AccountId);
    for (FRunPersonalState& State : Save->PersonalStates)
    {
        const FRunPartyMember* Member = Save->Party.FindByPredicate([&State](const FRunPartyMember& Entry) { return Entry.CharacterId == State.CharacterId; });
        if (!Member || Member->OwnerAccountId != AccountId) continue;
        State.OpenEncounterId = NAME_None;
        State.bQuestBoard = false;
        State.bPvpReady = false;
    }
    if (!Save->QuestVote.Decision.IsValid()) Save->QuestVote.Votes.RemoveAll([&AccountId](const FRunQuestVote& Vote) { return Vote.AccountId == AccountId; });
    // Only remove a disconnected human. The same host keeps its lease, epoch and original character owners.
    // 연결이 끊긴 인간만 제외하며 현재 방장의 실행 권한·세대와 캐릭터의 원래 소유자를 유지합니다.
    MissingTownAccounts.Remove(AccountId);
    if (CommitSaveCandidate(Save.Get(), OutError, ESavePolicy::ConvertTownParticipant)) return true;
    MissingTownAccounts.AddUnique(AccountId);
    return false;
}

bool URunStateSubsystem::IsTownPartyReady() const
{
    if (!UsesPersonalTown()
        || bTownPaused
        || !MissingTownAccounts.IsEmpty()
        || Phase != ERunPhase::EncounterChoice
        || CompletedNodes.Num() % 2 != 1) return false;
    const TArray<FGuid> Humans = GetHumanLoadoutCharacterIds();
    for (const FGuid& Character : Humans)
    {
        const FRunPersonalState* State = FindPersonalState(Character);
        if (!State || !State->bPvpReady) return false;
    }
    return !Humans.IsEmpty();
}

bool URunStateSubsystem::ReadyForTownPvp(const FRunAccountId& AccountId, FName ExpectedNodeId, FText& OutError)
{
    OutError = FText::FromString(TEXT("퀘스트에서 돌아온 뒤 본인만 출발 준비를 할 수 있습니다."));
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun()
        || bManagedResumePending
        || !UsesPersonalTown()
        || Phase != ERunPhase::EncounterChoice
        || CompletedNodes.Num() % 2 != 1
        || !Nodes.IsValidIndex(CompletedNodes.Num())
        || Nodes[CompletedNodes.Num()].NodeId != ExpectedNodeId
        || MissingTownAccounts.Contains(AccountId)
        || !GetHumanAccounts().Contains(AccountId)) return false;
    const FRunPartyMember* Member = PartyMembers.FindByPredicate([&AccountId](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.OwnerAccountId == AccountId; });
    const FRunPersonalState* State = Member ? FindPersonalState(Member->CharacterId) : nullptr;
    if (!State || State->bPvpReady) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->PersonalStates[State - PersonalStates.GetData()].bPvpReady = true;
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::EnterTownBuilding(const FRunAccountId& AccountId, FGuid CharacterId, FName EncounterId, FText& OutError)
{
    if (!CanChangeEquipment(AccountId, CharacterId, OutError)) return false;
    const FPersonalScope Personal(*this, CharacterId);
    const FRunPersonalState* State = FindPersonalState(CharacterId);
    OutError = FText::FromString(TEXT("지금은 이 건물에 들어갈 수 없습니다."));
    if (!Personal.IsOpen() || !State || State->bQuestBoard || State->ShopRevision == MAX_int32) return false;
    SaveError = OutError;
    if (SelectRunEncounter(EncounterId))
    {
        OutError = FText::GetEmpty();
        return true;
    }
    OutError = SaveError;
    return false;
}

bool URunStateSubsystem::ExitTownBuilding(const FRunAccountId& AccountId, FGuid CharacterId, FText& OutError)
{
    if (!CanChangeEquipment(AccountId, CharacterId, OutError)) return false;
    const FPersonalScope Personal(*this, CharacterId);
    OutError = FText::FromString(TEXT("이용 중인 건물이 없습니다."));
    if (!Personal.IsOpen() || Phase != ERunPhase::Shop) return false;
    if (LeaveTownBuilding())
    {
        OutError = FText::GetEmpty();
        return true;
    }
    OutError = SaveError;
    return false;
}

bool URunStateSubsystem::ShowQuestBoard(const FRunAccountId& AccountId, FGuid CharacterId, bool bOpen, FText& OutError)
{
    if (!CanChangeEquipment(AccountId, CharacterId, OutError)) return false;
    const FRunPersonalState* State = FindPersonalState(CharacterId);
    OutError = FText::FromString(TEXT("지금은 퀘스트 게시판을 볼 수 없습니다."));
    if (!UsesPersonalTown() || !State || State->bQuestBoard == bOpen || !State->OpenEncounterId.IsNone() || (bOpen && !IsPveQuestAvailable())) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->PersonalStates[State - PersonalStates.GetData()].bQuestBoard = bOpen;
    if (!bOpen && !RunGladiators::Recover(*Save, OutError)) return false;
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::VoteQuest(const FRunAccountId& AccountId, FGameplayTag Choice, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 퀘스트에 투표할 수 없습니다."));
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun() || bManagedResumePending
        || !UsesPersonalTown() || Phase != ERunPhase::EncounterChoice
        || GetTownSecondsLeft() <= 0.f
        || !IsPveQuestAvailable() || QuestVote.Decision.IsValid()) return false;
    const TArray<FRunAccountId> Voters = GetHumanAccounts();
    if (!Voters.Contains(AccountId) || MissingTownAccounts.Contains(AccountId)) return false;
    OutError = FText::FromString(TEXT("표시된 난이도나 건너뛰기 중 하나를 골라 주세요."));
    const bool bDifficulty = TargetRun.PveDifficulty.Rules.ContainsByPredicate([Choice](const FRunPveDifficultyRule& Rule) { return Rule.DifficultyTag == Choice; });
    if (!bDifficulty && (Choice != RunPveDifficulty::GetSkippedTag() || RunCompanions::IsTrial(TargetRun, CompletedNodes.Num()))) return false;
    if (bDifficulty && !RunGladiators::Allows(TargetRun, CompletedNodes.Num(), Choice)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunQuestVote* Vote = Save->QuestVote.Votes.FindByPredicate([&AccountId](const FRunQuestVote& Entry) { return Entry.AccountId == AccountId; });
    if (!Vote)
    {
        Vote = &Save->QuestVote.Votes.AddDefaulted_GetRef();
        Vote->AccountId = AccountId;
    }
    Vote->Choice = Choice;
    FRandomStream Random(ProjectARandom::NewSeed());
    RunPersonalRules::Decide(Save->QuestVote, Voters, Random);
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::ApplyQuestDecision(bool bTimeUp)
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || bTownPaused
        || !MissingTownAccounts.IsEmpty()
        || !UsesPersonalTown() || Phase != ERunPhase::EncounterChoice
        || !IsPveQuestAvailable()) return false;
    if (!QuestVote.Decision.IsValid())
    {
        // A resumed party may have lost the only human who had not voted yet.
        // 재개한 파티에서 아직 투표하지 않은 사람만 빠졌을 수 있습니다.
        FRunQuestVoteState Candidate = QuestVote;
        FRandomStream Random(HashCombineFast(TargetRun.EncounterSeed, CompletedNodes.Num()));
        if (bTimeUp && Candidate.Votes.IsEmpty()
            && RunCompanions::IsTrial(TargetRun, CompletedNodes.Num())) Candidate.Decision = RunPveDifficulty::GetLowTag();
        else if (!RunPersonalRules::Decide(Candidate, GetHumanAccounts(), Random, bTimeUp)) return false;
        TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
        Save->QuestVote = MoveTemp(Candidate);
        if (!CommitSaveCandidate(Save.Get(), SaveError)) return false;
    }
    return QuestVote.Decision == RunPveDifficulty::GetSkippedTag() ? SkipPveQuest() : LeaveTownBuilding();
}
