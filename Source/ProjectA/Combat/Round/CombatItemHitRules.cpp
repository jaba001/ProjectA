#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Game/Run/RunItemHitRules.h"
#include "Unit/UnitBase.h"

namespace CombatItemPassives
{
    using RunItemHitRules::ECondition;
    using RunItemHitRules::ETiming;

    void FState::EquipHitRules(const FGameplayTagContainer& ItemTags, FGameplayTag Slot)
    {
        for (const FGameplayTag& Tag : ItemTags)
        {
            const TConstArrayView<RunItemHitRules::FRule> Rules = RunItemHitRules::Find(Tag);
            if (Rules.IsEmpty()) continue;
            FHitRuleState& Added = HitRules.AddDefaulted_GetRef();
            Added.Tag = Tag;
            Added.Slot = Slot;
            for (const RunItemHitRules::FRule& Rule : Rules) bCountsReach |= Rule.Condition == ECondition::MultiHit || Rule.Condition == ECondition::SingleHit;
        }
    }

    static bool MatchesHit(const RunItemHitRules::FRule& Rule, const FHitRuleState& State, const FCombatRoundSkill& Hit)
    {
        if (Rule.bAmmo && Hit.AmmoCost < 1) return false;
        if (Rule.bOwnWeapon && Hit.DamageWeaponSlot != State.Slot) return false;
        return Rule.Skills.IsEmpty() || Hit.EffectTags.HasAny(Rule.Skills);
    }

    static bool IsTimely(const RunItemHitRules::FRule& Rule, const FState& Owner, const FHitRuleState& State, int32 TargetId)
    {
        switch (Rule.Timing)
        {
        case ETiming::FirstHit: return State.CastHits == 0;
        case ETiming::EachTarget: return !State.CastTargets.Contains(TargetId);
        case ETiming::OncePerEnemy: return !State.Seen.Contains(TargetId);
        case ETiming::Repeat: return State.Seen.Contains(TargetId) && !State.CastTargets.Contains(TargetId);
        // The same item in both hands shares one activation per cast.
        // 같은 아이템을 양손에 들어도 한 시전에 한 번만 발동합니다.
        case ETiming::OncePerCast: return !Owner.CastRules.Contains(&Rule);
        // Every hit on an enemy this item has already hit, including a later hit of the same cast.
        // 이 아이템으로 이미 맞힌 적에게 가는 모든 적중이며 같은 시전의 다음 타격도 포함합니다.
        case ETiming::Known: return State.Seen.Contains(TargetId);
        default: return true;
        }
    }

    // Conditions that need both actors fail when either is missing, so a rule never triggers on incomplete data.
    // 두 유닛의 실제 위치나 능력치가 필요한 조건은 하나라도 없으면 충족하지 않은 것으로 봅니다.
    static bool MeetsCondition(const RunItemHitRules::FRule& Rule, const FState& Owner, const FHitRuleState& State, const FCombatRoundUnitView& Attacker, const FCombatRoundUnitView& Defender, int32 Cast, double Now)
    {
        const bool bActors = IsValid(Attacker.Unit) && IsValid(Defender.Unit);
        const double Range = bActors ? FVector::Dist2D(Attacker.Unit->GetActorLocation(), Defender.Unit->GetActorLocation()) : -1.0;
        const double Limit = Rule.RequiredValue * 100.0;
        switch (Rule.Condition)
        {
        case ECondition::LoneEnemy:
            if (Owner.LivingFoes != 1) return false;
            break;
        case ECondition::MultiHit:
            if (Owner.CastReach < 2) return false;
            break;
        case ECondition::SingleHit:
            if (Owner.CastReach != 1) return false;
            break;
        case ECondition::FirstCast:
            if (Cast != 1) return false;
            break;
        case ECondition::LastAttacker:
            if (Attacker.LastAttackerId != Defender.UnitId) return false;
            break;
        case ECondition::OwnerShield:
            if (!IsValid(Attacker.Unit) || !Attacker.Unit->GetAttributeSet()
                || Attacker.Unit->GetAttributeSet()->GetShield() <= 0.f) return false;
            break;
        case ECondition::TargetLife:
            if (!IsValid(Defender.Unit) || !Defender.Unit->GetAttributeSet()
                || Fraction(Defender) * 100.f > Rule.RequiredValue) return false;
            break;
        case ECondition::Far:
            if (!bActors || Range < Limit) return false;
            break;
        case ECondition::Near:
            if (!bActors || Range >= Limit) return false;
            break;
        case ECondition::Still:
            if (Now - FMath::Max(Owner.StillSince, State.StillUsedAt) < Rule.RequiredValue) return false;
            break;
        case ECondition::CastStreak:
            if (State.CastStreak < Rule.RequiredValue) return false;
            break;
        case ECondition::HitStreak:
            if (State.HitStreak % Rule.RequiredValue != 0) return false;
            break;
        default:
            break;
        }
        return !Rule.RequiredStatus.IsValid() || CombatStatusRules::GetValue(Defender.Statuses, Rule.RequiredStatus) >= Rule.RequiredValue;
    }

