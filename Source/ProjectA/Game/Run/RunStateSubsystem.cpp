#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunStateValidation.h"
#include "ProjectA.h"
#include "Types/ProjectARandom.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/RunSaveFormat.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunPersonalScope.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunRobots.h"
#include "Game/Run/RunTownMiddleEvents.h"
#include "Game/Run/RunPvpMatch.h"
#include "Game/Run/RunPvpDummies.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWeaponOrders.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunTownEarlyEvents.h"
#include "Game/Run/RunTownRituals.h"
#include "Game/Run/RunTownFair.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownPairs.h"
#include "Game/Run/RunWorkshop.h"
#include "Game/Run/RunTownContracts.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunEncounterPoolDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/StrongObjectPtr.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Unit/UnitDataRules.h"

void URunStateSubsystem::ClearRunMemory()
{
    bCheckpointSaving = false;
    RunIdentity = FRunIdentityData();
    Participation = FRunParticipationData();
    EncounterProgress = FRunEncounterProgress();
    TargetRun = FRunTargetState();
    ValidationAssets.Reset();
    SkillShopState = FRunSkillShopState();
    ItemShopState = FRunItemShopState();
    CachedItemShopReroll.Reset();
    WeaponSkillAcquisitionVersion = 0;
    WeaponSkillRules = FRunWeaponSkillRulesState();
    GoldRewardState = FRunGoldRewardState();
    PendingGoldRewardState = FRunGoldRewardState();
    PendingPersonalRewards.Reset();
    PersonalStates.Reset();
    QuestVote = FRunQuestVoteState();
    MissingTownAccounts.Reset();
    bTownPaused = false;
    ActivePersonalId.Invalidate();
    CachedPersonalRerolls.Reset();
    ChoiceLog = FRunChoiceLog();
    PartyMembers.Reset();
    Nodes.Reset();
    CompletedNodes.Reset();
    CurrentNodeId = CurrentEncounterId = NAME_None;
    TownSecondsLeft = -1.f;
    Phase = ERunPhase::None;
    LastResult = ECombatResult::None;
    CombatReport = FCombatReport();
    CombatCheckpoint = FCombatCheckpointData();
    PendingRating = FRunRatingSettlement();
    SaveError = FText::GetEmpty();
}

void URunStateSubsystem::ResetDevelopmentRun()
{
    if (!UDevelopmentCoopSubsystem::IsAvailable() || bManagedRun || ManagedLease) return;
    SaveSlot = ResolveCheckpointSlot(FCommandLine::Get());
    ClearRunMemory();
    PartyDefinition = nullptr;
    OnRunStateChanged.Broadcast();
}

namespace
{
    bool IsValidLocalCaller(const FLocalDevelopmentCallerContext& Context)
    {
        if (!FLocalRunAuthorityStore(Context.StoreNamespace).IsValid() || Context.AccountId.Provider != TEXT("Development") || Context.AccountId.Subject.IsEmpty() || Context.AccountId.Subject.Len() > 256) return false;
        for (TCHAR Character : Context.AccountId.Subject)
        {
            if (Character < 33 || Character > 126) return false;
        }
        return true;
    }
}

URunStateSubsystem::URunStateSubsystem()
{
    SaveSlot = ResolveCheckpointSlot(FCommandLine::Get());
}

void URunStateSubsystem::Deinitialize()
{
    ClearManagedMenuTravel();
    OnRunStateChanged.Clear();
    CloseManagedRun();
    Super::Deinitialize();
}

FString URunStateSubsystem::ResolveCheckpointSlot(const TCHAR* CommandLine)
{
    FString ExplicitSlot;
    if (FParse::Value(CommandLine, TEXT("ProjectASaveSlot="), ExplicitSlot) && !ExplicitSlot.TrimStartAndEnd().IsEmpty())
    {
        return ExplicitSlot;
    }
    FName SlotId;
    if (UPartySnapshotLibrary::ParseOpponentSnapshotOverride(CommandLine, SlotId))
    {
        if (!UPartySnapshotLibrary::GetSaveSlotName(SlotId).IsEmpty())
        {
            return TEXT("ProjectA_SnapshotRun_") + SlotId.ToString();
        }
        // Invalid launch arguments must remain isolated while gameplay reports the selection error.
        // 잘못된 실행 인수도 Gameplay에서 선택 오류를 알리는 동안 일반 진행과 분리합니다.
        return TEXT("ProjectA_RejectedSnapshotRun");
    }
    return TEXT("ProjectA_Run");
}

void URunStateSubsystem::EnableCheckpointSaving(const FString& Slot)
{
    if (!Slot.IsEmpty())
    {
        SaveSlot = Slot;
        // An explicit slot is an isolated Run (development co-op, tests), which never touches a rating profile on its own.
        // 명시한 슬롯은 분리된 Run(개발 협동·테스트)이며 스스로 평점 프로필을 건드리지 않습니다.
        SetRatingProfileSlot(FString());
    }
    bCheckpointSaving = true;
}

void URunStateSubsystem::SetRatingProfileSlot(const FString& Slot)
{
    RatingSlot = Slot;
    SettledRatingProfile = FPlayerRatingProfile();
}

bool URunStateSubsystem::ReadPlayerRating(int32& OutRating, FText& OutError) const
{
    // The menu opens before a Run selects its profile. Reading it must not reset the last settlement.
    // 메뉴는 Run이 프로필을 선택하기 전에 열립니다. 조회할 때 직전 정산을 초기화하지 않습니다.
    const FString Slot = RatingSlot.IsEmpty() ? GetLocalRatingProfileSlot() : RatingSlot;
    OutError = FText::GetEmpty();
    if (Slot.IsEmpty()) return false;
    FPlayerRatingProfile Profile;
    if (!PlayerRatingProfile::Load(Slot, GetDefault<UProjectAPlayerRatingSettings>()->Rules, Profile, OutError)) return false;
    OutRating = Profile.Rating;
    return true;
}

bool URunStateSubsystem::CanRateRun(const FRunIdentityData& Identity, const FRunTargetState& Target) const
{
    const bool bSinglePlayer = !bManagedRun && Identity.RunId.IsValid() && Identity.OriginalParticipants.Num() == 1;
    return !RatingSlot.IsEmpty()
        && bSinglePlayer
        && Target.PvpMatch.SchemaVersion == 1
        && !Target.PvpMatch.bUnratedLegacy;
}

int32 URunStateSubsystem::GetRunRatingDelta(const URunSaveGame& Save)
{
    TArray<FPlayerRatedMatch> Matches;
    const FRunPvpMatchState& Policy = Save.TargetRun.PvpMatch;
    for (int32 Round = 1; Round <= Policy.Rounds.Num(); ++Round)
    {
        const ERunPvpRoundResult Result = Save.TargetRun.GetPvpRoundResult(Round, Save.CompletedNodes.Num(), Save.Phase == ERunPhase::Defeat);
        if (Result == ERunPvpRoundResult::Pending) continue;
        FPlayerRatedMatch& Match = Matches.AddDefaulted_GetRef();
        Match.OpponentRating = Policy.Rounds[Round - 1].Rating;
        Match.bWon = Result == ERunPvpRoundResult::Won;
    }
    return GetDefault<UProjectAPlayerRatingSettings>()->Rules.GetRunDelta(Policy.Rating, Matches);
}

FRunRatingView URunStateSubsystem::GetRunRatingView() const
{
    FRunRatingView View;
    if (!CanRateRun(RunIdentity, TargetRun)) return View;
    View.bRated = true;
    if (SettledRatingProfile.LastRunId != RunIdentity.RunId) return View;
    View.bSettled = true;
    // All matched rounds are final at settlement, including the PvP loss that ended the Run.
    // 정산 시 배정된 회차는 모두 끝났으며 Run을 끝낸 PvP 패배도 포함합니다.
    View.PvpLosses = TargetRun.PvpMatch.Rounds.Num() - TargetRun.GetPvpWins(CompletedNodes.Num());
    View.Before = SettledRatingProfile.LastBefore;
    View.Delta = SettledRatingProfile.LastAfter - SettledRatingProfile.LastBefore;
    return View;
}

void URunStateSubsystem::SetChoiceHistoryDirectory(const FString& Directory, const FString& Source)
{
    ChoiceHistoryDirectory = Directory;
    ChoiceHistorySource = Source;
    ExportedChoiceHistory.Reset();
}

FString URunStateSubsystem::ResolveChoiceHistoryDirectory() const
{
    if (!ChoiceHistoryDirectory.IsEmpty()) return ChoiceHistoryDirectory;
    // Isolated slots, automation tests and measurement Runs stay out of play statistics unless a directory is given.
    // 분리한 슬롯·자동화 테스트·측정 Run은 폴더를 지정하지 않는 한 플레이 통계에 섞지 않습니다.
    const bool bRealPlay = (bManagedRun || SaveSlot == TEXT("ProjectA_Run")) && !GIsAutomationTesting && !ProjectARandom::IsBalanceSimulation();
    return bRealPlay ? RunChoiceLog::GetDefaultDirectory() : FString();
}

void URunStateSubsystem::PublishChoiceHistory(const URunSaveGame& Save, const FString& Outcome)
{
    const FString Directory = ResolveChoiceHistoryDirectory();
    if (Directory.IsEmpty() || Save.ChoiceLog.SchemaVersion != RunChoiceLog::CurrentSchemaVersion) return;
    const FString Signature = FString::Printf(TEXT("%s|%d|%s"), *Save.Identity.RunId.ToString(), Save.ChoiceLog.Records.Num(), *Outcome);
    if (Signature != ExportedChoiceHistory && RunChoiceLog::Export(Save, Outcome, ChoiceHistorySource, Directory)) ExportedChoiceHistory = Signature;
}

void URunStateSubsystem::StageRatingSettlement(URunSaveGame& Save) const
{
    if (Save.PendingRating.IsPending() || !RunStateValidation::IsRunDecided(Save)) return;
    if (!CanRateRun(Save.Identity, Save.TargetRun) || SettledRatingProfile.LastRunId == Save.Identity.RunId) return;
    Save.PendingRating.SchemaVersion = FRunRatingSettlement::CurrentSchemaVersion;
    Save.PendingRating.RunId = Save.Identity.RunId;
    Save.PendingRating.Delta = GetRunRatingDelta(Save);
}

void URunStateSubsystem::SettleRunRating(URunSaveGame& Save)
{
    if (!RunStateValidation::IsRunDecided(Save) || !CanRateRun(Save.Identity, Save.TargetRun)) return;
    if (SettledRatingProfile.LastRunId != Save.Identity.RunId)
    {
        const int32 Delta = Save.PendingRating.IsPending() ? Save.PendingRating.Delta : GetRunRatingDelta(Save);
        FPlayerRatingProfile Profile;
        FText Error;
        if (!PlayerRatingProfile::Settle(RatingSlot, GetDefault<UProjectAPlayerRatingSettings>()->Rules, Save.Identity.RunId, Delta, Profile, Error))
        {
            UE_LOG(LogProjectA, Warning, TEXT("[RunStateSubsystem] Rating settlement is kept for a retry: %s"), *Error.ToString());
            return;
        }
        SettledRatingProfile = MoveTemp(Profile);
    }
    ClearSavedRating(Save, bCheckpointSaving);
}

bool URunStateSubsystem::SettleSavedRating(const URunSaveGame& Save, FText& OutError)
{
    OutError = FText::GetEmpty();
    // An isolated slot without a profile owes nothing to the real one.
    // 프로필이 없는 분리 슬롯은 실제 프로필에 정산하지 않습니다.
    const FString Slot = RatingSlot.IsEmpty() ? GetLocalRatingProfileSlot() : RatingSlot;
    if (Slot.IsEmpty() || !Save.PendingRating.IsPending() || !RunStateValidation::IsPendingRatingValid(Save)) return true;
    FPlayerRatingProfile Profile;
    FText Error;
    if (!PlayerRatingProfile::Settle(Slot, GetDefault<UProjectAPlayerRatingSettings>()->Rules, Save.PendingRating.RunId, Save.PendingRating.Delta, Profile, Error))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunStateSubsystem] Pending rating settlement failed: %s"), *Error.ToString());
        OutError = FText::Format(FText::FromString(TEXT("지난 여정의 MMR을 아직 반영하지 못했습니다. 반영한 뒤 새 게임을 시작할 수 있습니다. {0}")), Error);
        return false;
    }
    if (Slot == RatingSlot) SettledRatingProfile = MoveTemp(Profile);
    return true;
}

void URunStateSubsystem::ClearSavedRating(URunSaveGame& Save, bool bWrite)
{
    if (!Save.PendingRating.IsPending()) return;
    const FRunRatingSettlement Settled = Save.PendingRating;
    Save.PendingRating = FRunRatingSettlement();
    FText Error;
    if (bWrite && !FRunCheckpointStorage::Save(&Save, SaveSlot, Error))
    {
        // The profile remembers the Run ID, so a record left behind cannot apply twice.
        // 프로필이 Run ID를 기억하므로 남은 기록이 두 번 반영되지 않습니다.
        Save.PendingRating = Settled;
        UE_LOG(LogProjectA, Warning, TEXT("[RunStateSubsystem] The settled rating record could not be cleared: %s"), *Error.ToString());
        return;
    }
    if (RunIdentity.RunId == Settled.RunId) PendingRating = FRunRatingSettlement();
}

bool URunStateSubsystem::RetryPendingRating(FText& OutError)
{
    OutError = FText::GetEmpty();
    if (bManagedRun || ManagedLease || !HasCheckpointFile()) return true;
    // An unreadable save never blocks a new game, and a finished Run owes its rating even when it can no longer be continued.
    // 읽을 수 없는 저장은 새 게임을 막지 않으며, 끝난 Run은 이어갈 수 없어도 남은 평점을 정산합니다.
    FText LoadError;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(SaveSlot, LoadError)));
    if (!Save || !Save->PendingRating.IsPending()) return true;
    if (!RunStateValidation::IsPendingRatingValid(*Save))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunStateSubsystem] The pending rating does not match its Run and is ignored."));
        return true;
    }
    if (RatingSlot.IsEmpty() && GetLocalRatingProfileSlot().IsEmpty()) return true;
    if (!SettleSavedRating(*Save, OutError)) return false;
    ClearSavedRating(*Save, true);
    return true;
}

URunSaveGame* URunStateSubsystem::CreateSaveData(const FCombatCheckpointData* PendingCheckpoint) const
{
    URunSaveGame* Save = NewObject<URunSaveGame>();
    Save->Version = FRunSaveFormat::Select(bManagedRun, RunIdentity.Origin, Phase);
    Save->Identity = RunIdentity;
    Save->Participation = Participation;
    Save->EncounterProgress = EncounterProgress;
    Save->TargetRun = TargetRun;
    Save->SkillShopState = SkillShopState;
    Save->ItemShopState = ItemShopState;
    Save->WeaponSkillAcquisitionVersion = WeaponSkillAcquisitionVersion;
    Save->WeaponSkillRules = WeaponSkillRules;
    Save->GoldRewardState = GoldRewardState;
    Save->PersonalStates = PersonalStates;
    Save->QuestVote = QuestVote;
    Save->PendingRating = PendingRating;
    Save->ChoiceLog = ChoiceLog;
    Save->TownSecondsLeft = TownSecondsLeft;
    Save->Party = PartyMembers;
    Save->Nodes = Nodes;
    Save->CompletedNodes = CompletedNodes;
    Save->CurrentNode = CurrentNodeId;
    Save->CurrentEncounter = CurrentEncounterId;
    Save->Phase = Phase;
    Save->Result = LastResult;
    Save->CombatReport = CombatReport;
    Save->Catalog = FSoftObjectPath(PartyDefinition);
    if (Phase == ERunPhase::Combat) Save->CombatCheckpoint = PendingCheckpoint ? *PendingCheckpoint : CombatCheckpoint;
    return Save;
}

