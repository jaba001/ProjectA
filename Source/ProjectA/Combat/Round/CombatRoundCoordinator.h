#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatReport.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatInnTable.h"
#include "Combat/Round/CombatFixedEvents.h"
#include "Combat/Round/CombatEarlyEvents.h"
#include "Combat/Round/CombatFairEvents.h"
#include "Combat/Round/CombatMiddleEvents.h"
#include "Combat/Round/CombatCompanions.h"
#include "Combat/Library/CombatBodySpacing.h"
#include "Game/Development/CombatDebugSkillTiming.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunTownEffects.h"
#include "Types/CombatResult.h"
#include "CombatRoundCoordinator.generated.h"

class ACombatArena;
class ACombatRoundProjectile;
struct FCombatProjectileCast;
class ACombatSkillEffectActor;
class ACombatGridTile;
class APlayerController;
class AUnitBase;
class ACombatManager;
class UAS_Unit;
class USkillDefinitionDataAsset;
class URunStateSubsystem;
struct FCombatCheckpointData;
namespace CombatPlanValidation
{
    struct FState;
}

DECLARE_MULTICAST_DELEGATE_OneParam(FOnRoundCombatFinished, ECombatResult);
DECLARE_MULTICAST_DELEGATE(FOnRoundStateChanged);

