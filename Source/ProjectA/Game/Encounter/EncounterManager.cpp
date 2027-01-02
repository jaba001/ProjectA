#include "Game/Encounter/EncounterManager.h"
#include "Game/Encounter/EncounterPresentationAssets.h"
#include "Types/ProjectARandom.h"
#include "ProjectA.h"
#include "AbilitySystemComponent.h"
#include "Combat/CombatManager.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "Game/Run/RunWeaponActives.h"
#include "NiagaraSystem.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "Components/CapsuleComponent.h"
#include "Controller/PartyPlayerController.h"
#include "Controller/GameplayPlayerController.h"
#include "DataAsset/EncounterDefinitionDataAsset.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunInnCombat.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/GameState/GameplayGameState.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/IConsoleManager.h"
#include "Unit/EnemyUnit.h"
#include "Unit/PlayerUnit.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"

namespace
{
    TAutoConsoleVariable<float> CVarPveSpawnBudgetMs(TEXT("projecta.Encounter.PveSpawnBudgetMs"), 8.f, TEXT("싱글플레이 PvE 유닛 생성의 프레임당 시간 예산(ms)입니다. 0이면 한 프레임에 생성합니다."));

    bool RejectEncounterSpawn(const FString& Cause)
    {
        UE_LOG(LogProjectA, Display, TEXT("[EncounterSpawn] Rejected: %s"), *Cause);
        return false;
    }

    bool PrefersFront(const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills, bool bDefaultFront)
    {
        bool bMelee = false;
        bool bRanged = false;
        const FGameplayTag RangedTag = FGameplayTag::RequestGameplayTag(TEXT("Attack.Ranged"), false);
        for (const USkillDefinitionDataAsset* Skill : Skills)
        {
            FCombatRoundSkill Resolved;
            FText Error;
            if (!IsValid(Skill) || !Skill->ResolveRoundSkill(Resolved, Error)) continue;
            bMelee |= Resolved.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee);
            bRanged |= Resolved.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)
                || Resolved.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)
                || (RangedTag.IsValid() && Resolved.EffectTags.HasTag(RangedTag));
        }
        // Melee equipment takes priority in mixed loadouts; unclassified units retain their authored depth.
        // 혼합 장비는 근접을 우선하며 분류 태그가 없는 유닛은 작성된 열을 유지합니다.
        if (bMelee) return true;
        return !bRanged && bDefaultFront;
    }

    ACombatGridTile* FindPlayerFormationTile(ACombatGridManager* Grid, FIntPoint Anchor, const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills)
    {
        const int32 PreferredY = PrefersFront(Skills, Anchor.Y == 1) ? 1 : 0;
        TArray<ACombatGridTile*> Candidates;
        for (const TPair<FIntPoint, ACombatGridTile*>& Entry : Grid->TileMap)
        {
            ACombatGridTile* Tile = Entry.Value;
            if (!IsValid(Tile)
                || Tile->GetOccupyingUnit()
                || Tile->GetTerritory() != ETileTerritory::Player) continue;
            if (CombatRoundRules::IsOwnTerritory(false, Tile->GridCoord)) Candidates.Add(Tile);
        }
        // Exhaust the preferred row before using the other row, preserving the authored lane when available.
        // 선호 열을 먼저 채운 뒤 다른 열을 사용하며 가능하면 작성된 가로 위치를 유지합니다.
        Candidates.Sort([PreferredY, Anchor](const ACombatGridTile& Left, const ACombatGridTile& Right)
        {
            const bool bLeftPreferred = Left.GridCoord.Y == PreferredY;
            const bool bRightPreferred = Right.GridCoord.Y == PreferredY;
            if (bLeftPreferred != bRightPreferred) return bLeftPreferred;
            const int32 LeftDistance = FMath::Abs(Left.GridCoord.X - Anchor.X);
            const int32 RightDistance = FMath::Abs(Right.GridCoord.X - Anchor.X);
            if (LeftDistance != RightDistance) return LeftDistance < RightDistance;
            if (Left.GridCoord.X != Right.GridCoord.X) return Left.GridCoord.X < Right.GridCoord.X;
            return Left.GridCoord.Y < Right.GridCoord.Y;
        });
        return Candidates.IsEmpty() ? nullptr : Candidates[0];
    }
}

struct AEncounterManager::FSpawnPlan
{
    TStrongObjectPtr<UEncounterDefinitionDataAsset> Definition;
    FPartySnapshot Snapshot;
    TArray<FSnapshotResolvedBuild> SnapshotBuilds;
    TArray<FRunMonsterDefinition> Roster;
    TArray<TArray<TStrongObjectPtr<USkillDefinitionDataAsset>>> MonsterSkills;
    TArray<FVector> EnemyPositions;
    int32 NextParty = 0;
    int32 NextEnemy = 0;
    double BudgetSeconds = 0.0;
    bool bUseSnapshot = false;

    int32 NumEnemies() const
    {
        return bUseSnapshot ? Snapshot.Members.Num() : Definition->EnemyUnitClasses.Num();
    }
};

AEncounterManager::AEncounterManager()
{
    PrimaryActorTick.bCanEverTick = false;
}

void AEncounterManager::InitializeEncounter(ACombatArena* InArena, ACombatManager* InCombatManager, UPartyDefinitionDataAsset* InPartyDefinition, const TMap<FName, TObjectPtr<UEncounterDefinitionDataAsset>>& InDefinitions)
{
    if (CombatManager)
    {
        CombatManager->OnCombatResult.RemoveAll(this);
        CombatManager->OnCombatViewChanged.RemoveAll(this);
    }
    Arena = InArena;
    CombatManager = InCombatManager;
    bPlanningCheckpointRetryAvailable = false;
    PartyDefinition = InPartyDefinition;
    Definitions = InDefinitions;
    RunState = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    RunState->OnCompanionsActed.RemoveAll(this);
    if (HasAuthority()) RunState->OnCompanionsActed.AddUObject(this, &AEncounterManager::HandleCompanionsActed);
    if (RunState->PartyDefinition)
    {
        PartyDefinition = RunState->PartyDefinition;
    }
    if (CombatManager)
    {
        CombatManager->OnCombatResult.AddUObject(this, &AEncounterManager::HandleCombatResult);
        CombatManager->OnCombatViewChanged.AddUObject(this, &AEncounterManager::HandleCombatViewChanged);
    }
    if (Arena)
    {
        Arena->CleanupArena();
    }
    SetPlayerCombatInput(false);
    if (HasAuthority())
    {
        TownClockTime = GetWorld()->GetTimeSeconds();
        GetWorldTimerManager().SetTimer(TownClockTimer, this, &AEncounterManager::UpdateTownClock, 0.25f, true);
    }
}

void AEncounterManager::UpdateTownClock()
{
    const double Now = GetWorld()->GetTimeSeconds();
    // A loading hitch must not consume the stay.
    // 로딩으로 멈춘 시간은 체류 시간에서 빼지 않습니다.
    const float Elapsed = static_cast<float>(FMath::Clamp(Now - TownClockTime, 0.0, 1.0));
    TownClockTime = Now;
    if (bShuttingDown || !RunState) return;
    if (!RunState->GetMissingTownAccounts().IsEmpty())
    {
        // Wait for the assigned connection to show this town, including after streaming a personal shop.
        // 개인 상점을 불러오는 경우에도 배정된 연결이 현재 마을을 표시할 때까지 기다립니다.
        const AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
        for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            const AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(It->Get());
            FRunAccountId Account;
            if (Mode
                && Controller
                && Controller->GetShownTown() == RunState->GetEncounterProgress().TownTag
                && Mode->ResolveRunParticipant(Controller, Account)) RunState->ConfirmTownReturn(Account);
        }
    }
    FText ManagedError;
    const bool bRunning = RunState->IsTownStayOpen()
        && !bPreparing && PendingResult == ECombatResult::None
        && IsTownShownToAll(RunState->GetEncounterProgress().TownTag)
        && ValidateManagedExecution(ManagedError);
    if (bRunning
        && RunState->AdvanceTownStay(Elapsed)
        && RunState->GetMissingTownAccounts().IsEmpty()
        && Now >= TownDepartureRetryTime)
    {
        // Space out retries when saving the departure fails.
        // 출발 저장에 실패하면 간격을 두고 다시 시도합니다.
        TownDepartureRetryTime = Now + 5.0;
        EndTownStay();
    }
    else if (bRunning
        && RunState->GetMissingTownAccounts().IsEmpty()
        && Now >= TownDepartureRetryTime
        && (RunState->IsTownPartyReady()
            || (RunState->IsPveQuestAvailable()
                && !RunState->GetQuestVote().Votes.IsEmpty()
                && RunState->GetQuestVote().Votes.Num() == RunState->GetHumanAccounts().Num())))
    {
        TownDepartureRetryTime = Now + 5.0;
        ResolveQuestDecision();
    }
    const bool bInTown = RunState->IsTownStayOpen();
    if (AGameplayGameState* State = GetWorld()->GetGameState<AGameplayGameState>()) State->SetTownClock(bInTown, bInTown && bRunning, RunState->GetTownSecondsLeft());
}

bool AEncounterManager::IsTownShownToAll(FGameplayTag TownTag) const
{
    const UTownLevelSubsystem* Towns = GetWorld()->GetSubsystem<UTownLevelSubsystem>();
    if (!Towns || Towns->GetShownTownTag() != TownTag) return false;
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(It->Get());
        if (Controller && !Controller->IsLocalController() && Controller->IsRunParticipant() && Controller->GetShownTown() != TownTag) return false;
    }
    return true;
}

bool AEncounterManager::EndTownStay()
{
    const bool bSucceeded = RunState->EndTownStay();
    FlowMessage = RunState->GetSaveError();
    if (bSucceeded) ResolveQuestDecision();
    if (!bSucceeded) UE_LOG(LogProjectA, Warning, TEXT("[Encounter] 체류 시간이 끝났지만 마을을 떠나지 못했습니다. %s"), *FlowMessage.ToString());
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

void AEncounterManager::HandleCompanionsActed(const TArray<FRunCompanionReport>& Reports)
{
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(It->Get());
        if (!Controller) continue;
        for (const FRunCompanionReport& Report : Reports) Controller->ClientReceiveCompanionReport(Report.Text);
    }
}

void AEncounterManager::HandleCombatViewChanged()
{
    if (!HasAuthority() || bShuttingDown) return;
    const ACombatRoundCoordinator* Coordinator = CombatManager ? CombatManager->GetRoundCoordinator() : nullptr;
    const bool bCanRetryPlanning = Coordinator && Coordinator->CanRetryPlanningCheckpoint();
    if (bPlanningCheckpointRetryAvailable == bCanRetryPlanning) return;
    bPlanningCheckpointRetryAvailable = bCanRetryPlanning;
    // Publish retry availability after the round changes its failure state, including automatic AI-only locking.
    // AI만 남은 자동 잠금을 포함해 라운드 실패 상태가 바뀐 뒤 재시도 가능 여부를 게시합니다.
    OnFlowChanged.Broadcast();
}

