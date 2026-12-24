#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Heal.h"
#include "GAS/Effect/GE_Shield.h"
#include "Unit/UnitBase.h"
#include "Unit/CharacterEquipmentComponent.h"

namespace CombatItemPassives
{
    using namespace ProjectACombatTags;

    void FState::Equip(const FGameplayTagContainer& ItemTags)
    {
        Tags.AppendTags(ItemTags);
        for (const FGameplayTag& Tag : ItemTags)
        {
            const FRule* Rule = RunItemPassives::Find(Tag);
            if (!Rule) continue;
            BaseSpeed = FMath::Max(BaseSpeed, Rule->Speed);
            Boost = FMath::Max(Boost, Rule->Boost);
            if (Rule->RangeCm > 0.f) Motion = Tag;
        }
    }

    void FState::EquipHands(const FGameplayTagContainer& ItemTags, FGameplayTag Slot)
    {
        for (const FGameplayTag& Tag : ItemTags)
        {
            if (RunItemPassives::Find(Tag)) Hands.FindOrAdd(Tag).AddTag(Slot);
        }
    }

    bool FState::Wields(FName Effect, const FCombatRoundSkill& Hit) const
    {
        const FGameplayTagContainer* Slots = Hands.Find(RunItemPassives::Effect(Effect));
        return Slots && Hit.DamageWeaponSlot.IsValid()
            && Slots->HasTagExact(Hit.DamageWeaponSlot);
    }

    bool FState::UseInCast(FName Effect)
    {
        const FGameplayTag Tag = RunItemPassives::Effect(Effect);
        if (!Tags.HasTagExact(Tag) || CastEffects.HasTagExact(Tag)) return false;
        CastEffects.AddTag(Tag);
        return true;
    }

    bool FState::TryApplyControl(FGameplayTag Status, bool bEquipment, double Now, float StunSeconds)
    {
        if (Status != Status_Stunned) return true;
        if (bEquipment && Now < ControlReady) return false;
        if (Use("ControlGuard", Now)) return false;
        ControlHitUntil = Now + 4.0;
        ControlReady = Now + StunSeconds + ControlRecoverySeconds;
        return true;
    }

    bool FState::ConfirmEvade(int32 CasterId, bool bProjectile, double Now)
    {
        if (CasterId == INDEX_NONE || Now < CounterReady) return false;
        EvadedCasterId = CasterId;
        bEvadedProjectile = bProjectile;
        EvadedUntil = Now + 5.0;
        CounterReady = Now + 6.0;
        return true;
    }

    bool FState::Has(FName Effect) const
    {
        return Tags.HasTagExact(RunItemPassives::Effect(Effect));
    }

    const FRule* FState::FindEquippedRule(FName Effect) const
    {
        const FGameplayTag Tag = RunItemPassives::Effect(Effect);
        return Tags.HasTagExact(Tag) ? RunItemPassives::Find(Tag) : nullptr;
    }

    float FState::Amount(FName Effect) const
    {
        const FRule* Rule = FindEquippedRule(Effect);
        return Rule ? Rule->Amount : 0.f;
    }

    const FRule* FState::FindReadyRule(FGameplayTag Tag, double Now) const
    {
        if (!Tags.HasTagExact(Tag)) return nullptr;
        const FRule* Rule = RunItemPassives::Find(Tag);
        if (!Rule || EvadePoints < Rule->Cost) return nullptr;
        const FActivation* Prior = Cooldowns.Find(Tag);
        return !Prior || Prior->CanActivate(*Rule, Now) ? Rule : nullptr;
    }

    bool FState::Ready(FGameplayTag Tag, double Now) const
    {
        return FindReadyRule(Tag, Now) != nullptr;
    }

    bool FState::Use(FGameplayTag Tag, double Now)
    {
        const FRule* Rule = FindReadyRule(Tag, Now);
        if (!Rule) return false;
        Cooldowns.FindOrAdd(Tag).Record(*Rule, Now);
        EvadePoints -= Rule->Cost;
        return true;
    }

