#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Combat/Round/CombatReport.h"
#include "CombatEffectLibrary.generated.h"

class AUnitBase;
class UGameplayEffect;

// Blueprint utility functions for applying combat effects.
// 전투 효과 적용을 위한 블루프린트 유틸리티 함수 모음입니다.
UCLASS()
class PROJECTA_API UCombatEffectLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // Applies a damage gameplay effect to a single target unit.
    // 단일 대상 유닛에게 피해 게임플레이 이펙트를 적용합니다.
    UFUNCTION(BlueprintCallable, Category = "Combat|Effect")
    static bool ApplyDamageToUnit(AUnitBase* SourceUnit, AUnitBase* TargetUnit, TSubclassOf<UGameplayEffect> DamageEffectClass, float DamageAmount);

    // Use the same GAS application path for legacy callers and authored round effect tags.
    // 기존 호출과 제작된 라운드 효과 태그가 동일한 GAS 적용 경로를 사용합니다.
    // Report only describes the effect for the combat report; exhaustion and fallback-attack tags refine its origin here.
    // Report는 전투 기록용 설명일 뿐이며 탈진·기본 공격 태그에 따른 출처 보정은 여기서 합니다.
    static bool ApplyTaggedEffectToUnit(AUnitBase* SourceUnit, AUnitBase* TargetUnit, TSubclassOf<UGameplayEffect> EffectClass, float Power,
        const FGameplayTagContainer& AssetTags, const FText& Action = FText::GetEmpty(), bool bUnattributed = false, const FCombatReportSource& Report = FCombatReportSource(),
        FGameplayTag WeaponSlot = FGameplayTag());

    // A basic action is tagged as the AI fallback or as a repeatable basic; the combat report counts it as a basic attack.
    // 기본기는 AI 대체 행동 또는 연속 사용 가능 기본기 태그로 구분하며 전투 기록은 기본 공격으로 집계합니다.
    static bool IsBasicAction(const FGameplayTagContainer& SkillTags);

    // Clear round-only absorption before planning checkpoints or ending the encounter.
    // 계획 체크포인트나 인카운터 종료 전에 라운드 전용 흡수량을 제거합니다.
    UFUNCTION(BlueprintCallable, Category = "Combat|Effect")
    static bool ClearRoundShield(AUnitBase* Unit);
};
