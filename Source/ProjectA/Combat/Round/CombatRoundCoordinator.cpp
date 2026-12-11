#include "Combat/Round/CombatRoundCoordinator.h"
#include "ProjectA.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatConsumableRules.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "Animation/AnimMontage.h"
#include "Combat/CombatManager.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunSkillBalance.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Game/GameModes/CombatDebugGameMode.h"
#include "Controller/PartyPlayerController.h"
#include "EngineUtils.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Game/Encounter/CombatArena.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Net/UnrealNetwork.h"
#include "Unit/UnitBase.h"

namespace
{
    constexpr float RoundStep = 0.01f;
    // SAP repositioning uses one fixed walking speed for every unit, independent of combat speed.
    // SAP 위치 이동은 전투 속도와 무관하게 모든 유닛에 동일한 고정 보행 속도를 사용합니다.
    constexpr float SAPMoveSpeed = 350.f;
    constexpr double MovementTimeout = 6.0;
    constexpr double MaximumMontageRecoverySeconds = 60.0;

    // Show an approach cycle only where the unit plays the original cast montage; remapped skeletons keep shared locomotion.
    // 원래 시전 몽타주를 그대로 쓰는 유닛만 접근 순환을 보여 주며 스켈레톤을 재매핑한 유닛은 공통 보행을 유지합니다.
    void StartApproachAnimation(AUnitBase* Unit, const FCombatRoundSkill& Skill)
    {
        if (IsValid(Unit) && Skill.ApproachAnimation && Skill.CastMontage && Unit->ResolveRoundCastMontage(Skill.CastMontage) == Skill.CastMontage) Unit->SetRoundApproachAnimation(Skill.ApproachAnimation, Skill.ApproachAnimationPlayRate);
    }

    double MontageRecoveryBudget(const UAnimMontage* Montage)
    {
        if (!Montage) return 0.0;
        const double Length = Montage->GetPlayLength();
        const double Rate = Montage->RateScale;
        const double BlendOut = Montage->BlendOut.GetBlendTime();
        const bool bValidLength = FMath::IsFinite(Length) && Length > 0.0;
        const bool bValidRate = FMath::IsFinite(Rate) && Rate > 0.0;
        const bool bValidBlend = FMath::IsFinite(BlendOut) && BlendOut >= 0.0;
        bool bLooping = false;
        TSet<int32> VisitedSections;
        int32 SectionIndex = Montage->GetSectionIndexFromPosition(0.f);
        while (Montage->IsValidSectionIndex(SectionIndex))
        {
            if (VisitedSections.Contains(SectionIndex))
            {
                bLooping = true;
                break;
            }
            VisitedSections.Add(SectionIndex);
            SectionIndex = Montage->GetSectionIndex(Montage->CompositeSections[SectionIndex].NextSectionName);
        }
        // Use a conservative full-asset budget when animation cannot tick; actual instances finish naturally first.
        // 애니메이션을 갱신할 수 없을 때는 전체 에셋 기준의 보수적 시간을 사용하고 실제 인스턴스는 자연 종료를 우선합니다.
        const double Budget = (bValidLength ? Length : 1.0) / (bValidRate ? Rate : 1.0) + (bValidBlend ? BlendOut : 0.0) + 0.25;
        if (!bValidLength || !bValidRate || !bValidBlend || bLooping || !Montage->bEnableAutoBlendOut || Budget > MaximumMontageRecoverySeconds)
        {
            UE_LOG(LogProjectA, Warning, TEXT("[RoundAnimation] Bounded montage recovery Montage=%s Length=%.3f Rate=%.3f Budget=%.3f Loop=%d AutoBlendOut=%d / 몽타주 설정의 무한 대기를 방지하기 위해 최대 60초 안에 정리합니다"), *GetPathNameSafe(Montage), Length, Rate, Budget, bLooping, Montage->bEnableAutoBlendOut);
        }
        return FMath::Clamp(Budget, 0.01, MaximumMontageRecoverySeconds);
    }
}

ACombatRoundCoordinator::ACombatRoundCoordinator()
{
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = true;
    bAlwaysRelevant = true;
    SetNetUpdateFrequency(20.f);
}

void ACombatRoundCoordinator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACombatRoundCoordinator, View);
    DOREPLIFETIME(ACombatRoundCoordinator, Skills);
    DOREPLIFETIME(ACombatRoundCoordinator, bSAPMovementInProgress);
    DOREPLIFETIME(ACombatRoundCoordinator, bAutoBattle);
    DOREPLIFETIME(ACombatRoundCoordinator, bDebugAutoStopRequested);
    DOREPLIFETIME(ACombatRoundCoordinator, AutoBattleStartTime);
    DOREPLIFETIME(ACombatRoundCoordinator, Arena);
}

const FCombatRoundSkill* ACombatRoundCoordinator::FindSkill(FName SkillId) const
{
    return Skills.FindByPredicate([SkillId](const FCombatRoundSkill& Skill) { return Skill.SkillId == SkillId; });
}

bool ACombatRoundCoordinator::ResolveSessionSkill(USkillDefinitionDataAsset* Definition, const URunStateSubsystem* Run, float DefaultCooldown, const FSoftObjectPath& UnarmedSkillPath, FCombatRoundSkill& OutSkill, FText& OutError) const
{
    // One frozen Run profile governs both teams sharing the same skill identity.
    // 같은 스킬 식별자를 공유하는 양 팀에 하나의 고정 Run 수치를 적용합니다.
    if (!(Run ? RunWeaponSkillRules::ResolveSkill(FSoftObjectPath(Definition), Run->GetWeaponSkillRules(), OutSkill, OutError) : Definition->ResolveRoundSkill(OutSkill, OutError))) return false;
    // Battles without a Run, such as DebugCombat, read the current status table directly.
    // DebugCombat처럼 Run이 없는 전투는 현재 상태이상 표를 직접 읽습니다.
    if (!Run && (!RunSkillBalance::ApplyCurrentStatusEffects(Definition->GetPrimaryAssetId(), OutSkill, OutError) || !RunSkillBalance::ApplyCurrentMPCost(Definition->GetPrimaryAssetId(), OutSkill, OutError))) return false;
    if (!RunSkillBalance::ApplyCurrentCooldown(Definition->GetPrimaryAssetId(), DefaultCooldown, OutSkill, OutError)) return false;
    // Classify the configured unarmed asset without relying on its name or position in the loadout.
    // 이름이나 장착 목록 순서 대신 설정된 비무장 스킬 에셋으로 대체 행동을 분류합니다.
    if (FSoftObjectPath(Definition) == UnarmedSkillPath) OutSkill.EffectTags.AddTag(ProjectACombatTags::Skill_AI_Fallback);
    return true;
}

bool ACombatRoundCoordinator::ResolveDebugSessionSkill(USkillDefinitionDataAsset* Definition, FCombatRoundSkill& OutSkill, FText& OutError) const
{
    const float DefaultCooldown = FMath::Clamp(GetDefault<UProjectAAutoBattleSettings>()->DefaultSkillCooldownSeconds, 0.1f, 60.f);
    return ResolveSessionSkill(Definition, nullptr, DefaultCooldown, GetDefault<UPartyDefinitionDataAsset>()->UnarmedStartingSkill.ToSoftObjectPath(), OutSkill, OutError);
}

const FCombatRoundSkill* ACombatRoundCoordinator::FindCommandSkill(const FCombatRoundCommand& Command) const
{
    const int32 Index = FindUnitIndex(Command.UnitId);
    if (Command.SkillId.IsNone() && View.Units.IsValidIndex(Index))
    {
        // An empty command skips the action without granting a synthetic skill or charging action costs.
        // 빈 명령은 가상 스킬을 부여하거나 행동 비용을 차감하지 않고 행동을 건너뜁니다.
        static const FCombatRoundSkill Idle = []()
        {
            FCombatRoundSkill Skill;
            Skill.Kind = ECombatRoundSkillKind::Wait;
            Skill.Approach = ECombatRoundApproach::None;
            Skill.MPCost = 0;
            Skill.SubActionPointCost = 0;
            Skill.Power = 0.f;
            return Skill;
        }();
        return &Idle;
    }
    return FindSkill(Command.SkillId);
}

int32 ACombatRoundCoordinator::FindUnitIndex(int32 UnitId) const
{
    return View.Units.IndexOfByPredicate([UnitId](const FCombatRoundUnitView& Entry) { return Entry.UnitId == UnitId; });
}

bool ACombatRoundCoordinator::InitializeFromCombat(ACombatManager* InManager, FText& OutError)
{
    if (!HasAuthority() || !IsValid(InManager) || InManager->GetWorld() != GetWorld() || View.CombatId.IsValid())
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_AB9B7207", "전투 실행 문맥이 올바르지 않습니다.");
        return false;
    }
    CombatManager = InManager;
    for (TActorIterator<ACombatArena> It(GetWorld()); It; ++It)
    {
        if (It->Grid == InManager->GetCombatGrid() && It->Grid && !It->Grid->TileMap.IsEmpty())
        {
            Arena = *It;
            break;
        }
    }
    if (!Arena || !CombatManager->GetActionAuthority())
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_667E12CF", "전투장 또는 참가자 권위가 없습니다.");
        return false;
    }
    Skills.Reset();
    DebugSkillTimingOverrides.Reset();
    StatusTuning = CombatStatusRules::FTuning::FromSettings();
    const UProjectAAutoBattleSettings* AutoSettings = GetDefault<UProjectAAutoBattleSettings>();
    bAutoBattle = AutoSettings->bEnableAutoBattle && !ACombatDebugGameMode::IsDebugWorld(GetWorld());
    bDebugAutoStopRequested = false;
    StatusPulseSeconds = FMath::Clamp(AutoSettings->StatusPulseSeconds, 0.5f, 60.f);
    StunSeconds = FMath::Clamp(AutoSettings->StunSeconds, 0.f, 10.f);
    IntroSeconds = FMath::Clamp(AutoSettings->IntroSeconds, 0.f, 10.f);
    const float DefaultCooldown = FMath::Clamp(AutoSettings->DefaultSkillCooldownSeconds, 0.1f, 60.f);
    View.CombatId = InManager->GetCombatInstanceId();
    URunStateSubsystem* Run = !ACombatDebugGameMode::IsDebugWorld(GetWorld()) && GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const UPartyDefinitionDataAsset* AIPartyDefinition = Run && Run->PartyDefinition ? Run->PartyDefinition.Get() : GetDefault<UPartyDefinitionDataAsset>();
    const FSoftObjectPath UnarmedSkillPath = AIPartyDefinition->UnarmedStartingSkill.ToSoftObjectPath();
    const bool bRestoring = Run && Run->GetPhase() == ERunPhase::Combat && Run->HasCombatCheckpoint();
    CollectParticipants(InManager);
    for (AUnitBase* Unit : InManager->GetRegisteredUnits())
    {
        if (!IsValid(Unit) || !Unit->GetAttributeSet() || (!Unit->IsUnitAlive() && !bRestoring) || (Unit->IsUnitAlive() && !Unit->GetCurrentTile()))
        {
            OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_1E843B9D", "유닛의 시작 위치 또는 생존 상태가 올바르지 않습니다.");
            return false;
        }
        if (Unit->IsUnitAlive() && (Arena->Grid->GetTileAtCoord(Unit->GetCurrentTile()->GridCoord) != Unit->GetCurrentTile() || Unit->GetCurrentTile()->GetOccupyingUnit() != Unit || !CombatRoundRules::IsOwnTerritory(Unit->GetTeam() == ETeam::Enemy, Unit->GetCurrentTile()->GridCoord)))
        {
            OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_FEFE8265", "유닛의 시작 칸과 전투 Grid·진영·점유가 일치하지 않습니다.");
            return false;
        }
        CombatStatusRules::SyncOwnedTags(Unit, {});
        Unit->GetCharacterMovement()->StopMovementImmediately();
        Unit->GetCharacterMovement()->DisableMovement();
        Unit->GetCharacterMovement()->SetComponentTickEnabled(false);
        Unit->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        Unit->GetCapsuleComponent()->SetCollisionEnabled(Unit->IsUnitAlive() ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
        FCombatRoundUnitView Entry;
        Entry.UnitId = View.Units.Num() + 1;
        Entry.Unit = Unit;
        Entry.bEnemy = Unit->GetTeam() == ETeam::Enemy;
        Entry.HomeCoord = Unit->GetCurrentTile() ? Unit->GetCurrentTile()->GridCoord : FIntPoint::ZeroValue;
        Entry.Speed = Unit->GetCombatSpeed();
        Entry.HP = Unit->GetAttributeSet()->GetHP();
        if (Unit->CharacterEquipment)
        {
            const FGameplayTag OffHand = URunEquipmentCatalog::GetWeaponSlot(1);
            const FRunEquipmentVisual* Item = Unit->CharacterEquipment->GetEquipment().FindByPredicate([OffHand](const FRunEquipmentVisual& Visual) { return Visual.SlotTag == OffHand; });
            if (Item) Entry.Ammo = FMath::Clamp(Item->AmmoCapacity, 0, CombatRoundRules::MaximumAmmo);
        }
        if (!AppendUnitSkills(Unit, Run, UnarmedSkillPath, DefaultCooldown, Entry, OutError)) return false;
        Unit->UnitIndex = Entry.UnitId;
        for (int32 Index = 0; Index < Participants.Num(); ++Index)
        {
            if (CombatManager->GetActionAuthority()->CanControllerControl(Cast<APartyPlayerController>(Participants[Index]), Unit))
            {
                Entry.OwnerSlot = Index + 1;
                break;
            }
        }
        if (Unit->IsUnitAlive() && !Entry.bEnemy && !InManager->IsPartyAIControlled(Unit) && Entry.OwnerSlot == 0)
        {
            OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_9AC72AFB", "인간 캐릭터의 원래 소유 연결을 확인하지 못했습니다.");
            return false;
        }
        if (!AppendConsumableSkills(Unit, DefaultCooldown, Entry, OutError)) return false;
        View.Units.Add(Entry);
    }
    if (View.Units.Num() < 2 || View.Units.Num() > CombatRoundRules::MaxCombatUnits)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_0A9B534B", "전투 유닛은 양 진영 합계 2~8명이어야 합니다.");
        return false;
    }
    const bool bHasPlayer = View.Units.ContainsByPredicate([](const FCombatRoundUnitView& Entry) { return !Entry.bEnemy; });
    const bool bHasEnemy = View.Units.ContainsByPredicate([](const FCombatRoundUnitView& Entry) { return Entry.bEnemy; });
    if (!bHasPlayer || !bHasEnemy)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_F0384537", "양 진영에 생존 유닛이 있어야 전투를 시작할 수 있습니다.");
        return false;
    }
    for (const FCombatRoundSkill& Skill : Skills)
    {
        if (!CombatRoundRules::IsValidSkill(Skill))
        {
            OutError = FText::FromString(FString::Printf(TEXT("스킬 실행 수치가 올바르지 않습니다: %s"), *Skill.SkillId.ToString()));
            return false;
        }
    }
    if (!CombatSkillPresentation::Prepare(GetWorld(), Skills, PreparedSkillVisualAssets, OutError)) return false;
    Actions.SetNum(View.Units.Num());
    for (int32 Index = 0; Index < Participants.Num(); ++Index)
    {
        if (APartyPlayerController* Controller = Cast<APartyPlayerController>(Participants[Index])) Controller->SetRoundSession(this, Index + 1);
    }
    if (bRestoring) return RestorePlanningCheckpoint(Run->GetCombatCheckpoint(), OutError);
    BeginPlanning();
    return true;
}