    bool FState::Use(FName Effect, double Now)
    {
        return Use(RunItemPassives::Effect(Effect), Now);
    }

    float FState::SpeedScale(double Now) const
    {
        const bool bSprinting = bFirstWalk
            && Has("Sprint")
            && WalkStart >= 0
            && Now < WalkStart + 2.0;
        const bool bNewEnemy = Has("Comet") && !Approached.Contains(LastTarget);
        const float Shoe = bSprinting
            || bNewEnemy
            || BoostUntil > Now ? Boost : BaseSpeed;
        const float Other = Has("RevengeSpeed") && RevengeSpeedUntil > Now ? 0.3f : 0.f;
        return 1.f + FMath::Clamp(Shoe + Other, 0.f, 0.5f);
    }

    bool IsAttack(const FCombatRoundSkill& Skill)
    {
        return Skill.Kind != ECombatRoundSkillKind::Wait
            && !Skill.EffectTags.HasTag(Skill_Effect_Heal)
            && !Skill.EffectTags.HasTag(Skill_Effect_Shield);
    }

    bool IsShot(const FCombatRoundSkill& Skill)
    {
        return Skill.EffectTags.HasTag(Skill_Shape_Projectile) || Skill.Kind == ECombatRoundSkillKind::Projectile;
    }

    float Life(const FCombatRoundUnitView& Entry)
    {
        return Entry.Unit->GetAttributeSet()->GetMaxHP();
    }

    float Fraction(const FCombatRoundUnitView& Entry)
    {
        return Entry.HP / FMath::Max(1.f, Life(Entry));
    }