bool AEncounterManager::RequestStartNode(FName NodeId, FGameplayTag DifficultyTag, bool bBackgroundPreparation)
{
    if (!HasAuthority() || bShuttingDown || bPreparing || bPreparationAbortPending || PendingResult != ECombatResult::None || !RunState || !RunState->CanStartNode(NodeId))
    {
        return false;
    }
    if (!ValidateManagedExecution(FlowMessage))
    {
        OnFlowChanged.Broadcast();
        return false;
    }
    bPreparing = true;
    PreparationFailureMessage = FText::GetEmpty();
    FlowMessage = FText::GetEmpty();
    SetPlayerCombatInput(false);
    if (!RunState->BeginEncounter(NodeId, DifficultyTag))
    {
        bPreparing = false;
        FlowMessage = RunState->GetSaveError();
        OnFlowChanged.Broadcast();
        return false;
    }
    OnFlowChanged.Broadcast();
    if (bBackgroundPreparation)
    {
        // Let the confirmed Preparing view render before asynchronous asset work begins.
        // 비동기 에셋 준비 전에 확정된 Preparing 화면이 렌더링되도록 합니다.
        const FTimerDelegate Prepare = FTimerDelegate::CreateUObject(this, &AEncounterManager::StartBackgroundPreparation, ++PreparationGeneration);
        GetWorldTimerManager().SetTimer(PreparationTimer, Prepare, 0.05f, false);
        return true;
    }
    return CompletePreparation(false);
}

bool AEncounterManager::CompletePreparation(bool bBackground)
{
    if (!HasAuthority()
        || bShuttingDown
        || !bPreparing
        || !RunState
        || RunState->GetPhase() != ERunPhase::Preparing) return false;
    if (!ValidateManagedExecution(FlowMessage)) return FailPreparation(FlowMessage);
    if (!Arena || !CombatManager
        || !PartyDefinition)
    {
        UE_LOG(LogProjectA, Display, TEXT("[EncounterSetup] Arena=%s CombatManager=%s PartyDefinition=%s"), *GetNameSafe(Arena), *GetNameSafe(CombatManager), *GetNameSafe(PartyDefinition));
        return FailPreparation(FText::FromString(TEXT("전장 또는 파티 정보가 없어 전투를 준비할 수 없습니다.")));
    }
    TRACE_CPUPROFILER_EVENT_SCOPE(ProjectA_EncounterEntry);
    const double EntryStarted = FPlatformTime::Seconds();
    FText ArenaError;
    FName ArenaId;
    // Resolve the saved choice before preparing scenery; collision and checkpoint coordinates stay fixed.
    // 저장된 선택의 무대를 먼저 준비하며 충돌과 체크포인트 좌표는 고정합니다.
    if (!RunState->GetCurrentCombatArenaId(ArenaId, ArenaError) || !Arena->ApplyEnvironment(ArenaId, ArenaError) || !Arena->PrepareArena(ArenaError))
    {
        return FailPreparation(ArenaError);
    }
    const double ArenaReady = FPlatformTime::Seconds();
    UEncounterDefinitionDataAsset* Definition = Definitions.FindRef(RunState->GetCurrentEncounterId());
    if (RunState->IsTargetRun())
    {
        const FRunTargetState& Target = RunState->GetTargetRunState();
        const int32 CombatIndex = RunState->GetCompletedNodes().Num();
        // Tiers added by a lost PvP repeat the last group.
        // 진 PvP로 늘어난 구간은 마지막 묶음을 반복합니다.
        const int32 GroupIndex = Target.GetGroupIndex(CombatIndex);
        if (!Target.Groups.IsValidIndex(GroupIndex)) return FailPreparation(FText::FromString(TEXT("현재 구간의 전투 정보가 없습니다.")));
        Definition = NewObject<UEncounterDefinitionDataAsset>(this);
        if (CombatIndex % 2 != 0) Definition->SnapshotCatalog = Cast<UOpponentSnapshotCatalogDataAsset>(Target.OpponentCatalog.TryLoad());
        else if (Target.LevelDesign.QuestVersion == 0)
        {
            for (const FSoftClassPath& Path : Target.Groups[GroupIndex].EnemyClasses) Definition->EnemyUnitClasses.Add(Path.TryLoadClass<AEnemyUnit>());
        }
    }
    FSpawnPlan Plan;
    if (!IsValid(Definition) || !PrepareSpawnPlan(Definition, Plan)) return FailSpawn();
    const bool bLocalPreparation = bBackground && GetNetMode() == NM_Standalone
        && !RunState->IsManagedRun();
    if (bLocalPreparation && !Plan.Roster.IsEmpty()) Plan.BudgetSeconds = CVarPveSpawnBudgetMs.GetValueOnGameThread() * 0.001;
    if (!SpawnNextBatch(Plan)) return FailSpawn();
    const double ArenaMs = (ArenaReady - EntryStarted) * 1000.0;
    const double SpawnMs = (FPlatformTime::Seconds() - ArenaReady) * 1000.0;
    if (!bBackground) return StartPreparedCombat(ArenaMs, SpawnMs);
    if (bLocalPreparation)
    {
        if (Plan.NextEnemy < Plan.NumEnemies()) PendingSpawns = MakeShared<FSpawnPlan>(MoveTemp(Plan));
        SchedulePreparationStep(ArenaMs, SpawnMs);
    }
    else CompleteBackgroundPreparation(PreparationGeneration, ArenaMs, SpawnMs);
    return true;
}

bool AEncounterManager::FailSpawn()
{
    return FailPreparation(FlowMessage.IsEmpty() ? FText::FromString(TEXT("전장에 유닛을 배치하지 못했습니다. 선택 화면에서 다시 시도하세요.")) : FlowMessage);
}

void AEncounterManager::SchedulePreparationStep(double ArenaMs, double SpawnMs)
{
    // Keep the final checkpoint separate from the last spawn frame, with input disabled until both finish.
    // 마지막 생성 프레임과 첫 저장을 분리하고 두 작업이 끝날 때까지 입력을 차단합니다.
    const FTimerDelegate Step = FTimerDelegate::CreateUObject(this, &AEncounterManager::CompleteBackgroundPreparation, PreparationGeneration, ArenaMs, SpawnMs);
    GetWorldTimerManager().SetTimer(PreparationTimer, Step, UE_SMALL_NUMBER, false);
}

bool AEncounterManager::StartPreparedCombat(double ArenaMs, double SpawnMs)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(ProjectA_StartPreparedCombat);
    const double Start = FPlatformTime::Seconds();
    CombatManager->SetCombatGrid(Arena->Grid);
    TArray<AUnitBase*> Units;
    for (AUnitBase* Unit : SpawnedUnits)
    {
        Units.Add(Unit);
    }
    CombatManager->RegisterUnits(Units);
    FText AuthorityError;
    if (!ConfigureCombatParticipants(AuthorityError))
    {
        return FailPreparation(AuthorityError);
    }
    APlayerController* EntryController = GetWorld()->GetFirstPlayerController();
    const AGameplayPlayerController* PresentationController = Cast<AGameplayPlayerController>(EntryController);
    EncounterPresentationAssets::BeginArenaTransition();
    Arena->ActivateArena(PresentationController && PresentationController->IsEncounterPresentationTransitioning() ? nullptr : EntryController);
    if (!RunState->MarkCombatStarted())
    {
        return FailPreparation(FText::FromString(TEXT("전투 단계로 전환하지 못했습니다.")));
    }
    bPreparing = false;
    CombatManager->StartCombat_Internal();
    if (!CombatManager->IsCombatActive())
    {
        if (PendingResult != ECombatResult::None)
        {
            return true;
        }
        return FailPreparation(FText::FromString(TEXT("전투를 시작할 수 없습니다.")));
    }
    SetPlayerCombatInput(CombatManager->IsCombatActive());
    UE_LOG(LogProjectA, Log, TEXT("[Encounter] Started Node=%s Units=%d"), *RunState->GetCurrentNodeId().ToString(), SpawnedUnits.Num());
    OnFlowChanged.Broadcast();
    const double CombatMs = (FPlatformTime::Seconds() - Start) * 1000.0;
    UE_LOG(LogProjectA, Log, TEXT("[Perf] Encounter entry Arena=%.1fms Spawn=%.1fms CombatStart=%.1fms Total=%.1fms / 전투 진입 작업 시간"), ArenaMs, SpawnMs, CombatMs, ArenaMs + SpawnMs + CombatMs);
    return true;
}

bool AEncounterManager::CheckBackgroundPreparation(uint32 Generation)
{
    if (Generation != PreparationGeneration
        || bShuttingDown
        || !bPreparing) return false;
    if (RunState && RunState->GetPhase() == ERunPhase::Preparing) return true;
    // The Run already left preparation. Release this request without aborting the new phase or writing another checkpoint.
    // Run이 이미 준비 단계를 벗어났으므로 새 단계를 취소하거나 다시 저장하지 않고 현재 요청만 정리합니다.
    CancelBackgroundPreparation();
    CleanupEncounter();
    bPreparing = false;
    OnFlowChanged.Broadcast();
    return false;
}

void AEncounterManager::StartBackgroundPreparation(uint32 Generation)
{
    if (!CheckBackgroundPreparation(Generation)) return;
    TArray<FSoftObjectPath> Assets;
    const auto Add = [&Assets](const FSoftObjectPath& Path) { if (!Path.IsNull()) Assets.AddUnique(Path); };
    // The baked arena decoration and the opponent catalog were loaded synchronously at combat start and stalled the frame.
    // 구운 전투장 장식과 상대 카탈로그는 전투 시작 시 동기 로드되어 프레임을 멈추게 했으므로 함께 미리 읽습니다.
    FName ArenaId;
    FText ArenaError;
    if (Arena && RunState->GetCurrentCombatArenaId(ArenaId, ArenaError) && !ArenaId.IsNone()) Add(Arena->GetEnvironmentTemplatePath(ArenaId));
    if (RunState->IsTargetRun())
    {
        const FRunTargetState& Target = RunState->GetTargetRunState();
        const int32 CombatIndex = RunState->GetCompletedNodes().Num();
        const int32 GroupIndex = Target.GetGroupIndex(CombatIndex);
        if (CombatIndex % 2 == 0 && Target.Groups.IsValidIndex(GroupIndex))
        {
            if (Target.LevelDesign.SchemaVersion == 1)
            {
                TArray<FRunMonsterDefinition> Roster;
                TArray<int32> Gold;
                if (!RunPveDifficulty::Resolve(Target, CombatIndex, Roster, Gold, FlowMessage))
                {
                    FailPreparation(FlowMessage);
                    return;
                }
                for (const FRunMonsterDefinition& Monster : Roster)
                {
                    Add(Monster.UnitClass);
                    for (const FSoftObjectPath& Path : Monster.SkillPaths()) Add(Path);
                }
            }
            else for (const FSoftClassPath& Class : Target.Groups[GroupIndex].EnemyClasses) Add(Class);
        }
        else if (CombatIndex % 2 != 0) Add(Target.OpponentCatalog);
    }
    for (const FRunPartyMember& Member : RunState->GetPartyMembers())
    {
        if (!Member.bCreated || Member.CurrentHP == 0.f) continue;
        for (const FSoftObjectPath& Skill : Member.Skills) Add(Skill);
        FProfessionDefinition Profession;
        FText Error;
        if (RunState->ResolveMemberProfession(Member, Profession, Error) && Profession.AppearanceCatalog) Profession.AppearanceCatalog->CollectAssets(Member.Appearance, Assets);
        TArray<FRunEquipmentVisual> Visuals;
        if (!RunEquipmentRules::BuildVisuals(Member, Visuals, Error, false)) continue;
        for (const FRunEquipmentVisual& Visual : Visuals)
        {
            Visual.CollectMeshAssets(Assets);
            RunWeaponActives::CollectPresentationAssets(Visual.ItemTags, Assets);
        }
    }
    if (Assets.IsEmpty()) FinishBackgroundPreparation(Generation);
    else
    {
        // Retain the handle through spawning so synchronous consumers reuse the asynchronously loaded assets.
        // 스폰까지 핸들을 보존하여 동기 소비 경로가 비동기로 읽은 에셋을 재사용하도록 합니다.
        PreparationLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Assets, FStreamableDelegate::CreateUObject(this, &AEncounterManager::FinishBackgroundPreparation, Generation));
        if (!PreparationLoad) FailPreparation(FText::FromString(TEXT("전투에 필요한 데이터를 요청하지 못했습니다.")));
    }
}

