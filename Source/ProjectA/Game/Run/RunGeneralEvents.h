#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTownEncounters.h"

struct FRunItemDefinition;

namespace RunGeneralEvents
{
    bool Handles(RunTownEncounters::EMode Mode);
    bool Finished(const FRunTownEncounterState& State, FName Encounter, FGuid Character, int32 Visit);
    bool Eligible(const FRunPartyMember& Member, int32 Index, bool bLake);
    FGameplayTag Weave(const FRunItemDefinition& A, const FRunItemDefinition& B);
    FText Plate(int32 Eaten);
    void Prepare(URunSaveGame& Save);
    bool Apply(URunSaveGame& Save, FRunPartyMember& Member, const FRunTownEncounterCommand& Order, RunTownEncounters::EMode Mode, FRandomStream Random, FText& Error);
    bool ValidReceipt(const FRunTownEncounterRecord& Record, RunTownEncounters::EMode Mode, FRandomStream Random);
    bool Validate(const URunSaveGame& Save);
}
