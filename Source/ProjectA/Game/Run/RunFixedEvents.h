#pragma once

#include "Game/Run/RunTownEncounters.h"

class URunStateSubsystem;

namespace RunFixedEvents
{
    using RunTownEncounters::FEncounter;
    using RunTownEncounters::FOption;

    bool Handles(const FEncounter& Event);
    bool IsBell(const FEncounter& Event);
    bool IsReplay(const FEncounter& Event, FName Option);
    bool Finished(const FRunTownEncounterState& State, const FEncounter& Event, FGuid Character, int32 Visit);
    bool Apply(URunSaveGame& Save, FRunPartyMember& Member, const FOption& Option, FRunTownEncounterRecord& Record, FText& Error);
    bool ValidReceipt(const URunSaveGame& Save, const FEncounter& Event, const FRunTownEncounterRecord& Record);
    void Preview(const URunStateSubsystem& Run, FRunTownEncounterView& View, const FEncounter& Event, const FRunPartyMember& Member, int32 Visit);
    const FRunTownEncounterRecord* Ticket(const FRunTownEncounterState& State, FGuid Character);
    FGameplayTagContainer CombatEffects(const FRunTownEncounterState& State, int32 Visit, FGuid Character);
}
