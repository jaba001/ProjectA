#include "Combat/Round/CombatFairEvents.h"

#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Engine/GameInstance.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunItemHitRules.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownFair.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

bool FCombatFairEvents::Alive(int32 Index) const
{
    if (!Effects.IsValidIndex(Index)) return false;
    const auto* Unit = Round->View.Units[Index].Unit.Get();
    return IsValid(Unit) && Unit->IsUnitAlive();
}

FVector FCombatFairEvents::Point(int32 Index) const
{
    return Round->View.Units[Index].Unit->GetActorLocation();
}

bool FCombatFairEvents::Has(int32 Index, const TCHAR* Leaf) const
{
    return Effects.IsValidIndex(Index) && !Effects[Index].IsEmpty()
        && Effects[Index].HasTagExact(RunTownFair::Tag(Leaf));
}

bool FCombatFairEvents::Spend(int32 Index, const TCHAR* Leaf)
{
    return Effects.IsValidIndex(Index) && !Effects[Index].IsEmpty()
        && Effects[Index].RemoveTag(RunTownFair::Tag(Leaf));
}

int32 FCombatFairEvents::Closest(int32 Index, bool bEnemy, float Range) const
{
    int32 Result = INDEX_NONE;
    double Best = Range;
    for (int32 Other = 0; Other < Effects.Num(); ++Other)
    {
        if (Other == Index || !Alive(Other) || Round->View.Units[Other].bEnemy != bEnemy) continue;
        const double Distance = FVector::Dist2D(Point(Index), Point(Other));
        if (Distance > Best) continue;
        Best = Distance;
        Result = Other;
    }
    return Result;
}

void FCombatFairEvents::Push(int32 Index, FVector Direction, float Distance)
{
    if (!Alive(Index) || Direction.IsNearlyZero()) return;
    const auto& Unit = Round->View.Units[Index];
    if (Round->TriggerMonsterRules(RunItemHitRules::EEvent::Shove, Index)) return;
    auto& Slide = Round->Knockbacks.FindOrAdd(Unit.UnitId);
    Slide = ACombatRoundCoordinator::FKnockback();
    Slide.Direction = Direction.GetSafeNormal2D();
    Slide.Distance = Distance;
    Unit.Unit->SetRoundMovementVelocity(FVector::ZeroVector);
}

void FCombatFairEvents::Shock(int32 Source, int32 Target)
{
    if (!Alive(Target)) return;
    FCombatRoundSkill Carrier;
    CombatItemPassives::Add(Carrier, ProjectACombatTags::Status_Shocked, 5);
    Round->ApplyStatusesFromHit(Target, Carrier, Source);
}

void FCombatFairEvents::Firework(int32 Owner, bool bLate)
{
    int32 Center = INDEX_NONE;
    int32 Count = 0;
    for (int32 Index = 0; Index < Effects.Num(); ++Index)
    {
        if (!Alive(Index) || !Round->View.Units[Index].bEnemy) continue;
        if (!bLate)
        {
            if (Center == INDEX_NONE || FVector::DistSquared2D(NearGate, Point(Index)) < FVector::DistSquared2D(NearGate, Point(Center))) Center = Index;
            continue;
        }
        int32 Nearby = 0;
        for (int32 Other = 0; Other < Effects.Num(); ++Other)
        {
            if (Alive(Other) && Round->View.Units[Other].bEnemy
                && FVector::Dist2D(Point(Other), Point(Index)) <= 300.0) ++Nearby;
        }
        if (Nearby <= Count) continue;
        Count = Nearby;
        Center = Index;
    }
    if (Center == INDEX_NONE) return;
    const FVector Origin = Point(Center);
    for (int32 Index = 0; Index < Effects.Num(); ++Index)
    {
        if (!Alive(Index) || !Round->View.Units[Index].bEnemy
            || FVector::Dist2D(Origin, Point(Index)) > (bLate ? 300.0 : 150.0)) continue;
        Round->ApplyStatusDamage(Index, Round->View.Units[Owner].Unit, ProjectACombatTags::Skill_Attack_Magic, bLate ? 20.f : 12.f, TEXT("마지막 불꽃"));
    }
}

