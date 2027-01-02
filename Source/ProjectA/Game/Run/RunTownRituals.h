#pragma once

#include "Game/Run/RunTownEncounters.h"

class URunStateSubsystem;
struct FCombatReport;
struct FRunItemDefinition;

namespace RunTownRituals
{
    using RunTownEncounters::EMode;

    inline bool IsRitual(EMode Mode)
    {
        return Mode == EMode::Fair || Mode == EMode::Pearl || Mode == EMode::Engine
            || Mode == EMode::Mirror || Mode == EMode::Extract
            || Mode == EMode::Soul;
    }

    void Prepare(URunSaveGame& Save);
    void OpenPearls(URunSaveGame& Save, const FCombatReport* Report);
    bool Validate(const URunSaveGame& Save);
    void Fill(const URunStateSubsystem& Run, FRunTownEncounterView& View, const FRunTownEncounterState& State, EMode Mode,
        const TArray<FRunPartyMember>& Party, const FRunPartyMember& Member, int32 Visit);
    bool Apply(const URunStateSubsystem& Run, URunSaveGame& Save, const FRunTownEncounterCommand& Order, EMode Mode, FText& Error);
}
