#pragma once

#include "CoreMinimal.h"

// Units are solid discs on the ground plane: a walker stops at or steps around another body, and melee attackers share the ring around their target.
// 유닛을 지면 위의 단단한 원으로 다룹니다. 걷는 유닛은 다른 몸에서 멈추거나 돌아가고, 근접 공격자는 대상 둘레를 나눠 섭니다.
namespace CombatBodySpacing
{
    // Bodies this much closer than their combined radius still count as touching, which absorbs float error at a contact.
    // 두 몸이 반경 합보다 이 값 이내로 가까우면 접촉으로 보아 접촉 지점의 부동소수 오차를 흡수합니다.
    inline constexpr float ContactSlackCm = 1.f;

    // Space left between two attackers standing side by side around one target.
    // 한 대상을 둘러싸고 나란히 선 공격자 사이에 남기는 간격입니다.
    inline constexpr float StandGapCm = 6.f;

    // Speed at which two overlapping bodies slide apart.
    // 겹친 두 몸이 서로 벌어지는 속도입니다.
    inline constexpr float SeparationSpeedCm = 150.f;

    // Turn rate, in degrees per second, of a unit walking around another body.
    // 다른 몸을 돌아 걷는 유닛이 방향을 트는 속도(초당 도)입니다.
    inline constexpr float SteerTurnDegrees = 720.f;

    // A body moving at least this fast along a walker's own direction is followed instead of walked around.
    // 걷는 유닛과 같은 방향으로 이 속도 이상 움직이는 몸은 돌아가지 않고 뒤따릅니다.
    inline constexpr float FollowSpeedCm = 120.f;

    struct FBody
    {
        FVector2D Location = FVector2D::ZeroVector;
        float Radius = 0.f;
        FVector2D Velocity = FVector2D::ZeroVector;
        // While this body moves across or against a steering walker's way, that walker stops for it instead of both turning around each other.
        // 이 몸이 조향하는 유닛의 길을 가로지르거나 마주 오며 움직이는 동안에는 둘이 서로를 돌지 않도록 그 유닛이 멈춰 기다립니다.
        bool bHasWay = false;
    };

    // True when a disc of Radius at Location overlaps a body by more than the contact slack.
    // Location에 놓인 반경 Radius의 원이 접촉 허용치보다 깊게 다른 몸과 겹치면 참입니다.
    PROJECTA_API bool Overlaps(const FVector2D& Location, float Radius, TConstArrayView<FBody> Bodies);

    // Angle on the ring around Center, nearest to PreferredAngle, where a disc of Radius keeps GapCm from every body. False when the ring is full.
    // Center 둘레의 고리에서 반경 Radius의 원이 모든 몸과 GapCm 이상 떨어지는 각도 중 PreferredAngle에 가장 가까운 값입니다. 고리가 가득 차면 거짓입니다.
    PROJECTA_API bool FindRingAngle(const FVector2D& Center, float RingRadius, float Radius, float PreferredAngle, TConstArrayView<FBody> Bodies, float GapCm, float& OutAngle);

    // Step the walker can take without entering a body: up to the contact, then a steering walker goes around the blocker and keeps turning the same way through InOutSide, except that it waits for a moving body that has the way. Other moves, and a steering walker behind a body going its way, only lose the part of the step that closes in.
    // 다른 몸에 파고들지 않고 걸을 수 있는 이동량입니다. 맞닿는 곳까지 간 뒤 조향하는 유닛은 InOutSide로 같은 방향을 유지하며 막은 몸을 돌아가되, 길을 먼저 쓰는 움직이는 몸 앞에서는 기다립니다. 그 밖의 이동과, 같은 방향으로 가는 몸 뒤의 조향 유닛은 파고드는 성분만 잃습니다.
    // bOutCornered reports that the way around the first blocker ran into another body, which a caller that knows a better turn can answer by trying that side.
    // bOutCornered는 첫 몸을 돌아가는 길이 다른 몸에 막혔음을 알리며, 더 나은 회전 방향을 아는 호출자는 그쪽으로 다시 시도할 수 있습니다.
    PROJECTA_API FVector2D ResolveStep(const FVector2D& Location, float Radius, const FVector2D& Step, TConstArrayView<FBody> Bodies, bool bSteer, int32& InOutSide, bool& bOutDeflected, bool* bOutCornered = nullptr);
}