    static void ConsumeStatus(FCombatRoundUnitView& Target, FGameplayTag Status, int32 Amount)
    {
        FCombatStatusEntry* Found = Target.Statuses.FindByPredicate([Status](const FCombatStatusEntry& Entry) { return Entry.Status == Status; });
        if (!Found) return;
#if WITH_DEV_AUTOMATION_TESTS
        Target.ConsumedStatuses.FindOrAdd(Status) += FMath::Min(Found->Value, Amount);
#endif
        Found->Value -= Amount;
        if (Found->Value <= 0) CombatStatusRules::Remove(Target.Statuses, Status);
        CombatStatusRules::SyncOwnedTags(Target.Unit, Target.Statuses);
    }

    void ApplyHitRules(FState& Owner, const FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, const FCombatRoundSkill& Hit, TArray<FCombatStatusApplication>& Riders, float& Damage, double Now)
    {
        for (FHitRuleState& State : Owner.HitRules)
        {
            const TConstArrayView<RunItemHitRules::FRule> Rules = RunItemHitRules::Find(State.Tag);
            // Count this cast as soon as one of the item's rows accepts the hit, whether or not the row then triggers.
            // 아이템의 행 하나라도 이 적중을 받아들이면 실제 발동 여부와 관계없이 이번 시전을 셉니다.
            if (!Rules.ContainsByPredicate([&State, &Hit](const RunItemHitRules::FRule& Rule) { return MatchesHit(Rule, State, Hit); })) continue;
            const bool bNewCast = State.CastHits == 0;
            const int32 Cast = State.Casts + (bNewCast ? 1 : 0);
            // Streaks follow the hits this item accepts. Another enemy restarts them from one.
            // 연속 횟수는 이 아이템이 받아들인 적중만 세며 다른 적을 맞히면 1부터 다시 셉니다.
            if (bNewCast)
            {
                State.CastStreak = State.CastTarget == Defender.UnitId ? State.CastStreak + 1 : 1;
                State.CastTarget = Defender.UnitId;
            }
            State.HitStreak = State.HitTarget == Defender.UnitId ? State.HitStreak + 1 : 1;
            State.HitTarget = Defender.UnitId;
            for (const RunItemHitRules::FRule& Rule : Rules)
            {
                if (!MatchesHit(Rule, State, Hit)
                    || Cast % Rule.Period != Rule.Phase
                    || !IsTimely(Rule, Owner, State, Defender.UnitId)
                    || !MeetsCondition(Rule, Owner, State, Attacker, Defender, Cast, Now)) continue;
                if (Rule.Consume > 0) ConsumeStatus(Defender, Rule.RequiredStatus, Rule.Consume);
                if (Rule.Status.IsValid()) Add(Riders, Rule.Status, Rule.Value);
                Damage = (Damage + Rule.Damage) * Rule.Scale;
                Owner.ArmorIgnore += Rule.ArmorIgnore;
                if (Rule.Timing == ETiming::OncePerCast) Owner.CastRules.Add(&Rule);
                if (Rule.Condition == ECondition::Still) State.StillUsedAt = Now;
            }
            if (State.CastHits++ == 0) ++State.Casts;
            State.CastTargets.Add(Defender.UnitId);
            State.Seen.Add(Defender.UnitId);
        }
    }
}
