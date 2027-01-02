#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"

class ACombatRoundProjectile;
class ACombatSkillEffectActor;
class AActor;
struct FRunEquipmentVisual;

// Skill execution owns collision geometry and GAS effects; the coordinator owns clocks and lifecycle transitions.
// 스킬 실행은 충돌 지오메트리와 GAS 효과를 소유하며 조정자는 시간과 생명주기 전이를 소유합니다.
namespace CombatSkillExecution
{
    struct PROJECTA_API FReleaseContext
    {
        AActor* Owner = nullptr;
        AUnitBase* Source = nullptr;
        AUnitBase* Target = nullptr;
        FVector AimLocation = FVector::ZeroVector;
        TOptional<FVector> TrapOrigin;
        double PresentationTime = -1.0;
        float FlightScale = 1.f;
    };

    struct PROJECTA_API FReleaseResult
    {
        bool bSucceeded = false;
        FText Status;
    };

    struct PROJECTA_API FWeaponTraceState
    {
        double SampleTime = -1.0;
        FVector PreviousBase = FVector::ZeroVector;
        FVector PreviousTip = FVector::ZeroVector;
    };

    struct FChargeState
    {
        FVector Direction = FVector::ZeroVector;
        double Remaining = 0.0;
        bool bContact = false;
    };

    bool IsChargeThrough(const FCombatRoundSkill& Skill);
    FChargeState BeginCharge(const AUnitBase* Source, FVector Aim, float Reach);
    AUnitBase* AdvanceCharge(AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, FChargeState& Charge, float Speed, float StepSeconds);

    enum class ETraceResult : uint8
    {
        Pending,
        Hit,
        Miss,
        Invalid
    };

    PROJECTA_API bool CanUseSkill(const AUnitBase* Source, const FCombatRoundSkill& Skill);
    PROJECTA_API bool CanAffectTarget(const AUnitBase* Target, const FCombatRoundSkill& Skill);
    PROJECTA_API bool IsValidEffectTarget(const AUnitBase* Source, const AUnitBase* Target, const FCombatRoundSkill& Skill);
    bool IsDirectDamage(const FCombatRoundSkill& Skill);
    bool IsPhysical(const FGameplayTagContainer& EffectTags);
    bool ResolveEquippedPower(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundSkill& Hit);
    PROJECTA_API bool MatchesOwnedTags(const AUnitBase* Unit, const FGameplayTagQuery& Query, const FGameplayTagContainer& Required, const FGameplayTagContainer& Blocked);
    PROJECTA_API bool ApplyEffect(AUnitBase* Source, AUnitBase* Target, const FCombatRoundSkill& Skill);
    void ApplyHotSpringDamage(AUnitBase* Source, AUnitBase* Target);
    PROJECTA_API FReleaseResult Release(const FReleaseContext& Context, const TArray<FCombatRoundUnitView>& Units, const FCombatRoundSkill& Skill, TFunctionRef<void(AUnitBase*)> OnHit, TFunctionRef<void(ACombatRoundProjectile*)> RegisterProjectile, TFunction<void(ACombatSkillEffectActor*)> RegisterEffect = {});
    // Elapsed is cast time in authored skill seconds: the caller already applied the action's time scale, so the windup and trace window stay as authored here.
    // Elapsed는 스킬 작성 기준 시전 시간입니다. 호출자가 행동의 시간 배율을 이미 반영하므로 선딜과 판정 구간은 여기서 작성값 그대로 씁니다.
    PROJECTA_API ETraceResult AdvanceWeaponTrace(AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, const FCombatRoundSkill& Skill, double Elapsed, FWeaponTraceState& State, AUnitBase*& OutHit, FText& OutStatus);
    // Effective projectile flight speed scale from projecta.Combat.ProjectileSpeedScale (clamped 0.1-2.0, 0.5 when non-finite).
    // projecta.Combat.ProjectileSpeedScale 기반 실제 투사체 비행 속도 배율(0.1~2.0 범위, 유한하지 않으면 0.5).
    PROJECTA_API float GetProjectileSpeedScale();
}
