#include "Combat/Round/CombatRoundCoordinator.h"
#include "AbilitySystemComponent.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Unit/UnitBase.h"

namespace CombatItemPassives
{
    bool FState::UseOnTarget(FName Effect, int32 TargetId, double Now)
    {
        const FGameplayTag Tag = RunItemPassives::Effect(Effect);
        if (!Tags.HasTagExact(Tag) || TargetId == INDEX_NONE) return false;
        const FRule* Rule = RunItemPassives::Find(Tag);
        if (!Rule) return false;
        FActivation& Activation = Extra.TargetCooldowns.FindOrAdd(Tag).FindOrAdd(TargetId);
        if (Activation.ReadyAt > Now
            || (Rule->Limit > 0
                && Activation.Count >= Rule->Limit)) return false;
        ++Activation.Count;
        Activation.ReadyAt = Now + Rule->Interval;
        return true;
    }

    int32 FState::SpellCost(const FCombatRoundSkill& Skill) const
    {
        if (Skill.MPCost <= 0 || !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)) return Skill.MPCost;
        return FMath::Max(0, Skill.MPCost - Extra.NextSpellDiscount);
    }
}

// Snapshot the strongest applicable skill and the original stats once, without permanently modifying the unit.
// 가장 강한 공격과 기본 능력치를 한 번만 읽고 유닛의 영구 능력치는 변경하지 않습니다.
void ACombatRoundCoordinator::StartAdditionalEquipment(int32 Index)
{
    using namespace ProjectACombatTags;
    const FCombatRoundUnitView& Entry = View.Units[Index];
    CombatItemPassives::FState& State = Passives[Index];
    if (!IsValid(Entry.Unit) || !State.Has("BalanceStats")) return;
    const UAS_Unit* Stats = Entry.Unit->GetAttributeSet();
    if (!Stats) return;
    const FCombatRoundSkill* Strongest = nullptr;
    for (const FName Id : Entry.SkillIds)
    {
        const FCombatRoundSkill* Skill = FindSkill(Id, Entry.UnitId);
        if (!Skill || !CombatItemPassives::IsAttack(*Skill)) continue;
        if (!Strongest || Skill->Power > Strongest->Power) Strongest = Skill;
    }
    if (!Strongest) return;
    const bool bMagic = Strongest->EffectTags.HasTag(Skill_Attack_Magic);
    State.Extra.BonusStat = bMagic ? Skill_Attack_Magic.GetTag() : Skill_Attack_Melee.GetTag();
    const float OtherStat = bMagic ? Stats->GetStrength() : Stats->GetIntelligence();
    State.Extra.StatBonus = FMath::Clamp(OtherStat * 0.5f, 0.f, State.Amount("BalanceStats"));
}

bool ACombatRoundCoordinator::TriggerCastPassives(int32 Index, const FCombatRoundSkill& Skill)
{
    using namespace ProjectACombatTags;
    FCombatRoundUnitView& Caster = View.Units[Index];
    CombatItemPassives::FAdditionalState& Extra = Passives[Index].Extra;
    Extra.Healing = 0.f;
    Extra.HeavyTarget = INDEX_NONE;
    const bool bBleeding = CombatStatusRules::Has(Caster.Statuses, Status_Bleeding);
    const bool bConfused = CombatStatusRules::IsActiveThisRound(Caster.Statuses, Status_Confused);
    if (!bBleeding && !bConfused) return false;
    bool bKeepBleed = false;
    for (int32 Other = 0; Other < Passives.Num(); ++Other)
    {
        FCombatRoundUnitView& Enemy = View.Units[Other];
        if (Enemy.bEnemy == Caster.bEnemy
            || !IsValid(Enemy.Unit)
            || !Enemy.Unit->IsUnitAlive()) continue;
        CombatItemPassives::FState& State = Passives[Other];
        if (bBleeding && CombatItemPassives::IsAttack(Skill)
            && State.Extra.BleedingEnemies.Contains(Caster.UnitId)
            && State.UseOnTarget("SustainBleed", Caster.UnitId, SimulationTime))
        {
            bKeepBleed = true;
            CombatItemPassives::Grant(Enemy, State.Amount("SustainBleed"), true);
        }
        if (bConfused && State.UseOnTarget("Dream", Caster.UnitId, SimulationTime))
        {
            FCombatRoundSkill Affliction;
            const int32 Amount = FMath::RoundToInt(State.Amount("Dream"));
            CombatItemPassives::Add(Affliction, Status_Poisoned, Amount);
            CombatItemPassives::Add(Affliction, Status_Burning, Amount);
            ApplyStatusesFromHit(Index, Affliction);
        }
    }
    return bKeepBleed;
}

