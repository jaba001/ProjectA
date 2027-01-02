#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunItemHitRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

// Secondary hits use the same status protection and GAS damage pipeline without recursively rolling direct-hit effects.
// 추가 적중도 직접 적중을 다시 발동하지 않으면서 같은 상태 방어와 GAS 피해 경로를 거칩니다.
void ACombatRoundCoordinator::ApplyMonsterSplash(const RunItemHitRules::FRule& Rule, int32 Index, int32 Center, float Power)
{
    using RunItemHitRules::EBonus;
    using namespace CombatItemPassives;
    const auto& Wearer = View.Units[Index];
    const FVector Origin = View.Units[Center].Unit->GetActorLocation();
    const FVector Forward = Origin - Wearer.Unit->GetActorLocation();
    const auto Distance = [&](int32 Other) { return FVector::DistSquared2D(Origin, View.Units[Other].Unit->GetActorLocation()); };
    TArray<int32, TInlineAllocator<8>> Nearby;
    for (int32 Other = 0; Other < View.Units.Num(); ++Other)
    {
        const auto& Candidate = View.Units[Other];
        if (Candidate.bEnemy == Wearer.bEnemy
            || (Other == Center && Rule.Bonus != EBonus::Centered)
            || !IsValid(Candidate.Unit) || !Candidate.Unit->IsUnitAlive()
            || (Rule.Radius > 0.f && Distance(Other) > FMath::Square(Rule.Radius))) continue;
        if (Rule.Bonus == EBonus::Behind || Rule.Bonus == EBonus::HalfBehind)
        {
            const FVector To = Candidate.Unit->GetActorLocation() - Origin;
            if (FVector::DotProduct(Forward, To) <= 0.f || FVector::CrossProduct(Forward.GetSafeNormal2D(), To).Size() > 100.0) continue;
        }
        Nearby.Add(Other);
    }
    // Stable ties retain the initial combat order. A side hit can choose one enemy on each side only.
    // 동률은 전투 참가 순서를 유지합니다. 양옆 적중은 왼쪽과 오른쪽에서 각 한 명만 선택합니다.
    Nearby.StableSort([&](int32 Left, int32 Right)
    {
        if (Rule.Bonus == EBonus::Weakest) return View.Units[Left].HP < View.Units[Right].HP;
        if (Rule.Bonus == EBonus::Farthest) return Distance(Left) > Distance(Right);
        return Distance(Left) < Distance(Right);
    });
    const bool bSingle = Rule.Bonus == EBonus::Weakest || Rule.Bonus == EBonus::Farthest;
    const bool bHalf = Rule.Bonus == EBonus::HalfNearby || Rule.Bonus == EBonus::HalfBehind;
    const int32 Limit = bSingle || Rule.Bonus == EBonus::Behind || bHalf ? 1 : Rule.Amount;
    if (Limit > 0 && Nearby.Num() > Limit) Nearby.SetNum(Limit);
    const FVector RightVector(-Forward.Y, Forward.X, 0.0);
    int32 Sides = 0;
    for (const int32 Other : Nearby)
    {
        if (Rule.Bonus == EBonus::Sides)
        {
            const double Side = FVector::DotProduct(RightVector, View.Units[Other].Unit->GetActorLocation() - Origin);
            const int32 Flag = Side > 0.0 ? 1 : 2;
            if (FMath::IsNearlyZero(Side) || (Sides & Flag) != 0) continue;
            Sides |= Flag;
        }
        if (Rule.Status.IsValid())
        {
            const int32 Amount = Rule.Bonus == EBonus::Carry ? CombatStatusRules::GetValue(View.Units[Center].Statuses, Rule.RequiredStatus) : Rule.Value;
            FCombatRoundSkill Carrier;
            Add(Carrier, Rule.Status, Amount);
            LimitStatuses(Passives[Index], Passives[Other], View.Units[Other], Carrier.StatusApplications, SimulationTime);
            ApplyStatusesFromHit(Other, Carrier, Index);
        }
        const float Damage = bSingle ? float(Rule.Amount) : bHalf ? Power * Rule.Amount * 0.01f : Rule.Damage;
        if (Damage > 0.f) ApplyStatusDamage(Other, Wearer.Unit, ProjectACombatTags::Skill_Attack_Magic, Damage, TEXT("장비 폭발"), nullptr, ECombatReportOrigin::Passive);
    }
}