void ACombatRoundCoordinator::CollectParticipants(ACombatManager* InManager)
{
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        APartyPlayerController* Controller = Cast<APartyPlayerController>(It->Get());
        if (!Controller) continue;
        Controller->SetCombatContext(InManager, false);
        bool bOwnsCharacter = false;
        for (AUnitBase* Unit : InManager->GetRegisteredUnits())
        {
            if (CombatManager->GetActionAuthority()->CanControllerControl(Controller, Unit)) bOwnsCharacter = true;
        }
        if (bOwnsCharacter) Participants.Add(Controller);
    }
}

bool ACombatRoundCoordinator::AppendUnitSkills(AUnitBase* Unit, URunStateSubsystem* Run, const FSoftObjectPath& UnarmedSkillPath, float DefaultCooldown, FCombatRoundUnitView& Entry, FText& OutError)
{
    for (USkillDefinitionDataAsset* Definition : Unit->GetEquippedSkillDataAssets())
    {
        if (!IsValid(Definition)) continue;
        FCombatRoundSkill Skill;
        if (!ResolveSessionSkill(Definition, Run, DefaultCooldown, UnarmedSkillPath, Skill, OutError)) return false;
        if (!FindSkill(Skill.SkillId)) Skills.Add(Skill);
        Entry.SkillIds.AddUnique(Skill.SkillId);
    }
    return true;
}

bool ACombatRoundCoordinator::AppendConsumableSkills(AUnitBase* Unit, float DefaultCooldown, FCombatRoundUnitView& Entry, FText& OutError)
{
    if (!RunRecoveryRules::ValidateStacks(Unit->Consumables, OutError) || (Entry.bEnemy && !Unit->Consumables.IsEmpty())) return false;
    for (const FRunConsumableStack& Stack : Unit->Consumables)
    {
        FCombatRoundSkill Skill;
        if (!RunRecoveryRules::ResolveStack(Stack, Skill, OutError) || Entry.SkillIds.Contains(Skill.SkillId)) return false;
        Skill.CooldownSeconds = DefaultCooldown;
        if (!FindSkill(Skill.SkillId)) Skills.Add(Skill);
        Entry.SkillIds.AddUnique(Skill.SkillId);
    }
    return true;
}

bool ACombatRoundCoordinator::IsRoundSessionActive() const
{
    return View.Phase == ECombatRoundPhase::Planning || View.Phase == ECombatRoundPhase::Resolving;
}

void ACombatRoundCoordinator::SuspendRound()
{
    if (!HasAuthority()) return;
    ClearActiveEffects();
    ClearProjectiles();
    FinishPlanningMove(false);
    bSAPMovementInProgress = false;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (IsValid(Entry.Unit))
        {
            Entry.Unit->SetRoundCastMontage(nullptr);
            UCombatEffectLibrary::ClearRoundShield(Entry.Unit);
            Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
            Entry.Unit->ForceNetUpdate();
        }
    }
    View.Phase = ECombatRoundPhase::Suspended;
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_F7934DA5", "전투가 중단되었습니다. 재개 시 마지막으로 저장한 준비 상태에서 복구합니다.");
    PublishState();
}

void ACombatRoundCoordinator::StopRound()
{
    if (!HasAuthority()) return;
    View.Phase = ECombatRoundPhase::Finished;
    CleanupUnits();
    PublishState();
}

int32 ACombatRoundCoordinator::GetParticipantSlot(const APlayerController* Controller) const
{
    if (!Controller) return 0;
    for (int32 Index = 0; Index < Participants.Num(); ++Index)
    {
        if (Participants[Index] == Controller) return Index + 1;
    }
    return 0;
}

void ACombatRoundCoordinator::CleanupUnits()
{
    TGuardValue<bool> CleanupGuard(bCleaningUp, true);
    ClearActiveEffects();
    FinishPlanningMove(false);
    bSAPMovementInProgress = false;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        UCombatEffectLibrary::ClearRoundShield(Entry.Unit);
        CombatStatusRules::SyncOwnedTags(Entry.Unit, {});
        if (IsValid(Entry.Unit))
        {
            Entry.Unit->SetRoundCastMontage(nullptr);
            Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
            Entry.Unit->ForceNetUpdate();
        }
    }
    ClearProjectiles();
    View.Units.Reset();
    Actions.Reset();
    PreparedSkillVisualAssets.Reset();
}

void ACombatRoundCoordinator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (HasAuthority()) CleanupUnits();
    Super::EndPlay(EndPlayReason);
}

void ACombatRoundCoordinator::PublishState()
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        Entry.HP = 0.f;
        if (IsValid(Entry.Unit) && Entry.Unit->GetAttributeSet()) Entry.HP = Entry.Unit->GetAttributeSet()->GetHP();
        Entry.bSkillImpactSettled = false;
        Entry.bAwaitingSkillImpact = false;
        Entry.SkillCooldowns.Reset();
        if (bAutoBattle && SkillReadyAt.IsValidIndex(Index))
        {
            for (FName SkillId : Entry.SkillIds)
            {
                const double* ReadyAt = SkillReadyAt[Index].Find(SkillId);
                Entry.SkillCooldowns.Add(ReadyAt ? static_cast<float>(FMath::Max(0.0, *ReadyAt - SimulationTime)) : 0.f);
            }
        }
        if (Actions.IsValidIndex(Index))
        {
            const FActionRuntime& Action = Actions[Index];
            const FCombatRoundSkill* Skill = FindCommandSkill(Entry.Command);
            const bool bReturnOnImpact = Skill && (Skill->Kind == ECombatRoundSkillKind::Projectile || Skill->Kind == ECombatRoundSkillKind::GroundAttack);
            Entry.bSkillImpactSettled = bReturnOnImpact && (Action.bHasSkillImpact || (Action.bReleased && Action.PendingSkillImpacts == 0));
            Entry.bAwaitingSkillImpact = bReturnOnImpact && Action.PendingSkillImpacts > 0 && !Entry.bSkillImpactSettled;
        }
    }
    View.ElapsedSeconds = static_cast<float>(SimulationTime);
    View.PendingProjectiles = Projectiles.Num();
    View.PendingEffects = ActiveEffects.Num();
    // Push immediately only when gameplay-visible state changed; elapsed time alone follows the regular net frequency.
    // 게임에 보이는 상태가 바뀐 경우에만 즉시 전송하며 경과 시간만 바뀌면 일반 네트워크 주기를 따릅니다.
    uint32 Signature = HashCombine(GetTypeHash(View.CombatId), HashCombine(GetTypeHash(View.RoundNumber), GetTypeHash(View.PlanRevision)));
    Signature = HashCombine(Signature, HashCombine(GetTypeHash(static_cast<uint8>(View.Phase)), HashCombine(GetTypeHash(View.PendingProjectiles), GetTypeHash(View.PendingEffects))));
    Signature = HashCombine(Signature, GetTypeHash(View.Message.ToString()));
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        Signature = HashCombine(Signature, HashCombine(GetTypeHash(static_cast<uint8>(Entry.ActionPhase)), HashCombine(GetTypeHash(Entry.HP), GetTypeHash(Entry.bReady))));
        for (const FCombatStatusEntry& Status : Entry.Statuses) Signature = HashCombine(Signature, HashCombine(GetTypeHash(Status.Status), HashCombine(GetTypeHash(Status.Value), GetTypeHash(Status.RemainingRounds))));
    }
    if (Signature != PublishedSignature)
    {
        PublishedSignature = Signature;
        ForceNetUpdate();
    }
    OnRoundStateChanged.Broadcast();
}

int32 ACombatRoundCoordinator::FindNearestEnemy(int32 SourceIndex, FName SkillId) const
{
    return CombatAIPlanning::FindNearestEnemy(View, SourceIndex, [this, SourceIndex, SkillId](const FCombatRoundUnitView& Candidate)
    {
        return SkillId.IsNone() || IsValidUnitTarget(View.Units[SourceIndex].UnitId, SkillId, Candidate.UnitId);
    });
}

void ACombatRoundCoordinator::BeginPlanning()
{
    for (const FCombatRoundUnitView& Entry : View.Units) UCombatEffectLibrary::ClearRoundShield(Entry.Unit);
    ++View.RoundNumber;
    ++View.PlanRevision;
    View.Phase = ECombatRoundPhase::Planning;
    SimulationTime = 0.0;
    Accumulator = 0.0;
    bLockRetryBlocked = false;
    float HighestSpeed = 0.0f;
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        Entry.HP = 0.f;
        if (IsValid(Entry.Unit) && Entry.Unit->GetAttributeSet()) Entry.HP = Entry.Unit->GetAttributeSet()->GetHP();
        if (IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive())
        {
            AdvanceUnitStatusBoundary(Entry);
            HighestSpeed = FMath::Max(HighestSpeed, Entry.Speed);
        }
    }
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        Entry.StartDelay = CombatRoundRules::StartDelay(HighestSpeed, Entry.Speed);
        Entry.Command = CombatRoundRules::MakeIdleCommand(Entry);
        Entry.bHasMovePlan = false;
        Entry.MoveDestinationCoord = Entry.HomeCoord;
        Entry.bReady = false;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_508EC38A", "스킬 미선택 · 턴 넘기기");
        Entry.ActionPhase = ECombatRoundActionPhase::Planned;
        Actions[Index] = FActionRuntime();
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive())
        {
            Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_D690C583", "사망");
            Entry.bReady = true;
            ClearStatuses(Index);
            continue;
        }
        Actions[Index].OriginalLocation = Entry.Unit->GetActorLocation();
    }
    PrepareStatusesForPlanning();
    if (bAutoBattle)
    {
        ApplyAutoPlanningBoundary();
        ScheduleAutoBattleIntro();
        FText AutoSaveError;
        if (!PersistPlanningCheckpoint(AutoSaveError)) View.Message = AutoSaveError;
        bHumanReadyPersisted = false;
        ResetSlotRevisions();
        PublishState();
        return;
    }
    // Reset every command before choosing AI actions from the new round state.
    // 새 라운드 상태로 AI 행동을 선택하기 전에 모든 명령을 초기화합니다.
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        if (Entry.OwnerSlot != 0 || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive() || IsPlanLocked(Index)) continue;

        // AI commands are fixed before any human draft can be submitted.
        // 인간 초안이 제출되기 전에 AI 명령을 고정합니다.
        const CombatPlanValidation::FState State = BuildPlanningState();
        Entry.Command = CombatAIPlanning::ChooseCommand(View, State, Index, [this, &State](const FCombatRoundCommand& Command)
        {
            FText Error;
            return ValidateCommand(State, Command, Error);
        });
        Entry.bReady = true;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_F4A32AA7", "AI 계획 고정");
    }
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_3290DD4E", "준비 완료를 누르면 스킬을 선택하지 않은 유닛은 행동을 건너뜁니다. 적 계획은 이미 고정되었습니다.");
    FText SaveError;
    if (!PersistPlanningCheckpoint(SaveError)) View.Message = SaveError;
    bHumanReadyPersisted = false;
    ResetSlotRevisions();
    PublishState();
}

bool ACombatRoundCoordinator::PersistPlanningCheckpoint(FText& OutError) const
{
    // A debug battle must not read or overwrite an existing normal Run checkpoint.
    // 디버그 전투는 기존 일반 Run 체크포인트를 읽거나 덮어쓰지 않습니다.
    if (ACombatDebugGameMode::IsDebugWorld(GetWorld()))
    {
        OutError = FText::GetEmpty();
        return true;
    }
    URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    // Asset previews and isolated development rooms have no persistent Run to confirm.
    // 에셋 미리보기와 독립 개발 방에는 확정할 영속 Run이 없습니다.
    if (!Run || Run->GetPhase() == ERunPhase::None)
    {
        OutError = FText::GetEmpty();
        return true;
    }
    FCombatCheckpointData Checkpoint;
    return CapturePlanningCheckpoint(Checkpoint, OutError) && Run->CommitCombatCheckpoint(Checkpoint, OutError);
}

bool ACombatRoundCoordinator::RetryPlanningCheckpoint(FText& OutError)
{
    if (!HasExecutionAuthority() || !CanRetryPlanningCheckpoint()) return false;
    if (!LockPlans(OutError))
    {
        View.Message = OutError;
        PublishState();
        return false;
    }
    bLockRetryBlocked = false;
    PublishState();
    return true;
}

