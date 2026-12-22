#include "Combat/Round/CombatRoundCoordinator.h"
#include "GAS/CombatGameplayTags.h"
#include "Unit/UnitBase.h"

int32 ACombatRoundCoordinator::FindAdjacentUnit(int32 Index, float Range) const
{
    const auto& Origin = View.Units[Index];
    int32 Best = INDEX_NONE;
    for (int32 Other = 0; Other < View.Units.Num(); ++Other)
    {
        const auto& Unit = View.Units[Other];
        if (Index == Other
            || Origin.bEnemy != Unit.bEnemy
            || !IsValid(Unit.Unit)
            || !Unit.Unit->IsUnitAlive()) continue;
        const float Distance = FVector::Dist2D(Origin.Unit->GetActorLocation(), Unit.Unit->GetActorLocation());
        if (Distance > Range) continue;
        Range = Distance;
        Best = Other;
    }
    return Best;
}

void ACombatRoundCoordinator::ApplyOpeningPassives()
{
    TSet<int32> Protected;
    for (int32 Index = 0; Index < Passives.Num(); ++Index)
    {
        const auto& Member = View.Units[Index];
        for (const FName SkillId : Member.SkillIds)
        {
            const FCombatRoundSkill* Skill = FindSkill(SkillId, Member.UnitId);
            if (!Skill || !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal)) continue;
            Passives[Index].bHealer = true;
            for (int32 Other = 0; Other < Passives.Num(); ++Other)
            {
                if (View.Units[Other].bEnemy != Member.bEnemy) Passives[Other].bEnemyHealer = true;
            }
            break;
        }
    }
    for (int32 Index = 0; Index < Passives.Num(); ++Index)
    {
        auto& Unit = View.Units[Index];
        auto& State = Passives[Index];
        if (!IsValid(Unit.Unit) || !Unit.Unit->IsUnitAlive()) continue;
        const int32 Nearest = FindAdjacentUnit(Index, MAX_flt);
        if (Nearest == INDEX_NONE) State.NextReduction += State.Amount("SoloGuard") + State.Amount("SoloArmor");
        else if (State.Has("AllyShield")) CombatItemPassives::Grant(View.Units[Nearest], State.Amount("AllyShield"), false, Unit.Unit);
        if (!State.Has("StartAid")) continue;
        int32 Best = INDEX_NONE;
        for (int32 Other = 0; Other < View.Units.Num(); ++Other)
        {
            const auto& Candidate = View.Units[Other];
            if (Index == Other
                || Unit.bEnemy != Candidate.bEnemy
                || !IsValid(Candidate.Unit)
                || !Candidate.Unit->IsUnitAlive()) continue;
            if (Best == INDEX_NONE || CombatItemPassives::Fraction(Candidate) < CombatItemPassives::Fraction(View.Units[Best])) Best = Other;
        }
        if (Best == INDEX_NONE) CombatItemPassives::Grant(Unit, 10.f);
        else if (!Protected.Contains(Best))
        {
            CombatItemPassives::Grant(View.Units[Best], State.Amount("StartAid"), false, Unit.Unit);
            Protected.Add(Best);
        }
    }
}

void ACombatRoundCoordinator::UpdateEquipmentAuras(int32 Index)
{
    using namespace ProjectACombatTags;
    using namespace CombatItemPassives;
    auto& State = Passives[Index];
    auto& Entry = View.Units[Index];
    if (State.Has("Release"))
    {
        const bool bLocked = ActionBlockedUntil.IsValidIndex(Index) && ActionBlockedUntil[Index] > SimulationTime;
        if (State.bWasControlled
            && !bLocked
            && State.Use("Release", SimulationTime)) Grant(Entry, 18.f);
        State.bWasControlled = bLocked;
    }
    const bool bIce = State.Has("Permafrost");
    const bool bMarch = State.Distance >= 400.f && State.Use("March", SimulationTime);
    const bool bHold = SimulationTime - State.StillSince >= 2.0
        && State.WalkTotal >= State.NextGroupWard
        && State.Use("HoldGround", SimulationTime);
    if (!bMarch
        && !bHold
        && !bIce) return;
    int32 Best = INDEX_NONE;
    for (int32 Other = 0; Other < View.Units.Num(); ++Other)
    {
        auto& Unit = View.Units[Other];
        if (!IsValid(Unit.Unit) || !Unit.Unit->IsUnitAlive()) continue;
        if (Unit.bEnemy != Entry.bEnemy)
        {
            if (bIce && CombatStatusRules::Has(Unit.Statuses, Status_Chilled)) State.BoostUntil = SimulationTime + 2.0;
            continue;
        }
        if (bHold && FVector::DistSquared2D(Entry.Unit->GetActorLocation(), Unit.Unit->GetActorLocation()) <= 90000.0) Grant(Unit, 20.f, false, Entry.Unit);
        if (Other != Index
            && (Best == INDEX_NONE
                || Fraction(Unit) < Fraction(View.Units[Best]))) Best = Other;
    }
    if (bHold) State.NextGroupWard = State.WalkTotal + 200.f;
    if (bMarch)
    {
        State.Distance -= 400.f;
        Grant(Entry, Best == INDEX_NONE ? 20.f : 12.f);
        if (Best != INDEX_NONE) Grant(View.Units[Best], 12.f, false, Entry.Unit);
    }
}