// Owns combat resolution: cooldown auto battle in the main flow, and round planning and scheduled actions in DebugCombat.
// 전투 판정을 소유합니다: 기본 흐름은 쿨타임 자동 전투이며 DebugCombat은 라운드 계획·예약 행동을 유지합니다.
UCLASS()
class PROJECTA_API ACombatRoundCoordinator : public AActor
{
    GENERATED_BODY()

public:
    ACombatRoundCoordinator();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    bool InitializeFromCombat(ACombatManager* InManager, FText& OutError);
    bool CapturePlanningCheckpoint(FCombatCheckpointData& OutCheckpoint, FText& OutError) const;
    bool RestorePlanningCheckpoint(const FCombatCheckpointData& Checkpoint, FText& OutError);
    bool CanRetryPlanningCheckpoint() const { return View.Phase == ECombatRoundPhase::Planning && bLockRetryBlocked; }
    bool RetryPlanningCheckpoint(FText& OutError);
    bool IsRoundSessionActive() const;
    void SuspendRound();
    void StopRound();
    FOnRoundCombatFinished OnCombatFinished;
    FOnRoundStateChanged OnRoundStateChanged;
    int32 GetParticipantSlot(const APlayerController* Controller) const;
    bool SubmitPlan(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, const FCombatRoundCommand& Command, FText& OutError);
    bool SetParticipantReady(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, bool bReady, FText& OutError);
    bool CanPlanCommand(const FCombatRoundCommand& Command, FText& OutError) const;
    // Edit only a stationary owned unit in the isolated development battle.
    // 독립 개발 전투에서 정지한 소유 유닛만 편집합니다.
    bool CanEditDebugUnit(APlayerController* Controller, int32 UnitId, FText& OutError) const;
    bool SetDebugUnitSkills(APlayerController* Controller, int32 UnitId, const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Definitions, FText& OutError);
    bool GetDebugSkillTiming(int32 UnitId, FName SkillId, FCombatDebugSkillTiming& OutCurrent, FCombatDebugSkillTiming& OutOriginal, FSoftObjectPath& OutAsset, FText& OutError) const;
    bool SetDebugSkillTiming(APlayerController* Controller, int32 UnitId, FName SkillId, const FCombatDebugSkillTiming& Timing, FText& OutError);
    bool ResetDebugSkillTiming(APlayerController* Controller, int32 UnitId, FName SkillId, FText& OutError);
    void ApplyDebugSkillTimingOverride(FCombatRoundSkill& Skill) const;
    void NotifyDebugEquipmentChanged(APlayerController* Controller, int32 UnitId);
    // Change a living ally or enemy's health during standalone debug planning without changing its life cycle.
    // 독립 디버그 계획 단계에서 생존한 아군 또는 적군의 생명주기를 변경하지 않고 체력을 설정합니다.
    bool CanSetDebugUnitHealth(APlayerController* Controller, int32 UnitId, FText& OutError) const;
    bool SetDebugUnitHealth(APlayerController* Controller, int32 UnitId, float MaxHP, float CurrentHP, FText& OutError);
    bool CanReviveDebugUnit(APlayerController* Controller, int32 UnitId, FText& OutError) const;
    bool ReviveDebugUnit(APlayerController* Controller, int32 UnitId, FText& OutError);
    bool CanAddDebugUnit(APlayerController* Controller, bool bEnemy, FText& OutError) const;
    ACombatGridTile* FindDebugSpawnTile(bool bEnemy) const;
    bool AddDebugUnit(APlayerController* Controller, AUnitBase* Unit, FText& OutError);
    bool IsValidUnitTarget(int32 SourceUnitId, FName SkillId, int32 TargetUnitId) const;
    const FCombatRoundView& GetView() const { return View; }
    const TArray<FCombatRoundSkill>& GetSkills() const { return Skills; }
    const FCombatRoundSkill* FindSkill(FName SkillId, int32 UnitId = INDEX_NONE) const;
    ACombatArena* GetArena() const { return Arena; }
    // Every unit uses ready skills on cooldown without human planning.
    // 모든 유닛이 인간 계획 없이 준비된 스킬을 쿨타임마다 사용합니다.
    const FCombatReport& GetCombatReport() const { return CombatReport; }
    // Report units and their running totals, replicated so every participant's live meter reads the server's own aggregation.
    // 전투 기록의 유닛과 누적 합계이며 모든 참가자의 실시간 미터가 서버 집계를 그대로 읽도록 복제합니다.
    const TArray<FCombatReportUnit>& GetLiveUnits() const { return LiveUnits; }
    const TArray<FCombatReportTotals>& GetLiveTotals() const { return LiveTotals; }
    bool IsAutoBattle() const { return bAutoBattle; }
    // DebugCombat toggle: start from planning; stop lets current actions finish, then reopens planning.
    // DebugCombat 토글: 계획 단계에서 시작하고, 정지는 진행 중 행동을 마친 뒤 계획 단계를 다시 엽니다.
    bool SetDebugAutoBattle(APlayerController* Controller, bool bRun, FText& OutError);
    bool IsDebugAutoStopRequested() const { return bDebugAutoStopRequested; }
    // Server-synchronized seconds; auto battle actions begin at GetAutoBattleStartTime().
    // 서버와 맞춘 시각(초)이며 자동 전투 행동은 GetAutoBattleStartTime()에 시작합니다.
    double GetCombatServerTime() const;
    double GetAutoBattleStartTime() const { return AutoBattleStartTime; }

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FCombatKnockbackTest;
    friend class FCombatSurroundTest;
    friend class FCombatTownEffectsTest;
    friend class FCombatTownClassesTest;
    friend class FCombatTownConstraintsTest;
    friend class FEquipmentStatusPowerHitTest;
    friend class FCombatEquipmentMovementTest;
    friend struct FCombatPassiveConditionFixture;
    friend class FCombatInnTableTest;
    friend class FCombatFixedEventsTest;
    friend class FCombatCompanionsTest;
    friend class FCombatEquipmentPresentationTest;
    friend class FCombatAutoTacticsTest;
    friend class FCombatLethalEquipmentTest;
    friend class FCombatStatusDamageOrderTest;
    friend class FCombatGearStatusTickTest;
    friend class FCombatShieldLinksTest;
    friend class FCombatEquippedCatalogTest;
    friend class FCombatSkillHasteChargeTest;
    friend class FCombatManaRegenTest;
    friend class FCombatSkillHasteCastTest;
    friend class FCombatStatisticsAttributionTest;
    friend class FCombatMonsterArmorTest;
    friend class FCombatTownEnemyStatusTest;
#endif
    struct FActionRuntime
    {
        FVector OriginalLocation = FVector::ZeroVector;
        FVector AimLocation = FVector::ZeroVector;
        double PhaseStarted = 0.0;
        double MontageStartedAt = 0.0;
        double MontageRecoverySeconds = 0.0;
        CombatSkillExecution::FWeaponTraceState WeaponTrace;
        TOptional<CombatSkillExecution::FChargeState> Charge;
        TOptional<FCombatRoundSkill> PreparedVariant;
        int32 NextMeleeStrike = 0;
        bool bMeleeSequenceHit = false;
        TMap<int32, FVector> Backsteps;
        bool bReleased = false;
        // Track only this caster's pending effects; other units must not delay its local camera return.
        // 다른 유닛이 로컬 카메라 복귀를 지연하지 않도록 이 시전자의 대기 효과만 추적합니다.
        int32 PendingSkillImpacts = 0;
        bool bAwaitingAttackHits = false;
        int32 PendingAmmoCost = 0;
        bool bHasSkillImpact = false;
        bool bMontageStarted = false;
        bool bTrackMontageCompletion = false;
        bool bFailed = false;
        int32 EffectiveTargetUnitId = INDEX_NONE;
        TArray<FIntPoint> MovePath;
        // Walking around other bodies: the kept turn direction, the place picked around the target, the progress toward it and whether the unit waits for a place.
        // 다른 몸을 돌아 걷는 상태로, 유지 중인 회전 방향과 대상 둘레에서 고른 자리, 그 자리까지의 진척, 자리를 기다리는지를 담습니다.
        int32 SteerSide = 0;
        double SteerUntil = 0.0;
        int32 StandTarget = INDEX_NONE;
        TOptional<float> StandAngle;
        FVector2D StandClaim = FVector2D::ZeroVector;
        double StandClaimedAt = -1.0;
        FVector2D StandGoal = FVector2D::ZeroVector;
        double StandDistance = -1.0;
        double StandProgressAt = 0.0;
        bool bHolding = false;
        // Walking toward an enemy until a ranged basic attack reaches it; no cast is running yet.
        // 원거리 기본기가 닿을 때까지 적에게 걷는 중이며 아직 시전은 시작하지 않았습니다.
        bool bEnteringRange = false;
    };