bool ACombatRoundCoordinator::ValidateRequest(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, FText& OutError) const
{
    if (!HasExecutionAuthority() || !IsValid(Controller) || Controller->GetWorld() != GetWorld() || GetParticipantSlot(Controller) == 0)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_195F30A0", "현재 전투를 조작할 권한이 없습니다.");
        return false;
    }
    if (bAutoBattle)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "AutoBattleNoInput", "자동 전투에서는 행동을 직접 선택할 수 없습니다.");
        return false;
    }
    bool bOwnsCharacter = false;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (CombatManager->GetActionAuthority()->CanControllerControl(Cast<APartyPlayerController>(Controller), Entry.Unit)) bOwnsCharacter = true;
    }
    if (!bOwnsCharacter)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_B4BAA1A3", "이 전투에 조작 가능한 원래 캐릭터가 없습니다.");
        return false;
    }
    if (View.Phase != ECombatRoundPhase::Planning || CombatId != View.CombatId || RoundNumber != View.RoundNumber || !IsRevisionCurrentForSlot(GetParticipantSlot(Controller), Revision))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_02A3D583", "계획이 변경되었거나 이미 잠겼습니다. 최신 상태에서 다시 선택하세요.");
        return false;
    }
    if (bSAPMovementInProgress)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_F084CF45", "이동이 끝난 뒤 계획과 준비를 변경하세요.");
        return false;
    }
    return true;
}

bool ACombatRoundCoordinator::HasExecutionAuthority() const
{
    const UCombatActionAuthority* Authority = nullptr;
    if (IsValid(CombatManager)) Authority = CombatManager->GetActionAuthority();
    return HasAuthority() && View.CombatId.IsValid() && Authority && Authority->GetCombatInstanceId() == View.CombatId && Authority->HasManagedExecutionAuthority(false);
}

bool ACombatRoundCoordinator::CanPlanCommand(const FCombatRoundCommand& Command, FText& OutError) const
{
    OutError = FText::GetEmpty();
    if (View.Phase != ECombatRoundPhase::Planning || bSAPMovementInProgress)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_A5EFB2B8", "계획 단계에서만 행동을 선택할 수 있습니다.");
        return false;
    }
    if (IsPlanLocked(FindUnitIndex(Command.UnitId)))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "StatusPlanLocked", "빙결 또는 혼란 상태라 이번 라운드 계획을 바꿀 수 없습니다.");
        return false;
    }
    if (!ValidateCommand(Command, OutError)) return false;
    const int32 Index = FindUnitIndex(Command.UnitId);
    TArray<FIntPoint> Path;
    if (View.Units[Index].bHasMovePlan && !BuildPlanningMovePath(Command.UnitId, View.Units[Index].MoveDestinationCoord, Path, OutError)) return false;
    return ValidateDestinations(OutError, Index, &Command);
}

bool ACombatRoundCoordinator::CanMoveUnit(int32 UnitId, FIntPoint Destination, FText& OutError) const
{
    OutError = FText::GetEmpty();
    const int32 Index = FindUnitIndex(UnitId);
    if (View.Phase != ECombatRoundPhase::Planning || !View.Units.IsValidIndex(Index))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_BACC52D2", "계획 단계에서만 SAP 이동을 예약할 수 있습니다.");
        return false;
    }
    const FCombatRoundUnitView& Entry = View.Units[Index];
    const FCombatRoundSkill* Skill = FindCommandSkill(Entry.Command);
    if (Entry.bEnemy || Entry.OwnerSlot == 0 || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive())
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_215E6DE6", "살아 있는 인간 조작 캐릭터만 이동을 예약할 수 있습니다.");
        return false;
    }
    if (IsPlanLocked(Index))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "StatusPlanLocked", "빙결 또는 혼란 상태라 이번 라운드 계획을 바꿀 수 없습니다.");
        return false;
    }
    if (!Entry.Unit->HasEnoughSubActionPoint(1 + (Skill ? Skill->SubActionPointCost : 0)))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_D7ED9C47", "이동 SAP 1과 선택한 스킬의 SAP 합계가 부족합니다.");
        return false;
    }
    TArray<FIntPoint> Path;
    return ValidateDestinations(OutError, Index, nullptr, &Destination) && BuildPlanningMovePath(UnitId, Destination, Path, OutError);
}

bool ACombatRoundCoordinator::IsDestinationReservedByOther(int32 UnitIndex, FIntPoint Coord) const
{
    return View.Units.IsValidIndex(UnitIndex) && CombatPlanValidation::IsReservedByOther(BuildPlanningState(), View.Units[UnitIndex].UnitId, Coord);
}

bool ACombatRoundCoordinator::BuildPlanningMovePath(int32 UnitId, FIntPoint Destination, TArray<FIntPoint>& OutPath, FText& OutError) const
{
    OutPath.Reset();
    const int32 Index = FindUnitIndex(UnitId);
    if (!View.Units.IsValidIndex(Index) || !IsValid(Arena) || !IsValid(Arena->Grid))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_B7335203", "SAP 이동의 유닛 또는 전투장을 확인할 수 없습니다.");
        return false;
    }
    const FCombatRoundUnitView& Entry = View.Units[Index];
    AUnitBase* Unit = Entry.Unit;
    ACombatGridTile* Origin = Arena->Grid->GetTileAtCoord(Entry.HomeCoord);
    if (!IsValid(Unit) || !Unit->IsUnitAlive() || !IsValid(Origin) || Unit->GetCurrentTile() != Origin || Origin->GetOccupyingUnit() != Unit)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_A1430822", "살아 있는 캐릭터의 현재 칸을 확인할 수 없습니다.");
        return false;
    }
    const CombatPlanValidation::FState State = BuildPlanningState();
    if (!CombatPlanValidation::ValidateMoveDestination(State, State.Units[Index], Destination, OutError)) return false;
    const ETileTerritory Territory = Entry.bEnemy ? ETileTerritory::Enemy : ETileTerritory::Player;
    ACombatGridTile* Target = Arena->Grid->GetTileAtCoord(Destination);
    if (!IsValid(Target) || Target == Origin || Target->GetOccupyingUnit() || !CombatRoundRules::IsOwnTerritory(Entry.bEnemy, Destination) || Target->GetTerritory() != Territory)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_4DD8BFDA", "이동할 아군 진영의 예약되지 않은 빈칸을 선택하세요.");
        return false;
    }

    // Breadth-first search keeps occupied homes and other reservations out of every movement path.
    // 너비 우선 탐색으로 점유 중인 원점과 다른 예약 칸을 모든 이동 경로에서 제외합니다.
    TArray<FIntPoint> Queue = {Entry.HomeCoord};
    TMap<FIntPoint, FIntPoint> Previous;
    TMap<FIntPoint, int32> Distances;
    Distances.Add(Entry.HomeCoord, 0);
    for (int32 Head = 0; Head < Queue.Num(); ++Head)
    {
        const FIntPoint Current = Queue[Head];
        const int32 Distance = Distances.FindChecked(Current);
        if (Distance >= Unit->GetMoveRange()) continue;
        for (int32 DX = -1; DX <= 1; ++DX)
        {
            for (int32 DY = -1; DY <= 1; ++DY)
            {
                if (DX == 0 && DY == 0) continue;
                const FIntPoint Next = Current + FIntPoint(DX, DY);
                if (Distances.Contains(Next) || !CombatRoundRules::IsOwnTerritory(Entry.bEnemy, Next) || CombatPlanValidation::IsReservedByOther(State, UnitId, Next)) continue;
                ACombatGridTile* Tile = Arena->Grid->GetTileAtCoord(Next);
                if (!IsValid(Tile) || Tile->GetTerritory() != Territory || Tile->GetOccupyingUnit()) continue;
                Distances.Add(Next, Distance + 1);
                Previous.Add(Next, Current);
                if (Next == Destination)
                {
                    for (FIntPoint Step = Destination; Step != Entry.HomeCoord; Step = Previous.FindChecked(Step)) OutPath.Insert(Step, 0);
                    return true;
                }
                Queue.Add(Next);
            }
        }
    }
    OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_6600F439", "이동 범위 안에서 빈 아군 칸을 따라 도달할 수 없습니다.");
    return false;
}

bool ACombatRoundCoordinator::SubmitMove(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, int32 UnitId, FIntPoint Destination, FText& OutError)
{
    if (!ValidateRequest(Controller, CombatId, RoundNumber, Revision, OutError)) return false;
    const int32 Index = FindUnitIndex(UnitId);
    if (!View.Units.IsValidIndex(Index) || !CombatManager->GetActionAuthority()->CanControllerControl(Cast<APartyPlayerController>(Controller), View.Units[Index].Unit))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_9673FE9F", "원래 자신의 캐릭터만 이동을 예약할 수 있습니다.");
        return false;
    }
    if (!CanMoveUnit(UnitId, Destination, OutError)) return false;
    const FCombatRoundView PreviousView = View;
    const bool bWasReady = HasOwnerReady(GetParticipantSlot(Controller));
    View.Units[Index].bHasMovePlan = true;
    View.Units[Index].MoveDestinationCoord = Destination;
    View.Units[Index].Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_E6405B83", "SAP 이동 예약됨");
    ClearOwnerReady(GetParticipantSlot(Controller));
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_AFC958E8", "이동을 예약했습니다. 준비 완료 후 SAP 이동부터 실행합니다.");
    ++View.PlanRevision;
    return CommitPlanEdit(Controller, PreviousView, bWasReady, OutError);
}

bool ACombatRoundCoordinator::HasOwnerReady(int32 OwnerSlot) const
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        const FCombatRoundUnitView& Entry = View.Units[Index];
        if (Entry.OwnerSlot == OwnerSlot && Entry.bReady && IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive() && !IsPlanLocked(Index)) return true;
    }
    return false;
}

bool ACombatRoundCoordinator::CommitPlanEdit(APlayerController* Controller, const FCombatRoundView& PreviousView, bool bClearedSavedReady, FText& OutError)
{
    // Plan edits stay in memory until the ready boundary; only withdrawing a saved readiness is written so recovery never replays it.
    // 계획 편집은 준비 경계까지 메모리에만 두며 저장된 준비를 철회할 때만 기록하여 복구가 철회된 준비를 재실행하지 않게 합니다.
    OutError = FText::GetEmpty();
    if (bClearedSavedReady && bHumanReadyPersisted && !PersistPlanningCheckpoint(OutError))
    {
        View = PreviousView;
        return false;
    }
    MarkSlotRevision(GetParticipantSlot(Controller));
    bLockRetryBlocked = false;
    PublishState();
    return true;
}

bool ACombatRoundCoordinator::IsRevisionCurrentForSlot(int32 Slot, int32 Revision) const
{
    const int32 Floor = SlotRevisionFloors.IsValidIndex(Slot) ? SlotRevisionFloors[Slot] : View.PlanRevision;
    return Revision >= Floor && Revision <= View.PlanRevision;
}

void ACombatRoundCoordinator::MarkSlotRevision(int32 Slot)
{
    if (Slot <= 0) return;
    if (SlotRevisionFloors.Num() <= Slot) SlotRevisionFloors.SetNumZeroed(Slot + 1);
    SlotRevisionFloors[Slot] = View.PlanRevision;
}

void ACombatRoundCoordinator::ResetSlotRevisions()
{
    SlotRevisionFloors.Init(View.PlanRevision, Participants.Num() + 1);
}

bool ACombatRoundCoordinator::CancelMove(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, int32 UnitId, FText& OutError)
{
    if (!ValidateRequest(Controller, CombatId, RoundNumber, Revision, OutError)) return false;
    const int32 Index = FindUnitIndex(UnitId);
    if (!View.Units.IsValidIndex(Index) || !IsValid(View.Units[Index].Unit) || !View.Units[Index].Unit->IsUnitAlive() || !CombatManager->GetActionAuthority()->CanControllerControl(Cast<APartyPlayerController>(Controller), View.Units[Index].Unit) || !View.Units[Index].bHasMovePlan)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_76797F79", "자신의 살아 있는 캐릭터에게 예약된 이동이 없습니다.");
        return false;
    }
    const FCombatRoundView PreviousView = View;
    const bool bWasReady = HasOwnerReady(GetParticipantSlot(Controller));
    View.Units[Index].bHasMovePlan = false;
    View.Units[Index].MoveDestinationCoord = View.Units[Index].HomeCoord;
    View.Units[Index].Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_F6EBE1A0", "SAP 이동 예약 취소");
    ClearOwnerReady(GetParticipantSlot(Controller));
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_55DBDE59", "이동 예약을 취소했습니다. 행동 계획과 준비를 다시 확인하세요.");
    ++View.PlanRevision;
    return CommitPlanEdit(Controller, PreviousView, bWasReady, OutError);
}

void ACombatRoundCoordinator::BeginNextMove()
{
    while (NextMoveIndex < View.Units.Num())
    {
        const int32 Index = NextMoveIndex++;
        FCombatRoundUnitView& Entry = View.Units[Index];
        if (!Entry.bHasMovePlan) continue;
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive() || Actions[Index].MovePath.IsEmpty())
        {
            bSAPMovementFailed = true;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_D1852D3B", "SAP 이동 취소");
            continue;
        }
        PlanningMoveIndex = Index;
        PlanningMovePath = Actions[Index].MovePath;
        PlanningMoveStep = 0;
        PlanningMoveElapsed = 0.0;
        PlanningMoveOrigin = Entry.Unit->GetActorLocation();
        PlanningMoveRotation = Entry.Unit->GetActorRotation();
        Actions[Index].OriginalLocation = PlanningMoveOrigin;
        Entry.Unit->SetRoundCastMontage(nullptr);
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_6B6BD7FB", "SAP 이동 중");
        return;
    }
    bSAPMovementInProgress = false;
    BeginActionResolution();
}

