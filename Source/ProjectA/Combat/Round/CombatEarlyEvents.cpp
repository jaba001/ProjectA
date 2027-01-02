#include "Combat/Round/CombatEarlyEvents.h"

#include "Combat/Round/CombatRoundCoordinator.h"
#include "Engine/GameInstance.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEarlyEvents.h"
#include "Unit/UnitBase.h"

namespace
{
    bool Has(const FCombatEarlyEvents::FEntry& State, const TCHAR* Name)
    {
        return State.Tags.HasTagExact(FGameplayTag::RequestGameplayTag(Name));
    }

    bool Spend(FCombatEarlyEvents::FEntry& State, const TCHAR* Name)
    {
        return State.Tags.RemoveTag(FGameplayTag::RequestGameplayTag(Name));
    }
}

void FCombatEarlyEvents::Start(ACombatRoundCoordinator& Owner)
{
    *this = FCombatEarlyEvents();
    const auto* Game = Owner.GetGameInstance();
    const auto* Run = Game ? Game->GetSubsystem<URunStateSubsystem>() : nullptr;
    if (!Run || !Run->IsTargetRun() || Run->GetPhase() != ERunPhase::Combat) return;
    const auto& Units = Owner.View.Units;
    Round = &Owner;
    Party.SetNum(Units.Num());
    int32 Breath = 0;
    bool bCold = false;
    bool bActive = false;
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        const auto& Entry = Units[Index];
        if (!IsValid(Entry.Unit) || Entry.bEnemy || Entry.CompanionTag.IsValid()) continue;
        const int32 Slot = Entry.Unit->GetTacticSlot();
        const auto* Member = Run->GetPartyMembers().FindByPredicate([Slot](const auto& Unit) { return Unit.bCreated && Unit.SlotIndex == Slot; });
        if (!Member) continue;
        int32 Shield = 0;
        auto& State = Party[Index];
        State.Tags = RunTownEarlyEvents::CombatEffects(Run->GetTargetRunState(), Run->GetCompletedNodes().Num(), Member->CharacterId, Shield);
        if (State.Tags.IsEmpty()) continue;
        bActive = true;
        bFast |= Has(State, TEXT("Town.Early.Chime.Fast"));
        bSlow |= Has(State, TEXT("Town.Early.Chime.Slow"));
        bCold |= Has(State, TEXT("Town.Early.Water.Cold"));
        if (Has(State, TEXT("Town.Early.Water.Steam"))) Flight = 0.75f;
        if (Has(State, TEXT("Town.Early.Iron.Thin"))) Shield += 10;
        if (Has(State, TEXT("Town.Early.Iron.Thick"))) Shield += 25;
        if (Has(State, TEXT("Town.Early.Breath.In"))) --Breath;
        if (Has(State, TEXT("Town.Early.Breath.Out"))) ++Breath;
        if (Shield > 0) CombatItemPassives::Grant(Owner.View.Units[Index], static_cast<float>(Shield));
        if (Has(State, TEXT("Town.Early.Anchor.Wear")))
        {
            Owner.TownRules[Index].Armor += 10.f;
            Owner.TownRules[Index].MoveSpeed -= 0.2f;
        }
        if (Has(State, TEXT("Town.Early.Anchor.Cut")))
        {
            Owner.TownRules[Index].Armor -= 5.f;
            Owner.TownRules[Index].MoveSpeed += 0.25f;
        }
    }
    if (!bActive)
    {
        Party.Reset();
        return;
    }
    if (bCold) for (auto& Rule : Owner.TownRules) Rule.MoveSpeed -= 0.2f;
    if (Breath)
    {
        FVector Center = FVector::ZeroVector;
        int32 Alive = 0;
        for (const auto& Unit : Units)
        {
            if (!IsValid(Unit.Unit) || !Unit.Unit->IsUnitAlive()) continue;
            Center += Unit.Unit->GetActorLocation();
            ++Alive;
        }
        Center /= FMath::Max(1, Alive);
        for (int32 Index = 0; Index < Units.Num(); ++Index)
        {
            auto* Unit = Units[Index].Unit.Get();
            if (!IsValid(Unit) || !Unit->IsUnitAlive()) continue;
            const FVector Position = Unit->GetActorLocation();
            const FVector Difference = Center - Position;
            const FVector Step = Difference.GetSafeNormal2D() * (Breath < 0 ? FMath::Min(200.0, Difference.Size2D()) : -200.0);
            Unit->SetActorLocation(Position + Owner.LimitStepToBodies(Index, Step), true);
        }
    }
    for (int32 Index = 0; Index < Party.Num(); ++Index)
    {
        if (!Has(Party[Index], TEXT("Town.Early.Lamp.Cannon"))) continue;
        int32 Target = INDEX_NONE;
        double Furthest = -1.0;
        for (int32 Other = 0; Other < Units.Num(); ++Other)
        {
            const auto& Unit = Units[Other];
            if (!Unit.bEnemy || !IsValid(Unit.Unit) || !Unit.Unit->IsUnitAlive()) continue;
            const double Distance = Units[Index].Unit->GetDistanceTo(Unit.Unit);
            if (Distance <= Furthest) continue;
            Furthest = Distance;
            Target = Other;
        }
        if (Target != INDEX_NONE) Owner.ApplyStatusDamage(Target, Units[Index].Unit, ProjectACombatTags::Skill_Attack_Magic, 25.f, TEXT("등대의 포격"));
    }
}