    UPROPERTY(Replicated)
    FCombatRoundView View;

    UPROPERTY(Replicated)
    TArray<FCombatRoundSkill> Skills;

    UPROPERTY(Transient)
    TMap<FName, FCombatDebugSkillTiming> DebugSkillTimingOverrides;

    // Soft references in skill profiles must not release prepared systems before their first cast.
    // 스킬 프로필의 소프트 참조가 첫 시전 전에 준비된 시스템을 해제하지 않도록 유지합니다.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UObject>> PreparedSkillVisualAssets;

    UPROPERTY(Replicated)
    bool bAutoBattle = false;

    UPROPERTY(Replicated)
    bool bDebugAutoStopRequested = false;

    UPROPERTY(Replicated)
    double AutoBattleStartTime = 0.0;

    float IntroSeconds = 2.5f;
    void ScheduleAutoBattleIntro();
    FCombatReport CombatReport;
    void RegisterReportUnit(int32 Index);
    void RecordCombatEffect(int32 SourceId, const FText& Action, ECombatReportKind Kind, const FCombatReportEvent& Effect, const FCombatReportSource& Origin, int32 TargetIndex);

    UPROPERTY(Replicated)
    TArray<FCombatReportUnit> LiveUnits;

    UPROPERTY(Replicated)
    TArray<FCombatReportTotals> LiveTotals;

    // Number of recorded effects the replicated totals already contain; they are copied again only after it changes.
    // 복제한 합계에 이미 반영된 효과 수이며 이 값이 바뀐 뒤에만 합계를 다시 복사합니다.
    int32 PublishedReportEvents = INDEX_NONE;
    void PublishLiveReport();

    // One unit's skill charge: every skill of the unit reads the same gathered value against its own gauge.
    // 유닛 하나의 스킬 충전이며 유닛의 모든 스킬이 같은 누적값을 자기 게이지와 비교합니다.
    struct FSkillCharge
    {
        float Value = 0.f;
        double NextTick = 0.0;

        // MP gathered below one whole point.
        // 아직 1점이 되지 않은 MP입니다.
        float Mana = 0.f;
    };
    void RegenerateMana(int32 Index);

    // Auto battle runtime: each unit's skill charge, stun end, the last enemy that hit each unit and the next status pulse.
    // 자동 전투 런타임: 유닛별 스킬 충전, 스턴 종료 시각, 유닛을 마지막으로 때린 적, 다음 상태 펄스입니다.
    TArray<FSkillCharge> Charges;
    RunPveDifficulty::FAttackTuning EnemyAttack;
    // Statuses every enemy's direct hits apply in this town's quest. Empty in any fight that is not a quest PvE.
    // 이 마을 퀘스트에서 모든 적의 직접 적중이 거는 상태이며 퀘스트 PvE가 아닌 전투에서는 비어 있습니다.
    TArray<FRunTownEnemyStatus> EnemyHitStatuses;
    // When each unit can take each of those statuses again, shared by all enemies: one row per unit, one column per status.
    // 유닛마다 각 상태를 다시 받을 수 있는 시각이며 적 전체가 공유합니다. 유닛이 행, 상태가 열입니다.
    TArray<double> EnemyHitStatusReadyAt;
    void ApplyEnemyHitStatuses(int32 Index, int32 SourceIndex);
    TArray<CombatItemPassives::FState> Passives;
    friend struct FCombatInnTable;
    FCombatInnTable Inn;
    friend struct FCombatFixedEvents;
    FCombatFixedEvents FixedEvents;
    friend struct FCombatEarlyEvents;
    FCombatEarlyEvents EarlyEvents;
    friend struct FCombatFairEvents;
    friend class FCombatFairEventsTest;
    FCombatFairEvents FairEvents;
    friend struct FCombatMiddleEvents;
    FCombatMiddleEvents MiddleEvents;
    friend struct FCombatCompanions;
    FCombatCompanions Companions;
    void UpdateEquipment(int32 Index, float StepSeconds);
    void WatchAreaEvade(ACombatSkillEffectActor* Effect, int32 Index, int32 CasterId, FVector Origin);
    bool TryEquipmentMove(int32 Index, const FCombatRoundCommand* Proposed);

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastEquipmentRoll(AUnitBase* Unit, float Duration);

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastFirearmMotion(AUnitBase* Unit, FName SkillId, bool bReload, float Duration);