void ACombatRoundCoordinator::SpreadBurnOnDeath(int32 Index)
{
    using namespace ProjectACombatTags;
    if (!CombatStatusRules::Has(View.Units[Index].Statuses, Status_Burning)) return;
    const int32 Other = FindAdjacentUnit(Index, 400.f);
    for (int32 EffectOwnerIndex = 0; EffectOwnerIndex < Passives.Num(); ++EffectOwnerIndex)
    {
        auto& Unit = View.Units[EffectOwnerIndex];
        if (Unit.bEnemy == View.Units[Index].bEnemy
            || !IsValid(Unit.Unit)
            || !Unit.Unit->IsUnitAlive()) continue;
        if (!Passives[EffectOwnerIndex].Use("IgniteDeath", SimulationTime)) continue;
        if (Other == INDEX_NONE) CombatItemPassives::Grant(Unit, 8.f);
        else
        {
            FCombatRoundSkill Spread;
            CombatItemPassives::Add(Spread, Status_Burning, 6);
            CombatItemPassives::LimitStatuses(Passives[EffectOwnerIndex], Passives[Other], View.Units[Other], Spread.StatusApplications, SimulationTime);
            ApplyStatusesFromHit(Other, Spread, EffectOwnerIndex);
        }
    }
}

// Secondary explosions and delayed hits reach GAS outside the direct hit path. Both paths spend the same single protection.
// 부가 폭발과 지연 타격은 직격 처리 밖에서 GAS에 도달하며 양쪽 모두 같은 일회성 생존 효과를 소모합니다.
void ACombatRoundCoordinator::HandleLethalDamage(const UAS_Unit* Attributes, float& Damage, int32 Index)
{
    if (bCleaningUp
        || View.Phase != ECombatRoundPhase::Resolving
        || !View.Units.IsValidIndex(Index)
        || !IsValid(View.Units[Index].Unit)
        || View.Units[Index].Unit->GetAttributeSet() != Attributes) return;
    PreventFatal(Index, Damage);
}

bool ACombatRoundCoordinator::PreventFatal(int32 Index, float& Amount)
{
    if (!bAutoBattle || !Passives.IsValidIndex(Index)) return false;
    auto& Defense = Passives[Index];
    auto& Entry = View.Units[Index];
    if (Defense.bSpentLife || !Entry.Unit->GetAttributeSet()) return false;
    const float Total = Entry.Unit->GetAttributeSet()->GetHP() + Entry.Unit->GetAttributeSet()->GetShield();
    if (Amount < Total || Total <= 0.f) return false;
    if (Defense.Use("FatalGuard", SimulationTime))
    {
        CombatItemPassives::Grant(Entry, Defense.Amount("FatalGuard"));
        Amount = 0.f;
    }
    else if (Defense.Use("LastLife", SimulationTime)) Amount = FMath::Max(0.f, Total - Defense.Amount("LastLife"));
    else return false;
    Defense.bSpentLife = true;
    return true;
}

