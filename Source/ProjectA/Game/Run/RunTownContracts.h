#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTownEncounters.h"

struct FRunItemDefinition;

namespace RunTownContracts
{
    PROJECTA_API bool IsContract(RunTownEncounters::EMode Mode);
    bool FollowsParty(RunTownEncounters::EMode Mode);
    bool Offered(RunTownEncounters::EMode Mode, const FRunTownEncounterState& State, int32 Visit);
    void FillView(FRunTownEncounterView& View, const FRunTownEncounterState& State, const FGuid& Character, RunTownEncounters::EMode Mode, int32 Visit);
    void Prepare(URunSaveGame& Save);
    bool Apply(URunSaveGame& Save, FRunPartyMember& Target, const FRunTownEncounterCommand& Request, RunTownEncounters::EMode Mode, FText& Error);
    PROJECTA_API bool Depart(URunSaveGame& Save, FText& Error);
    PROJECTA_API bool ResolveMimic(URunSaveGame& Save, bool bWin, FText& Error);
    PROJECTA_API bool Validate(const URunSaveGame& Save);
    PROJECTA_API bool CanReturn(const FRunItemDefinition& Item);
    PROJECTA_API FText CrateLabel(int32 Age);
    PROJECTA_API FGameplayTag CrateTag();
}
