#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatAIPlanning.h"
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
        || RepeatDelay > 0.f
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

bool ACombatRoundProjectile::CanSidestep(const AUnitBase* Target, FVector Destination, float Duration) const
{
    const FVector Start = GetActorLocation();
    const FVector Flight = (TargetPoint - Start).GetClampedToMaxSize(FlightSpeed * RemainingLifetime);
    const double Seconds = Flight.Size() / FlightSpeed;
    if (Seconds <= KINDA_SMALL_NUMBER || Duration <= KINDA_SMALL_NUMBER) return false;
    const FVector Origin = Target->GetActorLocation();
    const UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
    const FVector Axis = FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight_WithoutHemisphere();
    const auto Clear = [&](FVector From, FVector To)
    {
        FVector Nearest;
        FVector Spine;
        FMath::SegmentDistToSegmentSafe(From, To, -Axis, Axis, Nearest, Spine);
        return FVector::DistSquared(Nearest, Spine) > FMath::Square(Capsule->GetScaledCapsuleRadius() + CollisionRadius);
    };
    // In the moving defender's frame, the projectile follows one segment during the step and one after landing.
    // 이동하는 수비자 기준으로 옆걸음 중과 착지 후의 상대 궤적을 각각 검사합니다.
    const FVector Border = Start + Flight * FMath::Min(1.0, Duration / Seconds) - FMath::Lerp(Origin, Destination, FMath::Min(1.0, Seconds / Duration));
    return Clear(Start - Origin, Border) && (Duration >= Seconds || Clear(Border, Start + Flight - Destination));
}

bool ACombatRoundProjectile::CrossedCapsule(const AUnitBase* Unit, FVector Origin) const
{
    const UCapsuleComponent* Body = Unit->GetCapsuleComponent();
    const FVector Axis = FVector::UpVector * Body->GetScaledCapsuleHalfHeight_WithoutHemisphere();
    FVector Flight;
    FVector Spine;
    FMath::SegmentDistToSegmentSafe(CollisionLaunchPosition, GetActorLocation(), Origin - Axis, Origin + Axis, Flight, Spine);
    return FVector::DistSquared(Flight, Spine) <= FMath::Square(Body->GetScaledCapsuleRadius() + CollisionRadius);
}

AUnitBase* ACombatSkillEffectActor::PredictAreaHit(AUnitBase* Target, const FVector& Position, float Horizon, float& OutTime, bool bLineOnly, bool bInsideOnly) const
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
    const auto& Variant = Definition.Variant;
    if (bInsideOnly && Variant.InnerRadiusCm <= 0.f
        && Variant.Shape != FGameplayTag::RequestGameplayTag(TEXT("Skill.Shape.Slash.Fan"))) return nullptr;
    if (bLineOnly)
    {
        if (Variant.Shape.IsValid() && Variant.Shape != FGameplayTag::RequestGameplayTag(TEXT("Skill.Shape.Slash.Rectangle"))
            && Variant.Shape != FGameplayTag::RequestGameplayTag(TEXT("Skill.Shape.Area.Rectangle"))) return nullptr;
        if (Variant.Shape.IsValid() ? Variant.LengthCm <= Variant.WidthCm : Definition.bEffectSphere || Definition.EffectHalfExtent.X <= Definition.EffectHalfExtent.Y) return nullptr;
    }
    return CoversPosition(Target, Position) ? SourceUnit.Get() : nullptr;
}

bool ACombatSkillEffectActor::TestedPosition(AUnitBase* Target, FVector Position) const
{
    if (!bTestedCollision || !AllowedTargets.Contains(TWeakObjectPtr<AUnitBase>(Target))) return false;
    if (bOnlyTarget && TargetUnit.Get() != Target) return false;
    if (Definition.Variant.TargetLimit > 0 && HitOnceUnits.Num() >= Definition.Variant.TargetLimit) return false;
    return CoversPosition(Target, Position);
}