void AEncounterManager::FinishBackgroundPreparation(uint32 Generation)
{
    if (!CheckBackgroundPreparation(Generation)) return;
    if (PreparationLoad)
    {
        TArray<UObject*> Loaded;
        PreparationLoad->GetLoadedAssets(Loaded);
        if (Loaded.Contains(nullptr))
        {
            FailPreparation(FText::FromString(TEXT("전투에 필요한 데이터를 불러오지 못했습니다. 선택 화면에서 다시 시도하세요.")));
            return;
        }
        // Skill effects are soft references inside the loaded skills; stream them before the combat session prepares them synchronously.
        // 스킬 이펙트는 읽은 스킬 안의 소프트 참조이므로 전투 세션이 동기로 준비하기 전에 비동기로 읽습니다.
        TArray<FSoftObjectPath> Effects;
        // Stream optional presentation assets alongside skills, without making a missing HUD a combat failure.
        // 표시 에셋은 스킬과 함께 미리 읽되 HUD 누락으로 전투 시작이 막히지는 않게 합니다.
        if (FApp::CanEverRender())
        {
            EncounterPresentationAssets::Collect(*RunState, Effects);
            Effects.Emplace(TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatMeterWidget.WBP_CombatMeterWidget_C"));
            Effects.Emplace(TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatMeterRow.WBP_CombatMeterRow_C"));
            Effects.Emplace(TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatFeedbackLayer.WBP_CombatFeedbackLayer_C"));
            Effects.Emplace(TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatUnitFeedback.WBP_CombatUnitFeedback_C"));
            Effects.Emplace(TEXT("/Game/User_JeHoon/Blueprint/UI/BP_PvpPortraitStage.BP_PvpPortraitStage_C"));
            Effects.Emplace(TEXT("/Game/DemonicUI/UI_icons_nobg/Fight_eq_icon_nb.Fight_eq_icon_nb"));
            Effects.Emplace(TEXT("/Game/DemonicUI/UI_icons_nobg/Scull_eq_icon_nb.Scull_eq_icon_nb"));
            Effects.Emplace(TEXT("/Game/DemonicUI/Story_icons/Hero.Hero"));
            Effects.Emplace(TEXT("/Game/DemonicUI/Story_icons/demon.demon"));
        }
        const auto AddSkill = [&Effects](const USkillDefinitionDataAsset* Skill)
        {
            FCombatRoundSkill Resolved;
            FText Error;
            if (Skill && Skill->ResolveRoundSkill(Resolved, Error)) CombatSkillPresentation::CollectAssetPaths(Resolved, Effects);
        };
        for (const UObject* Asset : Loaded)
        {
            if (const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Asset)) AddSkill(Skill);
            else if (const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(Asset)) for (const auto& Entry : Catalog->Skills) AddSkill(Entry.Value);
        }
        // Save validation no longer loads opponent equipment, so the recorded PvP opponent's meshes and body materials are streamed here instead of loading synchronously while spawning.
        // 저장 검증이 상대 장비를 로드하지 않으므로, 기록된 PvP 상대의 메시와 몸체 머티리얼을 생성 중 동기 로드 대신 여기서 스트리밍합니다.
        const int32 CombatIndex = RunState->GetCompletedNodes().Num();
        if (RunState->IsTargetRun() && CombatIndex % 2 != 0)
        {
            const FRunTargetState& Target = RunState->GetTargetRunState();
            const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(Target.OpponentCatalog.ResolveObject());
            const FPartySnapshot* Opponent = Target.FindPvpOpponent(CombatIndex);
            FSnapshotItemCatalog ItemCatalog(RunState->GetPartyMembers());
            if (Catalog && Opponent) for (const FPartySnapshotMember& Member : Opponent->Members)
            {
                FSnapshotResolvedBuild Build;
                FText Error;
                if (!Catalog->ResolveBuild(Member, Build, Error, &ItemCatalog, false)) continue;
                for (const FRunEquipmentVisual& Visual : Build.Visuals)
                {
                    Visual.CollectMeshAssets(Effects);
                    if (FApp::CanEverRender()) EncounterPresentationAssets::Equipment(Visual.ItemTags, Effects);
                }
            }
        }
        if (!Effects.IsEmpty())
        {
            // A failed effect request falls back to the existing synchronous preparation, which reports missing assets.
            // 이펙트 요청이 실패하면 누락 에셋을 보고하는 기존 동기 준비로 진행합니다.
            PreparationEffectLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Effects, FStreamableDelegate::CreateUObject(this, &AEncounterManager::FinishBackgroundEffectPreparation, Generation));
            if (PreparationEffectLoad) return;
        }
    }
    CompletePreparation(true);
}

void AEncounterManager::FinishBackgroundEffectPreparation(uint32 Generation)
{
    if (!CheckBackgroundPreparation(Generation)) return;
#if WITH_EDITORONLY_DATA
    if (PreparationEffectLoad && FApp::CanEverRender())
    {
        // Polling can start a deferred compile on the game thread. Give each pending system and the final spawn separate frames.
        // 컴파일 확인 시 게임 스레드에서 지연된 작업을 시작할 수 있으므로 각 시스템과 최종 생성을 별도 프레임에 처리합니다.
        TArray<UObject*> Loaded;
        PreparationEffectLoad->GetLoadedAssets(Loaded);
        for (UObject* Asset : Loaded)
        {
            UNiagaraSystem* System = Cast<UNiagaraSystem>(Asset);
            if (!IsValid(System) || !System->HasOutstandingCompilationRequests(true)) continue;
            System->PollForCompilationComplete();
            const FTimerDelegate Retry = FTimerDelegate::CreateUObject(this, &AEncounterManager::FinishBackgroundEffectPreparation, Generation);
            PreparationTimer = GetWorldTimerManager().SetTimerForNextTick(Retry);
            return;
        }
    }
#endif
    CompletePreparation(true);
}

void AEncounterManager::CompleteBackgroundPreparation(uint32 Generation, double ArenaMs, double SpawnMs)
{
    if (!CheckBackgroundPreparation(Generation)) return;
    if (!IsValid(Arena)
        || !IsValid(Arena->Grid)
        || !IsValid(CombatManager)
        || SpawnedUnits.IsEmpty()
        || SpawnedUnits.ContainsByPredicate([](const AUnitBase* Unit) { return !IsValid(Unit); }))
    {
        FailPreparation(FText::FromString(TEXT("전투 준비 중 전장 또는 유닛을 찾을 수 없습니다.")));
        return;
    }
    if (PendingSpawns)
    {
        const double Started = FPlatformTime::Seconds();
        TSharedPtr<FSpawnPlan> Plan = MoveTemp(PendingSpawns);
        if (!SpawnNextBatch(*Plan))
        {
            FailSpawn();
            return;
        }
        if (Generation != PreparationGeneration) return;
        if (Plan->NextEnemy < Plan->NumEnemies()) PendingSpawns = MoveTemp(Plan);
        SchedulePreparationStep(ArenaMs, SpawnMs + (FPlatformTime::Seconds() - Started) * 1000.0);
        return;
    }
    StartPreparedCombat(ArenaMs, SpawnMs);
    if (Generation != PreparationGeneration) return;
    PreparationLoad.Reset();
    PreparationEffectLoad.Reset();
}

void AEncounterManager::CancelBackgroundPreparation()
{
    ++PreparationGeneration;
    PendingSpawns.Reset();
    GetWorldTimerManager().ClearTimer(PreparationTimer);
    if (PreparationLoad) PreparationLoad->CancelHandle();
    if (PreparationEffectLoad) PreparationEffectLoad->CancelHandle();
    PreparationLoad.Reset();
    PreparationEffectLoad.Reset();
}

bool AEncounterManager::ConfigureCombatParticipants(FText& OutError)
{
    UCombatActionAuthority* Authority = CombatManager ? CombatManager->GetActionAuthority() : nullptr;
    if (!Authority || !Authority->ConfigureRun(RunState->GetRunIdentity(), RunState->GetPartyMembers(), PartyActors, OutError, RunState->IsManagedRun()))
    {
        return false;
    }
    // Use the existing authority transition and companion planner without changing ordinary Run ownership.
    // 일반 Run 소유권을 바꾸지 않고 기존 권위 전환과 동료 계획기를 사용합니다.
    if (ProjectARandom::IsBalanceSimulation())
    {
        for (const TPair<int32, TObjectPtr<AUnitBase>>& Entry : PartyActors)
        {
            if (!Authority->SetPartyControlMode(Cast<APlayerUnit>(Entry.Value), EPartyControlMode::ServerAI, OutError)) return false;
        }
        return true;
    }
    if (RunState->HasParticipationRoster())
    {
        if (!ValidateManagedExecution(OutError, true))
        {
            return false;
        }
        // The persistent roster determines control when each encounter creates its actors.
        // 각 전투의 액터를 생성할 때 영속 참가 목록으로 조작 방식을 결정합니다.
        for (const TPair<int32, TObjectPtr<AUnitBase>>& Entry : PartyActors)
        {
            APlayerUnit* Player = Cast<APlayerUnit>(Entry.Value);
            EPartyControlMode ControlMode = EPartyControlMode::Human;
            if (!Player || !URunParticipationLibrary::ResolveControlMode(RunState->GetParticipation(), RunState->GetRunIdentity(), RunState->GetPartyMembers(), Authority->GetCharacterId(Player), ControlMode, OutError) || !Authority->SetPartyControlMode(Player, ControlMode, OutError))
            {
                return false;
            }
        }
        AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
        if (!Mode || !Mode->ApplyCombatParticipantBindings(Authority))
        {
            OutError = NSLOCTEXT("EncounterManagerText", "M_620008E5", "현재 인간 참가자의 전투 연결 배정을 완료하지 못했습니다.");
            return false;
        }
        return true;
    }
    const FRunIdentityData& Identity = RunState->GetRunIdentity();
    APartyPlayerController* LocalController = Cast<APartyPlayerController>(GetWorld()->GetFirstPlayerController());
    if (GetNetMode() == NM_Standalone
        && LocalController
        && LocalController->IsLocalController()
        && Identity.HasSingleLocalParticipant())
    {
        int32 PlayerSlot = INDEX_NONE;
        if (!URunParticipationLibrary::ResolveStandalonePlayerSlot(RunState->GetPartyMembers(), PlayerSlot, OutError)) return false;
        // A dead selected character does not transfer human control to a surviving AI companion.
        // 선택한 캐릭터가 사망해도 살아 있는 AI 동료에게 인간 조작을 넘기지 않습니다.
        for (const TPair<int32, TObjectPtr<AUnitBase>>& Entry : PartyActors)
        {
            APlayerUnit* Player = Cast<APlayerUnit>(Entry.Value);
            if (!Player)
            {
                OutError = NSLOCTEXT("Encounter", "StandalonePlayerClass", "싱글플레이 파티원에 올바른 플레이어 유닛이 필요합니다.");
                return false;
            }
            if (!Authority->SetPartyControlMode(Player, Entry.Key == PlayerSlot ? EPartyControlMode::Human : EPartyControlMode::ServerAI, OutError)) return false;
        }
        if (!Authority->BindParticipant(LocalController, Identity.OriginalParticipants[0].AccountId))
        {
            OutError = NSLOCTEXT("EncounterManagerText", "M_B514EEED", "로컬 참가자를 전투에 연결하지 못했습니다.");
            return false;
        }
    }
    if (GetNetMode() != NM_Standalone)
    {
        AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
        if (!Mode || !Mode->ApplyCombatParticipantBindings(Authority))
        {
            OutError = NSLOCTEXT("EncounterManagerText", "M_7E1F8EA7", "원래 참가자 모두의 서버 연결 배정이 필요합니다.");
            return false;
        }
    }
    return true;
}

bool AEncounterManager::ValidateManagedExecution(FText& OutError, bool bAllowResumePending) const
{
    if (RunState && RunState->IsTownPaused())
    {
        OutError = FText::FromString(TEXT("재접속을 기다리는 동안에는 마을 이용이 중단됩니다."));
        return false;
    }
    if (!RunState || !RunState->IsManagedRun())
    {
        return true;
    }
    OutError = NSLOCTEXT("EncounterManagerText", "M_DB2BC52D", "현재 Host의 관리 Run 실행 권한과 완료된 복원이 필요합니다.");
    if (!HasAuthority() || bShuttingDown || !RunState->HasManagedLease() || (!bAllowResumePending && RunState->IsManagedResumePending()))
    {
        return false;
    }
    const AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    return Mode && Mode->ValidateManagedRunConnections(OutError);
}

bool AEncounterManager::ResumeManagedGameplay(FText& OutError)
{
    OutError = NSLOCTEXT("EncounterManagerText", "M_65A1BEFB", "재개할 관리 Run과 현재 Host의 실행 권한이 필요합니다.");
    if (!RunState || !RunState->IsManagedRun() || !ValidateManagedExecution(OutError, true))
    {
        FlowMessage = OutError;
        OnFlowChanged.Broadcast();
        return false;
    }
    if (RunState->GetPhase() == ERunPhase::Combat)
    {
        return RestoreSavedCombat(RunState->GetRunIdentity().HostAccountId, OutError);
    }
    const ERunPhase Phase = RunState->GetPhase();
    if ((Phase != ERunPhase::Map && Phase != ERunPhase::Result && Phase != ERunPhase::EncounterChoice && Phase != ERunPhase::Shop) || !SpawnedUnits.IsEmpty() || !RunState->ConfirmManagedResumeStarted(OutError))
    {
        if (OutError.IsEmpty())
        {
            OutError = NSLOCTEXT("EncounterManagerText", "M_9E202512", "진행 지도·승리 결과·인카운터 선택·상점에서만 전투 없는 관리 재개를 완료할 수 있습니다.");
        }
        FlowMessage = OutError;
        OnFlowChanged.Broadcast();
        return false;
    }
    FlowMessage = FText::GetEmpty();
    ResolveQuestDecision();
    OnFlowChanged.Broadcast();
    return true;
}

bool AEncounterManager::RestoreSavedCombat(const FRunAccountId& HostAccount, FText& OutError)
{
    OutError = NSLOCTEXT("EncounterManagerText", "M_8C3768DF", "유효한 준비 완료 저장과 원래 참가자의 연결이 있어야 전투를 복구할 수 있습니다.");
    if (!HasAuthority() || bShuttingDown || bPreparing || !SpawnedUnits.IsEmpty() || !RunState || RunState->GetPhase() != ERunPhase::Combat || !Arena || !CombatManager || !RunState->ValidateCheckpointHost(HostAccount, OutError) || !ValidateManagedExecution(OutError, true)) return false;
    const FCombatCheckpointData& Checkpoint = RunState->GetCombatCheckpoint();
    TMap<int32, TArray<FRunEquipmentVisual>> OpponentEquipment;
    if (Checkpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion
        || !UCombatCheckpointLibrary::Validate(Checkpoint, RunState->GetPartyMembers(), OutError, &RunState->GetWeaponSkillRules(),
            &OpponentEquipment, RunState->GetNoonDuelParticipant())) return false;
    TGuardValue<bool> PreparationGuard(bPreparing, true);
    SetPlayerCombatInput(false);
    const auto FailRestore = [this, &OutError]()
    {
        CleanupEncounter();
        FlowMessage = OutError.IsEmpty() ? NSLOCTEXT("EncounterManagerText", "M_8D587D3C", "준비 계획 복구를 완료하지 못했습니다. 확정 저장은 유지됩니다.") : OutError;
        OutError = FlowMessage;
        bPreparing = false;
        OnFlowChanged.Broadcast();
        return false;
    };
    FName ArenaId;
    if (!RunState->GetCurrentCombatArenaId(ArenaId, OutError) || !Arena->ApplyEnvironment(ArenaId, OutError) || !Arena->PrepareArena(OutError)) return FailRestore();
    Arena->SetWorldPveEnemies(Checkpoint.bWorldPveEnemies);
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 OpponentIndex = 0;
    for (const FCombatCheckpointUnit& Saved : Checkpoint.Units)
    {
        ACombatGridTile* Tile = Saved.bHasTile ? Arena->Grid->GetTileAtCoord(Saved.GridCoord) : nullptr;
        if (Saved.bHasTile && (!Tile || Tile->GetOccupyingUnit() || Tile->GetTerritory() != (Saved.Team == ETeam::Player ? ETileTerritory::Player : ETileTerritory::Enemy))) return FailRestore();
        AUnitBase* Unit = GetWorld()->SpawnActor<AUnitBase>(Cast<UClass>(Saved.UnitClass.TryLoad()), Saved.Transform, Params);
        if (!Unit) return FailRestore();
        SpawnedUnits.Add(Unit);
        if (Saved.Team == ETeam::Player) PartyActors.Add(Saved.PartySlot, Unit);
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        for (const FSoftObjectPath& Path : Saved.Skills) Skills.Add(Cast<USkillDefinitionDataAsset>(Path.TryLoad()));
        if (!Unit->ConfigureProfession(Saved.MaxHP, Saved.MaxMP, Skills, Saved.Speed, Saved.Strength, Saved.Intelligence)) return FailRestore();
        Unit->Consumables = Saved.Consumables;
        Unit->UnitIndex = Saved.RoundUnitId;
        Unit->RuntimeCharacterName = Saved.CharacterName;
        Unit->SetTownEffects(Saved.TownEffects, Saved.TownBond);
        Unit->NaturalArmor = Saved.NaturalArmor;
        Unit->SetSkillPriority(Saved.SkillPriority);
        if (!Unit->CharacterAppearance || !Unit->CharacterAppearance->SetAppearance(Unit->CharacterAppearance->AppearanceCatalog, Saved.Appearance)) return FailRestore();
        if (Saved.Team == ETeam::Player)
        {
            const FRunPartyMember* Member = RunState->GetPartyMembers().FindByPredicate([&Saved](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Saved.PartySlot && Candidate.CharacterId == Saved.CharacterId && Candidate.OwnerAccountId == Saved.OwnerAccountId; });
            TArray<FRunEquipmentVisual> Visuals;
            FRunPartyMember Trial;
            if (Member && RunInnCombat::AccessoryLoadout(*Member, RunState->GetTargetRunState().InnTable.Seats.Find(Member->CharacterId), Trial)) Member = &Trial;
            if (!Member || !RunEquipmentRules::BuildVisuals(*Member, Visuals, OutError)
                || !Unit->CharacterEquipment || !Unit->CharacterEquipment->SetEquipment(Member->Equipment.bHasLoadout, Visuals))
            {
                if (OutError.IsEmpty()) OutError = NSLOCTEXT("Encounter", "RestoreEquipment", "저장된 캐릭터 장비 메시를 복구하지 못했습니다.");
                return FailRestore();
            }
            Unit->OpeningPoison = Member->TownGrowth.OpeningPoison;
            Unit->SetTacticSlots(Member->SlotIndex, RunItemAiRules::ResolveAllySlot(*Member, RunState->GetPartyMembers()));
        }
        else if (const TArray<FRunEquipmentVisual>* Visuals = OpponentEquipment.Find(Saved.RoundUnitId))
        {
            if (!Unit->CharacterEquipment || !Unit->CharacterEquipment->SetEquipment(true, *Visuals))
            {
                OutError = FText::FromString(TEXT("저장된 상대의 장비를 복구하지 못했습니다."));
                return FailRestore();
            }
        }
        // Checkpoint validation compares opponents in snapshot order, including units that already died.
        // 체크포인트 검증과 같은 순서로 사망한 유닛까지 포함해 복제 조의 슬롯을 복원합니다.
        if (Saved.Team == ETeam::Enemy && Checkpoint.OpponentSnapshot.Members.IsValidIndex(OpponentIndex))
        {
            const FPartySnapshotMember& Opponent = Checkpoint.OpponentSnapshot.Members[OpponentIndex++];
            Unit->SetTacticSlots(Opponent.FormationSlot, Opponent.TacticAllySlot);
        }
        Unit->SetTeam(Saved.Team);
        Unit->HealingItemCount = Saved.HealingItemCount;
        Unit->HealingItemAmount = Saved.HealingItemAmount;
        Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), Saved.HP);
        if (!Unit->SetCurrentMP(Saved.MP)) return FailRestore();
        if (Saved.bDead) Unit->Die();
        else if (Tile) Unit->SetCurrentTile(Tile);
    }
    CombatManager->SetCombatGrid(Arena->Grid);
    TArray<AUnitBase*> Units;
    for (AUnitBase* Unit : SpawnedUnits) Units.Add(Unit);
    CombatManager->RegisterUnits(Units);
    if (!ConfigureCombatParticipants(OutError)) return FailRestore();
    if (RunState->IsManagedRun() && !RunState->ConfirmManagedResumeStarted(OutError)) return FailRestore();
    Arena->ActivateArena(GetWorld()->GetFirstPlayerController());
    CombatManager->StartCombat_Internal();
    if (!CombatManager->IsCombatActive()) return FailRestore();
    FlowMessage = FText::GetEmpty();
    OutError = FText::GetEmpty();
    SetPlayerCombatInput(true);
    bPreparing = false;
    OnFlowChanged.Broadcast();
    return true;
}

