#include "Combat/Round/CombatRoundCoordinator.h"
#include "Game/Run/RunItemHitRules.h"
#include "Combat/Audio/CombatAudio.h"
#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "ProjectA.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatConsumableRules.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "GAS/CombatGameplayTags.h"
#include "Animation/AnimMontage.h"
#include "Combat/CombatManager.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunSkillBalance.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunDragonTrial.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/CharacterAppearanceComponent.h"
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
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Unit/UnitBase.h"

namespace
{
    constexpr float RoundStep = 0.01f;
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
    DOREPLIFETIME(ACombatRoundCoordinator, bAutoBattle);
    DOREPLIFETIME(ACombatRoundCoordinator, bDebugAutoStopRequested);
    DOREPLIFETIME(ACombatRoundCoordinator, AutoBattleStartTime);
    DOREPLIFETIME(ACombatRoundCoordinator, Arena);
    DOREPLIFETIME(ACombatRoundCoordinator, LiveUnits);
    DOREPLIFETIME(ACombatRoundCoordinator, LiveTotals);
}

const FCombatRoundSkill* ACombatRoundCoordinator::FindSkill(FName SkillId, int32 UnitId) const
{
    return CombatSkillVariants::Find(Skills, SkillId, UnitId);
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
    // Classify the configured unarmed asset and the basic weapon strikes without relying on their names or loadout order, so AI uses them only after every other skill.
    // 이름이나 장착 목록 순서 대신 설정된 비무장 스킬과 기본 무기 타격 에셋으로 대체 행동을 분류해 AI가 다른 스킬을 모두 검토한 뒤에만 사용하게 합니다.
    const FSoftObjectPath DefinitionPath(Definition);
    if (DefinitionPath == UnarmedSkillPath || GetDefault<UEquipmentCombatRules>()->BasicWeaponAttacks.Contains(DefinitionPath)) OutSkill.EffectTags.AddTag(ProjectACombatTags::Skill_AI_Fallback);
    return true;
}

bool ACombatRoundCoordinator::ResolveDebugSessionSkill(USkillDefinitionDataAsset* Definition, FCombatRoundSkill& OutSkill, FText& OutError) const
{
    const float DefaultCooldown = FMath::Clamp(GetDefault<UProjectAAutoBattleSettings>()->DefaultSkillCooldownSeconds, 0.1f, 60.f);
    if (!ResolveSessionSkill(Definition, nullptr, DefaultCooldown, GetDefault<UPartyDefinitionDataAsset>()->UnarmedStartingSkill.ToSoftObjectPath(), OutSkill, OutError)) return false;
    if (const UCombatSoundSet* Sounds = UCombatAudioSubsystem::GetSounds(GetWorld())) Sounds->Prepare(OutSkill);
    return true;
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
            Skill.Power = 0.f;
            return Skill;
        }();
        return &Idle;
    }
    return FindSkill(Command.SkillId, Command.UnitId);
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
    StatusDamageIntervalSeconds = AutoSettings->GetStatusDamageIntervalSeconds();
    StatusPulseSeconds = AutoSettings->GetStatusPulseSeconds();
    StunSeconds = AutoSettings->GetStunSeconds();
    IntroSeconds = FMath::Clamp(AutoSettings->IntroSeconds, 0.f, 10.f);
    const float DefaultCooldown = FMath::Clamp(AutoSettings->DefaultSkillCooldownSeconds, 0.1f, 60.f);
    View.CombatId = InManager->GetCombatInstanceId();
    URunStateSubsystem* Run = !ACombatDebugGameMode::IsDebugWorld(GetWorld()) && GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const UPartyDefinitionDataAsset* AIPartyDefinition = Run && Run->PartyDefinition ? Run->PartyDefinition.Get() : GetDefault<UPartyDefinitionDataAsset>();
    const FSoftObjectPath UnarmedSkillPath = AIPartyDefinition->UnarmedStartingSkill.ToSoftObjectPath();
    const bool bRestoring = Run && Run->GetPhase() == ERunPhase::Combat && Run->HasCombatCheckpoint();
    CollectParticipants(InManager);
    int32 PveEnemies = 0;
    for (AUnitBase* Unit : InManager->GetRegisteredUnits())
    {
        if (!IsValid(Unit)
            || !Unit->GetAttributeSet()
            || (!Unit->IsUnitAlive() && !bRestoring))
        {
            OutError = FText::FromString(TEXT("유닛의 시작 상태가 올바르지 않습니다."));
            return false;
        }
        const bool bEnemy = Unit->GetTeam() == ETeam::Enemy;
        const ACombatGridTile* Tile = Unit->GetCurrentTile();
        if (bEnemy && Arena->UsesWorldPveEnemies())
        {
            if (Tile || ++PveEnemies > CombatRoundRules::MaxPveEnemies)
            {
                OutError = FText::FromString(TEXT("PvE 적의 시작 위치 또는 편성 수가 올바르지 않습니다."));
                return false;
            }
        }
        else if (Unit->IsUnitAlive() && (!Tile
            || Arena->Grid->GetTileAtCoord(Tile->GridCoord) != Tile
            || Tile->GetOccupyingUnit() != Unit
            || !CombatRoundRules::IsOwnTerritory(bEnemy, Tile->GridCoord)))
        {
            OutError = FText::FromString(TEXT("유닛의 시작 칸과 진영이 일치하지 않습니다."));
            return false;
        }
        CombatStatusRules::SyncOwnedTags(Unit, {});
        // Both fresh and restored combat use the owner's saved stacks, never the opposing snapshot's loadout.
        // 새 전투와 이어하기 모두 소유자의 저장된 중첩만 사용하며 상대 스냅샷에는 부여하지 않습니다.
        const int32 FireStacks = Run && !bEnemy ? Run->GetTargetRunState().HotSpringStacks(InManager->GetCharacterId(Unit)) : 0;
        Unit->GetAbilitySystemComponent()->SetLooseGameplayTagCount(ProjectACombatTags::Buff_HotSpring, FireStacks);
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
            // A checkpoint supplies its own count, which may include arrows recovered during combat.
            // 전투 중 회수한 화살까지 포함한 체크포인트 잔탄은 화살통 용량을 기준으로 검증합니다.
            if (Item) Entry.Ammo = FMath::Clamp(bRestoring ? Item->AmmoCapacity : Item->GetRemainingAmmo(), 0, CombatRoundRules::MaximumAmmo);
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
    EnemyAttack = {};
    EnemyHitStatuses.Reset();
    if (Run && PveEnemies > 0)
    {
        const FRunTargetState& Target = Run->GetTargetRunState();
        const int32 CombatIndex = Run->GetCompletedNodes().Num();
        EnemyAttack = RunPveDifficulty::GetAttackTuning(Target, CombatIndex, PveEnemies);
        if (!RunCompanions::IsTrial(Target, CombatIndex)) EnemyHitStatuses = RunLevelDesign::GetTownEnemyStatuses(Target, CombatIndex, RunPveDifficulty::GetSelectedTag(Target, CombatIndex));
        else RunDragonTrial::AddStatuses(Target, CombatIndex, EnemyHitStatuses);
    }
    const int32 Limit = Arena->UsesWorldPveEnemies() ? CombatRoundRules::MaxPveUnits : CombatRoundRules::MaxCombatUnits;
    if (View.Units.Num() < 2 || View.Units.Num() > Limit)
    {
        OutError = FText::FromString(FString::Printf(TEXT("전투 유닛은 양 진영 합계 2~%d명이어야 합니다."), Limit));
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
    if (const UCombatSoundSet* Sounds = UCombatAudioSubsystem::GetSounds(GetWorld()))
    {
        for (FCombatRoundSkill& Skill : Skills) Sounds->Prepare(Skill);
    }
    if (!CombatSkillPresentation::Prepare(GetWorld(), Skills, PreparedSkillVisualAssets, OutError)) return false;
    CombatReport = FCombatReport();
    CombatReport.CombatId = View.CombatId;
    PublishedReportEvents = INDEX_NONE;
    CombatReport.bAutoBattle = bAutoBattle;
    CombatReport.Units.Reserve(View.Units.Num());
    for (int32 Index = 0; Index < View.Units.Num(); ++Index) RegisterReportUnit(Index);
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
    TSet<FSoftObjectPath> Replaced;
    if (Unit->CharacterEquipment && !RunWeaponActives::Append(Unit->CharacterEquipment->GetEquipment(), Entry, Skills, Replaced, OutError, Unit->GetTownEffects())) return false;
    if (!Replaced.IsEmpty()) Replaced.Add(UnarmedSkillPath);
    for (USkillDefinitionDataAsset* Definition : Unit->GetEquippedSkillDataAssets())
    {
        if (!IsValid(Definition) || Replaced.Contains(FSoftObjectPath(Definition))) continue;
        FCombatRoundSkill Skill;
        if (!ResolveSessionSkill(Definition, Run, DefaultCooldown, UnarmedSkillPath, Skill, OutError)) return false;
        // Each punch of the sequence deals its own share of the bare-hand damage.
        // 연타의 주먹마다 맨손 피해의 일정 비율씩 피해를 줍니다.
        if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Town_Fist)) Skill.Variant.PowerScale = RunTownEffects::Combine(Unit->GetTownEffects()).SkillPower;
        if (!FindSkill(Skill.SkillId)) Skills.Add(Skill);
        if (!Entry.SkillIds.Contains(Skill.SkillId) && Unit->CharacterEquipment
            && CombatSkillVariants::Resolve(Skill, FSoftObjectPath(Definition), Unit->CharacterEquipment->GetEquipment(), Entry.UnitId)) Skills.Add(Skill);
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
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        UCombatEffectLibrary::ClearRoundShield(Entry.Unit);
        CombatStatusRules::SyncOwnedTags(Entry.Unit, {});
        if (IsValid(Entry.Unit))
        {
            Entry.Unit->GetAbilitySystemComponent()->SetLooseGameplayTagCount(ProjectACombatTags::Buff_HotSpring, 0);
            UAS_Unit* Attributes = Entry.Unit->GetAttributeSet();
            if (Attributes && Attributes->OnLethalDamage.IsBoundToObject(this)) Attributes->OnLethalDamage.Unbind();
            if (Attributes && Attributes->OnHealingResolved.IsBoundToObject(this)) Attributes->OnHealingResolved.Unbind();
            if (Attributes && Attributes->OnShieldAbsorbed.IsBoundToObject(this)) Attributes->OnShieldAbsorbed.Unbind();
            if (Attributes && Attributes->OnShieldGranted.IsBoundToObject(this)) Attributes->OnShieldGranted.Unbind();
            if (Attributes && Attributes->BeforeShieldGranted.IsBoundToObject(this)) Attributes->BeforeShieldGranted.Unbind();
            if (Attributes && Attributes->OnCombatEffectResolved.IsBoundToObject(this)) Attributes->OnCombatEffectResolved.Unbind();
            Entry.Unit->SetRoundCastMontage(nullptr);
            Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
            Entry.Unit->ForceNetUpdate();
        }
    }
    ClearProjectiles();
    MiddleEvents.Cleanup();
    Companions.Cleanup(*this);
    Inn.Diners.Reset();
    EarlyEvents = FCombatEarlyEvents();
    FairEvents = FCombatFairEvents();
    View.Units.Reset();
    Actions.Reset();
    Knockbacks.Reset();
    PreparedSkillVisualAssets.Reset();
}

void ACombatRoundCoordinator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (HasAuthority()) CleanupUnits();
    Super::EndPlay(EndPlayReason);
}

