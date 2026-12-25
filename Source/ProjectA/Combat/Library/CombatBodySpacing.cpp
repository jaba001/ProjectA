#include "Combat/Library/CombatBodySpacing.h"

namespace
{
    // Closest the walker may come during one step: contact for separate bodies, and no deeper for bodies that already overlap.
    // 한 스텝 동안 허용하는 최소 거리입니다. 떨어진 몸은 접촉까지, 이미 겹친 몸은 더 깊어지지 않는 선까지입니다.
    double ClosestAllowed(double Distance, double Reach)
    {
        const double Contact = Reach - CombatBodySpacing::ContactSlackCm;
        return Distance >= Contact ? Contact : Distance - 0.01;
    }

    // Body the move would enter. Among several, the one with the least room at the start decides the detour.
    // 이동이 파고들 몸을 찾습니다. 여럿이면 출발 시점에 여유가 가장 적은 몸이 우회 방향을 정합니다.
    const CombatBodySpacing::FBody* FindBlocker(const FVector2D& From, const FVector2D& To, float Radius, TConstArrayView<CombatBodySpacing::FBody> Bodies)
    {
        const CombatBodySpacing::FBody* Blocker = nullptr;
        double LeastRoom = 0.0;
        for (const CombatBodySpacing::FBody& Body : Bodies)
        {
            const double Reach = static_cast<double>(Radius) + Body.Radius;
            const double Distance = FVector2D::Distance(From, Body.Location);
            const double Nearest = FVector2D::Distance(FMath::ClosestPointOnSegment2D(Body.Location, From, To), Body.Location);
            if (Nearest >= ClosestAllowed(Distance, Reach)) continue;
            const double Room = Distance - Reach;
            if (Blocker && Room >= LeastRoom) continue;
            Blocker = &Body;
            LeastRoom = Room;
        }
        return Blocker;
    }

    // Distance the walker can still cover along Direction before it touches the body; zero when they already touch or overlap.
    // 유닛이 Direction으로 그 몸에 닿기 전까지 더 갈 수 있는 거리이며, 이미 닿았거나 겹쳤으면 0입니다.
    double RoomBefore(const FVector2D& From, const FVector2D& Direction, float Radius, const CombatBodySpacing::FBody& Body)
    {
        const FVector2D Offset = From - Body.Location;
        const double Limit = static_cast<double>(Radius) + Body.Radius - CombatBodySpacing::ContactSlackCm + 0.01;
        const double Along = FVector2D::DotProduct(Offset, Direction);
        const double Discriminant = FMath::Square(Along) - Offset.SizeSquared() + FMath::Square(Limit);
        if (Offset.SizeSquared() <= FMath::Square(Limit) || Discriminant <= 0.0) return 0.0;
        return FMath::Max(0.0, -Along - FMath::Sqrt(Discriminant));
    }
}

bool CombatBodySpacing::Overlaps(const FVector2D& Location, float Radius, TConstArrayView<FBody> Bodies)
{
    for (const FBody& Body : Bodies)
    {
        if (FVector2D::DistSquared(Location, Body.Location) < FMath::Square(static_cast<double>(Radius) + Body.Radius - ContactSlackCm)) return true;
    }
    return false;
}

bool CombatBodySpacing::FindRingAngle(const FVector2D& Center, float RingRadius, float Radius, float PreferredAngle, TConstArrayView<FBody> Bodies, float GapCm, float& OutAngle)
{
    struct FArc
    {
        double Middle = 0.0;
        double HalfWidth = 0.0;
    };
    TArray<FArc, TInlineAllocator<16>> Arcs;
    const double Ring = RingRadius;
    for (const FBody& Body : Bodies)
    {
        const double Reach = static_cast<double>(Radius) + Body.Radius + GapCm;
        const FVector2D Offset = Body.Location - Center;
        const double Distance = Offset.Size();
        // The body is beyond the ring or sits inside it without reaching it.
        // 몸이 고리 바깥에 있거나 고리 안쪽에서 고리에 닿지 않습니다.
        if (Distance >= Ring + Reach || Distance <= Ring - Reach) continue;
        // The body covers the whole ring.
        // 몸 하나가 고리 전체를 덮습니다.
        if (Distance <= Reach - Ring) return false;
        const double Cosine = (FMath::Square(Ring) + FMath::Square(Distance) - FMath::Square(Reach)) / (2.0 * Ring * Distance);
        Arcs.Add({FMath::Atan2(Offset.Y, Offset.X), FMath::Acos(FMath::Clamp(Cosine, -1.0, 1.0))});
    }
    const auto IsFree = [&Arcs](double Angle)
    {
        for (const FArc& Arc : Arcs)
        {
            if (FMath::Abs(FMath::FindDeltaAngleRadians(Arc.Middle, Angle)) < Arc.HalfWidth - 0.0001) return false;
        }
        return true;
    };
    if (IsFree(PreferredAngle))
    {
        OutAngle = PreferredAngle;
        return true;
    }
    // The nearest open angle is always the edge of a blocked arc.
    // 가장 가까운 빈 각도는 항상 막힌 호의 끝입니다.
    bool bFound = false;
    double BestTurn = 0.0;
    for (const FArc& Arc : Arcs)
    {
        for (const double Sign : {1.0, -1.0})
        {
            const double Edge = Arc.Middle + Sign * Arc.HalfWidth;
            if (!IsFree(Edge)) continue;
            const double Turn = FMath::FindDeltaAngleRadians(static_cast<double>(PreferredAngle), Edge);
            if (bFound && FMath::Abs(Turn) >= FMath::Abs(BestTurn) - 0.000001) continue;
            bFound = true;
            BestTurn = Turn;
        }
    }
    if (bFound) OutAngle = static_cast<float>(PreferredAngle + BestTurn);
    return bFound;
}

