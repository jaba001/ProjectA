#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Library/CombatBodySpacing.h"
#include "Components/CapsuleComponent.h"
#include "Unit/UnitBase.h"

namespace
{
    // Distance between the rings tried outward from the target once the nearest one is full.
    // 가장 안쪽 고리가 가득 찼을 때 바깥으로 시도하는 고리 사이의 간격입니다.
    constexpr double StandRingStepCm = 14.0;

    // A second-row melee sweep must end this far inside the target's body.
    // 둘째 줄에서 휘두른 근접 스윕이 대상 몸 안쪽으로 들어가야 하는 깊이입니다.
    constexpr double SecondRowReachCm = 10.0;

    // The turn around a body is kept this long after the last detour, so a gap too narrow to enter cannot flip it.
    // 마지막 우회 뒤 이 시간 동안 회전 방향을 유지하여 들어갈 수 없는 좁은 틈에서 방향이 뒤집히지 않게 합니다.
    constexpr double SteerHoldSeconds = 0.25;

    // Only a place at least this far around the aim from a cornered walker decides which way it turns.
    // 몰린 유닛에서 조준점 둘레로 이 각도 이상 떨어진 자리만 도는 방향을 정합니다.
    constexpr double SteerAroundRadians = 0.05;

    // A walker that gets no closer to its place for this long rests for the pause below before it tries again.
    // 이 시간 동안 설 자리에 가까워지지 못한 유닛은 아래 시간만큼 쉬었다가 다시 시도합니다.
    constexpr double StandStallSeconds = 1.0;
    constexpr double StandPauseSeconds = 0.5;

    // A standing point that moved this far is a new place, which restarts the progress check.
    // 설 자리가 이만큼 옮겨지면 새 자리로 보고 진척 검사를 다시 시작합니다.
    constexpr double StandJumpCm = 30.0;

    // A walker's pick of a place counts for the others only while it keeps renewing it every step.
    // 걷는 유닛이 고른 자리는 매 스텝 갱신하는 동안에만 다른 유닛에게 유효합니다.
    constexpr double StandClaimSeconds = 0.05;

    float BodyRadius(const AUnitBase* Unit)
    {
        return Unit->GetCapsuleComponent()->GetScaledCapsuleRadius();
    }

    // Only a plain forward sweep reaches past an ally standing in front, so only it may attack from the second row.
    // 앞에 선 아군 너머까지 닿는 것은 단순 전방 스윕뿐이므로 이 공격만 둘째 줄에서 칠 수 있습니다.
    bool ReachesPastAllies(const FCombatRoundSkill& Skill)
    {
        return Skill.Kind == ECombatRoundSkillKind::Melee
            && Skill.MeleeArea != ESkillAreaType::TargetAndSides
            && !Skill.bUseWeaponTrace
            && !Skill.bUseMeleeAreaCollision
            && !Skill.bUseEffectCollision
            && !Skill.Variant.Shape.IsValid();
    }
}

void ACombatRoundCoordinator::GatherBodies(int32 Index, int32 IgnoredIndex, bool bSettledOnly, FBodyList& OutBodies) const
{
    const AUnitBase* Unit = View.Units[Index].Unit;
    const double Height = Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    for (int32 Other = 0; Other < View.Units.Num(); ++Other)
    {
        const FCombatRoundUnitView& Entry = View.Units[Other];
        if (Other == Index
            || Other == IgnoredIndex
            || !IsValid(Entry.Unit)
            || !Entry.Unit->IsUnitAlive()) continue;
        // A unit still walking to its own place holds none yet; one that stopped to wait does.
        // 자기 자리로 걷는 중인 유닛은 아직 자리를 차지하지 않으며 멈춰서 기다리는 유닛은 차지합니다.
        if (bSettledOnly
            && Entry.ActionPhase == ECombatRoundActionPhase::Approaching
            && Actions.IsValidIndex(Other)
            && !Actions[Other].bHolding) continue;
        const UCapsuleComponent* Capsule = Entry.Unit->GetCapsuleComponent();
        const FVector Location = Entry.Unit->GetActorLocation();
        if (FMath::Abs(Location.Z - Unit->GetActorLocation().Z) >= Height + Capsule->GetScaledCapsuleHalfHeight()) continue;
        // Of two walkers in each other's way the one listed first keeps walking.
        // 서로 길을 막은 두 유닛 중에서는 목록에서 앞선 쪽이 계속 걷습니다.
        OutBodies.Add({FVector2D(Location), Capsule->GetScaledCapsuleRadius(), FVector2D(Entry.Unit->GetVelocity()), Other < Index});
    }
}

