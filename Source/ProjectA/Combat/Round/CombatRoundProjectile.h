#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "CombatRoundProjectile.generated.h"

class AUnitBase;
class ACombatRoundProjectile;
class UStaticMeshComponent;
class UFXSystemComponent;
enum class ETeam : uint8;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnCombatRoundProjectileImpact, AUnitBase*, AUnitBase*, float);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCombatRoundProjectileResolved, ACombatRoundProjectile*);

// One paid release shares hit exclusions and propagation limits across every projectile.
// 한 번 비용을 지불한 시전의 모든 투사체가 피격 제외 목록과 전파 한도를 공유합니다.
struct FCombatProjectileCast
{
    TSet<TWeakObjectPtr<AUnitBase>> Hits;
    // Secondary damage cancels a dodge without excluding the target from later direct projectiles.
    // 부가 피해는 회피 보상만 취소하고 뒤따르는 탄의 직격 판정은 유지합니다.
    TSet<TWeakObjectPtr<AUnitBase>> SplashHits;
    int32 RemainingChains = 0;
    bool bCanFork = false;
};

// The round coordinator advances this projectile independently of the source ability.
// 라운드 조정자가 시전자 어빌리티와 독립적으로 이 투사체를 진행합니다.
UCLASS()
class PROJECTA_API ACombatRoundProjectile : public AActor
{
    GENERATED_BODY()

public:
    ACombatRoundProjectile();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // Bind completion delegates before initialization because invalid data resolves immediately.
    // 잘못된 데이터는 즉시 종료되므로 초기화 전에 완료 델리게이트를 연결합니다.
    void InitializeProjectile(AUnitBase* Source, AUnitBase* Target, FVector AimPoint, float Speed, float Damage, float Radius, float Lifetime, bool bHoming, bool bTargetOnly, double PresentationTime = -1.0);

    // Set the encounter roster before initialization; an empty list permits no unit hits.
    // 초기화 전에 전투 참가 목록을 설정하며 빈 목록은 모든 유닛 피격을 차단합니다.
    void SetAllowedTargets(const TArray<AUnitBase*>& Targets);
    void SetTargetTagConditions(const FGameplayTagQuery& Query, const FGameplayTagContainer& RequiredTags, const FGameplayTagContainer& BlockedTags);
    void ConfigurePresentation(const FCombatRoundSkill& Skill);

    // Only the server coordinator supplies simulation steps; actor Tick never applies damage.
    // 서버 조정자만 시뮬레이션 간격을 전달하며 액터 Tick은 피해를 적용하지 않습니다.
    void AdvanceProjectile(float DeltaSeconds, double PresentationTime = -1.0);
    bool HasResolved() const { return bResolved; }
    bool IsReflected() const { return bFairReturn; }
    void InterceptFirstShot(bool bReverse)
    {
        bFairReverse = bReverse;
        bFairCancel = !bReverse;
    }
    bool CrossedCapsule(const AUnitBase* Unit, FVector Origin) const;
    AUnitBase* PredictStraightHit(AUnitBase* Target, float Horizon, FVector& OutDirection, float& OutTime) const;
    bool CanSidestep(const AUnitBase* Target, FVector Destination, float Duration) const;

    void DelayRepeat(float DelaySeconds);
    void MarkPrimary() { bPrimary = true; }
    void SetEquipmentShot(float SplitAt, float ForkScale, float ImpactScale, float ExtraScale, float ReplayScale, bool bPierceOnKill);
    // True only while a returning projectile reports a unit its cast had not hit before.
    // 돌아오는 투사체가 그 시전에서 아직 맞지 않은 유닛의 적중을 알리는 동안에만 참입니다.
    static bool IsReportingReturnHit() { return bReportingReturnHit; }
    TSharedPtr<FCombatProjectileCast> SharedCast;
    FOnCombatRoundProjectileResolved OnBranch;
    FOnCombatRoundProjectileImpact OnImpact;
    TFunction<bool()> TryMealPierce;
    TOptional<FVector> MiddleStone;
    FOnCombatRoundProjectileImpact OnMealImpact;
    FOnCombatRoundProjectileResolved OnResolved;

private:
    bool IsEligibleTarget(AUnitBase* Unit) const;
    void RecordHit(AUnitBase* Unit);
    void PropagateHit(AUnitBase* Unit);
    bool HasFinalBlast() const;
    void FinalBlast();
    void SpawnBranch(FVector Aim, float Scale, bool bTerminal, bool bReturn, bool bIndependent = false, float Delay = 0.f);
    float SplitDistance = 0.f;
    float SplitScale = 0.f;
    float BranchScale = 0.f;
    float BonusScale = 0.f;
    float RepeatScale = 0.f;
    bool bKillPierce = false;
    void BeginReturn();
    void ResolveProjectile(AUnitBase* HitUnit = nullptr, bool bDestroyActor = true);