void ACombatRoundCoordinator::AdvanceSAPMovement(float DeltaSeconds)
{
    if (!bSAPMovementInProgress) return;
    if (PlanningMoveIndex == INDEX_NONE) BeginNextMove();
    if (!bSAPMovementInProgress) return;
    PlanningMoveElapsed += DeltaSeconds;
    bool bCanAdvance = View.Units.IsValidIndex(PlanningMoveIndex) && PlanningMovePath.IsValidIndex(PlanningMoveStep) && IsValid(Arena) && IsValid(Arena->Grid) && PlanningMoveElapsed <= MovementTimeout;
    AUnitBase* Unit = bCanAdvance ? View.Units[PlanningMoveIndex].Unit.Get() : nullptr;
    ACombatGridTile* Origin = bCanAdvance ? Arena->Grid->GetTileAtCoord(View.Units[PlanningMoveIndex].HomeCoord) : nullptr;
    ACombatGridTile* Next = bCanAdvance ? Arena->Grid->GetTileAtCoord(PlanningMovePath[PlanningMoveStep]) : nullptr;
    ACombatGridTile* Destination = bCanAdvance ? Arena->Grid->GetTileAtCoord(PlanningMovePath.Last()) : nullptr;
    bCanAdvance = bCanAdvance && IsValid(Unit) && Unit->IsUnitAlive() && IsValid(Origin) && Unit->GetCurrentTile() == Origin && Origin->GetOccupyingUnit() == Unit && IsValid(Next) && !Next->GetOccupyingUnit() && IsValid(Destination) && !Destination->GetOccupyingUnit();
    if (!bCanAdvance)
    {
        FinishPlanningMove(false);
    }
    else if (MoveUnitToward(PlanningMoveIndex, Next->GetActorLocation(), SAPMoveSpeed, DeltaSeconds))
    {
        ++PlanningMoveStep;
        // Bleeding triggers once per completed tactical tile; a death stops the rest of this path.
        // 출혈은 완료한 전술 칸마다 한 번 발동하며 사망하면 남은 경로를 중단합니다.
        const int32 Bleeding = CombatStatusRules::GetValue(View.Units[PlanningMoveIndex].Statuses, ProjectACombatTags::Status_Bleeding);
        if (Bleeding > 0) ApplyStatusDamage(PlanningMoveIndex, nullptr, ProjectACombatTags::Status_Bleeding, static_cast<float>(Bleeding));
        if (PlanningMoveStep == PlanningMovePath.Num()) FinishPlanningMove(true);
    }
    if (PlanningMoveIndex == INDEX_NONE) BeginNextMove();
    PublishState();
}

void ACombatRoundCoordinator::FinishPlanningMove(bool bSucceeded)
{
    if (PlanningMoveIndex == INDEX_NONE) return;
    if (View.Units.IsValidIndex(PlanningMoveIndex))
    {
        FCombatRoundUnitView& Entry = View.Units[PlanningMoveIndex];
        AUnitBase* Unit = Entry.Unit;
        ACombatGridTile* Destination = IsValid(Arena) && IsValid(Arena->Grid) && !PlanningMovePath.IsEmpty() ? Arena->Grid->GetTileAtCoord(PlanningMovePath.Last()) : nullptr;
        bSucceeded = bSucceeded && IsValid(Unit) && Unit->IsUnitAlive() && IsValid(Destination) && !Destination->GetOccupyingUnit();
        if (IsValid(Unit) && Unit->IsUnitAlive())
        {
            if (bSucceeded)
            {
                Unit->SetCurrentTile(Destination);
                Entry.HomeCoord = Destination->GridCoord;
            }
            else
            {
                // Failed SAP movement keeps its paid cost and restores the origin before surviving skill actions run.
                // 실패한 SAP 이동은 지불한 비용을 유지하고 생존 스킬 행동 전에 출발점을 복원합니다.
                Unit->SetActorLocation(PlanningMoveOrigin, false);
            }
            Unit->SetRoundMovementVelocity(FVector::ZeroVector);
            Unit->SetActorRotation(PlanningMoveRotation);
            Unit->ForceNetUpdate();
        }
        bSAPMovementFailed |= !bSucceeded;
        Entry.Status = (bSucceeded ? NSLOCTEXT("CombatRoundCoordinatorText", "M_A82C6ABA", "SAP 이동 완료") : NSLOCTEXT("CombatRoundCoordinatorText", "M_D1852D3B", "SAP 이동 취소"));
    }
    PlanningMoveIndex = INDEX_NONE;
    PlanningMovePath.Reset();
    PlanningMoveStep = 0;
    PlanningMoveElapsed = 0.0;
}

bool ACombatRoundCoordinator::IsValidUnitTarget(int32 SourceUnitId, FName SkillId, int32 TargetUnitId) const
{
    return IsValidUnitTarget(BuildPlanningState(), SourceUnitId, SkillId, TargetUnitId);
}

bool ACombatRoundCoordinator::IsValidUnitTarget(const CombatPlanValidation::FState& State, int32 SourceUnitId, FName SkillId, int32 TargetUnitId) const
{
    const int32 SourceIndex = FindUnitIndex(SourceUnitId);
    const int32 TargetIndex = FindUnitIndex(TargetUnitId);
    const FCombatRoundSkill* Skill = FindSkill(SkillId);
    if (!View.Units.IsValidIndex(SourceIndex) || !View.Units.IsValidIndex(TargetIndex) || !Skill) return false;
    if (!CombatRoundRules::UsesUnitTarget(*Skill)) return false;
    const FCombatRoundUnitView& Source = View.Units[SourceIndex];
    const FCombatRoundUnitView& Target = View.Units[TargetIndex];
    if (!IsValid(Source.Unit) || !IsValid(Target.Unit) || !Source.Unit->IsUnitAlive() || !Target.Unit->IsUnitAlive()) return false;
    if (!(Source.HP > 0.f) || !(Target.HP > 0.f) || !Source.SkillIds.Contains(SkillId)) return false;
    if (RunRecoveryRules::IsConsumable(*Skill)) return CombatConsumableRules::CanUse(Source.Unit, Target.Unit, *Skill, Source.OwnerSlot > 0 && !Source.bEnemy);
    if (CombatPlanValidation::IsTargetProtectedByFront(State, Source.bEnemy, *Skill, TargetUnitId)) return false;
    return CombatSkillExecution::IsValidEffectTarget(Source.Unit, Target.Unit, *Skill);
}

CombatPlanValidation::FState ACombatRoundCoordinator::BuildPlanningState() const
{
    CombatPlanValidation::FState State;
    State.Skills = Skills;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        CombatPlanValidation::FUnit& Unit = State.Units.AddDefaulted_GetRef();
        Unit.UnitId = Entry.UnitId;
        Unit.bAlive = IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive();
        Unit.bEnemy = Entry.bEnemy;
        Unit.MP = Unit.bAlive ? Entry.Unit->GetCurrentMP() : 0;
        Unit.SAP = Unit.bAlive ? Entry.Unit->GetCurrentSubActionPoint() : 0;
        Unit.Ammo = Entry.Ammo;
        Unit.HomeCoord = Entry.HomeCoord;
        Unit.SkillIds = Entry.SkillIds;
        Unit.Command = Entry.Command;
        Unit.bHasMovePlan = Entry.bHasMovePlan;
        Unit.MoveDestinationCoord = Entry.MoveDestinationCoord;
    }
    if (IsValid(Arena) && IsValid(Arena->Grid))
    {
        for (const auto& Pair : Arena->Grid->TileMap)
        {
            if (!IsValid(Pair.Value)) continue;
            AUnitBase* Occupant = Pair.Value->GetOccupyingUnit();
            const int32 Index = View.Units.IndexOfByPredicate([Occupant](const FCombatRoundUnitView& Entry) { return Entry.Unit == Occupant; });
            State.Tiles.Add(Pair.Key, !Occupant ? INDEX_NONE : (View.Units.IsValidIndex(Index) ? View.Units[Index].UnitId : MIN_int32));
        }
    }
    return State;
}

bool ACombatRoundCoordinator::ValidateCommand(const FCombatRoundCommand& Command, FText& OutError) const
{
    return ValidateCommand(BuildPlanningState(), Command, OutError);
}

bool ACombatRoundCoordinator::ValidateCommand(const CombatPlanValidation::FState& State, const FCombatRoundCommand& Command, FText& OutError) const
{
    if (!CombatPlanValidation::ValidateCommand(State, Command, OutError)) return false;
    const int32 Index = FindUnitIndex(Command.UnitId);
    const FCombatRoundSkill* Skill = FindCommandSkill(Command);
    if (Skill->Kind != ECombatRoundSkillKind::Wait && (!IsValid(Arena) || !IsValid(Arena->Grid)))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_7390282D", "전투 Grid가 없습니다.");
        return false;
    }
    if (!CombatSkillExecution::CanUseSkill(View.Units[Index].Unit, *Skill))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_A6620634", "스킬 발동 태그 조건을 만족하지 않습니다.");
        return false;
    }
    if (!CombatRoundRules::UsesUnitTarget(*Skill)) return true;
    if (!IsValidUnitTarget(State, Command.UnitId, Command.SkillId, Command.TargetUnitId))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_FC8A76E3", "스킬의 대상 진영 또는 태그 조건이 올바르지 않습니다.");
        return false;
    }
    return true;
}

bool ACombatRoundCoordinator::SubmitPlan(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, const FCombatRoundCommand& Command, FText& OutError)
{
    if (!ValidateRequest(Controller, CombatId, RoundNumber, Revision, OutError)) return false;
    const int32 Index = FindUnitIndex(Command.UnitId);
    if (!View.Units.IsValidIndex(Index) || !CombatManager->GetActionAuthority()->CanControllerControl(Cast<APartyPlayerController>(Controller), View.Units[Index].Unit))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_53F18F01", "원래 자신의 캐릭터만 계획할 수 있습니다.");
        return false;
    }
    if (!CanPlanCommand(Command, OutError)) return false;
    const FCombatRoundView PreviousView = View;
    const bool bWasReady = HasOwnerReady(GetParticipantSlot(Controller));
    View.Units[Index].Command = Command;
    View.Units[Index].Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_76C51C91", "계획 적용됨");
    ClearOwnerReady(GetParticipantSlot(Controller));
    ++View.PlanRevision;
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_6C13C7E3", "계획이 변경되어 자신의 준비만 해제되었습니다.");
    FText Conflict;
    if (!ValidateDestinations(Conflict)) View.Message = Conflict;
    return CommitPlanEdit(Controller, PreviousView, bWasReady, OutError);
}

bool ACombatRoundCoordinator::ValidateDestinations(FText& OutError, int32 CandidateIndex, const FCombatRoundCommand* CandidateCommand, const FIntPoint* CandidateMove) const
{
    CombatPlanValidation::FState State = BuildPlanningState();
    if (State.Units.IsValidIndex(CandidateIndex))
    {
        CombatPlanValidation::FUnit& Candidate = State.Units[CandidateIndex];
        if (CandidateCommand) Candidate.Command = *CandidateCommand;
        if (CandidateMove)
        {
            Candidate.bHasMovePlan = true;
            Candidate.MoveDestinationCoord = *CandidateMove;
        }
    }
    return CombatPlanValidation::ValidateDestinations(State, OutError);
}

bool ACombatRoundCoordinator::SetParticipantReady(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, bool bReady, FText& OutError)
{
    if (!ValidateRequest(Controller, CombatId, RoundNumber, Revision, OutError)) return false;
    const int32 Slot = GetParticipantSlot(Controller);
    if (bReady)
    {
        for (int32 Index = 0; Index < View.Units.Num(); ++Index)
        {
            const FCombatRoundUnitView& Entry = View.Units[Index];
            if (Entry.OwnerSlot == Slot && IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive() && !IsPlanLocked(Index) && !CanPlanCommand(Entry.Command, OutError)) return false;
        }
        if (!ValidateDestinations(OutError)) return false;
    }
    const FCombatRoundView PreviousView = View;
    const bool bWasReady = HasOwnerReady(Slot);
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        // Status-fixed plans stay ready; the owner may still toggle readiness for other characters.
        // 상태로 고정된 계획은 준비 상태를 유지하며 소유자는 다른 캐릭터의 준비만 바꿀 수 있습니다.
        if (Entry.OwnerSlot == Slot && IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive() && !IsPlanLocked(Index)) Entry.bReady = bReady;
    }
    ++View.PlanRevision;
    bool bAllReady = true;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive() && !Entry.bReady) bAllReady = false;
    }
    // The full ready boundary is persisted by LockPlans; partial readiness stays in memory.
    // 전체 준비 경계는 LockPlans가 저장하며 일부 준비는 메모리에만 둡니다.
    if (!bAllReady) return CommitPlanEdit(Controller, PreviousView, bWasReady && !bReady, OutError);
    if (!LockPlans(OutError))
    {
        View = PreviousView;
        return false;
    }
    MarkSlotRevision(Slot);
    bLockRetryBlocked = false;
    PublishState();
    return true;
}

void ACombatRoundCoordinator::ClearOwnerReady(int32 OwnerSlot)
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        if (Entry.OwnerSlot == OwnerSlot && IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive() && !IsPlanLocked(Index)) Entry.bReady = false;
    }
}

