#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunRobotTypes.h"

class URunSaveGame;
struct FCombatReport;
struct FPartySnapshot;
struct FRunPartyMember;
struct FRunTargetState;
struct FRunTownEncounterRecord;

namespace RunRobots
{
    struct FRule
    {
        FText Name;
        FName Model;
        TArray<FName> Looks;
        int32 Price = 0;
        int32 MaxHP = 0;
        int32 Bonus = 0;
        int32 Wins = 0;
        int32 Rebuild = 0;
        int32 Shield = 0;
        float TauntRange = 0.f;
        float TauntSeconds = 0.f;
    };

    PROJECTA_API const FRule* Find(FGameplayTag Role);
    PROJECTA_API bool Repair(FGameplayTag Order);
    PROJECTA_API bool Implant(FGameplayTag Order);
    PROJECTA_API bool Rebuild(FGameplayTag Order);
    PROJECTA_API int32 Cost(const FRunRobotState& State, FGuid Owner, FGameplayTag Order);
    PROJECTA_API bool Offered(const FRunRobotState& State, FGameplayTag Order);
    PROJECTA_API bool Allowed(const FRunRobotState& State, FGuid Owner, FGameplayTag Order);
    PROJECTA_API void Prepare(URunSaveGame& Save, FGameplayTag Town, int32 Visit);
    PROJECTA_API bool Apply(URunSaveGame& Save, FRunPartyMember& Member, FGameplayTag Order, FRunTownEncounterRecord& Record, int32& Gold, FText& Error);
    PROJECTA_API bool Settle(URunSaveGame& Save, const FCombatReport* Report, bool bWin, FText& Error);
    PROJECTA_API bool Validate(const URunSaveGame& Save);
    PROJECTA_API bool ValidateSnapshot(const FPartySnapshot& Snapshot);
    PROJECTA_API bool ValidateMirror(const FRunRobotState& State, const FPartySnapshot& Snapshot, TConstArrayView<FRunPartyMember> Party);
}
