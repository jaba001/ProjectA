#include "Combat/Round/CombatFixedEvents.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Engine/GameInstance.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunFixedEvents.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownServices.h"
#include "Unit/UnitBase.h"

bool FCombatFixedEvents::Alive(int32 Index) const
{
    if (!Round || !Round->View.Units.IsValidIndex(Index)) return false;
    const auto& Unit = Round->View.Units[Index].Unit;
    return IsValid(Unit) && Unit->IsUnitAlive() && Unit->GetAttributeSet() && Unit->GetAttributeSet()->GetHP() > 0.f;
}

bool FCombatFixedEvents::HasAlly(int32 Index) const
{
    for (int32 Other = 0; Other < Round->View.Units.Num(); ++Other)
    {
        if (Index != Other && Round->View.Units[Index].bEnemy == Round->View.Units[Other].bEnemy && Alive(Other)) return true;
    }
    return false;
}

bool FCombatFixedEvents::Has(int32 Index, const TCHAR* Tag) const
{
    return Entries.IsValidIndex(Index) && Entries[Index].Effects.HasTagExact(FGameplayTag::RequestGameplayTag(FName(Tag)));
}

bool FCombatFixedEvents::Consume(int32 Index, const TCHAR* Tag)
{
    if (!Has(Index, Tag)) return false;
    Entries[Index].Effects.RemoveTag(FGameplayTag::RequestGameplayTag(FName(Tag)));
    return true;
}

void FCombatFixedEvents::Start(ACombatRoundCoordinator& Owner)
{
    Entries.Reset();
    Pulses.Reset();
    Round = &Owner;
    auto* Instance = Owner.GetGameInstance();
    const auto* Run = Instance ? Instance->GetSubsystem<URunStateSubsystem>() : nullptr;
    if (!Run || !Run->IsTargetRun()
        || Run->GetPhase() != ERunPhase::Combat) return;
    const auto& State = Run->GetTargetRunState();
    const int32 Combat = Run->GetCompletedNodes().Num();
    if (Combat % 2 != 0 || RunCompanions::IsTrial(State, Combat)
        || State.Gladiators.IsOpen(Combat)) return;
    const int32 Visit = RunTownServices::VisitNumber(Combat);
    for (int32 Index = 0; Index < Owner.View.Units.Num(); ++Index)
    {
        const auto& Unit = Owner.View.Units[Index];
        if (Unit.bEnemy || Unit.CompanionTag.IsValid()
            || !Alive(Index)) continue;
        const int32 Slot = Unit.Unit->GetTacticSlot();
        const auto* Member = Run->GetPartyMembers().FindByPredicate([Slot](const FRunPartyMember& M) { return M.bCreated && M.SlotIndex == Slot; });
        if (!Member) continue;
        Configure(Index, RunFixedEvents::CombatEffects(State.TownEncounter, Visit, Member->CharacterId));
    }
}

void FCombatFixedEvents::Configure(int32 Index, FGameplayTagContainer Effects)
{
    if (Effects.IsEmpty() || !Alive(Index)) return;
    if (Entries.IsEmpty()) Entries.SetNum(Round->View.Units.Num());
    Entries[Index].Effects = MoveTemp(Effects);
    if (Consume(Index, TEXT("Town.Fixed.Crack.Shield"))) CombatItemPassives::Grant(Round->View.Units[Index], 20.f);
    CheckShield(Index);
}

bool FCombatFixedEvents::HasDecoys() const
{
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        if (Has(Index, TEXT("Town.Fixed.Straw.Front")) && Alive(Index)) return true;
    }
    return false;
}

bool FCombatFixedEvents::Allows(int32 Source, int32 Target, const FCombatRoundSkill& Skill, bool bPriority) const
{
    if (!Entries.IsValidIndex(Target) || !Entries.IsValidIndex(Source)
        || Source == Target) return true;
    const bool bEnemy = Round->View.Units[Target].bEnemy != Round->View.Units[Source].bEnemy;
    if (Has(Target, TEXT("Town.Fixed.Cat.Name")) && HasAlly(Target)
        && (bEnemy || Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal))) return false;
    if (!bPriority || !bEnemy
        || !Round->View.Units[Source].bEnemy || !CombatItemPassives::IsAttack(Skill)) return true;
    return Has(Target, TEXT("Town.Fixed.Straw.Front")) || !HasDecoys();
}

void FCombatFixedEvents::Cast(int32 Source, int32 Target, const FCombatRoundSkill& Skill)
{
    if (!Entries.IsValidIndex(Source) || !CombatItemPassives::IsAttack(Skill)) return;
    Consume(Source, TEXT("Town.Fixed.Cat.Name"));
    Entries[Source].bBoosted = Consume(Source, TEXT("Town.Fixed.Petal.Early"));
    if (Entries.IsValidIndex(Target) && Round->View.Units[Target].bEnemy != Round->View.Units[Source].bEnemy
        && Consume(Target, TEXT("Town.Fixed.Straw.Front"))) Entries[Source].DecoyTarget = Target;
}

