#pragma once

#include "Game/Run/RunTownEncounters.h"

struct FRunAccountId;

namespace RunTownPairs
{
    bool Same(FGuid A, FGuid B, FGuid X, FGuid Y);
    TOptional<bool> Replay(const FRunTownEncounterState& State, const FRunTownEncounterCommand& Command, const FGuid& OwnedId);
    bool Respond(URunSaveGame& Save, const FRunTownEncounterCommand& Command, bool& bApply, FText& Error);
    void Expire(URunSaveGame& Save);
    bool Validate(const URunSaveGame& Save, TSet<FGuid>& Requests);
    void FillView(FRunTownEncounterView& View, const FRunTownEncounterState& State, const RunTownEncounters::FEncounter& Event,
        const FRunPartyMember& Owner, TConstArrayView<FRunPartyMember> Party, TConstArrayView<FRunAccountId> Humans, int32 Visit);
}