void ACombatRoundCoordinator::PublishState(bool bNotifyUnchanged)
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        Entry.HP = 0.f;
        if (IsValid(Entry.Unit) && Entry.Unit->GetAttributeSet()) Entry.HP = Entry.Unit->GetAttributeSet()->GetHP();
        Entry.bSkillImpactSettled = false;
        Entry.bAwaitingSkillImpact = false;
        Entry.SkillCooldowns.Reset();
        Entry.SealSeconds = IsTownSealed(Index) ? FMath::CeilToInt32(TownStates[Index].SealUntil - SimulationTime) : 0;
        Entry.ShadowSeconds = Companions.Countdown(Entry, SimulationTime);
        Entry.bStunned = bAutoBattle
            && Entry.SealSeconds == 0
            && ActionBlockedUntil.IsValidIndex(Index)
            && SimulationTime < ActionBlockedUntil[Index];
        if (bAutoBattle && Charges.IsValidIndex(Index))
        {
            // Seconds each skill still needs to charge.
            // 스킬마다 충전에 남은 초입니다.
            for (const FName SkillId : Entry.SkillIds)
            {
                const FCombatRoundSkill* Skill = FindSkill(SkillId, Entry.UnitId);
                Entry.SkillCooldowns.Add(Skill ? static_cast<float>(FMath::Max(0.0, GetRemainingCharge(Index, *Skill))) : 0.f);
            }
        }
        if (Actions.IsValidIndex(Index))
        {
            const FActionRuntime& Action = Actions[Index];
            const FCombatRoundSkill* Skill = FindCommandSkill(Entry.Command);
            const bool bTracksImpact = Skill && (Skill->Kind == ECombatRoundSkillKind::Projectile || Skill->Kind == ECombatRoundSkillKind::GroundAttack);
            Entry.bSkillImpactSettled = bTracksImpact && (Action.bHasSkillImpact || (Action.bReleased && Action.PendingSkillImpacts == 0));
            Entry.bAwaitingSkillImpact = bTracksImpact && Action.PendingSkillImpacts > 0 && !Entry.bSkillImpactSettled;
        }
    }
    View.ElapsedSeconds = static_cast<float>(SimulationTime);
    View.PendingProjectiles = Projectiles.Num();
    View.PendingEffects = ActiveEffects.Num();
    PublishLiveReport();
    // Push immediately only when gameplay-visible state changed; elapsed time alone follows the regular net frequency.
    // 게임에 보이는 상태가 바뀐 경우에만 즉시 전송하며 경과 시간만 바뀌면 일반 네트워크 주기를 따릅니다.
    uint32 Signature = HashCombine(GetTypeHash(View.CombatId), HashCombine(GetTypeHash(View.RoundNumber), GetTypeHash(View.PlanRevision)));
    Signature = HashCombine(Signature, HashCombine(GetTypeHash(static_cast<uint8>(View.Phase)), HashCombine(GetTypeHash(View.PendingProjectiles), GetTypeHash(View.PendingEffects))));
    Signature = HashCombine(Signature, GetTypeHash(View.Message.ToString()));
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        Signature = HashCombine(Signature, HashCombine(GetTypeHash(static_cast<uint8>(Entry.ActionPhase)), HashCombine(GetTypeHash(Entry.HP), GetTypeHash(Entry.bReady))));
        Signature = HashCombine(Signature, GetTypeHash(Entry.bStunned));
        for (const FCombatStatusEntry& Status : Entry.Statuses) Signature = HashCombine(Signature, HashCombine(GetTypeHash(Status.Status), HashCombine(GetTypeHash(Status.Value), GetTypeHash(Status.RemainingRounds))));
    }
    const bool bChanged = Signature != PublishedSignature;
    if (bChanged)
    {
        PublishedSignature = Signature;
        ForceNetUpdate();
    }
    if (bChanged || bNotifyUnchanged) OnRoundStateChanged.Broadcast();
}

void ACombatRoundCoordinator::PublishLiveReport()
{
    // Copy the running totals only after a new effect or unit was recorded, so an idle frame neither walks the report nor sends anything.
    // 새 효과나 유닛이 기록된 뒤에만 누적 합계를 복사하여 변화 없는 프레임에는 기록을 순회하지도 전송하지도 않습니다.
    if (PublishedReportEvents == CombatReport.TotalEvents && LiveUnits.Num() == CombatReport.Units.Num()) return;
    PublishedReportEvents = CombatReport.TotalEvents;
    LiveUnits = CombatReport.Units;
    LiveTotals = CombatReport.Totals();
}

int32 ACombatRoundCoordinator::FindNearestEnemy(int32 SourceIndex, FName SkillId) const
{
    const CombatPlanValidation::FState State = BuildPlanningState();
    return CombatAIPlanning::FindNearestEnemy(View, SourceIndex, [this, &State, SourceIndex, SkillId](const FCombatRoundUnitView& Candidate)
    {
        return !IsTownHidden(FindUnitIndex(Candidate.UnitId)) && (SkillId.IsNone() || IsValidUnitTarget(State, View.Units[SourceIndex].UnitId, SkillId, Candidate.UnitId));
    });
}

void ACombatRoundCoordinator::BeginPlanning()
{
    CombatManager->RefreshTileProtectedByFront();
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
        if (Entry.OwnerSlot != 0
            || !IsValid(Entry.Unit)
            || !Entry.Unit->IsUnitAlive()) continue;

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
    TRACE_CPUPROFILER_EVENT_SCOPE(ProjectA_PlanningCheckpoint);
    // Split capture from commit; commit minus the Run save log is state publication and UI refresh.
    // 수집과 확정을 나눠 측정하며, 확정에서 Run 저장 로그를 뺀 값이 상태 게시와 UI 갱신 시간입니다.
    const double Started = FPlatformTime::Seconds();
    FCombatCheckpointData Checkpoint;
    const bool bCaptured = CapturePlanningCheckpoint(Checkpoint, OutError);
    const double Captured = FPlatformTime::Seconds();
    const bool bConfirmAutoStart = bAutoBattle && GetNetMode() == NM_Standalone
        && Run->HasCombatCheckpoint() && !Run->IsManagedRun();
    const bool bCommitted = bCaptured && Run->CommitCombatCheckpoint(Checkpoint, OutError, bConfirmAutoStart);
    UE_LOG(LogProjectA, Log, TEXT("[Perf] Planning checkpoint Capture=%.1fms Commit=%.1fms Saved=%d / 준비 체크포인트 저장 시간"), (Captured - Started) * 1000.0, (FPlatformTime::Seconds() - Captured) * 1000.0, bCommitted ? 1 : 0);
    return bCommitted;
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
    if (View.Phase != ECombatRoundPhase::Planning)
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_A5EFB2B8", "계획 단계에서만 행동을 선택할 수 있습니다.");
        return false;
    }
    return ValidateCommand(Command, OutError);
}

bool ACombatRoundCoordinator::CanChangeReady(const FCombatRoundUnitView& Entry)
{
    return Entry.OwnerSlot > 0
        && IsValid(Entry.Unit)
        && Entry.Unit->IsUnitAlive();
}

bool ACombatRoundCoordinator::HasOwnerReady(int32 OwnerSlot) const
{
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (Entry.OwnerSlot == OwnerSlot && Entry.bReady
            && CanChangeReady(Entry)) return true;
    }
    return false;
}

void ACombatRoundCoordinator::SetOwnerReady(int32 OwnerSlot, bool bReady)
{
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        if (Entry.OwnerSlot == OwnerSlot && CanChangeReady(Entry)) Entry.bReady = bReady;
    }
}

bool ACombatRoundCoordinator::AreLivingUnitsReady() const
{
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (!Entry.bReady && IsValid(Entry.Unit)
            && Entry.Unit->IsUnitAlive()) return false;
    }
    return true;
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

bool ACombatRoundCoordinator::IsValidUnitTarget(int32 SourceUnitId, FName SkillId, int32 TargetUnitId) const
{
    return IsValidUnitTarget(BuildPlanningState(), SourceUnitId, SkillId, TargetUnitId);
}

bool ACombatRoundCoordinator::IsValidUnitTarget(const CombatPlanValidation::FState& State, int32 SourceUnitId, FName SkillId, int32 TargetUnitId, float SupportStep, bool bIgnoreRange) const
{
    const int32 SourceIndex = FindUnitIndex(SourceUnitId);
    const int32 TargetIndex = FindUnitIndex(TargetUnitId);
    const FCombatRoundSkill* Skill = State.Skills.IsEmpty() ? FindSkill(SkillId, SourceUnitId) : CombatSkillVariants::Find(State.Skills, SkillId, SourceUnitId);
    if (!View.Units.IsValidIndex(SourceIndex) || !View.Units.IsValidIndex(TargetIndex) || !Skill) return false;
    if (!CombatRoundRules::UsesUnitTarget(*Skill)) return false;
    const FCombatRoundUnitView& Source = View.Units[SourceIndex];
    const FCombatRoundUnitView& Target = View.Units[TargetIndex];
    if (!IsValid(Source.Unit) || !IsValid(Target.Unit) || !Source.Unit->IsUnitAlive() || !Target.Unit->IsUnitAlive()) return false;
    if (!(Source.HP > 0.f) || !(Target.HP > 0.f) || !Source.SkillIds.Contains(SkillId)) return false;
    if (Source.bEnemy != Target.bEnemy && IsTownHidden(TargetIndex)) return false;
    if (RunRecoveryRules::IsConsumable(*Skill)) return CombatConsumableRules::CanUse(Source.Unit, Target.Unit, *Skill, Source.OwnerSlot > 0 && !Source.bEnemy);
    if (CombatPlanValidation::IsTargetProtectedByFront(State, SourceUnitId, *Skill, TargetUnitId)) return false;
    if (!CombatSkillExecution::IsValidEffectTarget(Source.Unit, Target.Unit, *Skill)) return false;
    if (bIgnoreRange)
    {
        // Check every target condition as if the unit had already walked into range; the geometry is tested on arrival.
        // 이미 사거리 안까지 걸어간 것으로 보고 대상 조건만 검사하며 판정 형태는 도착한 뒤 검사합니다.
        FCombatRoundSkill Preview = *Skill;
        Preview.Approach = ECombatRoundApproach::Unit;
        return RunWeaponActives::MeetsTargetRule(View, SourceIndex, TargetIndex, Preview);
    }
    if (SupportStep > 0.f
        && Skill->TargetRule == ESkillTargetRule::AllyUnit
        && !CombatItemPassives::IsAttack(*Skill)
        && SourceIndex != TargetIndex
        && CombatItemPassives::Fraction(Target) < 1.f
        && FVector::DistSquared2D(Source.Unit->GetActorLocation(), Target.Unit->GetActorLocation()) > FMath::Square(Skill->HitRange))
    {
        FCombatRoundSkill Preview = *Skill;
        Preview.HitRange += SupportStep;
        return CombatSkillVariants::MeetsTargetRule(View, SourceIndex, TargetIndex, Preview);
    }
    return CombatSkillVariants::MeetsTargetRule(View, SourceIndex, TargetIndex, *Skill);
}

CombatPlanValidation::FState ACombatRoundCoordinator::BuildPlanningState(bool bCopySkills) const
{
    CombatPlanValidation::FState State;
    // Synchronous queries share the coordinator's skills. Cost adjustments require a private copy.
    // 동기 조회는 조정자의 스킬을 공유하고 비용을 보정할 때만 별도 사본을 만듭니다.
    if (bCopySkills) State.Skills = Skills;
    else State.LiveSkills = &Skills;
    State.Units.Reserve(View.Units.Num());
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        CombatPlanValidation::FUnit& Unit = State.Units.AddDefaulted_GetRef();
        Unit.UnitId = Entry.UnitId;
        Unit.bAlive = IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive();
        Unit.bEnemy = Entry.bEnemy;
        Unit.MP = Unit.bAlive ? Entry.Unit->GetCurrentMP() : 0;
        Unit.Ammo = Entry.Ammo;
        if (bAutoBattle && Unit.bAlive
            && Entry.Unit->GetAttributeSet())
        {
            Unit.CurrentHP = Entry.Unit->GetAttributeSet()->GetHP();
            Unit.MaximumHP = Entry.Unit->GetAttributeSet()->GetMaxHP();
        }
        if (Unit.bAlive) Unit.Location = Entry.Unit->GetActorLocation();
        Unit.SkillIds = Entry.SkillIds;
        Unit.Command = Entry.Command;
    }
    return State;
}

bool ACombatRoundCoordinator::ValidateCommand(const FCombatRoundCommand& Command, FText& OutError) const
{
    return ValidateCommand(BuildPlanningState(), Command, OutError);
}

