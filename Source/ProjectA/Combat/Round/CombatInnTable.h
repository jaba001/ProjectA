#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"

class ACombatRoundCoordinator;
struct FRunInnSeat;
struct FRunPartyMember;

// One active order per diner. Debuffs received from other diners have independent deadlines.
// 한 사람에게 한 주문만 적용합니다. 다른 사람이 건 효과는 서로 독립된 기한을 갖습니다.
struct FCombatInnDiner
{
    FGameplayTag Order;
    FName MonsterId;
    FName FirstSpell;
    bool bUsed = false;
    bool bHoldBurn = false;
    bool bRecorded = false;
    int32 Target = INDEX_NONE;
    int32 SecondTarget = INDEX_NONE;
    int32 Count = 0;
    int32 SpentMP = 0;
    int32 Steps = 0;
    float Amount = 0.f;
    float OpeningWard = 0.f;
    float ArmorLoss = 0.f;
    float AttackGauge = 0.f;
    double Next = 0.0;
    double ArmorUntil = 0.0;
    double CurseUntil = 0.0;
    double SaltUntil = 0.0;
    double InkUntil = 0.0;
    double WebUntil = 0.0;
    double RootUntil = 0.0;
    double WalkSince = 0.0;
    FVector Origin = FVector::ZeroVector;
    FVector Forward = FVector::ForwardVector;
    FCombatSkillVariant Area;
    TMap<int32, int32> Hits;
    TMap<int32, float> FirstDamage;
    TMap<FName, float> StoredGauge;

    bool Is(const TCHAR* Tag) const { return Order.IsValid() && Order.MatchesTag(FGameplayTag::RequestGameplayTag(Tag)); }
    bool Ready(const TCHAR* Tag) const { return !bUsed && Is(Tag); }
    bool Use(const TCHAR* Tag)
    {
        if (!Ready(Tag)) return false;
        bUsed = true;
        return true;
    }
};

struct FCombatInnTable
{
    ACombatRoundCoordinator* Round = nullptr;
    TArray<FCombatInnDiner> Diners;
    void Start(ACombatRoundCoordinator& Owner);
    void Configure(int32 Index, const FRunInnSeat& Seat, const FRunPartyMember& Member);
    void Advance();
    void TickDiner(int32 Index);
    void Charge(int32 Index, float Added, double Time);
    float Gauge(int32 Index, const FCombatRoundSkill& Skill, float Value) const;
    bool Plans(int32 Index) const;
    int32 Cost(int32 Index, int32 Original) const;
    bool Allows(int32 Source, int32 Target, bool bPreferred, bool bApproach) const;
    void Prepare(int32 Index, FCombatRoundSkill& Skill, bool bConsume);
    void Cast(int32 Index, const FCombatRoundSkill& Skill, int32 CostMP, bool bPaid);
    void Released(int32 Index, const FCombatRoundSkill& Skill, FVector Aim);
    void Settled(int32 Index);
    void Modify(int32 Source, int32 Target, const FCombatRoundSkill& Skill, float& Damage);
    void Guard(int32 Source, int32 Target, const FCombatRoundSkill& Skill, float& Damage);
    void Impact(int32 Source, int32 Target, const FCombatRoundSkill& Skill, float Health, float Shield, bool bDirect);
    void Death(int32 Target, int32 Killer);
    void ShieldBreak(int32 Index, float Absorbed);
    bool Stops(int32 Index, FGameplayTag Tag);
    void Stun(int32 Index, double Until);
    void Chill(int32 Index, int32 Source, int32 Previous);
    void ExpireChill(int32 Index);
    bool HoldBurn(int32 Index);
    void Ward(int32 Index, float& Amount);
    bool ExtendShock(int32 Index);
    bool CanPierce(int32 Index) const;
    bool Pierce(int32 Index);
    bool BlocksWalk(int32 Index) const;
    bool BlocksEvade(int32 Index) const;
    float EvadeDistance(int32 Index, float Range) const;
    float ArmorPenalty(int32 Index) const;

private:
    void Earn(int32 Index, int32 Target = INDEX_NONE);
    void Contract(int32 Source, int32 Target, float Lost);
    void Challenge(int32 Index);
    void AddStatus(int32 Source, int32 Target, FGameplayTag Status, int32 Value);
    void Pulse(int32 Index);
    void Damage(int32 Source, int32 Target, float Amount, const TCHAR* Label, bool bReflect = false);
    void Heal(int32 Index, int32 Target, float Amount);
    TArray<int32> Near(int32 Index, FVector Center, float Radius, bool bAllies) const;
    double Now() const;
    bool Alive(int32 Index) const;
    FVector Location(int32 Index) const;
};