bool ACombatRoundCoordinator::TriggerMonsterRules(RunItemHitRules::EEvent Event, int32 Index, int32 Other, FGameplayTag Status, int32 Value, FCombatRoundSkill* Skill)
{
    using RunItemHitRules::EBonus;
    using RunItemHitRules::ECondition;
    using RunItemHitRules::EEvent;
    using namespace ProjectACombatTags;
    using namespace CombatItemPassives;
    if (!Passives.IsValidIndex(Index) || Passives[Index].HitRules.IsEmpty()
        || !View.Units.IsValidIndex(Index) || !IsValid(View.Units[Index].Unit)
        || !View.Units[Index].Unit->IsUnitAlive()) return false;
    auto& Equipment = Passives[Index];
    auto& Wearer = View.Units[Index];
    bool bBlocked = false;
    for (FHitRuleState& State : Equipment.HitRules)
    {
        for (const auto& Rule : RunItemHitRules::Find(State.Tag))
        {
            if (Rule.Event != Event || State.Spent.Contains(&Rule)
                || (Rule.bAmmo && (!Skill || Skill->AmmoCost <= 0))
                || (!Rule.Skills.IsEmpty() && (!Skill || !Skill->EffectTags.HasAny(Rule.Skills)))) continue;
            if (Rule.RequiredStatus.IsValid() && Event != EEvent::Proximity)
            {
                if (Event == EEvent::EnemyDeath)
                {
                    if (!View.Units.IsValidIndex(Other) || !CombatStatusRules::Has(View.Units[Other].Statuses, Rule.RequiredStatus)) continue;
                }
                else if (Event != EEvent::Move && (Rule.RequiredStatus != Status || (Event == EEvent::SelfStatus && Value < Rule.RequiredValue))) continue;
            }
            if (Rule.Bonus == EBonus::FirstSpeed) State.ApproachBonus = 0.f;
            if (Rule.Bonus == EBonus::MatchSpeed || Rule.Bonus == EBonus::StatusSpeed) State.ActiveSpeed = 0.f;
            int32 Target = Other;
            if (Event == EEvent::Proximity)
            {
                double Best = FMath::Square(Rule.Radius);
                for (int32 Enemy = 0; Enemy < View.Units.Num(); ++Enemy)
                {
                    const auto& Candidate = View.Units[Enemy];
                    if (Candidate.bEnemy == Wearer.bEnemy || !IsValid(Candidate.Unit)
                        || !Candidate.Unit->IsUnitAlive()
                        || (Rule.RequiredStatus.IsValid() && !CombatStatusRules::Has(Candidate.Statuses, Rule.RequiredStatus))) continue;
                    const double Range = FVector::DistSquared2D(Candidate.Unit->GetActorLocation(), Wearer.Unit->GetActorLocation());
                    if (Range > Best || (Range == Best && Target != INDEX_NONE)) continue;
                    Best = Range;
                    Target = Enemy;
                }
                const bool bPresent = Target != INDEX_NONE;
                const bool bApproached = bPresent && !State.bInRange;
                State.bInRange = bPresent;
                if (!bApproached) continue;
            }
            if (!Passives.IsValidIndex(Target)) Target = Index;
            auto& Recipient = View.Units[Target];
            switch (Rule.Condition)
            {
            case ECondition::SingleHit:
                if (Equipment.Contacts.Num() != 1) continue;
                break;
            case ECondition::MultiHit:
                if (Equipment.Contacts.Num() < 2) continue;
                break;
            case ECondition::AreaMany:
            case ECondition::AreaSingle:
                if (!Skill || !Skill->EffectTags.HasTag(Skill_Shape_Area)
                    || Equipment.Contacts.IsEmpty() || (Equipment.Contacts.Num() == 1) != (Rule.Condition == ECondition::AreaSingle)) continue;
                break;
            case ECondition::TripleHit:
                if (Event == EEvent::Cast)
                {
                    int32 Hits = 0;
                    if (!Skill || Target == Index) continue;
                    CombatSkillVariants::MeetsTargetRule(View, Index, Target, *Skill, &Hits);
                    if (Hits < 3) continue;
                }
                else if (Equipment.Contacts.Num() < 3) continue;
                break;
            case ECondition::BurnDeath:
                if (!Passives[Target].bDeathByBurn) continue;
                break;
            case ECondition::FirstFlight:
                if (!Equipment.bFirstWalk || Wearer.ActionPhase != ECombatRoundActionPhase::Approaching) continue;
                break;
            case ECondition::MagicShot:
                if (!Skill || Skill->Kind != ECombatRoundSkillKind::Projectile) continue;
                break;
            case ECondition::LineWalk:
                if (Equipment.LastStraight < Rule.RequiredValue * 100.f || Equipment.LastWalk > Equipment.LastStraight + 10.f) continue;
                Equipment.LastStraight = 0.f;
                break;
            case ECondition::CastKill:
                if (!Equipment.bCastKilled) continue;
                break;
            case ECondition::TaggedChill:
                if (State.LastMarkedCast != Equipment.AttackCount) continue;
                break;
            case ECondition::ReplayClock:
                if (SimulationTime < Rule.RequiredValue || State.ReadyTime > SimulationTime) continue;
                State.ReadyTime = (FMath::FloorToInt(SimulationTime / Rule.RequiredValue) + 1) * Rule.RequiredValue;
                break;
            case ECondition::HasShield:
                if (!Equipment.Extra.bShield) continue;
                break;
            case ECondition::OwnerStatus:
                if (!CombatStatusRules::Has(Wearer.Statuses, Rule.RequiredStatus)) continue;
                break;
            case ECondition::FirstMove:
                if (!Equipment.bFirstWalk) continue;
                break;
            case ECondition::Still:
                if (SimulationTime - FMath::Max(Equipment.StillSince, State.StillUsedAt) < Rule.RequiredValue) continue;
                State.StillUsedAt = SimulationTime;
                break;
            case ECondition::CoWalk:
                if (!View.Units.ContainsByPredicate([&Wearer](const auto& Ally)
                {
                    return Ally.bEnemy == Wearer.bEnemy && Ally.UnitId != Wearer.UnitId
                        && IsValid(Ally.Unit) && Ally.Unit->IsUnitAlive() && Wearer.Command.TargetUnitId != INDEX_NONE
                        && Wearer.Command.TargetUnitId == Ally.Command.TargetUnitId;
                })) continue;
                break;
            case ECondition::Beside:
                if (Event == EEvent::TeamHurt)
                {
                    if (FVector::Dist2D(Wearer.Unit->GetActorLocation(), Recipient.Unit->GetActorLocation()) > 200.f) continue;
                }
                else if (FindAdjacentUnit(Index, 200.f) == INDEX_NONE) continue;
                break;
            case ECondition::Travel:
                if (FMath::Max(State.Travel, Equipment.Walked) < Rule.RequiredValue * 100.f) continue;
                break;
            case ECondition::TravelTotal:
                if (Equipment.WalkTotal - State.WalkThreshold < Rule.RequiredValue * 100.f) continue;
                break;
            case ECondition::Chase:
                if (Equipment.Walked < Rule.RequiredValue * 100.f || State.bInCast) continue;
                State.bInCast = true;
                break;
            case ECondition::Marked:
                if (State.MarkedId != Recipient.UnitId) continue;
                break;
            case ECondition::Near:
                if (Target == Index || !IsValid(Recipient.Unit)
                    || FVector::Dist2D(Wearer.Unit->GetActorLocation(), Recipient.Unit->GetActorLocation()) > Rule.RequiredValue * 100.0) continue;
                break;
            case ECondition::Far:
                if (Target == Index || !IsValid(Recipient.Unit)
                    || FVector::Dist2D(Wearer.Unit->GetActorLocation(), Recipient.Unit->GetActorLocation()) < Rule.RequiredValue * 100.0) continue;
                break;
            case ECondition::FarPoint:
                if (!Skill || Skill->Kind != ECombatRoundSkillKind::GroundAttack
                    || !Actions.IsValidIndex(Index) || FVector::Dist2D(Wearer.Unit->GetActorLocation(), Actions[Index].AimLocation) < Rule.RequiredValue * 100.0) continue;
                break;
            case ECondition::EmptyHand:
                if (!Wearer.Unit->CharacterEquipment || Wearer.Unit->CharacterEquipment->GetEquipment().ContainsByPredicate([](const auto& Item)
                {
                    return Item.SlotTag == URunEquipmentCatalog::GetWeaponSlot(1);
                })) continue;
                break;
            case ECondition::ClosestAlly:
                if (Target != FindAdjacentUnit(Index, MAX_flt)) continue;
                break;
            case ECondition::DoubleInflict:
                if (State.CastTargets.Contains(Recipient.UnitId)) continue;
                State.CastTargets.Add(Recipient.UnitId);
                if (State.CastTargets.Num() != 2) continue;
                break;
            case ECondition::AllyHeal:
            case ECondition::OtherShield:
                if (!Skill || Target == Index
                    || !Skill->EffectTags.HasTag(Rule.Condition == ECondition::AllyHeal ? Skill_Effect_Heal.GetTag() : Skill_Effect_Shield.GetTag())) continue;
                break;
            case ECondition::RemainingAmmo:
                if (Equipment.CastAmmo > Rule.RequiredValue) continue;
                break;
            case ECondition::BurnWalk:
                if (!CombatStatusRules::Has(Recipient.Statuses, Status_Burning) || Equipment.Walked < Rule.RequiredValue * 100.f
                    || State.bInCast) continue;
                State.bInCast = true;
                break;
            case ECondition::WalkGround:
                if (!Skill || Skill->Kind != ECombatRoundSkillKind::GroundAttack
                    || State.Travel < Rule.RequiredValue * 100.f) continue;
                break;
            case ECondition::Ground:
                if (!Skill || Skill->Kind != ECombatRoundSkillKind::GroundAttack) continue;
                break;
            case ECondition::StationaryGround:
                if (!Skill || Skill->Kind != ECombatRoundSkillKind::GroundAttack
                    || Equipment.AttackCount != 1 || State.Travel > 0.f) continue;
                break;
            case ECondition::Primed:
                if (!State.bPrimed) continue;
                break;
            case ECondition::Offense:
                if (!Skill || !IsAttack(*Skill)) continue;
                break;
            case ECondition::OwnerShield:
                if (!Wearer.Unit->GetAttributeSet() || Wearer.Unit->GetAttributeSet()->GetShield() <= 0.f) continue;
                break;
            case ECondition::SupportShield:
                if (!Skill || !Skill->EffectTags.HasTag(Skill_Effect_Shield)) continue;
                break;
            case ECondition::FirstTravel:
                if (!Equipment.bFirstWalk || Equipment.Walked < Rule.RequiredValue * 100.f) continue;
                break;
            case ECondition::Solo:
                if (FindAdjacentUnit(Index, MAX_flt) != INDEX_NONE) continue;
                break;
            case ECondition::Quiet:
                if (SimulationTime - Equipment.LastDamageAt < Rule.RequiredValue || SimulationTime < State.ReadyTime) continue;
                State.ReadyTime = SimulationTime + Rule.RequiredValue;
                break;
            case ECondition::FireOrCold:
                if (Status != Status_Burning && Status != Status_Chilled) continue;
                break;
            case ECondition::FrostFire:
                if ((Status != Status_Burning && Status != Status_Chilled)
                    || Target == Index || Recipient.bEnemy == Wearer.bEnemy
                    || !CombatStatusRules::Has(Recipient.Statuses, Status_Burning)
                    || !CombatStatusRules::Has(Recipient.Statuses, Status_Chilled)) continue;
                break;
            default: break;
            }
            if ((Event == EEvent::Support && Rule.Bonus == EBonus::Aid) || Rule.Timing == RunItemHitRules::ETiming::OncePerCast)
            {
                if (Equipment.CastRules.Contains(&Rule)) continue;
                Equipment.CastRules.Add(&Rule);
            }
            const int32 Count = ++State.TriggerCounts.FindOrAdd(&Rule);
            if (Count % Rule.Period != Rule.Phase) continue;
            // Spend first so that reflecting into another ward cannot trigger an unbounded chain.
            // 다른 반사 장비와 반복 발동하지 않도록 횟수를 먼저 소모합니다.
            ApplyBonus(Rule, Equipment, State, Wearer, Recipient);
            if (Event == EEvent::Settle)
            {
                SettleMonsterAttack(Index, Rule, State);
                continue;
            }
            FGameplayTag Applied = Rule.Status;
            int32 Strength = Rule.Value;
            switch (Rule.Bonus)
            {
            case EBonus::BlockStatus: bBlocked = true; break;
            case EBonus::BlockWard:
                bBlocked = true;
                Grant(Wearer, Rule.Amount);
                break;
            case EBonus::StatusGuard: Equipment.StatusGuardUntil = SimulationTime + Rule.Amount; break;
            case EBonus::KillPierce: Equipment.bKillPierce = true; break;
            case EBonus::Split:
                Equipment.BranchDistance = Rule.Radius;
                Equipment.SplitPower = Rule.Amount * 0.01f;
                break;
            case EBonus::FireBranch: Equipment.FireBranchPower = Rule.Amount * 0.01f; break;
            case EBonus::ExtraShot: Equipment.SupportShot = Rule.Amount * 0.01f; break;
            case EBonus::ReplayShot: Equipment.ReplayPower = Rule.Amount * 0.01f; break;
            case EBonus::Leap: MoveMonsterGear(Index, Target, Rule.Amount, 0); break;
            case EBonus::DistanceDamage:
                if (Value >= 100) ApplyStatusDamage(Target, Wearer.Unit, Skill_Element_Physical, Rule.Amount * (Value / 100), TEXT("밀려난 피해"), nullptr, ECombatReportOrigin::Passive);
                break;
            case EBonus::Rear:
                Equipment.bRear = true;
                Equipment.RearScale = Rule.Amount * 0.01f;
                break;
            case EBonus::Circle:
                if (Skill) Skill->Variant.AngleDegrees = 360.f;
                break;
            case EBonus::RangeScale:
                if (Skill)
                {
                    Skill->HitRange *= 1.f + Rule.Amount * 0.01f;
                    Skill->Variant.LengthCm *= 1.f + Rule.Amount * 0.01f;
                    Skill->Variant.WidthCm *= 1.f + Rule.Amount * 0.01f;
                }
                break;
            case EBonus::RestoreWard:
                if (SimulationTime >= 3.0 && Equipment.CapturedShield < 0.f) Equipment.CapturedShield = Wearer.Unit->GetAttributeSet()->GetShield();
                if (SimulationTime >= 6.0)
                {
                    State.Spent.Add(&Rule);
                    Grant(Wearer, FMath::Min(float(Rule.Amount), Equipment.CapturedShield - Wearer.Unit->GetAttributeSet()->GetShield()));
                }
                break;
            case EBonus::Trail:
            case EBonus::Embers:
                if (Skill) ResolveMonsterStrike(Index, Target, Rule, *Skill);
                continue;
            case EBonus::TargetDiscount:
                Equipment.DiscountTarget = Recipient.UnitId;
                Equipment.TargetDiscount = Rule.Amount;
                break;
            case EBonus::ExtraDamage:
                ApplyStatusDamage(Target, Wearer.Unit, Skill_Element_Physical, Rule.Amount, TEXT("장비 추가 피해"), nullptr, ECombatReportOrigin::Passive);
                break;
            case EBonus::RememberBurn:
                State.StoredPower = Value;
                bBlocked = true;
                break;
            case EBonus::TimedGuard: State.ReadyTime = SimulationTime + Rule.Amount; break;
            case EBonus::MatchSpeed:
            case EBonus::StatusSpeed:
                State.ActiveSpeed = Rule.Amount * 0.01f;
                break;
            case EBonus::ShortSpeed:
                State.ActiveSpeed = Rule.Amount * 0.01f;
                State.SpeedUntilWalk = Equipment.WalkTotal + 200.f;
                break;
            case EBonus::Widen:
                if (Skill) Skill->Variant.AngleDegrees = FMath::Min(360.f, Skill->Variant.AngleDegrees + Rule.Amount);
                break;
            case EBonus::WiderNet:
                if (Skill) Skill->Variant.WidthCm += Rule.Amount;
                break;
            case EBonus::FasterBolt:
                if (Skill) Skill->ProjectileSpeed *= 1.f + Rule.Amount * 0.01f;
                break;
            case EBonus::LargerRadius:
                if (Skill)
                {
                    Skill->Variant.LengthCm += Rule.Amount;
                    Skill->EffectHalfExtent.X += Rule.Amount;
                    Skill->EffectHalfExtent.Y += Rule.Amount;
                }
                break;
            case EBonus::Stretch:
                if (Skill)
                {
                    Skill->HitRange += State.StoredPower;
                    Skill->Variant.LengthCm += State.StoredPower;
                    State.StoredPower = 0.f;
                }
                break;
            case EBonus::PushNearest:
            {
                int32 Best = INDEX_NONE;
                double Closest = MAX_dbl;
                for (int32 Enemy = 0; Enemy < View.Units.Num(); ++Enemy)
                {
                    const auto& OtherUnit = View.Units[Enemy];
                    if (OtherUnit.bEnemy == Wearer.bEnemy || !IsValid(OtherUnit.Unit)
                        || !OtherUnit.Unit->IsUnitAlive()) continue;
                    const double Distance = FVector::DistSquared2D(OtherUnit.Unit->GetActorLocation(), Wearer.Unit->GetActorLocation());
                    if (Distance >= Closest) continue;
                    Closest = Distance;
                    Best = Enemy;
                }
                if (Best != INDEX_NONE) StartKnockback(Best, Wearer.Unit, Rule.Amount);
                break;
            }
            case EBonus::TwinNear:
            case EBonus::NearShield:
            {
                const int32 Ally = FindAdjacentUnit(Index, Rule.Bonus == EBonus::TwinNear ? 200.f : MAX_flt);
                if (Ally == INDEX_NONE) continue;
                Grant(View.Units[Ally], Rule.Amount, false, Wearer.Unit);
                if (Rule.Bonus == EBonus::TwinNear) Grant(Wearer, Rule.Amount);
                break;
            }
            case EBonus::PartyHeal:
                for (auto& Ally : View.Units)
                {
                    if (Ally.bEnemy == Wearer.bEnemy) Grant(Ally, Rule.Amount, true, Wearer.Unit);
                }
                break;
            case EBonus::StopBleed:
            case EBonus::CoolOff:
            {
                const FGameplayTag Removed = Rule.Bonus == EBonus::StopBleed ? Status_Bleeding.GetTag() : Status_Burning.GetTag();
                const int32 Left = CombatStatusRules::GetValue(Wearer.Statuses, Removed) - (Rule.Bonus == EBonus::StopBleed ? 2 : Rule.Amount);
                const auto Shares = CombatStatusRules::GetShares(Wearer.Statuses, Removed);
                CombatStatusRules::Remove(Wearer.Statuses, Removed);
                if (Left > 0) CombatStatusRules::KeepValueStatus(Wearer.Statuses, Removed, Left, StatusTuning, Shares);
                CombatStatusRules::SyncOwnedTags(Wearer.Unit, Wearer.Statuses);
                if (Rule.Bonus == EBonus::StopBleed) Grant(Wearer, Rule.Amount, true);
                break;
            }
            case EBonus::WardCharge:
                if (Wearer.Unit->GetAttributeSet()) Equipment.ChargeCredit += FMath::Min(float(Rule.Amount), FMath::FloorToFloat(Wearer.Unit->GetAttributeSet()->GetShield() / 10.f) * 10.f) * 0.01f;
                break;
            case EBonus::Reach:
                if (Skill)
                {
                    Skill->HitRange += Rule.Amount;
                    Skill->Variant.LengthCm += Rule.Amount;
                }
                break;
            case EBonus::Grow:
                if (Skill)
                {
                    Skill->Variant.LengthCm *= 1.f + Rule.Amount * 0.01f;
                    Skill->EffectHalfExtent.X *= 1.f + Rule.Amount * 0.01f;
                    Skill->EffectHalfExtent.Y *= 1.f + Rule.Amount * 0.01f;
                }
                break;
            case EBonus::GroundCharge:
                Equipment.GroundCharge = Rule.Amount * 0.01f;
                break;
            case EBonus::WardShare:
            {
                const int32 Ally = FindAdjacentUnit(Index, MAX_flt);
                if (Skill && Ally != INDEX_NONE) Grant(View.Units[Ally], Skill->Power * Rule.Amount * 0.01f, false, Wearer.Unit);
                break;
            }
            case EBonus::AllyCounter:
            {
                auto& Counter = Passives[Target].CounterEffects.FindOrAdd(Wearer.UnitId);
                Counter.Status = Rule.Status;
                Counter.Value = Rule.Value;
                continue;
            }
            case EBonus::CopyShield: Grant(Wearer, FMath::Min(Rule.Amount, Value)); break;
            case EBonus::CopyHeal: Grant(Wearer, Value * Rule.Amount * 0.01f, true); break;
            case EBonus::TagEnemy: State.Tracked.Add(Value); break;
            case EBonus::TwinShield:
                Grant(Wearer, Rule.Amount);
                Grant(Recipient, Rule.Amount, false, Wearer.Unit);
                break;
            case EBonus::Amplify:
                CombatStatusRules::AddValueStatus(Recipient.Statuses, Applied, Strength, StatusTuning, Wearer.UnitId);
                continue;
            case EBonus::FirstStatus:
                if (Value >= Rule.RequiredValue) ApplyStatusDamage(Target, Wearer.Unit, Skill_Attack_Magic, Rule.Amount, TEXT("장비 추가 피해"), nullptr, ECombatReportOrigin::Passive);
                break;
            case EBonus::Carry:
            case EBonus::DeathSplash:
                ApplyMonsterSplash(Rule, Index, Target);
                continue;
            case EBonus::AllyHeal:
            {
                int32 Lowest = INDEX_NONE;
                for (int32 Ally = 0; Ally < View.Units.Num(); ++Ally)
                {
                    const auto& Member = View.Units[Ally];
                    if (Ally == Index || Member.bEnemy != Wearer.bEnemy
                        || !IsValid(Member.Unit) || !Member.Unit->IsUnitAlive()) continue;
                    if (Lowest == INDEX_NONE || Fraction(Member) < Fraction(View.Units[Lowest])) Lowest = Ally;
                }
                if (Lowest != INDEX_NONE) Grant(View.Units[Lowest], Rule.Amount, true, Wearer.Unit);
                break;
            }
            case EBonus::BlockBoost:
                bBlocked = true;
                Equipment.NextDamage += Rule.Amount;
                break;
            case EBonus::BlockCharge:
                bBlocked = true;
                Equipment.MeleeCharge += Rule.Amount * 0.01f;
                break;
            case EBonus::BlockPrime:
                bBlocked = true;
                State.bPrimed = true;
                break;
            case EBonus::MeleeStore:
                Equipment.MeleePower += Rule.Amount * Value;
                break;
            case EBonus::Convert:
                bBlocked = true;
                Target = Index;
                Grant(Wearer, Rule.Amount);
                break;
            case EBonus::Mirror:
                Applied = Status;
                Strength = Value;
                bBlocked = true;
                break;
            case EBonus::ReturnStatus:
                bBlocked = true;
                break;
            case EBonus::DetoxShield:
                Grant(Wearer, Rule.Amount * CombatStatusRules::GetValue(Wearer.Statuses, Rule.RequiredStatus));
                Remove(Wearer, Rule.RequiredStatus);
                break;
            case EBonus::GroupShield:
                for (auto& Ally : View.Units)
                {
                    if (Ally.bEnemy == Wearer.bEnemy && IsValid(Ally.Unit)
                        && Ally.Unit->IsUnitAlive()) Grant(Ally, Rule.Amount, false, Wearer.Unit);
                }
                break;
            case EBonus::FirstSpeed:
                if (Equipment.bFirstWalk) State.ApproachBonus = Rule.Amount * 0.01f;
                break;
            case EBonus::ThirdShield:
                Grant(Wearer, Rule.Amount * (Count == 3 ? 2.f : 1.f));
                break;
            case EBonus::Pierce:
                if (Skill) Skill->Variant.PierceCount += Rule.Amount;
                break;
            case EBonus::Narrow:
                if (Skill) Skill->Variant.AngleDegrees = FMath::Max(1.f, Skill->Variant.AngleDegrees - Rule.Amount);
                break;
            case EBonus::SupportBoost:
                if (Skill) Skill->Power += Rule.Amount;
                break;
            case EBonus::Aid:
                Grant(Recipient, Rule.Amount, true, Wearer.Unit);
                break;
            case EBonus::Splash:
            case EBonus::Farthest:
                ApplyMonsterSplash(Rule, Index, Index);
                continue;
            default: break;
            }
            if (Applied.IsValid() && IsValid(View.Units[Target].Unit)
                && View.Units[Target].Unit->IsUnitAlive())
            {
                FCombatRoundSkill Carrier;
                Add(Carrier, Applied, Strength);
                LimitStatuses(Equipment, Passives[Target], View.Units[Target], Carrier.StatusApplications, SimulationTime);
                ApplyStatusesFromHit(Target, Carrier, Index);
            }
        }
    }
    return bBlocked;
}