FVector ACombatRoundCoordinator::LimitStepToBodies(int32 Index, const FVector& Step, const FVector* SteerGoal)
{
    const AUnitBase* Unit = View.Units[Index].Unit;
    FActionRuntime& Action = Actions[Index];
    FBodyList Bodies;
    GatherBodies(Index, INDEX_NONE, false, Bodies);
    const bool bSteer = SteerGoal != nullptr;
    const FVector2D Location(Unit->GetActorLocation());
    if (SimulationTime > Action.SteerUntil) Action.SteerSide = 0;
    int32 Side = bSteer ? Action.SteerSide : 0;
    bool bDeflected = false;
    bool bCornered = false;
    FVector2D Allowed = CombatBodySpacing::ResolveStep(Location, BodyRadius(Unit), FVector2D(Step), Bodies, bSteer, Side, bDeflected, &bCornered);
    if (bSteer && bCornered)
    {
        // Cornered between bodies, a walker bound for a place around its aim turns the way that place lies around it and so follows the outside of the crowd out of the pocket.
        // 몸들 사이에 몰린 유닛은 조준점 둘레에서 자기 자리가 놓인 쪽으로 돌아, 무리의 바깥을 따라 오목한 틈에서 빠져나옵니다.
        const FVector2D Center(Action.AimLocation);
        const FVector2D Self = Location - Center;
        const FVector2D Goal = FVector2D(*SteerGoal) - Center;
        const double Turn = FMath::FindDeltaAngleRadians(FMath::Atan2(Self.Y, Self.X), FMath::Atan2(Goal.Y, Goal.X));
        int32 Around = Turn > 0.0 ? 1 : -1;
        // A walker heading for the aim itself has no place around it, so it keeps the side it already took.
        // 조준점 자체로 걷는 유닛은 둘레의 자리가 없으므로 이미 고른 쪽을 유지합니다.
        if (!Goal.IsNearlyZero()
            && FMath::Abs(Turn) >= SteerAroundRadians
            && Around != Side)
        {
            bool bRetryDeflected = false;
            const FVector2D Retry = CombatBodySpacing::ResolveStep(Location, BodyRadius(Unit), FVector2D(Step), Bodies, true, Around, bRetryDeflected);
            if (!Retry.IsNearlyZero())
            {
                Allowed = Retry;
                Side = Around;
            }
        }
    }
    if (bSteer && bDeflected)
    {
        Action.SteerSide = Side;
        Action.SteerUntil = SimulationTime + SteerHoldSeconds;
    }
    return FVector(Allowed.X, Allowed.Y, Step.Z);
}