void FCombatFairEvents::Start(ACombatRoundCoordinator& Owner)
{
    *this = FCombatFairEvents();
    const auto* Game = Owner.GetGameInstance();
    const auto* Run = Game ? Game->GetSubsystem<URunStateSubsystem>() : nullptr;
    if (Run && Run->IsTargetRun() && RunCompanions::IsTrial(Run->GetTargetRunState(), Run->GetCompletedNodes().Num())) return;
    static const FGameplayTag Fair = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Fair"));
    const auto& Units = Owner.View.Units;
    if (!Units.ContainsByPredicate([](const auto& Unit) { return !Unit.bEnemy && IsValid(Unit.Unit) && Unit.Unit->GetTownEffects().HasTag(Fair); })) return;
    Round = &Owner;
    Effects.SetNum(Units.Num());
    int32 Allies = 0;
    int32 Enemies = 0;
    int32 Flood = 0;
    int32 Surface = 0;
    bool bPaper = false;
    int32 Thin = 0;
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        if (!Alive(Index)) continue;
        if (Units[Index].bEnemy)
        {
            BackGate += Point(Index);
            ++Enemies;
            continue;
        }
        NearGate += Point(Index);
        ++Allies;
        Effects[Index] = Units[Index].Unit->GetTownEffects().Filter(FGameplayTagContainer(Fair));
        if (Has(Index, TEXT("Flag.Carry"))) Flags.Add(Index);
        if (Has(Index, TEXT("Crown.Laurel"))) Laurels.Add(Index);
        if (Has(Index, TEXT("Glass.Thin"))) ++Thin;
        if (Has(Index, TEXT("Paper.Wing"))) bPaper = true;
        if (Has(Index, TEXT("Bell.Dawn"))) bBlockStatus[0] = bBlockStatus[1] = true;
        if (Has(Index, TEXT("Bell.Dusk"))) bDusk = true;
        if (Has(Index, TEXT("Books.Reverse"))) Books[0] = Books[1] = EShot::Reverse;
        if (Has(Index, TEXT("Books.Close"))) Books[0] = Books[1] = EShot::Cancel;
        if (Has(Index, TEXT("Spark.Long"))) LateSparks.Add(Index);
        if (Has(Index, TEXT("Fuse.Gate")) || Has(Index, TEXT("Fuse.Depth"))) Fuses.Add(Index);
        if (Has(Index, TEXT("Eclipse.Start"))) DarkUntil = Owner.SimulationTime + 5.0;
        if (Has(Index, TEXT("Eclipse.Kill"))) bOnDeath = true;
        if (Has(Index, TEXT("Current.Left"))) Tide = 1;
        if (Has(Index, TEXT("Current.Swap"))) Tide = 2;
        if (Has(Index, TEXT("Flood.Narrow"))) ++Flood;
        if (Has(Index, TEXT("Flood.Wide"))) --Flood;
        if (Has(Index, TEXT("Sand.Soft"))) --Surface;
        if (Has(Index, TEXT("Sand.Hard"))) ++Surface;
    }
    if (bPaper) Books[1] = EShot::Cancel;
    Sand += 0.2f * FMath::Clamp(Surface, -1, 1);
    NearGate /= FMath::Max(1, Allies);
    BackGate /= FMath::Max(1, Enemies);
    const FVector Front = (BackGate - NearGate).GetSafeNormal2D();
    Side = FVector::CrossProduct(Front, FVector::UpVector).GetSafeNormal2D();
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        if (!Alive(Index)) continue;
        const bool bFoe = Units[Index].bEnemy;
        if (Flood)
        {
            const FVector Heading = bFoe ? -Front : Front;
            const double Depth = FVector::DotProduct(Point(Index) - (bFoe ? BackGate : NearGate), Heading);
            if (Depth >= -1.0) Push(Index, Heading, 100.f);
            else if (Flood < 0) Push(Index, -Heading, 100.f);
        }
        if (bFoe) continue;
        int32 Shield = 10 * Thin;
        if (Has(Index, TEXT("Glass.Thick"))) Shield += 32;
        if (Has(Index, TEXT("Crown.Iron"))) Shield += 30;
        if (Shield) CombatItemPassives::Grant(Owner.View.Units[Index], static_cast<float>(Shield));
        if (Has(Index, TEXT("Spark.Short"))) Firework(Index, false);
        if (Has(Index, TEXT("Orb.Foe"))) Shock(Index, Closest(Index, true, MAX_flt));
        if (Has(Index, TEXT("Orb.Self"))) Shock(Index, Index);
    }
}

