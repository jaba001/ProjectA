#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"

class ACombatRoundCoordinator;

struct FCombatFixedEvents
{
    struct FEntry
    {
        FGameplayTagContainer Effects;
        int32 DecoyTarget = INDEX_NONE;
        bool bBoosted = false;
    };

    struct FPulse
    {
        int32 Source;
        int32 Target;
        double Due;
        float Power;
        FGameplayTag Type;
    };

    ACombatRoundCoordinator* Round = nullptr;
    TArray<FEntry> Entries;
    TArray<FPulse> Pulses;
    void Start(ACombatRoundCoordinator& Owner);
    void Configure(int32 Index, FGameplayTagContainer Effects);
    bool HasDecoys() const;
    bool Allows(int32 Source, int32 Target, const FCombatRoundSkill& Skill, bool bPriority) const;
    void Cast(int32 Source, int32 Target, const FCombatRoundSkill& Skill);
    void Settled(int32 Source);
    bool Intercept(int32 Source, int32 Target, const FCombatRoundSkill& Skill);
    void Modify(int32 Source, float& Damage) const;
    void Prism(int32 Source, int32 Target, bool bPhysical, float& Damage);
    void Impact(int32 Source, int32 Target, float Loss);
    void Advance();

private:
    bool Alive(int32 Index) const;
    bool HasAlly(int32 Index) const;
    bool Has(int32 Index, const TCHAR* Tag) const;
    bool Consume(int32 Index, const TCHAR* Tag);
    void CheckShield(int32 Index);
};