bool URunStateSubsystem::WriteSaveData(URunSaveGame* Save, FText& OutError, ESavePolicy Policy)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(ProjectA_RunSave);
    const double Started = FPlatformTime::Seconds();
    if (Save)
    {
        RunTownEncounters::FinalizeStories(*Save);
        if (!RunGladiators::Prepare(*Save, OutError)) return false;
        RunTownEncounters::PrepareDraw(*Save);
        RunTownFair::Arrive(*Save);
        RunTownContracts::Prepare(*Save);
        RunInnTable::Prepare(*Save);
    }
    if (!ValidateSave(Save, OutError)) return false;
    const double Validated = FPlatformTime::Seconds();
    // Keep full checkpoint validation while the measurement commandlet publishes only in memory.
    // 측정 commandlet은 전체 체크포인트 검증을 유지하며 메모리에만 게시합니다.
    if (ProjectARandom::IsBalanceSimulation()) return !bManagedRun;
    // Validation resolves soft references synchronously; report it apart from the storage write on every exit.
    // 검증은 소프트 참조를 동기 해석하므로 모든 종료 경로에서 저장 기록과 구분해 남깁니다.
    ON_SCOPE_EXIT
    {
        UE_LOG(LogProjectA, Log, TEXT("[Perf] Run save Phase=%d Validate=%.1fms Write=%.1fms / Run 저장 검증·기록 시간"), static_cast<int32>(Save->Phase), (Validated - Started) * 1000.0, (FPlatformTime::Seconds() - Validated) * 1000.0);
    };
    if (!bManagedRun)
    {
        // An unmanaged Run must never persist a managed envelope; report it instead of failing silently.
        // 비관리 Run은 관리 형식을 저장하지 않으며 조용히 실패하지 않고 이유를 알립니다.
        if (FRunSaveFormat::IsManaged(Save->Version))
        {
            UE_LOG(LogProjectA, Warning, TEXT("[RunState] Unmanaged Run attempted to write a managed save format (version %d)."), Save->Version);
            OutError = NSLOCTEXT("RunCheckpoint", "ManagedLease", "현재 관리 Run Host의 유효한 실행 lease가 있어야 저장할 수 있습니다.");
            return false;
        }
        // Editor serialization generates new text keys on every pass, so use the regular write path there.
        // 에디터에서는 직렬화할 때마다 새 텍스트 키를 만들므로 일반 쓰기 경로를 사용합니다.
        if (Policy == ESavePolicy::ConfirmAutoStart && !GIsEditor
            && HasCombatCheckpoint())
        {
            // Auto battle starts ready. Only reuse a byte-identical, already durable boundary.
            // 자동 전투는 전원 준비 상태로 시작합니다. 이미 확정한 저장 전체가 바이트 단위로 같을 때만 재사용합니다.
            const int64 NextRevision = Save->CombatCheckpoint.Revision;
            Save->CombatCheckpoint.Revision = CombatCheckpoint.Revision;
            if (FRunCheckpointStorage::MatchesSavedBytes(Save, SaveSlot))
            {
                UE_LOG(LogProjectA, Log, TEXT("[Perf] AutoStartCheckpoint ReusedRevision=%lld / 자동 전투 시작 저장 일치"), CombatCheckpoint.Revision);
                return true;
            }
            Save->CombatCheckpoint.Revision = NextRevision;
        }
        return FRunCheckpointStorage::Save(Save, SaveSlot, OutError);
    }
    if (!FRunSaveFormat::IsManaged(Save->Version)
        || !HasManagedLease()
        || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&Save->Identity, &RunIdentity, 0)
        || (Policy != ESavePolicy::ConvertTownParticipant
            && !FRunParticipationData::StaticStruct()->CompareScriptStruct(&Save->Participation, &Participation, 0)))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedLease", "현재 관리 Run Host의 유효한 실행 lease가 있어야 저장할 수 있습니다.");
        return false;
    }
    TArray<uint8> Payload;
    if (!UGameplayStatics::SaveGameToMemory(Save, Payload))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedSerialize", "관리 Run을 저장 데이터로 변환하지 못했습니다.");
        return false;
    }
    FRunAuthorityRecordData Record;
    if (FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).Commit(*ManagedLease, ManagedStamp.Revision, Payload, Record, OutError) != ERunAuthorityResult::Success) return false;
    ManagedStamp = Record.Stamp;
    return true;
}

bool URunStateSubsystem::SaveCheckpoint(FText& OutError)
{
    if (Phase == ERunPhase::Combat)
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ExplicitBoundary", "전투는 준비 계획과 상태를 함께 검증한 명시적 체크포인트로만 저장할 수 있습니다.");
        SaveError = OutError;
        return false;
    }
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    if (!WriteSaveData(Save.Get(), OutError))
    {
        SaveError = OutError;
        return false;
    }
    SaveError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::CommitSaveCandidate(URunSaveGame* Save, FText& OutError, ESavePolicy Policy)
{
    if (bTownPaused && Policy != ESavePolicy::ConvertTownParticipant)
    {
        OutError = FText::FromString(TEXT("협동 참가자의 재접속을 기다리고 있습니다."));
        return false;
    }
    if (ActivePersonalId.IsValid())
    {
        FRunPersonalState* Personal = Save->PersonalStates.FindByPredicate([this](const FRunPersonalState& State) { return State.CharacterId == ActivePersonalId; });
        if (!Personal) return false;
        RunPersonalRules::Close(*Personal, RunPersonalRules::SlotsOf(*Save));
    }
    if (Phase == ERunPhase::Combat
        && (Save->Phase == ERunPhase::Result || Save->Phase == ERunPhase::Map)
        && !RunPvpMatch::UpgradeOpponents(*Save, OutError)) return false;
    // Phase changes choose their envelope before validation; noncombat boundaries never retain a combat payload.
    // 단계 변경은 검증 전에 저장 형식을 선택하며 비전투 경계에 전투 본문을 남기지 않습니다.
    Save->Version = FRunSaveFormat::Select(bManagedRun, Save->Identity.Origin, Save->Phase);
    if (Save->Phase != ERunPhase::Combat) Save->CombatCheckpoint = FCombatCheckpointData();
    if (Save->Phase != ERunPhase::Result && Save->Phase != ERunPhase::Defeat) Save->CombatReport = FCombatReport();
    // The healing limit left by HP trades ends with the first combat boundary. A start aborted back to the map keeps it.
    // HP 거래로 낮아진 회복 상한은 전투의 첫 저장이나 결과와 함께 풀리며, 시작이 취소되어 지도로 돌아가면 유지됩니다.
    if (Save->Phase == ERunPhase::Combat
        || Save->Phase == ERunPhase::Result
        || Save->Phase == ERunPhase::Defeat)
    {
        for (FRunPartyMember& Member : Save->Party) Member.PaidHP = 0;
    }
    StageRatingSettlement(*Save);
    // Memory-only Runs preserve the difficulty selection boundary.
    // 메모리 전용 Run도 난이도 선택 경계를 유지합니다.
    const FRunProgressView Progress{Save->Nodes, Save->CompletedNodes, Save->CurrentNode, Save->CurrentEncounter, Save->Phase, Save->Result};
    const bool bWriteCheckpoint = bCheckpointSaving
        || Policy == ESavePolicy::RequireWrite
        || Policy == ESavePolicy::ConfirmAutoStart;
    if (!bWriteCheckpoint) RunInnTable::Prepare(*Save);
    if (!bWriteCheckpoint && !RunPveDifficulty::Validate(Save->TargetRun, Progress, OutError))
    {
        SaveError = OutError;
        return false;
    }
    // Preserve memory-only runs while publishing persistent mutations only after validation and writing succeed.
    // 메모리 전용 Run의 동작을 유지하며 영속 변경은 검증과 저장이 성공한 뒤에만 공개합니다.
    if (bWriteCheckpoint && !WriteSaveData(Save, OutError, Policy))
    {
        SaveError = OutError;
        return false;
    }
    bCheckpointSaving = bWriteCheckpoint;
    ActivePersonalId.Invalidate();
    ApplySaveData(Save, Save->Phase != ERunPhase::Combat);
    SettleRunRating(*Save);
    PublishChoiceHistory(*Save, RunChoiceLog::ResolveOutcome(*Save));
    SaveError = FText::GetEmpty();
    OutError = FText::GetEmpty();
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::CommitCombatCheckpoint(const FCombatCheckpointData& Checkpoint, FText& OutError, bool bConfirmAutoStart)
{
    OutError = NSLOCTEXT("RunCheckpoint", "PlanningBoundary", "현재 전투의 유효한 준비 계획과 저장 권한이 필요합니다. 저장 실패 시 준비 완료를 확정하지 않습니다.");
    SaveError = OutError;
    if (!bCheckpointSaving || !CanMutateManagedRun() || Phase != ERunPhase::Combat || LastResult != ECombatResult::None || Checkpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion || Checkpoint.NodeId != CurrentNodeId || Checkpoint.EncounterId != CurrentEncounterId || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&RunIdentity, &Checkpoint.Identity, 0)) return false;
    if (Checkpoint.Revision != CombatCheckpoint.Revision + 1 || (HasCombatCheckpoint() && Checkpoint.AttemptId != CombatCheckpoint.AttemptId)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData(&Checkpoint));
    for (FRunPartyMember& Member : Save->Party)
    {
        if (!Member.bCreated) continue;
        const FCombatCheckpointUnit* Unit = Checkpoint.Units.FindByPredicate([&Member](const FCombatCheckpointUnit& Entry) { return Entry.Team == ETeam::Player && Entry.PartySlot == Member.SlotIndex; });
        if (Unit)
        {
            Member.CurrentHP = Unit->HP;
            if (Member.CurrentMP >= 0.0f && Unit->MaxMP > 0) Member.CurrentMP = static_cast<float>(Unit->MP);
            Member.Consumables = Unit->Consumables;
        }
    }
    return CommitSaveCandidate(Save.Get(), OutError, bConfirmAutoStart ? ESavePolicy::ConfirmAutoStart : ESavePolicy::RequireWrite);
}

bool URunStateSubsystem::ValidateCheckpointHost(const FRunAccountId& AccountId, FText& OutError) const
{
    OutError = NSLOCTEXT("RunCheckpoint", "Host", "기존 Host만 이 전투 체크포인트를 복구할 수 있습니다.");
    const bool bLegacyOffline = RunIdentity.Origin == ERunIdentityOrigin::LegacyOffline;
    const bool bValidCaller = bLegacyOffline ? AccountId.IsEmpty() && GetWorld() && GetWorld()->GetNetMode() == NM_Standalone : !AccountId.IsEmpty() && AccountId == RunIdentity.HostAccountId;
    if (!HasCombatCheckpoint() || !bValidCaller || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&RunIdentity, &CombatCheckpoint.Identity, 0))
    {
        return false;
    }
    if (!URunIdentityLibrary::ValidateIdentity(RunIdentity, PartyMembers, OutError))
    {
        return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::CanContinueSavedRun(FText& OutError) const
{
    return ReadContinuableSave(false, OutError).IsValid();
}

bool URunStateSubsystem::HasCheckpointFile() const
{
    return FRunCheckpointStorage::IsSafeSlotName(SaveSlot) && FPaths::FileExists(FRunCheckpointStorage::GetSlotPath(SaveSlot));
}

bool URunStateSubsystem::CanContinueStandaloneSavedRun(FText& OutError) const
{
    return ReadContinuableSave(true, OutError).IsValid();
}

TStrongObjectPtr<URunSaveGame> URunStateSubsystem::ReadContinuableSave(bool bStandaloneOnly, FText& OutError, FString* OutToken) const
{
    if (OutToken) OutToken->Reset();
    if (bManagedRun || ManagedLease)
    {
        OutError = FText::FromString(TEXT("현재 관리 세션을 먼저 닫아야 다른 진행을 불러올 수 있습니다."));
        return nullptr;
    }
    FString Token;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(SaveSlot, OutError, OutToken ? &Token : nullptr)));
    if (!Save)
    {
        if (OutError.IsEmpty()) OutError = FText::FromString(TEXT("이 파일은 여정 저장 파일이 아닙니다."));
        return nullptr;
    }
    if (!ValidateSave(Save.Get(), OutError)) return nullptr;
    if (Save->Phase == ERunPhase::Combat && Save->CombatCheckpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion)
    {
        OutError = NSLOCTEXT("RunCheckpoint", "RetiredCombatSave", "기존 순차 턴 전투 저장은 준비 계획 체크포인트로 복구할 수 없습니다. 기존 저장 파일은 보존됩니다.");
        return nullptr;
    }
    if (FRunSaveFormat::IsManaged(Save->Version))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedResumeRequired", "관리 Run은 기준 저장소에서 실행 lease를 획득하는 명시적 재개를 사용해야 합니다.");
        return nullptr;
    }
    if (Save->Phase == ERunPhase::Defeat || Save->Phase == ERunPhase::Complete)
    {
        OutError = NSLOCTEXT("RunStateSubsystemText", "M_F114E5FC", "종료된 진행입니다. 새 게임을 시작해 주세요.");
        return nullptr;
    }
    if (bStandaloneOnly && !Save->Identity.IsStandaloneIdentity())
    {
        OutError = NSLOCTEXT("RunCheckpoint", "SessionRequired", "계정 연결 또는 협동 세션이 필요한 저장입니다. 현재 싱글플레이 이어하기 대신 기존 Host와 원래 참가자가 연결된 세션에서 복원해야 합니다.");
        return nullptr;
    }
    if (OutToken) *OutToken = MoveTemp(Token);
    return Save;
}

bool URunStateSubsystem::LoadCheckpoint(FText& OutError)
{
    return LoadCheckpointInternal(false, OutError);
}

bool URunStateSubsystem::LoadStandaloneCheckpoint(FText& OutError)
{
    return LoadCheckpointInternal(true, OutError);
}

bool URunStateSubsystem::GetStandaloneSurrenderToken(FString& OutToken, FText& OutError) const
{
    return ReadSurrenderCandidate(OutToken, OutError).IsValid();
}

