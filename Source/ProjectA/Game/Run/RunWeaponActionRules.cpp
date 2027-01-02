#include "Game/Run/RunWeaponActives.h"

#include "AbilitySystemComponent.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "GAS/Effect/GE_Heal.h"
#include "GAS/Effect/GE_Shield.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Unit/UnitBase.h"

namespace RunWeaponActionRules
{
    // The bell stores at most this much lost HP, and the star arrow adds at most this much Intelligence.
    // 종은 잃은 HP를 이만큼까지만 저장하고, 별자리 사격은 지능을 이만큼까지만 더합니다.
    constexpr float StoredLossLimit = 30.f;
    constexpr float StarArrowLimit = 15.f;

    bool Has(const FCombatRoundSkill& Skill, const TCHAR* Name)
    {
        return Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(FName(Name)));
    }

    float HPFraction(const FCombatRoundUnitView& Entry)
    {
        if (!IsValid(Entry.Unit) || !Entry.Unit->GetAttributeSet()) return 1.f;
        return Entry.HP / FMath::Max(1.f, Entry.Unit->GetAttributeSet()->GetMaxHP());
    }

    float Shield(const FCombatRoundUnitView& Entry)
    {
        return Entry.Unit->GetAttributeSet() ? Entry.Unit->GetAttributeSet()->GetShield() : 0.f;
    }

    bool IsLiving(const FCombatRoundUnitView& Entry)
    {
        return IsValid(Entry.Unit)
            && Entry.HP > 0.f
            && Entry.Unit->IsUnitAlive();
    }

    double Distance(const FCombatRoundUnitView& A, const FCombatRoundUnitView& B)
    {
        return FVector::Dist2D(A.Unit->GetActorLocation(), B.Unit->GetActorLocation());
    }

    bool CanSupport(const FCombatRoundView& View, const FCombatRoundUnitView& Source, const FCombatRoundUnitView& Target, const FCombatRoundSkill& Skill)
    {
        if (Source.bEnemy != Target.bEnemy) return false;
        if (Has(Skill, TEXT("Skill.Trigger.Self"))) return Source.UnitId == Target.UnitId
            && HPFraction(Source) <= 0.5f
            && Shield(Source) <= 0.f;
        const bool bCover = Has(Skill, TEXT("Skill.Trigger.Cover"));
        const bool bUnprotected = Has(Skill, TEXT("Skill.Trigger.Exposed"));
        if (bCover && Target.UnitId == Source.UnitId) return false;
        if (bUnprotected && Shield(Target) > 0.f) return false;
        if (HPFraction(Target) >= 1.f) return false;
        bool bPair = false;
        for (const FCombatRoundUnitView& Ally : View.Units)
        {
            if (Ally.bEnemy != Source.bEnemy || Ally.UnitId == Target.UnitId
                || !IsLiving(Ally)
                || HPFraction(Ally) >= 1.f) continue;
            if (Distance(Target, Ally) <= 400.0) bPair = true;
            if ((bCover
                    && Ally.UnitId == Source.UnitId)
                || (bUnprotected
                    && Shield(Ally) > 0.f)) continue;
            if (Distance(Source, Ally) <= Skill.HitRange && HPFraction(Ally) < HPFraction(Target)) return false;
        }
        return !Has(Skill, TEXT("Skill.Trigger.InjuredPair")) || bPair;
    }

    int32 Consume(FCombatRoundUnitView& Entry, const FGameplayTag Status, int32 Limit, int32 Minimum = 1)
    {
        FCombatStatusEntry* Found = Entry.Statuses.FindByPredicate([Status](const FCombatStatusEntry& Value) { return Value.Status == Status; });
        if (!Found || Found->Value < Minimum) return 0;
        const int32 Value = FMath::Min(Limit, Found->Value);
#if WITH_DEV_AUTOMATION_TESTS
        Entry.ConsumedStatuses.FindOrAdd(Status) += Value;
#endif
        Found->Value -= Value;
        if (Found->Value <= 0) CombatStatusRules::Remove(Entry.Statuses, Status);
        CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
        return Value;
    }

    void Secondary(const FCombatRoundSkill& Skill, AUnitBase* Source, FCombatRoundUnitView& Target, FGameplayTag Effect, float Power)
    {
        if (!IsLiving(Target) || Power <= 0.f) return;
        UClass* Class = UGE_Damage::StaticClass();
        if (Effect == ProjectACombatTags::Skill_Effect_Shield) Class = UGE_Shield::StaticClass();
        if (Effect == ProjectACombatTags::Skill_Effect_Heal) Class = UGE_Heal::StaticClass();
        if (UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target.Unit, Class, Power, FGameplayTagContainer(Effect), Skill.Name, false, {ECombatReportOrigin::Skill, Skill.SkillId})) Target.HP = Target.Unit->GetAttributeSet()->GetHP();
    }

    void ApplyNearby(FCombatRoundView& View, FCombatRoundUnitView& Source, const FCombatRoundUnitView& Center, const FCombatRoundSkill& Skill, TArray<RunWeaponActives::FSpreadStatus>* Spread)
    {
        using namespace ProjectACombatTags;
        const bool bNet = Has(Skill, TEXT("Skill.Active.Net"));
        const bool bStorm = Has(Skill, TEXT("Skill.Active.StormArrow"));
        const bool bEmbers = Has(Skill, TEXT("Skill.Active.CinderArrow"));
        if (!bNet && !bStorm
            && !bEmbers) return;
        if (bEmbers && !CombatStatusRules::Has(Center.Statuses, Status_Burning)) return;
        const double Radius = bStorm ? 400.0 : bEmbers ? 300.0 : 150.0 + Skill.Variant.WidthCm;
        const FVector Origin = Center.Unit->GetActorLocation();
        if (bNet) Source.Unit->MulticastSkillFootprint(FCombatSkillFootprint::MakeCircle(Radius), Origin);
        const auto Params = CombatCollisionPolicy::WorldQuery(Source.Unit->GetWorld(), Source.Unit);
        TArray<int32> Nearby;
        for (int32 Index = 0; Index < View.Units.Num(); ++Index)
        {
            const FCombatRoundUnitView& Candidate = View.Units[Index];
            if (Candidate.UnitId == Center.UnitId || Candidate.bEnemy != Center.bEnemy
                || !IsLiving(Candidate)
                || Distance(Center, Candidate) > Radius) continue;
            if (bEmbers && CombatStatusRules::Has(Candidate.Statuses, Status_Burning)) continue;
            if (Source.Unit->GetWorld()->LineTraceTestByChannel(Origin, Candidate.Unit->GetActorLocation(), ECC_WorldDynamic, Params, CombatCollisionPolicy::WorldResponses())) continue;
            Nearby.Add(Index);
        }
        Nearby.Sort([&View, &Center](int32 A, int32 B)
        {
            const double First = Distance(Center, View.Units[A]);
            const double Second = Distance(Center, View.Units[B]);
            return First == Second ? View.Units[A].UnitId < View.Units[B].UnitId : First < Second;
        });
        const int32 Limit = bStorm ? 1 : bEmbers ? 2 : Nearby.Num();
        const auto Tuning = CombatStatusRules::FTuning::FromSettings();
        for (int32 Index = 0; Index < FMath::Min(Limit, Nearby.Num()); ++Index)
        {
            FCombatRoundUnitView& Other = View.Units[Nearby[Index]];
            if (bStorm) Secondary(Skill, Source.Unit, Other, Skill_Effect_Damage, 12.f);
            if (!IsLiving(Other)) continue;
            FCombatStatusApplication Added;
            Added.Status = bStorm ? Status_Shocked : bNet ? Status_Chilled : Status_Burning;
            Added.Value = bStorm ? 6 : bNet ? 2 : 3;
            if (Spread)
            {
                Spread->Add({Nearby[Index], Added});
                continue;
            }
            CombatStatusRules::AddValueStatus(Other.Statuses, Added.Status, Added.Value, Tuning, Source.UnitId);
            CombatStatusRules::SyncOwnedTags(Other.Unit, Other.Statuses);
        }
    }

    bool MoveBehind(FCombatRoundView& View, FCombatRoundUnitView& Source, const FCombatRoundUnitView& Target)
    {
        AUnitBase* Unit = Source.Unit;
        const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
        const FVector Start = Unit->GetActorLocation();
        const float Radius = Capsule->GetScaledCapsuleRadius();
        const float Offset = Radius + Target.Unit->GetSimpleCollisionRadius() + 10.f;
        FVector End = Target.Unit->GetActorLocation() - Target.Unit->GetActorForwardVector().GetSafeNormal2D() * Offset;
        End.Z = Start.Z;
        if (!Unit->HasAuthority() || !Unit->GetWorld()
            || End.ContainsNaN()
            || Distance(Source, Target) > 300.0) return false;
        for (const FCombatRoundUnitView& Candidate : View.Units)
        {
            if (Candidate.Unit == Unit || !IsLiving(Candidate)) continue;
            const float Combined = Radius + Candidate.Unit->GetSimpleCollisionRadius();
            if (FVector::DistSquared2D(End, Candidate.Unit->GetActorLocation()) < FMath::Square(Combined)) return false;
        }
        const auto Params = CombatCollisionPolicy::WorldQuery(Unit->GetWorld(), Unit);
        const auto Shape = FCollisionShape::MakeCapsule(Radius - 1.f, Capsule->GetScaledCapsuleHalfHeight() - 2.f);
        if (Unit->GetWorld()->SweepTestByChannel(Start, End, FQuat::Identity, ECC_WorldDynamic, Shape, Params, CombatCollisionPolicy::WorldResponses())) return false;
        if (!Unit->SetActorLocation(End, false, nullptr, ETeleportType::TeleportPhysics)) return false;
        Unit->SetRoundMovementVelocity(FVector::ZeroVector);
        Unit->SetActorRotation((Target.Unit->GetActorLocation() - End).Rotation());
        Source.LastMovementSeconds = View.ElapsedSeconds;
        return true;
    }
}

