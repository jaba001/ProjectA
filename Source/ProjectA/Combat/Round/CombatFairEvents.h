#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class ACombatRoundCoordinator;
struct FCombatRoundSkill;

struct FCombatFairEvents
{
    enum class EShot : uint8 { Normal, Cancel, Reverse };

    void Start(ACombatRoundCoordinator& Owner);
    void Advance();
    void Death(int32 Index);
    bool BlockStatus(int32 Index, FGameplayTag Status);
    EShot Projectile(int32 Index);
    void Reflect(int32 Index, const FCombatRoundSkill& Skill, float Power);
    void Modify(int32 Source, int32 Target, FCombatRoundSkill& Skill);
    void Share(int32 Source, int32 Target, float& Damage);
    float Walk(int32 Index) const;
    bool Eclipse() const;
    void Prepare(FCombatRoundSkill& Skill) const;

private:
    ACombatRoundCoordinator* Round = nullptr;
    TArray<FGameplayTagContainer> Effects;
    TArray<int32> Flags;
    TArray<int32> Laurels;
    TArray<int32> LateSparks;
    TArray<int32> Fuses;
    FVector NearGate = FVector::ZeroVector;
    FVector BackGate = FVector::ZeroVector;
    FVector Side = FVector::RightVector;
    double DarkUntil = 0.0;
    int32 Tide = 0;
    int32 Wave = 0;
    bool bOnDeath = false;
    bool bDusk = false;
    bool bBlockStatus[2] = {};
    EShot Books[2] = {};
    float Sand = 1.f;

    bool Alive(int32 Index) const;
    FVector Point(int32 Index) const;
    bool Has(int32 Index, const TCHAR* Leaf) const;
    bool Spend(int32 Index, const TCHAR* Leaf);
    int32 Closest(int32 Index, bool bEnemy, float Range) const;
    void Shock(int32 Source, int32 Target);
    void Firework(int32 Owner, bool bLate);
    void Push(int32 Index, FVector Direction, float Distance);
};
