#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "Engine/World.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunItemHitRules.h"
#include "Unit/UnitBase.h"

void ACombatRoundCoordinator::MoveMonsterGear(int32 Index, int32 Target, float Distance, int32 Fallback)
{
    auto& Wearer = View.Units[Index];
    AUnitBase* Unit = Wearer.Unit;
    if (!Unit || !Unit->IsUnitAlive()) return;
    const FVector From = Unit->GetActorLocation();
    FVector Direction = Unit->GetActorForwardVector().GetSafeNormal2D();
    if (Target != Index && View.Units.IsValidIndex(Target) && IsValid(View.Units[Target].Unit))
    {
        const FVector Delta = View.Units[Target].Unit->GetActorLocation() - From;
        Direction = Delta.GetSafeNormal2D();
        if (Distance > 0.f) Distance = FMath::Clamp(float(Delta.Size2D()) - 80.f, 0.f, Distance);
    }
    if (Distance > 0.f && Target == Index) return;
    const FVector Step = LimitStepToBodies(Index, Direction * Distance);
    Unit->SetActorLocation(From + Step, true);
    const FVector End = Unit->GetActorLocation();
    if (FVector::Dist2D(From, End) + 1.f < FMath::Abs(Distance)) CombatItemPassives::Grant(Wearer, Fallback);
    if (End.Equals(From)) return;
    Wearer.LastMovementSeconds = static_cast<float>(SimulationTime);
    TrackEquipmentMovement(Index, From, End);
}

void ACombatRoundCoordinator::ResolveMonsterStrike(int32 Index, int32 Other, const RunItemHitRules::FRule& Rule, const FCombatRoundSkill& Skill)
{
    using RunItemHitRules::EBonus;
    using namespace CombatItemPassives;
    auto& State = Passives[Index];
    auto& Wearer = View.Units[Index];
    if (Rule.Bonus == EBonus::WeakerAid)
    {
        if (View.Units.IsValidIndex(State.Partner))
        {
            auto& Ally = View.Units[State.Partner];
            Grant(Fraction(Wearer) <= Fraction(Ally) ? Wearer : Ally, Rule.Amount, true, Wearer.Unit);
        }
        return;
    }
    if (Rule.Bonus == EBonus::AllyRegen)
    {
        int32 Lowest = INDEX_NONE;
        for (int32 Ally = 0; Ally < View.Units.Num(); ++Ally)
        {
            auto& Candidate = View.Units[Ally];
            if (Ally == Index || Candidate.bEnemy != Wearer.bEnemy
                || !IsValid(Candidate.Unit) || !Candidate.Unit->IsUnitAlive()) continue;
            if (Lowest == INDEX_NONE || Fraction(Candidate) < Fraction(View.Units[Lowest])) Lowest = Ally;
        }
        if (Lowest == INDEX_NONE) return;
        auto& Healing = State.Pulses.AddDefaulted_GetRef();
        Healing.Target = Lowest;
        Healing.Next = SimulationTime + 1.0;
        Healing.Power = Rule.Amount;
        Healing.Heals = 3;
        return;
    }
    if (!View.Units.IsValidIndex(Other) || !IsValid(View.Units[Other].Unit)) return;
    FEquipPulse Pulse;
    Pulse.Start = Pulse.Center = View.Units[Other].Unit->GetActorLocation();
    Pulse.Radius = Rule.Radius;
    Pulse.Status = Rule.Status;
    Pulse.Value = Rule.Value;
    Pulse.bPhysical = Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Element_Physical);
    switch (Rule.Bonus)
    {
    case EBonus::MeleeEcho:
        Pulse.Target = Other;
        Pulse.Next = SimulationTime + 0.4;
        Pulse.Power = Skill.Power * Rule.Amount * 0.01f;
        break;
    case EBonus::GroundEcho:
    case EBonus::Embers:
        if (!Actions.IsValidIndex(Index)) return;
        Pulse.Start = Pulse.Center = Actions[Index].AimLocation;
        Pulse.Radius = FMath::Max(1.f, Skill.Variant.LengthCm);
        Pulse.Next = SimulationTime + (Rule.Bonus == EBonus::Embers ? Skill.WindupSeconds : 1.f);
        Pulse.Power = Rule.Bonus == EBonus::Embers ? float(Rule.Amount) : Skill.Power * Rule.Amount * 0.01f;
        if (Rule.Bonus == EBonus::Embers) Pulse.End = Pulse.Next + 2.0;
        break;
    case EBonus::Trail:
        Pulse.bTrail = true;
        Pulse.Start = Pulse.Center = Wearer.Unit->GetActorLocation();
        Pulse.Next = SimulationTime + Skill.WindupSeconds;
        Pulse.End = Pulse.Next + 2.0;
        break;
    case EBonus::HeavyEcho:
        Pulse.Power = Skill.Power * Rule.Amount * 0.01f;
        Pulse.Next = SimulationTime + 2.0;
        break;
    case EBonus::Vine: Pulse.Next = SimulationTime + 2.0; break;
    case EBonus::Afterburn: Pulse.Next = SimulationTime + 1.0; break;
    default: return;
    }
    State.Pulses.Add(MoveTemp(Pulse));
}