bool ACombatRoundCoordinator::ValidateCommand(const CombatPlanValidation::FState& State, const FCombatRoundCommand& Command, FText& OutError, float SupportStep, bool bIgnoreRange) const
{
    if (!CombatPlanValidation::ValidateCommand(State, Command, OutError)) return false;
    const int32 Index = FindUnitIndex(Command.UnitId);
    const FCombatRoundSkill* Skill = FindCommandSkill(Command);
    if (!CombatSkillExecution::CanUseSkill(View.Units[Index].Unit, *Skill))
    {
        OutError = NSLOCTEXT("CombatRoundCoordinatorText", "M_A6620634", "스킬 발동 태그 조건을 만족하지 않습니다.");
        return false;
    }
    if (!CombatRoundRules::UsesUnitTarget(*Skill))
    {
        if (Skill->Kind == ECombatRoundSkillKind::Wait || Command.TargetUnitId == INDEX_NONE) return true;
        const int32 Anchor = FindUnitIndex(Command.TargetUnitId);
        if (View.Units.IsValidIndex(Anchor) && CombatSkillExecution::IsValidEffectTarget(View.Units[Index].Unit, View.Units[Anchor].Unit, *Skill)) return true;
        OutError = FText::FromString(TEXT("지면 공격을 조준할 대상이 유효하지 않습니다."));
        return false;
    }
    if (!IsValidUnitTarget(State, Command.UnitId, Command.SkillId, Command.TargetUnitId, SupportStep, bIgnoreRange))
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
    const int32 OwnerSlot = GetParticipantSlot(Controller);
    const bool bWasReady = HasOwnerReady(OwnerSlot);
    View.Units[Index].Command = Command;
    View.Units[Index].Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_76C51C91", "계획 적용됨");
    SetOwnerReady(OwnerSlot, false);
    ++View.PlanRevision;
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "M_6C13C7E3", "계획이 변경되어 자신의 준비만 해제되었습니다.");
    return CommitPlanEdit(Controller, PreviousView, bWasReady, OutError);
}

bool ACombatRoundCoordinator::SetParticipantReady(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, bool bReady, FText& OutError)
{
    if (!ValidateRequest(Controller, CombatId, RoundNumber, Revision, OutError)) return false;
    const int32 Slot = GetParticipantSlot(Controller);
    if (bReady)
    {
        for (const FCombatRoundUnitView& Entry : View.Units)
        {
            if (Entry.OwnerSlot != Slot || !CanChangeReady(Entry)) continue;
            if (!CanPlanCommand(Entry.Command, OutError)) return false;
        }
    }
    const FCombatRoundView PreviousView = View;
    const bool bWasReady = HasOwnerReady(Slot);
    SetOwnerReady(Slot, bReady);
    ++View.PlanRevision;
    // The full ready boundary is persisted by LockPlans; partial readiness stays in memory.
    // 전체 준비 경계는 LockPlans가 저장하며 일부 준비는 메모리에만 둡니다.
    if (!AreLivingUnitsReady()) return CommitPlanEdit(Controller, PreviousView, bWasReady && !bReady, OutError);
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

bool ACombatRoundCoordinator::LockPlans(FText& OutError)
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        const FCombatRoundUnitView& Entry = View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        if (!ValidateCommand(Entry.Command, OutError)) return false;
    }

    // Persist the complete ready boundary before charging costs or executing any attack.
    // 비용 차감이나 공격 실행 전에 준비 완료 경계 전체를 저장합니다.
    if (!PersistPlanningCheckpoint(OutError)) return false;
    bHumanReadyPersisted = true;

    // Consume MP only after all plans pass validation.
    // 모든 행동 검증을 통과한 뒤 MP를 차감합니다.
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        const FCombatRoundSkill& Skill = *FindCommandSkill(Entry.Command);
        if (Skill.MPCost > 0) Entry.Unit->ConsumeMP(Skill.MPCost);
        Entry.ActionPhase = ECombatRoundActionPhase::Waiting;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_151C2CF9", "행동 실행 대기");
    }
    View.Phase = ECombatRoundPhase::Resolving;
    Accumulator = 0.0;
    SimulationTime = 0.0;
    MontageClock = 0.0;
    if (bAutoBattle) ResetAutoBattleRuntime();
    BeginActionResolution();

    return true;
}

void ACombatRoundCoordinator::BeginActionResolution()
{
    if (!IsValid(Arena))
    {
        SuspendRound();
        return;
    }
    // Only hide formation tiles once the opening checkpoint succeeds. Keep the saved placements for recovery.
    // 시작 체크포인트 저장에 성공한 뒤에만 배치 칸을 숨기고 복구용 시작 위치는 보존합니다.
    if (IsValid(Arena->Grid) && Arena->Grid->IsGridActive()) Arena->Grid->SetGridActive(false);
    // Every surviving attack captures its starting location and starts the original speed clock at zero.
    // 모든 생존 공격은 시작 위치를 캡처하고 기존 속도 시계를 0에서 시작합니다.
    for (int32 Index = 0; Index < View.Units.Num(); ++Index) PrepareActionRuntime(Index);
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "PlansLockedResolve", "계획 잠금 완료. 속도차에 따라 행동을 실행합니다.");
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
    // Fix this action's time scale at its start; a later speed change applies from the next action. Manual rounds keep 1.
    // 이 행동의 시간 배율을 시작 시점에 고정하며 이후 속도 변화는 다음 행동부터 반영합니다. 수동 라운드는 1을 유지합니다.
    Entry.ActionTimeScale = bAutoBattle ? CombatRoundRules::SkillTimeScale(Entry.Speed) / GetTownActionSpeed(Index) : 1.f;
    Action.OriginalLocation = Entry.Unit->GetActorLocation();
    Action.EffectiveTargetUnitId = Entry.Command.TargetUnitId;
    const int32 TargetIndex = FindUnitIndex(Entry.Command.TargetUnitId);
    Action.AimLocation = Action.OriginalLocation;
    // Capture the unit's current position or the validated manual aim at action start.
    // 행동 시작 시 대상의 현재 위치 또는 검증된 수동 조준점을 저장합니다.
    if (View.Units.IsValidIndex(TargetIndex) && IsValid(View.Units[TargetIndex].Unit)) Action.AimLocation = View.Units[TargetIndex].Unit->GetActorLocation();
    else if (Entry.Command.bHasTargetLocation) Action.AimLocation = Entry.Command.TargetLocation;
    if (bAutoBattle && Skill.Variant.UnitId == Entry.UnitId)
    {
        Action.PreparedVariant = Skill;
        CombatSkillVariants::Prepare(VariantStates.FindOrAdd(Entry.UnitId), View, Index, *Action.PreparedVariant, Action.EffectiveTargetUnitId, Action.AimLocation, SimulationTime);
        RunWeaponActives::PrepareCast(View, Index, *Action.PreparedVariant, Action.EffectiveTargetUnitId, Action.AimLocation);
        if (Passives.IsValidIndex(Index)) CombatItemPassives::FocusBolt(Passives[Index], *Action.PreparedVariant);
        TriggerMonsterRules(RunItemHitRules::EEvent::Cast, Index, TargetIndex, FGameplayTag(), 0, &*Action.PreparedVariant);
        for (int32 Other = 0; Other < Passives.Num(); ++Other)
        {
            if (Passives[Other].bTracksEnemyCast && View.Units[Other].bEnemy != Entry.bEnemy)
            {
                TriggerMonsterRules(RunItemHitRules::EEvent::EnemyCast, Other, Index, FGameplayTag(), 0, &*Action.PreparedVariant);
            }
        }
    }
    if (bAutoBattle && Inn.Plans(Index)
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee))
    {
        if (!Action.PreparedVariant.IsSet()) Action.PreparedVariant = Skill;
        Inn.Prepare(Index, *Action.PreparedVariant, true);
    }
    if (bAutoBattle && MiddleEvents.Has(Index, TEXT("Reach")))
    {
        if (!Action.PreparedVariant.IsSet()) Action.PreparedVariant = Skill;
        MiddleEvents.ModifyRange(Index, *Action.PreparedVariant);
    }
    if (FairEvents.Eclipse())
    {
        if (!Action.PreparedVariant.IsSet()) Action.PreparedVariant = Skill;
        FairEvents.Prepare(*Action.PreparedVariant);
    }
    Entry.ActionPhase = ECombatRoundActionPhase::Waiting;
    Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_5CD5934E", "시작 대기");
    // Count one use of the skill as its action starts; hits are counted when they land.
    // 행동을 시작할 때 스킬 사용 1회를 세며 적중은 실제로 맞을 때 셉니다.
    if (Skill.Kind != ECombatRoundSkillKind::Wait) CombatReport.RecordUse(Index, Skill.SkillId, Skill.Name.ToString());
    if (Skill.Kind != ECombatRoundSkillKind::Wait && Entry.Unit->CharacterEquipment
        && CombatReport.Units.IsValidIndex(Index))
    {
        static const auto Engine = FGameplayTag::RequestGameplayTag(TEXT("Item.Upgrade.Engine"));
        const auto& Gear = Entry.Unit->CharacterEquipment->GetEquipment();
        if (Gear.ContainsByPredicate([](const auto& Piece) { return Piece.ItemTags.HasTagExact(Engine); }))
        {
            auto& Unit = CombatReport.Units[Index];
            if (Unit.AdvanceEngine())
            {
                if (!Action.PreparedVariant.IsSet()) Action.PreparedVariant = Skill;
                Action.PreparedVariant->EffectTags.AddTag(Engine);
            }
            else Entry.Status = FText::FromString(TEXT("과열 · 부품 고장"));
        }
    }
}

void ACombatRoundCoordinator::ResetAutoBattleRuntime()
{
    // Stagger only the first swarm charge, in the same unit order on restore.
    // 무리의 첫 충전만 시차를 두고 복구할 때도 같은 유닛 순서를 따릅니다.
    MiddleEvents.Cleanup();
    Companions.Start(*this);
    VariantStates.Reset();
    Knockbacks.Reset();
    Inn.Diners.Reset();
    EarlyEvents = FCombatEarlyEvents();
    FairEvents = FCombatFairEvents();
    Charges.Reset();
    Charges.SetNum(View.Units.Num());
    Passives.Reset();
    Passives.SetNum(View.Units.Num());
    int32 EnemyOrder = 0;
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        const double Opening = View.Units[Index].bEnemy ? EnemyAttack.EnemyDelay + EnemyAttack.OpeningStep * EnemyOrder++ : EnemyAttack.PlayerDelay;
        Charges[Index].NextTick = Opening + CombatRoundRules::ChargeTickSeconds;
        AUnitBase* Unit = View.Units[Index].Unit;
        if (IsValid(Unit) && Unit->GetAttributeSet())
        {
            Unit->GetAttributeSet()->OnLethalDamage.BindUObject(this, &ACombatRoundCoordinator::HandleLethalDamage, Index);
            Unit->GetAttributeSet()->OnHealingResolved.BindUObject(this, &ACombatRoundCoordinator::HandleEquipmentHealing, Index);
            Unit->GetAttributeSet()->OnShieldAbsorbed.BindUObject(this, &ACombatRoundCoordinator::HandleShieldAbsorbed, Index);
            Unit->GetAttributeSet()->OnShieldGranted.BindUObject(this, &ACombatRoundCoordinator::HandleShieldGranted, Index);
            Unit->GetAttributeSet()->BeforeShieldGranted.BindUObject(this, &ACombatRoundCoordinator::PrepareInnShield, Index);
        }
        CombatItemPassives::Start(Passives[Index], View.Units[Index]);
        StartAdditionalEquipment(Index);
        TriggerMonsterRules(RunItemHitRules::EEvent::Start, Index);
    }
    ActionBlockedUntil.Reset();
    ActionBlockedUntil.SetNumZeroed(View.Units.Num());
    ChillStacks.Reset();
    ChillStacks.SetNum(View.Units.Num());
    EnemyHitStatusReadyAt.Init(0.0, View.Units.Num() * EnemyHitStatuses.Num());
    ApplyOpeningPassives();
    StartTownEffects();
    Inn.Start(*this);
    FixedEvents.Start(*this);
    LastAttackerUnitId.Init(INDEX_NONE, View.Units.Num());
    AutoChoiceMemory.Init(FCombatAutoChoiceMemory(), View.Units.Num());
    NextStatusDamageTime = StatusDamageIntervalSeconds;
    NextStatusPulse = StatusPulseSeconds;
    const UProjectAAutoBattleSettings* Settings = GetDefault<UProjectAAutoBattleSettings>();
    NextExhaustionSecond = FMath::Max(1, Settings->ExhaustionStartSecond);
    ExhaustionRampSecond = FMath::Max(NextExhaustionSecond, Settings->ExhaustionRampSecond);
    EarlyEvents.Start(*this);
    FairEvents.Start(*this);
    MiddleEvents.Start();
}