    UFUNCTION()
    void OnRep_VisualRadius();

    UFUNCTION()
    void OnRep_Visual();

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastImpact(const FCombatSkillVfx& ImpactDefinition, const FTransform& Transform);

    UPROPERTY(ReplicatedUsing = OnRep_Visual)
    FCombatSkillVfx Visual;

    UPROPERTY(Replicated)
    FVector VisualVelocity = FVector::ZeroVector;

    UPROPERTY(Replicated)
    float VisualLifetime = 0.f;

    UPROPERTY(Replicated)
    FVector VisualLaunchOffset = FVector::ZeroVector;

    UPROPERTY(Replicated)
    FVector CollisionLaunchPosition = FVector::ZeroVector;

    UPROPERTY(VisibleAnywhere, Category = "Round Combat")
    TObjectPtr<USceneComponent> VisualOrigin = nullptr;

    void UpdateVisualOrigin();

    UPROPERTY(Replicated)
    FVector VisualSourcePosition = FVector::ZeroVector;

    UPROPERTY(Replicated)
    FVector VisualTargetPosition = FVector::ZeroVector;

    UPROPERTY(ReplicatedUsing = OnRep_Visual)
    bool bPresentationReady = false;

    UPROPERTY(Transient)
    FCombatSkillVfx ImpactVisual;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UFXSystemComponent>> VisualComponents;

    CombatSkillPresentation::FAudioState VisualAudio;

    UPROPERTY(VisibleAnywhere, Category = "Round Combat")
    TObjectPtr<UStaticMeshComponent> ProjectileMesh = nullptr;

    UPROPERTY(ReplicatedUsing = OnRep_VisualRadius)
    float VisualRadius = 12.0f;

    // An authored projectile mesh replaces the radius-scaled temporary sphere.
    // 작성된 투사체 메시는 반경에 맞춰 키우는 임시 구체를 대신합니다.
    UPROPERTY(ReplicatedUsing = OnRep_VisualRadius)
    TSoftObjectPtr<UStaticMesh> VisualMesh;

    UPROPERTY(ReplicatedUsing = OnRep_VisualRadius)
    FTransform VisualMeshTransform;

    TWeakObjectPtr<AUnitBase> SourceUnit;
    TWeakObjectPtr<AUnitBase> TargetUnit;
    TSet<TWeakObjectPtr<AUnitBase>> AllowedTargets;
    UPROPERTY(Transient)
    FCombatRoundSkill Definition;

    float RepeatDelay = 0.f;
    bool bRepeatedShot = false;
    bool bTerminalBranch = false;
    bool bFairReverse = false;
    bool bFairReturn = false;
    bool bFairCancel = false;
    bool bReturning = false;
    bool bNativeReturn = false;
    static bool bReportingReturnHit;
    bool bPrimary = false;
    TOptional<FVector> FinalContact;
    bool bHasPierced = false;
    bool bMealContact = false;
    int32 RemainingPierces = 0;
    FGameplayTagQuery TargetTagQuery;
    FGameplayTagContainer TargetRequiredTags;
    FGameplayTagContainer TargetBlockedTags;
    ETeam SourceTeam;
    FVector TargetPoint = FVector::ZeroVector;
    float FlightSpeed = 0.0f;
    float DamageAmount = 0.0f;
    float CollisionRadius = 12.0f;
    float RemainingLifetime = 0.0f;
    double PresentationStartedAt = -1.0;
    double ElapsedFlightSeconds = 0.0;
    bool bTrackTarget = false;
    bool bOnlyTarget = false;
    bool bRestrictTargets = false;
    bool bInitialized = false;
    bool bResolved = false;
    bool bPresentationAttached = false;
};