TStrongObjectPtr<URunSaveGame> URunStateSubsystem::ReadSurrenderCandidate(FString& OutToken, FText& OutError) const
{
    OutToken.Reset();
    if (bManagedRun
        || ManagedLease
        || (GetWorld() && GetWorld()->GetNetMode() != NM_Standalone))
    {
        OutError = NSLOCTEXT("RunSurrender", "Session", "현재 싱글플레이 메뉴에서 이어갈 수 있는 진행만 포기할 수 있습니다.");
        return nullptr;
    }
    if ((Phase != ERunPhase::None || !PartyMembers.IsEmpty())
        && !RunIdentity.IsStandaloneIdentity())
    {
        OutError = NSLOCTEXT("RunSurrender", "ActiveIdentity", "협동 또는 계정 세션의 진행은 싱글플레이 메뉴에서 포기할 수 없습니다.");
        return nullptr;
    }
    return ReadContinuableSave(true, OutError, &OutToken);
}

bool URunStateSubsystem::SurrenderStandaloneSavedRun(const FString& ExpectedToken, FText& OutError)
{
    FString CurrentToken;
    TStrongObjectPtr<URunSaveGame> Surrendered = ReadSurrenderCandidate(CurrentToken, OutError);
    if (!Surrendered) return false;
    if (ExpectedToken.IsEmpty() || CurrentToken != ExpectedToken)
    {
        OutError = NSLOCTEXT("RunSurrender", "Changed", "확인 후 저장이 변경되었습니다. 최신 진행을 확인한 뒤 다시 포기해 주세요.");
        return false;
    }
    // A decided Run keeps its rating even when its last result is discarded; deleting the file would lose the unpaid change.
    // 결과가 정해진 Run은 마지막 결과를 버려도 평점을 반영합니다. 파일을 지우면 남은 변동을 잃습니다.
    if (!SettleSavedRating(*Surrendered, OutError)) return false;
    // Publish history from the validated snapshot only after the storage layer confirms and deletes the same bytes.
    // 저장소가 같은 파일 내용을 확인하고 삭제한 뒤에만 검증한 진행으로 포기 기록을 남깁니다.
    if (!FRunCheckpointStorage::DeleteIfUnchanged(SaveSlot, ExpectedToken, OutError)) return false;
    PublishChoiceHistory(*Surrendered, TEXT("Surrendered"));
    // Publish cleared memory only after the confirmed file is deleted, preventing automatic save resurrection.
    // 확인한 파일이 삭제된 뒤에만 메모리 초기화를 공개하여 자동 저장으로 진행이 되살아나지 않게 합니다.
    ClearRunMemory();
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::LoadCheckpointInternal(bool bStandaloneOnly, FText& OutError)
{
    TStrongObjectPtr<URunSaveGame> Save = ReadContinuableSave(bStandaloneOnly, OutError);
    if (!Save) return false;
    if (Save->TargetRun.LevelDesign.SchemaVersion == 1
        && (Save->TargetRun.LevelDesign.SnapshotMirrorVersion < 2 || !Save->TargetRun.LevelDesign.bFixedPartyBalance))
    {
        if (!RunPvpMatch::UpgradeOpponents(*Save, OutError) || !ValidateSave(Save.Get(), OutError)) return false;
    }
    ApplySaveData(Save.Get());
    // A Run saved on its last result is already decided; settling is idempotent, so this only fills in a settlement the profile missed.
    // 마지막 결과에서 저장한 Run은 이미 결정됐으며 정산은 한 번만 반영되므로 프로필이 놓친 정산만 채웁니다.
    bCheckpointSaving = true;
    SettleRunRating(*Save);
    SaveError = FText::GetEmpty();
    OnRunStateChanged.Broadcast();
    return true;
}

void URunStateSubsystem::ApplySaveData(const URunSaveGame* Save, bool bResetPendingReward)
{
    const bool bRunChanged = RunIdentity.RunId != Save->Identity.RunId;
    if (bRunChanged)
    {
        MissingTownAccounts.Reset();
        bTownPaused = false;
    }
    RunIdentity = Save->Identity;
    Participation = Save->Participation;
    if (RunPersonalRules::Uses(RunIdentity, Save->TargetRun)
        && RunIdentity.Origin != ERunIdentityOrigin::LegacyOffline
        && RunIdentity.SchemaVersion == URunIdentityLibrary::CurrentSchemaVersion
        && Participation.HumanParticipants.IsEmpty())
    {
        for (const FRunParticipantData& Participant : RunIdentity.OriginalParticipants) Participation.HumanParticipants.Add(Participant.AccountId);
    }
    EncounterProgress = Save->EncounterProgress;
    TargetRun = Save->TargetRun;
    SkillShopState = Save->SkillShopState;
    ItemShopState = Save->ItemShopState;
    CachedItemShopReroll.Reset();
    WeaponSkillAcquisitionVersion = Save->WeaponSkillAcquisitionVersion;
    WeaponSkillRules = Save->WeaponSkillRules;
    GoldRewardState = Save->GoldRewardState;
    PersonalStates = Save->PersonalStates;
    QuestVote = Save->QuestVote;
    PendingRating = Save->PendingRating;
    ChoiceLog = Save->ChoiceLog;
    TownSecondsLeft = Save->TownSecondsLeft;
    if (bResetPendingReward)
    {
        PendingGoldRewardState = FRunGoldRewardState();
        PendingPersonalRewards.Reset();
    }
    bManagedRun = FRunSaveFormat::IsManaged(Save->Version);
    PartyMembers = Save->Party;
    // Upgrade only ordinary single-player selection in memory; the next normal save retains it.
    // 일반 싱글플레이 선택만 메모리에서 보완하며 다음 정상 저장에 유지합니다.
    if (!bManagedRun && RunIdentity.HasSingleLocalParticipant())
    {
        int32 PlayerSlot = INDEX_NONE;
        FText SelectionError;
        if (URunParticipationLibrary::ResolveStandalonePlayerSlot(PartyMembers, PlayerSlot, SelectionError))
        {
            for (FRunPartyMember& Member : PartyMembers) Member.bPlayerControlled = Member.bCreated && Member.SlotIndex == PlayerSlot;
        }
    }
    Nodes = Save->Nodes;
    CompletedNodes = Save->CompletedNodes;
    CurrentNodeId = Save->CurrentNode;
    CurrentEncounterId = Save->CurrentEncounter;
    Phase = Save->Phase;
    LastResult = Save->Result;
    CombatReport = Save->CombatReport;
    CombatCheckpoint = Save->CombatCheckpoint;
    PartyDefinition = Cast<UPartyDefinitionDataAsset>(Save->Catalog.ResolveObject());
    if (!IsTargetRun()
        || Phase == ERunPhase::Defeat
        || Phase == ERunPhase::Complete) ValidationAssets.Reset();
    else if (bRunChanged || ValidationAssets.IsEmpty()) RetainValidationAssets();
}

void URunStateSubsystem::RetainValidationAssets()
{
    // Keep only definitions already resolved by save validation across map travel. Every save still validates the original paths.
    // 맵 이동 시 저장 검증에서 이미 읽은 정의만 유지합니다. 저장할 때마다 원래 경로를 다시 검증합니다.
    ValidationAssets.Reset();
    const auto Retain = [this](const FSoftObjectPath& Path)
    {
        if (UObject* Asset = Path.ResolveObject()) ValidationAssets.AddUnique(Asset);
    };
    Retain(TargetRun.OpponentCatalog);
    for (const FTargetRunGroup& Group : TargetRun.Groups)
    {
        for (const FSoftClassPath& Class : Group.EnemyClasses) Retain(Class);
        for (const FRunMonsterDefinition& Monster : Group.EnemyRoster)
        {
            for (const FSoftObjectPath& Path : Monster.SkillPaths()) Retain(Path);
        }
    }
    for (const FRunWeaponSkillCandidate& Candidate : WeaponSkillRules.Candidates) Retain(Candidate.Skill);
    // Equipped skills granted by item tags can fall outside the weapon roll pool.
    // 아이템 태그로 부여한 장착 스킬은 무기 추첨 후보에 없을 수 있습니다.
    for (const FRunPartyMember& Member : PartyMembers)
    {
        for (const FSoftObjectPath& Skill : Member.Skills) Retain(Skill);
    }
}

bool URunStateSubsystem::ConfigureLocalDevelopmentCaller(const FLocalDevelopmentCallerContext& Context, FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "CallerContext", "유효한 개발용 호출자 문맥이 필요하며 같은 GameInstance에서 계정이나 저장소를 변경할 수 없습니다.");
    if (!IsValidLocalCaller(Context)) return false;
    if (bHasLocalCallerContext && (LocalCallerContext.StoreNamespace != Context.StoreNamespace.ToLower() || LocalCallerContext.AccountId != Context.AccountId)) return false;
    LocalCallerContext = Context;
    LocalCallerContext.StoreNamespace = Context.StoreNamespace.ToLower();
    bHasLocalCallerContext = true;
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::HasManagedLease() const
{
    return bManagedRun && bHasLocalCallerContext && ManagedLease && ManagedLease->IsValid() && ManagedLease->GetStamp() == ManagedStamp && ManagedStamp.RunId == RunIdentity.RunId && ManagedStamp.HostEpoch == RunIdentity.HostEpoch && LocalCallerContext.AccountId == RunIdentity.HostAccountId;
}

bool URunStateSubsystem::CanMutateManagedRun() const
{
    if (bTownPaused) return false;
    return !bManagedRun || HasManagedLease();
}

const UPartyDefinitionDataAsset* URunStateSubsystem::GetPartyCatalog() const
{
    return PartyDefinition ? PartyDefinition.Get() : GetDefault<UPartyDefinitionDataAsset>();
}

const URunEncounterPoolDataAsset* URunStateSubsystem::GetEncounterPool() const
{
    return PartyDefinition && PartyDefinition->RunEncounterPool ? PartyDefinition->RunEncounterPool.Get() : GetDefault<URunEncounterPoolDataAsset>();
}

URunSaveGame* URunStateSubsystem::CreateInitialSaveData(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError) const
{
    URunSaveGame* Save = NewObject<URunSaveGame>();
    const URunEncounterPoolDataAsset* Pool = GetEncounterPool();
    if (!Pool->BuildFixedOffers(Save->EncounterProgress.Offers, OutError)) return nullptr;
    if (!Pool->BuildSkillShop(Save->SkillShopState, OutError)) return nullptr;
    if (!RunItemShopCatalog::Load(Save->ItemShopState.Catalog, OutError)) return nullptr;
    if (!RunCombatRewards::LoadDropRules(Save->ItemShopState, OutError)) return nullptr;
    Save->ItemShopState.SchemaVersion = 1;
    if (!Pool->ValidateGoldRewardRange(OutError)) return nullptr;
    Save->GoldRewardState.SchemaVersion = 1;
    Save->EncounterProgress.SchemaVersion = 1;
    Save->Identity = Identity;
    Save->Party = Members;
    if (Identity.HasSingleLocalParticipant())
    {
        int32 PlayerSlot = INDEX_NONE;
        if (!URunParticipationLibrary::ResolveStandalonePlayerSlot(Save->Party, PlayerSlot, OutError)) return nullptr;
        for (FRunPartyMember& Member : Save->Party) Member.bPlayerControlled = Member.bCreated && Member.SlotIndex == PlayerSlot;
    }
    Save->Party.Sort([](const FRunPartyMember& Left, const FRunPartyMember& Right) { return Left.SlotIndex < Right.SlotIndex; });
    const UPartyDefinitionDataAsset* Catalog = GetPartyCatalog();
    for (FRunPartyMember& Member : Save->Party)
    {
        if (!Member.bCreated && !Member.Appearance.IsEmpty())
        {
            OutError = NSLOCTEXT("RunCheckpoint", "EmptySlotAppearance", "빈 캐릭터 슬롯에 의상을 저장할 수 없습니다.");
            return nullptr;
        }
        Member.CurrentHP = -1.0f;
        Member.PaidHP = 0;
        Member.bFreeTownReroll = false;
        Member.Gold = 0;
        Member.bHasSkillLoadout = Member.bCreated;
        Member.Skills.Reset();
        Member.InnateSkills.Reset();
        Member.SkillPriority = {};
        Member.Items.Reset();
        Member.Equipment = FRunEquipmentState();
        Member.Consumables.Reset();
        if (Member.bCreated)
        {
            TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
            if (!Catalog->ValidateMemberAppearance(Member, OutError)) return nullptr;
            // A new run starts in the body's base layers. Owned gear is restored separately when a save is loaded.
            // 새 여정은 체형의 기본 복장으로 시작하고, 저장된 보유 장비는 불러오기 경로에서 복원합니다.
            Member.Appearance.OutfitId = NAME_None;
            if (!Catalog->ResolveStartingSkills(Member.ClassId, Skills, OutError)) return nullptr;
            for (USkillDefinitionDataAsset* Skill : Skills) Member.Skills.Add(FSoftObjectPath(Skill));
            RunEquipmentRules::InitializeStartingEquipment(Member, Save->ItemShopState.Catalog);
            Member.Gold = Pool->StartingGold;
        }
    }
    Save->Nodes = RunProgressRules::GetPrototypeRoute().Nodes;
    Save->Phase = ERunPhase::Map;
    Save->Catalog = FSoftObjectPath(PartyDefinition);
    return Save;
}

bool URunStateSubsystem::CreateManagedRun(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError, bool bTarget)
{
    OutError = NSLOCTEXT("ManagedRun", "CreateContext", "관리 Run은 고정된 개발용 최초 Host가 번호를 가진 원래 참가자 2~4명으로 새로 생성해야 합니다.");
    if (!bHasLocalCallerContext || bManagedRun || ManagedLease || Phase == ERunPhase::Combat || Phase == ERunPhase::Preparing || Identity.Origin != ERunIdentityOrigin::LocalDevelopment || Identity.SchemaVersion != URunIdentityLibrary::CurrentSchemaVersion || Identity.HostEpoch != 1 || Identity.HostAccountId != LocalCallerContext.AccountId || Identity.OriginalParticipants.Num() < 2 || Identity.OriginalParticipants.Num() > 4 || Identity.RunId == RunIdentity.RunId) return false;
    if (!URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateInitialSaveData(Members, Identity, OutError));
    if (!Save || (bTarget && !ConfigureTargetRun(Save.Get(), OutError))) return false;
    Save->Version = FRunSaveFormat::Select(true, Identity.Origin, Save->Phase);
    RunInnTable::Prepare(*Save);
    for (const FRunParticipantData& Participant : Identity.OriginalParticipants)
    {
        Save->Participation.HumanParticipants.Add(Participant.AccountId);
    }
    RunChoiceLog::Begin(*Save);
    if (!ValidateSave(Save.Get(), OutError)) return false;
    TArray<uint8> Payload;
    if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Payload))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedSerialize", "관리 Run을 저장 데이터로 변환하지 못했습니다.");
        return false;
    }
    TUniquePtr<FLocalRunAuthorityLease> Lease;
    FRunAuthorityRecordData Record;
    if (FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).Create(Identity.RunId, Identity.HostEpoch, Payload, Lease, Record, OutError) != ERunAuthorityResult::Success) return false;
    ApplySaveData(Save.Get());
    ManagedLease = MoveTemp(Lease);
    ManagedStamp = Record.Stamp;
    ManagedResumeTarget = Identity.RunId;
    bManagedResumePending = false;
    bCheckpointSaving = true;
    SaveError = FText::GetEmpty();
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ReadManagedSave(FGuid RunId, FRunAuthorityRecordData& OutRecord, TStrongObjectPtr<URunSaveGame>& OutSave, FText& OutError) const
{
    OutError = NSLOCTEXT("ManagedRun", "ReadContext", "관리 Run을 조회하려면 원래 참가자로 배정된 개발용 호출자 문맥이 필요합니다.");
    if (!bHasLocalCallerContext || !RunId.IsValid()) return false;
    FRunAuthorityRecordData Record;
    if (FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).Read(RunId, Record, OutError) != ERunAuthorityResult::Success) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Record.Payload)));
    if (Save && !RunContentMigration::RemoveDeletedSkills(*Save, OutError)) return false;
    if (Save && !RunContentMigration::RestoreBowLoadouts(*Save, OutError)) return false;
    if (Save) RunContentMigration::RemoveTownSpecialtyOffers(*Save);
    if (Save) RunTownEncounters::FinalizeStories(*Save, true);
    if (!Save || Save->GetClass() != URunSaveGame::StaticClass() || !FRunSaveFormat::IsManaged(Save->Version) || !ValidateSave(Save.Get(), OutError))
    {
        OutError = NSLOCTEXT("ManagedRun", "InvalidPayload", "기준 저장소 본문이 유효한 개발용 v4 관리 Run이 아닙니다.");
        return false;
    }
    if (Record.Stamp.RunId != Save->Identity.RunId || Record.Stamp.HostEpoch != Save->Identity.HostEpoch || !URunIdentityLibrary::IsOriginalParticipant(Save->Identity, LocalCallerContext.AccountId))
    {
        OutError = NSLOCTEXT("ManagedRun", "RecordIdentity", "기준 저장의 Run·Host 세대 또는 조회자의 원래 참가 기록이 일치하지 않습니다.");
        return false;
    }
    OutSave = MoveTemp(Save);
    OutRecord = MoveTemp(Record);
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::ReadManagedRun(FGuid RunId, FManagedRunPreview& OutPreview, FText& OutError) const
{
    FRunAuthorityRecordData Record;
    TStrongObjectPtr<URunSaveGame> Save;
    if (!ReadManagedSave(RunId, Record, Save, OutError)) return false;
    FManagedRunPreview Preview;
    Preview.Stamp = Record.Stamp;
    Preview.Identity = Save->Identity;
    Preview.Participation = Save->Participation;
    Preview.Phase = Save->Phase;
    Preview.bHasCombatCheckpoint = Save->CombatCheckpoint.Revision > 0;
    Preview.CompletedNodeCount = Save->CompletedNodes.Num();
    Preview.TotalNodeCount = Save->Nodes.Num();
    Preview.bTownRun = Save->TargetRun.IsTownRun();
    Preview.TownName = Save->EncounterProgress.TownName;
    const auto* Owner = Save->Party.FindByPredicate([this](const FRunPartyMember& Member) { return Member.OwnerAccountId == GetLocalCaller(); });
    if (Owner) Preview.CharacterName = Owner->CharacterName;
    OutPreview = MoveTemp(Preview);
    return true;
}