void FCombatEarlyEvents::Cast(int32 Index, const FCombatRoundSkill& Skill)
{
    if (!Party.IsValidIndex(Index) || !CombatItemPassives::IsAttack(Skill)) return;
    auto& State = Party[Index];
    ++State.Attacks;
    State.StrongCast = Skill.SkillId;
    State.DamageScale = 1.f;
    if (State.Attacks == 2 && Has(State, TEXT("Town.Early.Joint.Two"))) State.DamageScale = 1.25f;
    if (State.Attacks == 4 && Has(State, TEXT("Town.Early.Joint.Four"))) State.DamageScale = 1.6f;
    if (State.Attacks == 6 && Has(State, TEXT("Town.Early.Joint.Six"))) State.DamageScale = 2.f;
}

bool FCombatEarlyEvents::BlocksWalk(int32 Index) const
{
    if (!Party.IsValidIndex(Index)) return false;
    const double Now = Round->SimulationTime;
    if (Party[Index].RootUntil > Now) return true;
    const double Interval = bFast ? 3.0 : 6.0;
    return (bFast || bSlow) && Now >= Interval && FMath::Fmod(Now, Interval) < 0.5;
}

bool FCombatEarlyEvents::BlocksStatus(int32 Index, int32 Source, FGameplayTag Status)
{
    if (!Party.IsValidIndex(Index)) return false;
    if (Status == ProjectACombatTags::Status_Burning) return Spend(Party[Index], TEXT("Town.Early.Scale.Coat"));
    return Status == ProjectACombatTags::Status_Poisoned && Party.IsValidIndex(Source)
        && Round->View.Units[Source].bEnemy && Spend(Party[Index], TEXT("Town.Early.Spore.Cover"));
}

bool FCombatEarlyEvents::BlocksHit(int32 Index, int32 Source, const FCombatRoundSkill& Skill)
{
    if (!Party.IsValidIndex(Index) || !Party.IsValidIndex(Source) || !Round->View.Units[Source].bEnemy) return false;
    if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile) && Spend(Party[Index], TEXT("Town.Early.Forest.Here"))) return true;
    return Spend(Party[Index], TEXT("Town.Early.Shadow.Hire"));
}

void FCombatEarlyEvents::Hit(int32 Index, int32 Source, FCombatRoundSkill& Skill)
{
    if (!Party.IsValidIndex(Index) || !Party.IsValidIndex(Source)) return;
    auto& Attacker = Party[Source];
    if (Attacker.StrongCast == Skill.SkillId) Skill.Power *= Attacker.DamageScale;
    if (Spend(Attacker, TEXT("Town.Early.Scale.Blade"))) CombatItemPassives::Add(Skill, ProjectACombatTags::Status_Burning, 5);
    if (Spend(Party[Index], TEXT("Town.Early.Shadow.Lend"))) Skill.Power *= 1.5f;
    if (Spend(Party[Index], TEXT("Town.Early.Spore.Invert"))) Splash(Index, ProjectACombatTags::Status_Poisoned);
}

void FCombatEarlyEvents::ShieldBreak(int32 Index, float Absorbed)
{
    if (!Party.IsValidIndex(Index) || Absorbed <= 0.f
        || Round->View.Units[Index].Unit->GetAttributeSet()->GetShield() > 0.f) return;
    if (Spend(Party[Index], TEXT("Town.Early.Iron.Thin"))) Splash(Index, ProjectACombatTags::Status_Burning);
}

void FCombatEarlyEvents::Splash(int32 Index, FGameplayTag Status)
{
    const auto& Units = Round->View.Units;
    for (int32 Other = 0; Other < Units.Num(); ++Other)
    {
        const auto* Enemy = Units[Other].Unit.Get();
        if (!Units[Other].bEnemy || !IsValid(Enemy) || !Enemy->IsUnitAlive()
            || Units[Index].Unit->GetDistanceTo(Enemy) > 300.f) continue;
        FCombatRoundSkill Carrier;
        CombatItemPassives::Add(Carrier, Status, 4);
        Round->ApplyStatusesFromHit(Other, Carrier, Index);
    }
}

void FCombatEarlyEvents::Death(int32 Index)
{
    if (!Party.IsValidIndex(Index) || !Round->View.Units[Index].bEnemy) return;
    const auto& Units = Round->View.Units;
    for (auto& Entry : Party)
    {
        if (!Spend(Entry, TEXT("Town.Early.Forest.There"))) continue;
        for (int32 Other = 0; Other < Units.Num(); ++Other)
        {
            if (Units[Other].bEnemy && IsValid(Units[Other].Unit)
                && Units[Index].Unit->GetDistanceTo(Units[Other].Unit) <= 300.f) Party[Other].RootUntil = Round->SimulationTime + 2.0;
        }
    }
}