bool AEncounterManager::CanRetryCombatCheckpoint() const
{
    FText Error;
    if (!HasAuthority() || bShuttingDown || !RunState || bPreparing || !ValidateManagedExecution(Error, true))
    {
        return false;
    }
    const bool bCanResumeOutsideCombat = RunState->GetPhase() != ERunPhase::Combat && RunState->IsManagedRun() && RunState->IsManagedResumePending() && SpawnedUnits.IsEmpty();
    const bool bCanRestoreCombat = RunState->GetPhase() == ERunPhase::Combat && RunState->HasCombatCheckpoint() && SpawnedUnits.IsEmpty();
    const ACombatRoundCoordinator* Coordinator = CombatManager ? CombatManager->GetRoundCoordinator() : nullptr;
    const bool bCanRetryPlanning = Coordinator && Coordinator->CanRetryPlanningCheckpoint();
    return bPreparationAbortPending || bCanResumeOutsideCombat || bCanRestoreCombat || bCanRetryPlanning || (PendingResult != ECombatResult::None && !RunState->GetSaveError().IsEmpty());
}

bool AEncounterManager::RetryCombatCheckpoint(FText& OutError)
{
    if (!CanRetryCombatCheckpoint())
    {
        OutError = NSLOCTEXT("EncounterManagerText", "M_4D07B46C", "재시도할 전투 저장이 없습니다.");
        return false;
    }
    if (bPreparationAbortPending)
    {
        const bool bAborted = TryAbortPreparation();
        OutError = bAborted ? FText::GetEmpty() : FlowMessage;
        return bAborted;
    }
    if (RunState->GetPhase() == ERunPhase::Combat && RunState->HasCombatCheckpoint() && SpawnedUnits.IsEmpty()) return RestoreSavedCombat(RunState->GetRunIdentity().HostAccountId, OutError);
    ACombatRoundCoordinator* Coordinator = CombatManager ? CombatManager->GetRoundCoordinator() : nullptr;
    if (Coordinator && Coordinator->CanRetryPlanningCheckpoint())
    {
        const bool bRetried = Coordinator->RetryPlanningCheckpoint(OutError);
        FlowMessage = OutError;
        SetPlayerCombatInput(bRetried && CombatManager->IsCombatActive());
        OnFlowChanged.Broadcast();
        return bRetried;
    }
    if (RunState->IsManagedRun() && RunState->IsManagedResumePending() && SpawnedUnits.IsEmpty())
    {
        return ResumeManagedGameplay(OutError);
    }
    if (PendingResult != ECombatResult::None)
    {
        FinishEncounter();
    }
    if (CanRetryCombatCheckpoint())
    {
        OutError = FlowMessage;
        return false;
    }
    FlowMessage = FText::GetEmpty();
    SetPlayerCombatInput(CombatManager && CombatManager->IsCombatActive());
    OnFlowChanged.Broadcast();
    OutError = FText::GetEmpty();
    return true;
}

