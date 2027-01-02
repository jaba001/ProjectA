#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTownEncounters.h"

class URunStateSubsystem;
struct FCombatReport;

namespace RunTownMiddleEvents
{
    using RunTownEncounters::FEncounter;

    bool Handles(const FEncounter& Event);
    bool UsesStock(const FEncounter& Event);
    bool Finished(const FRunTownEncounterState& State, const FEncounter& Event, FGuid Owner, int32 Visit);
    void Fill(const URunStateSubsystem& Run, FRunTownEncounterView& View, const FEncounter& Event, const FRunPartyMember& Member, int32 Visit);
    bool Apply(URunSaveGame& Save, FRunPartyMember& Member, const FEncounter& Event, const FRunTownEncounterCommand& Command, FRandomStream Stream, FText& Error);
    bool Validate(const URunSaveGame& Save);
    void Remember(URunSaveGame& Save, FRunPartyMember& Member);
    bool Settle(URunSaveGame& Save, bool bWin, const FCombatReport* Report, FText& Error);
}
