#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

// Data-defined effects that an equipped item adds to its wearer's direct hits.
// 장비가 착용자의 직접 적중에 더하는 효과를 데이터로 정의합니다.
namespace RunItemHitRules
{
    enum class ETiming : uint8
    {
        EachTarget,
        FirstHit,
        OncePerEnemy,
        Repeat,
        EveryHit,
        OncePerCast,
        Known
    };

    enum class ECondition : uint8
    {
        None,
        LoneEnemy,
        MultiHit,
        SingleHit,
        FirstCast,
        LastAttacker,
        OwnerShield,
        TargetLife,
        Far,
        Near,
        Still,
        CastStreak,
        HitStreak
    };

    struct FRule
    {
        FGameplayTag Tag;
        FGameplayTagContainer Skills;
        bool bAmmo = false;
        bool bOwnWeapon = false;
        ETiming Timing = ETiming::EachTarget;
        int32 Period = 1;
        int32 Phase = 0;
        ECondition Condition = ECondition::None;
        FGameplayTag RequiredStatus;
        int32 RequiredValue = 0;
        int32 Consume = 0;
        FGameplayTag Status;
        int32 Value = 0;
        float Damage = 0.f;
        float Scale = 1.f;
        float ArmorIgnore = 0.f;
        FString DescriptionTemplate;
    };

    // Conditions that read the condition number instead of a status on the target.
    // 대상의 상태 대신 조건 수치를 읽는 조건입니다.
    PROJECTA_API bool UsesNumber(ECondition Condition);
    PROJECTA_API bool IsLoaded();
    PROJECTA_API void AppendTags(FName ItemId, FGameplayTagContainer& Tags);
    PROJECTA_API TConstArrayView<FRule> Find(FGameplayTag Tag);
    PROJECTA_API const TMap<FName, FGameplayTag>& Items();
    PROJECTA_API FText Description(const FRule& Rule);
}