void FCombatFairEvents::Advance()
{
    if (!Round) return;
    const double Now = Round->SimulationTime;
    if (Tide && Now >= (Wave + 1) * 4.0)
    {
        const FVector Heading = Tide == 2 && Wave % 2 ? -Side : Side;
        ++Wave;
        for (int32 Index = 0; Index < Effects.Num(); ++Index) Push(Index, Heading, 200.f);
    }
    if (Now >= 6.0 && !LateSparks.IsEmpty())
    {
        for (int32 Owner : LateSparks) Firework(Owner, true);
        LateSparks.Reset();
    }
    for (int32 I = Fuses.Num() - 1; I >= 0; --I)
    {
        const int32 Owner = Fuses[I];
        const bool bGate = Has(Owner, TEXT("Fuse.Gate"));
        if (Now < (bGate ? 2.0 : 6.0)) continue;
        Fuses.RemoveAt(I);
        const FVector Origin = FMath::Lerp(NearGate, BackGate, bGate ? 0.25 : 0.75);
        for (int32 Index = 0; Index < Effects.Num(); ++Index)
        {
            if (!Alive(Index) || FVector::Dist2D(Point(Index), Origin) > 300.0) continue;
            Round->ApplyStatusDamage(Index, nullptr, ProjectACombatTags::Skill_Attack_Magic, 20.f, TEXT("협곡 낙석"));
        }
    }
    if (!bDusk || Now < 5.0) return;
    bDusk = false;
    using namespace ProjectACombatTags;
    for (int32 Index = 0; Index < Effects.Num(); ++Index)
    {
        if (!Alive(Index)) continue;
        auto& Entry = Round->View.Units[Index];
        for (const FGameplayTag& Status : TArray<FGameplayTag>{Status_Burning, Status_Poisoned, Status_Chilled, Status_Shocked, Status_Bleeding}) CombatItemPassives::Remove(Entry, Status);
        if (Round->ChillStacks.IsValidIndex(Index)) Round->ChillStacks[Index].Reset();
        if (Round->Passives.IsValidIndex(Index) && Round->Passives[Index].bRuleStunned && Round->ActionBlockedUntil.IsValidIndex(Index))
        {
            Round->Passives[Index].bRuleStunned = false;
            Round->ActionBlockedUntil[Index] = FMath::Max(Now, Round->TownStates.IsValidIndex(Index) ? Round->TownStates[Index].SealUntil : 0.0);
        }
    }
}

void FCombatFairEvents::Death(int32 Index)
{
    if (!Effects.IsValidIndex(Index)) return;
    if (bOnDeath)
    {
        DarkUntil = Round->SimulationTime + 5.0;
        bOnDeath = false;
    }
    if (!Flags.Contains(Index)) return;
    Flags.Remove(Index);
    const int32 Next = Closest(Index, false, MAX_flt);
    if (Next != INDEX_NONE) Flags.AddUnique(Next);
}

