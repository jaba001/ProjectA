#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemPassives.h"
#include "Combat/Round/CombatRoundTypes.h"

struct FRunEquipmentVisual;

namespace CombatItemPassives
{
    using RunItemPassives::FRule;

    inline constexpr double ControlRecoverySeconds = 3.0;
    inline constexpr double BoltBurstRadiusCm = 200.0;

    struct FActivation
    {
        int32 Count = 0;
        double ReadyAt = 0.0;

        bool CanActivate(const FRule& Rule, double Now) const
        {
            return Now >= ReadyAt
                && (Rule.Limit == 0
                    || Count < Rule.Limit);
        }

        void Record(const FRule& Rule, double Now)
        {
            ++Count;
            ReadyAt = Now + Rule.Interval;
        }
    };

    // Per-target triggers and movement records expire with this combat.
    // 대상별 발동 기록과 위치 기록은 이번 전투에서만 유지합니다.
    struct FAdditionalState
    {
        TMap<FGameplayTag, TMap<int32, FActivation>> TargetCooldowns;
        TSet<int32> BleedingEnemies;
        FGameplayTag BonusStat;
        float StatBonus = 0.f;
        int32 NextSpellDiscount = 0;
        float Healing = 0.f;
        double SlowedUntil = 0.0;
        float SlowFraction = 0.f;
        int32 SideTarget = INDEX_NONE;
        int32 PrimedSideTarget = INDEX_NONE;
        FVector SideOrigin = FVector::ZeroVector;
        float SideTravel = 0.f;
        int32 DistanceTarget = INDEX_NONE;
        double DistanceDeadline = 0.0;
        float Separation = 0.f;
        bool bDistancePrimed = false;
        double PackHitTime = -100.0;
        int32 PackHitSource = INDEX_NONE;
        int32 PackHitCast = INDEX_NONE;
        int32 HeavyTarget = INDEX_NONE;
        float HeavyPower = 0.f;
        FVector HeavyOrigin = FVector::ZeroVector;
        FVector HeavyDirection = FVector::ZeroVector;
    };

    // One equipped item's data-defined hit effects. Cast records reset with each cast; the rest last for this combat.
    // 장비 하나의 데이터 정의 적중 효과 기록입니다. 시전 기록은 시전마다 지우고 나머지는 이번 전투 동안 유지합니다.
    struct FHitRuleState
    {
        FGameplayTag Tag;
        FGameplayTag Slot;
        TSet<int32> Seen;
        TSet<int32> CastTargets;
        int32 Casts = 0;
        int32 CastHits = 0;
    };

    struct FState
    {
        FGameplayTagContainer Tags;
        FAdditionalState Extra;
        TMap<FGameplayTag, FActivation> Cooldowns;
        TMap<int32, int32> Contacts;
        TArray<FHitRuleState> HitRules;
        TSet<int32> Poisoned;
        TSet<int32> Guarded;
        TSet<int32> Staggered;
        int32 ShockSource = INDEX_NONE;
        int32 ChillSource = INDEX_NONE;
        int32 BurnSource = INDEX_NONE;
        int32 SuccessfulCasts = 0;
        int32 LivingFoes = 0;
        int32 CastReach = 0;
        bool bCountsReach = false;
        bool bBurnFloor = false;
        bool bBoltBurst = false;
        double KeepPoisonUntil = 0.0;
        float GainedIntelligence = 0.f;
        double ControlHitUntil = 0.0;
        TSet<int32> Overtaken;
        TSet<int32> Retaliated;
        bool bWasControlled = false;
        bool bEnemyHealer = false;
        bool bHealer = false;
        float NextStationaryWard = 0.f;
        float NextGroupWard = 0.f;
        float WalkTotal = 0.f;
        TSet<int32> Approached;
        FGameplayTag Motion;
        int32 EvadePoints = 2;
        int32 AttackCount = 0;
        int32 SpellCount = 0;
        int32 LastAttackTarget = INDEX_NONE;
        bool bChangedAttackTarget = false;
        int32 LastTarget = INDEX_NONE;
        int32 LastHit = INDEX_NONE;
        int32 LastMelee = INDEX_NONE;
        int32 EvadedCasterId = INDEX_NONE;
        bool bEvadedProjectile = false;
        bool bAfterMelee = false;
        bool bAfterShot = false;
        bool bAfterSupport = false;
        bool bKilled = false;
        bool bMoved = false;
        bool bFirstWalk = true;
        bool bSpentLife = false;
        bool bMoving = false;
        bool bRetreating = false;
        bool bCoverAlly = false;
        bool bRetreated = false;
        double ThreatTime = 0.0;
        FVector ArcCenter = FVector::ZeroVector;
        float ArcSpeed = 0.f;
        FVector Destination = FVector::ZeroVector;
        FVector LastPosition = FVector::ZeroVector;
        TOptional<FVector> FirstShot;
        float MotionSpeed = 0.f;
        float Distance = 0.f;
        float Walked = 0.f;
        float BaseSpeed = 0.f;
        float Boost = 0.f;
        float ChargeCredit = 0.f;
        float Converted = 0.f;
        float NextDamage = 0.f;
        float NextMultiplier = 1.f;
        float NextReduction = 0.f;
        float SpellBonus = 0.f;
        float MeleeBonus = 0.f;
        double BoostUntil = 0.0;
        double RevengeSpeedUntil = 0.0;
        double StillSince = 0.0;
        double WalkStart = -1.0;
        double EvadedUntil = 0.0;
        double CounterReady = 0.0;
        int32 CounterTarget = INDEX_NONE;
        int32 LandingAlly = INDEX_NONE;
        bool bCounterShot = false;
        double WardAt = -1.0;
        double HurtSince = -1.0;
        double ControlReady = 0.0;
        double ProtectedUntil = 0.0;
        double MoveEnd = 0.0;
        double KillBonusUntil = 0.0;
        double WoundUntil = 0.0;
        TWeakObjectPtr<AActor> Threat;
        FVector ThreatOrigin = FVector::ZeroVector;
        int32 ThreatCaster = INDEX_NONE;
        bool bProjectileThreat = false;

