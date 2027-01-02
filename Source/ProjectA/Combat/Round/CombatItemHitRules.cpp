#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatStatusRules.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemHitRules.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

namespace CombatItemPassives
{
    using RunItemHitRules::ECondition;
    using RunItemHitRules::ETiming;
    using RunItemHitRules::EEvent;
    using RunItemHitRules::EBonus;

    void FState::EquipHitRules(const FGameplayTagContainer& ItemTags, FGameplayTag Slot)
    {
        for (const FGameplayTag& Tag : ItemTags)
        {
            const TConstArrayView<RunItemHitRules::FRule> Rules = RunItemHitRules::Find(Tag);
            if (Rules.IsEmpty()) continue;
            FHitRuleState& Added = HitRules.AddDefaulted_GetRef();
            Added.Tag = Tag;
            Added.Slot = Slot;
            for (const RunItemHitRules::FRule& Rule : Rules)
            {
                bReceivesTeamHurt |= Rule.Event == EEvent::TeamHurt;
                bReceivesTeamHeal |= Rule.Event == EEvent::TeamHeal;
                bTracksWalk |= Rule.Event == EEvent::Move;
                bTracksEnemyCast |= Rule.Event == EEvent::EnemyCast;
                bTrackHidden |= Rule.Condition == ECondition::Hidden;
                bTracksWalk |= Rule.Condition == ECondition::SameWalk;
                bTracksParty |= Rule.Event == EEvent::Join;
                bTracksEscape |= Rule.Condition == ECondition::Away;
                bTracksSide |= Rule.Condition == ECondition::SideStep;
                bTracksParty |= Rule.Condition == ECondition::CoHit || Rule.Condition == ECondition::RecentCoHit
                    || Rule.Condition == ECondition::Beside;
                bTracksAngles |= Rule.Condition == ECondition::FanEdge || Rule.Condition == ECondition::FanCenter
                    || Rule.Condition == ECondition::NearestMidline || Rule.Condition == ECondition::FarGround;
                bTimedRules |= Rule.Event == EEvent::Idle || Rule.Event == EEvent::Recover
                    || Rule.Event == EEvent::Proximity || Rule.Bonus == EBonus::Delayed
                    || Rule.Bonus == EBonus::Regen;
                bCountsReach |= Rule.Condition == ECondition::MultiHit || Rule.Condition == ECondition::SingleHit
                    || Rule.Condition == ECondition::SinglePoint || Rule.Condition == ECondition::FirstMulti
                    || Rule.Condition == ECondition::TripleHit;
                bCountsNearby |= Rule.Condition == ECondition::Isolated || Rule.Condition == ECondition::Surrounded
                    || Rule.Condition == ECondition::IsolatedWarm || Rule.Condition == ECondition::HighestHealth
                    || Rule.Condition == ECondition::Unclaimed;
            }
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
        case ETiming::Once: return !State.Spent.Contains(&Rule);
        case ETiming::SecondHit: return State.CastHits == 1;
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
    static bool MeetsCondition(const RunItemHitRules::FRule& Rule, const FState& Owner, const FHitRuleState& State, const FCombatRoundUnitView& Attacker,
        const FCombatRoundUnitView& Defender, const FCombatRoundSkill& Hit, int32 Cast, double Now, float Lost = 0.f, float LostShield = 0.f)
    {
        const bool bActors = IsValid(Attacker.Unit) && IsValid(Defender.Unit);
        const double Range = bActors ? FVector::Dist2D(Attacker.Unit->GetActorLocation(), Defender.Unit->GetActorLocation()) : -1.0;
        const double Limit = Rule.RequiredValue * 100.0;
        switch (Rule.Condition)
        {
        case ECondition::OwnerLife:
            if (!IsValid(Attacker.Unit) || !Attacker.Unit->GetAttributeSet()
                || Fraction(Attacker) * 100.f > Rule.RequiredValue) return false;
            break;
        case ECondition::FarInjured:
        case ECondition::BelowHalf:
            if (Rule.Condition == ECondition::FarInjured && Range < Limit) return false;
            if (!bActors || Fraction(Defender) >= 0.5f) return false;
            break;
        case ECondition::HasPush:
            if (Hit.KnockbackCm <= 0.f) return false;
            break;
        case ECondition::FirstMiss:
            if (Owner.LastStrike != 2 || State.CastHits != 0) return false;
            break;
        case ECondition::LastVictim:
            if (Owner.LastDirectTarget != Defender.UnitId) return false;
            break;
        case ECondition::PrimedSingle:
            if (!State.bPrimed || Hit.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Area)) return false;
            break;
        case ECondition::LastAmmo:
            if (Owner.CastAmmo != Hit.AmmoCost) return false;
            break;
        case ECondition::Dash:
            if (Owner.DashTravel < Limit) return false;
            break;
        case ECondition::Hidden:
            if (!Owner.HiddenEnemies.Contains(Defender.UnitId)) return false;
            break;
        case ECondition::SameWalk:
            if (State.ApproachedTarget != Defender.UnitId || State.Approaches < 2) return false;
            break;
        case ECondition::GuardDistance:
            if (Owner.WalkTotal >= State.GuardWalkEnd) return false;
            break;
        case ECondition::Ground:
            if (Hit.Kind != ECombatRoundSkillKind::GroundAttack) return false;
            break;
        case ECondition::LowGround:
            if (!bActors || Hit.Kind != ECombatRoundSkillKind::GroundAttack
                || Fraction(Defender) * 100.f > Rule.RequiredValue) return false;
            break;
        case ECondition::ThreeShots:
            if (State.Tracked.Num() != 3) return false;
            break;
        case ECondition::MinePulled:
            if (!Owner.bMyPull) return false;
            break;
        case ECondition::Pulled:
            if (!Owner.bOtherPulled) return false;
            break;
        case ECondition::Approacher:
            if (!Owner.bOtherWalking) return false;
            break;
        case ECondition::Timed:
            if (Now >= State.ReadyTime) return false;
            break;
        case ECondition::SideStep:
            if (Owner.SideTravel < Limit) return false;
            break;
        case ECondition::TeamFirstMelee:
            if (!Owner.bFirstMelee) return false;
            break;
        case ECondition::ReceivedTwin:
            if (!Owner.bDoubleContact) return false;
            break;
        case ECondition::CoHit:
            if (Owner.Partner == INDEX_NONE || Now - Owner.PartnerTime > 2.0) return false;
            break;
        case ECondition::RecentCoHit:
            if (Owner.Partner == INDEX_NONE || Now - Owner.PartnerTime > Rule.RequiredValue) return false;
            break;
        case ECondition::SecondStreak:
            if (State.HitStreak != 2) return false;
            break;
        case ECondition::Away:
            if (Owner.EscapeTravel.FindRef(Defender.UnitId) < Limit) return false;
            break;
        case ECondition::FanEdge:
            if (Owner.FacingAngle < Hit.Variant.AngleDegrees * 0.25f) return false;
            break;
        case ECondition::FanCenter:
            if (Owner.FacingAngle >= Hit.Variant.AngleDegrees * 0.25f) return false;
            break;
        case ECondition::NearestMidline:
            if (!Owner.bClosestOnAxis) return false;
            break;
        case ECondition::FarGround:
            if (!Owner.bFarthestInArea) return false;
            break;
        case ECondition::FarPoint:
            if (Hit.Kind != ECombatRoundSkillKind::GroundAttack || Range < Limit) return false;
            break;
        case ECondition::FirstGround:
            if (Hit.Kind != ECombatRoundSkillKind::GroundAttack || Owner.GroundCasts != 1) return false;
            break;
        case ECondition::CasterCircle:
            if (!Hit.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Origin.Caster")))) return false;
            break;
        case ECondition::Beside:
            if (!Owner.bAllyBeside) return false;
            break;
        case ECondition::SwitchBurn:
            if (State.MarkedId == INDEX_NONE || State.MarkedId == Defender.UnitId) return false;
            break;
        case ECondition::DoubleInflict:
            if (State.Tracked.Num() != 2 || State.bInCast) return false;
            break;
        case ECondition::Melee:
            if (!Hit.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) return false;
            break;
        case ECondition::TaggedEnemy:
            if (!State.Tracked.Contains(Defender.UnitId)) return false;
            break;
        case ECondition::SingleAttack:
            if (Hit.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Area)) return false;
            break;
        case ECondition::Counter:
            if (State.MarkedId != Defender.UnitId || Now > State.ReadyTime) return false;
            break;
        case ECondition::Stored:
            if (State.StoredPower <= 0.f) return false;
            break;
        case ECondition::UnhurtStreak:
            if (Owner.UnhurtCasts <= Rule.RequiredValue || Owner.Contacts.Num() > 1) return false;
            break;
        case ECondition::FirstTeam:
            if (Owner.bPartyHurt) return false;
            break;
        case ECondition::ThreeAttackers:
            if (State.Tracked.Num() < 3) return false;
            break;
        case ECondition::TripleHit:
            if (Owner.CastReach < 3) return false;
            break;
        case ECondition::FirstMulti:
            if (Owner.CastReach < 2 || Cast != 1) return false;
            break;
        case ECondition::SwitchWalk:
            if (!Owner.bChangedAttackTarget || Owner.Walked < Limit) return false;
            break;
        case ECondition::Pursued:
            if (!bActors || Owner.Walked <= 0.f
                || Fraction(Defender) * 100.f > Rule.RequiredValue) return false;
            break;
        case ECondition::PrimeWalk:
            if (!State.bPrimed || Owner.Walked <= 0.f) return false;
            break;
        case ECondition::LastPierce:
            if (Owner.CastAmmo > Rule.RequiredValue || State.CastHits == 0) return false;
            break;
        case ECondition::ShieldEdge:
        case ECondition::ShieldGround:
            if (!bActors || !Attacker.Unit->GetAttributeSet()
                || Attacker.Unit->GetAttributeSet()->GetShield() <= 0.f) return false;
            if (Rule.Condition == ECondition::ShieldEdge && Range < Hit.HitRange * 0.5f) return false;
            if (Rule.Condition == ECondition::ShieldGround && Hit.Kind != ECombatRoundSkillKind::GroundAttack) return false;
            break;
        case ECondition::CastingGround:
            if (!Owner.bCastGround || Attacker.ActionPhase != ECombatRoundActionPhase::Casting) return false;
            break;
        case ECondition::MovingGround:
            if (Hit.Kind != ECombatRoundSkillKind::GroundAttack || State.Travel <= 0.f) return false;
            break;
        case ECondition::Center:
        case ECondition::PrimeCenter:
            if (Rule.Condition == ECondition::PrimeCenter && !State.bPrimed) return false;
            if ((Hit.Kind != ECombatRoundSkillKind::GroundAttack && Rule.Condition == ECondition::PrimeCenter)
                || Owner.AimDistance > Limit) return false;
            break;
        case ECondition::FullLife:
        case ECondition::Injured:
            if (!IsValid(Defender.Unit) || !Defender.Unit->GetAttributeSet()
                || (Fraction(Defender) >= 1.f) != (Rule.Condition == ECondition::FullLife)) return false;
            break;
        case ECondition::HigherLife:
            if (Defender.HP <= Attacker.HP) return false;
            break;
        case ECondition::LowerStrength:
            if (!bActors || !Attacker.Unit->GetAttributeSet() || !Defender.Unit->GetAttributeSet()
                || Defender.Unit->GetAttributeSet()->GetStrength() >= Attacker.Unit->GetAttributeSet()->GetStrength()) return false;
            break;
        case ECondition::OwnerShieldValue:
            if (!IsValid(Attacker.Unit) || !Attacker.Unit->GetAttributeSet()
                || Attacker.Unit->GetAttributeSet()->GetShield() < Rule.RequiredValue) return false;
            break;
        case ECondition::Shielded:
            if (!IsValid(Defender.Unit) || !Defender.Unit->GetAttributeSet()
                || Defender.Unit->GetAttributeSet()->GetShield() <= 0.f) return false;
            break;
        case ECondition::HasShield:
            if (!Owner.Extra.bShield) return false;
            break;
        case ECondition::EmptyHand:
        case ECondition::WeaponOnly:
        case ECondition::PrimedSword:
        {
            if (Rule.Condition == ECondition::PrimedSword && !State.bPrimed) return false;
            if (!IsValid(Attacker.Unit) || !Attacker.Unit->CharacterEquipment) return false;
            const auto& Items = Attacker.Unit->CharacterEquipment->GetEquipment();
            if (Rule.Condition == ECondition::EmptyHand)
            {
                if (Items.ContainsByPredicate([](const auto& Item) { return Item.SlotTag == URunEquipmentCatalog::GetWeaponSlot(1); })) return false;
            }
            else if (!Items.ContainsByPredicate([&Hit](const auto& Item)
            {
                return Item.SlotTag == Hit.DamageWeaponSlot && Item.ItemTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Sword")));
            })) return false;
            break;
        }
        case ECondition::NoStatus:
            return !CombatStatusRules::Has(Defender.Statuses, Rule.RequiredStatus);
        case ECondition::OwnerStatus:
            return CombatStatusRules::GetValue(Attacker.Statuses, Rule.RequiredStatus) >= Rule.RequiredValue;
        case ECondition::Travel:
            if (FMath::Max(State.Travel, Owner.Walked) < Limit) return false;
            break;
        case ECondition::TravelTotal:
            if (Owner.WalkTotal - State.WalkThreshold < Limit) return false;
            break;
        case ECondition::NonPoisoned:
            if (CombatStatusRules::Has(Defender.Statuses, ProjectACombatTags::Status_Poisoned)) return false;
            break;
        case ECondition::MeleeCooldown:
            if (!bActors || Range > 200.0 || Now < State.ReadyTime) return false;
            break;
        case ECondition::Marked:
            if (State.MarkedId != Defender.UnitId) return false;
            break;
        case ECondition::Piercing:
            if (Hit.Variant.PierceCount < 1) return false;
            break;
        case ECondition::SecondContact:
            if (Owner.Contacts.Num() != 2 || Owner.Contacts.FindRef(Defender.UnitId) != 1) return false;
            break;
        case ECondition::SinglePoint:
            if (Hit.Kind != ECombatRoundSkillKind::GroundAttack || Owner.CastReach != 1) return false;
            break;
        case ECondition::RangeEnd:
            if (!bActors || Range < Hit.HitRange - Rule.RequiredValue) return false;
            break;
        case ECondition::RemainingAmmo:
            if (Attacker.Ammo > Rule.RequiredValue) return false;
            break;
        case ECondition::ChangedEnemy:
        {
            const int32 Prior = Rule.IsDefensive() ? State.PriorAttacker : State.PriorEnemy;
            if (Prior == INDEX_NONE || Prior == Defender.UnitId) return false;
            break;
        }
        case ECondition::Primed:
            if (!State.bPrimed) return false;
            break;
        case ECondition::LostHealth:
            if (Lost < Rule.RequiredValue) return false;
            break;
        case ECondition::WeakHit:
            if (Owner.DirectHitsTaken != 0 || Hit.Power > Rule.RequiredValue) return false;
            break;
        case ECondition::FirstReceived:
            if (Owner.DirectHitsTaken != 0) return false;
            break;
        case ECondition::StillHits:
            if (State.StationaryHits == 0 || State.StationaryHits % Rule.RequiredValue != 0) return false;
            break;
        case ECondition::HighestHealth:
            if (!Owner.bHighestHealthTarget) return false;
            break;
        case ECondition::ConvertedSlash:
            if (!Hit.Variant.Modifiers.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Slash.WindEdge")))) return false;
            break;
        case ECondition::DamageTaken:
            if (Lost + LostShield < Rule.RequiredValue) return false;
            break;
        case ECondition::FirstContact:
            if (Owner.Contacts.Num() != 1 || Owner.Contacts.FindRef(Defender.UnitId) != 1) return false;
            break;
        case ECondition::Unclaimed:
            if (Owner.bAllyTarget) return false;
            break;
        case ECondition::AfterWalk:
            if (State.Travel <= 0.f) return false;
            break;
        case ECondition::IsolatedWarm:
            if (!Owner.bIsolatedTarget || CombatStatusRules::Has(Defender.Statuses, ProjectACombatTags::Status_Chilled)) return false;
            break;
        case ECondition::Surrounded:
            if (Owner.NearbyFoes < 2) return false;
            break;
        case ECondition::Isolated:
            if (!Owner.bIsolatedTarget) return false;
            break;
        case ECondition::Edge:
            if (!bActors || Range < Hit.HitRange * 0.5f) return false;
            break;
        case ECondition::FirstFlight:
            if (!Owner.bFirstWalk || Attacker.ActionPhase != ECombatRoundActionPhase::Approaching) return false;
            break;
        case ECondition::InFlight:
            if (!Owner.bMoving && Attacker.ActionPhase != ECombatRoundActionPhase::Approaching) return false;
            break;
        case ECondition::AfterFirst:
            if (State.CastHits < 1) return false;
            break;
        case ECondition::DualContact:
            if (State.CastHits != 1 || !State.CastTargets.Contains(Defender.UnitId)) return false;
            break;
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

    void ApplyBonus(const RunItemHitRules::FRule& Rule, FState& Owner, FHitRuleState& State, FCombatRoundUnitView& Wearer, FCombatRoundUnitView& Enemy)
    {
        if (Rule.Timing == ETiming::Once) State.Spent.Add(&Rule);
        if (Rule.Condition == ECondition::Primed || Rule.Condition == ECondition::PrimedSword) State.bPrimed = false;
        if (Rule.Condition == ECondition::Marked) State.MarkedId = INDEX_NONE;
        if (Rule.Condition == ECondition::TravelTotal) State.WalkThreshold = Owner.WalkTotal;
        if (Rule.Condition == ECondition::PrimeWalk || Rule.Condition == ECondition::PrimeCenter) State.bPrimed = false;
        if (Rule.Condition == ECondition::Counter || Rule.Condition == ECondition::SwitchBurn) State.MarkedId = INDEX_NONE;
        if (Rule.Condition == ECondition::DoubleInflict) State.bInCast = true;
        if (Rule.Condition == ECondition::ThreeShots) State.Tracked.Reset();
        if (Rule.Condition == ECondition::PrimedSingle) State.bPrimed = false;
        if (Rule.Condition == ECondition::SameWalk) State.Approaches = 0;
        if (Rule.Condition == ECondition::SideStep) Owner.SideTravel = 0.f;
        if (Rule.Condition == ECondition::UnhurtStreak) Owner.UnhurtCasts = 0;
        if (Rule.Consume > 0) ConsumeStatus(Rule.Condition == ECondition::OwnerStatus ? Wearer : Enemy, Rule.RequiredStatus, Rule.Consume);
        const float Amount = static_cast<float>(Rule.Amount);
        switch (Rule.Bonus)
        {
        case EBonus::Heal: Grant(Wearer, Amount, true); break;
        case EBonus::Shield: Grant(Wearer, Amount); break;
        case EBonus::Reduce: Owner.NextReduction += Amount; break;
        case EBonus::NextDamage: Owner.NextDamage += Amount; break;
        case EBonus::Prime: State.bPrimed = true; break;
        case EBonus::PrimeCast: State.bPrimeNext = true; break;
        case EBonus::KeepGuard: Owner.NextReduction = FMath::Max(Owner.NextReduction, Amount); break;
        case EBonus::DoubleGuard:
            State.GuardHits = 2;
            State.StoredPower = Amount;
            break;
        case EBonus::MeleeStore:
            if (Rule.Event == EEvent::Strike) Owner.MeleePower += Amount;
            break;
        case EBonus::SpellDamage: Owner.StoredMagic += Amount; break;
        case EBonus::HeavyCharge: Owner.HeavyCharge = FMath::Max(Owner.HeavyCharge, Amount * 0.01f); break;
        case EBonus::SpeedToMelee: Owner.MeleeSpeed = Amount * 0.01f; break;
        case EBonus::Mana:
            if (IsValid(Wearer.Unit)) Wearer.Unit->SetCurrentMP(FMath::Min(Wearer.Unit->GetMaxMP(), Wearer.Unit->GetCurrentMP() + Rule.Amount));
            break;
        case EBonus::HeavyStore: State.StoredPower = FMath::Min(3.f * Amount, State.StoredPower + Amount); break;
        case EBonus::ArmDistance: State.GuardWalkEnd = Owner.WalkTotal + Amount * 100.f; break;
        case EBonus::BurnRestore:
        {
            const int32 Fire = CombatStatusRules::GetValue(Wearer.Statuses, ProjectACombatTags::Status_Burning);
            Remove(Wearer, ProjectACombatTags::Status_Burning);
            Grant(Wearer, Amount * Fire, true);
            break;
        }
        case EBonus::StoreReach: State.StoredPower = FMath::Min(3, State.HitStreak) * Amount; break;
        case EBonus::CapCharge:
            if (State.CastTargets.Num() < 3) Owner.ChargeCredit += Amount * 0.01f;
            break;
        case EBonus::BasicCharge: Owner.BasicCharge = Amount * 0.01f; break;
        case EBonus::Counter: State.MarkedId = Enemy.UnitId; break;
        case EBonus::Mark:
        case EBonus::PushMark:
            State.MarkedId = Enemy.UnitId;
            State.LastMarkedCast = Owner.AttackCount;
            break;
        case EBonus::Speed: Owner.SpeedBonus += Amount * 0.01f; break;
        case EBonus::NextSpeed: State.ApproachBonus = Amount * 0.01f; break;
        case EBonus::SwitchSpeed:
            State.ApproachBonus = Amount * 0.01f;
            State.MarkedId = Enemy.UnitId;
            break;
        case EBonus::SelfChill: Owner.PendingChill += Rule.Amount; break;
        case EBonus::Charge: Owner.ChargeCredit += Amount * 0.01f; break;
        case EBonus::Cleanse: Remove(Wearer, Rule.RequiredStatus); break;
        case EBonus::SelfBurn: Owner.PendingBurn += Rule.Amount; break;
        case EBonus::BlockReflect: Owner.PendingReflect += Amount; break;
        case EBonus::GuardUntilAttack: Owner.GuardBeforeAttack = Amount; break;
        case EBonus::DetoxHeal:
            Remove(Wearer, Rule.RequiredStatus);
            Grant(Wearer, Amount, true);
            break;
        case EBonus::RecoverMissing:
        case EBonus::NextMissing:
            if (IsValid(Wearer.Unit) && Wearer.Unit->GetAttributeSet())
            {
                const float Value = FMath::Max(0.f, Life(Wearer) - Wearer.HP) * Amount * 0.01f;
                if (Rule.Bonus == EBonus::NextMissing) Owner.NextDamage += Value;
                else Grant(Wearer, Value, true);
            }
            break;
        case EBonus::Strip:
        case EBonus::DrainShield:
            if (IsValid(Enemy.Unit) && Enemy.Unit->GetAttributeSet())
            {
                auto* Stats = Enemy.Unit->GetAttributeSet();
                const float Removed = FMath::Min(Amount, Stats->GetShield());
                Stats->SetShield(Stats->GetShield() - Removed);
                if (Rule.Bonus == EBonus::DrainShield) Grant(Wearer, Removed);
            }
            break;
        case EBonus::Ammo:
            if (IsValid(Wearer.Unit) && Wearer.Unit->CharacterEquipment)
            {
                int32 Capacity = 0;
                for (const FRunEquipmentVisual& Item : Wearer.Unit->CharacterEquipment->GetEquipment()) Capacity = FMath::Max(Capacity, Item.AmmoCapacity);
                Wearer.Ammo = FMath::Max(Wearer.Ammo, FMath::Min(Capacity, Wearer.Ammo + Rule.Amount));
            }
            break;
        default: break;
        }
    }

    void ApplyHitRules(FState& Owner, FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, FCombatRoundSkill& Hit, TArray<FCombatStatusApplication>& Riders, float& Damage, double Now)
    {
        if (Hit.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) Owner.MeleeSpeed = 0.f;
        if (Owner.MeleePower > 0.f && Hit.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee))
        {
            Damage += Owner.MeleePower;
            Owner.MeleePower = 0.f;
        }
        for (FHitRuleState& State : Owner.HitRules)
        {
            const TConstArrayView<RunItemHitRules::FRule> Rules = RunItemHitRules::Find(State.Tag);
            // Count this cast as soon as one of the item's rows accepts the hit, whether or not the row then triggers.
            // 아이템의 행 하나라도 이 적중을 받아들이면 실제 발동 여부와 관계없이 이번 시전을 셉니다.
            if (!Rules.ContainsByPredicate([&State, &Hit](const RunItemHitRules::FRule& Rule) { return Rule.Event == EEvent::Strike && MatchesHit(Rule, State, Hit); })) continue;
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
            ++State.HitCount;
            for (const RunItemHitRules::FRule& Rule : Rules)
            {
                if (Rule.Event != EEvent::Strike || !MatchesHit(Rule, State, Hit)
                    || (Rule.Timing == ETiming::PerHit ? State.HitCount : Cast) % Rule.Period != Rule.Phase
                    || !IsTimely(Rule, Owner, State, Defender.UnitId)
                    || !MeetsCondition(Rule, Owner, State, Attacker, Defender, Hit, Cast, Now)) continue;
                ApplyBonus(Rule, Owner, State, Attacker, Defender);
                if (Rule.Bonus == EBonus::SpendStore)
                {
                    Damage += State.StoredPower;
                    State.StoredPower = 0.f;
                }
                if (Rule.Condition == ECondition::MeleeCooldown) State.ReadyTime = Now + Rule.RequiredValue;
                if (Rule.Bonus == EBonus::Push || Rule.Bonus == EBonus::PushMark) Hit.KnockbackCm = Rule.Amount;
                if (Rule.Bonus == EBonus::Pull) Hit.KnockbackCm = -Rule.Amount;
                if (Rule.Bonus == EBonus::DistancePush)
                {
                    Hit.KnockbackCm = Rule.Amount;
                    Owner.PendingPushDamage = 1.f;
                }
                if (Rule.Bonus == EBonus::ShieldHit && IsValid(Defender.Unit)
                    && Defender.Unit->GetAttributeSet()) Damage += FMath::Min(Damage * Rule.Amount * 0.01f, Defender.Unit->GetAttributeSet()->GetShield() * 0.5f);
                if (Rule.Bonus == EBonus::SpendBurn)
                {
                    Add(Riders, ProjectACombatTags::Status_Burning, FMath::RoundToInt(State.StoredPower));
                    State.StoredPower = 0.f;
                }
                if (Rule.Bonus == EBonus::ConvertShield && IsValid(Attacker.Unit)
                    && Attacker.Unit->GetAttributeSet())
                {
                    auto* Stats = Attacker.Unit->GetAttributeSet();
                    const float Spent = FMath::Min(float(Rule.Amount), Stats->GetShield());
                    Stats->SetShield(Stats->GetShield() - Spent);
                    Damage += Spent * 2.f;
                }
                if (Rule.Bonus == EBonus::Transfer)
                {
                    const int32 Amount = FMath::Min(Rule.Value, CombatStatusRules::GetValue(Attacker.Statuses, Rule.RequiredStatus));
                    ConsumeStatus(Attacker, Rule.RequiredStatus, Amount);
                    Add(Riders, Rule.Status, Amount);
                }
                else if (Rule.Status.IsValid()) Add(Riders, Rule.Status, Rule.Value);
                Damage = (Damage + Rule.Damage) * Rule.Scale;
                Owner.ArmorIgnore += Rule.ArmorIgnore;
                if (Rule.Timing == ETiming::OncePerCast) Owner.CastRules.Add(&Rule);
                if (Rule.Condition == ECondition::Still) State.StillUsedAt = Now;
            }
            if (State.CastHits++ == 0) ++State.Casts;
            State.CastTargets.Add(Defender.UnitId);
            State.Seen.Add(Defender.UnitId);
            State.PriorEnemy = Defender.UnitId;
        }
    }

    void GuardHitRules(FState& Owner, FCombatRoundUnitView& Wearer, FCombatRoundUnitView& Enemy, const FCombatRoundSkill& Hit, float& Damage, double Now)
    {
        for (FHitRuleState& State : Owner.HitRules)
        {
            const bool bMoving = Owner.bMoving || Wearer.ActionPhase == ECombatRoundActionPhase::Approaching;
            if (State.StationaryStart != Owner.StillSince || bMoving)
            {
                State.StationaryHits = 0;
                State.StationaryStart = Owner.StillSince;
            }
            if (!bMoving) ++State.StationaryHits;
            if (State.GuardHits > 0)
            {
                Damage = FMath::Max(0.f, Damage - State.StoredPower);
                --State.GuardHits;
            }
            for (const auto& Rule : RunItemHitRules::Find(State.Tag))
            {
                if (Rule.Event != EEvent::Guard || !MatchesHit(Rule, State, Hit)
                    || !IsTimely(Rule, Owner, State, Enemy.UnitId)
                    || !MeetsCondition(Rule, Owner, State, Wearer, Enemy, Hit, State.IncomingCount + 1, Now)) continue;
                ApplyBonus(Rule, Owner, State, Wearer, Enemy);
                if (Rule.Bonus == EBonus::WalkGuard) Damage = FMath::Max(0.f, Damage - FMath::FloorToFloat(Owner.FirstTravel * 0.01f) * Rule.Amount);
                if (Rule.Bonus == EBonus::Cap) Damage -= FMath::Min(Damage * (1.f - Rule.Scale), float(Rule.Amount));
                else Damage = Rule.Bonus == EBonus::BlockReflect ? 0.f : FMath::Max(0.f, Damage * Rule.Scale - Rule.Damage);
                State.Seen.Add(Enemy.UnitId);
            }
        }
    }

    // Read the actual post-GAS loss before a reactive shield or heal can change it.
    // 반응 보호막이나 회복으로 값이 바뀌기 전 GAS가 처리한 실제 피해를 읽습니다.
    void ResolveHitRules(FState& Owner, FCombatRoundUnitView& Wearer, FCombatRoundUnitView& Enemy, const FCombatRoundSkill& Hit, bool bIncoming, float Health, float Shield,
        double Now, TFunctionRef<void(const RunItemHitRules::FRule&)> Apply)
    {
        if (Owner.HitRules.IsEmpty() || !IsValid(Wearer.Unit)
            || !Wearer.Unit->IsUnitAlive()) return;
        const auto& Target = bIncoming ? Wearer : Enemy;
        const float Lost = Health - Target.HP;
        const float LostShield = FMath::Max(0.f, Shield - Target.Unit->GetAttributeSet()->GetShield());
        const bool bBroken = Shield > 0.f && Target.Unit->GetAttributeSet()->GetShield() <= 0.f;
        const bool bKilled = !Target.Unit->IsUnitAlive();
        if (bIncoming)
        {
            Owner.LastDamageAt = Now;
            Owner.UnhurtCasts = 0;
        }
        for (FHitRuleState& State : Owner.HitRules)
        {
            bool bMatched = false;
            for (const auto& Rule : RunItemHitRules::Find(State.Tag))
            {
                if (bIncoming != Rule.IsDefensive() || Rule.Event < EEvent::Impact
                    || Rule.Event > EEvent::Broken
                    || (Rule.Event == EEvent::Kill && !bKilled)
                    || ((Rule.Event == EEvent::Broken || Rule.Event == EEvent::Break) && !bBroken)
                    || !MatchesHit(Rule, State, Hit)) continue;
                bMatched = true;
                if (Rule.Condition == ECondition::ThreeShots)
                {
                    if (State.Tracked.Contains(Enemy.UnitId)) State.Tracked.Reset();
                    State.Tracked.Add(Enemy.UnitId);
                }
                if (Rule.Condition == ECondition::ThreeAttackers) State.Tracked.Add(Enemy.UnitId);
                if (Rule.Condition == ECondition::DoubleInflict && CombatStatusRules::Has(Enemy.Statuses, Rule.RequiredStatus))
                {
                    if (State.StationaryStart != Owner.AttackCount)
                    {
                        State.StationaryStart = Owner.AttackCount;
                        State.Tracked.Reset();
                    }
                    State.Tracked.Add(Enemy.UnitId);
                }
                const int32 Count = State.IncomingCount + 1;
                if (!IsTimely(Rule, Owner, State, Enemy.UnitId)
                    || !MeetsCondition(Rule, Owner, State, Wearer, Enemy, Hit, Count, Now, Lost, LostShield)) continue;
                const int32 Successes = ++State.TriggerCounts.FindOrAdd(&Rule);
                if (Successes % Rule.Period != Rule.Phase) continue;
                if (Rule.Bonus == EBonus::Thorns && (Successes <= 1 || Successes > 4)) continue;
                ApplyBonus(Rule, Owner, State, Wearer, Enemy);
                if (Rule.Bonus == EBonus::Leech) Leech(Owner, Wearer, FMath::Min(float(Rule.Amount), FMath::Max(0.f, Lost)), Now);
                if (Rule.Bonus == EBonus::StoreLoss) State.StoredPower = FMath::Max(0.f, Lost) * Rule.Amount * 0.01f;
                if (Rule.Timing == ETiming::OncePerCast) Owner.CastRules.Add(&Rule);
                if (Rule.Bonus == EBonus::BreakShare) Grant(Wearer, Shield * Rule.Amount * 0.01f);
                if (Rule.Bonus == EBonus::MeleeCap) Owner.MeleePower = FMath::Min(float(Rule.Amount), Owner.MeleePower + FMath::Max(0.f, Lost));
                if (Rule.Bonus == EBonus::StoreBreak) State.StoredPower = LostShield * Rule.Amount * 0.01f;
                if (Rule.Bonus == EBonus::Counter) State.ReadyTime = Now + Rule.Amount;
                if (Rule.Bonus == EBonus::Delayed || Rule.Bonus == EBonus::Regen)
                {
                    const bool bRegen = Rule.Bonus == EBonus::Regen;
                    State.Heals = bRegen ? 3 : 1;
                    State.NextHeal = Now + (bRegen ? 1.0 : 3.0);
                    State.HealAmount = bRegen ? float(Rule.Amount) : FMath::Max(0.f, Lost) * Rule.Amount * 0.01f;
                }
                Apply(Rule);
                if (Rule.Timing == ETiming::OncePerEnemy) State.Seen.Add(Enemy.UnitId);
            }
            if (bMatched)
            {
                ++State.IncomingCount;
                if (bIncoming) State.PriorAttacker = Enemy.UnitId;
            }
        }
        if (bIncoming) ++Owner.DirectHitsTaken;
    }
}
