#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

namespace RunItemPassives
{
    struct FRule
    {
        FGameplayTag Tag;
        float Interval = 0.f;
        int32 Limit = 0;
        float Speed = 0.f;
        float Boost = 0.f;
        float RangeCm = 0.f;
        float Seconds = 0.f;
        int32 Cost = 0;
        float Amount = 0.f;
        float Extra = 0.f;
        FString DescriptionTemplate;
    };

    PROJECTA_API void AppendTags(FName ItemId, FGameplayTagContainer& Tags);
    PROJECTA_API const FRule* Find(FGameplayTag Tag);
    PROJECTA_API FGameplayTag Effect(FName Name);
    PROJECTA_API FText Description(const FRule& Rule);
}
