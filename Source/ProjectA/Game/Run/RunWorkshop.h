#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTownEncounters.h"

struct FRunItemDefinition;

namespace RunWorkshop
{
    PROJECTA_API int32 Rank(const FRunItemDefinition& Item);
    PROJECTA_API bool CanOffer(const FRunPartyMember& Member, int32 Index, bool bForge);
    PROJECTA_API bool IsPending(const FRunTownEncounterRecord& Record);
    bool Apply(URunSaveGame& Save, FRunPartyMember& Buyer, const FRunTownEncounterCommand& Command, bool bForge, FRandomStream Random, FText& OutError);
    bool FinishOrders(URunSaveGame& Save, FText& OutError);
    bool Validate(const URunSaveGame& Save, const FRunTownEncounterRecord& Record, const RunTownEncounters::FEncounter& Event, FRandomStream Random);
}
