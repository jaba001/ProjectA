#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class AActor;
class ACombatRoundCoordinator;
class URunStateSubsystem;
struct FCombatRoundSkill;
struct FRunTargetState;

struct FCombatMiddleEvents
{
    struct FEffect
    {
        FGameplayTagContainer Tags;
        FName Bounty;
        int32 Casts = 0;
        int32 Attacks = 0;
        int32 Hits = 0;
        float SavedSeconds = 0.f;
        float ChargePenalty = 0.f;
        double RootUntil = 0.;
        double RushUntil = 0.;
        bool bLanded = false;
        bool bBoostAttack = false;
    };

    ACombatRoundCoordinator* Round = nullptr;
    TWeakObjectPtr<AActor> Stone;
    TArray<FEffect> Units;
    FVector Center = FVector::ZeroVector;
    FVector Axis = FVector::ForwardVector;
    int32 Light = 0;
    bool bWall = false;
    bool bRoad = false;
    bool bMarch = false;
    bool bFullMoon = false;
    bool bDarkMoon = false;
    bool bDecoy = false;

    void Recruit(ACombatRoundCoordinator& Battle, URunStateSubsystem& Run, const FRunTargetState& State, int32 Combat);
    void Start();
    void Cleanup();
    void Advance();
    bool Has(int32 Index, const TCHAR* Name) const;
    bool Spend(int32 Index, const TCHAR* Name);
    bool Decoy(int32 Index) const;
    bool Allows(int32 Index, int32 Target) const;
    bool Blocked(int32 Index) const;
    float Speed(int32 Index) const;
    float ActionSpeed(int32 Index) const;
    float Charge(int32 Index, float Seconds) const;
    void ModifyRange(int32 Index, FCombatRoundSkill& Skill) const;
    bool Interrupt(int32 Index, const FCombatRoundSkill& Skill);
    void Cast(int32 Index, const FCombatRoundSkill& Skill, float Gauge, int32 MP);
    void Damage(int32 Source, int32 Target, float& Amount) const;
    void Impact(int32 Source, int32 Target, float Lost);
};