ACombatRoundCoordinator::EStandChoice ACombatRoundCoordinator::FindStandPoint(int32 Index, int32 TargetIndex, const FCombatRoundSkill& Skill, double ApproachRange, FVector& OutPoint)
{
    const AUnitBase* Unit = View.Units[Index].Unit;
    FActionRuntime& Action = Actions[Index];
    const FVector Location = Unit->GetActorLocation();
    const FVector2D Self(Location);
    const FVector2D Center(Action.AimLocation);
    const float Radius = BodyRadius(Unit);
    const double Distance = FVector2D::Distance(Self, Center);
    double Inner = ApproachRange;
    double Outer = ApproachRange;
    if (Skill.Kind == ECombatRoundSkillKind::GroundAttack)
    {
        // A ground strike lands from anywhere within reach of its point, so a crowded point is struck from farther back.
        // 지면 공격은 지점에 닿는 거리 안이면 어디서든 적중하므로 붐비는 지점은 더 뒤에서 공격합니다.
        const double Rise = Location.Z - Action.AimLocation.Z;
        Outer = FMath::Max(Inner, FMath::Sqrt(FMath::Max(0.0, FMath::Square(static_cast<double>(Skill.HitRange)) - FMath::Square(Rise))) - SecondRowReachCm);
    }
    if (View.Units.IsValidIndex(TargetIndex) && IsValid(View.Units[TargetIndex].Unit) && View.Units[TargetIndex].Unit->IsUnitAlive())
    {
        // A wide body cannot come as close as the usual approach range, so its ring starts where the two bodies touch.
        // 몸이 큰 유닛은 기존 접근 거리까지 다가갈 수 없으므로 두 몸이 맞닿는 거리에서 고리가 시작됩니다.
        const double TargetRadius = BodyRadius(View.Units[TargetIndex].Unit);
        Inner = FMath::Max(Inner, static_cast<double>(Radius) + TargetRadius + CombatBodySpacing::StandGapCm);
        Outer = FMath::Max(Inner, ReachesPastAllies(Skill) ? Skill.HitRange + TargetRadius - SecondRowReachCm : Outer);
    }
    // A target already within reach is attacked from where the unit stands.
    // 이미 닿는 거리에 있는 대상은 선 자리에서 공격합니다.
    if (Distance <= Inner) return EStandChoice::Stand;
    FBodyList Settled;
    GatherBodies(Index, TargetIndex, true, Settled);
    const float Preferred = static_cast<float>(FMath::Atan2(Self.Y - Center.Y, Self.X - Center.X));
    const bool bStandingFree = !CombatBodySpacing::Overlaps(Self, Radius, Settled);
    // A place another walker is heading for is taken too when that walker is nearer to it, so attackers fan out on the way in instead of bunching at one point.
    // 다른 유닛이 걸어가는 중인 자리도 그 유닛이 더 가까우면 찬 자리로 보아, 공격자들이 한 점에 몰리지 않고 다가가면서 퍼집니다.
    for (int32 Other = 0; Other < View.Units.Num(); ++Other)
    {
        const FCombatRoundUnitView& Entry = View.Units[Other];
        if (Other == Index
            || !Actions.IsValidIndex(Other)
            || !IsValid(Entry.Unit)
            || !Entry.Unit->IsUnitAlive()
            || Entry.ActionPhase != ECombatRoundActionPhase::Approaching
            || Actions[Other].bHolding
            || SimulationTime - Actions[Other].StandClaimedAt > StandClaimSeconds) continue;
        const FVector2D& Claim = Actions[Other].StandClaim;
        const double Theirs = FVector2D::DistSquared(FVector2D(Entry.Unit->GetActorLocation()), Claim);
        const double Mine = FVector2D::DistSquared(Self, Claim);
        if (Theirs < Mine || (Theirs == Mine && Other < Index)) Settled.Add({Claim, BodyRadius(Entry.Unit)});
    }
    const auto PointOnRing = [&Center, &Location](double Ring, float Angle)
    {
        return FVector(Center.X + Ring * FMath::Cos(Angle), Center.Y + Ring * FMath::Sin(Angle), Location.Z);
    };
    if (Action.StandTarget != TargetIndex) Action.StandAngle.Reset();
    Action.StandTarget = TargetIndex;
    for (double Ring = Inner;; Ring = FMath::Min(Ring + StandRingStepCm, Outer))
    {
        float Angle = 0.f;
        if (CombatBodySpacing::FindRingAngle(Center, static_cast<float>(Ring), Radius, Preferred, Settled, CombatBodySpacing::StandGapCm, Angle))
        {
            // With the inner rings full, a unit already this close attacks over the front row instead of shuffling.
            // 안쪽 고리가 가득 찼을 때 이미 이만큼 가까운 유닛은 자리를 옮기지 않고 앞줄 너머로 공격합니다.
            if (Distance <= Ring && bStandingFree) return EStandChoice::Stand;
            // A unit that cannot walk straight in keeps the place it picked while that place stays free, so it does not waver between two gaps.
            // 곧장 들어갈 수 없는 유닛은 고른 자리가 비어 있는 동안 그 자리를 유지하여 두 빈틈 사이에서 오락가락하지 않습니다.
            if (Angle != Preferred && Action.StandAngle.IsSet()) CombatBodySpacing::FindRingAngle(Center, static_cast<float>(Ring), Radius, *Action.StandAngle, Settled, CombatBodySpacing::StandGapCm, Angle);
            Action.StandAngle = Angle;
            OutPoint = PointOnRing(Ring, Angle);
            Action.StandClaim = FVector2D(OutPoint);
            Action.StandClaimedAt = SimulationTime;
            return EStandChoice::Walk;
        }
        if (Ring >= Outer) break;
    }
    if (Distance <= Outer && bStandingFree) return EStandChoice::Stand;
    // With every place taken the unit waits one body behind the outermost row, or where it stands when already that close.
    // 자리가 모두 찼으면 가장 바깥 줄에서 몸 하나만큼 뒤에서 기다리며, 이미 그만큼 가까우면 선 자리에서 기다립니다.
    const double WaitRing = Outer + 2.0 * Radius + CombatBodySpacing::StandGapCm;
    float WaitAngle = 0.f;
    OutPoint = Distance > WaitRing && CombatBodySpacing::FindRingAngle(Center, static_cast<float>(WaitRing), Radius, Preferred, Settled, CombatBodySpacing::StandGapCm, WaitAngle) ? PointOnRing(WaitRing, WaitAngle) : Location;
    return EStandChoice::Wait;
}

