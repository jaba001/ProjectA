#pragma once

#include "Misc/AutomationTest.h"

namespace RunCheckpointTests
{
    inline void ExpectRejections(FAutomationTestBase& Test, int32 CaseCount)
    {
        // Each invalid checkpoint must fail validation once in the menu and once during loading.
        // 손상된 저장마다 이어하기 확인과 실제 불러오기에서 각각 한 번씩 검증이 실패해야 합니다.
        Test.AddExpectedMessagePlain(TEXT("[RunState] Run save validation rejected:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, CaseCount * 2);
    }

    template <typename TFixture>
    bool CheckRejectedCheckpoint(FAutomationTestBase& Test, TFixture& Fixture, const FString& Label)
    {
        const TArray<uint8> Before = Fixture.ReadBytes();
        if (!Test.TestFalse(Label + TEXT(" · 거절 전 원본이 비어 있지 않음"), Before.IsEmpty())) return false;
        FText MenuError;
        if (!Test.TestFalse(Label + TEXT(" · 이어하기 거절"), Fixture.Run->CanContinueStandaloneSavedRun(MenuError))) return false;
        Test.TestFalse(Label + TEXT(" · 이어하기 거절 사유 표시"), MenuError.IsEmpty());
        if (!Test.TestTrue(Label + TEXT(" · 이어하기 확인 직후 원본 보존"), Before == Fixture.ReadBytes())) return false;

        FText LoadError;
        if (!Test.TestFalse(Label + TEXT(" · 실제 로드 거절"), Fixture.Run->LoadStandaloneCheckpoint(LoadError))) return false;
        Test.TestFalse(Label + TEXT(" · 로드 거절 사유 표시"), LoadError.IsEmpty());
        Test.TestEqual(Label + TEXT(" · 거절 사유 일치"), LoadError.ToString(), MenuError.ToString());
        return Test.TestTrue(Label + TEXT(" · 로드 거절 직후 원본 보존"), Before == Fixture.ReadBytes());
    }
}