bool FCombatFairEvents::BlockStatus(int32 Index, FGameplayTag Status)
{
    if (!Effects.IsValidIndex(Index)) return false;
    bool& Available = bBlockStatus[Round->View.Units[Index].bEnemy ? 1 : 0];
    if (!Available || !Status.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Status")))) return false;
    Available = false;
    return true;
}

FCombatFairEvents::EShot FCombatFairEvents::Projectile(int32 Index)
{
    if (!Effects.IsValidIndex(Index)) return EShot::Normal;
    auto& First = Books[Round->View.Units[Index].bEnemy ? 1 : 0];
    const auto Rule = First;
    First = EShot::Normal;
    return Rule;
}

void FCombatFairEvents::Reflect(int32 Index, const FCombatRoundSkill& Skill, float Power)
{
    if (!Alive(Index)) return;
    auto* Source = Round->View.Units[Index].Unit.Get();
    FCombatRoundSkill Attack = Skill;
    if (Source->CharacterEquipment && Source->CharacterEquipment->HasEquipmentLoadout()) CombatSkillExecution::ResolveEquippedPower(Source->CharacterEquipment->GetEquipment(), Attack);
    const float Scale = Skill.Power > 0.f ? Power / Skill.Power : 1.f;
    const float Amount = (Attack.Power + Source->GetAttackStatBonus(Skill.EffectTags)) * Skill.Variant.PowerScale * Scale;
    const bool bPhysical = CombatSkillExecution::IsPhysical(Skill.EffectTags);
    const auto& Element = bPhysical ? ProjectACombatTags::Skill_Element_Physical : ProjectACombatTags::Skill_Attack_Magic;
    Round->ApplyStatusDamage(Index, Source, Element, bPhysical ? Round->ScaleNormalDamage(Index, Amount) : Amount, TEXT("거꾸로 읽는 서가"), nullptr, ECombatReportOrigin::Reflect);
}

void FCombatFairEvents::Modify(int32 Source, int32 Target, FCombatRoundSkill& Skill)
{
    if (!Effects.IsValidIndex(Source) || !Effects.IsValidIndex(Target) || Round->View.Units[Source].bEnemy) return;
    for (const int32 Owner : Laurels)
    {
        if (!Alive(Owner) || Owner == Source || FVector::Dist2D(Point(Owner), Point(Source)) > 400.0) continue;
        Skill.Power *= 1.15f;
        break;
    }
    if (Spend(Source, TEXT("Paper.Fire"))) CombatItemPassives::Add(Skill, ProjectACombatTags::Status_Burning, 8);
    if (Spend(Source, TEXT("Fuel.Oil"))) CombatItemPassives::Add(Skill, ProjectACombatTags::Status_Burning, 6);
    if (!Spend(Source, TEXT("Orb.Self"))) return;
    for (int32 Other = 0; Other < Effects.Num(); ++Other)
    {
        if (Alive(Other) && Round->View.Units[Other].bEnemy
            && FVector::Dist2D(Point(Other), Point(Target)) <= 300.0) Shock(Source, Other);
    }
}

void FCombatFairEvents::Share(int32 Source, int32 Target, float& Damage)
{
    if (Damage <= 0.f || !Spend(Target, TEXT("Guard.Close"))) return;
    const int32 Ally = Closest(Target, false, 300.f);
    if (Ally == INDEX_NONE) return;
    Damage *= 0.5f;
    Round->ApplyStatusDamage(Ally, Round->View.Units[Source].Unit, ProjectACombatTags::Skill_Attack_Magic, Damage, TEXT("밀집 대형"));
    Round->CombatReport.RecordLink(Ally, Target, ECombatLinkKind::SharedDamage, Damage);
}

float FCombatFairEvents::Walk(int32 Index) const
{
    if (!Effects.IsValidIndex(Index)) return 1.f;
    float Scale = Sand;
    if (Round->View.Units[Index].bEnemy) return Scale;
    if (Has(Index, TEXT("Fuel.Pure")) && Round->SimulationTime < 3.0) Scale *= 1.4f;
    if (Has(Index, TEXT("Guard.Loose")) && Closest(Index, false, 300.f) == INDEX_NONE) Scale *= 1.25f;
    if (Flags.Contains(Index)) return Scale * 0.85f;
    for (int32 Flag : Flags)
    {
        if (Alive(Flag) && FVector::Dist2D(Point(Flag), Point(Index)) <= 400.0) return Scale * 1.2f;
    }
    return Scale;
}

bool FCombatFairEvents::Eclipse() const
{
    return Round && Round->SimulationTime < DarkUntil;
}

void FCombatFairEvents::Prepare(FCombatRoundSkill& Skill) const
{
    if (!Eclipse() || Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)
        || !CombatSkillExecution::IsDirectDamage(Skill)) return;
    Skill.HitRange *= 0.7f;
    if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)) Skill.ProjectileLifetime *= 0.7f;
}