void ACombatRoundCoordinator::ApplyAutoPlanningBoundary()
{
    // Cooldowns pace auto battle, so every unit acts at once without the planning flow's speed stagger.
    // 자동 전투는 쿨타임이 행동 간격을 정하므로 계획 흐름의 속도 시차 없이 모든 유닛이 바로 행동합니다.
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        Entry.StartDelay = 0.f;
        Entry.Command = CombatRoundRules::MakeIdleCommand(Entry);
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
        if (bAutoBattle || View.Phase != ECombatRoundPhase::Planning)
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
    View.Message = NSLOCTEXT("CombatRoundCoordinatorText", "AutoBattleIntro", "전장 확인 중: 잠시 후 3인칭 자동 전투가 시작됩니다.");
    ForceNetUpdate();
}

float ACombatRoundCoordinator::GetChargeGauge(int32 Index, const FCombatRoundSkill& Skill) const
{
    const CombatItemPassives::FState* Passive = Passives.IsValidIndex(Index) ? &Passives[Index] : nullptr;
    // Enemies scale the cooldown first; the clock then shifts it in seconds and the equipment credit cuts a share of the result.
    // 적은 쿨타임에 배율을 먼저 적용하고 시계가 초 단위로 더하거나 뺀 뒤 장비 충전 보정이 그 결과의 일부를 줄입니다.
    const bool bEnemyTuning = View.Units[Index].bEnemy && !View.Units[Index].CompanionTag.IsValid();
    float Seconds = bEnemyTuning ? Skill.CooldownSeconds * EnemyAttack.ChargeScale : Skill.CooldownSeconds;
    if (Passive
        && Passive->AttackCount > 0
        && Passive->Has("Clock")) Seconds += Passive->AttackCount % 2 == 1 ? -1.f : 0.5f;
    if (TownRules.IsValidIndex(Index)) Seconds *= TownRules[Index].ChargeScale / GetTownActionSpeed(Index);
    Seconds = MiddleEvents.Charge(Index, Seconds);
    float Credit = Passive ? Passive->ChargeCredit : 0.f;
    if (Passive && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) Credit += Passive->MeleeCharge;
    if (Passive && Passive->HeavyCharge > 0.f
        && (Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Cleave")))
            || Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Duel"))))) Credit += Passive->HeavyCharge;
    if (Passive && Skill.Kind == ECombatRoundSkillKind::GroundAttack) Credit += Passive->GroundCharge;
    if (Passive && Passive->BasicCharge > 0.f
        && CombatItemPassives::IsBasicAttack(Skill)) Credit += Passive->BasicCharge;
    return FMath::Max(0.1f, Seconds) * FMath::Max(0.f, 1.f - Credit) * CombatRoundRules::ChargeGaugePerSecond;
}

double ACombatRoundCoordinator::GetRemainingCharge(int32 Index, const FCombatRoundSkill& Skill) const
{
    if (!Charges.IsValidIndex(Index)) return 0.0;
    const FSkillCharge& Charge = Charges[Index];
    if (Passives.IsValidIndex(Index) && Passives[Index].Magazine.ReloadEnd > SimulationTime)
    {
        const double Wait = Passives[Index].Magazine.ReloadEnd - SimulationTime;
        const float Needed = GetChargeGauge(Index, Skill) - Inn.Gauge(Index, Skill, Charge.Value);
        const double GaugeTime = Needed * CombatRoundRules::SkillTimeScale(View.Units[Index].Speed) / CombatRoundRules::ChargeGaugePerSecond;
        return FMath::Max(Wait, GaugeTime);
    }
    // The tick charge follows the unit's current speed, so chill lengthens the charge of ranged and spell users too. Item passive cooldowns do not use it.
    // 틱 충전은 유닛의 현재 속도를 따르므로 냉각은 원거리·마법 유닛의 충전도 늘립니다. 아이템 패시브의 내부 쿨타임에는 쓰지 않습니다.
    const float PerTick = CombatRoundRules::ChargePerTick(View.Units[Index].Speed);
    // The small margin keeps float error in seconds × gauge from costing a whole tick.
    // 작은 여유값으로 초 × 게이지의 부동소수 오차가 한 틱을 더 기다리게 하지 않습니다.
    const float Missing = GetChargeGauge(Index, Skill) - Inn.Gauge(Index, Skill, Charge.Value) - 0.001f;
    // A filled skill reports how long ago it filled, so the skill that was ready first still sorts first.
    // 이미 찬 스킬은 찬 뒤 지난 시간을 음수로 돌려주어 먼저 준비된 스킬이 앞서도록 합니다.
    if (Missing <= 0.f) return Missing / PerTick * CombatRoundRules::ChargeTickSeconds;
    return Charge.NextTick + (FMath::CeilToInt32(Missing / PerTick) - 1) * CombatRoundRules::ChargeTickSeconds - SimulationTime;
}

void ACombatRoundCoordinator::RegenerateMana(int32 Index)
{
    AUnitBase* Unit = View.Units[Index].Unit;
    if (!IsValid(Unit) || !Unit->IsUnitAlive()) return;
    float& Mana = Charges[Index].Mana;
    const int32 Missing = Unit->GetMaxMP() - Unit->GetCurrentMP();
    // A full pool banks nothing for after the next cast.
    // 가득 찬 동안에는 다음 시전 뒤에 쓸 MP를 미리 쌓지 않습니다.
    if (Missing <= 0)
    {
        Mana = 0.f;
        return;
    }
    // The small margin keeps float error from costing a whole tick.
    // 작은 여유값으로 부동소수 오차가 한 틱을 더 기다리게 하지 않습니다.
    Mana += GetDefault<UProjectAAutoBattleSettings>()->GetManaPerSecond(Unit->GetMaxMP()) * CombatRoundRules::ChargeTickSeconds;
    const int32 Points = FMath::Min(Missing, FMath::FloorToInt32(Mana + 0.001f));
    if (Points <= 0) return;
    Mana = FMath::Max(0.f, Mana - Points);
    Unit->SetCurrentMP(Unit->GetCurrentMP() + Points);
}

void ACombatRoundCoordinator::AdvanceSkillCharges()
{
    for (int32 Index = 0; Index < Charges.Num(); ++Index)
    {
        FSkillCharge& Charge = Charges[Index];
        // Each tick adds the charge of the unit's speed at that moment, so a speed change never rewrites charge already gathered.
        // 틱마다 그 시점 속도의 충전량을 더하므로 속도가 바뀌어도 이미 모은 충전은 달라지지 않습니다.
        while (SimulationTime + 0.00001 >= Charge.NextTick)
        {
            Charge.NextTick += CombatRoundRules::ChargeTickSeconds;
            // A sealed unit gathers neither charge nor MP.
            // 고치에 갇힌 유닛은 충전과 MP를 모으지 않습니다.
            if (IsTownSealed(Index)) continue;
            const float Added = CombatRoundRules::ChargePerTick(View.Units[Index].Speed);
            Charge.Value += Added;
            Inn.Charge(Index, Added, Charge.NextTick - CombatRoundRules::ChargeTickSeconds);
            RegenerateMana(Index);
        }
    }
}

double ACombatRoundCoordinator::GetCastElapsed(int32 Index) const
{
    // Windup, weapon trace and strike delays are authored at time scale 1; a scaled cast runs this clock faster or slower instead of rewriting the shared skill.
    // Clip simulation catch-up to presentation time so a slow frame cannot release before the visible montage.
    // 선딜·무기 판정·타격 간격은 배율 1 기준으로 작성되어 있어 공유 스킬을 고치는 대신 배율이 걸린 시전의 시계를 빠르거나 느리게 돌립니다.
    // 느린 프레임 뒤에도 보이는 몽타주보다 먼저 발동하지 않도록 누적 시뮬레이션을 표현 시간으로 제한합니다.
    const FActionRuntime& Action = Actions[Index];
    return FMath::Min(SimulationTime - Action.PhaseStarted, MontageClock - Action.MontageStartedAt) / FMath::Max(View.Units[Index].ActionTimeScale, UE_KINDA_SMALL_NUMBER);
}

void ACombatRoundCoordinator::TryStartAutoAction(int32 Index, float StepSeconds)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    // Stop last step's walk first so a stun, a new cast or a charge wait never keeps the walking pose.
    // 스턴·새 시전·충전 대기 중에 걷는 자세가 남지 않도록 지난 스텝의 걸음을 먼저 멈춥니다.
    const bool bWasEntering = Actions[Index].bEnteringRange;
    Actions[Index].bEnteringRange = false;
    if (bWasEntering && IsValid(Entry.Unit)) Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
    if (bDebugAutoStopRequested || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive() || !CombatRoundRules::IsTerminal(Entry.ActionPhase)) return;
    if (MiddleEvents.Decoy(Index)) return;
    if (UpdateFirearmReload(Index)) return;
    if (Passives.IsValidIndex(Index) && Passives[Index].bMoving) return;
    const FActionRuntime& Previous = Actions[Index];
    if (Previous.PendingSkillImpacts > 0 || Previous.PendingAmmoCost > 0) return;
    if (Companions.bHasCompanions && GetSurvivalResult() != ECombatResult::None) return;
    const bool bOpponentAlive = View.Units.ContainsByPredicate([&Entry](const FCombatRoundUnitView& Other) { return Other.bEnemy != Entry.bEnemy && IsValid(Other.Unit) && Other.Unit->IsUnitAlive(); });
    if (!bOpponentAlive) return;
    if (ActionBlockedUntil.IsValidIndex(Index) && SimulationTime < ActionBlockedUntil[Index]) return;
    if (TrySleepwalk(Index)) return;
    if (TryEquipmentMove(Index, nullptr)) return;
    const FCombatRoundCommand Idle = CombatRoundRules::MakeIdleCommand(Entry);
    Entry.Command = Idle;
    // Build the planning state once so every candidate in this selection sees the same snapshot.
    // 이번 선택의 모든 후보가 같은 스냅샷을 보도록 계획 상태를 한 번만 만듭니다.
    const bool bDiscount = Passives.IsValidIndex(Index) && Passives[Index].Extra.NextSpellDiscount > 0;
    const bool bFreeWeapon = TownRules.IsValidIndex(Index) && TownRules[Index].FreeWeapon.IsValid();
    const bool bTeaching = TownRules.IsValidIndex(Index) && TownRules[Index].IsTeaching();
    const bool bInnPlan = Inn.Plans(Index) || MiddleEvents.Has(Index, TEXT("Reach"));
    const bool bCopy = bDiscount || bFreeWeapon
        || bTeaching || bInnPlan || FairEvents.Eclipse();
    CombatPlanValidation::FState State = BuildPlanningState(bCopy);
    for (FCombatRoundSkill& Option : State.Skills)
    {
        if (IsFreeTownSkill(Index, Option)) Option.MPCost = 0;
        else if (bDiscount || bInnPlan) Option.MPCost = Inn.Cost(Index, Passives[Index].SpellCost(Option));
        if (bInnPlan) Inn.Prepare(Index, Option, false);
        if (bInnPlan) MiddleEvents.ModifyRange(Index, Option);
        FairEvents.Prepare(Option);
    }
    // Auto battle never spends inventory consumables. Skills short of MP or ammo fail validation,
    // so the AI falls back to the unarmed strike (Skill.AI.Fallback) instead.
    // 자동 전투는 가방 소모품을 쓰지 않습니다. MP·탄약이 부족한 스킬은 검증에서 빠지므로 AI는 대신 타격(Skill.AI.Fallback)을 씁니다.
    float SupportStep = 0.f;
    int32 ForcedTarget = INDEX_NONE;
    bool bIgnoreRange = false;
    const bool bNoRepeat = TownRules.IsValidIndex(Index) && TownRules[Index].bNoRepeat;
    bool bInnPriority = !Inn.Diners.IsEmpty() || !Companions.Robots.IsEmpty()
        || FixedEvents.HasDecoys() || MiddleEvents.bDecoy;
    const auto IsLegal = [this, &State, &SupportStep, &ForcedTarget, &bIgnoreRange, &bInnPriority, &Entry, Index, bNoRepeat](const FCombatRoundCommand& Command)
    {
        const FCombatRoundSkill* Skill = FindSkill(Command.SkillId, Command.UnitId);
        // The basic attack stays repeatable, so a unit with one skill alternates with it.
        // 기본 공격은 연속으로 쓸 수 있어 스킬이 하나뿐인 유닛은 기본 공격과 번갈아 씁니다.
        if (Skill && Skill->EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_TeachingOnly)
            && !IsFreeTownSkill(Index, *Skill)) return false;
        if (Skill && bNoRepeat
            && Command.SkillId == LastTownSkill[Index]
            && !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Town)
            && !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Repeatable)
            && !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_AI_Fallback)) return false;
        // A transformed unit has only its claws, and nobody else may use them.
        // 변신한 유닛은 발톱만 쓰며 변신하기 전에는 발톱을 쓸 수 없습니다.
        if (Skill && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Town_Claw) != (TownStates.IsValidIndex(Index) && TownStates[Index].bTransformed)) return false;
        const int32 Aimed = FindUnitIndex(Command.TargetUnitId);
        if (!Inn.Allows(Index, Aimed, bInnPriority, bIgnoreRange)) return false;
        if (Skill && !FixedEvents.Allows(Index, Aimed, *Skill, bInnPriority)) return false;
        if (bInnPriority && !Companions.Allows(*this, Index, Aimed)) return false;
        if (bInnPriority && !MiddleEvents.Allows(Index, Aimed)) return false;
        if (IsTownHidden(Aimed) && View.Units[Aimed].bEnemy != Entry.bEnemy) return false;
        if (ForcedTarget != INDEX_NONE && Command.TargetUnitId != ForcedTarget)
        {
            const int32 Other = FindUnitIndex(Command.TargetUnitId);
            if (Other != INDEX_NONE && View.Units[Other].bEnemy != Entry.bEnemy) return false;
        }
        FText Error;
        return Skill
            && !RunRecoveryRules::IsConsumable(*Skill)
            && ValidateCommand(State, Command, Error, SupportStep, bIgnoreRange);
    };
    FCombatAutoChoiceContext Context;
    if (Passives.IsValidIndex(Index) && Passives[Index].EvadedUntil > SimulationTime)
    {
        Context.EvadedCasterId = Passives[Index].EvadedCasterId;
        Context.bEvadedProjectile = Passives[Index].bEvadedProjectile;
    }
    Context.SkillPriority = &Entry.Unit->GetSkillPriority();
    if (LastTownSkill.IsValidIndex(Index)) Context.PreviousSkill = LastTownSkill[Index];
    if (AutoChoiceMemory.IsValidIndex(Index)) Context.Memory = AutoChoiceMemory[Index];
    if (Entry.Unit->CharacterEquipment && Entry.Unit->CharacterEquipment->HasEquipmentLoadout())
    {
        for (const FRunEquipmentVisual& Item : Entry.Unit->CharacterEquipment->GetEquipment()) Context.Rules.Append(Item.AiRules);
    }
    Context.RemainingCharge = [this, Index](FName SkillId)
    {
        const FCombatRoundSkill* Skill = FindSkill(SkillId, View.Units[Index].UnitId);
        return Skill ? GetRemainingCharge(Index, *Skill) : 0.0;
    };
    Context.LastAttacker = [this](int32 ViewIndex) { return LastAttackerUnitId.IsValidIndex(ViewIndex) ? LastAttackerUnitId[ViewIndex] : INDEX_NONE; };
    Context.IsDisabled = [this](int32 ViewIndex)
    {
        return ActionBlockedUntil.IsValidIndex(ViewIndex) && SimulationTime < ActionBlockedUntil[ViewIndex];
    };
    // Preview an ally reachable in one assist step. Only an ordinary in-range choice may start a cast.
    // 왕진 한 번으로 닿는 아군도 후보에 넣되 실제 시전은 원래 사거리에서만 허용합니다.
    if (Passives.IsValidIndex(Index))
    {
        const CombatItemPassives::FState& Passive = Passives[Index];
        if (!Passive.bMoved
            && Passive.Has("Assist")
            && !Passive.Tags.HasTag(RunItemAiTags::MoveHoldPosition)
            && Passive.Ready(Passive.Motion, SimulationTime)) SupportStep = RunItemPassives::Find(Passive.Motion)->RangeCm;
    }
    bool bWaiting = false;
    FName OrderedChoice;
    const auto Choose = [&]()
    {
        FCombatRoundCommand Choice = CombatAIPlanning::ChooseAutoCommand(View, State, Index, Context, IsLegal, bWaiting, &OrderedChoice);
        if (!bInnPriority || !Choice.SkillId.IsNone()
            || bWaiting) return Choice;
        bInnPriority = false;
        return CombatAIPlanning::ChooseAutoCommand(View, State, Index, Context, IsLegal, bWaiting, &OrderedChoice);
    };
    FCombatRoundCommand Command = ChooseTownCommand(Index, Choose, bWaiting, ForcedTarget);
    if (SupportStep > 0.f && !Command.SkillId.IsNone())
    {
        SupportStep = 0.f;
        if (!IsLegal(Command))
        {
            if (TryEquipmentMove(Index, &Command)) return;
            Command = Choose();
        }
    }
    const FCombatRoundSkill* Skill = Command.SkillId.IsNone() ? nullptr : FindSkill(Command.SkillId, Command.UnitId);
    if (!Skill)
    {
        Entry.Status = bWaiting ? NSLOCTEXT("CombatRoundCoordinatorText", "AutoChargeWait", "충전 중") : NSLOCTEXT("CombatRoundCoordinatorText", "AutoNoUsableSkill", "사용할 수 있는 스킬 없음");
        // A random or spotlight target may change every step, so walk toward the nearest enemy instead.
        // 무작위·주인공 대상은 스텝마다 바뀔 수 있으므로 가장 가까운 적을 향해 걷습니다.
        ForcedTarget = INDEX_NONE;
        const auto IsLegalInRange = [&IsLegal, &bIgnoreRange](const FCombatRoundCommand& Candidate)
        {
            TGuardValue<bool> Guard(bIgnoreRange, true);
            return IsLegal(Candidate);
        };
        const int32 TargetIndex = FindUnitIndex(CombatAIPlanning::ChooseRangeApproach(View, State, Index, Context, IsLegal, IsLegalInRange).TargetUnitId);
        if (!View.Units.IsValidIndex(TargetIndex)) return;
        Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_F15BD04E", "접근 중");
        WalkIntoRange(Index, TargetIndex, bWasEntering, StepSeconds);
        return;
    }
    if (MiddleEvents.Interrupt(Index, *Skill)) return;
    if (TryEquipmentMove(Index, &Command)) return;
    Entry.Command = Command;
    if (LastTownSkill.IsValidIndex(Index)) LastTownSkill[Index] = Command.SkillId;
    // Read the gauge this use spends before the cast passives change the next charge.
    // 시전 패시브가 다음 충전을 바꾸기 전에 이번 사용이 소모하는 게이지를 읽습니다.
    const float SpentGauge = GetChargeGauge(Index, *Skill);
    if (Passives.IsValidIndex(Index))
    {
        const bool bSustainBleed = TriggerCastPassives(Index, *Skill);
        if (CombatItemPassives::IsAttack(*Skill))
        {
            const int32 Bleed = CombatStatusRules::GetValue(Entry.Statuses, ProjectACombatTags::Status_Bleeding);
            if (Bleed > 0)
            {
                // Re-adding the reduced bleed keeps the units that applied it, and their ratio, for the combat report.
                // 줄어든 출혈을 다시 걸 때 전투 기록에 쓰는 부여 유닛들과 그 비율을 유지합니다.
                const CombatStatusRules::FShares BleedShares = CombatStatusRules::GetShares(Entry.Statuses, ProjectACombatTags::Status_Bleeding);
                if (!bSustainBleed)
                {
                    CombatStatusRules::Remove(Entry.Statuses, ProjectACombatTags::Status_Bleeding);
                    CombatStatusRules::KeepValueStatus(Entry.Statuses, ProjectACombatTags::Status_Bleeding, Bleed - CombatStatusRules::BleedSpent(Bleed), StatusTuning, BleedShares);
                    CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
                }
                ApplyStatusDamage(Index, nullptr, ProjectACombatTags::Status_Bleeding, CombatStatusRules::BleedDamage(Bleed), nullptr, nullptr, ECombatReportOrigin::Status, BleedShares);
                if (!Entry.Unit->IsUnitAlive()) return;
                if (!bSustainBleed) TriggerMonsterRules(RunItemHitRules::EEvent::Decrease, Index, INDEX_NONE, ProjectACombatTags::Status_Bleeding, Bleed);
            }
        }
        if (Passives[Index].Has("Cover"))
        {
            const FCombatRoundUnitView* Patient = View.Units.FindByPredicate([&Command](const FCombatRoundUnitView& Other) { return Other.UnitId == Command.TargetUnitId; });
            Passives[Index].bCoverAlly = Patient && Patient != &Entry
                && Patient->bEnemy == Entry.bEnemy
                && IsValid(Patient->Unit)
                && CombatItemPassives::Fraction(*Patient) <= 0.3f;
        }
        CombatItemPassives::BeginCast(Passives[Index], Entry, *Skill, SimulationTime);
        BeginShieldLinkCast(Index, *Skill);
    }
    if (AutoChoiceMemory.IsValidIndex(Index))
    {
        FCombatAutoChoiceMemory& Memory = AutoChoiceMemory[Index];
        if (OrderedChoice == Command.SkillId && !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Town_Claw)) Memory.LastPrioritySkill = OrderedChoice;
        const bool bAttack = !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal) && !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield);
        Memory.PursuitTargetId = bAttack && Memory.PursuitTargetId != Command.TargetUnitId ? Command.TargetUnitId : INDEX_NONE;
        if (bAttack) Memory.RevengeTargetId = INDEX_NONE;
    }
    int32 PaidMP = 0;
    bool bUsesMP = false;
    if (Skill->MPCost > 0 && !IsFreeTownSkill(Index, *Skill)
        && !CombatSkillVariants::PayOffering(VariantStates.FindOrAdd(Entry.UnitId), *Skill, Entry))
    {
        int32 Cost = Passives.IsValidIndex(Index) ? Passives[Index].SpellCost(*Skill) : Skill->MPCost;
        if (Cost < Skill->MPCost) Passives[Index].Extra.NextSpellDiscount = 0;
        if (Passives.IsValidIndex(Index) && Passives[Index].DiscountTarget == Command.TargetUnitId
            && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic))
        {
            Cost = FMath::Max(0, Cost - Passives[Index].TargetDiscount);
            Passives[Index].DiscountTarget = INDEX_NONE;
            Passives[Index].TargetDiscount = 0;
        }
        bUsesMP = Cost > 0;
        PaidMP = Inn.Cost(Index, Cost);
        if (PaidMP > 0) Entry.Unit->ConsumeMP(PaidMP);
    }
    // Using any skill spends its gauge from the unit's shared charge, so every skill charges again; at most one tick of the surplus carries over.
    // 어떤 스킬이든 쓰면 유닛이 공유하는 충전에서 그 게이지를 소모해 모든 스킬이 다시 충전하며 남은 충전은 최대 한 틱분만 이월합니다.
    Charges[Index].Value = CombatRoundRules::ChargeAfterUse(Inn.Gauge(Index, *Skill, Charges[Index].Value), SpentGauge, CombatRoundRules::ChargePerTick(Entry.Speed));
    Inn.Cast(Index, *Skill, PaidMP, bUsesMP);
    MiddleEvents.Cast(Index, *Skill, SpentGauge, PaidMP);
    FixedEvents.Cast(Index, FindUnitIndex(Entry.Command.TargetUnitId), *Skill);
    EarlyEvents.Cast(Index, *Skill);
    Entry.StartDelay = static_cast<float>(SimulationTime);
    SetTownAmbush(Index, CombatItemPassives::IsAttack(*Skill));
    PrepareActionRuntime(Index);
}

