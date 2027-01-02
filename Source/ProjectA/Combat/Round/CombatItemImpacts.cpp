#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatStatusRules.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

namespace CombatItemPassives
{
    using namespace ProjectACombatTags;

    void TrialKill(TArray<FState>& States, FCombatRoundView& View, int32 Attacker, int32 Defender)
    {
        static const auto Eye = FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Trial.SoulEaterDragon"));
        if (!States.IsValidIndex(Attacker) || !View.Units.IsValidIndex(Attacker)
            || !View.Units.IsValidIndex(Defender) || !States[Attacker].Tags.HasTagExact(Eye)) return;
        FCombatRoundUnitView& Killer = View.Units[Attacker];
        if (Killer.bEnemy == View.Units[Defender].bEnemy
            || !IsValid(Killer.Unit) || !Killer.Unit->IsUnitAlive()) return;
        States[Attacker].Souls = FMath::Min(States[Attacker].Souls + 1, 5);
        Grant(Killer, 20.f, true);
    }

    void LimitTrialDamage(const FState& Defense, float& Damage)
    {
        static const auto Scales = FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Trial.OnyxDragon"));
        if (Defense.Tags.HasTagExact(Scales)) Damage = FMath::Min(Damage, 30.f);
    }

    void Add(TArray<FCombatStatusApplication>& Statuses, FGameplayTag Status, int32 Value)
    {
        if (Value <= 0) return;
        for (FCombatStatusApplication& Application : Statuses)
        {
            if (Application.Status != Status) continue;
            Application.Value += Value;
            return;
        }
        FCombatStatusApplication& Added = Statuses.AddDefaulted_GetRef();
        Added.Status = Status;
        Added.Value = Value;
    }

    void Add(FCombatRoundSkill& Skill, FGameplayTag Status, int32 Value)
    {
        Add(Skill.StatusApplications, Status, Value);
    }

    void ConvertBaseStatuses(const FState& Owner, FCombatRoundSkill& Skill)
    {
        TArray<FCombatStatusApplication> Base = MoveTemp(Skill.StatusApplications);
        for (const FCombatStatusApplication& Original : Base)
        {
            int32 Value = Original.Value;
            FGameplayTag Status = Original.Status;
            // Each conversion's cap is the passive's catalog amount.
            // 전환별 최대치는 패시브 표의 효과량을 씁니다.
            if (Status == Status_Bleeding && Owner.Has("BleedToPoison"))
            {
                Status = Status_Poisoned;
                Value = FMath::Min(static_cast<int32>(Owner.Amount("BleedToPoison")), Value);
            }
            else if (Status == Status_Poisoned && Owner.Has("PoisonToBurn"))
            {
                Status = Status_Burning;
                Value = FMath::Min(static_cast<int32>(Owner.Amount("PoisonToBurn")), Value * 2);
            }
            else if (Status == Status_Burning && Owner.Has("BurnToChill"))
            {
                Status = Status_Chilled;
                Value = FMath::Min(static_cast<int32>(Owner.Amount("BurnToChill")), Value / 2);
            }
            if (Value < 1) continue;
            if (Owner.Has("Infuse")
                && (Status == Status_Burning
                    || Status == Status_Chilled
                    || Status == Status_Poisoned
                    || Status == Status_Shocked)) Value += Value / 2;
            Add(Skill, Status, Value);
        }
    }

