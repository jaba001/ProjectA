#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"
#include "RunTownMiddleTypes.generated.h"

USTRUCT()
struct PROJECTA_API FRunMiddlePlay
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid Owner;

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    FName Event;

    UPROPERTY(SaveGame)
    FGameplayTag Choice;

    UPROPERTY(SaveGame)
    bool bFinished = false;

    UPROPERTY(SaveGame)
    bool bSettled = false;

    UPROPERTY(SaveGame)
    int32 Value = 0;

    UPROPERTY(SaveGame)
    TArray<int32> Steps;

    UPROPERTY(SaveGame)
    FName Subject;

    UPROPERTY(SaveGame)
    FRunItemDefinition Held;

    UPROPERTY(SaveGame)
    FRunItemDefinition Opposite;

    UPROPERTY(SaveGame)
    TArray<FRunItemShopOffer> Preview;

    UPROPERTY(SaveGame)
    TArray<FGuid> PreviousIds;
};

USTRUCT()
struct PROJECTA_API FRunMiddleStock
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid Owner;

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    FName Shop;

    UPROPERTY(SaveGame)
    TArray<FRunItemShopOffer> Offers;
};