void AEncounterManager::SuspendForDisconnectedParticipant()
{
    if (!HasAuthority() || !CombatManager || !RunState || RunState->GetPhase() != ERunPhase::Combat)
    {
        return;
    }
    SetPlayerCombatInput(false);
    CombatManager->SuspendCombatForRecovery();
    FlowMessage = NSLOCTEXT("EncounterManagerText", "M_4E7FFA06", "원래 참가자의 연결이 끊겨 전투를 중단했습니다. 메뉴에서 마지막 확정 준비 계획부터 명시적으로 재개해야 하며 자동 Host 승계나 AI 전환은 수행하지 않습니다.");
    OnFlowChanged.Broadcast();
}

bool AEncounterManager::PrepareSpawnPlan(UEncounterDefinitionDataAsset* Definition, FSpawnPlan& Plan)
{
    const bool bTargetSnapshot = RunState->IsTargetRun() && RunState->GetCompletedNodes().Num() % 2 != 0;
    const bool bUseSnapshot = bTargetSnapshot || !Definition->OpponentSnapshotSlot.IsNone();
    Plan.Definition.Reset(Definition);
    Plan.bUseSnapshot = bUseSnapshot;
    FPartySnapshot& Snapshot = Plan.Snapshot;
    if (bUseSnapshot)
    {
        // Validate the entire saved party before spawning any encounter unit.
        // 인카운터 유닛을 생성하기 전에 저장된 파티 전체를 검증합니다.
        if (!IsValid(Definition->SnapshotCatalog))
        {
            FlowMessage = FText::FromString(TEXT("상대 파티의 직업과 스킬 목록을 찾을 수 없습니다."));
            return false;
        }
        if (bTargetSnapshot)
        {
            // Fight the opponent the Run recorded for this battle when the party left town.
            // 파티가 마을을 떠날 때 Run이 이 전투의 상대로 기록한 Snapshot과 싸웁니다.
            const FPartySnapshot* Opponent = RunState->GetTargetRunState().FindPvpOpponent(RunState->GetCompletedNodes().Num());
            if (!Opponent)
            {
                FlowMessage = FText::FromString(TEXT("이번 대결의 상대 정보가 저장되어 있지 않아 전투를 시작할 수 없습니다."));
                return false;
            }
            Snapshot = *Opponent;
        }
        else if (!UPartySnapshotLibrary::LoadSnapshot(Definition->OpponentSnapshotSlot, Snapshot, FlowMessage)) return false;
        // Validation and the builds spawned below read the item catalog once between them.
        // 검증과 아래에서 생성할 빌드가 아이템 카탈로그를 합쳐서 한 번만 읽습니다.
        FSnapshotItemCatalog ItemCatalog(bTargetSnapshot ? MakeConstArrayView(RunState->GetPartyMembers()) : TConstArrayView<FRunPartyMember>());
        if (!Definition->SnapshotCatalog->ValidateForEncounter(Snapshot, Arena->EnemyCoords.Num(), FlowMessage, &ItemCatalog))
        {
            return false;
        }
        TSet<ACombatGridTile*> FormationTiles;
        for (const FPartySnapshotMember& Member : Snapshot.Members)
        {
            if (!Arena->EnemyCoords.IsValidIndex(Member.FormationSlot))
            {
                FlowMessage = FText::FromString(TEXT("상대 파티의 배치 위치가 전장 범위를 벗어났습니다."));
                return false;
            }
            ACombatGridTile* Tile = Arena->Grid->GetTileAtCoord(Arena->EnemyCoords[Member.FormationSlot]);
            if (!Tile || Tile->GetOccupyingUnit() || Tile->GetTerritory() != ETileTerritory::Enemy || FormationTiles.Contains(Tile))
            {
                FlowMessage = FText::FromString(TEXT("상대 파티원마다 비어 있는 칸이 하나씩 필요합니다."));
                return false;
            }
            FormationTiles.Add(Tile);
            if (!Definition->SnapshotCatalog->ResolveBuild(Member, Plan.SnapshotBuilds.AddDefaulted_GetRef(), FlowMessage, &ItemCatalog))
            {
                return false;
            }
        }
    }
    TArray<FRunMonsterDefinition>& ResolvedRoster = Plan.Roster;
    if (!bUseSnapshot && RunState->IsTargetRun()
        && RunState->GetTargetRunState().LevelDesign.SchemaVersion == 1)
    {
        const FRunTargetState& Target = RunState->GetTargetRunState();
        TArray<int32> GoldChoices;
        if (!RunPveDifficulty::Resolve(Target, RunState->GetCompletedNodes().Num(), ResolvedRoster, GoldChoices, FlowMessage)) return false;
        // Populate the transient encounter from the same resolved card as the combat attributes.
        // 전투 능력치와 같은 카드에서 해석한 클래스로 임시 인카운터를 구성합니다.
        if (Target.LevelDesign.QuestVersion != 0)
        {
            for (const FRunMonsterDefinition& Monster : ResolvedRoster) Definition->EnemyUnitClasses.Add(Monster.UnitClass.TryLoadClass<AEnemyUnit>());
        }
        if (ResolvedRoster.Num() != Definition->EnemyUnitClasses.Num())
        {
            return RejectEncounterSpawn(FString::Printf(TEXT("the frozen roster has %d monsters but the encounter has %d enemy classes"), ResolvedRoster.Num(), Definition->EnemyUnitClasses.Num()));
        }
        for (int32 Index = 0; Index < ResolvedRoster.Num(); ++Index)
        {
            if (ResolvedRoster[Index].UnitClass != FSoftClassPath(Definition->EnemyUnitClasses[Index].Get()))
            {
                return RejectEncounterSpawn(FString::Printf(TEXT("monster %d class %s could not be loaded or differs from the frozen roster"), Index, *ResolvedRoster[Index].UnitClass.ToString()));
            }
        }
    }
    Arena->SetWorldPveEnemies(!bUseSnapshot);
    TArray<FVector> SpawnPositions;
    TArray<int32> PositionOrder;
    if (!bUseSnapshot)
    {
        double Radius = 0.0;
        TArray<int32> BackLine;
        for (int32 Index = 0; Index < Definition->EnemyUnitClasses.Num(); ++Index)
        {
            const TSubclassOf<AEnemyUnit> EnemyClass = Definition->EnemyUnitClasses[Index];
            if (!EnemyClass) return RejectEncounterSpawn(FString::Printf(TEXT("enemy %d has no unit class"), Index));
            const AEnemyUnit* Defaults = EnemyClass->GetDefaultObject<AEnemyUnit>();
            Radius = FMath::Max(Radius, static_cast<double>(Defaults->GetCapsuleComponent()->GetScaledCapsuleRadius()));
            TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
            if (!ResolvedRoster.IsEmpty())
            {
                if (!ResolvedRoster[Index].ResolveSkills(Skills, FlowMessage))
                {
                    return RejectEncounterSpawn(FString::Printf(TEXT("monster %d has invalid skills: %s"), Index, *FlowMessage.ToString()));
                }
                // Pin the entire ordered loadout across frames while spawning the encounter.
                // 여러 프레임에 걸쳐 전투를 준비하는 동안 모든 장착 스킬을 순서대로 유지합니다.
                auto& PinnedSkills = Plan.MonsterSkills.AddDefaulted_GetRef();
                for (USkillDefinitionDataAsset* Skill : Skills) PinnedSkills.Emplace(Skill);
            }
            else Skills = Defaults->GetEquippedSkillDataAssets();
            if (PrefersFront(Skills, true)) PositionOrder.Add(Index);
            else BackLine.Add(Index);
        }
        // Move only starting positions. The frozen order identifies enemies in checkpoints and rewards.
        // 시작 위치만 역할에 따라 나누고 체크포인트와 보상에서 적을 식별하는 편성 순서는 유지합니다.
        PositionOrder.Append(BackLine);
        if (!Arena->BuildPveSpawnPositions(PositionOrder.Num(), Radius, SpawnPositions))
        {
            FlowMessage = FText::FromString(TEXT("이 전장에 적 무리를 배치할 수 없습니다."));
            return RejectEncounterSpawn(FString::Printf(TEXT("invalid PvE formation in %s, count %d, radius %.2f"), *GetNameSafe(Arena), PositionOrder.Num(), Radius));
        }
        if (SpawnPositions.Num() != PositionOrder.Num()) return RejectEncounterSpawn(TEXT("invalid PvE spawn position count"));
        Plan.EnemyPositions.SetNumUninitialized(PositionOrder.Num());
        for (int32 Position = 0; Position < PositionOrder.Num(); ++Position) Plan.EnemyPositions[PositionOrder[Position]] = SpawnPositions[Position];
    }
    return true;
}