    void LimitStatuses(FState& Owner, FState& Target, FCombatRoundUnitView& Defender, TArray<FCombatStatusApplication>& Statuses, double Now)
    {
        for (FCombatStatusApplication& Application : Statuses)
        {
            const FGameplayTag Status = Application.Status;
            int32& Value = Application.Value;
            if ((Status == Status_Burning
                    || Status == Status_Poisoned)
                && Target.Use("Detox", Now))
            {
                Grant(Defender, 18.f);
                Value = 0;
            }
            else if (Status == Status_Burning)
            {
                Value += Owner.Amount("BurnAmount");
                if (Target.Use("BurnWard", Now))
                {
                    Value -= 5;
                    Grant(Defender, 10.f);
                }
            }
            else if (Status == Status_Poisoned)
            {
                Value += Owner.Amount("PoisonAmount");
                if (Target.Has("PoisonGuard")) Value -= 2;
            }
            else if (Status == Status_Chilled)
            {
                Value += Owner.Amount("ChillAmount");
                if (Target.Use("ChillGuard", Now)) Value -= 3;
                if (Target.Has("Winter")) --Value;
                if (Value > 0 && Target.Use("Thaw", Now))
                {
                    Value = 0;
                    Remove(Defender, Status_Chilled);
                    Target.BoostUntil = Now + 4.0;
                }
            }
            else if (Status == Status_Bleeding) Value += Owner.Amount("BleedAmount");
            else if (Status == Status_Shocked)
            {
                if (Target.Use("ShockGuard", Now))
                {
                    // The blocked shock turns into Intelligence for the rest of this combat.
                    // 막아 낸 감전은 이번 전투가 끝날 때까지 지능으로 바뀝니다.
                    Value = 0;
                    Target.GainedIntelligence += Target.Amount("ShockGuard");
                }
                else Value += static_cast<int32>(Owner.Amount("ShockAmount"));
            }
        }
        Statuses.RemoveAll([](const FCombatStatusApplication& Item) { return Item.Value <= 0; });
    }

    float AdjustHealing(const FState& Source, const FState& Target, const FCombatRoundUnitView& Recipient, float Power, double Now)
    {
        if (Source.Has("HealBonus")) Power += 4.f;
        if (Source.Has("Hymn")) Power += HymnHealBonus;
        if (Now < Target.WoundUntil) Power *= 0.6f;
        if (Target.Has("Berserk") && Fraction(Recipient) <= 0.5f) Power *= 0.75f;
        return Power;
    }

    float MitigatePhysicalHit(TConstArrayView<FRunEquipmentVisual> Equipment, const FState* Defense, const FCombatRoundUnitView& Defender, FCombatRoundSkill& Hit, double Now, float Ignored, float Innate)
    {
        float Armor = Innate;
        for (const FRunEquipmentVisual& Item : Equipment) Armor += Item.Armor;
        float Reflected = 0.f;
        if (Defense)
        {
            if (Now - Defense->StillSince >= 2.0)
            {
                if (Defense->Has("Fortify")) Armor += FortifyArmor;
                if (Defense->Has("Paving")) Armor += PavingArmor;
            }
            if (const FRule* Harden = Defense->FindEquippedRule("Harden"); Harden && Harden->Interval > 0.f)
            {
                const float Stacks = FMath::FloorToFloat(Now / Harden->Interval);
                Armor += FMath::Min(static_cast<float>(Harden->Limit), Stacks) * Harden->Amount;
            }
            if (Defense->Extra.bShield && Defense->Has("Grip")) Armor += GripArmor;
            if (Defender.ArmorWeakenedUntil > Now && Armor > 0.f) Armor = FMath::Max(0.f, Armor - WeakenedArmor);
        }
        // The attacker's armor ignore removes part of the remaining armor and never turns it into extra damage.
        // 공격자의 방어 무시는 남은 방어도 일부만 지우며 추가 피해로 바뀌지 않습니다.
        if (Ignored > 0.f && Armor > 0.f) Armor = FMath::Max(0.f, Armor - Ignored);
        if (Defense)
        {
            // Compute reflection from the incoming hit. Only a successful effect can spend the activation.
            // 반사량은 감소 전 피해로 계산하고 실제 효과 적용에 성공한 뒤에만 발동 횟수를 차감합니다.
            if (const FRule* Reflect = Defense->FindEquippedRule("Reflect"); Reflect && Hit.EffectTags.HasTag(Skill_Attack_Melee))
            {
                Reflected = FMath::Min(Reflect->Amount, FMath::FloorToFloat(Hit.Power * FMath::Max(0.f, RunArmorRules::Rate(Armor)) * 0.5f));
            }
        }
        Hit.Power = FMath::Max(0.f, Hit.Power * RunArmorRules::DamageScale(Armor));
        static const auto Scales = FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Trial.OnyxDragon"));
        if (Defense && Defense->Tags.HasTagExact(Scales)) Hit.Power *= 0.8f;
        return Reflected;
    }

