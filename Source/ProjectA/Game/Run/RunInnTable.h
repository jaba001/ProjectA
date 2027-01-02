#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunInnTypes.h"

class URunSaveGame;
struct FCombatReport;
struct FRunPartyMember;
struct FRunTargetState;
struct FRunEncounterProgress;
struct FRunEncounterOffer;

namespace RunInnTable
{
    struct FOffer
    {
        FGameplayTag Tag;
        FString Name;
        FString Detail;
    };

    struct FGuest
    {
        FGameplayTag Tag;
        FString Name;
        bool bTrade = false;
        float Weight = 0;
        TArray<FOffer> Options;
    };

    PROJECTA_API const TMap<FGameplayTag, FOffer>& Meals();
    PROJECTA_API const TArray<FGuest>& Guests();
    PROJECTA_API FString Name(FGameplayTag Tag);
    PROJECTA_API FString Summary(const FRunInnView& View);
    PROJECTA_API FRunInnView Menu(const FRunTargetState& State, const FRunEncounterProgress& Town, const FRunPartyMember& Member);
    PROJECTA_API void Prepare(URunSaveGame& Save);
    PROJECTA_API bool Apply(URunSaveGame& Save, int32 Index, const FRunInnSelection& Selection, FText& Error);
    PROJECTA_API bool Validate(const URunSaveGame& Save, FText& Error);
    PROJECTA_API void Settle(URunSaveGame& Save, const FCombatReport* Report, bool bWon);
    PROJECTA_API const FRunEncounterOffer* FindShop(const FRunEncounterProgress& Town, FGameplayTag Choice);
    PROJECTA_API bool FamilyShop(FGameplayTag Choice, FGameplayTag Shop);
    PROJECTA_API void Trade(FRunInnSeat& Seat, FGameplayTag Shop, FName ShopId, bool bReroll, int32 Discount);
    PROJECTA_API bool Locked(const FRunInnTable& Table, FGuid CharacterId, FGuid ItemId);
}