bool ACombatRoundCoordinator::LockPlans(FText& OutError)
{
    if (!ValidateDestinations(OutError)) return false;
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        const FCombatRoundUnitView& Entry = View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        if (!ValidateCommand(Entry.Command, OutError) || (Entry.bHasMovePlan && !BuildPlanningMovePath(Entry.UnitId, Entry.MoveDestinationCoord, Actions[Index].MovePath, OutError)))
        {
            return false;
        }
    }

    // Persist the complete ready boundary before charging costs or executing any movement or attack.
    // 비용 차감이나 이동·공격 실행 전에 준비 완료 경계 전체를 저장합니다.
    if (!PersistPlanningCheckpoint(OutError)) return false;
    bHumanReadyPersisted = true;

    // Commit the complete MP and SAP budget only after every reservation passes validation.
    // 모든 예약 검증이 끝난 뒤에만 MP와 SAP 전체 비용을 확정합니다.
    bool bHasMoves = false;
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        const FCombatRoundSkill& Skill = *FindCommandSkill(Entry.Command);
        if (Skill.MPCost > 0) Entry.Unit->ConsumeMP(Skill.MPCost);
        const int32 SAPCost = Skill.SubActionPointCost + (Entry.bHasMovePlan ? 1 : 0);
        if (SAPCost > 0) Entry.Unit->ConsumeSubActionPoint(SAPCost);
        bHasMoves |= Entry.bHasMovePlan;
        Entry.ActionPhase = ECombatRoundActionPhase::Waiting;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_151C2CF9", "행동 실행 대기");
    }
    View.Phase = ECombatRoundPhase::Resolving;
    Accumulator = 0.0;
    SimulationTime = 0.0;
    MontageClock = 0.0;
    if (bAutoBattle) ResetAutoBattleRuntime();
    bSAPMovementInProgress = bHasMoves;
    bSAPMovementFailed = false;
    NextMoveIndex = 0;
    if (bSAPMovementInProgress)
    {
        View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_12B4103C", "계획 잠금 완료. 모든 예약 SAP 이동을 먼저 실행합니다.");
        BeginNextMove();
    }
    else BeginActionResolution();
    return true;
}

void ACombatRoundCoordinator::BeginActionResolution()
{
    if (!IsValid(Arena) || !IsValid(Arena->Grid))
    {
        SuspendRound();
        return;
    }
    // Every surviving attack captures its post-movement home and starts the original speed clock at zero.
    // 모든 생존 공격은 이동 후 원점을 캡처하고 기존 속도 시계를 0에서 시작합니다.
    for (int32 Index = 0; Index < View.Units.Num(); ++Index) PrepareActionRuntime(Index);
    View.Message = (bSAPMovementFailed ? NSLOCTEXT("CombatRoundCoordinatorText", "M_985E02CC", "일부 SAP 이동이 실패했습니다. SAP는 환불되지 않으며 생존 캐릭터의 행동을 계속 실행합니다.") : NSLOCTEXT("CombatRoundCoordinatorText", "M_3FFBB395", "SAP 이동 처리 완료. 속도차에 따라 행동을 실행합니다."));
    if (bAutoBattle) View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "AutoBattleRunning", "자동 전투 진행 중: 스킬은 쿨타임이 끝나면 자동으로 사용됩니다.");
    Accumulator = 0.0;
    SimulationTime = 0.0;
    MontageClock = 0.0;
    AdvanceSimulation(0.f);
}

void ACombatRoundCoordinator::PrepareActionRuntime(int32 Index)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive())
    {
        Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
        return;
    }
    const FCombatRoundSkill& Skill = *FindCommandSkill(Entry.Command);
    FActionRuntime& Action = Actions[Index];
    Action = FActionRuntime();
    Action.OriginalLocation = Entry.Unit->GetActorLocation();
    Action.OriginalRotation = Entry.Unit->GetActorRotation();
    Action.EffectiveTargetUnitId = Entry.Command.TargetUnitId;
    const int32 TargetIndex = FindUnitIndex(Entry.Command.TargetUnitId);
    Action.AimLocation = Action.OriginalLocation;
    if (View.Units.IsValidIndex(TargetIndex) && IsValid(View.Units[TargetIndex].Unit)) Action.AimLocation = View.Units[TargetIndex].Unit->GetActorLocation();
    if (Skill.Kind == ECombatRoundSkillKind::GroundAttack && !CombatRoundRules::UsesUnitTarget(Skill)) Action.AimLocation = Arena->Grid->GetTileAtCoord(Entry.Command.TargetCoord)->GetActorLocation() + FVector(0.f, 0.f, 100.f);
    Action.Destination = Action.OriginalLocation;
    if (Skill.Approach == ECombatRoundApproach::Tile) Action.Destination = Arena->Grid->GetTileAtCoord(Entry.Command.DestinationCoord)->GetActorLocation() + FVector(0.f, 0.f, 100.f);
    Entry.ActionPhase = ECombatRoundActionPhase::Waiting;
    Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_5CD5934E", "시작 대기");
}

void ACombatRoundCoordinator::ResetAutoBattleRuntime()
{
    SkillReadyAt.Reset();
    SkillReadyAt.SetNum(View.Units.Num());
    ActionBlockedUntil.Reset();
    ActionBlockedUntil.SetNumZeroed(View.Units.Num());
    NextStatusPulse = StatusPulseSeconds;
}

void ACombatRoundCoordinator::ApplyAutoPlanningBoundary()
{
    // The opening boundary only staggers units by speed; real skills are chosen on cooldown during resolution.
    // 시작 경계는 속도에 따른 시차만 만들며 실제 스킬은 해결 중 쿨타임에 맞춰 선택합니다.
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        Entry.Command = CombatRoundRules::MakeIdleCommand(Entry);
        Entry.bHasMovePlan = false;
        Entry.MoveDestinationCoord = Entry.HomeCoord;
        Entry.bReady = true;
        if (IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive()) Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "AutoBattleReady", "자동 전투 준비");
    }
}

bool ACombatRoundCoordinator::SetDebugAutoBattle(APlayerController* Controller, bool bRun, FText& OutError)
{
    OutError = FText::GetEmpty();
    if (!ACombatDebugGameMode::IsDebugWorld(GetWorld()) || !HasExecutionAuthority() || GetParticipantSlot(Controller) == 0)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "DebugAutoNoAuthority", "디버그 전투에서만 자동 전투를 켜고 끌 수 있습니다.");
        return false;
    }
    if (bRun)
    {
        if (bAutoBattle || View.Phase != ECombatRoundPhase::Planning || bSAPMovementInProgress)
        {
            OutError = NSLOCTEXT("CombatRoundCoordinatorText", "DebugAutoStartPhase", "계획 단계에서만 자동 전투를 시작할 수 있습니다.");
            return false;
        }
        // Discard the round drafts; the existing all-ready lock starts the continuous resolution on the next tick.
        // 라운드 초안을 버리며 기존 전원 준비 잠금이 다음 Tick에 연속 해결을 시작합니다.
        bAutoBattle = true;
        bDebugAutoStopRequested = false;
        bLockRetryBlocked = false;
        ApplyAutoPlanningBoundary();
        ++View.PlanRevision;
        ScheduleAutoBattleIntro();
        PublishState();
        return true;
    }
    if (!bAutoBattle || View.Phase != ECombatRoundPhase::Resolving || bDebugAutoStopRequested)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "DebugAutoStopPhase", "진행 중인 자동 전투가 없습니다.");
        return false;
    }
    bDebugAutoStopRequested = true;
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "DebugAutoStopping", "자동 전투 정지 요청: 진행 중 행동이 끝나면 계획 단계로 돌아갑니다.");
    PublishState();
    return true;
}

double ACombatRoundCoordinator::GetCombatServerTime() const
{
    const UWorld* World = GetWorld();
    const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
    return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
}

void ACombatRoundCoordinator::ScheduleAutoBattleIntro()
{
    AutoBattleStartTime = GetCombatServerTime() + IntroSeconds;
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "AutoBattleIntro", "전장 확인 중: 잠시 후 1인칭 자동 전투가 시작됩니다.");
    ForceNetUpdate();
}

bool ACombatRoundCoordinator::IsSkillReady(int32 Index, FName SkillId) const
{
    if (SkillId.IsNone() || !SkillReadyAt.IsValidIndex(Index)) return true;
    const double* ReadyAt = SkillReadyAt[Index].Find(SkillId);
    return !ReadyAt || SimulationTime + 0.00001 >= *ReadyAt;
}

void ACombatRoundCoordinator::AdvanceUnitStatusBoundary(FCombatRoundUnitView& Entry)
{
    // Expire durations and activate reservations before chill shapes the unit's speed.
    // 냉각이 유닛 속도에 반영되기 전에 지속시간을 만료하고 예약을 활성화합니다.
    CombatStatusRules::AdvancePlanningBoundary(Entry.Statuses);
    CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    Entry.Speed = CombatStatusRules::ChilledSpeed(Entry.Unit->GetCombatSpeed(), Entry.Statuses, StatusTuning);
    // MP carries over between rounds; only the movement budget refills.
    // MP는 라운드 사이에 유지되며 이동 예산만 다시 채웁니다.
    Entry.Unit->ResetSubActionPoint();
}

void ACombatRoundCoordinator::AdvanceAutoStatusPulse()
{
    if (SimulationTime + 0.00001 < NextStatusPulse) return;
    NextStatusPulse += StatusPulseSeconds;
    // A pulse is the former round end and planning boundary: status damage, durations, chill speed and SAP refill.
    // 펄스는 기존 라운드 종료·계획 경계로 상태 피해·지속시간·냉각 속도·SAP 충전을 처리합니다.
    ApplyRoundEndStatuses();
    ++View.RoundNumber;
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        AdvanceUnitStatusBoundary(Entry);
    }
}

void ACombatRoundCoordinator::TryStartAutoAction(int32 Index)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    if (bDebugAutoStopRequested || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive() || !CombatRoundRules::IsTerminal(Entry.ActionPhase)) return;
    const FActionRuntime& Previous = Actions[Index];
    if (Previous.PendingSkillImpacts > 0 || Previous.PendingAmmoCost > 0) return;
    const bool bOpponentAlive = View.Units.ContainsByPredicate([&Entry](const FCombatRoundUnitView& Other) { return Other.bEnemy != Entry.bEnemy && IsValid(Other.Unit) && Other.Unit->IsUnitAlive(); });
    if (!bOpponentAlive) return;
    if (ActionBlockedUntil.IsValidIndex(Index) && SimulationTime < ActionBlockedUntil[Index]) return;
    if (CombatStatusRules::IsActiveThisRound(Entry.Statuses, ProjectACombatTags::Status_Frozen))
    {
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "AutoFrozen", "빙결: 행동 불가");
        return;
    }
    // Clear the finished command first so its approach tile no longer reserves the grid.
    // 끝난 명령의 접근 칸이 Grid를 계속 예약하지 않도록 먼저 비웁니다.
    const FCombatRoundCommand Idle = CombatRoundRules::MakeIdleCommand(Entry);
    Entry.Command = Idle;
    // Build the planning state once so every candidate in this selection sees the same snapshot.
    // 이번 선택의 모든 후보가 같은 스냅샷을 보도록 계획 상태를 한 번만 만듭니다.
    const CombatPlanValidation::FState State = BuildPlanningState();
    // Auto battle never spends inventory consumables; only cooldown-ready skills are candidates.
    // 자동 전투는 가방 소모품을 쓰지 않으며 쿨타임이 끝난 스킬만 후보입니다.
    const auto IsAllowed = [this, Index, &State](const FCombatRoundCommand& Command)
    {
        const FCombatRoundSkill* Skill = FindSkill(Command.SkillId);
        FText Error;
        return Skill && !RunRecoveryRules::IsConsumable(*Skill) && IsSkillReady(Index, Command.SkillId) && ValidateCommand(State, Command, Error);
    };
    FCombatRoundCommand Command = Idle;
    if (CombatStatusRules::IsActiveThisRound(Entry.Statuses, ProjectACombatTags::Status_Confused))
    {
        const TArray<FCombatRoundCommand> Candidates = CombatAIPlanning::CollectCommands(View, State, Index, IsAllowed);
        // Seed from the combat, simulation time and unit so the server choice is reproducible.
        // 전투·시뮬레이션 시각·유닛으로 시드를 만들어 서버 선택을 재현할 수 있게 합니다.
        const uint32 Seed = HashCombine(HashCombine(GetTypeHash(View.CombatId), GetTypeHash(FMath::FloorToInt64(SimulationTime * 100.0))), GetTypeHash(Entry.UnitId));
        FRandomStream Stream(static_cast<int32>(Seed));
        if (!Candidates.IsEmpty()) Command = Candidates[Stream.RandRange(0, Candidates.Num() - 1)];
    }
    else Command = CombatAIPlanning::ChooseCommand(View, State, Index, IsAllowed);
    const FCombatRoundSkill* Skill = Command.SkillId.IsNone() ? nullptr : FindSkill(Command.SkillId);
    if (!Skill)
    {
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "AutoCooldownWait", "쿨타임 대기");
        return;
    }
    Entry.Command = Command;
    if (Skill->MPCost > 0) Entry.Unit->ConsumeMP(Skill->MPCost);
    if (Skill->SubActionPointCost > 0) Entry.Unit->ConsumeSubActionPoint(Skill->SubActionPointCost);
    // The cooldown starts when the skill is used.
    // 쿨타임은 스킬을 사용하는 시점에 시작합니다.
    SkillReadyAt[Index].Add(Command.SkillId, SimulationTime + FMath::Max(0.1f, Skill->CooldownSeconds));
    Entry.StartDelay = static_cast<float>(SimulationTime);
    PrepareActionRuntime(Index);
}