bool RunWeaponActives::MeetsTargetRule(const FCombatRoundView& View, int32 SourceIndex, int32 TargetIndex, const FCombatRoundSkill& Skill)
{
    using namespace RunWeaponActionRules;
    using namespace ProjectACombatTags;
    if (!Has(Skill, TEXT("Skill.Active"))) return true;
    if (!View.Units.IsValidIndex(SourceIndex) || !View.Units.IsValidIndex(TargetIndex)) return false;
    const FCombatRoundUnitView& Source = View.Units[SourceIndex];
    const FCombatRoundUnitView& Target = View.Units[TargetIndex];
    if (!IsLiving(Source) || !IsLiving(Target)) return false;
    const double Range = Distance(Source, Target);
    if (Skill.Approach == ECombatRoundApproach::None && Range > Skill.HitRange) return false;
    if (Skill.TargetRule == ESkillTargetRule::AllyUnit) return CanSupport(View, Source, Target, Skill);
    if (Has(Skill, TEXT("Skill.Trigger.Empty"))) return Source.Ammo < 1;
    if (Has(Skill, TEXT("Skill.Trigger.Shielded"))) return Shield(Target) > 0.f;
    if (Has(Skill, TEXT("Skill.Trigger.Half"))) return HPFraction(Target) <= 0.5f;
    if (Has(Skill, TEXT("Skill.Trigger.Interrupt"))) return Target.ActionPhase == ECombatRoundActionPhase::Casting && !Target.bSkillImpactSettled;
    if (Has(Skill, TEXT("Skill.Trigger.Stored"))) return Source.StoredDirectLoss >= 12.f;
    if (Has(Skill, TEXT("Skill.Trigger.Retaliate")))
    {
        if (Has(Skill, TEXT("Skill.Active.Thorn"))) return Source.LastMeleeHitSeconds >= 0.f && View.ElapsedSeconds - Source.LastMeleeHitSeconds <= 4.f;
        return Source.LastAttackerId == Target.UnitId && Source.LastDirectHitSeconds >= 0.f
            && View.ElapsedSeconds - Source.LastDirectHitSeconds <= 4.f;
    }
    if (Has(Skill, TEXT("Skill.Trigger.SingleHand")) || Has(Skill, TEXT("Skill.Active.Ambush"))) return Range <= 300.0;
    if (Has(Skill, TEXT("Skill.Trigger.Weakened"))) return Target.ArmorWeakenedUntil > View.ElapsedSeconds;
    const auto Stacks = [&Target](FGameplayTag Status) { return CombatStatusRules::GetValue(Target.Statuses, Status); };
    if (Has(Skill, TEXT("Skill.Trigger.Burning"))) return Stacks(Status_Burning) > 0;
    if (Has(Skill, TEXT("Skill.Trigger.Bleeding"))) return Stacks(Status_Bleeding) > 0;
    if (Has(Skill, TEXT("Skill.Trigger.Bleeding2"))) return Stacks(Status_Bleeding) >= 2;
    if (Has(Skill, TEXT("Skill.Trigger.LowBleed"))) return Stacks(Status_Bleeding) < 2;
    if (Has(Skill, TEXT("Skill.Trigger.Poisoned2"))) return Stacks(Status_Poisoned) >= 2;
    if (Has(Skill, TEXT("Skill.Trigger.Poisoned5"))) return Stacks(Status_Poisoned) >= 5;
    if (Has(Skill, TEXT("Skill.Trigger.Chilled"))) return Stacks(Status_Chilled) > 0;
    if (Has(Skill, TEXT("Skill.Trigger.LowChill"))) return Stacks(Status_Chilled) < 3;
    if (Has(Skill, TEXT("Skill.Trigger.Chilled3"))) return CombatStatusRules::CanShatter(Target.Statuses);
    if (Has(Skill, TEXT("Skill.Trigger.FreshShock"))) return Stacks(Status_Shocked) == 0;
    if (Has(Skill, TEXT("Skill.Trigger.Close"))) return Range <= 400.0 && Target.ActionPhase == ECombatRoundActionPhase::Approaching;

    double Nearest = TNumericLimits<double>::Max();
    bool bAligned = false;
    const FVector Start = Source.Unit->GetActorLocation();
    const FVector Aim = (Target.Unit->GetActorLocation() - Start).GetSafeNormal2D();
    for (const FCombatRoundUnitView& Other : View.Units)
    {
        if (Other.bEnemy != Target.bEnemy || Other.UnitId == Target.UnitId
            || !IsLiving(Other)) continue;
        Nearest = FMath::Min(Nearest, Distance(Target, Other));
        const FVector Offset = Other.Unit->GetActorLocation() - Start;
        const double Along = FVector::DotProduct(Aim, Offset);
        bAligned |= Along > 0.0 && Along <= Skill.HitRange
            && (Offset - Aim * Along).Size2D() <= Other.Unit->GetSimpleCollisionRadius() + Skill.ProjectileRadius;
    }
    if (Has(Skill, TEXT("Skill.Trigger.Isolated"))) return Nearest > 300.0;
    if (Has(Skill, TEXT("Skill.Trigger.Distant"))) return Nearest <= Skill.HitRange || Range >= 300.0;
    if (Has(Skill, TEXT("Skill.Trigger.Group"))) return Nearest <= Skill.HitRange && !bAligned;
    if (Has(Skill, TEXT("Skill.Trigger.Near"))) return Nearest <= 400.0;
    if (Has(Skill, TEXT("Skill.Trigger.Aligned"))) return bAligned
        && (!Has(Skill, TEXT("Skill.Active.Aim"))
            || View.ElapsedSeconds - Source.LastMovementSeconds >= 2.f);
    if (Has(Skill, TEXT("Skill.Trigger.Repeat"))) return bAligned || Target.LastAttackerId == Source.UnitId;
    if (Has(Skill, TEXT("Skill.Trigger.BurnCluster"))) return Nearest <= 300.0 && Stacks(Status_Burning) > 0;
    if (Has(Skill, TEXT("Skill.Trigger.FreshFire"))) return Nearest <= 150.0 || Stacks(Status_Burning) == 0;
    if (Has(Skill, TEXT("Skill.Trigger.Conduit"))) return Stacks(Status_Shocked) > 0 || Nearest <= 400.0;
    if (Has(Skill, TEXT("Skill.Trigger.Cluster"))) return Nearest <= Skill.Variant.LengthCm;
    if (Has(Skill, TEXT("Skill.Active.Echo"))) return Range >= 200.0;
    return true;
}