// Effects retain their world position; a unit can walk out before a replay or enter a persistent area once.
// 지연 효과는 제자리에 남으며 반복 전에 피하거나 지속 범위에 한 번 들어갈 수 있습니다.
void ACombatRoundCoordinator::UpdateMonsterPulses(int32 Index)
{
    using namespace CombatItemPassives;
    using RunItemHitRules::EEvent;
    auto& State = Passives[Index];
    auto& Wearer = View.Units[Index];
    if (State.bTrackHidden)
    {
        const FVector Start = Wearer.Unit->GetActorLocation();
        for (const auto& Target : View.Units)
        {
            if (Target.bEnemy == Wearer.bEnemy || !IsValid(Target.Unit)
                || !Target.Unit->IsUnitAlive() || State.HiddenEnemies.Contains(Target.UnitId)) continue;
            const FVector End = Target.Unit->GetActorLocation();
            for (const auto& Blocker : View.Units)
            {
                if (Blocker.bEnemy != Target.bEnemy || Blocker.Unit == Target.Unit
                    || !IsValid(Blocker.Unit) || !Blocker.Unit->IsUnitAlive()) continue;
                if (FMath::PointDistToSegment(Blocker.Unit->GetActorLocation(), Start, End) <= 35.f) State.HiddenEnemies.Add(Target.UnitId);
            }
        }
    }
    if (!State.HitRules.IsEmpty() && State.Walked > 0.f
        && Wearer.ActionPhase == ECombatRoundActionPhase::Casting && !State.bAlertArrived)
    {
        State.bAlertArrived = true;
        TriggerMonsterRules(EEvent::Arrive, Index);
    }
    if (State.bTracksParty)
    {
        const int32 Ally = CombatAIPlanning::FindTacticAlly(View, Index);
        const bool bNear = View.Units.IsValidIndex(Ally) && IsValid(View.Units[Ally].Unit)
            && FVector::Dist2D(Wearer.Unit->GetActorLocation(), View.Units[Ally].Unit->GetActorLocation()) <= 200.f;
        if (bNear && !State.bAllyJoined) TriggerMonsterRules(EEvent::Join, Index, Ally);
        State.bAllyJoined = bNear;
    }
    for (int32 Slot = State.Pulses.Num() - 1; Slot >= 0; --Slot)
    {
        if (State.Pulses[Slot].Next > SimulationTime) continue;
        FEquipPulse Pulse = MoveTemp(State.Pulses[Slot]);
        State.Pulses.RemoveAt(Slot);
        if (Pulse.Heals > 0)
        {
            Grant(View.Units[Pulse.Target], Pulse.Power, true, Wearer.Unit);
            Pulse.Next += 1.0;
            if (--Pulse.Heals > 0) State.Pulses.Add(MoveTemp(Pulse));
            continue;
        }
        if (Pulse.bTrail && Actions.IsValidIndex(Index)
            && Actions[Index].Charge.IsSet() && Wearer.ActionPhase == ECombatRoundActionPhase::Casting) Pulse.Center = Wearer.Unit->GetActorLocation();
        const auto Params = CombatCollisionPolicy::WorldQuery(GetWorld(), Wearer.Unit);
        for (int32 Other = 0; Other < View.Units.Num(); ++Other)
        {
            auto& Victim = View.Units[Other];
            if (Victim.bEnemy == Wearer.bEnemy || !IsValid(Victim.Unit)
                || !Victim.Unit->IsUnitAlive() || Pulse.Affected.Contains(Other)) continue;
            const FVector Location = Victim.Unit->GetActorLocation();
            if (Pulse.Target != INDEX_NONE)
            {
                if (Other != Pulse.Target) continue;
            }
            else
            {
                const FVector Point = FMath::ClosestPointOnSegment(Location, Pulse.Start, Pulse.Center);
                if (FVector::Dist2D(Point, Location) > Pulse.Radius
                    || GetWorld()->LineTraceTestByChannel(Point, Location, ECC_WorldDynamic, Params, CombatCollisionPolicy::WorldResponses())) continue;
            }
            Pulse.Affected.Add(Other);
            if (Pulse.Status.IsValid())
            {
                FCombatRoundSkill Carrier;
                Add(Carrier, Pulse.Status, Pulse.Value);
                LimitStatuses(State, Passives[Other], Victim, Carrier.StatusApplications, SimulationTime);
                ApplyStatusesFromHit(Other, Carrier, Index);
            }
            if (Pulse.Power > 0.f)
            {
                const FGameplayTag Type = Pulse.bPhysical ? ProjectACombatTags::Skill_Element_Physical.GetTag() : ProjectACombatTags::Skill_Attack_Magic.GetTag();
                ApplyStatusDamage(Other, Wearer.Unit, Type, Pulse.Power, TEXT("장비 잔상"), nullptr, ECombatReportOrigin::Passive);
            }
        }
        if (Pulse.End > SimulationTime) State.Pulses.Add(MoveTemp(Pulse));
    }
}

