#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunItemAiRules.h"
#include "Unit/UnitBase.h"

// Predict only visible straight projectiles that can actually hit this unit.
// 실제로 이 유닛을 맞힐 수 있는 직선 투사체만 예측합니다.
AUnitBase* ACombatRoundProjectile::PredictStraightHit(AUnitBase* Target, float Horizon, FVector& OutDirection, float& OutTime) const
{
    if (!bInitialized
        || bResolved
        || bTrackTarget
        || FlightSpeed <= 0.f
        || !IsEligibleTarget(Target)) return nullptr;
    const FVector Start = GetActorLocation();
    const FVector End = Start + (TargetPoint - Start).GetClampedToMaxSize(FlightSpeed * FMath::Min(Horizon, RemainingLifetime));
    const FVector Contact = FMath::ClosestPointOnSegment(Target->GetActorLocation(), Start, End);
    const UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
    if (FVector::Dist2D(Contact, Target->GetActorLocation()) > CollisionRadius + Capsule->GetScaledCapsuleRadius()) return nullptr;
    if (FMath::Abs(Contact.Z - Target->GetActorLocation().Z) > CollisionRadius + Capsule->GetScaledCapsuleHalfHeight()) return nullptr;
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(GetWorld(), this);
    const FCollisionShape Shape = FCollisionShape::MakeSphere(CollisionRadius);
    if (GetWorld()->SweepTestByChannel(Start, Contact, FQuat::Identity, ECC_WorldDynamic, Shape, Params, CombatCollisionPolicy::WorldResponses())) return nullptr;
    OutTime = FVector::Dist(Start, Contact) / FlightSpeed;
    OutDirection = (End - Start).GetSafeNormal2D();
    return SourceUnit.Get();
}

AUnitBase* ACombatSkillEffectActor::PredictAreaHit(AUnitBase* Target, const FVector& Position, float Horizon, float& OutTime, bool bLineOnly) const
{
    if (!bInitialized
        || bResolved
        || bHitWindowStarted
        || !SourceUnit.IsValid()
        || (bOnlyTarget
            && TargetUnit.Get() != Target)
        || !AllowedTargets.Contains(TWeakObjectPtr<AUnitBase>(Target))
        || !CombatSkillExecution::IsValidEffectTarget(SourceUnit.Get(), Target, Definition)) return nullptr;
    OutTime = Definition.EffectHitDelaySeconds - ElapsedSeconds;
    if (OutTime < 0.f || OutTime > Horizon) return nullptr;
    const FVector Extent = Definition.EffectHalfExtent;
    if (bLineOnly
        && (Definition.bEffectSphere
            || Extent.X <= Extent.Y)) return nullptr;
    const UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
    const float Radius = Capsule->GetScaledCapsuleRadius();
    const float Height = Capsule->GetScaledCapsuleHalfHeight();
    const FVector Local = GetActorQuat().UnrotateVector(Position - StartLocation);
    if (Definition.Variant.Shape.IsValid())
    {
        if (!CombatSkillVariants::Intersects(Definition.Variant, Local, Radius, Height)) return nullptr;
    }
    else if (Definition.bEffectSphere)
    {
        if (Local.SizeSquared2D() > FMath::Square(Extent.X + Radius)) return nullptr;
    }
    else if (FMath::Abs(Local.X) > Extent.X + Radius
        || FMath::Abs(Local.Y) > Extent.Y + Radius
        || FMath::Abs(Local.Z) > Extent.Z + Height) return nullptr;
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(GetWorld(), this);
    if (GetWorld()->LineTraceTestByChannel(InitialOcclusionOrigin, Position, ECC_WorldDynamic, Params, CombatCollisionPolicy::WorldResponses())) return nullptr;
    return SourceUnit.Get();
}