TArray<FManagedRunPreview> URunStateSubsystem::FindManagedTownRuns() const
{
    TArray<FManagedRunPreview> Result;
    if (!bHasLocalCallerContext || bManagedRun || ManagedLease) return Result;
    // A file name is not proof of membership. Validate each canonical payload with the immutable local caller.
    // 파일 이름만으로 참가 여부를 판단하지 않고 고정된 본인 계정으로 각 기준 저장의 본문을 검증합니다.
    for (const FGuid& Id : FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).FindRunIds())
    {
        FManagedRunPreview Preview;
        FText Error;
        if (!ReadManagedRun(Id, Preview, Error) || !Preview.bTownRun
            || Preview.Phase == ERunPhase::Complete || Preview.Phase == ERunPhase::Defeat) continue;
        Result.Add(MoveTemp(Preview));
    }
    return Result;
}

bool URunStateSubsystem::SetManagedResumeTarget(FGuid RunId, FText& OutError)
{
    FManagedRunPreview Preview;
    if (!ReadManagedRun(RunId, Preview, OutError)) return false;
    if (bManagedRun && RunId != RunIdentity.RunId)
    {
        OutError = NSLOCTEXT("ManagedRun", "ActiveTarget", "활성 관리 Run을 닫기 전에는 재개 대상을 바꿀 수 없습니다.");
        return false;
    }
    ManagedResumeTarget = RunId;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ResumeManagedRun(const FRunAuthorityStamp& ExpectedStamp, const TArray<FRunAccountId>& HumanParticipants, FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "ResumeContext", "이전 실행을 닫고 최신 확정 기록으로 명시적으로 재개해야 합니다.");
    if (!bHasLocalCallerContext || bManagedRun || ManagedLease || Phase == ERunPhase::Combat || Phase == ERunPhase::Preparing || !ExpectedStamp.IsValid() || ExpectedStamp.HostEpoch == MAX_int32 || ExpectedStamp.Revision == MAX_int64) return false;
    FRunAuthorityRecordData Previous;
    TStrongObjectPtr<URunSaveGame> Save;
    if (!ReadManagedSave(ExpectedStamp.RunId, Previous, Save, OutError)) return false;
    if (Previous.Stamp != ExpectedStamp || Save->Phase == ERunPhase::Complete || Save->Phase == ERunPhase::Defeat)
    {
        OutError = NSLOCTEXT("ManagedRun", "StaleOrEnded", "기록이 변경되었거나 종료된 Run입니다. 최신 기록을 다시 확인해 주세요.");
        return false;
    }
    // Reject old combat payloads before changing participants, Host epochs, leases or stored bytes.
    // 참가자·Host 세대·lease·저장 바이트를 바꾸기 전에 기존 전투 본문을 거절합니다.
    if (Save->Phase == ERunPhase::Combat && Save->CombatCheckpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion)
    {
        OutError = NSLOCTEXT("ManagedRun", "RetiredCombatSave", "기존 순차 턴 관리 전투는 준비 계획 체크포인트로 재개할 수 없습니다. 기준 저장과 실행 권한은 변경하지 않습니다.");
        return false;
    }
    FRunParticipationData NextParticipation;
    NextParticipation.HumanParticipants = HumanParticipants;
    FRunIdentityData NextIdentity = Save->Identity;
    NextIdentity.HostAccountId = LocalCallerContext.AccountId;
    ++NextIdentity.HostEpoch;
    if (!URunParticipationLibrary::ValidateTransition(Save->Participation, Save->Identity, NextParticipation, NextIdentity, Save->Party, OutError)) return false;
    Save->Identity = NextIdentity;
    Save->Participation = NextParticipation;
    RunTownPairs::Expire(*Save);
    // A character handed to the AI leaves its building and vote; its stock and received items stay.
    // AI로 바뀐 캐릭터는 건물에서 나오고 표를 거두며 진열과 받은 아이템은 유지합니다.
    for (FRunPersonalState& State : Save->PersonalStates)
    {
        const FRunPartyMember* Member = Save->Party.FindByPredicate([&State](const FRunPartyMember& Entry) { return Entry.CharacterId == State.CharacterId; });
        if (Member && HumanParticipants.Contains(Member->OwnerAccountId)) continue;
        State.OpenEncounterId = NAME_None;
        State.bQuestBoard = false;
        State.bPvpReady = false;
    }
    if (!Save->QuestVote.Decision.IsValid()) Save->QuestVote.Votes.RemoveAll([&HumanParticipants](const FRunQuestVote& Vote) { return !HumanParticipants.Contains(Vote.AccountId); });
    if (Save->TargetRun.IsChoosingTown())
    {
        FRunQuestVoteState& Vote = Save->TargetRun.DestinationVote;
        Vote.Votes.RemoveAll([&HumanParticipants](const FRunQuestVote& Ballot) { return !HumanParticipants.Contains(Ballot.AccountId); });
        FRandomStream Tie(HashCombineFast(Save->TargetRun.EncounterSeed, Save->CompletedNodes.Num()));
        if (RunPersonalRules::Decide(Vote, HumanParticipants, Tie))
        {
            // Resolve the last ballot and arrival inside the lease acquisition, without touching the active Run before it succeeds.
            // 승계 저장에 마지막 투표와 도착을 함께 반영하고 성공 전에는 현재 Run을 바꾸지 않습니다.
            Save->TargetRun.Destinations.Last().Selected = Vote.Decision;
            Vote = FRunQuestVoteState();
            TStrongObjectPtr<URunStateSubsystem> Candidate(NewObject<URunStateSubsystem>(GetOuter()));
            Candidate->ApplySaveData(Save.Get());
            if (!Candidate->PrepareVisit(Save.Get()))
            {
                OutError = FText::FromString(TEXT("재개할 마을의 도착 처리를 완료하지 못했습니다."));
                return false;
            }
        }
    }
    if (Save->Phase == ERunPhase::Combat)
    {
        FRunControlModes Modes;
        if (!URunParticipationLibrary::ResolveControlModes(NextParticipation, NextIdentity, Save->Party, Modes, OutError)) return false;
        Save->CombatCheckpoint.Identity = NextIdentity;
        for (FCombatCheckpointUnit& Unit : Save->CombatCheckpoint.Units)
        {
            if (Unit.Team != ETeam::Player) continue;
            const EPartyControlMode* Mode = Modes.Find(Unit.CharacterId);
            if (!Mode)
            {
                OutError = FText::FromString(TEXT("원래 파티에 없는 캐릭터의 조작 상태를 조회할 수 없습니다."));
                return false;
            }
            Unit.PartyControlMode = *Mode;
            if (Unit.PartyControlMode == EPartyControlMode::ServerAI)
            {
                FCombatCheckpointRoundPlan* Plan = Save->CombatCheckpoint.RoundPlans.FindByPredicate([&Unit](const FCombatCheckpointRoundPlan& Entry) { return Entry.UnitId == Unit.RoundUnitId; });
                if (!Plan) return false;
                Plan->bReady = true;
            }
        }
    }
    if (!ValidateSave(Save.Get(), OutError)) return false;
    TArray<uint8> Payload;
    if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Payload))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedSerialize", "관리 Run을 저장 데이터로 변환하지 못했습니다.");
        return false;
    }
    TUniquePtr<FLocalRunAuthorityLease> Lease;
    FRunAuthorityRecordData Record;
    if (FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).Acquire(ExpectedStamp, NextIdentity.HostEpoch, Payload, Lease, Record, OutError) != ERunAuthorityResult::Success) return false;
    ApplySaveData(Save.Get());
    ManagedLease = MoveTemp(Lease);
    ManagedStamp = Record.Stamp;
    ManagedResumeTarget = ExpectedStamp.RunId;
    bManagedResumePending = true;
    bCheckpointSaving = true;
    SaveError = FText::GetEmpty();
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ConfirmManagedResumeStarted(FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "ConfirmLease", "재개를 확정하려면 현재 Host의 실행 lease가 필요합니다.");
    if (!HasManagedLease()) return false;
    ClearManagedMenuTravel();
    const bool bWasPending = bManagedResumePending;
    bManagedResumePending = false;
    OutError = FText::GetEmpty();
    if (bWasPending) OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::BeginManagedMenuTravel(FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "TravelContext", "현재 GameInstance의 대기 중인 관리 Run만 메뉴에서 이동할 수 있습니다.");
    UGameInstance* Instance = GetGameInstance();
    const FWorldContext* Context = Instance ? Instance->GetWorldContext() : nullptr;
    UEngine* Engine = Instance ? Instance->GetEngine() : nullptr;
    if (!bManagedResumePending || !HasManagedLease() || !Engine || !Context || Context->OwningGameInstance != Instance || !Context->World() || Context->World()->GetNetMode() != NM_Standalone) return false;
    ClearManagedMenuTravel();
    ManagedTravelSessionId = ManagedStamp.SessionId;
    ManagedTravelContextHandle = Context->ContextHandle;
    ManagedTravelEngine = Engine;
    ManagedTravelFailureHandle = Engine->OnTravelFailure().AddUObject(this, &URunStateSubsystem::HandleManagedTravelFailure);
    OutError = FText::GetEmpty();
    return true;
}

void URunStateSubsystem::ClearManagedMenuTravel()
{
    if (ManagedTravelEngine.IsValid() && ManagedTravelFailureHandle.IsValid()) ManagedTravelEngine->OnTravelFailure().Remove(ManagedTravelFailureHandle);
    ManagedTravelFailureHandle.Reset();
    ManagedTravelEngine.Reset();
    ManagedTravelSessionId.Invalidate();
    ManagedTravelContextHandle = NAME_None;
}

void URunStateSubsystem::HandleManagedTravelFailure(UWorld* World, ETravelFailure::Type, const FString&)
{
    UGameInstance* Instance = GetGameInstance();
    const FWorldContext* Context = Instance ? Instance->GetWorldContext() : nullptr;
    if (!bManagedResumePending || !HasManagedLease() || !ManagedTravelSessionId.IsValid() || ManagedTravelSessionId != ManagedStamp.SessionId || !IsValid(World) || World->GetGameInstance() != Instance || !Context || Context->ContextHandle != ManagedTravelContextHandle || Context->World() != World) return;
    // Travel may already have replaced the menu controller; keep the committed Host and AI record for retry.
    // 이동이 메뉴 컨트롤러를 이미 교체했을 수 있으므로 확정된 Host와 AI 기록을 재시도용으로 유지합니다.
    CloseManagedRun();
}

void URunStateSubsystem::CloseManagedRun()
{
    ClearManagedMenuTravel();
    if (!bManagedRun && !ManagedLease) return;
    ManagedLease.Reset();
    ManagedStamp = FRunAuthorityStamp();
    bManagedRun = false;
    bManagedResumePending = false;
    ClearRunMemory();
    OnRunStateChanged.Broadcast();
}

bool URunStateSubsystem::InitializeRun(const TArray<FRunPartyMember>& Members, FText& OutError)
{
    return InitializeStandaloneRun(Members, false, OutError);
}

bool URunStateSubsystem::InitializeTargetRun(const TArray<FRunPartyMember>& Members, FText& OutError)
{
    return InitializeStandaloneRun(Members, true, OutError);
}

bool URunStateSubsystem::StartSavedStandaloneRun(const TArray<FRunPartyMember>& Members, bool bTarget, FText& OutError)
{
    // The new Run overwrites the save that still holds the last Run's settlement, so that settlement goes first.
    // 새 Run은 지난 Run의 정산이 남은 저장을 덮어쓰므로 그 정산을 먼저 반영합니다.
    if (!RetryPendingRating(OutError)) return false;
    // The menu must not replace the last rating result when the new checkpoint fails.
    // 새 게임의 첫 저장이 실패하면 메뉴에서 이전 평점 결과를 유지합니다.
    const FString PreviousSlot = RatingSlot;
    const FPlayerRatingProfile PreviousProfile = SettledRatingProfile;
    UseLocalRatingProfile();
    if (InitializeStandaloneRun(Members, bTarget, OutError, true)) return true;
    RatingSlot = PreviousSlot;
    SettledRatingProfile = PreviousProfile;
    return false;
}

