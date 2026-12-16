#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Combat/Presentation/CombatFollowCamera.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatFollowCameraYawTest, "ProjectA.Combat.FollowCamera.YawContinuity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatFollowCameraYawTest::RunTest(const FString& Parameters)
{
    using namespace CombatFollowCameraGeometry;
    const float Wrapped = UpdateYaw(179.f, -179.f, 1.f / 60.f, 12.f, 150.f);
    TestTrue(TEXT("Crossing the yaw seam takes the short positive path."), FMath::FindDeltaAngleDegrees(179.f, Wrapped) > 0.f && FMath::FindDeltaAngleDegrees(179.f, Wrapped) < 2.f);
    const float ReverseWrapped = UpdateYaw(-179.f, 179.f, 1.f / 60.f, 12.f, 150.f);
    TestTrue(TEXT("Crossing the same seam in reverse preserves the negative direction."), FMath::FindDeltaAngleDegrees(-179.f, ReverseWrapped) < 0.f && FMath::FindDeltaAngleDegrees(-179.f, ReverseWrapped) > -2.f);
    const float Tracked = UpdateYaw(35.f, 90.f, 1.f / 60.f, 12.f, 150.f);
    TestTrue(TEXT("Tracking a new heading is bounded without a yaw snap."), Tracked > 35.f && Tracked - 35.f <= 150.f / 60.f + UE_KINDA_SMALL_NUMBER);
    TestTrue(TEXT("A long frame cannot turn the camera through half the arena."), FMath::Abs(UpdateYaw(0.f, 180.f, 3.f, 12.f, 150.f)) <= 15.f + UE_KINDA_SMALL_NUMBER);
    TestEqual(TEXT("A paused camera cannot drift or rotate."), UpdateYaw(35.f, -90.f, 0.f, 12.f, 150.f), 35.f);
    float Approach = 0.f;
    for (int32 Frame = 0; Frame < 180; ++Frame) Approach = UpdateYaw(Approach, 90.f, 1.f / 60.f, 12.f, 150.f);
    TestTrue(TEXT("Bounded smoothing still converges to the unit heading."), FMath::IsNearlyEqual(Approach, 90.f, 0.01f));
    return true;
}

#endif