void ACombatRoundCoordinator::UpdateEquipment(int32 Index, float StepSeconds)
{
    if (!Passives.IsValidIndex(Index) || !View.Units.IsValidIndex(Index)) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    AUnitBase* Unit = Entry.Unit;
    if (!IsValid(Unit) || !Unit->IsUnitAlive()) return;
    CombatItemPassives::FState& State = Passives[Index];
    CombatItemPassives::Tick(State, Entry, SimulationTime);
    if (!State.Tags.IsEmpty()) UpdateEquipmentAuras(Index);
    if (State.bMoving)
    {
        FVector Goal = State.Destination;
        if (State.ArcSpeed != 0.f)
        {
            const FVector Radius = Unit->GetActorLocation() - State.ArcCenter;
            Goal = State.ArcCenter + Radius.RotateAngleAxis(State.ArcSpeed * StepSeconds, FVector::UpVector);
        }
        const bool bDisabled = ActionBlockedUntil.IsValidIndex(Index) && SimulationTime < ActionBlockedUntil[Index];
        const bool bFrozen = CombatStatusRules::IsActiveThisRound(Entry.Statuses, ProjectACombatTags::Status_Frozen);
        const bool bReached = !bDisabled
            && !bFrozen
            && MoveUnitToward(Index, Goal, State.MotionSpeed, StepSeconds);
        if (bDisabled
            || bFrozen
            || SimulationTime >= State.MoveEnd
            || (bReached
                && State.ArcSpeed == 0.f))
        {
            if (State.LandingAlly != INDEX_NONE)
            {
                const int32 AllyIndex = FindUnitIndex(State.LandingAlly);
                if (bReached && View.Units.IsValidIndex(AllyIndex))
                {
                    CombatItemPassives::Grant(Entry, 20.f);
                    CombatItemPassives::Grant(View.Units[AllyIndex], 20.f, false, Unit);
                }
                State.LandingAlly = INDEX_NONE;
            }
            State.bRetreating = false;
            State.bMoving = false;
            Unit->SetRoundMovementVelocity(FVector::ZeroVector);
        }
    }
    if (State.ThreatCaster != INDEX_NONE && SimulationTime >= State.ThreatTime)
    {
        if (FVector::DistSquared2D(State.ThreatOrigin, Unit->GetActorLocation()) > FMath::Square(Unit->GetCapsuleComponent()->GetScaledCapsuleRadius()))
        {
            State.ConfirmEvade(State.ThreatCaster, State.bProjectileThreat, SimulationTime);
        }
        State.ThreatCaster = INDEX_NONE;
        State.Threat.Reset();
    }
}