bool URunStateSubsystem::InitializeStandaloneRun(const TArray<FRunPartyMember>& Members, bool bTarget, FText& OutError, bool bRequirePersistence)
{
    if (bTarget && GetWorld()
        && GetWorld()->GetNetMode() != NM_Standalone)
    {
        OutError = FText::FromString(TEXT("상대 파티와의 대결은 현재 싱글플레이에서만 시작할 수 있습니다."));
        return false;
    }
    int32 PlayerSlot = INDEX_NONE;
    if (!URunParticipationLibrary::ResolveStandalonePlayerSlot(Members, PlayerSlot, OutError)) return false;
    // Standalone runs use a per-run development identity until an authenticated provider is integrated.
    // 인증 공급자 연동 전까지 싱글플레이는 Run마다 별도의 개발용 식별자를 사용합니다.
    FRunIdentityData Identity;
    Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
    Identity.Origin = ERunIdentityOrigin::LocalDevelopment;
    Identity.RunId = ProjectARandom::NewRunGuid();
    Identity.HostEpoch = 1;
    FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
    Participant.JoinOrdinal = 1;
    Participant.AccountId.Provider = TEXT("Development");
    Participant.AccountId.Subject = ProjectARandom::NewRunGuid().ToString(EGuidFormats::Digits);
    Identity.HostAccountId = Participant.AccountId;
    TArray<FRunPartyMember> OwnedMembers = Members;
    for (FRunPartyMember& Member : OwnedMembers)
    {
        Member.bPlayerControlled = Member.bCreated && Member.SlotIndex == PlayerSlot;
        Member.CharacterId = Member.bCreated ? ProjectARandom::NewRunGuid() : FGuid();
        Member.OwnerAccountId = Member.bCreated ? Participant.AccountId : FRunAccountId();
    }
    return InitializeIdentifiedRun(OwnedMembers, Identity, bTarget, OutError, bRequirePersistence);
}

bool URunStateSubsystem::InitializeRunWithIdentity(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError, bool bTarget)
{
    return InitializeIdentifiedRun(Members, Identity, bTarget, OutError);
}

bool URunStateSubsystem::InitializeIdentifiedRun(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, bool bTarget, FText& OutError, bool bRequirePersistence)
{
    OutError = FText::GetEmpty();
    if (bManagedRun || ManagedLease)
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedActive", "현재 관리 세션을 먼저 닫아야 다른 진행을 불러올 수 있습니다.");
        return false;
    }
    TSet<int32> UsedSlots;
    int32 CreatedCount = 0;

    if (Members.Num() > 4)
    {
        OutError = FText::FromString(TEXT("파티는 최대 4명까지 구성할 수 있습니다."));
        return false;
    }

    for (const FRunPartyMember& Member : Members)
    {
        if (Member.SlotIndex < 0 || Member.SlotIndex >= 4
            || UsedSlots.Contains(Member.SlotIndex))
        {
            OutError = FText::FromString(TEXT("파티원마다 0~3번 중 서로 다른 칸을 지정해 주세요."));
            return false;
        }

        UsedSlots.Add(Member.SlotIndex);

        if (Member.bCreated)
        {
            if (Member.ClassId.IsNone() || Member.CharacterName.ToString().TrimStartAndEnd().IsEmpty())
            {
                OutError = FText::FromString(TEXT("생성한 캐릭터의 이름과 직업을 확인해 주세요."));
                return false;
            }

            ++CreatedCount;
        }
    }

    if (CreatedCount == 0)
    {
        OutError = FText::FromString(TEXT("캐릭터를 한 명 이상 생성해 주세요."));
        return false;
    }

    if (Identity.Origin == ERunIdentityOrigin::LegacyOffline)
    {
        OutError = NSLOCTEXT("RunStateSubsystemText", "M_72278B32", "새 진행에는 Run·참가자·캐릭터 식별 정보가 필요합니다.");
        return false;
    }
    if (!URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, OutError))
    {
        return false;
    }
    if (RunIdentity.RunId.IsValid() && RunIdentity.RunId == Identity.RunId)
    {
        OutError = NSLOCTEXT("RunStateSubsystemText", "M_3BB61A0B", "현재 Run의 참가자와 소유권을 새 게임 생성으로 교체할 수 없습니다. 복원은 이어하기를 사용해 주세요.");
        return false;
    }

    TStrongObjectPtr<URunSaveGame> Save(CreateInitialSaveData(Members, Identity, OutError));
    if (!Save) return false;
    if (bTarget)
    {
        if (!ConfigureTargetRun(Save.Get(), OutError)) return false;
        if (RunPersonalRules::Uses(Identity, Save->TargetRun)
            && Identity.SchemaVersion == URunIdentityLibrary::CurrentSchemaVersion)
        {
            for (const FRunParticipantData& Participant : Identity.OriginalParticipants) Save->Participation.HumanParticipants.Add(Participant.AccountId);
        }
        // Persistent starts validate the entire candidate in WriteSaveData, including the initial choices.
        // 영속 저장은 초기 선택 기록까지 완성한 뒤 WriteSaveData에서 전체를 검증합니다.
        if (!bCheckpointSaving && !bRequirePersistence
            && !ValidateSave(Save.Get(), OutError)) return false;
    }
    // Start the log after the Run froze its catalogs and generated the starting items.
    // Run이 카탈로그를 고정하고 시작 아이템을 생성한 뒤에 기록을 시작합니다.
    RunChoiceLog::Begin(*Save);
    return CommitSaveCandidate(Save.Get(), OutError, bRequirePersistence ? ESavePolicy::RequireWrite : ESavePolicy::FollowRun);
}

bool URunStateSubsystem::CanStartNode(FName NodeId) const
{
    if (!CanMutateManagedRun()
        || !MissingTownAccounts.IsEmpty()
        || bManagedResumePending
        || Phase != ERunPhase::Map
        || !Nodes.IsValidIndex(CompletedNodes.Num()))
    {
        return false;
    }

    return Nodes[CompletedNodes.Num()].NodeId == NodeId && !CompletedNodes.Contains(NodeId);
}

