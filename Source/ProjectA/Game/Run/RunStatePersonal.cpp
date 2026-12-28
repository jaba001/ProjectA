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
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::VoteQuest(const FRunAccountId& AccountId, FGameplayTag Choice, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 퀘스트에 투표할 수 없습니다."));
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun() || bManagedResumePending
        || !UsesPersonalTown() || Phase != ERunPhase::EncounterChoice
        || !IsPveQuestAvailable() || QuestVote.Decision.IsValid()) return false;
    const TArray<FRunAccountId> Voters = GetHumanAccounts();
    if (!Voters.Contains(AccountId)) return false;
    OutError = FText::FromString(TEXT("표시된 난이도나 건너뛰기 중 하나를 골라 주세요."));
    const bool bDifficulty = TargetRun.PveDifficulty.Rules.ContainsByPredicate([Choice](const FRunPveDifficultyRule& Rule) { return Rule.DifficultyTag == Choice; });
    if (!bDifficulty && Choice != RunPveDifficulty::GetSkippedTag()) return false;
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
        || !UsesPersonalTown() || Phase != ERunPhase::EncounterChoice
        || !IsPveQuestAvailable()) return false;
    if (!QuestVote.Decision.IsValid())
    {
        // A resumed party may have lost the only human who had not voted yet.
        // 재개한 파티에서 아직 투표하지 않은 사람만 빠졌을 수 있습니다.
        FRunQuestVoteState Candidate = QuestVote;
        FRandomStream Random(ProjectARandom::NewSeed());
        if (!RunPersonalRules::Decide(Candidate, GetHumanAccounts(), Random, bTimeUp)) return false;
        TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
        Save->QuestVote = MoveTemp(Candidate);
        if (!CommitSaveCandidate(Save.Get(), SaveError)) return false;
    }
    return QuestVote.Decision == RunPveDifficulty::GetSkippedTag() ? SkipPveQuest() : LeaveTownBuilding();
}
