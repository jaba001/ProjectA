#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunTownContractsTypes.generated.h"

USTRUCT()
struct PROJECTA_API FRunFutureOffer
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid TargetId;

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    FName Item;

    UPROPERTY(SaveGame)
    FGuid LoanId;

    UPROPERTY(SaveGame)
    int32 DueVisit = 0;

    UPROPERTY(SaveGame)
    int32 SettledVisit = 0;

    UPROPERTY(SaveGame)
    FGuid ReturnedId;

    bool Active() const { return LoanId.IsValid() && SettledVisit == 0; }
};

USTRUCT()
struct PROJECTA_API FRunCaravanCrate
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid OwnerId;

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    int32 OpenedVisit = 0;

    UPROPERTY(SaveGame)
    FGameplayTag Contents;

    UPROPERTY(SaveGame)
    int32 CompanionFights = 0;

    UPROPERTY(SaveGame)
    bool bMimicPending = false;

    UPROPERTY(SaveGame)
    int32 MimicIndex = INDEX_NONE;

    UPROPERTY(SaveGame)
    bool bMimicDefeated = false;

    UPROPERTY(SaveGame)
    bool bDelivered = false;

    bool Carrying() const { return OwnerId.IsValid() && !bDelivered && OpenedVisit == 0; }
};