    bool UpdateFirearmReload(int32 Index);
    void ReleaseFirearm(int32 Index, const FCombatRoundSkill& Skill);
    void RecordFirearmShot(int32 Index, const FCombatRoundSkill& Skill);
    void SettleFirearm(int32 Index);

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastEquipmentBlink(FVector_NetQuantize StartFeet, FVector_NetQuantize EndFeet);

    // Answer the end of the wearer's first stun with one move away from the last attack target.
    // 착용자의 첫 스턴이 끝나면 직전 공격 대상에게서 멀어지는 이동을 한 번 합니다.
    bool TrySleepwalk(int32 Index);
    void StartAdditionalEquipment(int32 Index);
    bool TriggerCastPassives(int32 Index, const FCombatRoundSkill& Skill);
    void TrackEquipmentMovement(int32 Index, const FVector& From, const FVector& To);
    void ModifyEquipmentHit(int32 SourceIndex, int32 Index, FCombatRoundSkill& Skill, bool bPhysical);
    void RememberEquipmentHit(int32 SourceIndex, int32 Index, const FCombatRoundSkill& Skill, float HealthBefore, bool bDirect);
    void FinishAdditionalEquipment(int32 Index, const FCombatRoundSkill& Skill);
    void ShareEquipmentDamage(int32 Index, AUnitBase* Source, float& Damage);
    // Combat speed of the unit with the Agility its team's equipment lends for this combat.
    // 같은 편 장비가 이번 전투 동안 빌려주는 민첩을 더한 유닛의 전투 속도입니다.
    float GetEquippedSpeed(int32 Index) const;
    void HandleEquipmentImpact(int32 Index, int32 SourceIndex, FCombatRoundSkill& HitSkill, float Health, float Shield, bool bDirectDamage);
    bool PreventFatal(int32 Index, float& Amount);
    void HandleLethalDamage(const UAS_Unit* Attributes, float& Damage, int32 Index);
    void HandleEquipmentHealing(int32 SourceId, FName SkillId, float Healed, float Excess, int32 TargetIndex);
    void HandleShieldAbsorbed(float Absorbed, int32 Index);
    void HandleShieldGranted(int32 SourceId, float Amount, int32 Index);
    void PrepareInnShield(float& Amount, int32 Index) { Inn.Ward(Index, Amount); }
    void BeginShieldLinkCast(int32 Index, const FCombatRoundSkill& Skill);
    TArray<double> ActionBlockedUntil;
    // Auto-battle chill applications per unit, each with its own expiry.
    // 자동 전투에서 유닛마다 걸린 냉각이며 각각 만료 시각을 가집니다.
    TArray<TArray<CombatStatusRules::FChillStack>> ChillStacks;
    TArray<int32> LastAttackerUnitId;
    TArray<FCombatAutoChoiceMemory> AutoChoiceMemory;
    double NextStatusDamageTime = 0.0;
    double NextStatusPulse = 0.0;
    int32 NextExhaustionSecond = 0;
    int32 ExhaustionRampSecond = 0;
    float StatusDamageIntervalSeconds = 1.f;
    float StatusPulseSeconds = 3.f;
    float StunSeconds = 1.f;
    void PrepareActionRuntime(int32 Index);
    void ResetAutoBattleRuntime();
    void ApplyAutoPlanningBoundary();
    // Charge this unit needs to use the skill: cooldown seconds × gauge after the enemy charge scale and equipment adjustments.
    // 이 유닛이 스킬을 쓰는 데 필요한 충전이며 적 충전 배율과 장비 보정을 적용한 쿨타임(초) × 게이지입니다.
    float GetChargeGauge(int32 Index, const FCombatRoundSkill& Skill) const;
    // Seconds until the tick that fills the skill's gauge at the unit's current speed; zero or less once it is filled.
    // 유닛의 현재 속도로 스킬 게이지가 차는 틱까지 남은 초이며 이미 찼으면 0 이하입니다.
    double GetRemainingCharge(int32 Index, const FCombatRoundSkill& Skill) const;
    void AdvanceSkillCharges();
    // Cast time since the phase began, measured in authored skill seconds; the action's time scale makes it run faster or slower than real time.
    // 시전 단계 시작 후 지난 시간을 스킬 작성 기준 초로 돌려주며 행동의 시간 배율에 따라 실제 시간보다 빠르거나 느리게 흐릅니다.
    double GetCastElapsed(int32 Index) const;
    void AdvanceAutoStatusPulse();
    void AdvanceExhaustion();
    // Town effects of each unit combined for this combat, with the stream their random choices use.
    // 이번 전투에서 유닛마다 합산한 마을 효과와 무작위 선택에 쓰는 난수열입니다.
    TArray<RunTownEffects::FRule> TownRules;
    // Combat state of the class changes: cocoon seal, stealth, ambush and transformation.
    // 전직이 전투 중에 쓰는 고치 봉인·은신·기습·변신 상태입니다.
    struct FTownState
    {
        double SealUntil = 0.0;
        double StealthUntil = 0.0;
        bool bHidden = false;
        bool bAmbush = false;
        bool bTransformed = false;