FVector2D CombatBodySpacing::ResolveStep(const FVector2D& Location, float Radius, const FVector2D& Step, TConstArrayView<FBody> Bodies, bool bSteer, int32& InOutSide, bool& bOutDeflected, bool* bOutCornered)
{
    bOutDeflected = false;
    if (bOutCornered) *bOutCornered = false;
    const double Length = Step.Size();
    if (Length <= UE_KINDA_SMALL_NUMBER) return Step;
    const FBody* Blocker = FindBlocker(Location, Location + Step, Radius, Bodies);
    if (!Blocker) return Step;
    bOutDeflected = true;
    const FVector2D Direction = Step / Length;
    // A body walking the same way clears the path by itself, and turning around it would send a walker squeezed between two of them backward.
    // 같은 방향으로 걷는 몸은 스스로 길을 비키며, 그런 몸을 돌아가면 둘 사이에 낀 유닛이 뒤로 걷게 됩니다.
    const auto GoesAround = [bSteer, &Direction](const FBody& Body)
    {
        return bSteer && FVector2D::DotProduct(Body.Velocity, Direction) < FollowSpeedCm;
    };
    // Two walkers turning around each other would dance in place, so one of them stands until the other has passed.
    // 걷는 두 유닛이 서로를 돌아가려 하면 제자리에서 엉키므로 한쪽은 다른 쪽이 지나갈 때까지 서 있습니다.
    const auto WaitsFor = [&GoesAround](const FBody& Body)
    {
        return Body.bHasWay && GoesAround(Body) && Body.Velocity.SizeSquared() >= FMath::Square(FollowSpeedCm);
    };
    // Use up the room in front of the blocker first. A walker going around does so only for a good part of its step, or rounding a body would stall on tiny advances.
    // 막은 몸 앞에 남은 거리를 먼저 씁니다. 돌아가는 유닛은 걸음의 상당 부분일 때만 그렇게 하며, 아니면 몸을 도는 동안 아주 짧은 전진으로 멈칫거립니다.
    const double Room = FMath::Min(Length, RoomBefore(Location, Direction, Radius, *Blocker));
    if (Room > (GoesAround(*Blocker) ? Length * 0.5 : 0.01) && !FindBlocker(Location, Location + Direction * Room, Radius, Bodies)) return Direction * Room;
    FVector2D Slide = Step;
    // A second and third try follow the next body when the detour around the first runs into it.
    // 첫 몸을 돌아가는 길이 다른 몸에 막히면 두세 번째 시도에서 그 몸을 따라갑니다.
    for (int32 Attempt = 0; Attempt < 3 && Blocker; ++Attempt)
    {
        const FVector2D Away = (Location - Blocker->Location).GetSafeNormal();
        if (Away.IsNearlyZero() || WaitsFor(*Blocker)) return FVector2D::ZeroVector;
        if (GoesAround(*Blocker))
        {
            // Counterclockwise around the body is the default so two walkers meeting head-on pass on opposite sides.
            // 정면으로 마주친 두 유닛이 서로 반대편으로 비켜 가도록 기본 방향은 몸을 기준으로 반시계입니다.
            const FVector2D Around(-Away.Y, Away.X);
            if (InOutSide == 0) InOutSide = FVector2D::DotProduct(Step, Around) < -UE_KINDA_SMALL_NUMBER ? -1 : 1;
            Slide = Around * (InOutSide * Length);
        }
        else
        {
            Slide -= Away * FMath::Min(0.0, FVector2D::DotProduct(Slide, Away));
            if (Slide.SizeSquared() <= UE_KINDA_SMALL_NUMBER) return FVector2D::ZeroVector;
        }
        Blocker = FindBlocker(Location, Location + Slide, Radius, Bodies);
        if (Blocker && bOutCornered) *bOutCornered = true;
    }
    return Blocker ? FVector2D::ZeroVector : Slide;
}