void ACombatRoundCoordinator::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (View.Phase == ECombatRoundPhase::Resolving && GetNetMode() != NM_DedicatedServer)
    {
        for (const FCombatRoundUnitView& Entry : View.Units)
        {
            if (Entry.ActionPhase != ECombatRoundActionPhase::Casting) continue;
            const int32 Index = FindUnitIndex(Entry.UnitId);
            const bool bPrepared = Actions.IsValidIndex(Index) && Actions[Index].PreparedVariant.IsSet();
            const FCombatRoundSkill* Skill = bPrepared ? &*Actions[Index].PreparedVariant : FindCommandSkill(Entry.Command);
            if (Skill) CombatSkillVariants::PresentCast(*Skill, Entry.Unit, Actions.IsValidIndex(Index) ? &Actions[Index].AimLocation : nullptr);
        }
    }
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
        FText Error;
        if (!bLockRetryBlocked && AreLivingUnitsReady()
            && !LockPlans(Error))
        {
            bLockRetryBlocked = true;
            View.Message = Error;
            PublishState();
        }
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
        CombatReport.Duration += RoundStep;
        AdvanceSimulation(RoundStep);
        ++Steps;
    }
    if (View.Phase == ECombatRoundPhase::Resolving) PublishState(false);
}

void ACombatRoundCoordinator::AdvanceSimulation(float StepSeconds)
{
    if (View.Phase != ECombatRoundPhase::Resolving || !HasExecutionAuthority())
    {
        SuspendRound();
        return;
    }
    if (bAutoBattle) Companions.Advance(*this);
    AdvanceKnockbacks(StepSeconds);
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        if (bAutoBattle) AdvanceVariants(Index);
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
        if (Action.bAwaitingAttackHits) ResolvePendingAttackHits(Index);
        if (Action.PendingAmmoCost > 0
            && Action.PendingSkillImpacts == 0
            && CombatRoundRules::IsTerminal(Entry.ActionPhase))
        {
            Entry.Ammo -= Action.PendingAmmoCost;
            Action.PendingAmmoCost = 0;
        }
    }
    if (bAutoBattle && Charges.Num() == View.Units.Num())
    {
        AdvanceAutoStatusPulse();
        AdvanceExhaustion();
        AdvanceTownEffects();
        Inn.Advance();
        FixedEvents.Advance();
        FairEvents.Advance();
        MiddleEvents.Advance();
        for (int32 Index = 0; Index < View.Units.Num(); ++Index) UpdateEquipment(Index, StepSeconds);
        SeparateBodies(StepSeconds);
        AdvanceSkillCharges();
        for (int32 Index = 0; Index < View.Units.Num(); ++Index) TryStartAutoAction(Index, StepSeconds);
    }
    FinishRoundIfSettled();
}

