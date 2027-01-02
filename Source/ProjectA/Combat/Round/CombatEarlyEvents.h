#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class ACombatRoundCoordinator;
struct FCombatRoundSkill;

struct FCombatEarlyEvents
{
    struct FEntry
    {
        FGameplayTagContainer Tags;
        int32 Attacks = 0;
        double RootUntil = 0.0;
        FName StrongCast;
        float DamageScale = 1.f;
    };

    TArray<FEntry> Party;
    float Flight = 1.f;
    bool bFast = false;
    bool bSlow = false;

    void Start(ACombatRoundCoordinator& Owner);
    void Cast(int32 Index, const FCombatRoundSkill& Skill);
    bool BlocksWalk(int32 Index) const;
    bool BlocksStatus(int32 Index, int32 Source, FGameplayTag Status);
    bool BlocksHit(int32 Index, int32 Source, const FCombatRoundSkill& Skill);
    void Hit(int32 Index, int32 Source, FCombatRoundSkill& Skill);
    void ShieldBreak(int32 Index, float Absorbed);
    void Death(int32 Index);

private:
    ACombatRoundCoordinator* Round = nullptr;
    void Splash(int32 Index, FGameplayTag Status);
};