        // Constraint state: whether this unit was alive last step, who struck it last, mourning and the firework chain.
        // 제약이 쓰는 상태로, 직전 단계의 생존 여부·쓰러뜨린 유닛·슬픔·연속 폭죽을 기록합니다.
        bool bWasAlive = false;
        bool bFoodReady = false;
        bool bUsedSilver = false;
        int32 Killer = INDEX_NONE;
        double GriefUntil = 0.0;
        double LastFirework = -1.0;
        int32 FireworkChain = 0;
    };
    TArray<FTownState> TownStates;
    TArray<FName> LastTownSkill;
    FRandomStream TownRandom;
    int32 NextTownDrainSecond = 1;
    void StartTownEffects();
    void AdvanceTownEffects();
    void UpdateTownForms();
    // Handle every unit that fell since the last call: fireworks, mourning and the end of the festival.
    // 지난 호출 뒤 쓰러진 유닛마다 폭죽·슬픔·축제의 끝을 처리합니다.
    void ResolveTownDeaths();
    void LaunchTownFirework(int32 Fallen);
    void StunTownUnit(int32 Index, float Seconds, const FText& Reason);
    void RecordTownKill(int32 Index, int32 KillerIndex);
    int32 FindTownPartner(int32 Index) const;
    float GetTownActionSpeed(int32 Index) const;
    // Damage one use of the unit's strongest attack skill deals before the target's defenses.
    // 대상의 방어를 적용하기 전, 이 유닛의 가장 강한 공격 스킬 한 번의 피해입니다.
    float GetTownStrongestAttack(int32 Index) const;

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastTownFirework(FVector_NetQuantize Location, float RadiusCm);

    bool IsTownHidden(int32 Index) const { return TownStates.IsValidIndex(Index) && TownStates[Index].bHidden; }
    bool IsTownSealed(int32 Index) const { return TownStates.IsValidIndex(Index) && SimulationTime < TownStates[Index].SealUntil; }
    void RevealTownUnit(int32 Index);
    void SetTownAmbush(int32 Index, bool bAttack);
    bool IsFreeTownSkill(int32 Index, const FCombatRoundSkill& Skill) const;
    float ScaleTownDamage(int32 SourceIndex, int32 Index, float Power, const FCombatRoundSkill* Skill = nullptr);
    FCombatRoundCommand ChooseTownCommand(int32 Index, TFunctionRef<FCombatRoundCommand()> Choose, const bool& bWaiting, int32& OutForcedTarget);
    void AdvanceUnitStatusBoundary(FCombatRoundUnitView& Entry);
    // Expire timed chill and apply the current chill to the unit's speed at once.
    // 시간이 지난 냉각을 풀고 현재 냉각을 유닛 속도에 바로 반영합니다.
    void UpdateChill(int32 Index);
    void TryStartAutoAction(int32 Index, float StepSeconds = 0.f);
    // Initialization helpers for InitializeFromCombat; they run in the same order and keep the same early returns.
    // InitializeFromCombat의 초기화 보조 함수이며 같은 순서와 같은 조기 반환을 유지합니다.
    void CollectParticipants(ACombatManager* InManager);
    bool AppendUnitSkills(AUnitBase* Unit, URunStateSubsystem* Run, const FSoftObjectPath& UnarmedSkillPath, float DefaultCooldown, FCombatRoundUnitView& Entry, FText& OutError);
    bool AppendConsumableSkills(AUnitBase* Unit, float DefaultCooldown, FCombatRoundUnitView& Entry, FText& OutError);