bool ACombatSkillEffectActor::CoversPosition(AUnitBase* Target, FVector Position) const
{
    const FVector Extent = Definition.EffectHalfExtent;
    const UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
    const float Radius = Capsule->GetScaledCapsuleRadius();
    const float Height = Capsule->GetScaledCapsuleHalfHeight();
    const FVector Local = GetActorQuat().UnrotateVector(Position - StartLocation);
    if (Definition.Variant.Shape.IsValid())
    {
        if (!CombatSkillVariants::Intersects(Definition.Variant, Local, Radius, Height)) return false;
    }
    else if (Definition.bEffectSphere)
    {
        const double Vertical = FMath::Max(0.0, FMath::Abs(Local.Z) - (Height - Radius));
        if (Local.SizeSquared2D() + Vertical * Vertical > FMath::Square(Extent.X + Radius)) return false;
    }
    else if (FMath::Abs(Local.X) > Extent.X + Radius
        || FMath::Abs(Local.Y) > Extent.Y + Radius
        || FMath::Abs(Local.Z) > Extent.Z + Height) return false;
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(GetWorld(), this);
    return !GetWorld()->LineTraceTestByChannel(InitialOcclusionOrigin, Position, ECC_WorldDynamic, Params, CombatCollisionPolicy::WorldResponses());
}