void RunWeaponActives::PrepareCast(FCombatRoundView& View, int32 SourceIndex, FCombatRoundSkill& Skill, int32 TargetId, const FVector& Aim)
{
    using namespace RunWeaponActionRules;
    if (!View.Units.IsValidIndex(SourceIndex) || !Has(Skill, TEXT("Skill.Active"))) return;
    FCombatRoundUnitView& Caster = View.Units[SourceIndex];
    const int32 TargetIndex = View.Units.IndexOfByPredicate([TargetId](const FCombatRoundUnitView& Entry) { return Entry.UnitId == TargetId; });
    if (!View.Units.IsValidIndex(TargetIndex) || !IsLiving(Caster)) return;
    const FCombatRoundUnitView& Target = View.Units[TargetIndex];
    if (!IsLiving(Target)) return;
    Caster.WeaponHitCount = 0;
    if (Skill.Approach == ECombatRoundApproach::Unit && FVector::Dist2D(Caster.Unit->GetActorLocation(), Aim) > Skill.HitRange * 0.7f)
    {
        if (Caster.SlipUntil >= View.ElapsedSeconds) Skill.MoveSpeed *= 1.2f;
        if (Caster.NextApproachUntil >= View.ElapsedSeconds)
        {
            Skill.MoveSpeed *= 1.25f;
            Caster.NextApproachUntil = -1.f;
        }
    }
    if (Has(Skill, TEXT("Skill.Active.Shadow")) || Has(Skill, TEXT("Skill.Active.Ambush")))
    {
        Skill.HitRange = 150.f;
        if (!MoveBehind(View, Caster, Target)) Skill.Variant.PowerScale = 1.f;
    }
    if (Has(Skill, TEXT("Skill.Active.Solar")))
    {
        int32 Count = 0;
        CombatSkillVariants::MeetsTargetRule(View, SourceIndex, TargetIndex, Skill, &Count);
        if (Count == 1) Skill.Variant.PowerScale *= 1.3f;
    }
    if (Has(Skill, TEXT("Skill.Active.Needle"))) Skill.Variant.TargetLimit = 2;
    if (Has(Skill, TEXT("Skill.Active.Bell"))) Skill.Power = FMath::Max(1.f, Caster.StoredDirectLoss);
    if (Has(Skill, TEXT("Skill.Active.Lava"))) Skill.Variant.PowerScale *= 1.f + FMath::Min(4, CombatStatusRules::GetValue(Target.Statuses, ProjectACombatTags::Status_Burning)) * 15.f / 85.f;
}