bool ACombatRoundCoordinator::WalkToStandPoint(int32 Index, const FVector& StandPoint, float Speed, float StepSeconds)
{
    AUnitBase* Unit = View.Units[Index].Unit;
    FActionRuntime& Action = Actions[Index];
    const double Distance = FVector::Dist2D(Unit->GetActorLocation(), StandPoint);
    Action.bHolding = false;
    // A place that moved is a new one and may lie the other way around the bodies in between.
    // 옮겨진 자리는 새 자리이며, 사이에 있는 몸들을 반대쪽으로 돌아야 할 수 있습니다.
    const bool bNewPlace = Action.StandDistance < 0.0 || FVector2D::DistSquared(FVector2D(StandPoint), Action.StandGoal) > FMath::Square(StandJumpCm);
    if (bNewPlace)
    {
        Action.SteerSide = 0;
        Action.SteerUntil = 0.0;
    }
    // Progress is getting closer to the place than ever before.
    // 진척은 자리에 지금까지보다 더 가까워지는 것입니다.
    if (bNewPlace || Distance < Action.StandDistance - 1.0)
    {
        Action.StandDistance = Distance;
        Action.StandGoal = FVector2D(StandPoint);
        Action.StandProgressAt = SimulationTime;
    }
    const double Stalled = SimulationTime - Action.StandProgressAt - StandStallSeconds;
    if (Stalled > 0.0)
    {
        // Circling a crowd that leaves no way in looks worse than standing, so the unit rests a moment and then tries again from scratch.
        // 들어갈 길이 없는 무리를 계속 맴도는 것보다 서 있는 편이 자연스러우므로 잠시 멈췄다가 처음부터 다시 시도합니다.
        if (Stalled <= StandPauseSeconds)
        {
            FaceStandTarget(Index);
            return false;
        }
        Action.StandDistance = Distance;
        Action.StandProgressAt = SimulationTime;
        Action.SteerSide = 0;
        Action.SteerUntil = 0.0;
    }
    return MoveUnitToward(Index, StandPoint, Speed, StepSeconds, true);
}

void ACombatRoundCoordinator::WalkIntoRange(int32 Index, int32 TargetIndex, bool bContinuing, float StepSeconds)
{
    FActionRuntime& Action = Actions[Index];
    // A new walk must not inherit the progress check of an earlier one.
    // 새로 걷기 시작할 때는 이전 이동의 진척 검사를 이어받지 않습니다.
    if (!bContinuing) Action.StandDistance = -1.0;
    Action.bEnteringRange = true;
    Action.AimLocation = View.Units[TargetIndex].Unit->GetActorLocation();
    // Ranged basics carry no walking speed of their own, so use the unit's Agility-based speed.
    // 원거리 기본기에는 자체 보행 속도가 없으므로 유닛의 민첩 기준 이동 속도를 씁니다.
    WalkToStandPoint(Index, Action.AimLocation, CombatRoundRules::AttackMoveSpeed(FCombatRoundSkill(), View.Units[Index].Speed), StepSeconds);
}

void ACombatRoundCoordinator::FaceStandTarget(int32 Index)
{
    AUnitBase* Unit = View.Units[Index].Unit;
    Unit->SetRoundMovementVelocity(FVector::ZeroVector);
    const FVector Facing = (Actions[Index].AimLocation - Unit->GetActorLocation()).GetSafeNormal2D();
    if (!Facing.IsNearlyZero()) Unit->SetActorRotation(Facing.Rotation());
}

void ACombatRoundCoordinator::HoldForStandPoint(int32 Index)
{
    Actions[Index].bHolding = true;
    FaceStandTarget(Index);
}