        void Equip(const FGameplayTagContainer& ItemTags);
        void EquipHitRules(const FGameplayTagContainer& ItemTags, FGameplayTag Slot);
        bool TryApplyControl(FGameplayTag Status, bool bEquipment, double Now, float StunSeconds);
        bool ConfirmEvade(int32 CasterId, bool bProjectile, double Now);
        bool Has(FName Effect) const;
        const FRule* FindEquippedRule(FName Effect) const;
        float Amount(FName Effect) const;
        bool Ready(FGameplayTag Tag, double Now) const;
        bool Use(FGameplayTag Tag, double Now);
        bool Use(FName Effect, double Now);
        bool UseOnTarget(FName Effect, int32 TargetId, double Now);
        int32 SpellCost(const FCombatRoundSkill& Skill) const;
        float SpeedScale(double Now) const;

    private:
        const FRule* FindReadyRule(FGameplayTag Tag, double Now) const;
    };

    bool IsAttack(const FCombatRoundSkill& Skill);
    bool IsShot(const FCombatRoundSkill& Skill);
    float Life(const FCombatRoundUnitView& Entry);
    float Fraction(const FCombatRoundUnitView& Entry);
    void Grant(FCombatRoundUnitView& Target, float Value, bool bHeal = false, AUnitBase* Source = nullptr);
    void Add(TArray<FCombatStatusApplication>& Statuses, FGameplayTag Status, int32 Value);
    void Add(FCombatRoundSkill& Skill, FGameplayTag Status, int32 Value);
    void Remove(FCombatRoundUnitView& Target, FGameplayTag Status);
    // Apply the applier's status bonuses and the receiver's status protection to every status the skill carries.
    // 스킬에 담긴 모든 상태에 부여자의 추가량과 받는 쪽의 상태 방어를 적용합니다.
    void LimitStatuses(FState& Owner, FState& Target, FCombatRoundUnitView& Defender, TArray<FCombatStatusApplication>& Statuses, double Now);
    // Collect the statuses and damage that the attacker's data-defined item effects add to this hit.
    // 공격자의 데이터 정의 장비 효과가 이번 적중에 더하는 상태와 피해를 모읍니다.
    void ApplyHitRules(FState& Owner, FCombatRoundUnitView& Defender, const FCombatRoundSkill& Hit, TArray<FCombatStatusApplication>& Riders, float& Damage);
    void AdjustHit(FState& Offense, FState& Defense, FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, FCombatRoundSkill& Skill, double Now, bool bPhysical);
    // Charge one bolt when a meteor reaches its second enemy, and spend the charge on the next bolt's first hit. Returns the damage that hit also deals around its target.
    // 운석이 두 번째 적을 맞히면 마력탄 한 번분을 충전하고 다음 마력탄의 첫 적중에 씁니다. 그 적중이 대상 주변에도 줄 피해를 돌려줍니다.
    float ResolveBoltBurst(FState& Owner, const FCombatRoundSkill& Hit);
    float AdjustHealing(const FState& Source, const FState& Target, const FCombatRoundUnitView& Recipient, float Power, double Now);
    float MitigatePhysicalHit(TConstArrayView<FRunEquipmentVisual> Equipment, const FState* Defense, const FCombatRoundUnitView& Defender, FCombatRoundSkill& Hit, double Now);
    void AfterHit(FState& Offense, FState& Defense, FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, FCombatRoundSkill& Skill, double Now, float Health, float Shield);
    void Start(FState& State, FCombatRoundUnitView& Unit);
    void Tick(FState& State, FCombatRoundUnitView& Unit, double Now);
    void BeginCast(FState& State, FCombatRoundUnitView& Unit, const FCombatRoundSkill& Skill, double Now);
    void ResolveAttackHits(FState& State, FCombatRoundUnitView& Unit, double Now);
    void FinishCast(FState& State, FCombatRoundUnitView& Unit, const FCombatRoundSkill& Skill, double Now);
}