// Count only the wearer's own movement. Walking and rolling build separation, circling builds a side strike.
// 착용자가 직접 움직인 거리만 셉니다. 걷기와 구르기는 이탈 거리에, 원호 이동은 측면 공격에 반영합니다.
void ACombatRoundCoordinator::TrackEquipmentMovement(int32 Index, const FVector& From, const FVector& To)
{
    CombatItemPassives::FState& State = Passives[Index];
    CombatItemPassives::FAdditionalState& Extra = State.Extra;
    if (Extra.DistanceTarget != INDEX_NONE && SimulationTime <= Extra.DistanceDeadline
        && (!State.bMoving
            || State.Has("Roll")
            || State.Has("MoonRoll")))
    {
        const int32 Target = FindUnitIndex(Extra.DistanceTarget);
        if (View.Units.IsValidIndex(Target) && IsValid(View.Units[Target].Unit))
        {
            const FVector Position = View.Units[Target].Unit->GetActorLocation();
            Extra.Separation += FVector::Dist2D(To, Position) - FVector::Dist2D(From, Position);
            if (Extra.Separation >= 200.f && State.Use("Distance", SimulationTime))
            {
                Extra.bDistancePrimed = true;
                Extra.DistanceTarget = INDEX_NONE;
            }
        }
    }
    if (Extra.SideTarget == INDEX_NONE
        || (State.bMoving
            && State.ArcSpeed == 0.f)) return;
    const int32 Target = FindUnitIndex(Extra.SideTarget);
    if (!View.Units.IsValidIndex(Target) || !IsValid(View.Units[Target].Unit)) return;
    const FVector Position = View.Units[Target].Unit->GetActorLocation();
    const FVector Radial = (Extra.SideOrigin - Position).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Radial);
    Extra.SideTravel += FMath::Abs(FVector::DotProduct(Side, To - From));
    if (Extra.SideTravel >= 150.f && State.Use("SideStrike", SimulationTime))
    {
        Extra.PrimedSideTarget = Extra.SideTarget;
        Extra.SideTarget = INDEX_NONE;
    }
}

void ACombatRoundCoordinator::ModifyEquipmentHit(int32 SourceIndex, int32 Index, FCombatRoundSkill& Skill, bool bPhysical)
{
    using namespace ProjectACombatTags;
    CombatItemPassives::FState& State = Passives[SourceIndex];
    CombatItemPassives::FAdditionalState& Extra = State.Extra;
    const FCombatRoundUnitView& Attacker = View.Units[SourceIndex];
    const FCombatRoundUnitView& Target = View.Units[Index];
    const CombatItemPassives::FAdditionalState& Record = Passives[Index].Extra;
    const bool bFirst = State.Contacts.IsEmpty();
    const UAS_Unit* SourceStats = Attacker.Unit->GetAttributeSet();
    const UAS_Unit* TargetStats = Target.Unit->GetAttributeSet();
    if (bPhysical
        && SourceStats
        && SourceStats->GetShield() > 0.f
        && Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Power.Shield")))) Skill.Power *= 1.f + State.Amount("ShieldStrike");
    if (bFirst && Record.PackHitTime >= SimulationTime - 5.0
        && (Record.PackHitSource != Attacker.UnitId
            || Record.PackHitCast != State.AttackCount)) Skill.Power += State.Amount("PackHunt");
    if (bFirst && Extra.bDistancePrimed)
    {
        Skill.Power *= 1.f + State.Amount("Distance");
        Extra.bDistancePrimed = false;
    }
    if (bFirst
        && Extra.PrimedSideTarget == Target.UnitId
        && Skill.EffectTags.HasTag(Skill_Attack_Melee))
    {
        Skill.Power += State.Amount("SideStrike");
        Extra.PrimedSideTarget = INDEX_NONE;
    }
    if (TargetStats && TargetStats->GetShield() > 0.f
        && State.UseOnTarget("StripWard", Target.UnitId, SimulationTime))
    {
        const float Remaining = FMath::Max(0.f, TargetStats->GetShield() - State.Amount("StripWard"));
        Target.Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetShieldAttribute(), Remaining);
    }
}