bool URunStateSubsystem::BeginEncounter(FName NodeId, FGameplayTag DifficultyTag)
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanStartNode(NodeId))
    {
        return false;
    }

    const FRunNodeDefinition& Node = Nodes[CompletedNodes.Num()];
    const bool bDifficultyChoice = TargetRun.PveDifficulty.SchemaVersion == 1 && CompletedNodes.Num() % 2 == 0;
    FRunTargetState Candidate = TargetRun;
    SaveError = NSLOCTEXT("RunPveDifficulty", "RequiredChoice", "표시된 PvE 난이도 하·중·상 중 하나를 선택해 주세요.");
    if (bDifficultyChoice)
    {
        if (Candidate.PveDifficulty.SelectedTags.Num() != CompletedNodes.Num() / 2 || !Candidate.PveDifficulty.Rules.ContainsByPredicate([DifficultyTag](const FRunPveDifficultyRule& Rule) { return Rule.DifficultyTag == DifficultyTag; })) return false;
        if (UsesPersonalTown() && QuestVote.Decision != DifficultyTag) return false;
        if (!RunGladiators::Allows(Candidate, CompletedNodes.Num(), DifficultyTag)) return false;
        Candidate.PveDifficulty.SelectedTags.Add(DifficultyTag);
    }
    else if (DifficultyTag.IsValid()) return false;
    const FRunProgressView Progress{Nodes, CompletedNodes, Node.NodeId, Node.EncounterId, ERunPhase::Preparing, ECombatResult::None};
    if (!RunPveDifficulty::Validate(Candidate, Progress, SaveError)) return false;
    // Commit the selection together with preparation only after every choice check succeeds.
    // 모든 선택 검사가 성공한 뒤 준비 상태와 난이도를 함께 확정합니다.
    TargetRun = MoveTemp(Candidate);
    GoldRewardState = FRunGoldRewardState();
    if (!IsTargetRun() && SkillShopState.SchemaVersion == 1) GoldRewardState.SchemaVersion = 1;
    PendingGoldRewardState = FRunGoldRewardState();
    PendingPersonalRewards.Reset();
    for (FRunPersonalState& State : PersonalStates) State.Reward = FRunGoldRewardState();
    CurrentNodeId = Node.NodeId;
    CurrentEncounterId = Node.EncounterId;
    CombatCheckpoint = FCombatCheckpointData();
    LastResult = ECombatResult::None;
    CombatReport = FCombatReport();
    Phase = ERunPhase::Preparing;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::MarkCombatStarted()
{
    if (!CanMutateManagedRun() || Phase != ERunPhase::Preparing)
    {
        return false;
    }

    Phase = ERunPhase::Combat;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::CompleteEncounter(ECombatResult Result)
{
    return CompleteEncounter(Result, {});
}

bool URunStateSubsystem::CompleteEncounter(ECombatResult Result, const TMap<int32, float>& FinalPartyHP)
{
    return CompleteEncounter(Result, FinalPartyHP, {});
}

bool URunStateSubsystem::CompleteEncounter(ECombatResult Result, const TMap<int32, float>& FinalPartyHP, const TMap<int32, TArray<FRunConsumableStack>>& FinalConsumables,
    const TMap<int32, float>* FinalPartyMP, const FCombatReport* Report, const TMap<int32, int32>& FinalPartyAmmo)
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || Phase != ERunPhase::Combat || (Result != ECombatResult::Victory && Result != ECombatResult::Defeat))
    {
        return false;
    }

    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    for (const TPair<int32, float>& Entry : FinalPartyHP)
    {
        FRunPartyMember* Member = Save->Party.FindByPredicate([&Entry](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Entry.Key; });
        if (!Member || !FMath::IsFinite(Entry.Value) || Entry.Value < 0.0f)
        {
            SaveError = NSLOCTEXT("RunCheckpoint", "FinalPartyHP", "전투 결과의 캐릭터 슬롯 또는 최종 체력이 유효하지 않습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        Member->CurrentHP = Entry.Value;
    }
    // Only Runs that track MP keep the battle's remaining MP; older Runs stay untracked.
    // MP를 추적하는 Run만 전투 후 남은 MP를 유지하며 이전 Run은 추적하지 않습니다.
    if (FinalPartyMP)
    {
        for (const TPair<int32, float>& Entry : *FinalPartyMP)
        {
            FRunPartyMember* Member = Save->Party.FindByPredicate([&Entry](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Entry.Key; });
            if (!Member || !FMath::IsFinite(Entry.Value) || Entry.Value < 0.0f)
            {
                SaveError = NSLOCTEXT("RunCheckpoint", "FinalPartyMP", "전투 결과의 캐릭터 슬롯 또는 최종 MP가 유효하지 않습니다. 기존 파티와 저장을 유지합니다.");
                return false;
            }
            if (Member->CurrentMP >= 0.0f) Member->CurrentMP = Entry.Value;
        }
    }
    if (Save->TargetRun.IsTownRun())
    {
        for (const TPair<int32, int32>& Entry : FinalPartyAmmo)
        {
            FRunPartyMember* Member = Save->Party.FindByPredicate([&Entry](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Entry.Key; });
            if (!Member || !RunEquipmentRules::SetEquippedAmmo(*Member, Entry.Value))
            {
                SaveError = FText::FromString(TEXT("전투 결과의 캐릭터 슬롯 또는 화살통 잔탄이 유효하지 않습니다. 기존 파티와 저장을 유지합니다."));
                return false;
            }
        }
    }
    for (const TPair<int32, TArray<FRunConsumableStack>>& Entry : FinalConsumables)
    {
        FRunPartyMember* Member = Save->Party.FindByPredicate([&Entry](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Entry.Key; });
        if (!Member)
        {
            SaveError = NSLOCTEXT("RunCheckpoint", "FinalConsumables", "전투 결과의 소모품 캐릭터 슬롯이 유효하지 않습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        Member->Consumables = Entry.Value;
    }
    if (!ValidateRecoverySave(Save.Get(), SaveError)) return false;
    // Discard any health above the original equipment cap when the borrowed accessory returns to the bag.
    // 장신구 능력치를 돌려줄 때 원래 장비 기준 상한을 넘는 체력만 정리합니다.
    for (auto& Member : Save->Party)
    {
        const auto* Seat = Save->TargetRun.InnTable.Seats.Find(Member.CharacterId);
        if (Seat && Seat->Is(TEXT("Town.Guest.Eunha.Base"))
            && !ValidateEquipmentChange(*Save, Member, false, SaveError)) return false;
    }
    if (!RunRobots::Settle(*Save, Report, Result == ECombatResult::Victory, SaveError)) return false;
    if (!RunTownMiddleEvents::Settle(*Save, Result == ECombatResult::Victory, Report, SaveError)) return false;
    if (!RunCompanions::Settle(*Save, Report, SaveError)) return false;
    RunTownRituals::OpenPearls(*Save, Report);
    if (!RunTownFair::Settle(*Save, Report, Result == ECombatResult::Victory, SaveError)) return false;
    RunInnTable::Settle(*Save, Report, Result == ECombatResult::Victory);
    if (!RunTownEarlyEvents::Settle(*Save, Report, Result == ECombatResult::Victory, SaveError)) return false;
    const bool bTrial = RunCompanions::IsTrial(TargetRun, CompletedNodes.Num());
    const bool bGladiator = !bTrial && TargetRun.Gladiators.IsOpen(CompletedNodes.Num());
    if (bTrial)
    {
        if (!RunCompanions::ResolveTrial(*Save, Result == ECombatResult::Victory, SaveError)) return false;
    }
    if (bGladiator)
    {
        if (!RunGladiators::Record(*Save, Result == ECombatResult::Victory, SaveError)) return false;
        if (Result == ECombatResult::Victory)
        {
            const FRunGladiatorBout& Bout = Save->TargetRun.Gladiators.Results.Last();
            RunChoiceLog::Add(*Save, ERunChoiceKind::Combat, CurrentEncounterId, FGuid(), Bout.Opponent, {Bout.Opponent}, Bout.Gold, TEXT("Victory"));
        }
    }
    // Trials return to the same quest on either outcome. The arena series continues only after a victory.
    // 특별전은 승패와 관계없이 같은 퀘스트로 돌아오며 투기장 연전은 승리할 때만 이어집니다.
    if (bTrial || (bGladiator && Result == ECombatResult::Victory))
    {
        Save->TargetRun.PveDifficulty.SelectedTags.Pop();
        Save->CurrentNode = NAME_None;
        Save->CurrentEncounter = NAME_None;
        Save->Result = ECombatResult::None;
        Save->QuestVote = FRunQuestVoteState();
        Save->Phase = ERunPhase::Map;
        if (UsesPersonalTown())
        {
            Save->TargetRun.CompletedEncounterChoices.Pop();
            Save->EncounterProgress.bCompleted = false;
            Save->CurrentNode = Save->CompletedNodes.IsEmpty() ? NAME_None : Save->CompletedNodes.Last();
            Save->Result = Save->CompletedNodes.IsEmpty() ? ECombatResult::None : ECombatResult::Victory;
            Save->Phase = ERunPhase::EncounterChoice;
            const TArray<FGuid> Humans = GetHumanLoadoutCharacterIds();
            for (FRunPersonalState& State : Save->PersonalStates) State.bQuestBoard = Humans.Contains(State.CharacterId);
        }
        return CommitSaveCandidate(Save.Get(), SaveError);
    }
    if (Result == ECombatResult::Victory && Save->TargetRun.LevelDesign.SchemaVersion == 1 && CompletedNodes.Num() % 2 == 0)
    {
        // Apply rest inside the unpublished result only after checking both saved and final HP against the old cap.
        // 이전 상한으로 저장 체력과 최종 체력을 확인한 뒤 미공개 결과 안에서만 휴식 회복을 적용합니다.
        const int32 GroupIndex = Save->TargetRun.GetGroupIndex(CompletedNodes.Num());
        const UPartyDefinitionDataAsset* Catalog = Cast<UPartyDefinitionDataAsset>(Save->Catalog.TryLoad());
        if (!Catalog || !Save->TargetRun.LevelDesign.Rules.IsValidIndex(GroupIndex))
        {
            SaveError = NSLOCTEXT("RunLevelDesign", "RestRuleMissing", "휴식 회복 규칙 또는 파티 카탈로그를 찾을 수 없습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        // A town heals everyone on arrival, so only Runs without towns rest after a quest.
        // 마을은 도착할 때 전원을 회복시키므로 마을이 없는 Run만 퀘스트 뒤에 휴식합니다.
        const float RestHP = Save->TargetRun.IsTownRun() ? 0.f : Save->TargetRun.LevelDesign.Rules[GroupIndex].RestHP;
        if (!UnitDataRules::IsValidAttribute(RestHP))
        {
            SaveError = NSLOCTEXT("RunLevelDesign", "RestInvalidAmount", "휴식 회복량이 유효하지 않습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        for (FRunPartyMember& Member : Save->Party)
        {
            if (!Member.bCreated) continue;
            const FRunPartyMember* Previous = PartyMembers.FindByPredicate([&Member](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Member.SlotIndex; });
            FProfessionDefinition Profession;
            if (!Previous)
            {
                SaveError = NSLOCTEXT("RunLevelDesign", "RestMissingMember", "휴식 회복 대상 캐릭터를 현재 파티에서 찾을 수 없습니다. 기존 파티와 저장을 유지합니다.");
                return false;
            }
            if (!Catalog->ResolveProfession(Member.ClassId, Profession, SaveError)) return false;
            const float CurrentMaxHP = RunStateValidation::GetCheckpointHealthLimit(*Save, Member, Profession);
            if (!UnitDataRules::IsValidHealth(CurrentMaxHP, Previous->CurrentHP) || !UnitDataRules::IsValidHealth(CurrentMaxHP, Member.CurrentHP))
            {
                SaveError = NSLOCTEXT("RunLevelDesign", "RestInvalidHP", "휴식 회복 전 체력이 현재 최대 체력을 벗어났습니다. 기존 파티와 저장을 유지합니다.");
                return false;
            }
            // Rest heals up to the grown equipped maximum and never lowers HP that is already above it.
            // 휴식은 성장 후 장착 최대치까지 회복하며 이미 그보다 높은 체력을 낮추지 않습니다.
            if (!ResolveProfessionAt(*Catalog, Save->TargetRun, Save->CompletedNodes.Num() + 1, Member, Profession, SaveError)) return false;
            if (Member.CurrentHP > 0.0f && RunTownEffects::CanRestoreHP(Member)) Member.CurrentHP = FMath::Max(Member.CurrentHP, FMath::Min(Profession.MaxHP, Member.CurrentHP + RestHP));
        }
    }
    if (Result == ECombatResult::Victory && IsTargetRun())
    {
        if (UsesPersonalTown())
        {
            // Each human draws alone, so two players may take separate copies of the same equipment.
            // 인간마다 따로 추첨하므로 두 사람이 같은 장비의 사본을 각자 받을 수 있습니다.
            const TArray<FGuid> Humans = GetHumanLoadoutCharacterIds();
            for (FRunPersonalState& State : Save->PersonalStates)
            {
                State.Reward = FRunGoldRewardState();
                if (!Humans.Contains(State.CharacterId)) continue;
                const int32 InnTarget = RunCombatRewards::InnTarget(Save->TargetRun, State.CharacterId, CompletedNodes.Num());
                if (!BuildSpoils(PendingPersonalRewards.FindOrAdd(State.CharacterId), State.Reward, InnTarget)) return false;
            }
        }
        else if (!BuildSpoils(PendingGoldRewardState, Save->GoldRewardState)) return false;
    }
    else if (Result == ECombatResult::Victory && (GoldRewardState.SchemaVersion == 1 || SkillShopState.SchemaVersion == 1))
    {
        if (PendingGoldRewardState.NodeId != CurrentNodeId)
        {
            const URunEncounterPoolDataAsset* Pool = GetEncounterPool();
            if (!Pool->BuildGoldRewards(CurrentNodeId, PendingGoldRewardState, SaveError)) return false;
        }
        Save->GoldRewardState = PendingGoldRewardState;
    }
    Save->Result = Result;
    Save->QuestVote = FRunQuestVoteState();
    if (Report) Save->CombatReport = *Report;

    const bool bRevive = Result == ECombatResult::Defeat && IsTargetRun() && Save->TargetRun.CanRevive();
    if (bRevive)
    {
        // A wipe with a life left passes this combat without reward and revives everyone at full HP and MP.
        // 목숨이 남은 전멸은 보상 없이 이 전투를 넘기고 전원을 최대 HP·MP로 부활시킵니다.
        const int32 CombatIndex = CompletedNodes.Num();
        const UPartyDefinitionDataAsset* Catalog = Cast<UPartyDefinitionDataAsset>(Save->Catalog.TryLoad());
        if (!Catalog)
        {
            SaveError = NSLOCTEXT("RunLives", "CatalogMissing", "부활에 필요한 파티 카탈로그를 찾을 수 없습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        // A lost PvP passes like a lost PvE, so the party moves on to the next town and tier without a win.
        // 진 PvP도 진 PvE처럼 넘기므로 파티는 승수 없이 다음 마을·다음 구간으로 갑니다.
        Save->TargetRun.LostCombats.Add(CombatIndex);
        // The win it missed is still owed, so a lost PvP adds one more tier to the end of the route.
        // 놓친 승리는 여전히 필요하므로 진 PvP는 경로 끝에 구간 하나를 더합니다.
        ExtendTargetRoute(*Save);
        Save->GoldRewardState = FRunGoldRewardState();
        for (FRunPersonalState& State : Save->PersonalStates) State.Reward = FRunGoldRewardState();
        for (FRunPartyMember& Member : Save->Party)
        {
            if (!Member.bCreated) continue;
            FProfessionDefinition Profession;
            if (!ResolveProfessionAt(*Catalog, Save->TargetRun, CombatIndex + 1, Member, Profession, SaveError)) return false;
            Member.CurrentHP = Profession.MaxHP;
            if (Member.CurrentMP >= 0.0f) Member.CurrentMP = static_cast<float>(Profession.MaxMP);
        }
        Save->Result = ECombatResult::Victory;
    }
    const FRunPveDifficultyState& Difficulty = Save->TargetRun.PveDifficulty;
    const bool bChoseDifficulty = Difficulty.SchemaVersion == 1 && CompletedNodes.Num() % 2 == 0 && !Difficulty.SelectedTags.IsEmpty();
    const FName CombatOutcome = Result == ECombatResult::Victory ? FName(TEXT("Victory")) : bRevive ? FName(TEXT("Revived")) : FName(TEXT("Defeat"));
    const FName PickedDifficulty = bChoseDifficulty ? Difficulty.SelectedTags.Last().GetTagName() : NAME_None;
    const TArray<FName> OfferedDifficulties = bChoseDifficulty ? RunChoiceLog::DifficultyChoices(Difficulty, Save->TargetRun.IsTownRun()) : TArray<FName>();
    RunChoiceLog::Add(*Save, ERunChoiceKind::Combat, CurrentEncounterId, FGuid(), PickedDifficulty, OfferedDifficulties, 0, CombatOutcome);
    for (FRunPartyMember& Member : Save->Party) Member.TownGrowth.OpeningPoison = 0;
    // Consume the bonus only with a committed combat result. A skipped quest keeps it for the snapshot battle.
    // 전투 결과를 저장할 때만 중첩을 소모합니다. 퀘스트를 건너뛰면 다음 스냅샷 전투까지 유지합니다.
    if (!Save->TargetRun.HotSpringGuests.IsEmpty())
    {
        if (CompletedNodes.Num() % 2 == 0 && (Result == ECombatResult::Victory || bRevive))
        {
            for (auto& Guest : Save->TargetRun.HotSpringGuests) Guest.Value.FireStacks = 0;
        }
        else
        {
            Save->TargetRun.HotSpringGuests.Reset();
            Save->TargetRun.InnVisit = 0;
        }
    }
    if (Result == ECombatResult::Victory || bRevive)
    {
        Save->CompletedNodes.AddUnique(CurrentNodeId);
        Save->Phase = ERunPhase::Result;
    }
    else
    {
        Save->Phase = ERunPhase::Defeat;
    }

    // Failed publication preserves combat and the unpublished roll for an identical retry.
    // 공개 실패 시 동일한 재시도를 위해 전투와 미공개 추첨 결과를 유지합니다.
    return CommitSaveCandidate(Save.Get(), SaveError);
}

bool URunStateSubsystem::BuildSpoils(FRunGoldRewardState& Pending, FRunGoldRewardState& OutReward, int32 InnTarget)
{
    OutReward = FRunGoldRewardState();
    const int32 CombatIndex = CompletedNodes.Num();
    if (CombatIndex % 2 == 0)
    {
        TArray<FRunMonsterDefinition> Roster;
        TArray<int32> GoldChoices;
        if (!RunPveDifficulty::Resolve(TargetRun, CombatIndex, Roster, GoldChoices, SaveError)) return false;
        if (!UsesWeaponSkills())
        {
            OutReward.SchemaVersion = 1;
            OutReward.NodeId = CurrentNodeId;
            OutReward.GoldChoices = MoveTemp(GoldChoices);
            return true;
        }
        if (Pending.NodeId != CurrentNodeId || !Pending.HasItemChoices())
        {
            FRandomStream RewardRandom(ProjectARandom::NewSeed());
            const RunCombatRewards::FLootEncounter Encounter{Roster, RunPveDifficulty::GetSelectedTag(TargetRun, CombatIndex), InnTarget != INDEX_NONE};
            const bool bLoot = UsesPersonalSpoils() && RunCombatRewards::BuildLoot(CurrentNodeId, ItemShopState, WeaponSkillRules, GoldChoices, Encounter, RewardRandom, Pending, SaveError);
            if (!bLoot)
            {
                if (UsesPersonalSpoils()) UE_LOG(LogProjectA, Warning, TEXT("[RunReward] %s 전리품을 만들지 못해 무기 3택1로 대신합니다. %s"), *CurrentNodeId.ToString(), *SaveError.ToString());
                if (!RunCombatRewards::Build(CurrentNodeId, ItemShopState, WeaponSkillRules, GoldChoices, RewardRandom, Pending, SaveError)) return false;
            }
        }
        OutReward = Pending;
        return true;
    }
    if (!UsesWeaponSkills() || !UsesPersonalSpoils() || !RunCombatRewards::AllowsPlunder(TargetRun, CombatIndex)) return true;
    const FPartySnapshot* Opponent = TargetRun.FindPvpOpponent(CombatIndex);
    if (!Opponent) return true;
    if (Pending.NodeId != CurrentNodeId || !Pending.IsPlunder())
    {
        FRandomStream PlunderRandom(ProjectARandom::NewSeed());
        if (!RunCombatRewards::BuildPlunder(CurrentNodeId, ItemShopState, WeaponSkillRules, *Opponent, PlunderRandom, Pending, SaveError, InnTarget)) return false;
    }
    OutReward = Pending;
    return true;
}

bool URunStateSubsystem::AbortEncounter()
{
    if (!CanMutateManagedRun() || HasCombatCheckpoint() || (Phase != ERunPhase::Preparing && (Phase != ERunPhase::Combat || LastResult != ECombatResult::None)))
    {
        return false;
    }

    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    if (Save->TargetRun.PveDifficulty.SchemaVersion == 1 && Save->CompletedNodes.Num() % 2 == 0)
    {
        if (Save->TargetRun.PveDifficulty.SelectedTags.Num() != Save->CompletedNodes.Num() / 2 + 1) return false;
        Save->TargetRun.PveDifficulty.SelectedTags.Pop();
    }
    Save->CurrentNode = NAME_None;
    Save->CurrentEncounter = NAME_None;
    Save->Phase = ERunPhase::Map;
    return CommitSaveCandidate(Save.Get(), SaveError);
}

TArray<FGuid> URunStateSubsystem::GetGoldRewardRecipientIds() const
{
    TArray<FGuid> Humans = GetHumanLoadoutCharacterIds();
    if (UsesPersonalTown())
    {
        Humans.RemoveAll([this](const FGuid& Id)
        {
            const FRunPersonalState* State = FindPersonalState(Id);
            return (ActivePersonalId.IsValid() && Id != ActivePersonalId) || !State || !State->Reward.HasValidChoiceCount() || State->Reward.NodeId.IsNone();
        });
        return Humans;
    }
    if (!GoldRewardState.HasValidChoiceCount() || GoldRewardState.NodeId.IsNone()) return {};
    return Humans;
}

bool URunStateSubsystem::CanContinueAfterRewards() const
{
    if (Phase != ERunPhase::Result || LastResult != ECombatResult::Victory) return false;
    if (UsesPersonalTown())
    {
        for (const FGuid& CharacterId : GetHumanLoadoutCharacterIds())
        {
            const FRunPersonalState* State = FindPersonalState(CharacterId);
            if (!State || (State->Reward.SchemaVersion != 0 && State->Reward.Claims.IsEmpty())) return false;
        }
        return true;
    }
    if (GoldRewardState.SchemaVersion == 0) return true;
    if (!GoldRewardState.HasValidChoiceCount() || GoldRewardState.NodeId != CurrentNodeId) return false;
    for (const FGuid& CharacterId : GetGoldRewardRecipientIds())
    {
        if (!GoldRewardState.Claims.ContainsByPredicate([CharacterId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == CharacterId; })) return false;
    }
    return true;
}

bool URunStateSubsystem::SelectGoldReward(const FRunAccountId& AccountId, FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex, FText& OutError)
{
    const FPersonalScope Personal(*this, CharacterId);
    OutError = NSLOCTEXT("RunGoldReward", "Unavailable", "현재 전투 보상을 선택할 수 없습니다.");
    const bool bItemReward = GoldRewardState.HasItemChoices();
    const bool bValidChoice = GoldRewardState.HasValidChoiceCount() && GoldRewardState.CanPick(ChoiceIndex);
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::Result || LastResult != ECombatResult::Victory || (GoldRewardState.SchemaVersion != 1 && !bItemReward) || ExpectedNodeId != CurrentNodeId || GoldRewardState.NodeId != ExpectedNodeId || !bValidChoice) return false;
    OutError = NSLOCTEXT("RunGoldReward", "OwnCharacterOnly", "본인이 직접 조작하는 캐릭터의 보상만 선택할 수 있습니다.");
    if (!GetGoldRewardRecipientIds().Contains(CharacterId) || !URunIdentityLibrary::IsCharacterOwner(RunIdentity, PartyMembers, CharacterId, AccountId)) return false;
    OutError = NSLOCTEXT("RunGoldReward", "AlreadyClaimed", "이 캐릭터는 전투 보상을 이미 받았습니다.");
    if (GoldRewardState.Claims.ContainsByPredicate([CharacterId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == CharacterId; })) return false;
    const FRunPartyMember* Member = PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
    const int32 Amount = GoldRewardState.IsPlunder() ? 0 : RunTownEffects::RewardGold(Member, bItemReward ? GoldRewardState.BonusGold : GoldRewardState.GoldChoices[ChoiceIndex]);
    OutError = NSLOCTEXT("RunGoldReward", "GoldOverflow", "보유 골드가 최대값을 초과하여 보상을 받을 수 없습니다.");
    if (!Member || Member->Gold < 0 || (Amount <= 0 && !GoldRewardState.IsPlunder()) || Member->Gold > MAX_int32 - Amount) return false;
    // Persist the selected copy, common bonus and receipt together before exposing the completed choice.
    // 선택 완료를 공개하기 전에 선택 사본·공통 골드·수령 내역을 한 번에 저장합니다.
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* RewardedMember = Save->Party.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
    RewardedMember->Gold += Amount;
    const TArray<FName> Choices = RunChoiceLog::RewardChoices(GoldRewardState);
    bool bFirst = true;
    for (int32 Index = 0; Index < Choices.Num(); ++Index)
    {
        if (!GoldRewardState.Grants(ChoiceIndex, Index)) continue;
        if (bItemReward) RewardedMember->Items.Add(GoldRewardState.ItemChoices[Index]);
        FRunGoldRewardClaim& Claim = Save->GoldRewardState.Claims.AddDefaulted_GetRef();
        Claim.CharacterId = CharacterId;
        Claim.ChoiceIndex = Index;
        RunChoiceLog::Add(*Save, ERunChoiceKind::Reward, ExpectedNodeId, CharacterId, Choices[Index], GoldRewardState.LoggedChoices(Choices, Index), bFirst ? Amount : 0);
        bFirst = false;
    }
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::ContinueRun()
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun()
        || bManagedResumePending
        || bTownPaused
        || TargetRun.IsChoosingTown()
        || !CanContinueAfterRewards()) return false;

    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    if (TargetRun.TownSelectionVersion == 2
        && CompletedNodes.Num() % 2 == 0
        && CompletedNodes.Num() < Nodes.Num())
    {
        FRunTownDestination& Offer = Save->TargetRun.Destinations.AddDefaulted_GetRef();
        if (!RunTownLayout::DrawDestinations(TargetRun, CompletedNodes.Num(), Offer.Candidates))
        {
            SaveError = FText::FromString(TEXT("다음 구간에 방문할 수 있는 마을을 찾지 못했습니다."));
            return false;
        }
        return CommitSaveCandidate(Save.Get(), SaveError);
    }
    return ContinueToVisit(Save.Get());
}

bool URunStateSubsystem::VoteTown(const FRunAccountId& Account, FName ExpectedNode, FGameplayTag Destination)
{
    SaveError = FText::FromString(TEXT("마을 후보와 투표 상태를 확인해 주세요."));
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun()
        || bManagedResumePending
        || bTownPaused
        || ExpectedNode != CurrentNodeId
        || !CanContinueAfterRewards()
        || !TargetRun.IsChoosingTown()
        || !TargetRun.Destinations.Last().Candidates.Contains(Destination)) return false;
    const TArray<FRunAccountId> Humans = GetHumanAccounts();
    if (!Humans.Contains(Account) || TargetRun.DestinationVote.Votes.ContainsByPredicate([&](const FRunQuestVote& Vote) { return Vote.AccountId == Account; })) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunQuestVoteState& Vote = Save->TargetRun.DestinationVote;
    FRunQuestVote& Ballot = Vote.Votes.AddDefaulted_GetRef();
    Ballot.AccountId = Account;
    Ballot.Choice = Destination;
    // Replaying a failed final write must not reroll a tie or pay arrival interest twice.
    // 마지막 저장을 재시도해도 동점을 다시 뽑거나 도착 이자를 두 번 지급하지 않습니다.
    FRandomStream Tie(HashCombineFast(TargetRun.EncounterSeed, CompletedNodes.Num()));
    if (!RunPersonalRules::Decide(Vote, Humans, Tie)) return CommitSaveCandidate(Save.Get(), SaveError);
    Save->TargetRun.Destinations.Last().Selected = Vote.Decision;
    Vote = FRunQuestVoteState();
    return ContinueToVisit(Save.Get());
}

bool URunStateSubsystem::ContinueToVisit(URunSaveGame* Save)
{
    return PrepareVisit(Save) && CommitSaveCandidate(Save, SaveError);
}

bool URunStateSubsystem::PrepareVisit(URunSaveGame* Save)
{
    Save->CurrentEncounter = NAME_None;
    const FRunRouteDefinition* Route = RunProgressRules::GetRouteForNodes(Save->Nodes);
    if (!Route) return false;
    if (IsTargetRun() && Save->CompletedNodes.Num() < Save->Nodes.Num())
    {
        Save->EncounterProgress.SelectedEncounterId = NAME_None;
        Save->EncounterProgress.bCompleted = false;
        Save->EncounterProgress.AfterCompletedNodeCount = Save->CompletedNodes.Num();
        Save->EncounterProgress.VisitIndex = 0;
        if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, Save->CompletedNodes.Num(), 0, Save->EncounterProgress.Offers))
        {
            SaveError = NSLOCTEXT("RunEncounter", "MissingNextOffers", "다음 인카운터 후보를 구성할 수 없습니다.");
            return false;
        }
        if (Save->EncounterProgress.IsTownVisit() && !RunTownLayout::ApplyVisit(Save->TargetRun, Save->CompletedNodes.Num(), Save->EncounterProgress)) return false;
    }
    if (Route->bRepeatEncounters && Save->EncounterProgress.SchemaVersion == 1 && Save->CompletedNodes.Num() >= Route->EncounterAfterCompletedNodes && Save->CompletedNodes.Num() < Route->Nodes.Num())
    {
        // Reset the next visit in the same durable transaction as Continue while retaining purchased content.
        // 구매한 콘텐츠는 유지하며 Continue와 같은 저장 트랜잭션에서 다음 방문을 초기화합니다.
        Save->EncounterProgress.SelectedEncounterId = NAME_None;
        Save->EncounterProgress.bCompleted = false;
        Save->EncounterProgress.AfterCompletedNodeCount = Save->CompletedNodes.Num();
    }
    Save->Phase = RunProgressRules::GetContinuationPhase(*Route, Save->CompletedNodes.Num(), Save->EncounterProgress);
    const bool bEnteringTown = Save->Phase == ERunPhase::EncounterChoice && Save->EncounterProgress.IsTownVisit();
    if (bEnteringTown)
    {
        // Returning from a won quest extends the same stay in this save; only the next town starts a new one.
        // 퀘스트에서 이기고 돌아오면 같은 저장에서 남은 시간을 늘리고 다음 마을에서만 새로 시작합니다.
        const bool bNewTown = Save->CompletedNodes.Num() % 2 == 0;
        const bool bFreeReroll = bNewTown
            && UsesWeaponSkills()
            && UsesPersonalSpoils()
            && RunCombatRewards::GrantsFreeReroll(Save->TargetRun, Save->CompletedNodes.Num() - 1, Save->ItemShopState);
        if (bNewTown)
        {
            Save->TownSecondsLeft = -1.f;
            for (FRunPersonalState& State : Save->PersonalStates) State.Stocks.Reset();
        }
        else Save->TownSecondsLeft = GetTownSecondsLeft() + GetDefault<UProjectATownSettings>()->QuestVictorySeconds;
        const UPartyDefinitionDataAsset* Catalog = Cast<UPartyDefinitionDataAsset>(Save->Catalog.TryLoad());
        if (!Catalog)
        {
            SaveError = FText::FromString(TEXT("마을 회복에 필요한 파티 카탈로그를 찾을 수 없습니다. 기존 파티와 저장을 유지합니다."));
            return false;
        }
        for (FRunPartyMember& Member : Save->Party)
        {
            if (!Member.bCreated) continue;
            // Refill on every arrival, including a return to the same town after a quest. Only a new town pays interest.
            // 퀘스트 후 같은 마을에 돌아올 때도 모든 화살통을 보충하고, 이자는 다음 마을에서만 지급합니다.
            RunEquipmentRules::RefillQuivers(Member);
            if (bNewTown)
            {
                Member.Gold += RunTownEffects::GoldInterest(Member);
                Member.bFreeTownReroll = bFreeReroll;
            }
            if (!Member.TownGrowth.Effects.IsEmpty()) Member.TownGrowth.Zone = RunTownServices::VisitNumber(Save->CompletedNodes.Num());
            // Every arrival restores the whole party, including the fallen and classes that otherwise cannot heal.
            // 마을에 도착할 때마다 쓰러진 파티원과 평소 회복할 수 없는 직업까지 전원을 완전히 회복시킵니다.
            FProfessionDefinition Profession;
            if (!ResolveProfessionAt(*Catalog, Save->TargetRun, Save->CompletedNodes.Num(), Member, Profession, SaveError)) return false;
            Member.CurrentHP = RunTownEffects::RecoveryLimit(Member, Profession.MaxHP);
            if (Member.CurrentMP >= 0.f) Member.CurrentMP = static_cast<float>(Profession.MaxMP);
        }
        // Plunder has no gold and a quest return pays no interest, so settling last leaves the interest unchanged.
        // 약탈에는 골드가 없고 퀘스트 복귀에는 이자가 없으므로 마지막에 정산해도 이자는 달라지지 않습니다.
        SettleCompanionSpoils(*Save);
    }
    return true;
}

bool URunStateSubsystem::SelectRunEncounter(FName EncounterId)
{
    if (!CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::EncounterChoice || EncounterProgress.bCompleted || !EncounterProgress.SelectedEncounterId.IsNone()) return false;
    if (UsesPersonalTown() && !ActivePersonalId.IsValid()) return false;
    const FRunEncounterOffer* Offer = EncounterProgress.Offers.FindByPredicate([EncounterId](const FRunEncounterOffer& Candidate) { return Candidate.EncounterId == EncounterId; });
    if (!Offer || !(IsTargetRun() ? Offer->IsSupportedEncounter() : Offer->IsSupportedShop())) return false;
    if (EncounterProgress.IsTownVisit() && RunTownEncounters::IsClosedSlot(*Offer)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    if (Offer->IsItemShop() && Save->EncounterProgress.IsTownVisit())
    {
        for (const auto& Member : Save->Party)
        {
            if (ActivePersonalId.IsValid() ? Member.CharacterId != ActivePersonalId : !Member.bPlayerControlled) continue;
            int32 Price = 0;
            if (!RunTownFair::Shop(Member, Offer->GetResolvedTag(), false, Price))
            {
                SaveError = FText::FromString(TEXT("이번 방문에는 알리바이 계약으로 이 가게에 들어갈 수 없습니다."));
                return false;
            }
        }
    }
    Save->EncounterProgress.SelectedEncounterId = EncounterId;
    Save->Phase = ERunPhase::Shop;
    if (Offer->IsService())
    {
        if (Save->TargetRun.Recovery.Revision == MAX_int32)
        {
            SaveError = NSLOCTEXT("RunCheckpoint", "RecoveryRevisionOverflow", "회복 상점 갱신 횟수가 한도에 도달해 시설을 열 수 없습니다.");
            return false;
        }
        ++Save->TargetRun.Recovery.Revision;
    }
    const FRunWeaponSkillRulesState* FrozenWeaponRules = Save->WeaponSkillRules.SchemaVersion == 1 ? &Save->WeaponSkillRules : nullptr;
    // Reopening stock the town visit already showed is not a new offer.
    // 마을 방문에서 이미 보여 준 진열을 다시 여는 것은 새 제시가 아닙니다.
    bool bNewItemStock = false;
    if (Save->EncounterProgress.IsTownVisit() && Offer->IsItemShop() && Save->ItemShopState.SchemaVersion == 1 && Save->ItemShopState.SelectionVersion == 1)
    {
        bNewItemStock = !Save->EncounterProgress.FindTownStock(Offer->EncounterId);
        if (!OpenTownShopStock(*Save, *Offer, SaveError)) return false;
        if (RunWeaponOrders::IsOpen(Save->EncounterProgress)
            && !RunWeaponOrders::Generate(Save->ItemShopState, Save->WeaponSkillRules, GetTypeHash(Save->Identity.RunId), SaveError)) return false;
    }
    else if (Offer->IsItemShop() && Save->ItemShopState.SchemaVersion == 1)
    {
        const bool bRolled = Save->ItemShopState.SelectionVersion == 1 ? RunItemShopCatalog::BeginVisit(Save->ItemShopState, Offer->EncounterId, Offer->ItemQuery, Offer->ItemStockPolicyVersion, SaveError, FrozenWeaponRules) : RunItemShopCatalog::Roll(Save->ItemShopState, false, FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag()), SaveError, FrozenWeaponRules);
        if (!bRolled) return false;
        bNewItemStock = true;
    }
    const bool bSkillStock = !Offer->IsItemShop() && !Offer->IsService() && URunEncounterPoolDataAsset::GetSkillShopOfferCount(Save->SkillShopState) > 0;
    if (bSkillStock && !URunEncounterPoolDataAsset::RollSkillShop(Save->SkillShopState, true, SaveError)) return false;
    TArray<FName> Doors;
    for (const FRunEncounterOffer& Candidate : EncounterProgress.Offers) Doors.Add(Candidate.EncounterId);
    RunChoiceLog::Add(*Save, ERunChoiceKind::Building, EncounterProgress.TownId, ActivePersonalId, EncounterId, MoveTemp(Doors));
    if (bNewItemStock) RunChoiceLog::Add(*Save, ERunChoiceKind::Stock, EncounterId, ActivePersonalId, NAME_None, RunChoiceLog::ItemStock(Save->ItemShopState.Offers));
    if (ItemShopState.PartyOrders.IsEmpty() && !Save->ItemShopState.PartyOrders.IsEmpty())
    {
        RunChoiceLog::Add(*Save, ERunChoiceKind::Stock, TEXT("PartyWeaponOrder"), ActivePersonalId, NAME_None, RunChoiceLog::ItemStock(Save->ItemShopState.PartyOrders));
    }
    if (bSkillStock) RunChoiceLog::Add(*Save, ERunChoiceKind::Stock, EncounterId, FGuid(), NAME_None, RunChoiceLog::SkillStock(Save->SkillShopState.Offers));
    return CommitSaveCandidate(Save.Get(), SaveError);
}

bool URunStateSubsystem::LeaveRunEncounter()
{
    if (EncounterProgress.IsTownVisit()) return LeaveTownBuilding();
    if (!CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::Shop || EncounterProgress.bCompleted || EncounterProgress.SelectedEncounterId.IsNone()) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->EncounterProgress.bCompleted = true;
    Save->Phase = ERunPhase::Map;
    if (IsTargetRun())
    {
        Save->TargetRun.CompletedEncounterChoices.Add(Save->EncounterProgress.SelectedEncounterId);
        if (Save->EncounterProgress.VisitIndex < 2)
        {
            ++Save->EncounterProgress.VisitIndex;
            Save->EncounterProgress.SelectedEncounterId = NAME_None;
            Save->EncounterProgress.bCompleted = false;
            Save->Phase = ERunPhase::EncounterChoice;
            if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, Save->CompletedNodes.Num(), Save->EncounterProgress.VisitIndex, Save->EncounterProgress.Offers))
            {
                SaveError = NSLOCTEXT("RunEncounter", "MissingNextOffers", "다음 인카운터 후보를 구성할 수 없습니다.");
                return false;
            }
        }
    }
    if (Save->Phase == ERunPhase::Map && !AssignPvpOpponent(*Save, SaveError)) return false;
    return CommitSaveCandidate(Save.Get(), SaveError);
}

bool URunStateSubsystem::AssignPvpOpponent(URunSaveGame& Save, FText& OutError) const
{
    const int32 CombatIndex = Save.CompletedNodes.Num();
    // Both quest skips and normal departures reach this point. Only leaving for PvP expires unused rerolls.
    // 퀘스트 건너뛰기와 일반 출발 모두 이곳을 거칩니다. PvP로 출발할 때만 남은 무료 리롤을 없앱니다.
    if (CombatIndex % 2 != 0)
    {
        for (FRunPartyMember& Member : Save.Party) Member.bFreeTownReroll = false;
    }
    TArray<FPartySnapshotCandidate> Candidates = LocalSnapshotCandidates;
    const bool bDummies = bPvpDummies || RatingSlot == PlayerRatingProfile::DefaultSlot;
    const bool bNewRound = CombatIndex % 2 != 0 && Save.TargetRun.PvpMatch.SchemaVersion == 1 && Save.TargetRun.PvpMatch.Rounds.Num() <= CombatIndex / 2;
    if (bDummies && bNewRound && Candidates.IsEmpty())
    {
        FText DummyError;
        if (!RunPvpDummies::BuildCandidates(Save.TargetRun, Save.TargetRun.GetPvpStage(CombatIndex), *GetPartyCatalog(), Candidates, DummyError))
        {
            UE_LOG(LogProjectA, Warning, TEXT("[RunStateSubsystem] 더미 유저를 불러오지 못해 내 파티를 복제합니다. %s"), *DummyError.ToString());
        }
    }
    return RunPvpMatch::Assign(Save.TargetRun, CombatIndex, Candidates, Save.Party, *GetPartyCatalog(), OutError);
}

bool URunStateSubsystem::IsPveQuestAvailable() const
{
    // The quest is offered in the town before each PvE node while that node is still unchosen.
    // 퀘스트는 각 PvE 노드 앞 마을에서 그 노드를 아직 고르지 않았을 때만 제공합니다.
    const int32 Completed = CompletedNodes.Num();
    return IsTargetRun() && TargetRun.IsTownRun() && TargetRun.PveDifficulty.SchemaVersion == 1 && Completed % 2 == 0 && Nodes.IsValidIndex(Completed) && TargetRun.PveDifficulty.SelectedTags.Num() == Completed / 2
        && EncounterProgress.IsTownVisit() && EncounterProgress.AfterCompletedNodeCount == Completed;
}

bool URunStateSubsystem::SkipPveQuest()
{
    return SkipQuest(false);
}

bool URunStateSubsystem::SkipQuest(bool bTimeUp)
{
    if (!MissingTownAccounts.IsEmpty() || RunCompanions::IsTrial(TargetRun, CompletedNodes.Num())) return false;
    // Co-op skips the quest by vote; only a stay that ended without a single vote passes it without one.
    // 협동은 투표로 퀘스트를 건너뛰며 한 표도 없이 체류 시간이 끝났을 때만 투표 없이 넘어갑니다.
    if (UsesPersonalTown() && !bTimeUp && QuestVote.Decision != RunPveDifficulty::GetSkippedTag()) return false;
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || !IsPveQuestAvailable()) return false;
    const bool bInTown = Phase == ERunPhase::EncounterChoice && !EncounterProgress.bCompleted && EncounterProgress.SelectedEncounterId.IsNone();
    const bool bOnQuestBoard = Phase == ERunPhase::Map && EncounterProgress.bCompleted;
    if (!bInTown && !bOnQuestBoard) return false;
    const int32 Completed = CompletedNodes.Num();
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    if (!RunTownMiddleEvents::Settle(*Save, false, nullptr, SaveError)) return false;
    if (!RunTownContracts::Depart(*Save, SaveError)) return false;
    FRunEncounterProgress& Progress = Save->EncounterProgress;
    TArray<FRunCompanionReport> Reports;
    if (bInTown)
    {
        if (!RunWorkshop::FinishOrders(*Save, SaveError)) return false;
        ActTownCompanions(*Save, Reports);
        Progress.bCompleted = true;
        Save->TargetRun.CompletedEncounterChoices.Add(Progress.TownId);
    }
    // The skipped PvE node passes without combat, reward or growth.
    // 건너뛴 PvE 노드는 전투·보상·성장 없이 지나갑니다.
    const FRunNodeDefinition& Node = Save->Nodes[Completed];
    RunChoiceLog::Add(*Save, ERunChoiceKind::QuestSkip, Node.EncounterId, FGuid(), RunPveDifficulty::GetSkippedTag().GetTagName(), RunChoiceLog::DifficultyChoices(Save->TargetRun.PveDifficulty, true));
    Save->TargetRun.PveDifficulty.SelectedTags.Add(RunPveDifficulty::GetSkippedTag());
    if (Save->TargetRun.Gladiators.IsOpen(Completed))
    {
        Save->TargetRun.Gladiators.NextOpponent = NAME_None;
        Save->TargetRun.Gladiators.bAwaitingReturn = false;
    }
    Save->CompletedNodes.Add(Node.NodeId);
    Save->CurrentNode = Node.NodeId;
    Save->CurrentEncounter = NAME_None;
    Save->Result = ECombatResult::Victory;
    Save->GoldRewardState = FRunGoldRewardState();
    for (FRunPersonalState& State : Save->PersonalStates) State.Reward = FRunGoldRewardState();
    RunPersonalRules::LeaveBuildings(Save->PersonalStates);
    Save->QuestVote = FRunQuestVoteState();
    // The party is already leaving town, so the boundary before PvP records its town as visited.
    // 파티는 이미 마을을 떠나므로 PvP 앞 경계의 마을은 방문한 것으로 기록합니다.
    Progress.SelectedEncounterId = NAME_None;
    Progress.bCompleted = false;
    Progress.AfterCompletedNodeCount = Completed + 1;
    Progress.VisitIndex = 0;
    if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, Completed + 1, 0, Progress.Offers) || (Progress.IsTownVisit() && !RunTownLayout::ApplyVisit(Save->TargetRun, Completed + 1, Progress)))
    {
        SaveError = NSLOCTEXT("RunEncounter", "MissingNextOffers", "다음 인카운터 후보를 구성할 수 없습니다.");
        return false;
    }
    Progress.bCompleted = true;
    Save->TargetRun.CompletedEncounterChoices.Add(Progress.TownId);
    Save->Phase = ERunPhase::Map;
    // Skipping the quest sets out for the PvP at once, so its opponent is matched in the same transaction.
    // 퀘스트를 건너뛰면 곧바로 PvP로 출발하므로 같은 저장 트랜잭션에서 상대를 배정합니다.
    if (!AssignPvpOpponent(*Save, SaveError) || !CommitSaveCandidate(Save.Get(), SaveError)) return false;
    PendingGoldRewardState = FRunGoldRewardState();
    if (!Reports.IsEmpty()) OnCompanionsActed.Broadcast(Reports);
    return true;
}