void FCombatFixedEvents::Settled(int32 Source)
{
    if (!Entries.IsValidIndex(Source)) return;
    Entries[Source].DecoyTarget = INDEX_NONE;
    Entries[Source].bBoosted = false;
}

bool FCombatFixedEvents::Intercept(int32 Source, int32 Target, const FCombatRoundSkill& Skill)
{
    if (!Entries.IsValidIndex(Source) || !Entries.IsValidIndex(Target)
        || Round->View.Units[Target].bEnemy == Round->View.Units[Source].bEnemy) return false;
    if (Entries[Source].DecoyTarget == Target)
    {
        Entries[Source].DecoyTarget = INDEX_NONE;
        return true;
    }
    if (CombatItemPassives::IsShot(Skill) && Consume(Target, TEXT("Town.Fixed.Straw.Back"))) return true;
    return Consume(Target, TEXT("Town.Fixed.Doll.Hair"));
}

void FCombatFixedEvents::Modify(int32 Source, float& Damage) const
{
    if (Entries.IsValidIndex(Source) && Entries[Source].bBoosted) Damage *= 1.5f;
}

void FCombatFixedEvents::Prism(int32 Source, int32 Target, bool bPhysical, float& Damage)
{
    if (!Entries.IsValidIndex(Source) || !Entries.IsValidIndex(Target)
        || Damage <= 0.f || Round->View.Units[Source].bEnemy == Round->View.Units[Target].bEnemy) return;
    const FGameplayTag Type = bPhysical ? ProjectACombatTags::Skill_Element_Physical : ProjectACombatTags::Skill_Attack_Magic;
    if (Consume(Source, TEXT("Town.Fixed.Prism.Focus")))
    {
        Pulses.Add({Source, Target, Round->SimulationTime + 1.0, Damage * 1.5f, Type});
        Damage = 0.f;
        return;
    }
    if (!Consume(Source, TEXT("Town.Fixed.Prism.Split"))) return;
    const auto& Primary = Round->View.Units[Target];
    TArray<int32, TInlineAllocator<8>> Nearby;
    for (int32 Index = 0; Index < Round->View.Units.Num(); ++Index)
    {
        const auto& Other = Round->View.Units[Index];
        if (Index == Target || Other.bEnemy != Primary.bEnemy
            || !Alive(Index)) continue;
        if (FVector::DistSquared2D(Primary.Unit->GetActorLocation(), Other.Unit->GetActorLocation()) <= FMath::Square(300.0)) Nearby.Add(Index);
    }
    if (Nearby.IsEmpty()) return;
    Damage *= 0.5f;
    for (int32 Index : Nearby) Round->ApplyStatusDamage(Index, Round->View.Units[Source].Unit, Type, Damage / Nearby.Num(), TEXT("프리즘 · 흩어지는 빛"));
}

void FCombatFixedEvents::CheckShield(int32 Index)
{
    if (Has(Index, TEXT("Town.Fixed.Petal.Late")) && Alive(Index)
        && CombatItemPassives::Fraction(Round->View.Units[Index]) < 0.5f)
    {
        Consume(Index, TEXT("Town.Fixed.Petal.Late"));
        CombatItemPassives::Grant(Round->View.Units[Index], 20.f);
    }
}

void FCombatFixedEvents::Impact(int32 Source, int32 Target, float Loss)
{
    if (!Entries.IsValidIndex(Target) || !Entries.IsValidIndex(Source)
        || Round->View.Units[Source].bEnemy == Round->View.Units[Target].bEnemy) return;
    if (Consume(Target, TEXT("Town.Fixed.Doll.Thorn")) && Loss > 0.f)
    {
        Round->ApplyStatusDamage(Source, Round->View.Units[Target].Unit, ProjectACombatTags::Skill_Attack_Magic, Loss, TEXT("가시 인형"), nullptr, ECombatReportOrigin::Reflect);
    }
    if (Consume(Target, TEXT("Town.Fixed.Cat.Cry")) && Alive(Source)) Round->StunTownUnit(Source, 1.f, FText::FromString(TEXT("고양이의 울음소리")));
    CheckShield(Target);
}

void FCombatFixedEvents::Advance()
{
    for (int32 Index = Pulses.Num() - 1; Index >= 0; --Index)
    {
        const auto Pulse = Pulses[Index];
        if (Pulse.Due > Round->SimulationTime) continue;
        Pulses.RemoveAt(Index);
        if (!Alive(Pulse.Target)) continue;
        Round->ApplyStatusDamage(Pulse.Target, Round->View.Units[Pulse.Source].Unit, Pulse.Type, Pulse.Power, TEXT("프리즘 · 모인 빛"));
    }
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        if (Has(Index, TEXT("Town.Fixed.Cat.Name")) && !HasAlly(Index)) Consume(Index, TEXT("Town.Fixed.Cat.Name"));
        CheckShield(Index);
    }
}