bool AEncounterManager::SpawnNextBatch(FSpawnPlan& Plan)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(ProjectA_SpawnEncounterBatch);
    const double Deadline = FPlatformTime::Seconds() + Plan.BudgetSeconds;
    const auto ShouldYield = [&Plan, Deadline]()
    {
        return Plan.BudgetSeconds > 0.0 && FPlatformTime::Seconds() >= Deadline;
    };
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.Owner = this;
    const TArray<FRunPartyMember>& Party = RunState->GetPartyMembers();
    const FGuid Duelist = RunState->GetNoonDuelParticipant();
    while (Plan.NextParty < Party.Num())
    {
        const FRunPartyMember& Member = Party[Plan.NextParty++];
        if (Duelist.IsValid() && Member.CharacterId != Duelist) continue;
        if (!Member.bCreated || Member.CurrentHP == 0.f) continue;
        if (!SpawnPartyMember(Member, Params)) return false;
        if (ShouldYield()) return true;
    }
    if (PartyActors.IsEmpty()) return RejectEncounterSpawn(TEXT("no created party member is alive"));
    while (Plan.NextEnemy < Plan.NumEnemies())
    {
        if (!SpawnEnemy(Plan, Plan.NextEnemy++, Params)) return false;
        if (ShouldYield()) break;
    }
    return true;
}

bool AEncounterManager::SpawnPartyMember(const FRunPartyMember& SavedMember, const FActorSpawnParameters& Params)
{
    FRunPartyMember Trial;
    const FRunInnSeat* Seat = RunState->GetTargetRunState().InnTable.Seats.Find(SavedMember.CharacterId);
    const FRunPartyMember& Member = RunInnCombat::AccessoryLoadout(SavedMember, Seat, Trial) ? Trial : SavedMember;
    if (!Arena->PlayerCoords.IsValidIndex(Member.SlotIndex))
    {
        return RejectEncounterSpawn(FString::Printf(TEXT("party slot %d is outside the arena's %d player coordinates"), Member.SlotIndex, Arena->PlayerCoords.Num()));
    }
    FProfessionDefinition Profession;
    if (!RunState->ResolveMemberProfession(Member, Profession, FlowMessage)) return false;
    // Custom encounters can provide a different loadout catalog from the Run's stat catalog.
    // 별도 전투는 진행 능력치와 다른 목록에서 스킬과 외형을 가져올 수 있습니다.
    const bool bUseRunCatalog = PartyDefinition == RunState->PartyDefinition;
    FProfessionDefinition EncounterProfession;
    if (!bUseRunCatalog && !PartyDefinition->ResolveProfession(Member.ClassId, EncounterProfession, FlowMessage)) return false;
    const FProfessionDefinition& Loadout = bUseRunCatalog ? Profession : EncounterProfession;
    TArray<TObjectPtr<USkillDefinitionDataAsset>> MemberSkills;
    if (!Loadout.ResolveMemberSkills(Member, MemberSkills, FlowMessage) || !Loadout.ValidateAppearance(Member.Appearance, FlowMessage)) return false;
    // Innate unarmed attacks must not pull an equipped archer or mage into the front row.
    // 기본 맨손 공격 때문에 원거리 무기를 장착한 궁수·마법사가 1열로 배치되지 않게 합니다.
    TArray<TObjectPtr<USkillDefinitionDataAsset>> FormationSkills;
    const FSoftObjectPath FormSkill = RunTownEffects::Combine(Member.TownGrowth.Effects).FormSkill;
    for (USkillDefinitionDataAsset* Skill : MemberSkills)
    {
        // Claws work only after the transformation, so they do not decide the row either.
        // 발톱은 변신한 뒤에만 쓰므로 배치 열을 정하는 데도 쓰지 않습니다.
        const FSoftObjectPath Path(Skill);
        if (!Member.InnateSkills.Contains(Path) && Path != FormSkill) FormationSkills.Add(Skill);
    }
    if (FormationSkills.IsEmpty()) FormationSkills = MemberSkills;
    ACombatGridTile* Tile = FindPlayerFormationTile(Arena->Grid, Arena->PlayerCoords[Member.SlotIndex], FormationSkills);
    TSubclassOf<APlayerUnit> UnitClass = Profession.CombatClass;
    if (!Tile || Tile->GetOccupyingUnit()
        || Tile->GetTerritory() != ETileTerritory::Player || !UnitClass)
    {
        return RejectEncounterSpawn(FString::Printf(TEXT("party slot %d has no free player tile or its profession has no combat class"), Member.SlotIndex));
    }
    // Component registration must see the selected outfit, otherwise the first spawn also loads all default clothing and groom bindings.
    // 컴포넌트 등록 전에 선택한 외형을 전달하여 첫 생성 시 기본 의상과 머리카락 바인딩까지 불러오는 일을 막습니다.
    FActorSpawnParameters PlayerParams = Params;
    PlayerParams.CustomPreSpawnInitialization = [&Profession, &Member](AActor* Actor)
    {
        if (UCharacterAppearanceComponent* Appearance = CastChecked<APlayerUnit>(Actor)->CharacterAppearance)
        {
            Appearance->AppearanceCatalog = Profession.AppearanceCatalog;
            Appearance->Selection = Member.Appearance;
        }
    };
    APlayerUnit* Unit = GetWorld()->SpawnActor<APlayerUnit>(UnitClass, Tile->GetActorLocation() + FVector(0.f, 0.f, 100.f), FRotator(0.f, 90.f, 0.f), PlayerParams);
    if (!Unit)
    {
        return RejectEncounterSpawn(FString::Printf(TEXT("party slot %d could not spawn %s"), Member.SlotIndex, *UnitClass->GetName()));
    }
    SpawnedUnits.Add(Unit);
    PartyActors.Add(Member.SlotIndex, Unit);
    if (!Unit->CharacterAppearance || !Unit->CharacterAppearance->SetAppearance(Profession.AppearanceCatalog, Member.Appearance))
    {
        FlowMessage = NSLOCTEXT("Encounter", "PartyAppearance", "캐릭터의 선택한 의상을 적용하지 못했습니다.");
        return false;
    }
    // Preserve the Run's purchased loadout while applying the profession's combat attributes.
    // 직업 전투 능력치를 적용하면서 Run에서 구매한 장착 스킬을 유지합니다.
    if (!Unit->ConfigureProfession(Profession.MaxHP, Profession.MaxMP, MemberSkills, Profession.Speed, Profession.Strength, Profession.Intelligence))
    {
        return RejectEncounterSpawn(FString::Printf(TEXT("party slot %d rejected its profession attributes or %d skills"), Member.SlotIndex, MemberSkills.Num()));
    }
    TArray<FRunEquipmentVisual> EquipmentVisuals;
    if (!RunEquipmentRules::BuildVisuals(Member, EquipmentVisuals, FlowMessage)
        || !Unit->CharacterEquipment
        || !Unit->CharacterEquipment->SetEquipment(Member.Equipment.bHasLoadout, EquipmentVisuals))
    {
        if (FlowMessage.IsEmpty()) FlowMessage = NSLOCTEXT("Encounter", "PartyEquipment", "캐릭터의 장착 아이템 메시를 적용하지 못했습니다.");
        return false;
    }
    Unit->RuntimeCharacterName = Member.CharacterName;
    Unit->OpeningPoison = Member.TownGrowth.OpeningPoison;
    Unit->SetTownEffects(Member.TownGrowth.Effects, Member.TownGrowth.Bond);
    Unit->SetSkillPriority(Member.SkillPriority);
    Unit->SetTacticSlots(Member.SlotIndex, RunItemAiRules::ResolveAllySlot(Member, RunState->GetPartyMembers()));
    Unit->Consumables = Member.Consumables;
    Unit->SetTeam(ETeam::Player);
    Unit->SetCurrentTile(Tile);
    if (Member.CurrentHP >= 0.f && Unit->GetAttributeSet())
    {
        Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), FMath::Clamp(Member.CurrentHP, 0.f, Unit->GetAttributeSet()->GetMaxHP()));
    }
    // Auto battle regenerates MP from zero. Manual rounds have no running clock, so they use the MP the Run holds.
    // 자동 전투는 MP를 0부터 채웁니다. 수동 라운드에는 흐르는 시간이 없어 Run이 가진 MP를 씁니다.
    if (GetDefault<UProjectAAutoBattleSettings>()->bEnableAutoBattle) Unit->SetCurrentMP(0);
    else if (Member.CurrentMP >= 0.f) Unit->SetCurrentMP(FMath::Clamp(FMath::RoundToInt(Member.CurrentMP), 0, Unit->GetMaxMP()));
    return true;
}