    UPROPERTY(Replicated)
    TObjectPtr<ACombatArena> Arena = nullptr;

    UPROPERTY()
    TObjectPtr<ACombatManager> CombatManager = nullptr;

    UPROPERTY()
    TArray<TObjectPtr<APlayerController>> Participants;

    UPROPERTY()
    TArray<TObjectPtr<ACombatRoundProjectile>> Projectiles;

    UPROPERTY()
    TArray<TObjectPtr<ACombatSkillEffectActor>> ActiveEffects;

    TMap<int32, CombatSkillVariants::FState> VariantStates;
    void AdvanceVariants(int32 Index);
    TArray<FActionRuntime> Actions;
    double SimulationTime = 0.0;
    double MontageClock = 0.0;
    double Accumulator = 0.0;
    bool bCleaningUp = false;
    bool bLockRetryBlocked = false;
    CombatStatusRules::FTuning StatusTuning;

    // Each slot only needs a view that already contains its own last accepted change; others' edits never invalidate it.
    // 각 슬롯은 자신의 마지막 승인 변경이 반영된 화면만 기준으로 하면 되며 다른 참가자의 변경으로 무효화되지 않습니다.
    uint32 PublishedSignature = 0;
    TArray<int32> SlotRevisionFloors;
    // True only while the durable checkpoint holds a human readiness that a later edit must withdraw on disk.
    // 이후 편집이 디스크에서 철회해야 하는 인간 준비가 영속 체크포인트에 있을 때만 참입니다.
    bool bHumanReadyPersisted = false;
    static bool CanChangeReady(const FCombatRoundUnitView& Entry);
    bool HasOwnerReady(int32 OwnerSlot) const;
    void SetOwnerReady(int32 OwnerSlot, bool bReady);
    bool AreLivingUnitsReady() const;
    bool CommitPlanEdit(APlayerController* Controller, const FCombatRoundView& PreviousView, bool bClearedSavedReady, FText& OutError);
    bool IsRevisionCurrentForSlot(int32 Slot, int32 Revision) const;
    void MarkSlotRevision(int32 Slot);
    void ResetSlotRevisions();

    // Status rules connect only at hit, tactical movement, round end, planning boundaries and the auto-battle status pulse.
    // 상태 규칙은 피격·전술 이동·라운드 종료·계획 경계·자동 전투 상태 펄스에서만 연결됩니다.
    bool TryBlockWaitingAction(int32 Index, const FText& Status);
    void ApplyStatusesFromHit(int32 Index, const FCombatRoundSkill& Skill, int32 SourceIndex = INDEX_NONE);
    int32 FindAdjacentUnit(int32 Index, float Range) const;
    void ApplyOpeningPassives();
    void UpdateEquipmentAuras(int32 Index);
    bool TriggerMonsterRules(RunItemHitRules::EEvent Event, int32 Index, int32 Other = INDEX_NONE, FGameplayTag Status = FGameplayTag(), int32 Value = 0, FCombatRoundSkill* Skill = nullptr);
    void ApplyMonsterSplash(const RunItemHitRules::FRule& Rule, int32 Index, int32 Center, float Power = 0.f);
    void UpdateMonsterRules(int32 Index);
    void ReadMonsterHit(int32 Index, int32 SourceIndex, const FCombatRoundSkill& Hit);
    void TrackMonsterWalk(int32 Index, FVector From, FVector To);
    void UpdateMonsterPulses(int32 Index);
    void ResolveMonsterStrike(int32 Index, int32 Other, const RunItemHitRules::FRule& Rule, const FCombatRoundSkill& Skill);
    void SettleMonsterAttack(int32 Index, const RunItemHitRules::FRule& Rule, CombatItemPassives::FHitRuleState& State);
    void MoveMonsterGear(int32 Index, int32 Target, float Distance, int32 Fallback);
    void SpreadBurnOnDeath(int32 Index);
    // Quiver effects add one non-triggering hit to the first arrow contact of a cast.
    // 화살통 효과는 시전의 첫 화살 적중에 추가 효과를 일으키지 않는 피해를 한 번 더합니다.
    void ResolveQuiverHit(int32 Index, int32 SourceIndex, AUnitBase* Source, float Power);
    // Armor applies to direct normal hits and to indirect normal damage such as reflection and shockwaves.
    // 방어도는 일반 직접 적중과 반사·충격파 같은 간접 일반 피해에 적용합니다.
    float MitigateNormalHit(int32 Index, FCombatRoundSkill& Hit, float Ignored);
    float ScaleNormalDamage(int32 Index, float Power);
    // Origin and Credits only describe the damage for the combat report: a status tag is always filed as that status, and a sourceless tick is divided between the units in Credits in the ratio of their parts.
    // Origin과 Credits는 전투 기록용 설명입니다. 상태 태그는 항상 해당 상태로 분류하며 원인자 없는 지속 피해는 Credits의 유닛들에게 몫의 비율로 나눠 귀속합니다.
    void ApplyStatusDamage(int32 Index, AUnitBase* Source, const FGameplayTag& Status, float Amount, const TCHAR* Action = nullptr, TArray<int32>* DeferredDeaths = nullptr, ECombatReportOrigin Origin = ECombatReportOrigin::Passive, TConstArrayView<FCombatStatusShare> Credits = TConstArrayView<FCombatStatusShare>());
    void ResolveStatusDeath(int32 Index);
    void ApplyRoundEndStatuses();
    void ClearStatuses(int32 Index);