void ACombatRoundCoordinator::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority() || !IsRoundSessionActive() || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0.f) return;
    if (!HasExecutionAuthority())
    {
        SuspendRound();
        return;
    }
    if (View.Phase == ECombatRoundPhase::Planning)
    {
        // Hold the opening top view until the scheduled start; every unit is already ready.
        // 예약된 시작 시각까지 시작 탑뷰를 유지하며 모든 유닛은 이미 준비 상태입니다.
        if (bAutoBattle && GetCombatServerTime() < AutoBattleStartTime) return;
        bool bAllReady = true;
        for (const FCombatRoundUnitView& Entry : View.Units)
        {
            if (IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive() && !Entry.bReady) bAllReady = false;
        }
        FText Error;
        if (bAllReady && !bLockRetryBlocked && !LockPlans(Error))
        {
            bLockRetryBlocked = true;
            View.Message = Error;
            PublishState();
        }
        return;
    }

    if (bSAPMovementInProgress)
    {
        AdvanceSAPMovement(DeltaSeconds);
        return;
    }
    // Montage playback advances once per frame; catching up simulation debt must not consume a newly started animation.
    // 몽타주 재생은 프레임마다 진행하므로 누적 시뮬레이션 시간을 따라잡으며 새로 시작한 애니메이션 시간을 소진하지 않습니다.
    MontageClock += DeltaSeconds;
    // Retain simulation debt instead of dropping elapsed time when a frame is slow.
    // 프레임이 느릴 때 경과 시간을 버리지 않고 남은 시뮬레이션 시간을 보존합니다.
    Accumulator += DeltaSeconds;
    int32 Steps = 0;
    while (Accumulator + UE_DOUBLE_SMALL_NUMBER >= RoundStep && View.Phase == ECombatRoundPhase::Resolving && Steps < 50)
    {
        Accumulator -= RoundStep;
        SimulationTime += RoundStep;
        AdvanceSimulation(RoundStep);
        ++Steps;
    }
    if (View.Phase == ECombatRoundPhase::Resolving) PublishState();
}

void ACombatRoundCoordinator::AdvanceSimulation(float StepSeconds)
{
    if (View.Phase != ECombatRoundPhase::Resolving || !HasExecutionAuthority())
    {
        SuspendRound();
        return;
    }
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        AdvanceAction(Index, StepSeconds);
    }
    const TArray<TObjectPtr<ACombatRoundProjectile>> Pending = Projectiles;
    for (ACombatRoundProjectile* Projectile : Pending)
    {
        if (IsValid(Projectile) && !Projectile->HasResolved()) Projectile->AdvanceProjectile(StepSeconds, MontageClock);
    }
    const TArray<TObjectPtr<ACombatSkillEffectActor>> PendingEffects = ActiveEffects;
    for (ACombatSkillEffectActor* Effect : PendingEffects)
    {
        if (IsValid(Effect) && !Effect->HasResolved()) Effect->AdvanceEffect(StepSeconds, MontageClock);
    }
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive())
        {
            Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_8F480533", "사망으로 남은 행동 취소");
        }
        FActionRuntime& Action = Actions[Index];
        if (Action.PendingAmmoCost > 0
            && Action.PendingSkillImpacts == 0
            && CombatRoundRules::IsTerminal(Entry.ActionPhase))
        {
            Entry.Ammo -= Action.PendingAmmoCost;
            Action.PendingAmmoCost = 0;
        }
    }
    if (bAutoBattle && SkillReadyAt.Num() == View.Units.Num())
    {
        AdvanceAutoStatusPulse();
        for (int32 Index = 0; Index < View.Units.Num(); ++Index) TryStartAutoAction(Index);
    }
    FinishRoundIfSettled();
}

bool ACombatRoundCoordinator::MoveUnitToward(int32 Index, FVector Destination, float Speed, float StepSeconds)
{
    AUnitBase* Unit = View.Units[Index].Unit;
    const FVector Current = Unit->GetActorLocation();
    Destination.Z = Actions[Index].OriginalLocation.Z;
    const FVector Difference = Destination - Current;
    if (Difference.SizeSquared2D() <= 4.f)
    {
        Unit->SetActorLocation(Destination, false);
        Unit->SetRoundMovementVelocity(FVector::ZeroVector);
        return true;
    }
    const FVector Delta = Difference.GetClampedToMaxSize(Speed * StepSeconds);
    FHitResult Hit;
    Unit->SetActorLocation(Current + Delta, true, &Hit);
    if (!Difference.IsNearlyZero()) Unit->SetActorRotation(Difference.Rotation());
    if (StepSeconds > 0.f) Unit->SetRoundMovementVelocity((Unit->GetActorLocation() - Current) / StepSeconds);
    return FVector::DistSquared2D(Unit->GetActorLocation(), Destination) <= 4.f;
}

void ACombatRoundCoordinator::AdvanceAction(int32 Index, float StepSeconds)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    if (CombatRoundRules::IsTerminal(Entry.ActionPhase)) return;
    if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive())
    {
        Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_F4142938", "발동 전 사망으로 취소");
        return;
    }
    const FCombatRoundSkill* Skill = FindCommandSkill(Entry.Command);
    if (!Skill)
    {
        StartReturn(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "M_4321F015", "스킬 정의 누락"));
        return;
    }
    if (Entry.ActionPhase == ECombatRoundActionPhase::Waiting)
    {
        if (SimulationTime + 0.00001 < Entry.StartDelay) return;
        Entry.Unit->SetRoundCastMontage(nullptr);
        Action.PhaseStarted = SimulationTime;
        Entry.ActionPhase = ECombatRoundActionPhase::Casting;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_86A82DBF", "시전 중");
        if (Skill->Kind == ECombatRoundSkillKind::Wait)
        {
            Entry.ActionPhase = ECombatRoundActionPhase::Complete;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_8507A104", "대기 완료");
            return;
        }
        if (Skill->Approach != ECombatRoundApproach::None)
        {
            Entry.ActionPhase = ECombatRoundActionPhase::Approaching;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_F15BD04E", "접근 중");
            StartApproachAnimation(Entry.Unit, *Skill);
        }
    }
    if (Entry.ActionPhase == ECombatRoundActionPhase::Approaching || Entry.ActionPhase == ECombatRoundActionPhase::Casting)
    {
        int32 TargetIndex = FindUnitIndex(Action.EffectiveTargetUnitId);
        const bool bNeedsUnit = CombatRoundRules::UsesUnitTarget(*Skill);
        if (bNeedsUnit
            && Action.NextMeleeStrike == 0
            && (!View.Units.IsValidIndex(TargetIndex) || !IsValid(View.Units[TargetIndex].Unit) || !View.Units[TargetIndex].Unit->IsUnitAlive()))
        {
            if (Skill->TargetLoss == ECombatRoundTargetLoss::NearestEnemy)
            {
                TargetIndex = FindNearestEnemy(Index, Entry.Command.SkillId);
                if (View.Units.IsValidIndex(TargetIndex))
                {
                    Action.EffectiveTargetUnitId = View.Units[TargetIndex].UnitId;
                    // Restart only the unreleased cast; keep the paid costs, locked command and original return point.
                    // 미발동 시전만 다시 시작하며 차감한 비용·잠긴 명령·원래 복귀점은 유지합니다.
                    Entry.Unit->SetRoundCastMontage(nullptr, true);
                    Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
                    Action.PhaseStarted = SimulationTime;
                    Action.bMontageStarted = false;
                    Action.bTrackMontageCompletion = false;
                    Action.MontageStartedAt = 0.0;
                    Action.MontageRecoverySeconds = 0.0;
                    Action.WeaponTrace = CombatSkillExecution::FWeaponTraceState();
                    if (Skill->Approach == ECombatRoundApproach::Unit)
                    {
                        Entry.ActionPhase = ECombatRoundActionPhase::Approaching;
                        StartApproachAnimation(Entry.Unit, *Skill);
                    }
                    Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_A14A8022", "가까운 적으로 대상 변경");
                }
            }
            if (Skill->TargetLoss == ECombatRoundTargetLoss::Cancel || (Skill->TargetLoss == ECombatRoundTargetLoss::NearestEnemy && !View.Units.IsValidIndex(TargetIndex)))
            {
                StartReturn(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "M_19005738", "목표 사망으로 불발"));
                return;
            }
        }
        if (View.Units.IsValidIndex(TargetIndex) && IsValid(View.Units[TargetIndex].Unit) && View.Units[TargetIndex].Unit->IsUnitAlive() && bNeedsUnit)
        {
            Action.AimLocation = View.Units[TargetIndex].Unit->GetActorLocation();
        }
        if (Entry.ActionPhase == ECombatRoundActionPhase::Approaching)
        {
            FVector Destination = Action.Destination;
            bool bWithinApproachRange = false;
            if (Skill->Approach == ECombatRoundApproach::Tile)
            {
                ACombatGridTile* Tile = Arena->Grid->GetTileAtCoord(Entry.Command.DestinationCoord);
                if (!Tile || (Tile->GetOccupyingUnit() && Tile->GetOccupyingUnit() != Entry.Unit) || IsDestinationReservedByOther(Index, Entry.Command.DestinationCoord))
                {
                    StartReturn(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "M_7A5A3B1D", "접근 칸 점유 또는 예약 충돌로 불발"));
                    return;
                }
            }
            if (Skill->Approach == ECombatRoundApproach::Unit)
            {
                const FVector FromTarget = Entry.Unit->GetActorLocation() - Action.AimLocation;
                const float ApproachRange = FMath::Max(20.f, Skill->HitRange * 0.7f);
                // A moving target entering reach ends approach; never retreat to align with a point behind the attacker.
                // 이동 중인 목표가 접근 범위에 들어오면 접근을 끝내며 공격자 뒤쪽 지점에 맞추려고 후퇴하지 않습니다.
                bWithinApproachRange = FromTarget.SizeSquared2D() <= FMath::Square(ApproachRange);
                Destination = Action.AimLocation + FromTarget.GetSafeNormal2D() * ApproachRange;
            }
            if (SimulationTime - Action.PhaseStarted > MovementTimeout)
            {
                StartReturn(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "M_5CC8DA49", "접근 시간 초과로 불발"));
                return;
            }
            if (!bWithinApproachRange && !MoveUnitToward(Index, Destination, CombatRoundRules::AttackMoveSpeed(*Skill, Entry.Speed), StepSeconds)) return;
            Action.PhaseStarted = SimulationTime;
            Entry.ActionPhase = ECombatRoundActionPhase::Casting;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_86A82DBF", "시전 중");
        }
        if (Entry.ActionPhase == ECombatRoundActionPhase::Casting)
        {
            FVector Facing = Action.AimLocation - Entry.Unit->GetActorLocation();
            Facing.Z = 0.f;
            if (!Facing.IsNearlyZero()) Entry.Unit->SetActorRotation(Facing.Rotation());
            if (!Action.bMontageStarted)
            {
                UAnimMontage* Montage = RunRecoveryRules::IsConsumable(*Skill) ? Skill->CastMontage.Get() : Entry.Unit->ResolveRoundCastMontage(Skill->CastMontage);
                Action.bMontageStarted = true;
                Action.MontageStartedAt = MontageClock;
                Action.MontageRecoverySeconds = MontageRecoveryBudget(Montage);
                Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
                Entry.Unit->SetRoundCastMontage(Montage);
                Action.bTrackMontageCompletion = Entry.Unit->HasRoundCastMontageInstance();
            }
            if (Skill->bUseWeaponTrace)
            {
                AdvanceWeaponTrace(Index, *Skill);
                return;
            }
            if (!Skill->MeleeStrikes.IsEmpty())
            {
                AdvanceMeleeSequence(Index, *Skill);
                return;
            }
            // Match release to visible montage time even while fixed simulation steps catch up after a slow frame.
            // 느린 프레임 뒤 고정 시뮬레이션이 누적 시간을 처리해도 보이는 몽타주 시간에 맞춰 발동합니다.
            const double CastElapsed = FMath::Min(SimulationTime - Action.PhaseStarted, MontageClock - Action.MontageStartedAt);
            if (CastElapsed + 0.00001 < Skill->WindupSeconds) return;
            ReleaseSkill(Index, *Skill);
            return;
        }
    }
    if (Entry.ActionPhase == ECombatRoundActionPhase::Recovery)
    {
        const bool bHasMontageInstance = Entry.Unit->HasRoundCastMontageInstance();
        const bool bFinished = Action.bTrackMontageCompletion && !bHasMontageInstance;
        if (!bFinished && MontageClock + 0.00001 < Action.MontageStartedAt + Action.MontageRecoverySeconds) return;
        if (!bFinished)
        {
            if (bHasMontageInstance) UE_LOG(LogProjectA, Warning, TEXT("[RoundAnimation] Recovery timeout Unit=%d Round=%d / 몽타주 종료 대기 시간 초과로 표현을 정리하고 복귀합니다"), Entry.UnitId, View.RoundNumber);
            // A zero blend stops held or looping poses before return movement begins, including on remote clients.
            // 원격 클라이언트를 포함하여 복귀 이동 전에 유지되거나 반복되는 자세를 0초 블렌드로 정리합니다.
            Entry.Unit->SetRoundCastMontage(nullptr, true);
        }
        StartReturn(Index, Action.bFailed, Entry.Status);
        return;
    }

    if (Entry.ActionPhase == ECombatRoundActionPhase::Returning)
    {
        if (SimulationTime - Action.PhaseStarted > MovementTimeout)
        {
            // Recover a failed return to its reserved home, never strand a survivor in enemy territory.
            // 복귀 실패 시 예약한 원위치로 정리하여 생존 유닛을 상대 진영에 남기지 않습니다.
            Entry.Unit->SetActorLocation(Action.OriginalLocation, false);
            Action.bFailed = true;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_25B385B9", "복귀 시간 초과: 예약 칸으로 복원");
            UE_LOG(LogProjectA, Warning, TEXT("[Round] Return timeout Unit=%d Round=%d / 복귀 시간 초과"), Entry.UnitId, View.RoundNumber);
        }
        else if (!MoveUnitToward(Index, Action.OriginalLocation, CombatRoundRules::AttackMoveSpeed(*Skill, Entry.Speed), StepSeconds))
        {
            return;
        }
        Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
        // Return travel faces home; restore the pre-action facing once the return has settled.
        // 복귀 이동 중에는 원위치를 바라보고 복귀가 끝나면 행동 전 방향을 복원합니다.
        Entry.Unit->SetActorRotation(Action.OriginalRotation);
        Entry.Unit->ForceNetUpdate();
        Entry.ActionPhase = ECombatRoundActionPhase::Complete;
        if (Action.bFailed) Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
    }
}

