#include "Tests/ProjectATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectATestWorldLifetimeTest, "ProjectA.Tests.WorldContextLifetime", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectATestWorldLifetimeTest::RunTest(const FString& Parameters)
{
    const int32 InitialCount = GEngine->GetWorldContexts().Num();
    ProjectATests::FTestWorld Outer = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("외부 월드"), Outer.Get())) return false;
    TestNotNull(TEXT("외부 월드의 컨텍스트를 등록한다"), GEngine->GetWorldContextFromWorld(Outer.Get()));
    {
        ProjectATests::FTestWorld Inner = ProjectATests::CreateWorld(ProjectATests::EWorldAI::Enabled);
        if (!TestNotNull(TEXT("내부 월드"), Inner.Get())) return false;
        TestNotNull(TEXT("내부 월드의 컨텍스트를 등록한다"), GEngine->GetWorldContextFromWorld(Inner.Get()));
        TestEqual(TEXT("중첩 월드는 독립된 컨텍스트를 갖는다"), GEngine->GetWorldContexts().Num(), InitialCount + 2);
    }
    TestEqual(TEXT("범위를 벗어난 내부 월드만 정리한다"), GEngine->GetWorldContexts().Num(), InitialCount + 1);
    TestNotNull(TEXT("외부 월드의 컨텍스트를 유지한다"), GEngine->GetWorldContextFromWorld(Outer.Get()));
    Outer.Reset();
    TestEqual(TEXT("실행 전 컨텍스트 수로 돌아온다"), GEngine->GetWorldContexts().Num(), InitialCount);
    return true;
}

#endif
