#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunItemShopTypes.h"
#include "RunRitualTypes.generated.h"

USTRUCT()
struct PROJECTA_API FRunSoulstone
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid Owner;

    UPROPERTY(SaveGame)
    FGuid Bearer;

    UPROPERTY(SaveGame)
    FGuid Request;

    UPROPERTY(SaveGame)
    FGameplayTag Effect;
};

USTRUCT()
struct PROJECTA_API FRunMirrorItem
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid From;

    UPROPERTY(SaveGame)
    FGameplayTag Slot;

    UPROPERTY(SaveGame)
    FRunItemDefinition Item;
};

USTRUCT()
struct PROJECTA_API FRunMirrorBuild
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid Character;

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    TArray<FRunMirrorItem> Worn;

    UPROPERTY(SaveGame)
    int32 Strength = 0;

    UPROPERTY(SaveGame)
    int32 Speed = 0;

    UPROPERTY(SaveGame)
    int32 Magic = 0;

    UPROPERTY(SaveGame)
    int32 Health = 0;
};

USTRUCT()
struct PROJECTA_API FRunRitualOption
{
    GENERATED_BODY()

    UPROPERTY()
    FName Id;

    UPROPERTY()
    FText Name;

    UPROPERTY()
    FText Detail;

    UPROPERTY()
    FText Result;
};