void ACombatRoundCoordinator::StartRecovery(int32 Index, bool bFailed, const FText& Status)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    if (Action.MontageRecoverySeconds <= 0.0)
    {
        StartReturn(Index, bFailed, Status);
        return;
    }
    // Release remains authoritative and runs once; only the movement home waits for presentation to finish.
    // 발동은 서버에서 한 번만 실행하며 표현 종료를 기다리는 대상은 원위치 복귀뿐입니다.
    Action.bFailed = bFailed;
    Entry.Status = Status;
    Entry.ActionPhase = ECombatRoundActionPhase::Recovery;
}

void ACombatRoundCoordinator::StartReturn(int32 Index, bool bFailed, const FText& Status)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    Action.bFailed = bFailed;
    Action.PhaseStarted = SimulationTime;
    Entry.Status = Status;
    Entry.ActionPhase = ECombatRoundActionPhase::Returning;
    if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive())
    {
        Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
        return;
    }
    const FCombatRoundSkill* Skill = FindCommandSkill(Entry.Command);
    if (bFailed && !Action.bReleased) Entry.Unit->SetRoundCastMontage(nullptr);
    if (Skill && Skill->bRemainAtDestination && !bFailed)
    {
        ACombatGridTile* Tile = Arena->Grid->GetTileAtCoord(Entry.Command.DestinationCoord);
        if (Tile && CombatRoundRules::IsOwnTerritory(Entry.bEnemy, Tile->GridCoord) && (!Tile->GetOccupyingUnit() || Tile->GetOccupyingUnit() == Entry.Unit) && !IsDestinationReservedByOther(Index, Tile->GridCoord))
        {
            Entry.Unit->SetCurrentTile(Tile);
            Entry.HomeCoord = Tile->GridCoord;
            Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
            Entry.Unit->ForceNetUpdate();
            Entry.ActionPhase = ECombatRoundActionPhase::Complete;
            return;
        }
        Action.bFailed = true;
        bFailed = true;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_19AF2AB8", "최종 배치 실패: 출발 칸으로 복귀");
    }
    if (FVector::DistSquared2D(Entry.Unit->GetActorLocation(), Action.OriginalLocation) <= 4.f)
    {
        Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
        Entry.Unit->SetActorRotation(Action.OriginalRotation);
        Entry.Unit->ForceNetUpdate();
        Entry.ActionPhase = ECombatRoundActionPhase::Complete;
        if (bFailed) Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
    }
}

void ACombatRoundCoordinator::AdvanceWeaponTrace(int32 Index, const FCombatRoundSkill& Skill)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    if (Action.bReleased || !HasExecutionAuthority() || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) return;
    // Clip simulation catch-up to presentation time without letting the executor own either clock.
    // 실행기가 두 시계를 소유하지 않도록 누적 시뮬레이션을 표현 시간으로 제한합니다.
    const double Elapsed = FMath::Min(SimulationTime - Action.PhaseStarted, MontageClock - Action.MontageStartedAt);
    AUnitBase* Hit = nullptr;
    FText Status;
    const CombatSkillExecution::ETraceResult Result = CombatSkillExecution::AdvanceWeaponTrace(Entry.Unit, View.Units, Skill, Elapsed, Action.WeaponTrace, Hit, Status);
    if (Result == CombatSkillExecution::ETraceResult::Pending) return;
    Action.bReleased = true;
    if (Hit) ApplyHit(Entry.Unit, Hit, Skill);
    StartRecovery(Index, Result != CombatSkillExecution::ETraceResult::Hit, Status);
}

void ACombatRoundCoordinator::AdvanceMeleeSequence(int32 Index, const FCombatRoundSkill& Skill)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    if (Action.bReleased
        || !HasExecutionAuthority()
        || !IsValid(Entry.Unit)
        || !Entry.Unit->IsUnitAlive())
    {
        return;
    }
    const double Elapsed = FMath::Min(SimulationTime - Action.PhaseStarted, MontageClock - Action.MontageStartedAt);
    while (Skill.MeleeStrikes.IsValidIndex(Action.NextMeleeStrike))
    {
        const FCombatMeleeStrike& Strike = Skill.MeleeStrikes[Action.NextMeleeStrike];
        if (Elapsed + 0.00001 < Skill.WindupSeconds + Strike.DelaySeconds) return;
        if (!CombatSkillExecution::CanUseSkill(Entry.Unit, Skill))
        {
            Action.bReleased = true;
            StartRecovery(Index, true, NSLOCTEXT("CombatRound", "SequenceInterrupted", "장비 또는 태그 조건 변경으로 연속 공격 중단"));
            return;
        }
        // Consume before applying effects so a target death or a later simulation step cannot repeat a strike.
        // 대상 사망이나 이후 시뮬레이션 단계가 같은 타격을 반복하지 않도록 효과 적용 전에 소비합니다.
        ++Action.NextMeleeStrike;
        FCombatRoundSkill HitSkill = Skill;
        HitSkill.DamageWeaponSlot = Strike.WeaponSlot;
        CombatSkillExecution::FReleaseContext Context;
        Context.Owner = this;
        Context.Source = Entry.Unit;
        Context.AimLocation = Action.AimLocation;
        Context.PresentationTime = MontageClock;
        const auto OnHit = [this, &Entry, &HitSkill](AUnitBase* Hit) { ApplyHit(Entry.Unit, Hit, HitSkill); };
        const CombatSkillExecution::FReleaseResult Result = CombatSkillExecution::Release(Context, View.Units, HitSkill, OnHit, [](ACombatRoundProjectile*) {});
        Action.bMeleeSequenceHit |= Result.bSucceeded;
        Entry.Status = Result.Status;
    }
    Action.bReleased = true;
    StartRecovery(Index, !Action.bMeleeSequenceHit, Entry.Status);
}

void ACombatRoundCoordinator::ReleaseSkill(int32 Index, const FCombatRoundSkill& Skill)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    if (Action.bReleased || !HasExecutionAuthority() || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) return;
    if (Entry.Ammo < Skill.AmmoCost)
    {
        StartRecovery(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "InsufficientAmmo", "화살통의 탄약이 부족합니다."));
        return;
    }
    Action.bReleased = true;
    const int32 TargetIndex = FindUnitIndex(Action.EffectiveTargetUnitId);
    if (RunRecoveryRules::IsConsumable(Skill))
    {
        AUnitBase* Target = View.Units.IsValidIndex(TargetIndex) ? View.Units[TargetIndex].Unit.Get() : nullptr;
        const bool bSucceeded = CombatConsumableRules::Release(Entry.Unit, Target, Skill, Entry.OwnerSlot > 0 && !Entry.bEnemy && !CombatManager->IsPartyAIControlled(Entry.Unit));
        if (bSucceeded) Entry.HP = Entry.Unit->GetAttributeSet()->GetHP();
        StartRecovery(Index, !bSucceeded, (bSucceeded ? NSLOCTEXT("CombatRoundCoordinatorText", "M_2BFA3D10", "회복 소모품 사용") : NSLOCTEXT("CombatRoundCoordinatorText", "M_A64E7284", "회복 조건 변경으로 소모품 보존")));
        return;
    }
    CombatSkillExecution::FReleaseContext Context;
    Context.Owner = this;
    Context.Source = Entry.Unit;
    Context.Target = View.Units.IsValidIndex(TargetIndex) ? View.Units[TargetIndex].Unit.Get() : nullptr;
    Context.Grid = IsValid(Arena) ? Arena->Grid.Get() : nullptr;
    Context.AimLocation = Action.AimLocation;
    Context.TargetCoord = View.Units.IsValidIndex(TargetIndex) ? View.Units[TargetIndex].HomeCoord : Entry.Command.TargetCoord;
    Context.PresentationTime = MontageClock;
    const CombatSkillExecution::FReleaseResult Result = CombatSkillExecution::Release(Context, View.Units, Skill, [this, &Entry, &Skill](AUnitBase* Hit)
    {
        ApplyHit(Entry.Unit, Hit, Skill);
    }, [this, Skill, Index](ACombatRoundProjectile* Projectile)
    {
        Projectiles.Add(Projectile);
        ++Actions[Index].PendingSkillImpacts;
        Projectile->OnImpact.AddWeakLambda(this, [this, Skill](AUnitBase* Source, AUnitBase* Target, float Damage)
        {
            ApplyHit(Source, Target, Skill);
        });
        Projectile->OnResolved.AddWeakLambda(this, [this, Index](ACombatRoundProjectile* Resolved)
        {
            if (Actions.IsValidIndex(Index)) Actions[Index].PendingSkillImpacts = FMath::Max(0, Actions[Index].PendingSkillImpacts - 1);
            HandleProjectileResolved(Resolved);
        });
    }, [this, Skill, Index](ACombatSkillEffectActor* Effect)
    {
        ActiveEffects.Add(Effect);
        ++Actions[Index].PendingSkillImpacts;
        Effect->OnImpact.AddWeakLambda(this, [this, Skill](AUnitBase* Source, AUnitBase* Target, float Power)
        {
            if (!FMath::IsFinite(Power) || Power < 0.f || Power > Skill.Power) return;
            // Preserve the caster and GAS tags while honoring each chain hop's authored power multiplier.
            // 시전자와 GAS 태그를 보존하며 체인의 각 점프에 작성된 피해 배율을 실제 적용합니다.
            FCombatRoundSkill ImpactSkill = Skill;
            ImpactSkill.Power = Power;
            ApplyHit(Source, Target, ImpactSkill);
        });
        Effect->OnResolved.AddWeakLambda(this, [this, Index](ACombatSkillEffectActor* Resolved)
        {
            if (Actions.IsValidIndex(Index)) Actions[Index].PendingSkillImpacts = FMath::Max(0, Actions[Index].PendingSkillImpacts - 1);
            HandleEffectResolved(Resolved);
        });
    });
    if (Result.bSucceeded) Action.PendingAmmoCost = Skill.AmmoCost;
    StartRecovery(Index, !Result.bSucceeded, Result.Status);
}

void ACombatRoundCoordinator::ApplyHit(AUnitBase* Source, AUnitBase* Target, const FCombatRoundSkill& Skill)
{
    if (!HasAuthority() || View.Phase != ECombatRoundPhase::Resolving || !CombatSkillExecution::IsValidEffectTarget(Source, Target, Skill) || !FMath::IsFinite(Skill.Power) || Skill.Power < 0.f) return;
    const int32 Index = View.Units.IndexOfByPredicate([Target](const FCombatRoundUnitView& Entry) { return Entry.Unit == Target; });
    if (!View.Units.IsValidIndex(Index)) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    // Capture an existing shock before the hit so a lethal hit cannot erase the discharge targets.
    // 치명타가 방전 대상을 지우지 않도록 피격 전에 기존 감전을 확인합니다.
    const bool bDirectDamage = Skill.Power > 0.f && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal) && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield);
    const int32 Shock = bDirectDamage ? CombatStatusRules::GetValue(Entry.Statuses, ProjectACombatTags::Status_Shocked) : 0;
    TArray<int32> ShockTargets;
    if (Shock > 0)
    {
        ShockTargets.Add(Index);
        for (int32 Other = 0; Other < View.Units.Num(); ++Other)
        {
            const FCombatRoundUnitView& Candidate = View.Units[Other];
            const FIntPoint Offset = Candidate.HomeCoord - Entry.HomeCoord;
            // Orthogonal neighbours on the reserved tiles of the same team; diagonals never conduct.
            // 같은 진영의 예약 칸 기준 상하좌우만 포함하며 대각선은 전도하지 않습니다.
            if (Other != Index && Candidate.bEnemy == Entry.bEnemy && IsValid(Candidate.Unit) && Candidate.Unit->IsUnitAlive() && FMath::Abs(Offset.X) + FMath::Abs(Offset.Y) == 1) ShockTargets.Add(Other);
        }
    }
    FCombatRoundSkill HitSkill = Skill;
    // Equipped weapon damage replaces the authored power; a required but missing weapon cancels the hit.
    // 장착 무기 피해가 기본 위력을 대신하며, 필요한 무기가 없으면 피격을 취소합니다.
    if (bDirectDamage
        && Skill.bUseEquippedWeaponDamage
        && Source->CharacterEquipment
        && Source->CharacterEquipment->HasEquipmentLoadout())
    {
        float WeaponDamage = 0.f;
        if (EquipmentCombatRules::ResolveDamage(Source->CharacterEquipment->GetEquipment(), Skill.DamageWeaponSlot, WeaponDamage)) HitSkill.Power = WeaponDamage;
        else if (Skill.DamageWeaponSlot.IsValid() || !Skill.RequiredEquipment.IsEmpty()) return;
    }
    // A staff's magic damage replaces the base power of magic skills, like weapon damage does for weapon skills.
    // 스태프의 마법 피해는 무기 피해처럼 마법 스킬의 기본 위력을 대신합니다.
    if (bDirectDamage && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic) && Source->CharacterEquipment && Source->CharacterEquipment->HasEquipmentLoadout())
    {
        float MagicDamage = 0.f;
        for (const FRunEquipmentVisual& Item : Source->CharacterEquipment->GetEquipment()) MagicDamage = FMath::Max(MagicDamage, Item.MagicDamage);
        if (MagicDamage > 0.f) HitSkill.Power = MagicDamage;
    }
    // Strength or Intelligence adds a flat amount per hit target only to direct damage of tagged melee or magic skills.
    // 힘·지능은 근접·마법 태그 스킬의 직접 피해에만 맞은 대상마다 고정값으로 더합니다.
    if (bDirectDamage) HitSkill.Power += Source->GetAttackStatBonus(Skill.EffectTags);
    // Equipped physical reduction lowers hits with no element and no magic tag; the total is capped at 90%.
    // 장착한 물리 피해 감소는 속성·마법 태그가 없는 피해에만 적용하며 합계는 최대 90%입니다.
    const bool bPhysical = !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic) && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Element_Fire) && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Element_Cold) && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Element_Lightning) && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Element_Chaos);
    if (bDirectDamage && bPhysical && Target->CharacterEquipment && Target->CharacterEquipment->HasEquipmentLoadout())
    {
        float Reduction = 0.f;
        for (const FRunEquipmentVisual& Item : Target->CharacterEquipment->GetEquipment()) Reduction += Item.PhysicalReduction;
        HitSkill.Power = FMath::Max(0.f, HitSkill.Power * (1.f - FMath::Clamp(Reduction, -1.f, 0.9f)));
    }
    if (!CombatSkillExecution::ApplyEffect(Source, Target, HitSkill)) return;
    const int32 SourceIndex = View.Units.IndexOfByPredicate([Source](const FCombatRoundUnitView& Unit) { return Unit.Unit == Source; });
    if (Actions.IsValidIndex(SourceIndex)) Actions[SourceIndex].bHasSkillImpact = true;
    Entry.HP = Target->GetAttributeSet() ? Target->GetAttributeSet()->GetHP() : 0.f;
    if (!Target->IsUnitAlive())
    {
        Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_8F480533", "사망으로 남은 행동 취소");
    }
    UE_LOG(LogProjectA, Log, TEXT("[Round] Round=%d Time=%.2f Source=%d Target=%d Damage=%.1f / 서버 피격"), View.RoundNumber, SimulationTime, Source->UnitIndex, Target->UnitIndex, HitSkill.Power);
    if (Shock > 0)
    {
        // One discharge per shock: remove it first, then damage every captured unit once without recursion.
        // 감전 하나는 한 번만 방전하며 먼저 제거한 뒤 확보한 유닛마다 재귀 없이 한 번씩 피해를 줍니다.
        CombatStatusRules::Remove(Entry.Statuses, ProjectACombatTags::Status_Shocked);
        CombatStatusRules::SyncOwnedTags(Target, Entry.Statuses);
        for (const int32 ShockIndex : ShockTargets) ApplyStatusDamage(ShockIndex, Source, ProjectACombatTags::Status_Shocked, static_cast<float>(Shock));
    }
    if (Target->IsUnitAlive()) ApplyStatusesFromHit(Index, Skill);
}

