#pragma once

#include "CoreMinimal.h"

class AActor;
class AUnitBase;
class UAudioComponent;
class UFXSystemComponent;
class UWorld;
class USceneComponent;
struct FCombatSkillVfx;
struct FCombatRoundSkill;
struct FSoftObjectPath;

// Cosmetic systems reference original assets and never provide authoritative hit results.
// 표현 시스템은 원본 에셋을 참조하며 권한 있는 피격 결과를 제공하지 않습니다.
namespace CombatSkillPresentation
{
    FVector CastOrigin(const AUnitBase* Source, const FCombatRoundSkill& Skill, FVector Fallback);

    struct FAudioState
    {
        TWeakObjectPtr<UAudioComponent> Component;
        bool bStarted = false;
    };

    struct FEndpointParameters
    {
        FVector SourceWorldPosition = FVector::ZeroVector;
        FVector TargetWorldPosition = FVector::ZeroVector;
    };

    struct FProjectileParameters
    {
        FVector WorldVelocity = FVector::ZeroVector;
        float Lifetime = 0.f;
    };

    // Prepare original effect assets before action clocks start and retain them through the owning combat session.
    // 행동 시간이 시작되기 전에 원본 효과 에셋을 준비하고 소유 전투 세션에서 참조를 유지합니다.
    bool Prepare(UWorld* World, const TArray<FCombatRoundSkill>& Skills, TArray<TObjectPtr<UObject>>& PreparedAssets, FText& OutError);
    // List the effect assets Prepare loads so callers can stream them ahead of time.
    // 호출자가 미리 비동기로 읽을 수 있도록 Prepare가 로드하는 이펙트 에셋 경로를 나열합니다.
    void CollectAssetPaths(const FCombatRoundSkill& Skill, TArray<FSoftObjectPath>& OutPaths);
    void Attach(AActor* Owner, const FCombatSkillVfx& Visual, TArray<TObjectPtr<UFXSystemComponent>>& Components, FAudioState& Audio,
        const FEndpointParameters& Endpoints, bool bAutoDestroy = false, const FProjectileParameters* Projectile = nullptr, USceneComponent* Attachment = nullptr);
    // Update moving endpoints without restarting the effect or overwriting per-segment audio overrides.
    // 이펙트를 재시작하거나 구간별 사운드 설정을 덮어쓰지 않고 이동하는 끝점을 갱신합니다.
    void UpdateEndpoints(const TArray<TObjectPtr<UFXSystemComponent>>& Components, const FCombatSkillVfx& Visual, const FEndpointParameters& Endpoints);
    void Destroy(TArray<TObjectPtr<UFXSystemComponent>>& Components);
    void StopAudio(FAudioState& Audio);
    bool HasActiveAudio(const FAudioState& Audio);
    void Impact(UWorld* World, const FCombatSkillVfx& Visual, const FTransform& Transform);
    // True when the visual references any Niagara, Cascade or sound asset to present.
    // 표현할 Niagara, Cascade 또는 사운드 에셋을 하나라도 참조하면 참을 반환합니다.
    bool HasAny(const FCombatSkillVfx& Visual);
    // Bound natural completion of one-shot and imported looping visuals, extended by the sound cap when audio exists.
    // 단발 및 임포트한 반복 효과의 자연 완료 시간을 제한하며 사운드가 있으면 사운드 제한 시간까지 연장합니다.
    float NaturalLifetime(const FCombatSkillVfx& Visual);
}
