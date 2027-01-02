#include "Combat/Round/CombatRoundCoordinator.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunItemHitRules.h"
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
    // A banner lends its Agility to the whole team once; several banners do not stack.
    // 깃발은 같은 편 전체에 민첩을 한 번만 빌려주며 여러 개여도 중첩하지 않습니다.
    for (const bool bEnemy : {false, true})
    {
        float Banner = 0.f;
        for (int32 Index = 0; Index < Passives.Num(); ++Index)
        {
            if (View.Units[Index].bEnemy == bEnemy) Banner = FMath::Max(Banner, Passives[Index].Amount("Banner"));
        }
        for (int32 Index = 0; Index < Passives.Num(); ++Index)
        {
            auto& Member = View.Units[Index];
            if (Member.bEnemy != bEnemy || !IsValid(Member.Unit)) continue;
            Passives[Index].Extra.SpeedBonus = Banner;
            if (Banner > 0.f) Member.Speed = CombatStatusRules::ChilledSpeed(GetEquippedSpeed(Index), Member.Statuses, StatusTuning);
        }
    }
    for (int32 Index = 0; Index < Passives.Num(); ++Index)
    {
        auto& Unit = View.Units[Index];
        auto& State = Passives[Index];
        if (!IsValid(Unit.Unit) || !Unit.Unit->IsUnitAlive()) continue;
        if (!State.bEnemyHealer) CombatItemPassives::Grant(Unit, State.Amount("HealerlessWard"));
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
    UpdateMonsterRules(Index);
    UpdateMonsterPulses(Index);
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
    using RunItemHitRules::EEvent;
    if (Passives.IsValidIndex(Index) && Passives[Index].bReactedToDeath) return;
    if (Passives.IsValidIndex(Index)) Passives[Index].bReactedToDeath = true;
    for (int32 OtherIndex = 0; OtherIndex < Passives.Num(); ++OtherIndex)
    {
        if (OtherIndex == Index || Passives[OtherIndex].HitRules.IsEmpty()) continue;
        const bool bAlly = View.Units[OtherIndex].bEnemy == View.Units[Index].bEnemy;
        TriggerMonsterRules(bAlly ? EEvent::AllyDeath : EEvent::EnemyDeath, OtherIndex, Index);
    }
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

void ACombatRoundCoordinator::ResolveQuiverHit(int32 Index, int32 SourceIndex, AUnitBase* Source, float Power)
{
    using namespace ProjectACombatTags;
    auto& Quiver = Passives[SourceIndex];
    if (Quiver.bExtraArrow)
    {
        // The auxiliary arrow takes the nearest other enemy, or the same enemy when none is left.
        // 보조 화살은 가장 가까운 다른 적을, 없으면 같은 적을 맞힙니다.
        Quiver.bExtraArrow = false;
        const int32 Other = FindAdjacentUnit(Index, MAX_flt);
        ApplyStatusDamage(Other == INDEX_NONE ? Index : Other, Source, Skill_Element_Physical, Power * Quiver.Amount("Endless"), TEXT("보조 화살"));
    }
    if (Quiver.Use("PaperBird", SimulationTime))
    {
        const int32 Other = FindAdjacentUnit(Index, CombatItemPassives::PaperBirdRangeCm);
        const float Damage = Other == INDEX_NONE ? CombatItemPassives::PaperBirdSoloDamage : Quiver.Amount("PaperBird");
        ApplyStatusDamage(Other == INDEX_NONE ? Index : Other, Source, Skill_Attack_Magic, Damage, TEXT("종이새"));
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
    if (!Entry.Unit->GetAttributeSet()) return false;
    const float Total = Entry.Unit->GetAttributeSet()->GetHP() + Entry.Unit->GetAttributeSet()->GetShield();
    if (Amount < Total || Total <= 0.f) return false;
    if (Companions.Protect(*this, Index, Amount)) return true;
    if (Defense.bSpentLife) return false;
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

void ACombatRoundCoordinator::HandleEquipmentHealing(int32 SourceId, FName SkillId, float Healed, float Excess, int32 TargetIndex)
{
    using namespace CombatItemPassives;
    if (bCleaningUp
        || View.Phase != ECombatRoundPhase::Resolving
        || !View.Units.IsValidIndex(TargetIndex)
        || !Passives.IsValidIndex(TargetIndex)) return;
    FState& Recipient = Passives[TargetIndex];
    FCombatRoundUnitView& Target = View.Units[TargetIndex];
    // The ring and the troll hide draw from different parts of a heal and have separate combat limits.
    // 반지는 초과량을, 트롤 가죽은 실제 회복량을 쓰며 전투당 한도도 따로 셉니다.
    if (const FRule* Ring = Recipient.FindEquippedRule("Overflow"); Ring && Excess > 0.f)
    {
        const float Converted = FMath::Min(Ring->Amount - Recipient.OverflowConverted, Excess);
        Recipient.OverflowConverted += Converted;
        Grant(Target, Converted);
    }
    if (Healed <= 0.f) return;
    for (int32 Other = 0; Other < Passives.Num(); ++Other)
    {
        if (!Passives[Other].bReceivesTeamHeal || Other == TargetIndex
            || View.Units[Other].bEnemy != Target.bEnemy) continue;
        TriggerMonsterRules(RunItemHitRules::EEvent::TeamHeal, Other, TargetIndex, FGameplayTag(), FMath::RoundToInt(Healed));
    }
    if (const FRule* Hide = Recipient.FindEquippedRule("HealShield"))
    {
        const float Converted = FMath::Min(Hide->Amount - Recipient.Converted, FMath::FloorToFloat(Healed * 0.5f));
        Recipient.Converted += Converted;
        Grant(Target, Converted);
    }
    if (SkillId.IsNone()) return;
    const int32 SourceIndex = FindUnitIndex(SourceId);
    if (!Passives.IsValidIndex(SourceIndex)) return;
    FState& Caster = Passives[SourceIndex];
    if (Caster.HealingSpell != SkillId) return;
    // A chained prayer is one spell. Count the actual healing of both targets before rounding.
    // 이어지는 기도는 주문 한 번으로 보며 두 대상의 실제 회복량을 합친 뒤 소수점을 버립니다.
    if (Caster.CastHealing == 0.f && !Caster.Use("StoreHealing", SimulationTime)) return;
    Caster.CastHealing += Healed;
    const float Bonus = FMath::Min(Caster.Amount("StoreHealing"), FMath::FloorToFloat(Caster.CastHealing * 0.5f));
    if (SimulationTime < Caster.StoredHealingUntil && Bonus <= Caster.StoredHealing) return;
    Caster.StoredHealing = Bonus;
    Caster.StoredHealingUntil = SimulationTime + StoredHealingSeconds;
}

// GAS reports every absorbed amount here, so direct hits, status damage and secondary damage all count once.
// GAS가 흡수량을 모두 여기로 알리므로 직접 피해·상태 피해·부가 피해를 각각 한 번씩 셉니다.
void ACombatRoundCoordinator::HandleShieldAbsorbed(float Absorbed, int32 Index)
{
    if (bCleaningUp
        || View.Phase != ECombatRoundPhase::Resolving
        || !Passives.IsValidIndex(Index)) return;
    CombatItemPassives::FState& State = Passives[Index];
    Inn.ShieldBreak(Index, Absorbed);
    EarlyEvents.ShieldBreak(Index, Absorbed);
    if (const CombatItemPassives::FRule* Robe = State.FindEquippedRule("StoreMagic")) State.StoredMagic = FMath::Min(Robe->Amount, State.StoredMagic + Absorbed * Robe->Extra);
    if (!View.Units.IsValidIndex(Index) || !IsValid(View.Units[Index].Unit)) return;
    CombatItemPassives::FShieldLinks& Links = State.ShieldLinks;
    Links.Reconcile(View.Units[Index].Unit->GetAttributeSet()->GetShield() + Absorbed);
    Links.Spend(Absorbed, [&](int32 SourceId, float Amount, bool bDepleted)
    {
        if (SourceId == INDEX_NONE) return;
        const int32 Source = FindUnitIndex(SourceId);
        if (!Passives.IsValidIndex(Source)) return;
        CombatReport.RecordLink(Source, Index, ECombatLinkKind::Absorbed, Amount);
        if (!bDepleted || Links.bSharingDamage) return;
        CombatItemPassives::FState& Giver = Passives[Source];
        if (Giver.ShieldLinks.PendingRecipient == INDEX_NONE && Giver.Ready(RunItemPassives::Effect("GuardianGloves"), SimulationTime)) Giver.ShieldLinks.PendingRecipient = View.Units[Index].UnitId;
    });
}

void ACombatRoundCoordinator::HandleEquipmentImpact(int32 Index, int32 SourceIndex, FCombatRoundSkill& HitSkill, float Health, float Shield, bool bDirectDamage)
{
    using namespace ProjectACombatTags;
    using namespace CombatItemPassives;
    auto& Offense = Passives[SourceIndex];
    auto& Defense = Passives[Index];
    auto& Target = View.Units[Index];
    auto& Source = View.Units[SourceIndex];
    const auto Uses = [&HitSkill](const TCHAR* Name) { return HitSkill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(Name)); };
    if (!bDirectDamage)
    {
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
        // Support skills of a weapon carry that weapon's own effect to the caster or the ally.
        // 무기의 지원 스킬은 그 무기의 고유 효과를 시전자나 대상 아군에게 더합니다.
        if (Uses(TEXT("Skill.Active.Heal")) && Offense.Has("Hymn")) Offense.BoltBonus = Offense.Amount("Hymn");
        if (Uses(TEXT("Skill.Active.Aegis")) && Offense.Has("Bastion")) Defense.WardSource = Source.UnitId;
        if (HitSkill.EffectTags.HasTag(Skill_Effect_Shield) && Offense.Has("Mend")) Defense.Extra.MendSource = Source.UnitId;
        if (Uses(TEXT("Skill.Active.Cover")) && Index != SourceIndex)
        {
            Grant(Target, Offense.Amount("Gate"), true, Source.Unit);
            Grant(Source, Offense.Amount("Gate"), true);
        }
        return;
    }
    FCombatRoundSkill Counter;
    const auto ApplyItemResponse = [&](const RunItemHitRules::FRule& Rule)
    {
        using RunItemHitRules::EBonus;
        const int32 WearerIndex = Rule.IsDefensive() ? Index : SourceIndex;
        const int32 EnemyIndex = Rule.IsDefensive() ? SourceIndex : Index;
        auto& Wearer = View.Units[WearerIndex];
        if (Rule.Bonus == EBonus::GroundEcho || Rule.Bonus == EBonus::Vine
            || Rule.Bonus == EBonus::Afterburn || Rule.Bonus == EBonus::HeavyEcho
            || Rule.Bonus == EBonus::MeleeEcho || Rule.Bonus == EBonus::AllyRegen
            || Rule.Bonus == EBonus::WeakerAid)
        {
            ResolveMonsterStrike(WearerIndex, EnemyIndex, Rule, HitSkill);
            return;
        }
        if (Rule.Bonus == EBonus::Reflect || Rule.Bonus == EBonus::Thorns)
        {
            ApplyStatusDamage(EnemyIndex, Wearer.Unit, Skill_Element_Physical, Rule.Amount, TEXT("장비 반사"), nullptr, ECombatReportOrigin::Reflect);
        }
        if (Rule.Bonus == EBonus::WeakenHeal) Passives[EnemyIndex].HealScale = Rule.Amount * 0.01f;
        if (Rule.Bonus == EBonus::WeakenWard) Passives[EnemyIndex].WardPenaltyUntil = SimulationTime + Rule.Amount;
        if (Rule.Bonus == EBonus::PullAttacker) StartKnockback(EnemyIndex, Wearer.Unit, -Rule.Amount);
        if (Rule.Bonus == EBonus::PullOther || Rule.Bonus == EBonus::PullNext)
        {
            const int32 Other = FindAdjacentUnit(EnemyIndex, Rule.Radius);
            if (Other != INDEX_NONE) StartKnockback(Other, Rule.Bonus == EBonus::PullOther ? View.Units[EnemyIndex].Unit.Get() : Wearer.Unit.Get(), -Rule.Amount);
        }
        if (Rule.Bonus == EBonus::CoHeal || Rule.Bonus == EBonus::CoShield)
        {
            const int32 Other = Passives[WearerIndex].Partner;
            if (View.Units.IsValidIndex(Other)) Grant(View.Units[Other], Rule.Amount, Rule.Bonus == EBonus::CoHeal, Wearer.Unit);
            if (Rule.Bonus == EBonus::CoShield) Grant(Wearer, Rule.Amount);
        }
        if (Rule.Bonus == EBonus::AllyDamage)
        {
            const int32 Other = FindAdjacentUnit(WearerIndex, MAX_flt);
            if (Other != INDEX_NONE) Passives[Other].NextDamage += Rule.Amount;
        }
        if (Rule.Bonus == EBonus::GroupShield || Rule.Bonus == EBonus::PartyCharge
            || Rule.Bonus == EBonus::IcePush)
        {
            for (int32 Other = 0; Other < Passives.Num(); ++Other)
            {
                auto& Candidate = View.Units[Other];
                if (!IsValid(Candidate.Unit) || !Candidate.Unit->IsUnitAlive()) continue;
                if (Candidate.bEnemy == Wearer.bEnemy)
                {
                    if (Rule.Bonus == EBonus::GroupShield) Grant(Candidate, Rule.Amount, false, Wearer.Unit);
                    if (Rule.Bonus == EBonus::PartyCharge) Passives[Other].ChargeCredit += Rule.Amount * 0.01f;
                }
                else if (Rule.Bonus == EBonus::IcePush && CombatStatusRules::Has(Candidate.Statuses, Status_Chilled)
                    && FVector::Dist2D(Candidate.Unit->GetActorLocation(), Wearer.Unit->GetActorLocation()) <= Rule.Radius) StartKnockback(Other, Wearer.Unit, Rule.Amount);
            }
        }
        if (Rule.Bonus == EBonus::WeakenHit) Passives[EnemyIndex].NextPenalty += Rule.Amount;
        if (Rule.Bonus == EBonus::SlowCharge) Passives[EnemyIndex].ChargeCredit -= Rule.Amount * 0.01f;
        if (Rule.Bonus == EBonus::ExtraDamage) ApplyStatusDamage(EnemyIndex, Wearer.Unit, Skill_Element_Physical, Rule.Amount, TEXT("장비 추가 피해"), nullptr, ECombatReportOrigin::Passive);
        if (Rule.Bonus == EBonus::AllyCharge)
        {
            const int32 Other = FindAdjacentUnit(WearerIndex, MAX_flt);
            if (Other != INDEX_NONE) Passives[Other].ChargeCredit += Rule.Amount * 0.01f;
        }
        if (Rule.Bonus == EBonus::PushNearby)
        {
            const int32 Other = FindAdjacentUnit(EnemyIndex, MAX_flt);
            if (Other != INDEX_NONE) StartKnockback(Other, Wearer.Unit, Rule.Amount);
        }
        if (Rule.Bonus == EBonus::AllyHeal || Rule.Bonus == EBonus::AllyShield)
        {
            int32 Lowest = INDEX_NONE;
            for (int32 Other = 0; Other < View.Units.Num(); ++Other)
            {
                const auto& Ally = View.Units[Other];
                if (Ally.bEnemy != Wearer.bEnemy || Other == WearerIndex
                    || !IsValid(Ally.Unit) || !Ally.Unit->IsUnitAlive()) continue;
                if (Lowest == INDEX_NONE || Fraction(Ally) < Fraction(View.Units[Lowest])) Lowest = Other;
            }
            if (Lowest != INDEX_NONE) Grant(View.Units[Lowest], Rule.Amount, Rule.Bonus == EBonus::AllyHeal, Wearer.Unit);
        }
        if (Rule.Bonus == EBonus::NearHeal || Rule.Bonus == EBonus::NearShield)
        {
            const int32 Other = FindAdjacentUnit(WearerIndex, MAX_flt);
            if (Other != INDEX_NONE) Grant(View.Units[Other], Rule.Amount, Rule.Bonus == EBonus::NearHeal, Wearer.Unit);
        }
        if (Rule.Bonus == EBonus::SelfStatus)
        {
            FCombatRoundSkill Self;
            Add(Self, Rule.Status, Rule.Value);
            ApplyStatusesFromHit(WearerIndex, Self, WearerIndex);
        }
        else if (Rule.Bonus == EBonus::HalfNearby || Rule.Bonus == EBonus::HalfBehind) ApplyMonsterSplash(Rule, WearerIndex, Index, HitSkill.Power);
        else if (Rule.Bonus == EBonus::Splash || Rule.Bonus == EBonus::Sides
            || Rule.Bonus == EBonus::Centered || Rule.Bonus == EBonus::Carry
            || Rule.Bonus == EBonus::Behind || Rule.Bonus == EBonus::Weakest) ApplyMonsterSplash(Rule, WearerIndex, Index);
        else if (Rule.IsDefensive() && Rule.Status.IsValid()) Add(Counter, Rule.Status, Rule.Value);
        else if (Rule.Status.IsValid()) Add(HitSkill, Rule.Status, Rule.Value);
    };
    if (!Offense.HitRules.IsEmpty()) ResolveHitRules(Offense, Source, Target, HitSkill, false, Health, Shield, SimulationTime, ApplyItemResponse);
    if (!Defense.HitRules.IsEmpty()) ResolveHitRules(Defense, Target, Source, HitSkill, true, Health, Shield, SimulationTime, ApplyItemResponse);
    Offense.AttackTimes.Add(Target.UnitId, SimulationTime);
    Offense.LastDirectTarget = Target.UnitId;
    Offense.bCastKilled |= !Target.Unit->IsUnitAlive();
    Offense.CastPower = FMath::Max(Offense.CastPower, HitSkill.Power);
    for (int32 Other = 0; Other < Passives.Num(); ++Other)
    {
        if (View.Units[Other].bEnemy != Target.bEnemy)
        {
            if (HitSkill.EffectTags.HasTag(Skill_Attack_Melee)) Passives[Other].bFirstMelee = false;
            continue;
        }
        auto& Ally = Passives[Other];
        Ally.bPartyHurt = true;
        if (Other != Index && Ally.bReceivesTeamHurt) TriggerMonsterRules(RunItemHitRules::EEvent::TeamHurt, Other, Index, FGameplayTag(), Source.UnitId);
    }
    for (const auto& Pair : Defense.CounterEffects) Add(Counter, Pair.Value.Status, Pair.Value.Value);
    Defense.CounterEffects.Reset();
    if (Defense.PendingChill > 0)
    {
        Add(HitSkill, Status_Chilled, Defense.PendingChill);
        Defense.PendingChill = 0;
    }
    if (Defense.PendingReflect > 0.f)
    {
        const float Value = Defense.PendingReflect;
        Defense.PendingReflect = 0.f;
        ApplyStatusDamage(SourceIndex, Target.Unit, Skill_Element_Physical, Value, TEXT("장비 반사"), nullptr, ECombatReportOrigin::Reflect);
    }
    AfterHit(Offense, Defense, Source, Target, HitSkill, SimulationTime, Health, Shield);
    const bool bMelee = HitSkill.EffectTags.HasTag(Skill_Attack_Melee);
    // A guardian ward that direct damage wore out heals its carrier once per ally.
    // 직접 피해로 모두 깎인 수호 결계는 아군마다 한 번 그 대상을 회복시킵니다.
    if (Defense.WardSource != INDEX_NONE && Shield > 0.f
        && Target.Unit->IsUnitAlive()
        && Target.Unit->GetAttributeSet()->GetShield() <= 0.f)
    {
        const int32 Giver = FindUnitIndex(Defense.WardSource);
        Defense.WardSource = INDEX_NONE;
        if (Passives.IsValidIndex(Giver) && Passives[Giver].UseOnTarget("Bastion", Target.UnitId, SimulationTime)) Grant(Target, Passives[Giver].Amount("Bastion"), true, View.Units[Giver].Unit);
    }
    // A shield from a mender's support active heals its carrier when direct damage wears it out. A shield that already ran out by itself does not.
    // 수선공의 지원 액티브가 준 보호막은 직접 피해로 모두 깎이면 그 대상을 회복시킵니다. 이미 저절로 사라진 보호막은 해당하지 않습니다.
    if (Defense.Extra.MendSource != INDEX_NONE && Target.Unit->GetAttributeSet()->GetShield() <= 0.f)
    {
        const int32 Giver = FindUnitIndex(Defense.Extra.MendSource);
        Defense.Extra.MendSource = INDEX_NONE;
        if (Shield > 0.f && Target.Unit->IsUnitAlive()
            && Passives.IsValidIndex(Giver)
            && Passives[Giver].UseOnTarget("Mend", Target.UnitId, SimulationTime)) Grant(Target, Passives[Giver].Amount("Mend"), true, View.Units[Giver].Unit);
    }
    // Grant this after the worn-out shield checks so the new shield cannot hide a broken one.
    // 새 보호막이 깨진 보호막을 가리지 않도록 보호막 소진 판정을 마친 뒤 부여합니다.
    if (HitSkill.Power > 0.f
        && Target.Unit->IsUnitAlive()
        && Defense.Use("HitWard", SimulationTime)) Grant(Target, Defense.Amount("HitWard"));
    if (Target.HP < Health && Uses(TEXT("Skill.Active.Bolt"))
        && Offense.UseInCast("MendBolt"))
    {
        int32 Lowest = SourceIndex;
        for (int32 Other = 0; Other < View.Units.Num(); ++Other)
        {
            const auto& Ally = View.Units[Other];
            if (Ally.bEnemy == Source.bEnemy && IsValid(Ally.Unit)
                && Ally.Unit->IsUnitAlive()
                && Fraction(Ally) < Fraction(View.Units[Lowest])) Lowest = Other;
        }
        Grant(View.Units[Lowest], Offense.Amount("MendBolt"), true, Source.Unit);
    }
    if (bMelee)
    {
        if (Defense.Use("BurnCounter", SimulationTime)) Add(Counter, Status_Burning, 5);
        if (Defense.Use("ChillCounter", SimulationTime)) Add(Counter, Status_Chilled, 3);
        if (Defense.Use("FrostCounter", SimulationTime)) Add(Counter, Status_Chilled, 2);
        if (Target.Unit->IsUnitAlive() && Defense.Use("Tusk", SimulationTime))
        {
            Add(Counter, Status_Stunned, 1);
            Grant(Target, Defense.Amount("Tusk"));
        }
        // Quills answer each attacker on that attacker's own cooldown and trigger nothing further.
        // 가시는 공격자마다 따로 재사용 시간을 두고 반사하며 다른 효과를 일으키지 않습니다.
        if (Defense.UseOnTarget("Quills", Source.UnitId, SimulationTime)) ApplyStatusDamage(SourceIndex, Target.Unit, Skill_Element_Physical, Defense.Amount("Quills"), TEXT("가시 반사"), nullptr, ECombatReportOrigin::Reflect);
    }
    if (Target.HP < Health && Defense.Use("PoisonCounter", SimulationTime)) Add(Counter, Status_Poisoned, Defense.Amount("PoisonCounter"));
    if (Target.Unit->IsUnitAlive()
        && CombatStatusRules::Has(Target.Statuses, Status_Poisoned)
        && Offense.UseInCast("Spore")
        && Offense.Use("Spore", SimulationTime))
    {
        const int32 Other = FindAdjacentUnit(Index, 300.f);
        const int32 Recipient = Other == INDEX_NONE ? Index : Other;
        FCombatRoundSkill Spread;
        Add(Spread, Status_Poisoned, Other == INDEX_NONE ? 1 : Offense.Amount("Spore"));
        LimitStatuses(Offense, Passives[Recipient], View.Units[Recipient], Spread.StatusApplications, SimulationTime);
        if (Other == INDEX_NONE)
        {
            for (const FCombatStatusApplication& Application : Spread.StatusApplications) Add(HitSkill, Application.Status, Application.Value);
        }
        else ApplyStatusesFromHit(Other, Spread, SourceIndex);
    }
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
        if (!Counter.StatusApplications.IsEmpty()) ApplyStatusesFromHit(SourceIndex, Counter, Index);
        if (Offense.bSelfBurnPending || Offense.PendingBurn > 0)
        {
            // The self-burn is a cost, so only the wearer's own status protection changes it.
            // 자기 화상은 대가이므로 착용자 자신의 상태 방어만 적용하고 추가량은 더하지 않습니다.
            FState Unequipped;
            FCombatRoundSkill SelfBurn;
            Add(SelfBurn, Status_Burning, int32(Offense.bSelfBurnPending) + Offense.PendingBurn);
            LimitStatuses(Unequipped, Offense, Source, SelfBurn.StatusApplications, SimulationTime);
            ApplyStatusesFromHit(SourceIndex, SelfBurn, SourceIndex);
            Offense.bSelfBurnPending = false;
            Offense.PendingBurn = 0;
        }
    }
    if (!Target.Unit->IsUnitAlive()) return;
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
