#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTownEncounters.h"

class URunStateSubsystem;
struct FCombatReport;
struct FRunItemShopState;
struct FRunMonsterDefinition;
struct FRunWeaponSkillRulesState;

namespace RunTownEarlyEvents
{
    bool Handles(const RunTownEncounters::FEncounter& Event);
    bool Finished(const FRunTownEncounterState& State, const RunTownEncounters::FEncounter& Event, FGuid Owner, int32 Visit);
    bool Waiting(const RunTownEncounters::FOption& Choice);
    bool Visible(const RunTownEncounters::FOption& Choice, int32 Uses);
    bool NeedsItem(const RunTownEncounters::FOption* Choice);
    bool Eligible(const FRunPartyMember& Member, int32 Index);
    void Fill(const URunStateSubsystem& Run, const RunTownEncounters::FEncounter& Event, const FRunPartyMember& Member, int32 Visit, FRunTownEncounterView& View);
    bool Apply(URunSaveGame& Save, FRunPartyMember& Member, const RunTownEncounters::FEncounter& Event, const FRunTownEncounterCommand& Order, FText& Error);
    bool Validate(const URunSaveGame& Save, const RunTownEncounters::FEncounter& Event, const FRunTownEncounterRecord& Record);
    bool Settle(URunSaveGame& Save, const FCombatReport* Report, bool bWin, FText& Error);
    bool Reroll(URunSaveGame& Save, const FGuid& CharacterId, const FRunWeaponSkillRulesState* Rules, FText& Error);
    void AddMonster(const FRunTargetState& State, int32 Combat, TArray<FRunMonsterDefinition>& Roster);
    FGameplayTagContainer CombatEffects(const FRunTargetState& State, int32 Combat, FGuid Character, int32& Shield);
}