void ACombatRoundCoordinator::UpdateMonsterRules(int32 Index)
{
    using RunItemHitRules::EEvent;
    auto& State = Passives[Index];
    if (!State.bTimedRules) return;
    const bool bControlled = ActionBlockedUntil.IsValidIndex(Index) && ActionBlockedUntil[Index] > SimulationTime;
    if (State.bRuleStunned && !bControlled) TriggerMonsterRules(EEvent::Recover, Index);
    if (!bControlled) State.bRuleStunned = false;
    TriggerMonsterRules(EEvent::Proximity, Index);
    TriggerMonsterRules(EEvent::Idle, Index);
    for (auto& Rule : State.HitRules)
    {
        if (Rule.Heals <= 0 || Rule.NextHeal > SimulationTime) continue;
        --Rule.Heals;
        Rule.NextHeal += 1.0;
        CombatItemPassives::Grant(View.Units[Index], Rule.HealAmount, true);
    }
}

// Track distances only for equipment that reads the direction of an actual walking step.
// 실제 보행 방향을 사용하는 장비만 이동 거리를 기록합니다.
void ACombatRoundCoordinator::TrackMonsterWalk(int32 Index, FVector From, FVector To)
{
    auto& Walker = Passives[Index];
    const auto& Entry = View.Units[Index];
    if (Walker.bTracksWalk)
    {
        for (auto& Rule : Walker.HitRules)
        {
            if (Rule.bInCast || (Rule.ApproachedTarget == Entry.Command.TargetUnitId && Walker.Walked > FVector::Dist2D(From, To) + 0.01f)) continue;
            Rule.Approaches = Rule.ApproachedTarget == Entry.Command.TargetUnitId ? Rule.Approaches + 1 : 1;
            Rule.ApproachedTarget = Entry.Command.TargetUnitId;
        }
    }
    if (Walker.bTracksSide && Walker.AttackCount > 0)
    {
        const int32 Other = FindUnitIndex(Entry.Command.TargetUnitId);
        if (View.Units.IsValidIndex(Other) && IsValid(View.Units[Other].Unit))
        {
            const FVector Forward = (View.Units[Other].Unit->GetActorLocation() - From).GetSafeNormal2D();
            Walker.SideTravel += FMath::Abs(FVector::DotProduct(To - From, FVector(-Forward.Y, Forward.X, 0.0)));
        }
    }
    for (int32 Other = 0; Other < Passives.Num(); ++Other)
    {
        if (!Passives[Other].bTracksEscape || Entry.bEnemy == View.Units[Other].bEnemy
            || !IsValid(View.Units[Other].Unit)) continue;
        const FVector Origin = View.Units[Other].Unit->GetActorLocation();
        auto& Travel = Passives[Other].EscapeTravel.FindOrAdd(Entry.UnitId);
        Travel = FMath::Max(0.f, Travel + float(FVector::Dist2D(To, Origin) - FVector::Dist2D(From, Origin)));
    }
}