    void AdjustHit(FState& A, FState& D, FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, FCombatRoundSkill& Skill, double Now, bool bPhysical, bool bInscribedCold)
    {
        const bool bFirst = A.Contacts.IsEmpty();
        const int32 Contact = ++A.Contacts.FindOrAdd(Defender.UnitId);
        const bool bMelee = Skill.EffectTags.HasTag(Skill_Attack_Melee);
        const bool bMagic = Skill.EffectTags.HasTag(Skill_Attack_Magic);
        const bool bShot = IsShot(Skill);
        const float Distance = FVector::Dist2D(Attacker.Unit->GetActorLocation(), Defender.Unit->GetActorLocation());
        const int32 Fire = CombatStatusRules::GetValue(Defender.Statuses, Status_Burning);
        const int32 Poison = CombatStatusRules::GetValue(Defender.Statuses, Status_Poisoned);
        const int32 Bleed = CombatStatusRules::GetValue(Defender.Statuses, Status_Bleeding);
        const int32 Cold = CombatStatusRules::GetValue(Defender.Statuses, Status_Chilled);
        float& Damage = Skill.Power;
        static const auto Fang = FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Trial.CinderDragon"));
        if (A.Tags.HasTagExact(Fang)) Add(Skill, Status_Burning, 8);
        if (A.Souls > 0) Damage *= 1.f + 0.1f * A.Souls;
        A.ArmorIgnore = 0.f;
        if (Contact > 1)
        {
            // Both blades apply their own base venom. Equipment bonuses apply only on the first contact.
            // 쌍수는 각 손의 기본 중독만 별도로 적용하며 장비 추가량은 첫 적중에만 더합니다.
            const bool bVenom = Contact == 2 && Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Venom")));
            const FCombatStatusApplication* Venom = Skill.StatusApplications.FindByPredicate([](const FCombatStatusApplication& Item) { return Item.Status == Status_Poisoned; });
            const int32 HandVenom = bVenom && Venom ? Venom->Value : 0;
            Skill.StatusApplications.Reset();
            Add(Skill, Status_Poisoned, HandVenom);
        }
        else ConvertBaseStatuses(A, Skill);
        A.bSelfBurnPending = bFirst && A.Use("SelfIgnite", Now);
        if (A.bSelfBurnPending) Add(Skill, Status_Burning, A.Amount("SelfIgnite"));
        if (bFirst)
        {
            if (A.CounterTarget != INDEX_NONE)
            {
                if (bMelee && A.Has("MoonRoll")) Damage *= 1.4f;
                if (bMelee && A.Has("Dive")) Grant(Attacker, 18.f);
                if (bMelee && A.Has("FirstGuard")) Grant(Attacker, 20.f);
                if (bShot && A.bCounterShot
                    && A.CounterTarget == Defender.UnitId
                    && A.Use("AnswerShot", Now)) Damage += A.Amount("AnswerShot");
                A.CounterTarget = INDEX_NONE;
            }
            Damage = (Damage + A.NextDamage) * A.NextMultiplier;
            A.NextDamage = 0.f;
            A.NextMultiplier = 1.f;
            if (A.Has("KillPower") && Now < A.KillBonusUntil)
            {
                Damage *= 1.4f;
                A.KillBonusUntil = 0.0;
            }
            if (Poison > 0 && A.Use("PoisonFirst", Now)) Damage += 8.f;
            if (A.Use("FirstBurn", Now)) Add(Skill, Status_Burning, A.Amount("FirstBurn"));
            if (A.Use("ShockOpening", Now)) Add(Skill, Status_Shocked, 8);
            if (A.Use("Permafrost", Now)) Add(Skill, Status_Chilled, 2);
            if (bPhysical && A.Use("BurnHit", Now)) Add(Skill, Status_Burning, A.Amount("BurnHit"));
            if (bPhysical && A.Use("BloodVenom", Now))
            {
                Add(Skill, Status_Bleeding, 1);
                Add(Skill, Status_Poisoned, 2);
            }
            if (bMagic && A.Use("MagicBurn", Now)) Add(Skill, Status_Burning, A.Amount("MagicBurn"));
            if (bMagic && A.Use("FirstSpell", Now)) Damage += 5.f;
            if (bMagic)
            {
                Damage += A.CastHealingBonus + A.StoredMagic;
                A.CastHealingBonus = 0.f;
                A.StoredMagic = 0.f;
                if (A.Extra.bSwapCast) Damage += A.Amount("SpellSwap");
            }
            // A projectile can land after its cast ended, so the walked distance of that cast is also kept.
            // 투사체는 시전이 끝난 뒤에 맞을 수 있어 그 시전의 도보 거리도 따로 보관합니다.
            if (bShot
                && (A.Walked >= WalkShotCm
                    || A.Extra.bWalkShot)) Damage += A.Amount("WalkShot");
            if (A.Extra.bRuneBolt && Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Bolt")))) Damage += A.Amount("RuneBolt");
            if (bShot && A.Use("PoisonHit", Now)) Add(Skill, Status_Poisoned, A.Amount("PoisonHit"));
            if (bShot
                && Distance > 400.f
                && A.Has("LongShot")) Damage += 6.f;
            if (bShot
                && Now - A.StillSince >= 3.0
                && A.Use("Aim", Now)) Damage += 8.f;
            // Stored weapon bonuses hold one use each and leave with the first hit of the cast they belong to.
            // 보관한 무기 강화는 각각 한 번분이며 해당하는 시전의 첫 적중에 소모합니다.
            Damage += A.InterruptBonus;
            A.InterruptBonus = 0.f;
            if (Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Bolt"))))
            {
                Damage += A.BoltBonus;
                A.BoltBonus = 0.f;
            }
            if (Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Throw"))))
            {
                Damage += A.ThrowBonus;
                A.ThrowBonus = 0.f;
            }
            if (A.bArrowBonus && Skill.AmmoCost > 0)
            {
                Damage *= 1.f + A.Amount("TripleKnot");
                A.bArrowBonus = false;
            }
        }
        const bool bFirstMelee = bFirst && bMelee;
        if (bFirstMelee)
        {
            const bool bHeavy = Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Duel")))
                || Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Cleave")));
            if (bHeavy && A.Has("Heavy")) Damage *= 1.2f;
            Damage += A.MeleeBonus;
            A.MeleeBonus = 0.f;
        }
        // A cleave can hit other enemies before its primary target. Only the first contact with that target qualifies.
        // 범위 공격이 다른 적에게 먼저 닿더라도 교대한 주 대상의 첫 적중에만 적용합니다.
        if (bMelee && Contact == 1
            && A.bChangedAttackTarget
            && A.LastTarget == Defender.UnitId
            && A.Has("NewTarget")) Damage += 8.f;
        if (bFirstMelee)
        {
            if (A.Walked >= 200.f && A.Has("RunningBlow")) Damage += 6.f;
            if (A.Walked >= 300.f && A.Use("RunStrike", Now)) Damage += 6.f;
            if (const FRule* Comet = A.FindEquippedRule("Comet"); Comet && !A.Approached.Contains(Defender.UnitId))
            {
                Damage += FMath::Min(Comet->Amount, 6.f * FMath::FloorToFloat(A.Walked / 100.f));
            }
            if (A.Distance >= 300.f && A.Use("FireWalk", Now))
            {
                A.Distance -= 300.f;
                Add(Skill, Status_Burning, Fire ? 3 : 5);
                if (Fire) Damage += 6.f;
            }
            if (A.Use("RedBlade", Now))
            {
                Add(Skill, Status_Bleeding, 1);
                if (Bleed) Damage += 8.f;
            }
            if (!Skill.EffectTags.HasTag(Skill_Shape_Area) && A.Has("Duel")) Damage *= 1.18f;
            // A different melee active right after one that hit the same enemy.
            // 같은 적에게 적중한 근접 액티브 바로 다음에 쓴 다른 근접 액티브입니다.
            if (A.LastMelee == Defender.UnitId
                && !A.Extra.LastMeleeSkill.IsNone()
                && A.Extra.LastMeleeSkill != Skill.SkillId) Damage += A.Amount("Alternate");
            if (A.LastMelee == Defender.UnitId
                && !A.Staggered.Contains(Defender.UnitId)
                && A.Has("Stagger"))
            {
                A.Staggered.Add(Defender.UnitId);
                Add(Skill, Status_Stunned, 1);
            }
            A.LastMelee = Defender.UnitId;
            UAS_Unit* Stats = Attacker.Unit->GetAttributeSet();
            if (Stats->GetShield() > 0.f && A.Use("SpendShield", Now))
            {
                const float Spent = FMath::Min(15.f, Stats->GetShield());
                Stats->SetShield(Stats->GetShield() - Spent);
                Damage += Spent * 2.f;
            }
        }
        if (Contact == 1)
        {
            if (A.Has("FirstPoison") && !A.Poisoned.Contains(Defender.UnitId))
            {
                A.Poisoned.Add(Defender.UnitId);
                Add(Skill, Status_Poisoned, A.Amount("FirstPoison"));
            }
            if (Now < D.ControlHitUntil && A.UseOnTarget("ControlHit", Defender.UnitId, Now)) Damage += 20.f;
            if (Poison && A.UseOnTarget("ColdPoison", Defender.UnitId, Now))
            {
                Add(Skill, Status_Chilled, 2);
                if (Cold) Damage += 10.f;
            }
            if ((Fire
                    || Poison)
                && A.Use("Catalyst", Now))
            {
                if (Fire && Poison) Damage += Fire + Poison;
                else Add(Skill, Fire ? Status_Poisoned : Status_Burning, Fire ? 2 : 4);
            }
        }
        // Data-defined item effects join the first contact's statuses. On a later contact only they receive gear bonuses and protection.
        // 데이터 정의 장비 효과는 첫 적중의 상태와 합쳐 처리하고, 이후 적중에서는 이 효과에만 장비 추가량과 방어를 적용합니다.
        if (!A.HitRules.IsEmpty() || bInscribedCold)
        {
            TArray<FCombatStatusApplication> Riders;
            if (!A.HitRules.IsEmpty()) ApplyHitRules(A, Attacker, Defender, Skill, Riders, Damage, Now);
            if (bInscribedCold) Add(Riders, Status_Chilled, 2);
            if (Contact > 1) LimitStatuses(A, D, Defender, Riders, Now);
            for (const FCombatStatusApplication& Rider : Riders) Add(Skill, Rider.Status, Rider.Value);
        }
        if (Contact == 1) LimitStatuses(A, D, Defender, Skill.StatusApplications, Now);
        if (A.Has("Frost")
            && D.ChillSource == Attacker.UnitId
            && Cold >= 2
            && bShot) Damage *= 1.2f;
        if (D.Has("Frost")
            && A.ChillSource == Defender.UnitId
            && CombatStatusRules::GetValue(Attacker.Statuses, Status_Chilled) >= 2) Damage *= 0.9f;
        if (A.Has("Infuse")) Damage *= 0.75f;
        if (const FRule* Afflictions = A.FindEquippedRule("Afflictions"))
        {
            Damage *= 1.f + 0.12f * FMath::Min(Afflictions->Amount, static_cast<float>(CombatStatusRules::CountAilments(Defender.Statuses)));
        }
        if (Contact == 2 && A.Has("Double")) Damage *= 1.6f;
        if (Fire && A.Has("FirstBurn")) Damage *= 1.25f;
        if (A.AttackCount > 0 && A.AttackCount % 4 == 0) Damage *= 1.f + A.Amount("Fourth");
        if (const FRule* Bane = A.FindEquippedRule("CasterBane"))
        {
            const UAS_Unit* Stats = Defender.Unit->GetAttributeSet();
            if (Stats && Stats->GetIntelligence() > Stats->GetStrength()) Damage *= 1.f + Bane->Amount;
        }
        if (A.Has("Tide")
            && Now >= 6.0
            && Now < 12.0) Damage *= 1.25f;
        if (A.Has("Desperate") && Fraction(Attacker) <= 0.4f) Damage *= 1.35f;
        if (bMelee
            && (Bleed
                || Fraction(Defender) <= 0.5f)
            && A.Has("BleedAmount")) Damage *= 1.12f;
        if (const FRule* Missing = A.FindEquippedRule("MissingLife"); bMelee && Missing) Damage += FMath::Min(Missing->Amount, FMath::FloorToFloat((Life(Attacker) - Attacker.HP) / 10.f));
        if (bMelee
            && A.Has("Berserk")
            && Fraction(Attacker) <= 0.5f) Damage += 5.f;
        if (D.bHealer && A.UseOnTarget("WoundHealer", Defender.UnitId, Now)) D.WoundUntil = Now + 4.0;
        if (D.Has("Winter") && CombatStatusRules::Has(Attacker.Statuses, Status_Chilled)) Damage *= 0.85f;
        if (D.Use("ShieldBefore", Now)) Grant(Defender, D.Amount("ShieldBefore"));
        if (D.Use("FirstGuard", Now)) Damage -= D.Amount("FirstGuard");
        if (D.Has("PerEnemy") && !D.Guarded.Contains(Attacker.UnitId))
        {
            D.Guarded.Add(Attacker.UnitId);
            Damage -= 15.f;
        }
        if (bShot && D.Use("FirstArrowGuard", Now)) Damage -= D.Amount("FirstArrowGuard");
        if (D.Use("TwinStatues", Now)) Damage -= D.Amount("TwinStatues");
        // Only an attacker's first contact of a cast counts toward every third skill taken.
        // 공격자의 한 시전에서는 첫 타격만 세어 세 번째로 받는 스킬마다 막습니다.
        if (Contact == 1
            && D.Has("Winch")
            && ++D.SkillsTaken % 3 == 0) Damage -= D.Amount("Winch");
        if (bPhysical && D.Has("StoreMagic")) Damage *= 1.1f;
        if (Damage >= 25.f && D.Has("HeavyGuard")) Damage -= D.Amount("HeavyGuard");
        if (D.Use("Hive", Now)) Damage -= 8.f;
        if (Now < 5.0 && D.Has("InitialGuard")) Damage -= D.Amount("InitialGuard");
        if (Now < 6.0 && D.Has("Tide")) Damage *= 0.75f;
        if (Now - D.StillSince >= 3.0 && D.Has("Anchor")) Damage *= 0.8f;
        if (Now - D.StillSince >= 2.0 && D.Has("Root")) Damage *= 0.85f;
        if (Now - D.StillSince >= 2.0 && D.Use("Ambush", Now)) Damage -= 18.f;
        if (Now - D.StillSince >= 3.0 && D.Use("Brace", Now)) Damage -= 12.f;
        if (const FRule* Guard = D.FindEquippedRule("FarGuard")) Damage *= Distance >= 400.f ? 1.f - Guard->Amount : (Distance <= 200.f ? 1.15f : 1.f);
        if (D.Has("Desperate") && Fraction(Defender) <= 0.4f) Damage *= 1.1f;
        if (D.Has("ShockResist") && CombatStatusRules::Has(Attacker.Statuses, Status_Shocked)) Damage *= 0.85f;
        if (D.Has("Kindle") && CombatStatusRules::Has(Defender.Statuses, Status_Chilled)) Damage *= 1.2f;
        if (bMelee
            && D.Has("FrostCounter")
            && CombatStatusRules::Has(Attacker.Statuses, Status_Chilled)) Damage -= 12.f;
        if (Contact == 1
            && D.Has("BleedGuard")
            && CombatStatusRules::Has(Attacker.Statuses, Status_Bleeding)) Damage -= 12.f;
        if (!D.HitRules.IsEmpty()) GuardHitRules(D, Defender, Attacker, Skill, Damage, Now);
        Damage = FMath::Max(0.f, Damage - D.NextReduction - D.GuardBeforeAttack);
        D.NextReduction = 0.f;
        if (Now < D.ProtectedUntil)
        {
            D.NextDamage += Damage * 0.35f;
            Damage *= 0.65f;
        }
    }

    float ResolveBoltBurst(FState& Owner, const FCombatRoundSkill& Hit)
    {
        const FRule* Rule = Owner.FindEquippedRule("Starfall");
        if (!Rule) return 0.f;
        if (Hit.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Meteor"))))
        {
            if (Owner.Contacts.Num() >= 2) Owner.bBoltBurst = true;
            return 0.f;
        }
        if (!Owner.bBoltBurst || !Hit.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Bolt")))) return 0.f;
        Owner.bBoltBurst = false;
        return Hit.Power * Rule->Amount;
    }

    void ResolveInterrupt(FState& State, FCombatRoundUnitView& Unit)
    {
        Grant(Unit, State.Amount("Gong"));
        if (const FRule* Edict = State.FindEquippedRule("Edict")) State.InterruptBonus = Edict->Amount;
    }

    void SlowOnReturn(const FState& Owner, FState& Target, double Now)
    {
        const FRule* Rule = Owner.FindEquippedRule("Homecoming");
        // A stronger slow that is still running is kept.
        // 아직 남아 있는 더 강한 감속은 그대로 둡니다.
        if (!Rule || (Target.Extra.SlowedUntil > Now && Target.Extra.SlowFraction > Rule->Amount)) return;
        Target.Extra.SlowedUntil = Now + ReturnSlowSeconds;
        Target.Extra.SlowFraction = Rule->Amount;
    }

    // Healing and supplies the wearer takes from a hit that landed. They also apply to a killing blow.
    // 적중한 공격에서 착용자가 얻는 회복과 보급입니다. 처치한 공격에도 적용합니다.
    static void ResolveWeaponGains(FState& A, FCombatRoundUnitView& Attacker, const FCombatRoundUnitView& Defender, const FCombatRoundSkill& Skill, double Now, float Lost)
    {
        const auto Uses = [&Skill](const TCHAR* Name) { return Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(Name)); };
        const FRule* Drink = A.FindEquippedRule("BloodDrink");
        if (Drink && Lost > 0.f
            && Skill.EffectTags.HasTag(Skill_Attack_Melee)
            && A.Wields("BloodDrink", Skill))
        {
            const float Share = CombatStatusRules::Has(Defender.Statuses, Status_Bleeding) ? BleedingLeechShare : Drink->Amount;
            const float Healed = FMath::Clamp(Lost * Share, 0.f, Life(Attacker) * CastLeechLifeShare - A.CastLeech);
            A.CastLeech += Healed;
            Leech(A, Attacker, Healed, Now);
        }
        const FRule* Sip = A.FindEquippedRule("Sip");
        if (Sip && Lost > 0.f
            && (Uses(TEXT("Skill.Active.Strike"))
                || Uses(TEXT("Skill.Active.Twin")))
            && A.Wields("Sip", Skill)
            && A.UseInCast("Sip")) Leech(A, Attacker, FMath::Min(SipLimit, FMath::FloorToFloat(Lost * Sip->Amount)), Now);
        if (Uses(TEXT("Skill.Active.Twin"))
            && A.Contacts.FindRef(Defender.UnitId) == 2
            && A.UseInCast("CrossGuard")) Grant(Attacker, A.Amount("CrossGuard"));
        if (Skill.AmmoCost < 1 || !A.UseInCast("Scrap")) return;
        if (++A.Scrap < ScrapCost || !A.Use("Scrap", Now)) return;
        A.Scrap -= ScrapCost;
        int32 Capacity = 0;
        if (Attacker.Unit->CharacterEquipment)
        {
            for (const FRunEquipmentVisual& Item : Attacker.Unit->CharacterEquipment->GetEquipment()) Capacity = FMath::Max(Capacity, Item.AmmoCapacity);
        }
        Attacker.Ammo = FMath::Max(Attacker.Ammo, FMath::Min(Capacity, Attacker.Ammo + ScrapAmmo));
        Grant(Attacker, A.Amount("Scrap"));
    }

    void AfterHit(FState& A, FState& D, FCombatRoundUnitView& Attacker, FCombatRoundUnitView& Defender, FCombatRoundSkill& Skill, double Now, float Health, float Shield)
    {
        const float Lost = FMath::Max(0.f, Health - Defender.HP);
        ResolveWeaponGains(A, Attacker, Defender, Skill, Now, Lost);
        if (Lost > 0.f
            && Attacker.HP < Life(Attacker)
            && A.Use("Drain", Now)) Grant(Attacker, 10.f, true);
        if (Lost > 0.f && A.Use("Overflow", Now)) Grant(Attacker, 10.f, true);
        if (A.LastHit == Defender.UnitId
            && Skill.EffectTags.HasTag(Skill_Attack_Melee)
            && A.Use("MoonHeal", Now)) Grant(Attacker, A.Amount("MoonHeal"), true);
        if (A.LastHit == Defender.UnitId
            && !A.Retaliated.Contains(Defender.UnitId)
            && A.Use("RevengeSpeed", Now))
        {
            A.Retaliated.Add(Defender.UnitId);
            Grant(Attacker, 18.f);
            A.RevengeSpeedUntil = Now + 4.0;
        }
        D.LastHit = Attacker.UnitId;
        if (FVector::DistSquared2D(Attacker.Unit->GetActorLocation(), Defender.Unit->GetActorLocation()) > 160000.0 && A.Use("FarShield", Now)) Grant(Attacker, 20.f);
        if (Health >= Attacker.HP
            && Defender.HP < Attacker.HP
            && !A.Overtaken.Contains(Defender.UnitId)
            && A.Use("Overtake", Now))
        {
            A.Overtaken.Add(Defender.UnitId);
            Grant(Attacker, 25.f);
        }
        if (!Defender.Unit->IsUnitAlive())
        {
            A.bKilled = true;
            if (A.Use("KillHeal", Now)) Grant(Attacker, A.Amount("KillHeal"), true);
            if (A.Use("Harvest", Now)) Grant(Attacker, A.Amount("Harvest"), true);
            if (A.Use("KillPower", Now)) A.KillBonusUntil = Now + 5.0;
            if (A.Use("KillGuard", Now)) A.NextReduction = 15.f;
            return;
        }
        if (Shield > 0.f && Defender.Unit->GetAttributeSet()->GetShield() <= 0.f)
        {
            if (D.Use("GuardBreak", Now)) D.NextDamage += 10.f;
            if (D.Use("Regenerate", Now)) D.WardAt = Now + 3.0;
            if (D.Use("BreakPower", Now)) D.NextMultiplier *= 1.35f;
        }
        if (Lost >= 20.f && D.Use("HeavyCounter", Now)) D.MeleeBonus = 22.f;
        if (Lost > 0.f
            && Fraction(Defender) <= 0.3f
            && D.Use("CrisisShield", Now)) Grant(Defender, D.Amount("CrisisShield"));
        if (Fraction(Defender) <= 0.5f && D.Use("Reprisal", Now)) D.ProtectedUntil = Now + 4.0;
        if (Fraction(Defender) <= 0.4f && D.Use("Survival", Now)) Grant(Defender, FMath::Min(D.Amount("Survival"), (Life(Defender) - Defender.HP) * 0.35f), true);
        if (D.Use("HitHaste", Now)) D.BoostUntil = Now + 3.0;
    }
}
