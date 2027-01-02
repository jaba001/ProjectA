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
        if (TargetId == INDEX_NONE) return false;
        const FRule* Rule = FindEquippedRule(Effect);
        if (!Rule) return false;
        FActivation& Activation = Extra.TargetCooldowns.FindOrAdd(Rule->Tag).FindOrAdd(TargetId);
        if (!Activation.CanActivate(*Rule, Now)) return false;
        Activation.Record(*Rule, Now);
        return true;
    }

    int32 FState::SpellCost(const FCombatRoundSkill& Skill) const
    {
        if (Skill.MPCost <= 0 || !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)) return Skill.MPCost;
        const bool bToxin = Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Toxin")));
        return FMath::Max(0, Skill.MPCost - Extra.NextSpellDiscount - (bToxin ? FMath::RoundToInt(Amount("Verdure")) : 0));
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
    if (!CombatStatusRules::Has(Caster.Statuses, Status_Bleeding) || !CombatItemPassives::IsAttack(Skill)) return false;
    bool bKeepBleed = false;
    for (int32 Other = 0; Other < Passives.Num(); ++Other)
    {
        FCombatRoundUnitView& Enemy = View.Units[Other];
        if (Enemy.bEnemy == Caster.bEnemy
            || !IsValid(Enemy.Unit)
            || !Enemy.Unit->IsUnitAlive()) continue;
        CombatItemPassives::FState& State = Passives[Other];
        if (State.Extra.BleedingEnemies.Contains(Caster.UnitId) && State.UseOnTarget("SustainBleed", Caster.UnitId, SimulationTime))
        {
            bKeepBleed = true;
            CombatItemPassives::Grant(Enemy, State.Amount("SustainBleed"), true);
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
    if (Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Power.Shield")))) Skill.Power += State.Amount("ShieldSmith");
    if (bFirst && Skill.EffectTags.HasTag(Skill_Attack_Melee)
        && State.Has("Pincer"))
    {
        // Another living ally has to stand next to the same enemy.
        // 살아 있는 다른 아군이 같은 적 곁에 있어야 합니다.
        const FVector Position = Target.Unit->GetActorLocation();
        const bool bFlanked = View.Units.ContainsByPredicate([&](const FCombatRoundUnitView& Ally)
        {
            return Ally.UnitId != Attacker.UnitId
                && Ally.bEnemy == Attacker.bEnemy
                && IsValid(Ally.Unit)
                && Ally.Unit->IsUnitAlive()
                && FVector::Dist2D(Ally.Unit->GetActorLocation(), Position) <= CombatItemPassives::PincerRangeCm;
        });
        if (bFlanked) Skill.Power += State.Amount("Pincer");
    }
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

// A guard captain takes part of a direct hit on the ally nearest to the captain. The shared part does not trigger anything further.
// 수호대장은 자신과 가장 가까운 아군이 받는 직접 피해 일부를 대신 받습니다. 분담한 피해는 다른 효과를 일으키지 않습니다.
void ACombatRoundCoordinator::ShareEquipmentDamage(int32 Index, AUnitBase* Source, float& Damage)
{
    for (int32 Other = 0; Other < View.Units.Num() && Damage > 0.f; ++Other)
    {
        const FCombatRoundUnitView& Guard = View.Units[Other];
        if (Other == Index
            || Guard.bEnemy != View.Units[Index].bEnemy
            || !IsValid(Guard.Unit)
            || !Guard.Unit->IsUnitAlive()) continue;
        CombatItemPassives::FState& State = Passives[Other];
        const CombatItemPassives::FRule* Rule = State.FindEquippedRule("Sharing");
        if (!Rule || FindAdjacentUnit(Other, MAX_flt) != Index) continue;
        const float Taken = FMath::Min3(Damage * Rule->Amount, CombatItemPassives::ShareLimit - State.Extra.Shared, Guard.HP - 1.f);
        if (Taken <= 0.f) continue;
        Damage -= Taken;
        State.Extra.Shared += Taken;
        CombatReport.RecordLink(Other, Index, ECombatLinkKind::SharedDamage, Taken);
        TGuardValue<bool> Sharing(State.ShieldLinks.bSharingDamage, true);
        ApplyStatusDamage(Other, Source, ProjectACombatTags::Skill_Element_Physical, Taken, TEXT("피해 분담"));
    }
}

float ACombatRoundCoordinator::GetEquippedSpeed(int32 Index) const
{
    const float Bonus = bAutoBattle && Passives.IsValidIndex(Index) ? Passives[Index].Extra.SpeedBonus : 0.f;
    return View.Units[Index].Unit->GetCombatSpeed() + Bonus;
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
        ApplyStatusDamage(Other, Source.Unit, ProjectACombatTags::Skill_Element_Physical, ScaleNormalDamage(Other, Extra.HeavyPower * State.Amount("AnvilShock")), TEXT("모루 충격"));
    }
}
