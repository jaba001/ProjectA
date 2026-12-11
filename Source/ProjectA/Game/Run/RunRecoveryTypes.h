#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunRecoveryTypes.generated.h"

struct FCombatRoundSkill;

// Keep consumable quantities separate from acquired skills.
// 소모품 수량은 습득 스킬과 분리하여 보존합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunConsumableStack
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FGameplayTag ItemTag;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FSoftObjectPath Skill;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    int32 Quantity = 0;
};

// Potion values are frozen from POTIONS.csv when a Run starts.
// 물약 수치는 Run 시작 시 POTIONS.csv에서 읽어 고정합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunPotionDefinition
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    FName PotionId;
    UPROPERTY(BlueprintReadOnly)
    FText DisplayName;
    UPROPERTY(BlueprintReadOnly)
    FGameplayTag ItemTag;
    UPROPERTY(BlueprintReadOnly)
    FGameplayTag RarityTag;
    UPROPERTY(BlueprintReadOnly)
    float Amount = 0.0f;
    UPROPERTY(BlueprintReadOnly)
    bool bRestoreFull = false;
    UPROPERTY(BlueprintReadOnly)
    int32 Price = 0;
};

// Potions are bag stock used outside combat and never become combat skills.
// 물약은 전투 밖에서 쓰는 가방 재고이며 전투 스킬이 되지 않습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunPotionStack
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    FName PotionId;
    UPROPERTY(BlueprintReadOnly)
    int32 Quantity = 0;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunRecoveryState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    int32 SchemaVersion = 0;
    UPROPERTY(BlueprintReadOnly)
    int32 Revision = 0;
    UPROPERTY(BlueprintReadOnly)
    FGameplayTag ConsumableTag;
    UPROPERTY(BlueprintReadOnly)
    FSoftObjectPath HealingSkill;
    UPROPERTY(BlueprintReadOnly)
    int32 StartingQuantity = 1;
    UPROPERTY(BlueprintReadOnly)
    int32 ConsumablePrice = 1;
    UPROPERTY(BlueprintReadOnly)
    float RecoveryHP = 25.0f;
    UPROPERTY(BlueprintReadOnly)
    int32 RecoveryPrice = 1;
    UPROPERTY(BlueprintReadOnly)
    float RevivalFraction = 0.25f;
    UPROPERTY(BlueprintReadOnly)
    int32 RevivalPrice = 1;
    // Schema 2 replaces the combat healing consumable with out-of-combat potions.
    // schema 2는 전투용 회복 소모품 대신 전투 밖에서 쓰는 물약을 사용합니다.
    UPROPERTY(BlueprintReadOnly)
    TArray<FRunPotionDefinition> Potions;
};

namespace RunRecoveryRules
{
    // Preserve the consumable type limit independently of unlimited acquired skills.
    // 소지 스킬 제한과 독립적으로 기존 소모품 종류 제한을 유지합니다.
    inline constexpr int32 MaximumStackTypes = 5;
    inline constexpr int32 MaximumQuantity = 1000;
    inline constexpr int32 PotionSchemaVersion = 2;
    inline constexpr int32 MaximumPotionTypes = 16;
    // Upper bound for a frozen potion price; kept separate from the stack quantity limit.
    // 고정된 물약 가격의 상한이며 스택 수량 상한과 분리합니다.
    inline constexpr int32 MaximumPotionPrice = 1000;
    inline constexpr float MPPerIntelligence = 10.0f;
    PROJECTA_API float GetMaxMP(float Intelligence);
    // Integer combat maximum, clamped to the unit MP limit.
    // 유닛 MP 상한으로 제한한 정수 전투 최대치입니다.
    PROJECTA_API int32 GetMaxMPValue(float Intelligence);
    PROJECTA_API FGameplayTag GetManaPotionTag();
    PROJECTA_API bool LoadPotionCatalog(TArray<FRunPotionDefinition>& OutPotions, FText& OutError);
    PROJECTA_API const FRunPotionDefinition* FindPotion(const FRunRecoveryState& State, FName PotionId);
    PROJECTA_API bool ValidatePotionStacks(const FRunRecoveryState& State, const TArray<FRunPotionStack>& Stacks);
    // Returns the restored value after applying the potion to the current value.
    // 현재 값에 물약을 적용한 뒤의 값을 반환합니다.
    PROJECTA_API float ApplyPotion(const FRunPotionDefinition& Potion, float Current, float Maximum);
    PROJECTA_API FGameplayTag GetConsumableTag();
    PROJECTA_API FGameplayTag GetHealingItemTag();
    PROJECTA_API FSoftObjectPath GetHealingSkillPath();
    PROJECTA_API bool IsConsumable(const FCombatRoundSkill& Skill);
    PROJECTA_API bool ResolveStack(const FRunConsumableStack& Stack, FCombatRoundSkill& OutSkill, FText& OutError);
    PROJECTA_API bool ValidateStacks(const TArray<FRunConsumableStack>& Stacks, FText& OutError);
    PROJECTA_API bool ValidateState(const FRunRecoveryState& State, FText& OutError);
}
