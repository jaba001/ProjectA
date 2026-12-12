#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Combat/Presentation/CombatFirstPersonCamera.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatFirstPersonCameraYawTest, "ProjectA.Combat.FirstPersonCamera.YawContinuityAndReturn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatFirstPersonCameraYawTest::RunTest(const FString& Parameters)
{
    using namespace CombatFirstPersonCameraGeometry;
    const float Wrapped = UpdateYaw(179.f, -179.f, 1.f / 60.f, 12.f, 150.f, false);
    TestTrue(TEXT("Crossing the yaw seam takes the short positive path."), FMath::FindDeltaAngleDegrees(179.f, Wrapped) > 0.f && FMath::FindDeltaAngleDegrees(179.f, Wrapped) < 2.f);
    const float ReverseWrapped = UpdateYaw(-179.f, 179.f, 1.f / 60.f, 12.f, 150.f, false);
    TestTrue(TEXT("Crossing the same seam in reverse preserves the negative direction."), FMath::FindDeltaAngleDegrees(-179.f, ReverseWrapped) < 0.f && FMath::FindDeltaAngleDegrees(-179.f, ReverseWrapped) > -2.f);
    const float BeforeReturn = UpdateYaw(35.f, 90.f, 1.f / 60.f, 12.f, 150.f, false);
    float ReturningYaw = BeforeReturn;
    for (int32 Frame = 0; Frame < 120; ++Frame) ReturningYaw = UpdateYaw(ReturningYaw, -90.f, 1.f / 60.f, 12.f, 150.f, true);
    TestEqual(TEXT("The return-facing reversal never orbits the camera, even while initial alignment was incomplete."), ReturningYaw, BeforeReturn);
    const float Resumed = UpdateYaw(ReturningYaw, 90.f, 1.f / 60.f, 12.f, 150.f, false);
    TestTrue(TEXT("Leaving return resumes bounded tracking without a yaw snap."), Resumed > ReturningYaw && Resumed - ReturningYaw <= 150.f / 60.f + UE_KINDA_SMALL_NUMBER);
    TestTrue(TEXT("A long frame cannot turn the camera through half the arena."), FMath::Abs(UpdateYaw(0.f, 180.f, 3.f, 12.f, 150.f, false)) <= 15.f + UE_KINDA_SMALL_NUMBER);
    TestEqual(TEXT("A paused camera cannot drift or rotate."), UpdateYaw(35.f, -90.f, 0.f, 12.f, 150.f, false), 35.f);
    float Approach = 0.f;
    for (int32 Frame = 0; Frame < 180; ++Frame) Approach = UpdateYaw(Approach, 90.f, 1.f / 60.f, 12.f, 150.f, false);
    TestTrue(TEXT("Bounded smoothing still converges to the unit heading."), FMath::IsNearlyEqual(Approach, 90.f, 0.01f));
    return true;
}

#endif
