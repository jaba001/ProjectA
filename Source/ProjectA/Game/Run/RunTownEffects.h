#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunTownEffects.generated.h"

struct FRunPartyMember;

// Lasting changes one character received in towns. Tags name the effects and TOWN_EFFECTS.csv supplies their numbers.
// 캐릭터 한 명이 마을에서 얻은 영구 변화입니다. 태그로 효과를 구분하고 수치는 TOWN_EFFECTS.csv에서 읽습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunTownGrowth
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 Strength = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 Agility = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 Intelligence = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 MaxHP = 0;

    // Poison this character starts the next combat with; the committed combat result clears it.
    // 다음 전투를 시작할 때 자신에게 걸리는 중독이며 전투 결과를 저장할 때 지웁니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 OpeningPoison = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    FGameplayTagContainer Effects;

    bool HasStats() const { return Strength != 0 || Agility != 0 || Intelligence != 0 || MaxHP != 0; }
};

namespace RunTownEffects
{
    // One effect row, or every effect of one character combined.
    // 효과 한 행 또는 한 캐릭터가 가진 모든 효과의 합계입니다.
    struct FRule
    {
        FGameplayTag Tag;
        FText Name;
        FText Blessing;
        FText Curse;
        float MaxHPScale = 1.f;
        float Agility = 0.f;
        float Intelligence = 0.f;
        float SizeScale = 1.f;
        float Dealt = 0.f;
        float Taken = 0.f;
        float CriticalChance = 0.f;
        float Leech = 0.f;
        float DrainPerSecond = 0.f;
        float ChargeScale = 1.f;
        float MoveSpeed = 0.f;
        float OpeningSpeed = 0.f;
        float OpeningSeconds = 0.f;
        float FarDamage = 0.f;
        float FarCm = 0.f;
        float RewardGoldScale = 1.f;
        float RerollScale = 1.f;
        float InterestScale = 1.f;
        bool bUncappedInterest = false;
        bool bRandomTarget = false;
        bool bNoRepeat = false;

        float SpeedScale(double Now) const { return 1.f + MoveSpeed + (Now < OpeningSeconds ? OpeningSpeed : 0.f); }
        float DamageScale(float DistanceCm) const { return 1.f + Dealt + (FarDamage > 0.f && DistanceCm >= FarCm ? FarDamage : 0.f); }
    };

    // Direct damage multiplier of a critical hit.
    // 치명타가 직접 피해에 곱하는 배율입니다.
    constexpr float CriticalScale = 1.5f;

    PROJECTA_API FGameplayTag GetEffectTag();
    PROJECTA_API FGameplayTag GetConstraintTag();
    PROJECTA_API const FRule* Find(FGameplayTag Effect);
    PROJECTA_API FRule Combine(const FGameplayTagContainer& Effects);
    // Apply the effects that act on final stats, after growth, equipment and potions.
    // 성장·장비·비약을 모두 더한 최종 능력치에 작용하는 효과를 적용합니다.
    PROJECTA_API void ApplyFinalStats(const FGameplayTagContainer& Effects, float& MaxHP, float& Agility, float& Intelligence);
    PROJECTA_API int32 GoldInterest(const FRunPartyMember& Member);
    PROJECTA_API int32 RewardGold(const FRunPartyMember* Member, int32 Amount);
    PROJECTA_API int32 RerollPrice(const FRunPartyMember* Member, int32 Price);
    PROJECTA_API bool Validate(const FRunTownGrowth& Growth);
    PROJECTA_API bool ValidateTags(const FGameplayTagContainer& Effects);
    // Names of the class changes or constraints for labels, joined by a separator.
    // 이름표에 표시할 전직과 제약의 이름을 구분자로 이은 문구입니다.
    PROJECTA_API FText DescribeTransformations(const FGameplayTagContainer& Effects);
}