void ACombatRoundCoordinator::SeparateBodies(float StepSeconds)
{
    if (StepSeconds <= 0.f) return;
    const double MaxPush = static_cast<double>(CombatBodySpacing::SeparationSpeedCm) * StepSeconds;
    // Charges and shoe actions pass or check bodies themselves, and a knockback is already sliding.
    // 돌진과 신발 동작은 몸을 직접 통과하거나 검사하며 넉백은 이미 미끄러지는 중입니다.
    const auto CanSeparate = [this](int32 Index)
    {
        const FCombatRoundUnitView& Entry = View.Units[Index];
        return IsValid(Entry.Unit)
            && Entry.Unit->IsUnitAlive()
            && !Knockbacks.Contains(Entry.UnitId)
            && !(Passives.IsValidIndex(Index) && Passives[Index].bMoving)
            && !(Actions.IsValidIndex(Index) && Actions[Index].Charge.IsSet() && !CombatRoundRules::IsTerminal(Entry.ActionPhase));
    };
    TArray<FVector2D, TInlineAllocator<16>> Pushes;
    Pushes.SetNumZeroed(View.Units.Num());
    for (int32 First = 0; First < View.Units.Num(); ++First)
    {
        if (!CanSeparate(First)) continue;
        const AUnitBase* FirstUnit = View.Units[First].Unit;
        for (int32 Second = First + 1; Second < View.Units.Num(); ++Second)
        {
            if (!CanSeparate(Second)) continue;
            const AUnitBase* SecondUnit = View.Units[Second].Unit;
            const FVector Offset = FirstUnit->GetActorLocation() - SecondUnit->GetActorLocation();
            const double Reach = static_cast<double>(BodyRadius(FirstUnit)) + BodyRadius(SecondUnit);
            const double Distance = Offset.Size2D();
            if (Distance >= Reach - CombatBodySpacing::ContactSlackCm
                || FMath::Abs(Offset.Z) >= FirstUnit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + SecondUnit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) continue;
            // A unit winding up an attack keeps its place and aim.
            // 공격을 준비 중인 유닛은 자리와 조준을 유지합니다.
            const bool bFirstFree = View.Units[First].ActionPhase != ECombatRoundActionPhase::Casting;
            const bool bSecondFree = View.Units[Second].ActionPhase != ECombatRoundActionPhase::Casting;
            if (!bFirstFree && !bSecondFree) continue;
            // Whoever moved last makes room, so a unit that held its ground stays there.
            // 마지막에 움직인 쪽이 비켜서 자리를 지키던 유닛은 그대로 둡니다.
            double FirstShare = 0.5;
            const float Lead = View.Units[First].LastMovementSeconds - View.Units[Second].LastMovementSeconds;
            if (!bSecondFree || (bFirstFree && Lead > 0.001f)) FirstShare = 1.0;
            else if (!bFirstFree || Lead < -0.001f) FirstShare = 0.0;
            // Bodies on the same spot have no direction between them; the pair's indices give a fixed one.
            // 같은 지점에 겹친 몸은 서로 향하는 방향이 없으므로 두 인덱스로 고정된 방향을 정합니다.
            const FVector2D Direction = Distance > UE_KINDA_SMALL_NUMBER
                ? FVector2D(Offset) / Distance
                : FVector2D(1.0, 0.0).GetRotated((First * 73 + Second * 37) % 360);
            const FVector2D Push = Direction * FMath::Min(MaxPush, Reach - Distance);
            Pushes[First] += Push * FirstShare;
            Pushes[Second] -= Push * (1.0 - FirstShare);
        }
    }
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FVector2D Push = Pushes[Index];
        if (Push.IsNearlyZero()) continue;
        if (Push.SizeSquared() > FMath::Square(MaxPush)) Push = Push.GetSafeNormal() * MaxPush;
        AUnitBase* Unit = View.Units[Index].Unit;
        const FVector Before = Unit->GetActorLocation();
        Unit->SetActorLocation(Before + FVector(Push.X, Push.Y, 0.0), true);
        // Being moved aside breaks a standing stance like a knockback but is never walking distance.
        // 비켜난 이동은 넉백처럼 정지 자세를 깨지만 도보 거리로는 세지 않습니다.
        if (!Before.Equals(Unit->GetActorLocation())) View.Units[Index].LastMovementSeconds = static_cast<float>(SimulationTime);
    }
}