// Deferred contact rules run after the last projectile, branch or area pulse has resolved.
// 마지막 발사체·분기·범위 판정까지 마친 뒤 시전별 적중 결과를 한 번 처리합니다.
void ACombatRoundCoordinator::SettleMonsterAttack(int32 Index, const RunItemHitRules::FRule& Rule, CombatItemPassives::FHitRuleState& State)
{
    using RunItemHitRules::EBonus;
    using namespace CombatItemPassives;
    auto& Wearer = View.Units[Index];
    auto& Gear = Passives[Index];
    const int32 Last = FindUnitIndex(Gear.LastDirectTarget);
    if (Rule.Bonus == EBonus::WardByHit) Grant(Wearer, Rule.Amount * Gear.Contacts.Num());
    if (Rule.Bonus == EBonus::MissPrime) State.bPrimed = Gear.Contacts.IsEmpty();
    if (Rule.Bonus == EBonus::Backstep) MoveMonsterGear(Index, Index, -100.f, Rule.Amount);
    if (!Gear.Contacts.IsEmpty() && View.Units.IsValidIndex(Last) && IsValid(View.Units[Last].Unit)
        && View.Units[Last].Unit->IsUnitAlive())
    {
        if (Rule.Bonus == EBonus::LastPush) StartKnockback(Last, Wearer.Unit, Rule.Amount);
        if (Rule.Bonus == EBonus::LastPull) StartKnockback(Last, Wearer.Unit, -Rule.Amount);
    }
    const FVector Origin = Wearer.Unit->GetActorLocation();
    int32 Selected = INDEX_NONE;
    double Score = MAX_dbl;
    const auto Apply = [&](int32 Recipient)
    {
        FCombatRoundSkill Carrier;
        Add(Carrier, Rule.Status, Rule.Value);
        LimitStatuses(Gear, Passives[Recipient], View.Units[Recipient], Carrier.StatusApplications, SimulationTime);
        ApplyStatusesFromHit(Recipient, Carrier, Index);
    };
    for (int32 Other = 0; Other < View.Units.Num(); ++Other)
    {
        const auto& Candidate = View.Units[Other];
        if (!Gear.Contacts.Contains(Candidate.UnitId) || !IsValid(Candidate.Unit)
            || !Candidate.Unit->IsUnitAlive()) continue;
        if (Rule.Bonus == EBonus::Remaining && Candidate.UnitId != State.MarkedId) Apply(Other);
        const double Value = Rule.Bonus == EBonus::FarStatus ? -FVector::DistSquared2D(Origin, Candidate.Unit->GetActorLocation()) : Candidate.HP;
        if (Value >= Score) continue;
        Selected = Other;
        Score = Value;
    }
    if (Selected == INDEX_NONE) return;
    if (Rule.Bonus == EBonus::FarStatus) Apply(Selected);
    if (Rule.Bonus == EBonus::FinishLowest) ApplyStatusDamage(Selected, Wearer.Unit, ProjectACombatTags::Skill_Element_Physical, Rule.Amount, TEXT("휩쓸기 추가 피해"), nullptr, ECombatReportOrigin::Passive);
}
