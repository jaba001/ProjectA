#include "Misc/AutomationTest.h"
#include "Game/Run/TargetRunTypes.h"
#include "UI/MainMenu/EncyclopediaCatalog.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncyclopediaRunFlowTest, "ProjectA.UI.Encyclopedia.RunFlowFollowsRunRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEncyclopediaRunFlowTest::RunTest(const FString& Parameters)
{
    // The Run entry is authored text, so it builds without a party or any skill asset.
    // Run 항목은 작성된 문구이므로 파티나 스킬 에셋 없이도 만들어집니다.
    TArray<FEncyclopediaEntry> Entries;
    EncyclopediaCatalog::Build(nullptr, {}, Entries);
    const FEncyclopediaEntry* RunFlow = Entries.FindByPredicate([](const FEncyclopediaEntry& Entry) { return Entry.Category == EEncyclopediaCategory::Run && Entry.Title.ToString() == TEXT("모험의 진행과 저장"); });
    if (!TestNotNull(TEXT("The Run tab explains how a Run proceeds"), RunFlow)) return false;
    const FString Body = RunFlow->Body.ToString();
    TestTrue(TEXT("The entry states the PvP win goal of the Run rules"), Body.Contains(FString::Printf(TEXT("%d묶음"), FRunTargetState::PvpWinGoal)) && Body.Contains(FString::Printf(TEXT("%d승"), FRunTargetState::PvpWinGoal)));
    TestTrue(TEXT("The entry states the base life count of the Run rules"), Body.Contains(FString::Printf(TEXT("목숨은 %d개"), FRunTargetState::BaseLives)));
    TestTrue(TEXT("The entry covers the town quest, the tier a lost PvP adds and the wipe that ends the Run"), Body.Contains(TEXT("퀘스트")) && Body.Contains(TEXT("추가 구간")) && Body.Contains(TEXT("Run이 끝납니다")));
    TestFalse(TEXT("No format placeholder is left unfilled"), Body.Contains(TEXT("{")));
    return true;
}

#endif