bool ACombatRoundCoordinator::MoveUnitToward(int32 Index, FVector Destination, float Speed, float StepSeconds, bool bSteer)
{
    // A unit being pushed back cannot walk until its slide ends.
    // 밀려나는 유닛은 미끄러짐이 끝날 때까지 걷지 못합니다.
    if (Knockbacks.Contains(View.Units[Index].UnitId)) return false;
    if (EarlyEvents.BlocksWalk(Index)) return false;
    if (MiddleEvents.Blocked(Index)) return false;
    Speed *= MiddleEvents.Speed(Index);
    Speed *= FairEvents.Walk(Index);
    if (Inn.BlocksWalk(Index)
        && (!Passives[Index].bMoving || Passives[Index].bRetreating)) return false;
    AUnitBase* Unit = View.Units[Index].Unit;
    const FVector Current = Unit->GetActorLocation();
    Destination.Z = Actions[Index].OriginalLocation.Z;
    const FVector Difference = Destination - Current;
    if (Difference.SizeSquared2D() <= 4.f)
    {
        // The last centimeters of an approach still stop at a body that reached the place first.
        // 접근 이동의 마지막 몇 cm도 그 자리에 먼저 닿은 몸 앞에서 멈춥니다.
        Unit->SetActorLocation(bSteer ? Current + LimitStepToBodies(Index, Difference) : Destination, false);
        Unit->SetRoundMovementVelocity(FVector::ZeroVector);
        return true;
    }
    CombatItemPassives::FState* Passive = bAutoBattle && Passives.IsValidIndex(Index) ? &Passives[Index] : nullptr;
    const bool bWalking = Passive
        && (!Passive->bMoving
            || Passive->bRetreating);
    if (bWalking && Passive->WalkStart < 0.0) Passive->WalkStart = SimulationTime;
    if (Passive && !Passive->bMoving)
    {
        if (Passive->bTracksWalk) TriggerMonsterRules(RunItemHitRules::EEvent::Move, Index, FindUnitIndex(View.Units[Index].Command.TargetUnitId));
        Speed *= Passive->SpeedScale(SimulationTime);
        if (Passive->Extra.SlowedUntil > SimulationTime) Speed *= 1.f - Passive->Extra.SlowFraction;
        if (TownRules.IsValidIndex(Index)) Speed *= TownRules[Index].SpeedScale(SimulationTime);
    }
    // Sweep the last centimeters up to the exact equipment destination so an assist reaches the casting boundary.
    // 왕진이 시전 경계에 도달하도록 장비 이동의 마지막 잔여 거리도 목적지까지 충돌 검사하며 이동합니다.
    const float MaxStep = Speed * StepSeconds;
    const bool bFinishMove = Passive
        && Passive->bMoving
        && Difference.SizeSquared2D() <= FMath::Square(MaxStep + 2.f);
    const FVector Delta = LimitStepToBodies(Index, bFinishMove ? Difference : Difference.GetClampedToMaxSize(MaxStep), bSteer ? &Destination : nullptr);
    FHitResult Hit;
    Unit->SetActorLocation(Current + Delta, true, &Hit);
    if (Passive)
    {
        const float Distance = FVector::Dist2D(Current, Unit->GetActorLocation());
        // Shoe actions count as movement, but only walking and a helmet retreat grant walking distance.
        // 신발 동작도 이동으로 기록하되 도보 거리는 일반 보행과 투구 후퇴만 누적합니다.
        if (bWalking)
        {
            Passive->Walked += Distance;
            Passive->Distance += Distance;
            Passive->WalkTotal += Distance;
            if (Passive->bFirstWalk) Passive->FirstTravel += Distance;
            if (Distance > 0.f) TrackMonsterWalk(Index, Current, Unit->GetActorLocation());
        }
        if (Distance > 0.f)
        {
            TrackEquipmentMovement(Index, Current, Unit->GetActorLocation());
            View.Units[Index].LastMovementSeconds = static_cast<float>(SimulationTime);
        }
    }
    const FVector Moved = Unit->GetActorLocation() - Current;
    if (bSteer && SimulationTime <= Actions[Index].SteerUntil)
    {
        // While going around a body the unit turns toward where it actually moves instead of snapping between the detour and the goal.
        // 다른 몸을 돌아가는 동안에는 우회 방향과 목적지 사이를 오가며 꺾이지 않도록 실제 이동 방향으로 부드럽게 돕니다.
        const float Yaw = Unit->GetActorRotation().Yaw;
        const float MaxTurn = CombatBodySpacing::SteerTurnDegrees * StepSeconds;
        const float Turn = FMath::FindDeltaAngleDegrees(Yaw, static_cast<float>((Moved.SizeSquared2D() > 0.01 ? Moved : Difference).Rotation().Yaw));
        Unit->SetActorRotation(FRotator(0.f, Yaw + FMath::Clamp(Turn, -MaxTurn, MaxTurn), 0.f));
    }
    else if (!Difference.IsNearlyZero()) Unit->SetActorRotation(Difference.Rotation());
    if (StepSeconds > 0.f) Unit->SetRoundMovementVelocity(Moved / StepSeconds);
    return FVector::DistSquared2D(Unit->GetActorLocation(), Destination) <= 4.f;
}

void ACombatRoundCoordinator::AdvanceVariants(int32 Index)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    CombatSkillVariants::FState* State = VariantStates.Find(Entry.UnitId);
    if (!State) return;
    AUnitBase* Target = CombatSkillVariants::Advance(*State, View, Index, SimulationTime);
    if (!Target || !State->TrapShot.IsSet()) return;
    FCombatRoundSkill Shot = MoveTemp(*State->TrapShot);
    State->TrapShot.Reset();
    CombatSkillExecution::FReleaseContext Context;
    Context.Owner = this;
    Context.Source = Entry.Unit;
    Context.Target = Target;
    Context.TrapOrigin = State->TrapLocation;
    Context.FlightScale = EarlyEvents.Flight;
    Context.AimLocation = Target->GetActorLocation();
    Context.PresentationTime = MontageClock;
    CombatSkillExecution::Release(Context, View.Units, Shot, [](AUnitBase*) {}, [this, &Shot](ACombatRoundProjectile* Projectile)
    {
        RegisterRoundProjectile(Projectile, INDEX_NONE, Shot);
    });
}

