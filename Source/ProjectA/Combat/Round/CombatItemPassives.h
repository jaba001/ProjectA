#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemPassives.h"
#include "Game/Run/RunFirearms.h"
#include "Combat/Round/CombatRoundTypes.h"

struct FRunEquipmentVisual;
struct FCombatProjectileCast;

namespace RunItemHitRules
{
    enum class EEvent : uint8;
    struct FRule;
}

namespace CombatItemPassives
{
    using RunItemPassives::FRule;

    inline constexpr double ControlRecoverySeconds = 3.0;
    inline constexpr double BoltBurstRadiusCm = 200.0;
    // Fixed parts of weapon effects whose main amount comes from the passive table.
    // 주 수치를 패시브 표에서 읽는 무기 효과의 고정 수치입니다.
    inline constexpr float BleedingLeechShare = 0.35f;
    inline constexpr float CastLeechLifeShare = 0.15f;
    inline constexpr float SipLimit = 8.f;
    inline constexpr float HymnHealBonus = 6.f;
    inline constexpr float PaperBirdRangeCm = 400.f;
    inline constexpr float PaperBirdSoloDamage = 8.f;
    inline constexpr double ReturnSlowSeconds = 3.0;
    inline constexpr int32 ScrapCost = 3;
    inline constexpr int32 ScrapAmmo = 2;
    // Fixed parts of armor and glove effects whose main amount comes from the passive table.
    // 주 수치를 패시브 표에서 읽는 갑옷·장갑 효과의 고정 수치입니다.
    inline constexpr float WalkShotCm = 200.f;
    inline constexpr float PincerRangeCm = 200.f;
    inline constexpr float ShareLimit = 40.f;
    inline constexpr float DuskLimit = 24.f;
    inline constexpr double DuskSeconds = 5.0;
    inline constexpr double StoredHealingSeconds = 8.0;
    // Armor that conditional effects add or remove, and the share of normal damage rune armor trades for one Strength.
    // 조건부 효과가 더하거나 깎는 방어도와 룬 각인 갑옷이 힘 1로 바꾸는 일반 피해 감소율입니다.
    inline constexpr float LastGuardArmor = 18.f;
    inline constexpr float GripArmor = 5.f;
    inline constexpr float FortifyArmor = 25.f;
    inline constexpr float PavingArmor = 11.f;
    inline constexpr float WeakenedArmor = 18.f;
    inline constexpr float ArmorPerStrength = 6.f;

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
        // Actives granted by the equipped shield and by the equipped staff or spellbook.
        // 장착한 방패가 준 액티브와 지팡이·마법서가 준 액티브입니다.
        FGameplayTagContainer ShieldActives;
        FGameplayTagContainer SpellActives;
        bool bShield = false;
        // The last melee active that landed, and the kind of the last spell cast.
        // 마지막으로 적중한 근접 액티브와 마지막으로 쓴 주문의 종류입니다.
        FName LastMeleeSkill;
        bool bAfterAttackSpell = false;
        bool bAfterSupportSpell = false;
        // Conditions of the current cast, fixed when it begins or ends because its hits can land later.
        // 적중이 나중에 일어날 수 있어 시전을 시작하거나 끝낼 때 정해 두는 이번 시전의 조건입니다.
        bool bSwapCast = false;
        bool bWalkShot = false;
        bool bRuneBolt = false;
        // The ally whose support active gave this unit its current shield.
        // 지금 남은 보호막을 지원 액티브로 준 아군입니다.
        int32 MendSource = INDEX_NONE;
        float Shared = 0.f;
        float DuskWard = 0.f;
        double DuskUntil = 0.0;
        float GainedStrength = 0.f;
        float SpeedBonus = 0.f;
        // A stun was seen and its end has not been answered yet.
        // 스턴에 걸렸고 그 종료에 아직 반응하지 않았습니다.
        bool bStunSeen = false;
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
        // Consecutive casts and hits on one enemy, and the last time a standing-still row triggered.
        // 같은 적에게 이어진 시전·적중 횟수와 정지 조건 행이 마지막으로 발동한 시각입니다.
        int32 CastTarget = INDEX_NONE;
        int32 CastStreak = 0;
        int32 HitTarget = INDEX_NONE;
        int32 HitStreak = 0;
        double StillUsedAt = -1.0;
        // Battle triggers persist across casts, separately for each worn item.
        // 전투 중 한 번만 발동하는 조건은 시전이 끝나도 장착물마다 따로 보관합니다.
        TSet<const RunItemHitRules::FRule*> Spent;
        int32 HitCount = 0;
        int32 IncomingCount = 0;
        int32 PriorAttacker = INDEX_NONE;
        int32 PriorEnemy = INDEX_NONE;
        bool bPrimed = false;
        float Travel = 0.f;
        double StationaryStart = -1.0;
        int32 StationaryHits = 0;
        TMap<const RunItemHitRules::FRule*, int32> TriggerCounts;
        double ReadyTime = 0.0;
        double NextHeal = 0.0;
        int32 Heals = 0;
        float HealAmount = 0.f;
        float WalkThreshold = 0.f;
        float ApproachBonus = 0.f;
        int32 MarkedId = INDEX_NONE;
        bool bPrimeNext = false;
        bool bApproaching = false;
        bool bInRange = false;
        TSet<int32> Tracked;
        float StoredPower = 0.f;
        bool bInCast = false;
        int32 GuardHits = 0;
        float SpeedUntilWalk = 0.f;
        float ActiveSpeed = 0.f;
        int32 ApproachedTarget = INDEX_NONE;
        int32 Approaches = 0;
        int32 LastMarkedCast = INDEX_NONE;
        float GuardWalkEnd = 0.f;
    };

    // Deferred applications carry compact combat data, never a pointer to a transient skill or a unit.
    // 지연 효과에는 임시 기술이나 유닛 포인터를 보관하지 않고 판정에 필요한 값만 담습니다.
    struct FEquipPulse
    {
        FVector Start = FVector::ZeroVector;
        FVector Center = FVector::ZeroVector;
        int32 Target = INDEX_NONE;
        double Next = 0.0;
        double End = 0.0;
        float Power = 0.f;
        float Radius = 0.f;
        FGameplayTag Status;
        int32 Value = 0;
        int32 Heals = 0;
        bool bPhysical = false;
        bool bTrail = false;
        TSet<int32> Affected;
    };

    // A single GAS shield value may contain grants from several different allies, interleaved with self shields.
    // GAS 보호막 수치 하나에는 여러 동료가 준 보호막과 자신의 보호막이 섞일 수 있습니다.
    struct FShieldLayer
    {
        int32 SourceId = INDEX_NONE;
        float Remaining = 0.f;
    };

    struct FShieldBoost
    {
        int32 Giver = INDEX_NONE;
        int32 Recipient = INDEX_NONE;
        float Power = 0.f;
    };

    struct FShieldLinks
    {
        TArray<FShieldLayer> Layers;
        int32 PendingGiver = INDEX_NONE;
        int32 PendingRecipient = INDEX_NONE;
        bool bSharingDamage = false;
        FName Cast;
        TArray<FShieldBoost, TInlineAllocator<2>> Boosts;

        void Reconcile(float Shield);
        void Spend(float Amount, TFunctionRef<void(int32, float, bool)> OnSpent);
    };

    struct FState
    {
        FGameplayTagContainer Tags;
        int32 Souls = 0;
        RunFirearms::FMagazine Magazine;
        FAdditionalState Extra;
        FShieldLinks ShieldLinks;
        TMap<FGameplayTag, FActivation> Cooldowns;
        TMap<int32, int32> Contacts;
        TArray<FHitRuleState> HitRules;
        bool bTimedRules = false;
        bool bRuleStunned = false;
        double LastDamageAt = 0.0;
        float MeleeCharge = 0.f;
        float MeleePower = 0.f;
        float SpeedBonus = 0.f;
        int32 PendingChill = 0;
        int32 UnhurtCasts = 0;
        bool bPartyHurt = false;
        bool bCastGround = false;
        bool bReceivesTeamHurt = false;
        bool bReceivesTeamHeal = false;
        bool bTracksWalk = false;
        bool bTracksEnemyCast = false;
        bool bTracksParty = false;
        bool bTracksAngles = false;
        bool bTracksEscape = false;
        bool bTracksSide = false;
        bool bFirstMelee = true;
        bool bFarthestInArea = false;
        bool bClosestOnAxis = false;
        bool bOtherWalking = false;
        bool bOtherPulled = false;
        bool bMyPull = false;
        bool bDoubleContact = false;
        bool bAllyBeside = false;
        float MeleeSpeed = 0.f;
        float BasicCharge = 0.f;
        float FacingAngle = 0.f;
        float SideTravel = 0.f;
        float OtherTravel = 0.f;
        int32 LastPuller = INDEX_NONE;
        int32 Partner = INDEX_NONE;
        int32 GroundCasts = 0;
        int32 DiscountTarget = INDEX_NONE;
        int32 TargetDiscount = 0;
        double PartnerTime = -1.0;
        double WardPenaltyUntil = 0.0;
        TMap<int32, double> AttackTimes;
        TMap<int32, float> EscapeTravel;
        TArray<FEquipPulse> Pulses;
        TSet<int32> HiddenEnemies;
        bool bTrackHidden = false;
        bool bCastKilled = false;
        bool bDeathByBurn = false;
        bool bAlertArrived = false;
        bool bAllyJoined = false;
        int32 LastDirectTarget = INDEX_NONE;
        int32 LastStrike = 0;
        float LastWalk = 0.f;
        float LastStraight = 0.f;
        float DashTravel = 0.f;
        float PendingPushDamage = 0.f;
        float CastPower = 0.f;
        FVector CastOrigin = FVector::ZeroVector;
        double StatusGuardUntil = 0.0;
        float CapturedShield = -1.f;
        float BranchDistance = 0.f;
        float SplitPower = 0.f;
        float FireBranchPower = 0.f;
        float SupportShot = 0.f;
        bool bKillPierce = false;
        float ReplayPower = 0.f;
        bool bRear = false;
        float RearScale = 0.f;
        bool bReactedToDeath = false;
        int32 CastAmmo = 0;
        float HeavyCharge = 0.f;
        float HealScale = 1.f;
        float NextPenalty = 0.f;
        float GroundCharge = 0.f;
        float FirstTravel = 0.f;
        float AimDistance = 0.f;
        TMap<int32, FCombatStatusApplication> CounterEffects;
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
        bool bCountsNearby = false;
        int32 NearbyFoes = 0;
        bool bIsolatedTarget = false;
        bool bHighestHealthTarget = false;
        bool bAllyTarget = false;
        int32 DirectHitsTaken = 0;
        float GuardBeforeAttack = 0.f;
        float PendingReflect = 0.f;
        int32 PendingBurn = 0;
        bool bBurnFloor = false;
        bool bBoltBurst = false;
        // Weapon effects: which hands hold each passive, what already triggered this cast, and stored one-time bonuses.
        // 무기 효과: 패시브를 든 손, 이번 시전에 이미 발동한 효과, 한 번분만 보관하는 강화입니다.
        TMap<FGameplayTag, FGameplayTagContainer> Hands;
        FGameplayTagContainer CastEffects;
        TSet<const RunItemHitRules::FRule*> CastRules;
        float ArmorIgnore = 0.f;
        float CastLeech = 0.f;
        float SunlightLeech = 1.f;
        float InterruptBonus = 0.f;
        float ThrowBonus = 0.f;
        float BoltBonus = 0.f;
        int32 ArrowsSpent = 0;
        int32 ArrowCasts = 0;
        int32 Scrap = 0;
        int32 SkillsTaken = 0;
        int32 WardSource = INDEX_NONE;
        bool bArrowPrimed = false;
        bool bArrowBonus = false;
        bool bExtraArrow = false;
        bool bSelfBurnPending = false;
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
        bool bAfterAttack = false;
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
        float OverflowConverted = 0.f;
        float NextDamage = 0.f;
        float NextMultiplier = 1.f;
        float NextReduction = 0.f;
        // The rosary spends its strongest heal on cast. The robe spends the damage its shield absorbed on impact.
        // 묵주는 가장 큰 회복 보너스를 시전할 때 쓰고 법의는 보호막이 흡수한 피해의 누적량을 적중할 때 씁니다.
        FName HealingSpell;
        float CastHealing = 0.f;
        float StoredHealing = 0.f;
        double StoredHealingUntil = 0.0;
        float CastHealingBonus = 0.f;
        float StoredMagic = 0.f;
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
        TMap<TSharedPtr<FCombatProjectileCast>, int32> PendingEvades;

        void Equip(const FGameplayTagContainer& ItemTags);
        void EquipHitRules(const FGameplayTagContainer& ItemTags, FGameplayTag Slot);
        // Remember the hand of each passive so effects worded as "this weapon" can match the hitting hand.
        // ‘이 무기’로 적힌 효과가 적중한 손과 맞는지 보도록 패시브마다 든 손을 기억합니다.
        void EquipHands(const FGameplayTagContainer& ItemTags, FGameplayTag Slot);
        // Remember which actives a shield or a casting weapon grants, for effects worded as "shield active" or "spell".
        // ‘방패 액티브’나 ‘주문’으로 적힌 효과를 위해 방패와 주문 무기가 준 액티브를 기억합니다.
        void EquipActives(const FGameplayTagContainer& ItemTags);
        bool Wields(FName Effect, const FCombatRoundSkill& Hit) const;
        // True the first time this cast asks for an equipped effect.
        // 착용한 효과를 이번 시전에서 처음 요청할 때만 참입니다.
        bool UseInCast(FName Effect);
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
    bool IsBasicAttack(const FCombatRoundSkill& Skill);
    bool IsShot(const FCombatRoundSkill& Skill);
    float Life(const FCombatRoundUnitView& Entry);
    float Fraction(const FCombatRoundUnitView& Entry);
    void TrialKill(TArray<FState>& States, FCombatRoundView& View, int32 Attacker, int32 Defender);
    void LimitTrialDamage(const FState& Defense, float& Damage);
    void Grant(FCombatRoundUnitView& Target, float Value, bool bHeal = false, AUnitBase* Source = nullptr, bool bLeech = false);
    // Heal the unit from damage it dealt. Equipment can turn part of that healing into a short shield.
    // 준 피해로 유닛을 회복시킵니다. 장비가 그 회복의 일부를 짧은 보호막으로 바꿀 수 있습니다.
    void Leech(FState& State, FCombatRoundUnitView& Unit, float Value, double Now);
    // Extra amount the caster's equipment adds to a heal or shield active.
    // 시전자의 장비가 회복·보호막 액티브에 더하는 양입니다.
    float SupportBonus(FState& Source, const FCombatRoundSkill& Skill, bool bSelf);
    // An empowered bolt flies alone: no extra projectile, pierce, fork or chain.
    // 강화된 마력탄은 추가 탄·관통·분열·연쇄 없이 한 발만 날아갑니다.
    void FocusBolt(const FState& State, FCombatRoundSkill& Skill);
    void Add(TArray<FCombatStatusApplication>& Statuses, FGameplayTag Status, int32 Value);
    void Add(FCombatRoundSkill& Skill, FGameplayTag Status, int32 Value);
    // Preview the same single conversion as a first contact, before item hit effects are added.
    // 장비 적중 효과를 더하기 전의 첫 적중과 같은 단일 전환을 미리 계산합니다.
    void ConvertBaseStatuses(const FState& Owner, FCombatRoundSkill& Skill);
    void Remove(FCombatRoundUnitView& Target, FGameplayTag Status);
    // Apply the applier's status bonuses and the receiver's status protection to every status the skill carries.
    // 스킬에 담긴 모든 상태에 부여자의 추가량과 받는 쪽의 상태 방어를 적용합니다.
    void LimitStatuses(FState& Owner, FState& Target, FCombatRoundUnitView& Defender, TArray<FCombatStatusApplication>& Statuses, double Now);
    // Collect the statuses and damage that the attacker's data-defined item effects add to this hit.
    // 공격자의 데이터 정의 장비 효과가 이번 적중에 더하는 상태와 피해를 모읍니다.
    void ApplyBonus(const RunItemHitRules::FRule& Rule, FState& Owner, FHitRuleState& State, FCombatRoundUnitView& Wearer, FCombatRoundUnitView& Enemy);
    void ApplyHitRules(FState& Owner, FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, FCombatRoundSkill& Hit, TArray<FCombatStatusApplication>& Riders, float& Damage, double Now);
    void GuardHitRules(FState& Owner, FCombatRoundUnitView& Wearer, FCombatRoundUnitView& Enemy, const FCombatRoundSkill& Hit, float& Damage, double Now);
    void ResolveHitRules(FState& Owner, FCombatRoundUnitView& Wearer, FCombatRoundUnitView& Enemy, const FCombatRoundSkill& Hit, bool bIncoming, float Health, float Shield,
        double Now, TFunctionRef<void(const RunItemHitRules::FRule&)> Apply);
    void AdjustHit(FState& Offense, FState& Defense, FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, FCombatRoundSkill& Skill, double Now, bool bPhysical, bool bInscribedCold = false);
    // Charge one bolt when a meteor reaches its second enemy, and spend the charge on the next bolt's first hit. Returns the damage that hit also deals around its target.
    // 운석이 두 번째 적을 맞히면 마력탄 한 번분을 충전하고 다음 마력탄의 첫 적중에 씁니다. 그 적중이 대상 주변에도 줄 피해를 돌려줍니다.
    float ResolveBoltBurst(FState& Owner, const FCombatRoundSkill& Hit);
    float AdjustHealing(const FState& Source, const FState& Target, const FCombatRoundUnitView& Recipient, float Power, double Now);
    float MitigatePhysicalHit(TConstArrayView<FRunEquipmentVisual> Equipment, const FState* Defense, const FCombatRoundUnitView& Defender, FCombatRoundSkill& Hit, double Now, float Ignored = 0.f, float Innate = 0.f);
    // A successful interrupt rewards the interrupter's equipped weapon effects.
    // 시전 차단에 성공하면 차단한 유닛의 무기 효과를 적용합니다.
    void ResolveInterrupt(FState& State, FCombatRoundUnitView& Unit);
    // Slow an enemy that only the returning leg of the wearer's projectile reached.
    // 착용자의 투사체가 돌아오는 길에만 맞힌 적을 느리게 합니다.
    void SlowOnReturn(const FState& Owner, FState& Target, double Now);
    void AfterHit(FState& Offense, FState& Defense, FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, FCombatRoundSkill& Skill, double Now, float Health, float Shield);
    void Start(FState& State, FCombatRoundUnitView& Unit);
    void Tick(FState& State, FCombatRoundUnitView& Unit, double Now);
    void BeginCast(FState& State, FCombatRoundUnitView& Unit, const FCombatRoundSkill& Skill, double Now);
    void ResolveAttackHits(FState& State, FCombatRoundUnitView& Unit, double Now);
    void FinishCast(FState& State, FCombatRoundUnitView& Unit, const FCombatRoundSkill& Skill, double Now);
}