void ACombatRoundCoordinator::RememberEquipmentHit(int32 SourceIndex, int32 Index, const FCombatRoundSkill& Skill, float HealthBefore, bool bDirect)
{
    using namespace ProjectACombatTags;
    CombatItemPassives::FState& State = Passives[SourceIndex];
    CombatItemPassives::FAdditionalState& Extra = State.Extra;
    const FCombatRoundUnitView& Attacker = View.Units[SourceIndex];
    const FCombatRoundUnitView& Target = View.Units[Index];
    if (!bDirect)
    {
        if (!State.Has("Alms") || !Skill.EffectTags.HasTag(Skill_Effect_Heal)) return;
        Extra.Healing += FMath::Max(0.f, Target.HP - HealthBefore);
        if (Extra.Healing >= 10.f && Extra.NextSpellDiscount == 0
            && State.Use("Alms", SimulationTime)) Extra.NextSpellDiscount = FMath::RoundToInt(State.Amount("Alms"));
        return;
    }
    CombatItemPassives::FAdditionalState& Record = Passives[Index].Extra;
    Record.PackHitTime = SimulationTime;
    Record.PackHitSource = Attacker.UnitId;
    Record.PackHitCast = State.AttackCount;
    const FVector Origin = Attacker.Unit->GetActorLocation();
    const FVector Position = Target.Unit->GetActorLocation();
    if (FVector::DistSquared2D(Origin, Position) >= FMath::Square(300.0)
        && State.UseOnTarget("Web", Target.UnitId, SimulationTime))
    {
        Record.SlowedUntil = SimulationTime + 2.0;
        Record.SlowFraction = State.Amount("Web");
    }
    if (State.Has("SustainBleed") && Skill.StatusApplications.ContainsByPredicate([](const FCombatStatusApplication& Status)
        { return Status.Status == Status_Bleeding && Status.Value > 0; })) Extra.BleedingEnemies.Add(Target.UnitId);
    if (State.Contacts.Num() != 1 || State.Contacts.FindRef(Target.UnitId) != 1) return;
    if (State.Has("Distance"))
    {
        Extra.DistanceTarget = Target.UnitId;
        Extra.DistanceDeadline = SimulationTime + 4.0;
        Extra.Separation = 0.f;
    }
    if (!Skill.EffectTags.HasTag(Skill_Attack_Melee)) return;
    if (State.Has("SideStrike"))
    {
        Extra.SideTarget = Target.UnitId;
        Extra.SideOrigin = Origin;
        Extra.SideTravel = 0.f;
    }
    const bool bHeavy = Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Duel")))
        || Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Cleave")));
    if (bHeavy && State.Has("AnvilShock"))
    {
        Extra.HeavyTarget = Target.UnitId;
        Extra.HeavyPower = Skill.Power;
        Extra.HeavyOrigin = Position;
        Extra.HeavyDirection = (Position - Origin).GetSafeNormal2D();
    }
}

void ACombatRoundCoordinator::FinishAdditionalEquipment(int32 Index, const FCombatRoundSkill& Skill)
{
    CombatItemPassives::FState& State = Passives[Index];
    const CombatItemPassives::FAdditionalState& Extra = State.Extra;
    if (Extra.HeavyTarget == INDEX_NONE || State.Contacts.Num() != 1
        || !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)
        || !State.Use("AnvilShock", SimulationTime)) return;
    const FCombatRoundUnitView& Source = View.Units[Index];
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(GetWorld(), Source.Unit);
    const FVector End = Extra.HeavyOrigin + Extra.HeavyDirection * 200.f;
    for (int32 Other = 0; Other < View.Units.Num(); ++Other)
    {
        const FCombatRoundUnitView& Candidate = View.Units[Other];
        if (Candidate.bEnemy == Source.bEnemy || Candidate.UnitId == Extra.HeavyTarget
            || !IsValid(Candidate.Unit)
            || !Candidate.Unit->IsUnitAlive()) continue;
        const FVector Point = Candidate.Unit->GetActorLocation();
        if (FVector::DotProduct(Point - Extra.HeavyOrigin, Extra.HeavyDirection) <= 0.f) continue;
        const float Radius = Candidate.Unit->GetCapsuleComponent()->GetScaledCapsuleRadius();
        if (FMath::PointDistToSegment(Point, Extra.HeavyOrigin, End) > Radius + Skill.MeleeRadius) continue;
        if (GetWorld()->LineTraceTestByChannel(Extra.HeavyOrigin, Point, ECC_WorldDynamic, Params, CombatCollisionPolicy::WorldResponses())) continue;
        // Reuse the non-triggering GAS damage path so the shockwave cannot recursively apply on-hit effects.
        // 적중 효과 없는 GAS 피해 경로를 재사용해 충격파가 다른 적중 발동을 일으키지 않게 합니다.
        ApplyStatusDamage(Other, Source.Unit, ProjectACombatTags::Skill_Element_Physical, Extra.HeavyPower * State.Amount("AnvilShock"), TEXT("모루 충격"));
    }
}