bool AEncounterManager::SpawnEnemy(const FSpawnPlan& Plan, int32 Index, const FActorSpawnParameters& Params)
{
    UEncounterDefinitionDataAsset* Definition = Plan.Definition.Get();
    const FPartySnapshotMember* Member = Plan.bUseSnapshot ? &Plan.Snapshot.Members[Index] : nullptr;
    TSubclassOf<AEnemyUnit> EnemyClass = Member ? Definition->SnapshotCatalog->EnemyClasses.FindRef(Member->ClassId) : Definition->EnemyUnitClasses[Index];
    if (!EnemyClass) return RejectEncounterSpawn(FString::Printf(TEXT("enemy %d has no unit class"), Index));
    ACombatGridTile* Tile = nullptr;
    if (Member && Member->bPartyMirror)
    {
        // Reflect the actual front or back row after the party's weapon-based deployment.
        // 무기로 정해진 아군의 실제 전열·후열을 상대 진영에 대칭 배치합니다.
        const AUnitBase* Ally = PartyActors.FindRef(Member->GetMirrorSourceSlot());
        if (!Ally || !Ally->GetCurrentTile()) return RejectEncounterSpawn(TEXT("복제할 출전 위치가 없습니다."));
        const int32 Lane = Arena->EnemyCoords[Member->FormationSlot].X;
        Tile = Arena->Grid->GetTileAtCoord(FIntPoint(Lane, 3 - Ally->GetCurrentTile()->GridCoord.Y));
    }
    else if (Member) Tile = Arena->Grid->GetTileAtCoord(Arena->EnemyCoords[Member->FormationSlot]);
    if (Member && (!Tile
        || Tile->GetOccupyingUnit()
        || Tile->GetTerritory() != ETileTerritory::Enemy)) return RejectEncounterSpawn(TEXT("invalid snapshot formation"));
    const FVector Ground = Tile ? Tile->GetActorLocation() : Plan.EnemyPositions[Index];
    const double HalfHeight = EnemyClass->GetDefaultObject<AEnemyUnit>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    AEnemyUnit* Unit = GetWorld()->SpawnActor<AEnemyUnit>(EnemyClass, Ground + FVector(0.f, 0.f, HalfHeight), FRotator(0.f, -90.f, 0.f), Params);
    if (!Unit)
    {
        return RejectEncounterSpawn(FString::Printf(TEXT("enemy %d could not spawn %s"), Index, *EnemyClass->GetName()));
    }
    SpawnedUnits.Add(Unit);
    if (Member)
    {
        if (!Unit->CharacterAppearance || !Unit->CharacterAppearance->SetAppearance(Unit->CharacterAppearance->AppearanceCatalog, Member->Appearance))
        {
            FlowMessage = NSLOCTEXT("Encounter", "OpponentAppearance", "상대 캐릭터의 선택한 의상을 적용하지 못했습니다.");
            return false;
        }
        // Opponents wear their items like the party: equipment stats, skills and meshes.
        // 상대도 파티처럼 아이템을 착용해 장비 능력치·스킬·메시를 적용합니다.
        const FSnapshotResolvedBuild& Build = Plan.SnapshotBuilds[Index];
        const int32 MaxMP = Member->bPartyMirror ? Build.Stats.MaxMP : UPartySnapshotLibrary::ResolveMaxMP(Build.Stats);
        if (!Unit->ConfigureProfession(Build.Stats.MaxHP, MaxMP, Build.Skills, Build.Stats.Speed, Build.Stats.Strength, Build.Stats.Intelligence)
            || !Unit->CharacterEquipment || !Unit->CharacterEquipment->SetEquipment(Build.bHasLoadout, Build.Visuals))
        {
            FlowMessage = FText::FromString(TEXT("상대 파티원의 전투 정보를 적용하지 못했습니다."));
            return false;
        }
        Unit->RuntimeCharacterName = FText::FromString(Member->CharacterName);
        Unit->SetTownEffects(Member->TownEffects, Member->TownBond);
        Unit->SetSkillPriority(Member->SkillPriority);
        Unit->SetTacticSlots(Member->FormationSlot, Member->TacticAllySlot);
        // Enemy item decisions are unsupported, so snapshot actors receive no implicit healing items.
        // 적 아이템 판단은 미지원이므로 스냅샷 액터에는 암묵적인 회복 아이템을 지급하지 않습니다.
        Unit->HealingItemCount = 0;
        Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), Build.Stats.CurrentHP);
        Unit->SetCurrentMP(Member->bPartyMirror ? Build.Stats.CurrentMP : UPartySnapshotLibrary::ResolveCurrentMP(Build.Stats));
    }
    else if (!Plan.Roster.IsEmpty())
    {
        // Spawn only the frozen stats and skill loadout, without rereading CSV or rerolling the monster.
        // CSV 재조회나 몬스터 재추첨 없이 고정 능력치와 장착 스킬 목록만 생성에 적용합니다.
        const FRunMonsterDefinition& Monster = Plan.Roster[Index];
        TArray<TObjectPtr<USkillDefinitionDataAsset>> EnemySkills;
        for (const auto& Skill : Plan.MonsterSkills[Index]) EnemySkills.Add(Skill.Get());
        if (!Unit->ConfigureProfession(Monster.MaxHP, Monster.MaxMP, EnemySkills, Monster.Speed, Monster.Strength, Monster.Intelligence))
        {
            FlowMessage = NSLOCTEXT("RunLevelDesign", "MonsterConfiguration", "저장된 몬스터 능력치와 원본 스킬을 적용하지 못했습니다.");
            return false;
        }
        Unit->RuntimeCharacterName = Monster.DisplayName;
        Unit->NaturalArmor = Monster.Armor;
    }
    if (GetDefault<UProjectAAutoBattleSettings>()->bEnableAutoBattle) Unit->SetCurrentMP(0);
    // Align the actual capsule after Blueprint construction, including short monsters.
    // 블루프린트 생성 후 작은 몬스터도 실제 캡슐 높이에 맞춰 지면에 놓습니다.
    Unit->SetActorLocation(Ground + FVector(0.f, 0.f, Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), false, nullptr, ETeleportType::TeleportPhysics);
    Unit->SetTeam(ETeam::Enemy);
    if (Tile) Unit->SetCurrentTile(Tile);
    return true;
}

void AEncounterManager::HandleCombatResult(ECombatResult Result)
{
    if (bShuttingDown || PendingResult != ECombatResult::None || !RunState || RunState->GetPhase() != ERunPhase::Combat || Result == ECombatResult::None)
    {
        return;
    }
    PendingResult = Result;
    SetPlayerCombatInput(false);
    // Defer destruction until damage, death and ability callbacks have unwound.
    // 피해, 사망, 어빌리티 콜백이 반환된 다음에 액터를 정리합니다.
    FinishTimer = GetWorldTimerManager().SetTimerForNextTick(this, &AEncounterManager::FinishEncounter);
}

void AEncounterManager::FinishEncounter()
{
    if (bShuttingDown || !ValidateManagedExecution(FlowMessage))
    {
        SetPlayerCombatInput(false);
        OnFlowChanged.Broadcast();
        return;
    }
    TMap<int32, float> FinalPartyHP;
    TMap<int32, float> FinalPartyMP;
    TMap<int32, int32> FinalPartyAmmo;
    TMap<int32, TArray<FRunConsumableStack>> FinalConsumables;
    const ACombatRoundCoordinator* Round = CombatManager ? CombatManager->GetRoundCoordinator() : nullptr;
    for (const TPair<int32, TObjectPtr<AUnitBase>>& Entry : PartyActors)
    {
        if (IsValid(Entry.Value) && Entry.Value->GetAttributeSet())
        {
            float HP = Entry.Value->GetAttributeSet()->GetHP();
            if (!Entry.Value->IsUnitAlive())
            {
                HP = 0.f;
            }
            FinalPartyHP.Add(Entry.Key, HP);
            if (Entry.Value->GetMaxMP() > 0) FinalPartyMP.Add(Entry.Key, static_cast<float>(Entry.Value->GetCurrentMP()));
            FinalConsumables.Add(Entry.Key, Entry.Value->Consumables);
            if (IsValid(Round) && RunState->GetTargetRunState().IsTownRun())
            {
                const FCombatRoundUnitView* Unit = Round->GetView().Units.FindByPredicate([&Entry](const FCombatRoundUnitView& Candidate) { return Candidate.Unit == Entry.Value; });
                if (Unit) FinalPartyAmmo.Add(Entry.Key, Unit->Ammo);
            }
        }
    }
    // Publish the result only after its durable record succeeds; retry keeps the same pending result.
    // 결과 기록이 저장된 뒤 결과를 표시하며 재시도 동안 같은 대기 결과를 유지합니다.
    const ECombatResult Result = PendingResult;
    const FCombatReport* Report = IsValid(Round) ? &Round->GetCombatReport() : nullptr;
    if (!RunState->CompleteEncounter(Result, FinalPartyHP, FinalConsumables, &FinalPartyMP, Report, FinalPartyAmmo))
    {
        FlowMessage = RunState->GetSaveError();
        OnFlowChanged.Broadcast();
        return;
    }
    PendingResult = ECombatResult::None;
    if (GetNetMode() == NM_Standalone || RunState->GetPhase() == ERunPhase::EncounterChoice)
    {
        CleanupEncounter();
    }
    UE_LOG(LogProjectA, Log, TEXT("[Encounter] Finished Result=%d RemainingUnits=%d"), static_cast<int32>(Result), SpawnedUnits.Num());
    OnFlowChanged.Broadcast();
}

bool AEncounterManager::ContinueRun()
{
    if (!HasAuthority() || bShuttingDown || !RunState || PendingResult != ECombatResult::None || RunState->GetPhase() != ERunPhase::Result)
    {
        return false;
    }
    if (!ValidateManagedExecution(FlowMessage))
    {
        OnFlowChanged.Broadcast();
        return false;
    }
    if (!RunState->CanContinueAfterRewards())
    {
        FlowMessage = NSLOCTEXT("RunGoldReward", "SelectionsPending", "모든 플레이어가 골드 보상을 선택해야 계속할 수 있습니다.");
        OnFlowChanged.Broadcast();
        return false;
    }
    // Clear an earlier save failure before the successful transition notifies its UI observers.
    // 성공한 상태 전이가 UI 구독자에게 통지되기 전에 이전 저장 실패 메시지를 지웁니다.
    FlowMessage = FText::GetEmpty();
    if (!RunState->ContinueRun())
    {
        FlowMessage = RunState->GetSaveError();
        OnFlowChanged.Broadcast();
        return false;
    }
    if (GetNetMode() != NM_Standalone && !RunState->GetTargetRunState().IsChoosingTown())
    {
        CleanupEncounter();
    }
    return true;
}

bool AEncounterManager::VoteTown(const FRunAccountId& Account, FName ExpectedNode, FGameplayTag Destination)
{
    if (!HasAuthority() || bShuttingDown
        || !RunState
        || PendingResult != ECombatResult::None
        || !ValidateManagedExecution(FlowMessage)) return false;
    FlowMessage = FText::GetEmpty();
    if (!RunState->VoteTown(Account, ExpectedNode, Destination))
    {
        FlowMessage = RunState->GetSaveError();
        OnFlowChanged.Broadcast();
        return false;
    }
    if (GetNetMode() != NM_Standalone && RunState->GetPhase() != ERunPhase::Result) CleanupEncounter();
    return true;
}