void RunWeaponActives::PrepareHit(const FCombatRoundView& View, AUnitBase* Source, FCombatRoundUnitView& Target, FCombatRoundSkill& Skill)
{
    using namespace RunWeaponActionRules;
    using namespace ProjectACombatTags;
    const FCombatRoundUnitView* Caster = View.Units.FindByPredicate([Source](const FCombatRoundUnitView& Entry) { return Entry.Unit == Source; });
    if (!Caster || !IsLiving(Target)) return;
    if (Has(Skill, TEXT("Skill.Active.Breach")) && Target.Unit->GetAbilitySystemComponent())
    {
        Target.Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetShieldAttribute(), FMath::Max(0.f, Shield(Target) - 20.f));
    }
    if (Has(Skill, TEXT("Skill.Active.Rend")) && CombatStatusRules::GetValue(Target.Statuses, Status_Bleeding) >= 2)
    {
        Skill.Power += FMath::Min(20.f, (Target.Unit->GetAttributeSet()->GetMaxHP() - Target.HP) * 0.1f);
    }
    if (Has(Skill, TEXT("Skill.Active.HemArrow"))) Skill.Power += 4 * FMath::Min(4, CombatStatusRules::GetValue(Target.Statuses, Status_Bleeding));
    if (Has(Skill, TEXT("Skill.Active.Needle")) && Caster->WeaponHitCount > 0) Skill.Power *= 0.65f / 1.1f;
    if (Has(Skill, TEXT("Skill.Active.Conduit")) && Caster->WeaponHitCount > 0) Skill.Power *= 0.65f / 0.9f;
    // The star arrow adds Intelligence up to its limit; the staff strike adds all of it.
    // 별자리 사격은 지능을 상한까지만 더하고 지팡이 타격은 전부 더합니다.
    const float Intelligence = Source->GetAttackStatBonus(FGameplayTagContainer(Skill_Attack_Magic));
    if (Has(Skill, TEXT("Skill.Active.StarArrow"))) Skill.Power += FMath::Min(StarArrowLimit, Intelligence);
    if (Has(Skill, TEXT("Skill.Active.StaffStrike"))) Skill.Power += Intelligence;
    if (Has(Skill, TEXT("Skill.Active.Shatter")) && !CombatStatusRules::CanShatter(Target.Statuses)) Skill.Power *= 0.75f / 1.35f;
    const bool bMelee = Skill.EffectTags.HasTag(Skill_Attack_Melee);
    if (bMelee && Target.IncomingMeleeUntil >= View.ElapsedSeconds) Skill.Power *= 0.8f;
    if (!Caster->bPenaltyMeleeOnly || bMelee) Skill.Power *= 1.f - Caster->NextAttackPenalty;
    const FVector Direction = (Source->GetActorLocation() - Target.Unit->GetActorLocation()).GetSafeNormal2D();
    if (Target.BraceUntil >= View.ElapsedSeconds && FVector::DotProduct(Direction, Target.Unit->GetActorForwardVector()) > 0.0) Skill.Power *= 0.8f;
}