void ACombatRoundCoordinator::WatchAreaEvade(ACombatSkillEffectActor* Effect, int32 Index, int32 CasterId, FVector Origin)
{
    // Keep hits across pulses even when the volume resets its per-pulse exclusion list.
    // 범위 효과의 타격 제외 목록이 매 주기 초기화되어도 이전 피격을 보존합니다.
    const TWeakObjectPtr<AUnitBase> Target = View.Units[Index].Unit.Get();
    const TSharedRef<bool> Hit = MakeShared<bool>(false);
    Effect->OnImpact.AddWeakLambda(this, [Target, Hit](AUnitBase*, AUnitBase* Other, float) { *Hit |= Target.Get() == Other; });
    Effect->OnResolved.AddWeakLambda(this, [this, Index, Target, CasterId, Origin, Hit](ACombatSkillEffectActor* Area)
    {
        if (*Hit || bCleaningUp
            || !Target.IsValid()
            || !Target->IsUnitAlive()
            || !Passives.IsValidIndex(Index)
            || !Area->TestedPosition(Target.Get(), Origin)) return;
        const float Radius = Target->GetCapsuleComponent()->GetScaledCapsuleRadius();
        if (FVector::DistSquared2D(Origin, Target->GetActorLocation()) > FMath::Square(Radius)) Passives[Index].ConfirmEvade(CasterId, false, SimulationTime);
    });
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
    // A cocoon also blocks actions, but it is not a stun.
    // 고치도 행동을 막지만 스턴은 아닙니다.
    if (State.Has("Sleepwalk")
        && ActionBlockedUntil.IsValidIndex(Index)
        && SimulationTime < ActionBlockedUntil[Index]
        && !IsTownSealed(Index)) State.Extra.bStunSeen = true;
    if (State.bMoving)
    {
        FVector Goal = State.Destination;
        if (State.ArcSpeed != 0.f)
        {
            const FVector Radius = Unit->GetActorLocation() - State.ArcCenter;
            // Clip the last step to the arc checked before departure.
            // 마지막 스텝은 출발 전에 검사한 원호의 끝까지만 이동합니다.
            const float ArcSeconds = FMath::Clamp(static_cast<float>(State.MoveEnd - SimulationTime) + StepSeconds, 0.f, StepSeconds);
            Goal = State.ArcCenter + Radius.RotateAngleAxis(State.ArcSpeed * ArcSeconds, FVector::UpVector);
        }
        const bool bDisabled = ActionBlockedUntil.IsValidIndex(Index) && SimulationTime < ActionBlockedUntil[Index];
        const bool bReached = !bDisabled && MoveUnitToward(Index, Goal, State.MotionSpeed, StepSeconds);
        if (bDisabled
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
    // Wait for every sibling, delayed shot and branch of the release, including final blast damage.
    // 마지막 폭발 피해까지 포함해 같은 시전의 동시탄·지연탄·분기탄이 모두 끝나길 기다립니다.
    for (auto It = State.PendingEvades.CreateIterator(); It; ++It)
    {
        const auto& CastState = It.Key();
        if (!CastState->Hits.Contains(Unit) && !CastState->SplashHits.Contains(Unit))
        {
            if (Projectiles.ContainsByPredicate([&CastState](const ACombatRoundProjectile* Shot)
            {
                return IsValid(Shot)
                    && !Shot->HasResolved()
                    && Shot->SharedCast == CastState;
            })) continue;
            State.ConfirmEvade(It.Value(), true, SimulationTime);
        }
        It.RemoveCurrent();
    }
}

bool ACombatRoundCoordinator::TrySleepwalk(int32 Index)
{
    if (!Passives.IsValidIndex(Index) || !View.Units.IsValidIndex(Index)) return false;
    CombatItemPassives::FState& State = Passives[Index];
    if (!State.Extra.bStunSeen) return false;
    State.Extra.bStunSeen = false;
    const CombatItemPassives::FRule* Rule = State.FindEquippedRule("Sleepwalk");
    // Only the first stun counts, so a missing target or a blocked route also spends the one attempt.
    // 첫 스턴만 세므로 대상이 없거나 길이 막혀도 한 번의 기회를 씁니다.
    if (!Rule || !State.Use("Sleepwalk", SimulationTime)) return false;
    if (Rule->Seconds <= KINDA_SMALL_NUMBER || State.Tags.HasTag(RunItemAiTags::MoveHoldPosition)) return false;
    AUnitBase* Unit = View.Units[Index].Unit;
    const int32 Target = FindUnitIndex(State.LastAttackTarget);
    if (!IsValid(Unit)
        || !Unit->IsUnitAlive()
        || !View.Units.IsValidIndex(Target)
        || !IsValid(View.Units[Target].Unit)
        || !View.Units[Target].Unit->IsUnitAlive()) return false;
    const FVector Start = Unit->GetActorLocation();
    const FVector Goal = Start + (Start - View.Units[Target].Unit->GetActorLocation()).GetSafeNormal2D() * Rule->RangeCm;
    if (FVector::DistSquared2D(Start, Goal) < FMath::Square(5.0)) return false;
    const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
    for (const FCombatRoundUnitView& Other : View.Units)
    {
        if (Other.Unit == Unit
            || !IsValid(Other.Unit)
            || !Other.Unit->IsUnitAlive()) continue;
        const float Radius = Other.Unit->GetCapsuleComponent()->GetScaledCapsuleRadius() + Capsule->GetScaledCapsuleRadius();
        if (FMath::PointDistToSegment(Other.Unit->GetActorLocation(), Start, Goal) < Radius - 1.f) return false;
    }
    const FCollisionShape Body = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 1.f, Capsule->GetScaledCapsuleHalfHeight() - 2.f);
    if (GetWorld()->SweepTestByChannel(Start, Goal, FQuat::Identity, ECC_WorldDynamic, Body, CombatCollisionPolicy::WorldQuery(GetWorld(), Unit), CombatCollisionPolicy::WorldResponses())) return false;
    // No threat is watched here, so the move never earns an evade reward, and hits still land while it runs.
    // 위협을 기록하지 않아 회피 보상이 없으며 이동 중에도 공격에 맞습니다.
    State.Destination = Goal;
    State.ArcSpeed = 0.f;
    State.MotionSpeed = Rule->RangeCm / Rule->Seconds;
    State.MoveEnd = SimulationTime + Rule->Seconds;
    State.bRetreating = false;
    State.bMoving = true;
    return true;
}

bool ACombatRoundCoordinator::TryEquipmentMove(int32 Index, const FCombatRoundCommand* Proposed)
{
    if (MiddleEvents.Blocked(Index)) return false;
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
    if (!bCrisis && Rule->Cost > 0 && Inn.BlocksEvade(Index)) return false;
    const float Range = bCrisis ? 200.f : (Rule->Cost > 0 ? Inn.EvadeDistance(Index, Rule->RangeCm) : Rule->RangeCm);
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
    const FCombatRoundUnitView* NearestAlly = Ally;
    if (State.Tags.HasTag(RunItemAiTags::MoveStayNearAlly)
        || (State.Has("Intercept") && State.Tags.HasTag(RunItemAiTags::FilterGuardedAllyAttacker)))
    {
        const int32 Assigned = CombatAIPlanning::FindTacticAlly(View, Index);
        if (Assigned != INDEX_NONE) Ally = &View.Units[Assigned];
    }
    const FVector Toward = ((Target ? Location(Target) : Location(Enemy)) - Start).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Toward);
    const double Distance = Target ? FVector::Dist2D(Start, Location(Target)) : 0.0;
    const auto Has = [&State](FName Name) { return State.Has(Name); };
    // Opening moves and follow-up steps share the equipped motion tag's cooldown.
    // 첫 진입과 공격 후 이동은 장착한 이동기 태그의 재사용 시간을 공유합니다.
    const auto MotionIs = [&State](std::initializer_list<FName> Effects)
    {
        for (FName Effect : Effects) if (State.Motion == RunItemPassives::Effect(Effect)) return true;
        return false;
    };
    const bool bCircle = State.bAfterAttack
        && Last
        && Last->bEnemy != Entry.bEnemy
        && (MotionIs({"Agile", "Walk", "Sprint", "Lark"})
            || (State.bAfterMelee && MotionIs({"Iron", "Carrier", "Stride", "Orbit"}))
            || (State.bAfterShot && MotionIs({"Library", "Bypass", "Mage"})));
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
            Destinations.RemoveAll([&](const FVector& Goal) { return !Shot->CanSidestep(Unit, Goal, Duration); });
            if (Destinations.IsEmpty()) continue;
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
            Caster = Effect->PredictAreaHit(Unit, Start, Horizon, HitTime, Has("Diagonal"), Has("Dive"));
            if (!Caster) continue;
            const FVector Inward = (Effect->GetActorLocation() - Start).GetSafeNormal2D();
            if (Has("Leap"))
            {
                if (!Ally || FVector::Dist2D(Start, Location(Ally)) > Range + 100.f
                    || Effect->PredictAreaHit(Unit, Location(Ally), Horizon, HitTime, false)) continue;
                TowardPoint(Location(Ally), 100.f);
            }
            else if (Has("Dive"))
            {
                const double Offset = FVector::Dist2D(Start, Effect->GetActorLocation());
                Destinations.Add(Start + Inward * FMath::Min(Offset, static_cast<double>(Range)));
                if (Offset < Range) Destinations.Add(Start + Inward * Range);
            }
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
            Destinations.RemoveAll([&](const FVector& Goal)
            {
                for (const ACombatSkillEffectActor* Incoming : ActiveEffects)
                {
                    if (!IsValid(Incoming)) continue;
                    float Time = 0.f;
                    if (Incoming->PredictAreaHit(Unit, Goal, Horizon, Time, false)) return true;
                    if (Duration <= KINDA_SMALL_NUMBER || Time < 0.f
                        || Time >= Duration) continue;
                    const FVector AtImpact = FMath::Lerp(Start, Goal, Time / Duration);
                    if (Incoming->PredictAreaHit(Unit, AtImpact, Horizon, Time, false)) return true;
                }
                return false;
            });
            if (Destinations.IsEmpty()) continue;
            Threat = Effect;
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
            const FActionRuntime& CastAction = Actions[OtherIndex];
            const FCombatRoundSkill* Attack = CastAction.PreparedVariant.IsSet() ? &*CastAction.PreparedVariant : FindSkill(Other.Command.SkillId, Other.UnitId);
            if (!Attack || Attack->Kind != ECombatRoundSkillKind::Melee
                || !CastAction.bMontageStarted || !Attack->bUseEffectCollision
                || !CombatSkillVariants::LocksDirection(*Attack)
                || !Attack->EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Slash)
                || !CombatSkillExecution::IsValidEffectTarget(Other.Unit, Unit, *Attack)) continue;
            // Use the locked slash footprint and the release clock, including a straight slash with zero angle.
            // 각도가 0도인 직선 참격도 방향이 고정된 실제 타격 범위와 시전 시계를 사용해 예측합니다.
            HitTime = (Attack->WindupSeconds - GetCastElapsed(OtherIndex)) * Other.ActionTimeScale + Attack->EffectHitDelaySeconds;
            if (HitTime < 0.f || HitTime > 0.4f) continue;
            const FVector Away = Start - Location(&Other);
            const FQuat Facing = Other.Unit->GetActorQuat();
            const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
            const auto InSlash = [&](const FVector& Offset)
            {
                return CombatSkillVariants::Intersects(Attack->Variant, Facing.UnrotateVector(Offset), Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
            };
            const FVector Step = Away.GetSafeNormal2D() * Range;
            const float Fraction = Duration > KINDA_SMALL_NUMBER ? FMath::Min(1.f, HitTime / Duration) : 1.f;
            if (!InSlash(Away) || InSlash(Away + Step * Fraction)) continue;
            FVector Contact;
            if (Capsule->GetClosestPointOnCollision(Location(&Other), Contact) < 0.f) continue;
            const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(GetWorld(), Other.Unit);
            if (GetWorld()->LineTraceTestByChannel(Location(&Other), Contact, ECC_WorldDynamic, Params, CombatCollisionPolicy::WorldResponses())) continue;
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
    else if (State.bAfterAttack
        && (MotionIs({"Hide", "Crisis"}) || (State.bAfterShot && Has("Kite"))))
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
    else if (bCircle
        || (Has("Backstab")
            && bMelee
            && Target
            && Distance <= Skill->HitRange))
    {
        const FCombatRoundUnitView* Pivot = bCircle ? Last : Target;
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
        if (bCircle) Destinations.Add(Center + Radius.RotateAngleAxis(-Arc, FVector::UpVector));
    }
    else if (Has("Intercept") && Ally)
    {
        const auto Intercept = [&](const FCombatRoundUnitView* Protected)
        {
            const int32 AllyIndex = static_cast<int32>(Protected - View.Units.GetData());
            for (const FCombatRoundUnitView& Other : View.Units)
            {
                if (Other.bEnemy == Entry.bEnemy
                    || !IsValid(Other.Unit)
                    || !Other.Unit->IsUnitAlive()) continue;
                const bool bAttacked = LastAttackerUnitId.IsValidIndex(AllyIndex) && LastAttackerUnitId[AllyIndex] == Other.UnitId;
                if (!bAttacked && Other.Command.TargetUnitId != Protected->UnitId) continue;
                const FVector Midpoint = (Location(&Other) + Location(Protected)) * 0.5;
                if (FVector::Dist2D(Start, Midpoint) <= Range) Destinations.Add(Midpoint);
            }
        };
        Intercept(Ally);
        if (NearestAlly && NearestAlly != Ally) Intercept(NearestAlly);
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
            if (NearestAlly
                && NearestAlly != Ally
                && FVector::Dist2D(Start, Location(NearestAlly)) > 200.f) TowardPoint(Location(NearestAlly), 100.f);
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
    // A voluntary reposition must preserve an already reachable target chosen by the helmet.
    // 투구가 고른 대상이 이미 사거리 안이라면 자발적인 위치 조정으로 사거리를 벗어나지 않습니다.
    if (Target && Skill
        && !bCrisis && !Threat
        && Skill->Approach == ECombatRoundApproach::None
        && Distance <= Skill->HitRange)
    {
        const FVector Aim = Location(Target);
        Destinations.RemoveAll([&](const FVector& Goal) { return FVector::DistSquared2D(Goal, Aim) > FMath::Square(Skill->HitRange); });
    }
    if (Target && State.Tags.HasTag(RunItemAiTags::MoveClearLine))
    {
        Destinations.RemoveAll([&](const FVector& Goal) { return Blocked(Goal, Location(Target), Target); });
    }
    if (Target && State.Tags.HasTag(RunItemAiTags::MoveBackline))
    {
        Destinations.Sort([&](const FVector& A, const FVector& B) { return FVector::DistSquared2D(A, Location(Target)) < FVector::DistSquared2D(B, Location(Target)); });
    }
    else if (Ally
        && State.Tags.HasTag(RunItemAiTags::MoveStayNearAlly)
        && !(NearestAlly != Ally && Has("Intercept")))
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
        const float TravelArc = bCircle && FVector::CrossProduct(Start - Center, Goal - Center).Z < 0.0 ? -Arc : Arc;
        if (TravelArc != 0.f)
        {
            bool bClear = true;
            FVector From = Start;
            for (int32 Step = 1; Step <= 12; ++Step)
            {
                const FVector To = Center + (Start - Center).RotateAngleAxis(TravelArc * Step / 12.f, FVector::UpVector);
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
            const int32 Source = View.Units.IndexOfByPredicate([Caster](const FCombatRoundUnitView& Other) { return Other.Unit == Caster; });
            if (Source != INDEX_NONE && bProjectile)
            {
                ACombatRoundProjectile* Shot = CastChecked<ACombatRoundProjectile>(Threat);
                if (!Shot->SharedCast) Shot->SharedCast = MakeShared<FCombatProjectileCast>();
                const int32 CasterId = View.Units[Source].UnitId;
                Shot->OnResolved.AddWeakLambda(this, [this, Index, Start, CasterId](ACombatRoundProjectile* Resolved)
                {
                    if (bCleaningUp || !Passives.IsValidIndex(Index)) return;
                    AUnitBase* Defender = View.Units[Index].Unit;
                    if (!IsValid(Defender) || !Resolved->CrossedCapsule(Defender, Start)) return;
                    Passives[Index].PendingEvades.Add(Resolved->SharedCast, CasterId);
                });
            }
            else if (Source != INDEX_NONE && Threat == Caster) Actions[Source].Backsteps.Add(Index, Start);
            else if (Source != INDEX_NONE) WatchAreaEvade(CastChecked<ACombatSkillEffectActor>(Threat), Index, View.Units[Source].UnitId, Start);
        }
        if (Duration <= KINDA_SMALL_NUMBER)
        {
            Unit->SetActorLocation(Goal, false, nullptr, ETeleportType::TeleportPhysics);
            Unit->SetRoundMovementVelocity(FVector::ZeroVector);
            if (!bCrisis
                && State.Motion == RunItemPassives::Effect("Blink")
                && !Start.Equals(Unit->GetActorLocation()))
            {
                const FVector Feet = FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
                MulticastEquipmentBlink(Start - Feet, Unit->GetActorLocation() - Feet);
            }
        }
        else
        {
            State.Destination = Goal;
            State.ArcCenter = Center;
            State.ArcSpeed = TravelArc / Duration;
            State.MotionSpeed = (Arc != 0.f ? Range : FVector::Dist2D(Start, Goal)) / Duration;
            State.MoveEnd = SimulationTime + Duration;
            State.bRetreating = bCrisis;
            State.bMoving = true;
            if (!bCrisis
                && (State.Motion == RunItemPassives::Effect("Roll")
                    || State.Motion == RunItemPassives::Effect("MoonRoll"))) MulticastEquipmentRoll(Unit, Duration);
        }
        return true;
    }
    return false;
}