bool ACombatRoundCoordinator::TryEquipmentMove(int32 Index, const FCombatRoundCommand* Proposed)
{
    if (!Passives.IsValidIndex(Index) || !View.Units.IsValidIndex(Index)) return false;
    CombatItemPassives::FState& State = Passives[Index];
    if (State.bMoving) return true;
    if (State.bMoved) return false;
    FCombatRoundUnitView& Entry = View.Units[Index];
    AUnitBase* Unit = Entry.Unit;
    if (!IsValid(Unit) || !Unit->IsUnitAlive()) return false;
    const bool bRetreat = State.Tags.HasTag(RunItemAiTags::MoveRetreat);
    const bool bRegroup = State.Tags.HasTag(RunItemAiTags::MoveRegroup);
    const bool bCrisis = !State.bRetreated
        && (bRetreat
            || bRegroup)
        && CombatItemPassives::Fraction(Entry) <= 0.3f;
    const RunItemPassives::FRule* Rule = RunItemPassives::Find(State.Motion);
    if (!bCrisis
        && (!Rule
            || !State.Ready(State.Motion, SimulationTime))) return false;
    const FVector Start = Unit->GetActorLocation();
    const float Range = bCrisis ? 200.f : Rule->RangeCm;
    const float Duration = bCrisis ? 0.4f : Rule->Seconds;
    const FCombatRoundSkill* Skill = Proposed ? FindSkill(Proposed->SkillId, Entry.UnitId) : nullptr;
    const bool bMelee = Skill && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee);
    const bool bShot = Skill && CombatItemPassives::IsShot(*Skill);
    const auto Location = [](const FCombatRoundUnitView* Other) { return Other->Unit->GetActorLocation(); };
    const FCombatRoundUnitView* Target = nullptr;
    const FCombatRoundUnitView* Last = nullptr;
    const FCombatRoundUnitView* Ally = nullptr;
    const FCombatRoundUnitView* Enemy = nullptr;
    for (const FCombatRoundUnitView& Other : View.Units)
    {
        if (!IsValid(Other.Unit)
            || Other.Unit == Unit
            || !Other.Unit->IsUnitAlive()) continue;
        if (Proposed && Other.UnitId == Proposed->TargetUnitId) Target = &Other;
        if (Other.UnitId == State.LastTarget) Last = &Other;
        const FCombatRoundUnitView*& Nearest = Other.bEnemy == Entry.bEnemy ? Ally : Enemy;
        if (!Nearest || FVector::DistSquared2D(Start, Location(&Other)) < FVector::DistSquared2D(Start, Location(Nearest))) Nearest = &Other;
    }
    if (!Enemy) return false;
    const FVector Toward = ((Target ? Location(Target) : Location(Enemy)) - Start).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Toward);
    const double Distance = Target ? FVector::Dist2D(Start, Location(Target)) : 0.0;
    const auto Has = [&State](FName Name) { return State.Has(Name); };
    const auto Blocked = [&](FVector From, FVector To, const FCombatRoundUnitView* Ignore)
    {
        for (const FCombatRoundUnitView& Other : View.Units)
        {
            if (Other.Unit == Unit || &Other == Ignore
                || !IsValid(Other.Unit)
                || !Other.Unit->IsUnitAlive()) continue;
            const float Radius = Other.Unit->GetCapsuleComponent()->GetScaledCapsuleRadius() + Unit->GetCapsuleComponent()->GetScaledCapsuleRadius();
            if (FMath::PointDistToSegment(Other.Unit->GetActorLocation(), From, To) < Radius - 1.f) return true;
        }
        return false;
    };
    TArray<FVector> Destinations;
    const auto TowardPoint = [&](FVector Goal, double Stop)
    {
        const FVector Offset = Goal - Start;
        const double Length = FMath::Clamp(Offset.Size2D() - Stop, 0.0, static_cast<double>(Range));
        Destinations.Add(Start + Offset.GetSafeNormal2D() * Length);
    };
    AUnitBase* Caster = nullptr;
    AActor* Threat = nullptr;
    float HitTime = 0.f;
    bool bProjectile = false;
    float Arc = 0.f;
    FVector Center = FVector::ZeroVector;
    if (bCrisis)
    {
        // A blocked route spends the one crisis attempt without consuming the shoe action.
        // 경로가 막혀도 위기 이동 기회는 한 번만 쓰며 신발 행동은 소모하지 않습니다.
        State.bRetreated = true;
        if (bRegroup && Ally) TowardPoint(Location(Ally), 100.f);
        else Destinations.Add(Start + (Start - Location(Enemy)).GetSafeNormal2D() * Range);
    }
    else if (Has("Sidestep"))
    {
        for (ACombatRoundProjectile* Shot : Projectiles)
        {
            if (!IsValid(Shot)) continue;
            FVector Direction;
            Caster = Shot->PredictStraightHit(Unit, 0.45f, Direction, HitTime);
            if (!Caster) continue;
            const FVector Perpendicular = FVector::CrossProduct(FVector::UpVector, Direction);
            Destinations = {Start + Perpendicular * Range, Start - Perpendicular * Range};
            Threat = Shot;
            bProjectile = true;
            break;
        }
    }
    else if (Has("Blink")
        || Has("Diagonal")
        || Has("Dive")
        || Has("Leap")
        || Has("WallKick"))
    {
        const float Horizon = Has("Blink") ? 0.35f : 0.5f;
        for (ACombatSkillEffectActor* Effect : ActiveEffects)
        {
            if (!IsValid(Effect)) continue;
            Caster = Effect->PredictAreaHit(Unit, Start, Horizon, HitTime, Has("Diagonal"));
            if (!Caster) continue;
            Threat = Effect;
            const FVector Inward = (Effect->GetActorLocation() - Start).GetSafeNormal2D();
            if (Has("Leap") && Ally) TowardPoint(Location(Ally), 100.f);
            else if (Has("Dive")) Destinations.Add(Start + Inward * Range);
            else if (Has("Diagonal"))
            {
                Destinations.Add(Start + (Toward + Side).GetSafeNormal2D() * Range);
                Destinations.Add(Start + (Toward - Side).GetSafeNormal2D() * Range);
            }
            else if (Has("Blink") || Has("WallKick"))
            {
                for (int32 Path = 0; Path < 8; ++Path)
                {
                    const FVector Direction = Toward.RotateAngleAxis(Path * 45.f, FVector::UpVector);
                    if (Has("WallKick") && !GetWorld()->LineTraceTestByChannel(Start, Start - Direction * 120.f, ECC_WorldDynamic,
                        CombatCollisionPolicy::WorldQuery(GetWorld(), Unit), CombatCollisionPolicy::WorldResponses())) continue;
                    Destinations.Add(Start + Direction * Range);
                }
            }
            Destinations.RemoveAll([&](const FVector& Goal) { return Effect->PredictAreaHit(Unit, Goal, Horizon, HitTime, false) != nullptr; });
            break;
        }
    }
    else if (Has("Backstep"))
    {
        for (int32 OtherIndex = 0; OtherIndex < View.Units.Num(); ++OtherIndex)
        {
            const FCombatRoundUnitView& Other = View.Units[OtherIndex];
            if (Other.bEnemy == Entry.bEnemy || !IsValid(Other.Unit)
                || Other.ActionPhase != ECombatRoundActionPhase::Casting
                || !Actions.IsValidIndex(OtherIndex)
                || Actions[OtherIndex].bReleased) continue;
            const FCombatRoundSkill* Attack = FindSkill(Other.Command.SkillId, Other.UnitId);
            if (!Attack || Attack->Kind != ECombatRoundSkillKind::Melee
                || !CombatSkillVariants::LocksDirection(*Attack)
                || Attack->Variant.AngleDegrees <= 0.f) continue;
            HitTime = Actions[OtherIndex].PhaseStarted + Attack->WindupSeconds - SimulationTime;
            if (HitTime < 0.f || HitTime > 0.4f) continue;
            const FVector Away = Start - Location(&Other);
            const FQuat Facing = Other.Unit->GetActorQuat();
            const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
            const auto InFan = [&](const FVector& Offset)
            {
                return CombatSkillVariants::Intersects(Attack->Variant, Facing.UnrotateVector(Offset), Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
            };
            const FVector Step = Away.GetSafeNormal2D() * Range;
            if (!InFan(Away) || InFan(Away + Step)) continue;
            Destinations.Add(Start + Step);
            Caster = Other.Unit;
            Threat = Caster;
            break;
        }
    }
    else if (State.bAfterMelee
        && (Has("Roll")
            || Has("MoonRoll")))
    {
        const FVector Away = (Start - Location(Last ? Last : Enemy)).GetSafeNormal2D();
        const float Angle = Has("MoonRoll") ? 40.f : 0.f;
        Destinations.Add(Start + Away.RotateAngleAxis(Angle, FVector::UpVector) * Range);
        if (Angle != 0.f) Destinations.Add(Start + Away.RotateAngleAxis(-Angle, FVector::UpVector) * Range);
        // A roll always spends its budget, but only a threatened roll can earn a counter.
        // 구르기는 항상 비용을 쓰며 실제 위협이 있어야 반격 기회를 얻습니다.
        for (ACombatSkillEffectActor* Effect : ActiveEffects)
        {
            if (!IsValid(Effect)) continue;
            Caster = Effect->PredictAreaHit(Unit, Start, Duration, HitTime, false);
            if (!Caster) continue;
            Threat = Effect;
            break;
        }
        if (!Caster)
        {
            for (ACombatRoundProjectile* Shot : Projectiles)
            {
                if (!IsValid(Shot)) continue;
                FVector Direction;
                Caster = Shot->PredictStraightHit(Unit, Duration, Direction, HitTime);
                if (!Caster) continue;
                Threat = Shot;
                bProjectile = true;
                break;
            }
        }
    }
    else if (State.bAfterShot && Has("Kite"))
    {
        const FVector Away = Start - Location(Enemy);
        if (Away.Size2D() <= 200.f) Destinations.Add(Start + Away.GetSafeNormal2D() * Range);
    }
    else if (State.bAfterShot
        && Has("Return")
        && State.FirstShot.IsSet())
    {
        if (FVector::Dist2D(Start, State.FirstShot.GetValue()) >= 200.f) TowardPoint(State.FirstShot.GetValue(), 0.f);
    }
    else if (Has("Cover")
        && State.bAfterSupport
        && State.bCoverAlly
        && Last)
    {
        TowardPoint(Location(Last), 100.f);
    }
    else if ((Has("Orbit")
        && State.bAfterMelee
        && Last)
        || (Has("Backstab")
            && bMelee
            && Target
            && Distance <= Skill->HitRange))
    {
        const FCombatRoundUnitView* Pivot = Has("Orbit") ? Last : Target;
        Center = Location(Pivot);
        const FVector Radius = Start - Center;
        if (Has("Backstab"))
        {
            for (const FCombatRoundUnitView& Other : View.Units)
            {
                if (Other.bEnemy != Entry.bEnemy && &Other != Pivot
                    && IsValid(Other.Unit)
                    && Other.Unit->IsUnitAlive()
                    && FVector::DistSquared2D(Location(&Other), Center) <= FMath::Square(300.0)) return false;
            }
        }
        Arc = FMath::Min(180.f, FMath::RadiansToDegrees(Range / FMath::Max(1.f, static_cast<float>(Radius.Size2D()))));
        Destinations.Add(Center + Radius.RotateAngleAxis(Arc, FVector::UpVector));
    }
    else if (Has("Intercept") && Ally)
    {
        const int32 AllyIndex = static_cast<int32>(Ally - View.Units.GetData());
        for (const FCombatRoundUnitView& Other : View.Units)
        {
            if (Other.bEnemy == Entry.bEnemy
                || !IsValid(Other.Unit)
                || !Other.Unit->IsUnitAlive()) continue;
            const bool bAttacked = LastAttackerUnitId.IsValidIndex(AllyIndex) && LastAttackerUnitId[AllyIndex] == Other.UnitId;
            if (!bAttacked && Other.Command.TargetUnitId != Ally->UnitId) continue;
            const FVector Midpoint = (Location(&Other) + Location(Ally)) * 0.5;
            if (FVector::Dist2D(Start, Midpoint) <= Range) Destinations.Add(Midpoint);
        }
    }
    else if (Proposed
        && Target
        && Skill)
    {
        if (Has("Follow")
            && Ally
            && State.LastTarget == INDEX_NONE)
        {
            if (FVector::Dist2D(Start, Location(Ally)) > 200.f) TowardPoint(Location(Ally), 100.f);
        }
        else if (bMelee
            && ((Has("Stride")
                    && State.Approached.IsEmpty()
                    && Distance >= 300.f)
            || (Has("Charge")
                && Distance >= 300.f)
            || (Has("Pursuit")
                && State.bKilled
                && Distance > 200.f))) TowardPoint(Location(Target), Skill->HitRange);
        else if (Has("Assist") && !CombatItemPassives::IsAttack(*Skill)
            && CombatItemPassives::Fraction(*Target) < 1.f
            && Distance > Skill->HitRange) TowardPoint(Location(Target), Skill->HitRange);
        else if ((Has("Bypass") && State.LastTarget == INDEX_NONE)
            || (Has("Jump")
                && bMelee
                && !State.Approached.Contains(Target->UnitId))
            || (Has("ClearLine")
                && bShot))
        {
            if (!Blocked(Start, Location(Target), Target)) return false;
            for (const float Sign : {1.f, -1.f})
            {
                const FVector Goal = Start + (Side * Sign + Toward * (Has("Jump") ? 1.f : 0.f)).GetSafeNormal2D() * Range;
                if (!Blocked(Goal, Location(Target), Target)) Destinations.Add(Goal);
            }
        }
        else if (Has("Reaim") && Skill->Variant.Shape.IsValid())
        {
            const auto Count = [&](FVector From)
            {
                int32 Hits = 0;
                const FQuat Facing = (Location(Target) - From).Rotation().Quaternion();
                for (const FCombatRoundUnitView& Other : View.Units)
                {
                    if (Other.bEnemy == Entry.bEnemy
                        || !IsValid(Other.Unit)
                        || !Other.Unit->IsUnitAlive()) continue;
                    const UCapsuleComponent* Capsule = Other.Unit->GetCapsuleComponent();
                    const FVector Local = Facing.UnrotateVector(Location(&Other) - From);
                    if (CombatSkillVariants::Intersects(Skill->Variant, Local, Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight())) ++Hits;
                }
                return Hits;
            };
            int32 Best = Count(Start);
            for (const float Sign : {1.f, -1.f})
            {
                const FVector Goal = Start + Side * Range * Sign;
                const int32 Hits = Count(Goal);
                if (Hits <= Best) continue;
                Best = Hits;
                Destinations.Insert(Goal, 0);
            }
        }
        else if (bMelee
            && (Has("Flank")
                || Has("Join")))
        {
            bool bNearby = false;
            for (const FCombatRoundUnitView& Other : View.Units)
            {
                if (Other.bEnemy != Entry.bEnemy || Other.Unit == Unit
                    || !IsValid(Other.Unit)
                    || !Other.Unit->IsUnitAlive()) continue;
                if (FVector::Dist2D(Location(&Other), Location(Target)) <= 200.f) bNearby = true;
                if (!Has("Flank") || Other.Command.TargetUnitId != Target->UnitId) continue;
                const FVector Away = (Location(Target) - Location(&Other)).GetSafeNormal2D();
                TowardPoint(Location(Target) + Away * 110.f, 0.f);
            }
            if (Has("Join")
                && !bNearby
                && State.LastTarget != Target->UnitId)
            {
                for (const float Sign : {1.f, -1.f})
                {
                    const FVector Goal = Location(Target) + Side * Sign * 110.f;
                    if (FVector::Dist2D(Start, Goal) <= Range) Destinations.Add(Goal);
                }
            }
        }
    }
    if (Destinations.IsEmpty()) return false;
    if (State.Tags.HasTag(RunItemAiTags::MoveHoldPosition)
        && !bCrisis
        && !Threat) return false;
    if (Target && State.Tags.HasTag(RunItemAiTags::MoveClearLine))
    {
        Destinations.RemoveAll([&](const FVector& Goal) { return Blocked(Goal, Location(Target), Target); });
    }
    if (Target && State.Tags.HasTag(RunItemAiTags::MoveBackline))
    {
        Destinations.Sort([&](const FVector& A, const FVector& B) { return FVector::DistSquared2D(A, Location(Target)) < FVector::DistSquared2D(B, Location(Target)); });
    }
    else if (Ally && State.Tags.HasTag(RunItemAiTags::MoveStayNearAlly))
    {
        Destinations.Sort([&](const FVector& A, const FVector& B) { return FVector::DistSquared2D(A, Location(Ally)) < FVector::DistSquared2D(B, Location(Ally)); });
    }
    else if (State.Tags.HasTag(RunItemAiTags::MoveCounterRange))
    {
        Destinations.Sort([&](const FVector& A, const FVector& B) { return FVector::DistSquared2D(A, Location(Enemy)) < FVector::DistSquared2D(B, Location(Enemy)); });
    }
    else if (State.Tags.HasTag(RunItemAiTags::MoveKite))
    {
        Destinations.Sort([&](const FVector& A, const FVector& B) { return FVector::DistSquared2D(A, Location(Enemy)) > FVector::DistSquared2D(B, Location(Enemy)); });
    }

    // Check the whole route and landing before spending cooldown and evasion points.
    // 내부 쿨타임과 회피 점수를 쓰기 전에 경로 전체와 착지 지점을 확인합니다.
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(GetWorld(), Unit);
    const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
    const FCollisionShape Body = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 1.f, Capsule->GetScaledCapsuleHalfHeight() - 2.f);
    const auto CanTravel = [&](const FVector& From, const FVector& To)
    {
        if (Blocked(From, To, nullptr)) return false;
        return !GetWorld()->SweepTestByChannel(From, To, FQuat::Identity, ECC_WorldDynamic, Body, Params, CombatCollisionPolicy::WorldResponses());
    };
    for (FVector Goal : Destinations)
    {
        Goal.Z = Start.Z;
        if (Goal.ContainsNaN() || FVector::DistSquared2D(Start, Goal) < FMath::Square(5.0)) continue;
        if (Arc != 0.f)
        {
            bool bClear = true;
            FVector From = Start;
            for (int32 Step = 1; Step <= 12; ++Step)
            {
                const FVector To = Center + (Start - Center).RotateAngleAxis(Arc * Step / 12.f, FVector::UpVector);
                if (!CanTravel(From, To))
                {
                    bClear = false;
                    break;
                }
                From = To;
            }
            if (!bClear) continue;
        }
        else if (!CanTravel(Start, Goal)) continue;
        if (!bCrisis && !State.Use(State.Motion, SimulationTime)) return false;
        State.bMoved = true;
        if (!bCrisis && Has("Leap")
            && Ally) State.LandingAlly = Ally->UnitId;
        if (Caster)
        {
            const FCombatRoundUnitView* Source = View.Units.FindByPredicate([Caster](const FCombatRoundUnitView& Other) { return Other.Unit == Caster; });
            State.ThreatCaster = Source ? Source->UnitId : INDEX_NONE;
            State.Threat = Threat;
            State.ThreatOrigin = Start;
            State.bProjectileThreat = bProjectile;
            State.ThreatTime = SimulationTime + HitTime;
        }
        if (Duration <= KINDA_SMALL_NUMBER)
        {
            Unit->SetActorLocation(Goal, false, nullptr, ETeleportType::TeleportPhysics);
            Unit->SetRoundMovementVelocity(FVector::ZeroVector);
            bFormationMoved = true;
        }
        else
        {
            State.Destination = Goal;
            State.ArcCenter = Center;
            State.ArcSpeed = Arc / Duration;
            State.MotionSpeed = (Arc != 0.f ? Range : FVector::Dist2D(Start, Goal)) / Duration;
            State.MoveEnd = SimulationTime + Duration;
            State.bRetreating = bCrisis;
            State.bMoving = true;
        }
        return true;
    }
    return false;
}