void ACombatRoundCoordinator::ReadMonsterHit(int32 Index, int32 SourceIndex, const FCombatRoundSkill& Hit)
{
    auto& Attack = Passives[SourceIndex];
    auto& Defense = Passives[Index];
    const auto& Source = View.Units[SourceIndex];
    const auto& Target = View.Units[Index];
    const FVector Origin = Source.Unit->GetActorLocation();
    const FVector End = Target.Unit->GetActorLocation();
    Attack.bOtherPulled = Defense.LastPuller != INDEX_NONE;
    Attack.bMyPull = Defense.LastPuller == Source.UnitId;
    Defense.bOtherWalking = Attack.Walked > 0.f;
    Defense.bDoubleContact = Attack.Contacts.FindRef(Target.UnitId) == 1
        && (Hit.MeleeStrikes.Num() == 2 || Hit.Variant.bRepeatShot);
    if (Attack.bTracksParty)
    {
        Attack.bAllyBeside = FindAdjacentUnit(SourceIndex, 200.f) != INDEX_NONE;
        Attack.Partner = INDEX_NONE;
        Attack.PartnerTime = -1.0;
        for (int32 Other = 0; Other < Passives.Num(); ++Other)
        {
            const auto& Ally = View.Units[Other];
            if (Other == SourceIndex || Source.bEnemy != Ally.bEnemy
                || !IsValid(Ally.Unit) || !Ally.Unit->IsUnitAlive()) continue;
            const double* Previous = Passives[Other].AttackTimes.Find(Target.UnitId);
            if (Previous && *Previous > Attack.PartnerTime)
            {
                Attack.PartnerTime = *Previous;
                Attack.Partner = Other;
            }
        }
    }
    if (!Attack.bTracksAngles) return;
    const FVector Aim = Actions.IsValidIndex(SourceIndex) ? Actions[SourceIndex].AimLocation : End;
    const FVector Facing = (Aim - Origin).GetSafeNormal2D();
    const auto Angle = [&](const FVector& Point)
    {
        const double Dot = FVector::DotProduct(Facing, (Point - Origin).GetSafeNormal2D());
        return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.0, 1.0)));
    };
    Attack.FacingAngle = Angle(End);
    Attack.bClosestOnAxis = Attack.FacingAngle <= Hit.Variant.AngleDegrees * 0.25f;
    Attack.bFarthestInArea = true;
    const double TargetRange = FVector::DistSquared2D(Origin, End);
    for (const auto& Candidate : View.Units)
    {
        if (Candidate.UnitId == Target.UnitId || Candidate.bEnemy != Target.bEnemy
            || !IsValid(Candidate.Unit) || !Candidate.Unit->IsUnitAlive()) continue;
        const FVector Point = Candidate.Unit->GetActorLocation();
        const double Range = FVector::DistSquared2D(Point, Origin);
        if (Range < TargetRange && Angle(Point) <= Hit.Variant.AngleDegrees * 0.25f) Attack.bClosestOnAxis = false;
        if (Range > TargetRange && FVector::Dist2D(Point, Aim) <= Hit.Variant.LengthCm) Attack.bFarthestInArea = false;
    }
}
