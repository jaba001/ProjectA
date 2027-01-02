#pragma once

#include "Game/Run/RunTownEncounters.h"

class URunStateSubsystem;
struct FCombatReport;

namespace RunTownFair
{
    FGameplayTag Tag(const TCHAR* Leaf);
    bool Finished(const FRunTownEncounterState& State, FName Event, FGuid Actor, int32 Visit);
    void Fill(const URunStateSubsystem& Run, FRunTownEncounterView& View, const FRunTownEncounterState& State, const FRunPartyMember& Member, int32 Visit);
    bool Valid(const RunTownEncounters::FOption& Pick, const FRunTownEncounterRecord& Record);
    bool Apply(const URunStateSubsystem& Run, URunSaveGame& Save, FRunPartyMember& Member, const RunTownEncounters::FEncounter& Event, const FRunTownEncounterCommand& Order, FText& Error);
    bool Settle(URunSaveGame& Save, const FCombatReport* Report, bool bWin, FText& Error);
    void Arrive(URunSaveGame& Save);
    bool SpendGuildReroll(FRunPartyMember& Member, FGameplayTag ShopTag);
    bool Shop(const FRunPartyMember& Member, FGameplayTag ShopTag, bool bReroll, int32& Price);
}