    void Grant(FCombatRoundUnitView& Target, float Value, bool bHeal, AUnitBase* Source, bool bLeech)
    {
        if (Value <= 0.f
            || !IsValid(Target.Unit)
            || !Target.Unit->IsUnitAlive()) return;
        FGameplayTagContainer Tags;
        if (bHeal) Tags.AddTag(bLeech ? Skill_Effect_Heal_Leech : Skill_Effect_Heal);
        else Tags.AddTag(Skill_Effect_Shield);
        UClass* Type = bHeal ? UGE_Heal::StaticClass() : UGE_Shield::StaticClass();
        UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source ? Source : Target.Unit.Get(), Target.Unit, Type, Value, Tags, FText::FromString(TEXT("장비 효과")));
        Target.HP = Target.Unit->GetAttributeSet()->GetHP();
    }

    void Remove(FCombatRoundUnitView& Target, FGameplayTag Status)
    {
        CombatStatusRules::Remove(Target.Statuses, Status);
        CombatStatusRules::SyncOwnedTags(Target.Unit, Target.Statuses);
    }

    void Start(FState& State, FCombatRoundUnitView& Unit)
    {
        if (!IsValid(Unit.Unit) || !Unit.Unit->GetAttributeSet()) return;
        State.LastPosition = Unit.Unit->GetActorLocation();
        if (!Unit.Unit->CharacterEquipment) return;
        for (const FRunEquipmentVisual& Item : Unit.Unit->CharacterEquipment->GetEquipment())
        {
            State.Equip(Item.ItemTags);
            State.EquipHitRules(Item.ItemTags, Item.SlotTag);
            State.EquipHands(Item.ItemTags, Item.SlotTag);
            for (const FGameplayTag& Tag : Item.AiRules) State.Tags.AddTag(Tag);
        }
        State.ChargeCredit = State.Amount("FirstCharge");
        const float Ward = State.Amount("StartWard") + State.Amount("StartBulwark") + State.Amount("Regenerate") + State.Amount("BreakPower") + State.Amount("SpendShield") + State.Amount("Regalia");
        const float LifeWardLimit = State.Amount("LifeShield");
        const float LifeWard = LifeWardLimit > 0.f ? FMath::Min(LifeWardLimit, FMath::FloorToFloat(Life(Unit) * 0.15f)) : 0.f;
        Grant(Unit, Ward + LifeWard);
    }

    void Tick(FState& State, FCombatRoundUnitView& Unit, double Now)
    {
        if (State.Tags.IsEmpty()) return;
        const float Ratio = Fraction(Unit);
        const FVector Position = Unit.Unit->GetActorLocation();
        if (FVector::DistSquared2D(State.LastPosition, Position) > 1.0)
        {
            State.LastPosition = Position;
            State.StillSince = Now;
        }
        if (State.Has("Crisis")) State.BoostUntil = Ratio <= 0.3f ? Now + 0.1 : 0.0;
        if (State.WardAt >= 0.0 && Now >= State.WardAt)
        {
            Grant(Unit, 15.f);
            State.WardAt = -1.0;
        }
        if (Now - State.StillSince >= 2.0
            && State.WalkTotal >= State.NextStationaryWard
            && State.Use("Root", Now))
        {
            Grant(Unit, 25.f);
            State.NextStationaryWard = State.WalkTotal + 200.f;
        }
        if (Now >= 3.0 && State.Use("Twice", Now)) Grant(Unit, 8.f);
        if (Ratio <= 0.5f)
        {
            if (State.HurtSince < 0) State.HurtSince = Now;
            if (Now - State.HurtSince >= 3.0 && State.Use("Survive", Now)) Grant(Unit, 12.f, true);
            if (State.Use("FirstAid", Now))
            {
                Remove(Unit, Status_Burning);
                Remove(Unit, Status_Poisoned);
                Remove(Unit, Status_Bleeding);
            }
        }
        else State.HurtSince = -1.0;
        if (Now >= 6.0)
        {
            if (State.Use("Rewind", Now))
            {
                State.NextReduction += (Life(Unit) - Unit.HP) * 0.5f;
                Grant(Unit, (Life(Unit) - Unit.HP) * 0.5f, true);
            }
            if (State.Use("Renew", Now)) Grant(Unit, (Life(Unit) - Unit.HP) * 0.25f, true);
            if (State.Use("Purify", Now))
            {
                for (const FGameplayTag& Tag : TArray<FGameplayTag>{Status_Burning, Status_Poisoned, Status_Chilled})
                {
                    if (!CombatStatusRules::Has(Unit.Statuses, Tag)) continue;
                    Remove(Unit, Tag);
                    Grant(Unit, 10.f);
                }
            }
        }
        if (State.Distance >= 300.f && State.Use("WalkShield", Now)) Grant(Unit, State.Amount("WalkShield"));
        if (State.Distance >= 400.f && State.Use("WalkHeal", Now))
        {
            State.Distance -= 400.f;
            Grant(Unit, State.Amount("WalkHeal"), true);
        }
    }

    void BeginCast(FState& State, FCombatRoundUnitView& Unit, const FCombatRoundSkill& Skill, double Now)
    {
        State.Contacts.Reset();
        State.CastReach = 0;
        for (FHitRuleState& Rule : State.HitRules)
        {
            Rule.CastTargets.Reset();
            Rule.CastHits = 0;
        }
        State.CastEffects.Reset();
        State.CastRules.Reset();
        State.CastLeech = 0.f;
        // Arrow skills spend the stored knot bonus, then count their own arrows toward the next one.
        // 화살 스킬은 보관한 매듭 강화를 먼저 쓰고, 자신이 쓰는 화살을 다음 강화에 셉니다.
        State.bArrowBonus = State.bExtraArrow = false;
        if (Skill.AmmoCost > 0)
        {
            State.bArrowBonus = State.bArrowPrimed;
            State.bArrowPrimed = false;
            State.ArrowsSpent += Skill.AmmoCost;
            if (State.ArrowsSpent >= 3 && State.Has("TripleKnot"))
            {
                State.ArrowsSpent -= 3;
                State.bArrowPrimed = true;
            }
            State.bExtraArrow = ++State.ArrowCasts % 3 == 0 && State.Has("Endless");
        }
        State.bMoved = State.bKilled = State.bAfterShot = State.bAfterSupport = State.bAfterMelee = false;
        State.LastTarget = Unit.Command.TargetUnitId;
        // Support and untargeted casts must not replace the last primary attack target.
        // 지원이나 대상 없는 시전은 직전 공격의 주 대상을 바꾸지 않습니다.
        const bool bAttack = IsAttack(Skill);
        State.bChangedAttackTarget = false;
        if (bAttack && State.LastTarget != INDEX_NONE
            && State.LastTarget != Unit.UnitId)
        {
            State.bChangedAttackTarget = State.LastAttackTarget != INDEX_NONE && State.LastAttackTarget != State.LastTarget;
            State.LastAttackTarget = State.LastTarget;
        }
        State.ChargeCredit = 0.f;
        State.CounterTarget = INDEX_NONE;
        if (bAttack && State.EvadedUntil > Now)
        {
            State.CounterTarget = State.EvadedCasterId;
            State.bCounterShot = State.bEvadedProjectile;
            State.EvadedUntil = 0;
        }
        if (State.Use("Petal", Now)) Grant(Unit, 8.f);
        if (State.bChangedAttackTarget && State.Use("ChangeTarget", Now))
        {
            Grant(Unit, 5.f);
            State.BoostUntil = Now + 3.0;
        }
        if (Skill.EffectTags.HasTag(Skill_Attack_Magic))
        {
            ++State.SpellCount;
            if (State.SpellCount % 2 == 0 && State.Use("SpellRecharge", Now)) State.ChargeCredit = 0.25f;
        }
        if (!bAttack) return;
        ++State.AttackCount;
        if (State.Use("Odd", Now))
        {
            if (State.AttackCount % 2) Grant(Unit, 6.f);
            else State.NextDamage += 8.f;
        }
    }

    void ResolveMomentum(FState& State, FCombatRoundUnitView& Unit, double Now)
    {
        const int32 Hits = State.Contacts.Num();
        if (Hits == 0 || !State.Use("Momentum", Now)) return;
        if (Hits == 1) Grant(Unit, 10.f);
        else State.NextMultiplier = FMath::Max(State.NextMultiplier, 1.5f);
    }

    void FinishCast(FState& State, FCombatRoundUnitView& Unit, const FCombatRoundSkill& Skill, double Now)
    {
        State.bAfterSupport = !IsAttack(Skill);
        State.bAfterMelee = Skill.EffectTags.HasTag(Skill_Attack_Melee);
        State.bAfterShot = IsShot(Skill);
        if (State.bAfterShot && !State.FirstShot.IsSet()) State.FirstShot = Unit.Unit->GetActorLocation();
        if (State.Walked > 0) State.bFirstWalk = false;
        if (State.bAfterMelee) State.Approached.Add(State.LastTarget);
        State.Walked = 0.f;
        if (State.bAfterSupport && State.Use("AidShield", Now)) Grant(Unit, 8.f);
        const FRule* Wheel = State.FindEquippedRule("SunWheel");
        if (Wheel && Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Charge")))) State.ThrowBonus = Wheel->Amount;
    }

    void ResolveAttackHits(FState& State, FCombatRoundUnitView& Unit, double Now)
    {
        const int32 Hits = State.Contacts.Num();
        if (Hits == 0 && State.Use("Miss", Now)) State.NextDamage += 20.f;
        if (Hits == 1 && State.Use("SoloImpact", Now)) State.NextDamage += 5.f;
        if (Hits >= 2 && State.Use("CrowdShield", Now)) Grant(Unit, 16.f);
        ResolveMomentum(State, Unit, Now);
        if (Hits > 0
            && ++State.SuccessfulCasts % 3 == 0
            && State.Use("ThirdHeal", Now)) Grant(Unit, State.Amount("ThirdHeal"), true);
    }
}