bool URunStateSubsystem::CanReturnToTown() const
{
    return Phase == ERunPhase::Map && EncounterProgress.bCompleted && IsPveQuestAvailable() && !TargetRun.CompletedEncounterChoices.IsEmpty() && TargetRun.CompletedEncounterChoices.Last() == EncounterProgress.TownId;
}

bool URunStateSubsystem::ReturnToTown()
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || !CanReturnToTown()) return false;
    // Undo only the departure record; the town, its offers and kept stock stay as they were.
    // 출발 기록만 되돌리며 마을·건물 후보·보관한 진열은 그대로 둡니다.
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->EncounterProgress.bCompleted = false;
    Save->QuestVote = FRunQuestVoteState();
    Save->TargetRun.CompletedEncounterChoices.Pop();
    if (!RunGladiators::Recover(*Save, SaveError)) return false;
    // Aborting preparation clears the active node. Restore the town boundary without replaying the completed fight.
    // 준비 취소는 진행 노드를 비우므로 완료 전투를 재처리하지 않고 마을 진입 시점의 진행 상태만 복구합니다.
    if (Save->CurrentNode.IsNone() && !Save->CompletedNodes.IsEmpty())
    {
        Save->CurrentNode = Save->CompletedNodes.Last();
        Save->Result = ECombatResult::Victory;
    }
    Save->Phase = ERunPhase::EncounterChoice;
    return CommitSaveCandidate(Save.Get(), SaveError);
}