void ACombatRoundCoordinator::AdvanceCharge(int32 Index, const FCombatRoundSkill& Skill, float StepSeconds)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    if (SimulationTime - Action.PhaseStarted > MovementTimeout || !CombatSkillExecution::CanUseSkill(Entry.Unit, Skill))
    {
        FinishAction(Index, true, FText::FromString(TEXT("돌진 중단")));
        return;
    }
    if (!Action.Charge.IsSet())
    {
        const FVector Facing = (Action.AimLocation - Entry.Unit->GetActorLocation()).GetSafeNormal2D();
        if (!Facing.IsNearlyZero()) Entry.Unit->SetActorRotation(Facing.Rotation());
        if (SimulationTime - Action.PhaseStarted + 0.00001 < Skill.WindupSeconds * Entry.ActionTimeScale)
        {
            Entry.Status = FText::FromString(TEXT("돌진 준비"));
            return;
        }
        CombatAudio::Release(Entry.Unit, Skill);
        Action.Charge = CombatSkillExecution::BeginCharge(Entry.Unit, Action.AimLocation, Skill.HitRange);
        Entry.Status = FText::FromString(TEXT("돌진 중"));
    }
    const FVector Before = Entry.Unit->GetActorLocation();
    AUnitBase* Target = CombatSkillExecution::AdvanceCharge(Entry.Unit, View.Units, *Action.Charge, Skill.MoveSpeed, StepSeconds);
    if (Passives.IsValidIndex(Index)) Passives[Index].DashTravel += FVector::Dist2D(Before, Entry.Unit->GetActorLocation());
    if (Before != Entry.Unit->GetActorLocation()) Entry.LastMovementSeconds = static_cast<float>(SimulationTime);
    if (Target && CombatSkillExecution::IsValidEffectTarget(Entry.Unit, Target, Skill))
    {
        Action.bReleased = true;
        ApplyHit(Entry.Unit, Target, Skill);
        if (CombatRoundRules::IsTerminal(Entry.ActionPhase) || !Entry.Unit->IsUnitAlive()) return;
    }
    if (Action.Charge->Remaining <= UE_KINDA_SMALL_NUMBER)
    {
        FinishAction(Index, !Action.bReleased, FText::FromString(Action.bReleased ? TEXT("돌진 적중") : TEXT("돌진 빗나감")));
    }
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
    const FCombatRoundSkill* Skill = Action.PreparedVariant.IsSet() ? &*Action.PreparedVariant : FindCommandSkill(Entry.Command);
    if (!Skill)
    {
        FinishAction(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "M_4321F015", "스킬 정의 누락"));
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
        // A launched charge keeps its heading even when the original target dies or sidesteps.
        // 출발한 돌진은 원래 목표가 죽거나 옆으로 피해도 방향을 유지합니다.
        if (Action.Charge.IsSet())
        {
            AdvanceCharge(Index, *Skill, StepSeconds);
            return;
        }
        int32 TargetIndex = FindUnitIndex(Action.EffectiveTargetUnitId);
        const bool bFixedPoint = Skill->Kind == ECombatRoundSkillKind::GroundAttack && Skill->Variant.Shape.IsValid();
        const bool bLocked = bFixedPoint
            || (Action.bMontageStarted
                && CombatSkillVariants::LocksDirection(*Skill));
        const bool bNeedsUnit = CombatRoundRules::UsesUnitTarget(*Skill) && !bLocked;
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
                    // Restart only the unreleased cast; keep the paid costs and locked command.
                    // 미발동 시전만 다시 시작하며 차감한 비용·잠긴 명령은 유지합니다.
                    Entry.Unit->SetRoundCastMontage(nullptr, true);
                    Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
                    Action.PhaseStarted = SimulationTime;
                    Action.bMontageStarted = false;
                    Action.bTrackMontageCompletion = false;
                    Action.MontageStartedAt = 0.0;
                    Action.MontageRecoverySeconds = 0.0;
                    Action.WeaponTrace = CombatSkillExecution::FWeaponTraceState();
                    if (Skill->Approach != ECombatRoundApproach::None)
                    {
                        Entry.ActionPhase = ECombatRoundActionPhase::Approaching;
                        StartApproachAnimation(Entry.Unit, *Skill);
                    }
                    Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_A14A8022", "가까운 적으로 대상 변경");
                }
            }
            if (Skill->TargetLoss == ECombatRoundTargetLoss::Cancel || (Skill->TargetLoss == ECombatRoundTargetLoss::NearestEnemy && !View.Units.IsValidIndex(TargetIndex)))
            {
                FinishAction(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "M_19005738", "목표 사망으로 불발"));
                return;
            }
        }
        if (View.Units.IsValidIndex(TargetIndex) && IsValid(View.Units[TargetIndex].Unit) && View.Units[TargetIndex].Unit->IsUnitAlive() && bNeedsUnit)
        {
            Action.AimLocation = View.Units[TargetIndex].Unit->GetActorLocation();
        }
        if (Entry.ActionPhase == ECombatRoundActionPhase::Approaching)
        {
            if (CombatSkillExecution::IsChargeThrough(*Skill))
            {
                AdvanceCharge(Index, *Skill, StepSeconds);
                return;
            }
            const FVector FromTarget = Entry.Unit->GetActorLocation() - Action.AimLocation;
            // Ground strikes test 3D reach at release. Approach the fixed aim horizontally.
            // 지면 공격은 발동 시 3차원 거리를 검사하므로 고정 조준점까지 수평으로 접근합니다.
            const double ApproachRange = Skill->Kind == ECombatRoundSkillKind::GroundAttack
                ? FMath::Sqrt(FMath::Max(0.0, FMath::Square(static_cast<double>(Skill->HitRange)) - FMath::Square(FromTarget.Z))) * 0.7
                : FMath::Max(20.f, Skill->HitRange * 0.7f);
            if (SimulationTime - Action.PhaseStarted > MovementTimeout)
            {
                FinishAction(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "M_5CC8DA49", "접근 시간 초과로 불발"));
                return;
            }
            // A moving target entering reach ends approach; never retreat to align with a point behind the attacker.
            // 이동 중인 목표가 접근 범위에 들어오면 접근을 끝내며 공격자 뒤쪽 지점에 맞추려고 후퇴하지 않습니다.
            FVector StandPoint = Entry.Unit->GetActorLocation();
            const EStandChoice Choice = FindStandPoint(Index, bNeedsUnit ? TargetIndex : INDEX_NONE, *Skill, ApproachRange, StandPoint);
            const float MoveSpeed = CombatRoundRules::AttackMoveSpeed(*Skill, Entry.Speed);
            if (Choice == EStandChoice::Wait)
            {
                // With no room around the target the unit closes in behind the others and waits there.
                // 대상 둘레에 자리가 없으면 다른 유닛 뒤까지 다가가 그 자리에서 기다립니다.
                if (FVector::DistSquared2D(StandPoint, Entry.Unit->GetActorLocation()) <= 4.0 || WalkToStandPoint(Index, StandPoint, MoveSpeed, StepSeconds)) HoldForStandPoint(Index);
                return;
            }
            if (Choice == EStandChoice::Walk && !WalkToStandPoint(Index, StandPoint, MoveSpeed, StepSeconds)) return;
            Action.bHolding = false;
            Action.PhaseStarted = SimulationTime;
            Entry.ActionPhase = ECombatRoundActionPhase::Casting;
            Entry.Status = NSLOCTEXT("CombatRoundCoordinatorText", "M_86A82DBF", "시전 중");
        }
        if (Entry.ActionPhase == ECombatRoundActionPhase::Casting)
        {
            if (Action.PreparedVariant.IsSet() && !Action.bMontageStarted
                && CombatSkillVariants::WaitForCounter(VariantStates.FindOrAdd(Entry.UnitId), View, Index, *Action.PreparedVariant, Action.EffectiveTargetUnitId, Action.AimLocation, SimulationTime))
            {
                Entry.Status = FText::FromString(TEXT("받아치기 자세"));
                Action.PhaseStarted = SimulationTime;
                return;
            }
            FVector Facing = Action.AimLocation - Entry.Unit->GetActorLocation();
            Facing.Z = 0.f;
            if (!Facing.IsNearlyZero()) Entry.Unit->SetActorRotation(Facing.Rotation());
            if (!Action.bMontageStarted)
            {
                UAnimMontage* Montage = RunRecoveryRules::IsConsumable(*Skill) ? Skill->CastMontage.Get() : Entry.Unit->ResolveRoundCastMontage(Skill->CastMontage);
                Action.bMontageStarted = true;
                Action.MontageStartedAt = MontageClock;
                // The action's time scale applies to the montage and its recovery wait just as it does to the windup.
                // 행동의 시간 배율은 선딜과 똑같이 몽타주와 후딜 대기에도 적용합니다.
                Action.MontageRecoverySeconds = MontageRecoveryBudget(Montage) * Entry.ActionTimeScale;
                Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
                const bool bTimedStrikes = Skill->bUseWeaponTrace || !Skill->MeleeStrikes.IsEmpty();
                Entry.Unit->SetRoundCastMontage(Montage, false, bTimedStrikes ? -1.f : Skill->WindupSeconds * Entry.ActionTimeScale, Entry.ActionTimeScale);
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
            if (GetCastElapsed(Index) + 0.00001 < Skill->WindupSeconds) return;
            if (RunFirearms::IsFirearm(Skill->EffectTags)) ReleaseFirearm(Index, *Skill);
            else ReleaseSkill(Index, *Skill);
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
            if (bHasMontageInstance) UE_LOG(LogProjectA, Warning, TEXT("[RoundAnimation] Recovery timeout Unit=%d Round=%d / 몽타주 종료 대기 시간 초과로 표현을 정리하고 행동을 끝냅니다"), Entry.UnitId, View.RoundNumber);
            // A zero blend stops held or looping poses before the action ends, including on remote clients.
            // 원격 클라이언트를 포함하여 행동을 끝내기 전에 유지되거나 반복되는 자세를 0초 블렌드로 정리합니다.
            Entry.Unit->SetRoundCastMontage(nullptr, true);
        }
        FinishAction(Index, Action.bFailed, Entry.Status);
    }
}

void ACombatRoundCoordinator::StartRecovery(int32 Index, bool bFailed, const FText& Status)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    if (Action.MontageRecoverySeconds <= 0.0)
    {
        FinishAction(Index, bFailed, Status);
        return;
    }
    // Release remains authoritative and runs once; only the end of the action waits for presentation to finish.
    // 발동은 서버에서 한 번만 실행하며 표현 종료를 기다리는 대상은 행동 종료뿐입니다.
    Action.bFailed = bFailed;
    Entry.Status = Status;
    Entry.ActionPhase = ECombatRoundActionPhase::Recovery;
}

void ACombatRoundCoordinator::FinishAction(int32 Index, bool bFailed, const FText& Status)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    Action.bFailed = bFailed;
    Entry.Status = Status;
    Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
    if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) return;
    const FCombatRoundSkill* Skill = Action.PreparedVariant.IsSet() ? &*Action.PreparedVariant : FindCommandSkill(Entry.Command);
    if (bFailed && !Action.bReleased) Entry.Unit->SetRoundCastMontage(nullptr);
    Entry.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
    Entry.Unit->ForceNetUpdate();
    if (!bFailed) Entry.ActionPhase = ECombatRoundActionPhase::Complete;
    if (bAutoBattle
        && !bFailed
        && Skill
        && Passives.IsValidIndex(Index))
    {
        CombatItemPassives::FinishCast(Passives[Index], Entry, *Skill, SimulationTime);
        FinishAdditionalEquipment(Index, *Skill);
        Action.bAwaitingAttackHits = CombatItemPassives::IsAttack(*Skill);
        ResolvePendingAttackHits(Index);
    }
}

void ACombatRoundCoordinator::ResolvePendingAttackHits(int32 Index)
{
    // A montage may finish before its projectiles or area pulses. Count contacts once, before the next cast.
    // 몽타주가 투사체나 장판보다 먼저 끝날 수 있으므로 다음 시전 전 마지막 판정까지 모아 한 번만 정산합니다.
    FActionRuntime& Action = Actions[Index];
    if (!Action.bAwaitingAttackHits || Action.PendingSkillImpacts > 0) return;
    Action.bAwaitingAttackHits = false;
    FixedEvents.Settled(Index);
    FCombatRoundUnitView& Entry = View.Units[Index];
    if (Entry.ActionPhase == ECombatRoundActionPhase::Complete && Passives.IsValidIndex(Index))
    {
        Inn.Settled(Index);
        SettleFirearm(Index);
        if (Passives[Index].bRear && Action.PreparedVariant.IsSet())
        {
            auto& Gear = Passives[Index];
            Gear.bRear = false;
            const FVector Origin = Entry.Unit->GetActorLocation();
            const FVector Backward = (Origin - Action.AimLocation).GetSafeNormal2D();
            const auto& Variant = Action.PreparedVariant->Variant;
            for (int32 Other = 0; Other < View.Units.Num(); ++Other)
            {
                const auto& Victim = View.Units[Other];
                if (Victim.bEnemy == Entry.bEnemy || !IsValid(Victim.Unit)
                    || !Victim.Unit->IsUnitAlive() || Gear.Contacts.Contains(Victim.UnitId)) continue;
                const FVector Delta = Victim.Unit->GetActorLocation() - Origin;
                if (Delta.Size2D() > Variant.LengthCm || FVector::DotProduct(Backward, Delta.GetSafeNormal2D()) < FMath::Cos(FMath::DegreesToRadians(Variant.AngleDegrees * 0.5f))) continue;
                ApplyStatusDamage(Other, Entry.Unit, ProjectACombatTags::Skill_Element_Physical, Gear.CastPower * Gear.RearScale, TEXT("후방 참격"), nullptr, ECombatReportOrigin::Passive);
            }
        }
        if (Action.PreparedVariant.IsSet()) TriggerMonsterRules(RunItemHitRules::EEvent::Settle, Index, INDEX_NONE, FGameplayTag(), 0, &*Action.PreparedVariant);
        CombatItemPassives::ResolveAttackHits(Passives[Index], Entry, SimulationTime);
    }
}

