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

    static bool IsTimely(const RunItemHitRules::FRule& Rule, const FHitRuleState& State, int32 TargetId)
    {
        switch (Rule.Timing)
        {
        case ETiming::FirstHit: return State.CastHits == 0;
        case ETiming::EachTarget: return !State.CastTargets.Contains(TargetId);
        case ETiming::OncePerEnemy: return !State.Seen.Contains(TargetId);
        case ETiming::Repeat: return State.Seen.Contains(TargetId) && !State.CastTargets.Contains(TargetId);
        default: return true;
        }
    }

    static bool MeetsCondition(const RunItemHitRules::FRule& Rule, const FState& Owner, const FCombatRoundUnitView& Defender)
    {
        if (Rule.Condition == ECondition::LoneEnemy && Owner.LivingFoes != 1) return false;
        if (Rule.Condition == ECondition::MultiHit && Owner.CastReach < 2) return false;
        if (Rule.Condition == ECondition::SingleHit && Owner.CastReach != 1) return false;
        return !Rule.RequiredStatus.IsValid() || CombatStatusRules::GetValue(Defender.Statuses, Rule.RequiredStatus) >= Rule.RequiredValue;
    }

    static void ConsumeStatus(FCombatRoundUnitView& Target, FGameplayTag Status, int32 Amount)
    {
        FCombatStatusEntry* Found = Target.Statuses.FindByPredicate([Status](const FCombatStatusEntry& Entry) { return Entry.Status == Status; });
        if (!Found) return;
        Found->Value -= Amount;
        if (Found->Value <= 0) CombatStatusRules::Remove(Target.Statuses, Status);
        CombatStatusRules::SyncOwnedTags(Target.Unit, Target.Statuses);
    }

    void ApplyHitRules(FState& Owner, FCombatRoundUnitView& Defender, const FCombatRoundSkill& Hit, TArray<FCombatStatusApplication>& Riders, float& Damage)
    {
        for (FHitRuleState& State : Owner.HitRules)
        {
            // Count this cast as soon as one of the item's rows accepts the hit, whether or not the row then triggers.
            // 아이템의 행 하나라도 이 적중을 받아들이면 실제 발동 여부와 관계없이 이번 시전을 셉니다.
            const int32 Cast = State.Casts + (State.CastHits == 0 ? 1 : 0);
            bool bMatched = false;
            for (const RunItemHitRules::FRule& Rule : RunItemHitRules::Find(State.Tag))
            {
                if (!MatchesHit(Rule, State, Hit)) continue;
                bMatched = true;
                if (Cast % Rule.Period != Rule.Phase
                    || !IsTimely(Rule, State, Defender.UnitId)
                    || !MeetsCondition(Rule, Owner, Defender)) continue;
                if (Rule.Consume > 0) ConsumeStatus(Defender, Rule.RequiredStatus, Rule.Consume);
                if (Rule.Status.IsValid()) Add(Riders, Rule.Status, Rule.Value);
                Damage = (Damage + Rule.Damage) * Rule.Scale;
            }
            if (!bMatched) continue;
            if (State.CastHits++ == 0) ++State.Casts;
            State.CastTargets.Add(Defender.UnitId);
            State.Seen.Add(Defender.UnitId);
        }
    }
}