bool URunStateSubsystem::IsTownStayOpen() const
{
    if (!IsTargetRun() || !EncounterProgress.IsTownVisit()) return false;
    return Phase == ERunPhase::EncounterChoice || Phase == ERunPhase::Shop || CanReturnToTown();
}

float URunStateSubsystem::GetTownSecondsLeft() const
{
    return TownSecondsLeft < 0.f ? GetDefault<UProjectATownSettings>()->StaySeconds : TownSecondsLeft;
}

bool URunStateSubsystem::AdvanceTownStay(float Seconds)
{
    if (bTownPaused || !IsTownStayOpen()) return false;
    TownSecondsLeft = FMath::Max(0.f, GetTownSecondsLeft() - FMath::Max(0.f, Seconds));
    return TownSecondsLeft <= 0.f;
}

bool URunStateSubsystem::EndTownStay()
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !IsTownStayOpen()
        || bTownPaused
        || !MissingTownAccounts.IsEmpty()
        || (UsesPersonalTown() && GetTownSecondsLeft() > 0.f)) return false;
    if (Phase == ERunPhase::Shop && !LeaveTownBuilding()) return false;
    if (!IsPveQuestAvailable()) return LeaveTownBuilding();
    if (UsesPersonalTown())
    {
        // Close the vote on what was received; a decided quest already on its way is started by the encounter manager.
        // 받은 표로 투표를 마감하며, 이미 확정해 출발한 퀘스트의 전투는 인카운터 관리자가 시작합니다.
        if (Phase == ERunPhase::EncounterChoice && ApplyQuestDecision(true)) return true;
        if (QuestVote.Decision.IsValid()) return Phase == ERunPhase::Map && QuestVote.Decision != RunPveDifficulty::GetSkippedTag();
        // A failed tally write is not an empty ballot box. Retry the same votes on the next deadline tick.
        // 개표 저장에 실패한 경우 0표로 건너뛰지 않고 다음 마감 처리에서 같은 표로 재시도합니다.
        if (!QuestVote.Votes.IsEmpty()) return false;
    }
    return SkipQuest(true);
}

bool URunStateSubsystem::LeaveTownBuilding()
{
    if (!CanMutateManagedRun() || bManagedResumePending || !IsTargetRun() || EncounterProgress.bCompleted) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunEncounterProgress& Progress = Save->EncounterProgress;
    if (Phase == ERunPhase::Shop && !Progress.SelectedEncounterId.IsNone())
    {
        // Keep the visible stock so returning to this building shows the same goods and sold marks.
        // 이 건물로 돌아왔을 때 같은 상품과 판매 표시가 보이도록 현재 진열을 보관합니다.
        StashTownShopStock(*Save);
        Progress.SelectedEncounterId = NAME_None;
        Save->Phase = ERunPhase::EncounterChoice;
        return CommitSaveCandidate(Save.Get(), SaveError);
    }
    if (Phase != ERunPhase::EncounterChoice || !Progress.SelectedEncounterId.IsNone()) return false;
    if (ActivePersonalId.IsValid() || (UsesPersonalTown() && IsPveQuestAvailable() && !QuestVote.Decision.IsValid())) return false;
    if (!MissingTownAccounts.IsEmpty()
        || (UsesPersonalTown()
            && !IsPveQuestAvailable()
            && GetTownSecondsLeft() > 0.f
            && !IsTownPartyReady())) return false;
    RunPersonalRules::LeaveBuildings(Save->PersonalStates);
    // Companions finish their own business before the opponent is matched, so a mirrored party copies their final gear.
    // 동료가 볼일을 마친 뒤 상대를 배정하므로 복제 상대도 동료의 최종 장비를 갖춥니다.
    TArray<FRunCompanionReport> Reports;
    if (Save->CompletedNodes.Num() % 2 != 0 && !RunTownContracts::Depart(*Save, SaveError)) return false;
    if (!RunWorkshop::FinishOrders(*Save, SaveError)) return false;
    ActTownCompanions(*Save, Reports);
    // Departure completes the visit and keeps the stock, so coming back to this town cannot reroll its shops.
    // 출발하면 방문을 완료하고 진열은 보관해 이 마을로 돌아와도 상점을 다시 뽑지 못하게 합니다.
    Progress.bCompleted = true;
    Save->TargetRun.CompletedEncounterChoices.Add(Progress.TownId);
    Save->Phase = ERunPhase::Map;
    // Leaving the town before a Snapshot battle matches its opponent, so the preview, the battle and a reload all meet the same one.
    // Snapshot 전투 앞 마을을 떠날 때 상대를 배정하므로 미리보기·전투·다시 불러오기가 모두 같은 상대를 만납니다.
    if (!AssignPvpOpponent(*Save, SaveError) || !CommitSaveCandidate(Save.Get(), SaveError)) return false;
    if (!Reports.IsEmpty()) OnCompanionsActed.Broadcast(Reports);
    return true;
}

void URunStateSubsystem::UpdatePartyMemberHP(int32 SlotIndex, float CurrentHP)
{
    if (!CanMutateManagedRun() || Phase != ERunPhase::Combat || !FMath::IsFinite(CurrentHP))
    {
        return;
    }

    for (FRunPartyMember& Member : PartyMembers)
    {
        if (Member.SlotIndex == SlotIndex && Member.bCreated)
        {
            Member.CurrentHP = FMath::Max(0.0f, CurrentHP);
            return;
        }
    }
}