bool AEncounterManager::SelectRunEncounter(FName EncounterId)
{
    if (!HasAuthority() || bShuttingDown || bPreparing || PendingResult != ECombatResult::None || !RunState) return false;
    bool bSucceeded = false;
    if (ValidateManagedExecution(FlowMessage))
    {
        bSucceeded = RunState->SelectRunEncounter(EncounterId);
        FlowMessage = RunState->GetSaveError();
    }
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::LeaveRunEncounter()
{
    if (!HasAuthority() || bShuttingDown || bPreparing || PendingResult != ECombatResult::None || !RunState) return false;
    bool bSucceeded = false;
    if (ValidateManagedExecution(FlowMessage))
    {
        bSucceeded = RunState->LeaveRunEncounter();
        FlowMessage = RunState->GetSaveError();
    }
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::SkipPveQuest()
{
    if (!HasAuthority() || bShuttingDown || bPreparing || PendingResult != ECombatResult::None || !RunState) return false;
    bool bSucceeded = false;
    if (ValidateManagedExecution(FlowMessage))
    {
        bSucceeded = RunState->SkipPveQuest();
        FlowMessage = RunState->GetSaveError();
    }
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::ReturnToTown()
{
    if (!HasAuthority() || bShuttingDown || bPreparing || PendingResult != ECombatResult::None || !RunState) return false;
    bool bSucceeded = false;
    if (ValidateManagedExecution(FlowMessage))
    {
        bSucceeded = RunState->ReturnToTown();
        FlowMessage = RunState->GetSaveError();
    }
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::RequestPersonalTown(TFunctionRef<bool(URunStateSubsystem&, FText&)> Request, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 마을을 이용할 수 없습니다."));
    if (!HasAuthority() || bShuttingDown || bPreparing || bPreparationAbortPending || PendingResult != ECombatResult::None || !RunState || !RunState->UsesPersonalTown() || !ValidateManagedExecution(OutError)) return false;
    const bool bSucceeded = Request(*RunState, OutError);
    // One participant's rejection is answered to that participant only.
    // 한 참가자의 요청이 거절된 이유는 그 참가자에게만 알립니다.
    FlowMessage = FText::GetEmpty();
    if (bSucceeded) ResolveQuestDecision();
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

void AEncounterManager::ResolveQuestDecision()
{
    if (!RunState->UsesPersonalTown()
        || RunState->IsTownPaused()
        || !RunState->GetMissingTownAccounts().IsEmpty()) return;
    if (RunState->IsTownPartyReady())
    {
        LeaveRunEncounter();
        return;
    }
    if (RunState->GetPhase() == ERunPhase::EncounterChoice) RunState->ApplyQuestDecision();
    const FGameplayTag Decision = RunState->GetQuestVote().Decision;
    const int32 Next = RunState->GetCompletedNodes().Num();
    if (RunState->GetPhase() != ERunPhase::Map || !Decision.IsValid() || !RunState->IsPveQuestAvailable() || !RunState->GetNodes().IsValidIndex(Next)) return;
    const FName NodeId = RunState->GetNodes()[Next].NodeId;
    RequestStartNode(NodeId, Decision, true);
}

bool AEncounterManager::PurchaseShopOffer(const FRunAccountId& BuyerAccountId, FGuid CharacterId, FName OfferId, FText& OutError, int32 ExpectedShopRevision)
{
    TArray<FRunBagItemNotice> Notices;
    return PurchaseShopOffer(BuyerAccountId, {CharacterId, OfferId, ExpectedShopRevision, FGuid()}, Notices, OutError);
}

bool AEncounterManager::PurchaseShopOffer(const FRunAccountId& BuyerAccountId, const FRunShopPurchaseCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError)
{
    OutNotices.Reset();
    OutError = NSLOCTEXT("RunSkillShop", "Unavailable", "현재 상점에서 구매할 수 없습니다.");
    if (!HasAuthority()
        || bShuttingDown
        || bPreparing
        || bPreparationAbortPending
        || PendingResult != ECombatResult::None
        || !RunState
        || (!RunState->UsesPersonalTown() && RunState->GetPhase() != ERunPhase::Shop)
        || !ValidateManagedExecution(OutError)) return false;
    const bool bSucceeded = RunState->PurchaseShopOffer(BuyerAccountId, Command, OutNotices, OutError);
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::ChangeEquipment(const FRunAccountId& AccountId, const FRunEquipmentCommand& Command, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 장비를 변경할 수 없습니다."));
    if (!HasAuthority()
        || bShuttingDown
        || bPreparing
        || bPreparationAbortPending
        || PendingResult != ECombatResult::None
        || !RunState) return false;
    if (!ValidateManagedExecution(OutError)) return false;
    const bool bSucceeded = RunState->ChangeEquipment(AccountId, Command, OutError);
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::ChangeTacticAlly(const FRunAccountId& AccountId, const FRunTacticAllyCommand& Command, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 전술 대상을 변경할 수 없습니다."));
    if (!HasAuthority()
        || bShuttingDown
        || bPreparing
        || bPreparationAbortPending
        || PendingResult != ECombatResult::None
        || !RunState
        || !ValidateManagedExecution(OutError)) return false;
    const bool bSucceeded = RunState->ChangeTacticAlly(AccountId, Command, OutError);
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::ChangeSkillPriority(const FRunAccountId& AccountId, const FRunSkillCommand& Command, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 스킬 순서를 변경할 수 없습니다."));
    if (!HasAuthority()
        || bShuttingDown
        || bPreparing
        || bPreparationAbortPending
        || PendingResult != ECombatResult::None
        || !RunState) return false;
    if (!ValidateManagedExecution(OutError)) return false;
    const bool bSucceeded = RunState->ChangeSkillPriority(AccountId, Command, OutError);
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::UseTownService(const FRunAccountId& AccountId, const FRunTownServiceCommand& Command, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 마을 시설을 이용할 수 없습니다."));
    if (!HasAuthority() || bShuttingDown
        || bPreparing || bPreparationAbortPending
        || PendingResult != ECombatResult::None || !RunState
        || !ValidateManagedExecution(OutError)) return false;
    if (!RunState->UseTownService(AccountId, Command, OutError)) return false;
    OnFlowChanged.Broadcast();
    return true;
}

bool AEncounterManager::UseTownEncounter(const FRunAccountId& AccountId, const FRunTownEncounterCommand& Command, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 마을 시설을 이용할 수 없습니다."));
    if (!HasAuthority() || bShuttingDown
        || bPreparing || bPreparationAbortPending
        || PendingResult != ECombatResult::None || !RunState
        || !ValidateManagedExecution(OutError)) return false;
    if (!RunState->UseTownEncounter(AccountId, Command, OutError)) return false;
    OnFlowChanged.Broadcast();
    return true;
}

bool AEncounterManager::ChangeBagItem(const FRunAccountId& AccountId, const FRunBagItemCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError)
{
    OutError = FText::FromString(TEXT("지금은 가방의 아이템을 변경할 수 없습니다."));
    if (!HasAuthority()
        || bShuttingDown
        || bPreparing
        || bPreparationAbortPending
        || PendingResult != ECombatResult::None
        || !RunState
        || !ValidateManagedExecution(OutError)) return false;
    const bool bSucceeded = RunState->ChangeBagItem(AccountId, Command, OutNotices, OutError);
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::SellItem(const FRunAccountId& AccountId, const FRunItemSaleCommand& Command, FText& OutError)
{
    OutError = NSLOCTEXT("RunItemSale", "Unavailable", "현재 아이템을 판매할 수 없습니다.");
    if (!HasAuthority() || bShuttingDown || bPreparing || bPreparationAbortPending || PendingResult != ECombatResult::None || !RunState || (!RunState->UsesPersonalTown() && RunState->GetPhase() != ERunPhase::Shop)) return false;
    if (!ValidateManagedExecution(OutError)) return false;
    const bool bSucceeded = RunState->SellItem(AccountId, Command, OutError);
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::SelectGoldReward(const FRunAccountId& AccountId, FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex, FText& OutError)
{
    OutError = NSLOCTEXT("RunGoldReward", "Unavailable", "현재 전투 보상을 선택할 수 없습니다.");
    if (!HasAuthority() || bShuttingDown || bPreparing || bPreparationAbortPending || PendingResult != ECombatResult::None || !RunState || RunState->GetPhase() != ERunPhase::Result) return false;
    if (!ValidateManagedExecution(OutError)) return false;
    const bool bSucceeded = RunState->SelectGoldReward(AccountId, CharacterId, ExpectedNodeId, ChoiceIndex, OutError);
    if (bSucceeded) FlowMessage = FText::GetEmpty();
    OnFlowChanged.Broadcast();
    return bSucceeded;
}

bool AEncounterManager::FailPreparation(const FText& Message)
{
    CancelBackgroundPreparation();
    PreparationFailureMessage = Message;
    bPreparationAbortPending = true;
    CleanupEncounter();
    bPreparing = false;
    TryAbortPreparation();
    UE_LOG(LogProjectA, Error, TEXT("[Encounter] %s"), *Message.ToString());
    return false;
}

bool AEncounterManager::TryAbortPreparation()
{
    bool bAborted = false;
    {
        // Block new encounters and retries while the map transition notifies synchronous observers.
        // 지도 전환이 동기 관찰자에게 통지되는 동안 새 전투와 재시도 진입을 차단합니다.
        TGuardValue<bool> PreparationGuard(bPreparing, true);
        bPreparationAbortPending = false;
        FlowMessage = PreparationFailureMessage;
        bAborted = RunState->AbortEncounter();
        bPreparationAbortPending = !bAborted;
        if (!bAborted)
        {
            const FText Error = RunState->GetSaveError().IsEmpty() ? NSLOCTEXT("EncounterManagerText", "M_A1FB62F9", "전투 준비 취소를 완료하지 못했습니다. 저장 다시 시도를 사용하세요.") : RunState->GetSaveError();
            FlowMessage = FText::Format(FText::FromString(TEXT("{0}\n{1}")), PreparationFailureMessage, Error);
        }
    }
    OnFlowChanged.Broadcast();
    return bAborted;
}

void AEncounterManager::SetPlayerCombatInput(bool bEnabled)
{
    FText Error;
    bEnabled = bEnabled && !bShuttingDown && ValidateManagedExecution(Error);
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        if (APartyPlayerController* Controller = Cast<APartyPlayerController>(It->Get()))
        {
            Controller->SetCombatContext(CombatManager, bEnabled);
        }
    }
}

void AEncounterManager::CleanupEncounter()
{
    SetPlayerCombatInput(false);
    if (CombatManager)
    {
        CombatManager->ResetCombat();
    }
    for (AUnitBase* Unit : SpawnedUnits)
    {
        if (IsValid(Unit))
        {
            Unit->CancelCurrentAction();
            Unit->SetCurrentTile(nullptr);
            AController* Controller = Unit->GetController();
            if (Controller)
            {
                Controller->UnPossess();
                Controller->Destroy();
            }
            Unit->Destroy();
        }
    }
    SpawnedUnits.Reset();
    PartyActors.Reset();
    if (Arena)
    {
        Arena->CleanupArena();
    }
}

void AEncounterManager::ShutdownGameplay()
{
    if (bShuttingDown)
    {
        return;
    }
    bShuttingDown = true;
    CancelBackgroundPreparation();
    GetWorldTimerManager().ClearTimer(FinishTimer);
    if (CombatManager)
    {
        CombatManager->OnCombatResult.RemoveAll(this);
        CombatManager->OnCombatViewChanged.RemoveAll(this);
    }
    CleanupEncounter();
    PendingResult = ECombatResult::None;
    bPreparationAbortPending = false;
    PreparationFailureMessage = FText::GetEmpty();
}

void AEncounterManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ShutdownGameplay();
    if (RunState) RunState->OnCompanionsActed.RemoveAll(this);
    OnFlowChanged.Clear();
    Super::EndPlay(EndPlayReason);
}