void ACombatRoundCoordinator::HandleEquipmentImpact(int32 Index, int32 SourceIndex, FCombatRoundSkill& HitSkill, float Health, float Shield, bool bDirectDamage)
{
    using namespace ProjectACombatTags;
    using namespace CombatItemPassives;
    auto& Offense = Passives[SourceIndex];
    auto& Defense = Passives[Index];
    auto& Target = View.Units[Index];
    auto& Source = View.Units[SourceIndex];
    if (!bDirectDamage)
    {
        const float Healed = FMath::Max(0.f, Target.HP - Health);
        if (Healed > 0.f)
        {
            if (Offense.Use("StoreHealing", SimulationTime)) Offense.SpellBonus += Healed * 0.5f;
            if (const FRule* ShieldRule = Defense.FindEquippedRule("HealShield"))
            {
                const float Converted = FMath::Min(ShieldRule->Amount - Defense.Converted, FMath::FloorToFloat(Healed * 0.5f));
                Grant(Target, Converted);
                Defense.Converted += Converted;
            }
            if (Defense.Has("Overflow")) Grant(Target, HitSkill.Power - Healed);
        }
        if (Offense.Use("Cleanse", SimulationTime))
        {
            int32 Best = 0;
            FGameplayTag Debuff;
            for (const FGameplayTag& Tag : TArray<FGameplayTag>{Status_Burning, Status_Poisoned, Status_Chilled})
            {
                const int32 Value = CombatStatusRules::GetValue(Target.Statuses, Tag);
                if (Value <= Best) continue;
                Best = Value;
                Debuff = Tag;
            }
            if (Debuff.IsValid()) CombatItemPassives::Remove(Target, Debuff);
            else Grant(Target, 12.f, false, Source.Unit);
        }
        return;
    }
    if (Defense.ThreatCaster == Source.UnitId) Defense.ThreatCaster = INDEX_NONE;
    AfterHit(Offense, Defense, Source, Target, HitSkill, SimulationTime, Health, Shield);
    FCombatRoundSkill Counter;
    if (HitSkill.EffectTags.HasTag(Skill_Attack_Melee))
    {
        if (Defense.Use("BurnCounter", SimulationTime)) Add(Counter, Status_Burning, 5);
        if (Defense.Use("ChillCounter", SimulationTime)) Add(Counter, Status_Chilled, 3);
        if (Defense.Use("FrostCounter", SimulationTime)) Add(Counter, Status_Chilled, 2);
    }
    if (Target.HP < Health && Defense.Use("PoisonCounter", SimulationTime)) Add(Counter, Status_Poisoned, Defense.Amount("PoisonCounter"));
    const bool bSelfIgnite = Offense.Use("SelfIgnite", SimulationTime);
    if (bSelfIgnite) Add(HitSkill, Status_Burning, 2);
    if (!HitSkill.StatusApplications.IsEmpty() && Defense.Use("Mirror", SimulationTime))
    {
        Counter.StatusApplications.Add(HitSkill.StatusApplications[0]);
        HitSkill.StatusApplications.RemoveAt(0);
    }
    if (Source.Unit->IsUnitAlive())
    {
        // Counter statuses pass the wearer's status bonuses and the attacker's status protection like any other application.
        // 반격으로 거는 상태도 다른 부여와 같이 착용자의 추가량과 공격자의 상태 방어를 거칩니다.
        LimitStatuses(Defense, Offense, Source, Counter.StatusApplications, SimulationTime);
        if (bSelfIgnite)
        {
            // The self-burn is a cost, so only the wearer's own status protection changes it.
            // 자기 화상은 대가이므로 착용자 자신의 상태 방어만 적용하고 추가량은 더하지 않습니다.
            FState Unequipped;
            TArray<FCombatStatusApplication> SelfBurn;
            Add(SelfBurn, Status_Burning, 1);
            LimitStatuses(Unequipped, Offense, Source, SelfBurn, SimulationTime);
            for (const FCombatStatusApplication& Burn : SelfBurn) Add(Counter, Burn.Status, Burn.Value);
        }
        if (!Counter.StatusApplications.IsEmpty()) ApplyStatusesFromHit(SourceIndex, Counter, Index);
    }
    if (!Target.Unit->IsUnitAlive()) return;
    if (CombatStatusRules::Has(Target.Statuses, Status_Poisoned) && Offense.Use("Spore", SimulationTime))
    {
        float Closest = 300.f;
        int32 Best = INDEX_NONE;
        for (int32 Other = 0; Other < View.Units.Num(); ++Other)
        {
            const auto& Candidate = View.Units[Other];
            if (Other == Index
                || Target.bEnemy != Candidate.bEnemy
                || !IsValid(Candidate.Unit)
                || !Candidate.Unit->IsUnitAlive()) continue;
            const float Distance = FVector::Dist2D(Candidate.Unit->GetActorLocation(), Target.Unit->GetActorLocation());
            if (Distance > Closest) continue;
            Closest = Distance;
            Best = Other;
        }
        if (Best == INDEX_NONE) Add(HitSkill, Status_Poisoned, 1);
        else
        {
            FCombatRoundSkill Spread;
            Add(Spread, Status_Poisoned, Offense.Amount("Spore"));
            LimitStatuses(Offense, Passives[Best], View.Units[Best], Spread.StatusApplications, SimulationTime);
            ApplyStatusesFromHit(Best, Spread, SourceIndex);
        }
    }
    if (Fraction(Target) > 0.3f) return;
    for (int32 Other = 0; Other < Passives.Num(); ++Other)
    {
        auto& Ally = View.Units[Other];
        if (Ally.bEnemy != Target.bEnemy
            || !IsValid(Ally.Unit)
            || !Ally.Unit->IsUnitAlive()) continue;
        if (Passives[Other].Use("Rescue", SimulationTime)) Grant(Target, 25.f, false, Ally.Unit);
        if (Fraction(Target) <= 0.25f && Passives[Other].Use("PartyHeal", SimulationTime))
        {
            Grant(Target, Life(Target) * 0.25f, true, Ally.Unit);
            for (int32 Member = 0; Member < Passives.Num(); ++Member)
            {
                if (View.Units[Member].bEnemy == Target.bEnemy) Passives[Member].Use("PartyHeal", SimulationTime);
            }
        }
    }
}
