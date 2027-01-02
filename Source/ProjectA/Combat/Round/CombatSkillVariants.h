#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "CombatSkillVariants.generated.h"

struct FRunEquipmentVisual;
class UCapsuleComponent;

// Distances describe the main Niagara emission at unit size, excluding trailing sparks and smoke.
// 잔광과 연기를 제외한 주 방출부의 크기 배율 1 기준 거리입니다.
USTRUCT()
struct FCombatAreaVfxBinding
{
    GENERATED_BODY()

    UPROPERTY()
    FSoftObjectPath System;

    UPROPERTY()
    FName SizeParameter = TEXT("User._Size");

    UPROPERTY()
    float RadiusCm = 0.f;

    UPROPERTY()
    float RainHeightCm = 0.f;

    UPROPERTY()
    float LongBoxRadiusCm = 0.f;

    UPROPERTY()
    float ForwardTurns = -1.f;

    UPROPERTY()
    FName ExtraRotationParameter;

    UPROPERTY()
    float IndicatorSeconds = 0.f;

    UPROPERTY()
    FName LengthParameter;

    UPROPERTY()
    float LengthAtOneCm = 0.f;

    UPROPERTY()
    float HalfWidthAtOneCm = 0.f;

    float ReferenceRadius(const FVector2D& HalfExtent) const
    {
        return HalfExtent.X > HalfExtent.Y && LongBoxRadiusCm > 0.f ? LongBoxRadiusCm : RadiusCm;
    }
};

// A zero angle denotes a box. The forward offset distinguishes a thrust from a box centered on the aim point.
// 각도 0은 직사각형입니다. 전방 오프셋으로 찌르기와 조준점 중심 직사각형을 구분합니다.
USTRUCT()
struct PROJECTA_API FCombatSkillFootprint
{
    GENERATED_BODY()

    UPROPERTY()
    FVector2D HalfExtent = FVector2D::ZeroVector;

    UPROPERTY()
    float ForwardOffset = 0.f;

    UPROPERTY()
    float AngleDegrees = 0.f;

    UPROPERTY()
    float InnerRadiusCm = 0.f;

    static FCombatSkillFootprint MakeCircle(float Radius);
    static FCombatSkillFootprint FromSkill(const FCombatRoundSkill& Skill);
    bool IsValid() const;
    void Draw(const AUnitBase* Source, FVector Origin, float Yaw, float Lifetime) const;
};

// Bind reusable visual assets to their original action tags before testing gear conditions.
// 장비 조건을 검사하기 전에 재사용할 연출 에셋과 원본 행동 태그를 연결합니다.
UCLASS(Config = Game, DefaultConfig)
class PROJECTA_API UCombatSkillVariantSettings : public UObject
{
    GENERATED_BODY()

public:
    UCombatSkillVariantSettings();
    const FCombatAreaVfxBinding* FindAreaVfx(const FSoftObjectPath& Path) const;

    UPROPERTY(Config, EditDefaultsOnly, Category = "Equipment|Skills")
    TMap<FSoftObjectPath, FGameplayTag> ActionTags;

    UPROPERTY(Config)
    TArray<FCombatAreaVfxBinding> AreaVfx;
};

namespace CombatSkillVariants
{
    PROJECTA_API FText ModifierDescription(FGameplayTag Tag);

    struct FDelayedHit
    {
        int32 TargetId = INDEX_NONE;
        FVector Position = FVector::ZeroVector;
        double At = 0.0;
        float Power = 0.f;
        FGameplayTag Effect;
        FText Action;

        // Skill that queued this hit, so the combat report counts it under that skill.
        // 이 지연 효과를 예약한 스킬이며 전투 기록이 그 스킬로 집계하게 합니다.
        FName SkillId;
    };

    struct FState
    {
        double SnareReady = 0.0;
        double WatchReady = 0.0;
        double MercyReady = 0.0;
        double CenserReady = 0.0;
        double WatchAt = -1.0;
        double TrapAt = -1.0;
        double MarkUntil = -1.0;
        double LastCleave = -1.0;
        double LastAim = -1.0;
        int32 MarkTarget = INDEX_NONE;
        float MarkPower = 0.f;
        bool bOffering = false;
        bool bFirstHit = false;
        FVector TrapLocation = FVector::ZeroVector;
        TOptional<FCombatRoundSkill> TrapShot;
        TArray<FDelayedHit> Delayed;
    };

    PROJECTA_API bool CanOffer(const FCombatRoundSkill& Skill, bool bSelf, float HP, float MaxHP);
    PROJECTA_API bool PayOffering(FState& State, const FCombatRoundSkill& Skill, FCombatRoundUnitView& Source);
    PROJECTA_API void Prepare(FState& State, const FCombatRoundView& View, int32 SourceIndex, FCombatRoundSkill& Skill, int32& TargetId, FVector& Aim, double Now);
    PROJECTA_API bool WaitForCounter(FState& State, const FCombatRoundView& View, int32 SourceIndex, FCombatRoundSkill& Skill, int32& TargetId, FVector& Aim, double Now);
    PROJECTA_API bool PlantTrap(FState& State, const FCombatRoundSkill& Skill, FVector Location, double Now);
    PROJECTA_API AUnitBase* Advance(FState& State, FCombatRoundView& View, int32 Index, double Now);
    PROJECTA_API void BeforeHit(TMap<int32, FState>& States, FCombatRoundView& View, int32 SourceId, int32 TargetIndex, FCombatRoundSkill& Skill, double Now);
    PROJECTA_API bool FocusShock(const FCombatRoundSkill& Skill);
    PROJECTA_API bool FocusArea(const FCombatRoundSkill& Skill);
    PROJECTA_API bool CanModify(FGameplayTag Modifier, const FCombatRoundSkill& Skill, FString& Requirement);
    PROJECTA_API void ApplyModifiers(FCombatRoundSkill& Skill, const TArray<FRunEquipmentVisual>& Equipment, int32 UnitId);
    PROJECTA_API bool Resolve(FCombatRoundSkill& Skill, const FSoftObjectPath& Asset, const TArray<FRunEquipmentVisual>& Equipment, int32 UnitId);
    PROJECTA_API const FCombatRoundSkill* Find(const TArray<FCombatRoundSkill>& Skills, FName SkillId, int32 UnitId);
    PROJECTA_API bool Intersects(const FCombatSkillVariant& Variant, const FVector& LocalCenter, float Radius, float HalfHeight);
    PROJECTA_API bool MeetsTargetRule(const FCombatRoundView& View, int32 SourceIndex, int32 TargetIndex, const FCombatRoundSkill& Skill, int32* OutHitCount = nullptr);
    PROJECTA_API float DamageScale(const FCombatRoundSkill& Skill, const FCombatRoundUnitView& Target);
    PROJECTA_API FVector LaunchOrigin(const FCombatRoundSkill& Skill, const TArray<FCombatRoundUnitView>& Units, AUnitBase* Source, FVector Aim);
    PROJECTA_API bool LocksDirection(const FCombatRoundSkill& Skill);
    // Fit the visual copy and return the minimum time to show the hit outline.
    // 연출 사본을 판정에 맞추고 판정선의 최소 표시 시간을 반환합니다.
    PROJECTA_API float FitVisual(const FCombatSkillFootprint& Footprint, FCombatSkillVfx& Visual, FVector& LaunchPosition, const FVector& Origin);
    PROJECTA_API void PresentCast(const FCombatRoundSkill& Skill, const AUnitBase* Unit, const FVector* Aim);
}