bool ACombatRoundCoordinator::IsPlanLocked(int32 Index) const
{
    return View.Units.IsValidIndex(Index) && CombatStatusRules::LocksPlan(View.Units[Index].Statuses);
}

bool ACombatRoundCoordinator::TryBlockWaitingAction(int32 Index, const FText& Status)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    const FCombatRoundSkill* Skill = FindCommandSkill(Entry.Command);
    // Only an unstarted real action is blockable; approach, cast and return continue unchanged.
    // 시작 전의 실제 행동만 차단하며 접근·시전·복귀는 그대로 진행합니다.
    if (Entry.ActionPhase != ECombatRoundActionPhase::Waiting || !Skill || Skill->Kind == ECombatRoundSkillKind::Wait) return false;
    Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
    Entry.Status = Status;
    if (IsValid(Entry.Unit)) Entry.Unit->SetRoundCastMontage(nullptr);
    return true;
}

void ACombatRoundCoordinator::ApplyStatusesFromHit(int32 Index, const FCombatRoundSkill& Skill)
{
    if (Skill.StatusApplications.IsEmpty()) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    for (const FCombatStatusApplication& Application : Skill.StatusApplications)
    {
        const FGameplayTag& Status = Application.Status;
        if (Status == ProjectACombatTags::Status_Stunned)
        {
            TryBlockWaitingAction(Index, NSLOCTEXT("CombatRoundCoordinatorText", "StatusStunBlocked", "스턴: 이번 행동 차단"));
            // Auto battle starts actions at once, so stun also delays the next action for a fixed time.
            // 자동 전투는 행동을 즉시 시작하므로 스턴이 다음 행동도 고정 시간 동안 지연합니다.
            if (bAutoBattle && ActionBlockedUntil.IsValidIndex(Index))
            {
                ActionBlockedUntil[Index] = FMath::Max(ActionBlockedUntil[Index], SimulationTime + StunSeconds);
                Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "AutoStunned", "스턴: 행동 지연");
            }
        }
        else if (Status == ProjectACombatTags::Status_Frozen)
        {
            // A blocked current action consumes the freeze; otherwise it reserves the next round.
            // 현재 행동을 막으면 빙결이 소모되고 막을 행동이 없으면 다음 라운드를 예약합니다.
            if (!TryBlockWaitingAction(Index, NSLOCTEXT("CombatRoundCoordinatorText", "StatusFreezeBlocked", "빙결: 이번 행동 차단"))) CombatStatusRules::ReserveNextRound(Entry.Statuses, Status);
        }
        else if (Status == ProjectACombatTags::Status_Confused)
        {
            CombatStatusRules::ReserveNextRound(Entry.Statuses, Status);
        }
        else
        {
            CombatStatusRules::AddValueStatus(Entry.Statuses, Status, Application.Value, StatusTuning);
        }
        UE_LOG(LogProjectA, Log, TEXT("[RoundStatus] Round=%d Time=%.2f Target=%d Status=%s Value=%d / 상태 부여"), View.RoundNumber, SimulationTime, Entry.UnitId, *Status.ToString(), Application.Value);
    }
    CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
}

void ACombatRoundCoordinator::ApplyStatusDamage(int32 Index, AUnitBase* Source, const FGameplayTag& Status, float Amount)
{
    if (!View.Units.IsValidIndex(Index) || !(Amount > 0.f)) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    AUnitBase* Unit = Entry.Unit;
    if (!IsValid(Unit) || !Unit->IsUnitAlive()) return;
    FGameplayTagContainer StatusTags;
    StatusTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
    StatusTags.AddTag(Status);
    if (Status == ProjectACombatTags::Status_Shocked) StatusTags.AddTag(ProjectACombatTags::Skill_Element_Lightning);
    // Status damage reuses the GAS damage effect; a missing source makes the unit its own instigator.
    // 상태 피해는 GAS 피해 효과를 재사용하며 원인자가 없으면 유닛 자신을 원인자로 사용합니다.
    if (!UCombatEffectLibrary::ApplyTaggedEffectToUnit(IsValid(Source) ? Source : Unit, Unit, UGE_Damage::StaticClass(), Amount, StatusTags)) return;
    Entry.HP = Unit->GetAttributeSet() ? Unit->GetAttributeSet()->GetHP() : 0.f;
    UE_LOG(LogProjectA, Log, TEXT("[RoundStatus] Round=%d Time=%.2f Target=%d Status=%s Damage=%.1f / 상태 피해"), View.RoundNumber, SimulationTime, Entry.UnitId, *Status.ToString(), Amount);
    if (Unit->IsUnitAlive()) return;
    if (!CombatRoundRules::IsTerminal(Entry.ActionPhase))
    {
        Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_8F480533", "사망으로 남은 행동 취소");
    }
    ClearStatuses(Index);
}

void ACombatRoundCoordinator::ApplyRoundEndStatuses()
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive())
        {
            ClearStatuses(Index);
            continue;
        }
        const TArray<CombatStatusRules::FRoundEndDamage> Damage = CombatStatusRules::TickRoundEnd(Entry.Statuses, StatusTuning);
        for (const CombatStatusRules::FRoundEndDamage& Tick : Damage) ApplyStatusDamage(Index, nullptr, Tick.Status, static_cast<float>(Tick.Amount));
        if (View.Units[Index].Unit && View.Units[Index].Unit->IsUnitAlive()) CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    }
}

void ACombatRoundCoordinator::PrepareStatusesForPlanning()
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        // Freeze wins over confusion in the same round, and that blocked round consumes both.
        // 같은 라운드에서는 빙결이 혼란보다 우선하며 차단된 라운드가 둘을 함께 소모합니다.
        if (CombatStatusRules::IsActiveThisRound(Entry.Statuses, ProjectACombatTags::Status_Frozen))
        {
            Entry.bReady = true;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "StatusFrozenRound", "빙결: 이번 라운드 행동 불가");
        }
        else if (CombatStatusRules::IsActiveThisRound(Entry.Statuses, ProjectACombatTags::Status_Confused))
        {
            Entry.Command = ChooseConfusedCommand(Index);
            Entry.bReady = true;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "StatusConfusedRound", "혼란: 무작위 행동 고정");
        }
    }
}

void ACombatRoundCoordinator::ClearStatuses(int32 Index)
{
    if (!View.Units.IsValidIndex(Index)) return;
    View.Units[Index].Statuses.Reset();
    CombatStatusRules::SyncOwnedTags(View.Units[Index].Unit, View.Units[Index].Statuses);
}

FCombatRoundCommand ACombatRoundCoordinator::ChooseConfusedCommand(int32 Index) const
{
    FCombatRoundCommand Idle = View.Units[Index].Command;
    Idle.SkillId = NAME_None;
    // Build the planning state once so every candidate in this selection sees the same snapshot.
    // 이번 선택의 모든 후보가 같은 스냅샷을 보도록 계획 상태를 한 번만 만듭니다.
    const CombatPlanValidation::FState State = BuildPlanningState();
    const TArray<FCombatRoundCommand> Candidates = CombatAIPlanning::CollectCommands(View, State, Index, [this, &State](const FCombatRoundCommand& Command)
    {
        // Confusion never spends items; existing validation keeps targets on the skill's own side rules.
        // 혼란은 아이템을 쓰지 않으며 기존 검증이 스킬의 대상 진영 규칙을 유지합니다.
        const FCombatRoundSkill* Skill = FindSkill(Command.SkillId);
        FText Error;
        return Skill && !RunRecoveryRules::IsConsumable(*Skill) && ValidateCommand(State, Command, Error);
    });
    if (Candidates.IsEmpty()) return Idle;
    // Seed from the combat, round and unit so the server choice is reproducible.
    // 전투·라운드·유닛으로 시드를 만들어 서버 선택을 재현할 수 있게 합니다.
    const uint32 Seed = HashCombine(HashCombine(GetTypeHash(View.CombatId), GetTypeHash(View.RoundNumber)), GetTypeHash(View.Units[Index].UnitId));
    FRandomStream Stream(static_cast<int32>(Seed));
    return Candidates[Stream.RandRange(0, Candidates.Num() - 1)];
}

void ACombatRoundCoordinator::HandleProjectileResolved(ACombatRoundProjectile* Projectile)
{
    if (bCleaningUp) return;
    Projectiles.Remove(Projectile);
}

void ACombatRoundCoordinator::HandleEffectResolved(ACombatSkillEffectActor* Effect)
{
    if (!bCleaningUp) ActiveEffects.Remove(Effect);
}

void ACombatRoundCoordinator::ClearActiveEffects()
{
    const TArray<TObjectPtr<ACombatSkillEffectActor>> Pending = MoveTemp(ActiveEffects);
    ActiveEffects.Reset();
    for (ACombatSkillEffectActor* Effect : Pending)
    {
        if (!IsValid(Effect)) continue;
        Effect->OnImpact.RemoveAll(this);
        Effect->OnResolved.RemoveAll(this);
        Effect->Destroy();
    }
}

void ACombatRoundCoordinator::ClearProjectiles()
{
    const TArray<TObjectPtr<ACombatRoundProjectile>> Pending = MoveTemp(Projectiles);
    Projectiles.Reset();
    for (ACombatRoundProjectile* Projectile : Pending)
    {
        if (!IsValid(Projectile)) continue;
        // Unbind before destroying so EndPlay resolution cannot apply damage or re-enter the coordinator.
        // 파괴 전에 바인딩을 해제하여 EndPlay 처리가 피해를 주거나 코디네이터에 재진입하지 않게 합니다.
        Projectile->OnImpact.RemoveAll(this);
        Projectile->OnResolved.RemoveAll(this);
        Projectile->Destroy();
    }
}

void ACombatRoundCoordinator::FinishRoundIfSettled()
{
    if (View.Phase != ECombatRoundPhase::Resolving || !Projectiles.IsEmpty() || !ActiveEffects.IsEmpty()) return;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (!CombatRoundRules::IsTerminal(Entry.ActionPhase)) return;
    }
    // Burn and poison resolve once after every action and projectile settles, before the result check; auto battle uses status pulses instead.
    // 화상과 중독은 모든 행동과 투사체가 정리된 뒤 결과 판정 전에 한 번 처리하며 자동 전투는 상태 펄스를 대신 사용합니다.
    if (!bAutoBattle) ApplyRoundEndStatuses();
    bool bPlayersAlive = false;
    bool bEnemiesAlive = false;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        if (Entry.bEnemy) bEnemiesAlive = true;
        else bPlayersAlive = true;
    }
    if (bPlayersAlive && bEnemiesAlive)
    {
        // Auto battle keeps one continuous resolution while both teams live; idle units wait for cooldowns.
        // 자동 전투는 양 팀이 살아 있는 동안 하나의 연속 해결을 유지하며 대기 유닛은 쿨타임을 기다립니다.
        // A debug stop waits for every action to settle, then reopens round planning.
        // 디버그 정지는 모든 행동이 정리되길 기다린 뒤 라운드 계획을 다시 엽니다.
        if (bAutoBattle && bDebugAutoStopRequested)
        {
            bAutoBattle = false;
            bDebugAutoStopRequested = false;
        }
        if (!bAutoBattle) BeginPlanning();
        return;
    }
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        UCombatEffectLibrary::ClearRoundShield(View.Units[Index].Unit);
        ClearStatuses(Index);
    }
    View.Phase = ECombatRoundPhase::Finished;
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_6DC2E7F3", "패배");
    ECombatResult Result = ECombatResult::Defeat;
    if (bPlayersAlive)
    {
        View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_C9E21894", "승리");
        Result = ECombatResult::Victory;
    }
    PublishState();
    OnCombatFinished.Broadcast(Result);
}