    // Resolve server-only AI idling separately from the equipped skill catalogue.
    // 서버 전용 AI 대기는 장착 스킬 목록과 분리하여 해석합니다.
    const FCombatRoundSkill* FindCommandSkill(const FCombatRoundCommand& Command) const;
    CombatPlanValidation::FState BuildPlanningState(bool bCopySkills = false) const;
    void BeginActionResolution();
    void CleanupUnits();
    void BeginPlanning();
    bool LockPlans(FText& OutError);
    bool PersistPlanningCheckpoint(FText& OutError) const;
    void ResetDebugUnitPlan(int32 UnitIndex, const FText& Message, bool bPublish = true);
    ACombatGridTile* FindDebugReviveTile(int32 UnitIndex) const;
    bool CanModifyDebugRoster(APlayerController* Controller, FText& OutError) const;
    // True while a projectile or skill effect is still resolving, which blocks debug edits.
    // 투사체·스킬 효과가 아직 진행 중이면 참이며 디버그 변경을 막습니다.
    bool HasInFlightActivity() const;
    // True when the controller is a local participant allowed to register debug units in this standalone debug combat.
    // 컨트롤러가 이 독립 디버그 전투에서 디버그 유닛을 등록할 수 있는 로컬 참가자이면 참입니다.
    bool IsLocalDebugParticipant(APlayerController* Controller) const;
    // Resolve one equipped skill exactly as session setup does, so later debug rebuilds keep the same costs, cooldowns and AI tags.
    // 이후 디버그 재구성이 같은 비용·쿨타임·AI 태그를 유지하도록 세션 시작과 동일하게 장착 스킬 하나를 해석합니다.
    bool ResolveSessionSkill(USkillDefinitionDataAsset* Definition, const URunStateSubsystem* Run, float DefaultCooldown, const FSoftObjectPath& UnarmedSkillPath, FCombatRoundSkill& OutSkill, FText& OutError) const;
    // Resolve a skill for a Run-less debug rebuild using the same settings and unarmed asset as session setup.
    // 세션 시작과 같은 설정과 비무장 에셋으로 Run 없는 디버그 재구성용 스킬을 해석합니다.
    bool ResolveDebugSessionSkill(USkillDefinitionDataAsset* Definition, FCombatRoundSkill& OutSkill, FText& OutError) const;
    void AdvanceSimulation(float StepSeconds);
    void AdvanceAction(int32 Index, float StepSeconds);
    void AdvanceCharge(int32 Index, const FCombatRoundSkill& Skill, float StepSeconds);
    void ReleaseSkill(int32 Index, const FCombatRoundSkill& Skill);
    void AdvanceWeaponTrace(int32 Index, const FCombatRoundSkill& Skill);
    void AdvanceMeleeSequence(int32 Index, const FCombatRoundSkill& Skill);
    void StartRecovery(int32 Index, bool bFailed, const FText& Status);
    void FinishAction(int32 Index, bool bFailed, const FText& Status);
    void ResolvePendingAttackHits(int32 Index);
    ECombatResult GetSurvivalResult() const;
    void FinishRoundIfSettled();
    // The per-frame publish passes false so observers rebuild their views only when gameplay-visible state changed.
    // 프레임마다 하는 게시는 false를 넘겨 게임에 보이는 상태가 바뀐 경우에만 관찰자가 화면을 다시 만들게 합니다.
    void PublishState(bool bNotifyUnchanged = true);
    bool HasExecutionAuthority() const;
    bool ValidateRequest(APlayerController* Controller, FGuid CombatId, int32 RoundNumber, int32 Revision, FText& OutError) const;
    bool ValidateCommand(const FCombatRoundCommand& Command, FText& OutError) const;
    bool ValidateCommand(const CombatPlanValidation::FState& State, const FCombatRoundCommand& Command, FText& OutError, float SupportStep = 0.f, bool bIgnoreRange = false) const;
    bool IsValidUnitTarget(const CombatPlanValidation::FState& State, int32 SourceUnitId, FName SkillId, int32 TargetUnitId, float SupportStep = 0.f, bool bIgnoreRange = false) const;
    int32 FindUnitIndex(int32 UnitId) const;
    int32 FindNearestEnemy(int32 SourceIndex, FName SkillId = NAME_None) const;
    // Living units are solid to each other: a step stops at another body, and an approach walks around it when steering.
    // 살아 있는 유닛은 서로 단단하여 걸음은 다른 몸 앞에서 멈추고, 접근 이동은 steer일 때 그 몸을 돌아갑니다.
    bool MoveUnitToward(int32 Index, FVector Destination, float Speed, float StepSeconds, bool bSteer = false);
    using FBodyList = TArray<CombatBodySpacing::FBody, TInlineAllocator<16>>;
    enum class EStandChoice : uint8
    {
        Stand,
        Walk,
        Wait
    };
    // Collect the other living bodies; settled-only skips units still walking to their own place.
    // 다른 생존 유닛의 몸을 모으며 settled-only는 아직 자기 자리로 걷는 유닛을 제외합니다.
    void GatherBodies(int32 Index, int32 IgnoredIndex, bool bSettledOnly, FBodyList& OutBodies) const;
    FVector LimitStepToBodies(int32 Index, const FVector& Step, const FVector* SteerGoal = nullptr);
    // Pick where a melee attacker stands around its target so attackers of one target spread around it instead of stacking.
    // 같은 대상을 노리는 근접 공격자가 한 점에 겹치지 않고 둘러서도록 대상 둘레에서 설 자리를 고릅니다.
    EStandChoice FindStandPoint(int32 Index, int32 TargetIndex, const FCombatRoundSkill& Skill, double ApproachRange, FVector& OutPoint);
    bool WalkToStandPoint(int32 Index, const FVector& StandPoint, float Speed, float StepSeconds);
    // Take one step toward an out-of-range enemy, going around the bodies in between.
    // 사거리 밖의 적을 향해 사이에 있는 몸을 돌아가며 한 스텝 걷습니다.
    void WalkIntoRange(int32 Index, int32 TargetIndex, bool bContinuing, float StepSeconds);
    void FaceStandTarget(int32 Index);
    void HoldForStandPoint(int32 Index);
    // Slide apart bodies left overlapping by a charge, a teleport or a spawn.
    // 돌진·순간이동·소환으로 겹친 채 남은 몸을 서로 밀어 떼어 놓습니다.
    void SeparateBodies(float StepSeconds);
    // A hit can push its surviving target away: the fixed step slides the unit by unit id and walking waits until it stops.
    // 피격은 생존한 대상을 밀어낼 수 있으며 고정 스텝이 유닛 ID별로 미끄러뜨리고 멈출 때까지 보행을 미룹니다.
    struct FKnockback
    {
        int32 SourceIndex = INDEX_NONE;
        float Traveled = 0.f;
        float PerMeter = 0.f;
        FVector Direction = FVector::ZeroVector;
        float Distance = 0.f;
        float Moved = 0.f;
        float Elapsed = 0.f;
    };
    TMap<int32, FKnockback> Knockbacks;
    void StartKnockback(int32 Index, const AUnitBase* Source, float DistanceCm);
    void AdvanceKnockbacks(float StepSeconds);
    struct FShockDischarge;
    void ApplyHit(AUnitBase* Source, AUnitBase* Target, const FCombatRoundSkill& Skill, FCombatProjectileCast* Shot = nullptr);
    void ResolveHit(AUnitBase* Source, AUnitBase* Target, const FCombatRoundSkill& Skill, FCombatProjectileCast* Shot, bool bShadow);
    void DischargeShock(int32 Index, int32 SourceIndex, AUnitBase* Source, AUnitBase* Target, bool bEquipment, FShockDischarge& Shock);
    void RegisterRoundProjectile(ACombatRoundProjectile* Projectile, int32 Index, const FCombatRoundSkill& Skill);
    void HandleProjectileResolved(ACombatRoundProjectile* Projectile);
    void HandleEffectResolved(ACombatSkillEffectActor* Effect);
    void ClearActiveEffects();
    void ClearProjectiles();
};