void RunWeaponActives::AfterHit(FCombatRoundView& View, AUnitBase* Source, FCombatRoundUnitView& Target, const FCombatRoundSkill& Skill, TArray<FSpreadStatus>* Spread, int32* Relayed)
{
    using namespace RunWeaponActionRules;
    using namespace ProjectACombatTags;
    FCombatRoundUnitView* Caster = View.Units.FindByPredicate([Source](const FCombatRoundUnitView& Entry) { return Entry.Unit == Source; });
    if (!Caster || !IsValid(Target.Unit)
        || !Target.Unit->GetAttributeSet()) return;
    if (Skill.EffectTags.HasTag(Skill_Effect_Damage))
    {
        const bool bMelee = Skill.EffectTags.HasTag(Skill_Attack_Melee);
        Target.LastAttackerId = Caster->UnitId;
        Target.LastDirectHitSeconds = View.ElapsedSeconds;
        Target.StoredDirectLoss = FMath::Min(StoredLossLimit, Target.StoredDirectLoss + FMath::Max(0.f, Target.HP - Target.Unit->GetAttributeSet()->GetHP()));
        if (bMelee)
        {
            Target.LastMeleeHitSeconds = View.ElapsedSeconds;
            Target.IncomingMeleeUntil = -1.f;
        }
        if (bMelee || !Caster->bPenaltyMeleeOnly) Caster->NextAttackPenalty = 0.f;
    }
    if (!Has(Skill, TEXT("Skill.Active"))) return;
    ++Caster->WeaponHitCount;
    if (Caster->SeamSlots.HasTagExact(Skill.DamageWeaponSlot))
    {
        // Each blade counts contacts independently, even when both hands use the same dagger.
        // 양손에 같은 단검을 들어도 손과 대상에 따라 적중 횟수를 독립적으로 계산합니다.
        const FIntPoint Contact(Skill.DamageWeaponSlot == URunEquipmentCatalog::GetWeaponSlot(1) ? 1 : 0, Target.UnitId);
        if (Caster->SeamContacts.RemoveSingleSwap(Contact) == 0) Caster->SeamContacts.Add(Contact);
        else
        {
            if (Target.ArmorWeakenedUntil <= View.ElapsedSeconds) Target.bArmorWeaknessExtended = false;
            Target.ArmorWeakenedUntil = FMath::Max(Target.ArmorWeakenedUntil, View.ElapsedSeconds + 5.f);
        }
    }
    if (Has(Skill, TEXT("Skill.Active.Unpick")) && Target.ArmorWeakenedUntil > View.ElapsedSeconds
        && !Target.bArmorWeaknessExtended)
    {
        Target.ArmorWeakenedUntil += 2.f;
        Target.bArmorWeaknessExtended = true;
    }
    if (Caster->WeaponHitCount == 1) ApplyNearby(View, *Caster, Target, Skill, Spread);
    if (Has(Skill, TEXT("Skill.Trigger.Interrupt"))) Target.bInterruptRequested = Target.ActionPhase == ECombatRoundActionPhase::Casting && !Target.bSkillImpactSettled;
    if (Has(Skill, TEXT("Skill.Active.Slip"))) Caster->IncomingMeleeUntil = Caster->SlipUntil = View.ElapsedSeconds + 2.f;
    if (Has(Skill, TEXT("Skill.Active.Finish")) && !Target.Unit->IsUnitAlive()) Caster->NextApproachUntil = View.ElapsedSeconds + 3.f;
    if (Has(Skill, TEXT("Skill.Active.Solar")))
    {
        if (Caster->WeaponHitCount == 2) Secondary(Skill, Source, *Caster, Skill_Effect_Shield, 16.f);
        if (Caster->WeaponHitCount == 3) Secondary(Skill, Source, *Caster, Skill_Effect_Shield, 8.f);
    }
    if (Has(Skill, TEXT("Skill.Active.Brace"))) Caster->BraceUntil = View.ElapsedSeconds + 3.f;
    if (Has(Skill, TEXT("Skill.Active.Bell"))) Caster->StoredDirectLoss = 0.f;
    if (Has(Skill, TEXT("Skill.Active.Riposte")) || Has(Skill, TEXT("Skill.Active.Cut")))
    {
        Target.NextAttackPenalty = 0.15f;
        Target.bPenaltyMeleeOnly = Has(Skill, TEXT("Skill.Active.Riposte"));
    }
    if (Has(Skill, TEXT("Skill.Active.Rend"))) Consume(Target, Status_Bleeding, 2, 2);
    if (Has(Skill, TEXT("Skill.Active.Lava")) && Caster->Command.TargetUnitId == Target.UnitId) Consume(Target, Status_Burning, 4);
    if (Has(Skill, TEXT("Skill.Active.Shatter")))
    {
#if WITH_DEV_AUTOMATION_TESTS
        const int32 Before = CombatStatusRules::GetValue(Target.Statuses, Status_Chilled);
#endif
        if (CombatStatusRules::ConsumeShatter(Target.Statuses))
        {
#if WITH_DEV_AUTOMATION_TESTS
            ++Target.ConsumedStatuses.FindOrAdd(Mark_Shatter);
            Target.ConsumedStatuses.FindOrAdd(Status_Chilled) += Before - CombatStatusRules::GetValue(Target.Statuses, Status_Chilled);
#endif
            CombatStatusRules::SyncOwnedTags(Target.Unit, Target.Statuses);
        }
    }
    if (Has(Skill, TEXT("Skill.Active.Cover"))) Secondary(Skill, Source, *Caster, Skill_Effect_Shield, 12.f);
    if (Has(Skill, TEXT("Skill.Active.Extract")))
    {
        const int32 Poison = Consume(Target, Status_Poisoned, 4, 2);
        if (Poison < 2) return;
        Secondary(Skill, Source, Target, Skill_Effect_Damage, Poison == 4 ? 18.f : Poison == 3 ? 13.f : 9.f);
        Secondary(Skill, Source, *Caster, Skill_Effect_Heal, Poison == 4 ? 6.f : Poison == 3 ? 4.f : 3.f);
    }
    if (Has(Skill, TEXT("Skill.Active.Bank")))
    {
        const int32 Burn = Consume(Target, Status_Burning, 4);
        if (Burn <= 0) return;
        constexpr float Radius = 200.f;
        Source->MulticastSkillFootprint(FCombatSkillFootprint::MakeCircle(Radius), Target.Unit->GetActorLocation());
        for (FCombatRoundUnitView& Enemy : View.Units)
        {
            if (Enemy.bEnemy == Target.bEnemy && IsLiving(Enemy)
                && Distance(Enemy, Target) <= Radius) Secondary(Skill, Source, Enemy, Skill_Effect_Damage, 6.f + 2.f * Burn);
        }
    }
    const bool bDrain = Has(Skill, TEXT("Skill.Active.Drain"));
    if (!bDrain && !Has(Skill, TEXT("Skill.Active.RelayHeal"))) return;
    if (bDrain && Consume(Target, Status_Poisoned, 5, 5) < 5) return;
    FCombatRoundUnitView* Lowest = nullptr;
    for (FCombatRoundUnitView& Ally : View.Units)
    {
        if (Ally.bEnemy != Caster->bEnemy || Ally.Unit == Target.Unit
            || !IsLiving(Ally)
            || HPFraction(Ally) >= 1.f) continue;
        if (!bDrain && Distance(Ally, Target) > 400.0) continue;
        if (!Lowest || HPFraction(Ally) < HPFraction(*Lowest)) Lowest = &Ally;
    }
    if (!Lowest) return;
    Secondary(Skill, Source, *Lowest, Skill_Effect_Heal, bDrain ? 14.f : 10.f);
    if (Relayed && !bDrain) *Relayed = static_cast<int32>(Lowest - View.Units.GetData());
}