void ACombatRoundCoordinator::AdvanceWeaponTrace(int32 Index, const FCombatRoundSkill& Skill)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    FActionRuntime& Action = Actions[Index];
    if (Action.bReleased || !HasExecutionAuthority() || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) return;
    // The executor owns neither clock: it receives cast time already clipped to presentation and scaled by the action's time scale.
    // 실행기는 두 시계를 소유하지 않으며 표현 시간으로 제한하고 행동의 시간 배율을 반영한 시전 시간을 받습니다.
    const double Elapsed = GetCastElapsed(Index);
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
    const double Elapsed = GetCastElapsed(Index);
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
        if (Action.NextMeleeStrike == 2)
        {
            if (Skill.Variant.ExtraTargetId != INDEX_NONE)
            {
                const int32 Other = FindUnitIndex(Skill.Variant.ExtraTargetId);
                if (!View.Units.IsValidIndex(Other) || !CombatSkillExecution::IsValidEffectTarget(Entry.Unit, View.Units[Other].Unit, Skill)) continue;
                Action.AimLocation = View.Units[Other].Unit->GetActorLocation();
                const FVector Direction = (Action.AimLocation - Entry.Unit->GetActorLocation()).GetSafeNormal2D();
                Entry.Unit->SetActorRotation(Direction.Rotation());
            }
        }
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
    Entry.Unit->BeginRoundSpellRecovery(static_cast<float>(MontageClock - Action.MontageStartedAt));
    if (Entry.Ammo < Skill.AmmoCost)
    {
        StartRecovery(Index, true, NSLOCTEXT("CombatRoundCoordinatorText", "InsufficientAmmo", "화살통의 탄약이 부족합니다."));
        return;
    }
    Action.bReleased = true;
    if (bAutoBattle && CombatSkillVariants::PlantTrap(VariantStates.FindOrAdd(Entry.UnitId), Skill, Entry.Unit->GetActorLocation(), SimulationTime))
    {
        Action.PendingAmmoCost = Skill.AmmoCost;
        StartRecovery(Index, false, FText::FromString(TEXT("덫 설치")));
        return;
    }
    const int32 TargetIndex = FindUnitIndex(Action.EffectiveTargetUnitId);
    if (RunRecoveryRules::IsConsumable(Skill))
    {
        AUnitBase* Target = View.Units.IsValidIndex(TargetIndex) ? View.Units[TargetIndex].Unit.Get() : nullptr;
        const bool bSucceeded = CombatConsumableRules::Release(Entry.Unit, Target, Skill, Entry.OwnerSlot > 0 && !Entry.bEnemy && !CombatManager->IsPartyAIControlled(Entry.Unit));
        if (bSucceeded)
        {
            CombatAudio::Release(Entry.Unit, Skill);
            Entry.HP = Entry.Unit->GetAttributeSet()->GetHP();
        }
        StartRecovery(Index, !bSucceeded, (bSucceeded ? NSLOCTEXT("CombatRoundCoordinatorText", "M_2BFA3D10", "회복 소모품 사용") : NSLOCTEXT("CombatRoundCoordinatorText", "M_A64E7284", "회복 조건 변경으로 소모품 보존")));
        return;
    }
    CombatSkillExecution::FReleaseContext Context;
    Context.Owner = this;
    Context.Source = Entry.Unit;
    Context.Target = View.Units.IsValidIndex(TargetIndex) ? View.Units[TargetIndex].Unit.Get() : nullptr;
    Context.AimLocation = Action.AimLocation;
    Context.PresentationTime = MontageClock;
    Context.FlightScale = EarlyEvents.Flight;
    const CombatSkillExecution::FReleaseResult Result = CombatSkillExecution::Release(Context, View.Units, Skill, [this, &Entry, &Skill](AUnitBase* Hit)
    {
        ApplyHit(Entry.Unit, Hit, Skill);
    }, [this, Skill, Index](ACombatRoundProjectile* Projectile)
    {
        RegisterRoundProjectile(Projectile, Index, Skill);
    }, [this, Skill, Index](ACombatSkillEffectActor* Effect)
    {
        ActiveEffects.Add(Effect);
        ++Actions[Index].PendingSkillImpacts;
        for (const auto& Step : Actions[Index].Backsteps) WatchAreaEvade(Effect, Step.Key, View.Units[Index].UnitId, Step.Value);
        Actions[Index].Backsteps.Reset();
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
    if (Result.bSucceeded)
    {
        Action.PendingAmmoCost = Skill.AmmoCost;
        Inn.Released(Index, Skill, Context.AimLocation);
        if (RunFirearms::IsFirearm(Skill.EffectTags)) RecordFirearmShot(Index, Skill);
    }
    StartRecovery(Index, !Result.bSucceeded, Result.Status);
}

void ACombatRoundCoordinator::RegisterReportUnit(int32 Index)
{
    check(CombatReport.Units.Num() == Index);
    const FCombatRoundUnitView& Entry = View.Units[Index];
    FCombatReportUnit& Unit = CombatReport.Units.AddDefaulted_GetRef();
    Unit.bEnemy = Entry.bEnemy;
    if (!Entry.bEnemy && !Entry.CompanionTag.IsValid()) Unit.PartySlot = Entry.Unit->GetTacticSlot();
    Unit.Name = Entry.Unit->RuntimeCharacterName.ToString();
    if (Unit.Name.IsEmpty()) Unit.Name = FString::Printf(TEXT("%s %d"), Entry.bEnemy ? TEXT("적") : TEXT("아군"), Entry.UnitId);
    // Only world PvE enemies are catalog monsters; PvP opponents stay individual characters.
    // 월드 PvE 적만 목록의 몬스터이며 PvP 상대는 개별 캐릭터로 남깁니다.
    if (Entry.bEnemy && IsValid(Arena) && Arena->UsesWorldPveEnemies()) Unit.MonsterId = RunLevelDesign::FindMonsterId(Entry.Unit->GetClass());
    if (Unit.MonsterId.IsNone()
        && Entry.Unit->CharacterAppearance
        && Entry.Unit->CharacterAppearance->AppearanceCatalog
        && Entry.Unit->CharacterEquipment)
    {
        FCombatReportPortrait& Photo = CombatReport.Portraits.AddDefaulted_GetRef();
        Photo.UnitIndex = Index;
        Photo.CombatClass = FSoftClassPath(Entry.Unit->GetClass());
        Photo.Appearance = Entry.Unit->CharacterAppearance->Selection;
        Photo.bHasLoadout = Entry.Unit->CharacterEquipment->HasEquipmentLoadout();
        Photo.Equipment = Entry.Unit->CharacterEquipment->GetEquipment();
        Photo.TownEffects = Entry.Unit->GetTownEffects();
    }
    Entry.Unit->GetAttributeSet()->OnCombatEffectResolved.BindUObject(this, &ACombatRoundCoordinator::RecordCombatEffect, Index);
}

void ACombatRoundCoordinator::RecordCombatEffect(int32 SourceId, const FText& Action, ECombatReportKind Kind, const FCombatReportEvent& Effect, const FCombatReportSource& Origin, int32 TargetIndex)
{
    if (bCleaningUp || View.Phase != ECombatRoundPhase::Resolving) return;
    FCombatReportEvent Event = Effect;
    Event.Seconds = static_cast<float>(SimulationTime);
    Event.Round = View.RoundNumber;
    const TCHAR* Fallback = Kind == ECombatReportKind::Damage ? TEXT("공격") : Kind == ECombatReportKind::Heal ? TEXT("회복") : TEXT("보호막");
    // Secondary and delayed effects carry only their own effect tag, so the skill's definition decides whether it is a basic attack.
    // 추가·지연 효과는 자신의 효과 태그만 넘기므로 기본 공격 여부는 스킬 정의의 태그로 판정합니다.
    const FCombatRoundSkill* Skill = Origin.Origin == ECombatReportOrigin::Skill && !Origin.Id.IsNone() ? FindSkill(Origin.Id, SourceId) : nullptr;
    const ECombatReportOrigin Recorded = Skill && UCombatEffectLibrary::IsBasicAction(Skill->EffectTags) ? ECombatReportOrigin::BasicAttack : Origin.Origin;
    const FString Name = Action.IsEmpty() ? FString(Fallback) : Action.ToString();
    if (Origin.Credits.IsEmpty())
    {
        CombatReport.Record(FindUnitIndex(SourceId), TargetIndex, Name, Kind, Event, Recorded, Origin.Id);
        return;
    }
    // Units that caused the effect together each take their part; the report counts units by index, not by id.
    // 효과를 함께 일으킨 유닛들이 각자 몫을 가져가며 전투 기록은 유닛을 ID가 아닌 번호로 셉니다.
    TArray<FCombatReportCredit, TInlineAllocator<4>> Credits;
    for (const FCombatReportCredit& Credit : Origin.Credits) Credits.Add({FindUnitIndex(Credit.Unit), Credit.Weight});
    CombatReport.RecordShared(Credits, TargetIndex, Name, Kind, Event, Recorded, Origin.Id);
}

void ACombatRoundCoordinator::RegisterRoundProjectile(ACombatRoundProjectile* Projectile, int32 Index, const FCombatRoundSkill& Skill)
{
    Projectiles.Add(Projectile);
    const auto Fate = FairEvents.Projectile(Index);
    if (Fate != FCombatFairEvents::EShot::Normal) Projectile->InterceptFirstShot(Fate == FCombatFairEvents::EShot::Reverse);
    if (MiddleEvents.bWall) Projectile->MiddleStone = MiddleEvents.Center;
    if (Passives.IsValidIndex(Index) && !Passives[Index].HitRules.IsEmpty())
    {
        const auto& Gear = Passives[Index];
        Projectile->SetEquipmentShot(Gear.BranchDistance, Gear.SplitPower, Gear.FireBranchPower, Gear.SupportShot, Gear.ReplayPower, Gear.bKillPierce);
    }
    if (Inn.CanPierce(Index) && !Skill.bHoming && !Skill.Variant.bReturnOnly
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)
        && CombatItemPassives::IsAttack(Skill))
    {
        Projectile->TryMealPierce = [Weak = TWeakObjectPtr<ACombatRoundCoordinator>(this), Index]() { return Weak.IsValid() && Weak->Inn.Pierce(Index); };
        Projectile->OnMealImpact.AddWeakLambda(this, [this, Skill](AUnitBase* Source, AUnitBase* Target, float Power)
        {
            if (!IsValid(Source) || !IsValid(Target)) return;
            const int32 Other = FindUnitIndex(Target->UnitIndex);
            if (!View.Units.IsValidIndex(Other)) return;
            FCombatRoundSkill Attack = Skill;
            if (Source->CharacterEquipment && Source->CharacterEquipment->HasEquipmentLoadout()) CombatSkillExecution::ResolveEquippedPower(Source->CharacterEquipment->GetEquipment(), Attack);
            const auto& Tags = Skill.Variant.UnitId == INDEX_NONE ? Skill.EffectTags : Skill.Variant.OriginalTags;
            const float Share = Skill.Power > 0.f ? Power / Skill.Power : 0.5f;
            const float Base = (Attack.Power + Source->GetAttackStatBonus(Tags)) * Skill.Variant.PowerScale * Share;
            const bool bPhysical = CombatSkillExecution::IsPhysical(Skill.EffectTags);
            const auto& Type = bPhysical ? ProjectACombatTags::Skill_Element_Physical : ProjectACombatTags::Skill_Attack_Magic;
            ApplyStatusDamage(Other, Source, Type, bPhysical ? ScaleNormalDamage(Other, Base) : Base, TEXT("구름 수플레"));
        });
    }
    if (Actions.IsValidIndex(Index)) ++Actions[Index].PendingSkillImpacts;
    Projectile->OnImpact.AddWeakLambda(this, [this, Skill, Projectile, Index](AUnitBase* Source, AUnitBase* Target, float Damage)
    {
        if (Source == Target && Projectile->IsReflected())
        {
            FairEvents.Reflect(Index, Skill, Damage);
            return;
        }
        FCombatRoundSkill ImpactSkill = Skill;
        if (Skill.Power > 0.f) ImpactSkill.Variant.PowerScale *= Damage / Skill.Power;
        ApplyHit(Source, Target, ImpactSkill, Projectile->SharedCast.Get());
    });
    Projectile->OnBranch.AddWeakLambda(this, [this, Index, Skill](ACombatRoundProjectile* Child)
    {
        RegisterRoundProjectile(Child, Index, Skill);
    });
    Projectile->OnResolved.AddWeakLambda(this, [this, Index](ACombatRoundProjectile* Resolved)
    {
        if (Actions.IsValidIndex(Index)) Actions[Index].PendingSkillImpacts = FMath::Max(0, Actions[Index].PendingSkillImpacts - 1);
        HandleProjectileResolved(Resolved);
    });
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

ECombatResult ACombatRoundCoordinator::GetSurvivalResult() const
{
    bool bPlayersAlive = false;
    bool bEnemiesAlive = false;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        if (Entry.CompanionTag.IsValid() && !Entry.bTurned) continue;
        if (Entry.bEnemy) bEnemiesAlive = true;
        else bPlayersAlive = true;
        if (bPlayersAlive && bEnemiesAlive) return ECombatResult::None;
    }
    return bPlayersAlive ? ECombatResult::Victory : ECombatResult::Defeat;
}

void ACombatRoundCoordinator::FinishRoundIfSettled()
{
    if (View.Phase != ECombatRoundPhase::Resolving || !Projectiles.IsEmpty() || !ActiveEffects.IsEmpty()) return;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (!CombatRoundRules::IsTerminal(Entry.ActionPhase)) return;
    }
    // Manual combat resolves burn and poison once after all actions and projectiles settle. Auto battle uses a separate damage interval.
    // 화상과 중독은 수동 전투에서 행동과 투사체가 정리된 뒤 한 번 처리하며 자동 전투에서는 별도 피해 주기를 따릅니다.
    if (!bAutoBattle) ApplyRoundEndStatuses();
    const ECombatResult Result = GetSurvivalResult();
    if (Result == ECombatResult::None)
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
        // No further step runs after the finish, so stop a unit that walked into range during this one.
        // 종료 뒤에는 스텝이 돌지 않으므로 이번 스텝에 사거리로 걷던 유닛을 여기서 멈춥니다.
        if (Actions[Index].bEnteringRange && IsValid(View.Units[Index].Unit)) View.Units[Index].Unit->SetRoundMovementVelocity(FVector::ZeroVector);
        Actions[Index].bEnteringRange = false;
    }
    Companions.Finish(*this);
    View.Phase = ECombatRoundPhase::Finished;
    View.Message = FText::FromString(Result == ECombatResult::Victory ? TEXT("승리") : TEXT("패배"));
    PublishState();
    OnCombatFinished.Broadcast(Result);
}
