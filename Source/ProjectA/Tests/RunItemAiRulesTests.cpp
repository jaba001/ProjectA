#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemCatalog.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemAiRulesTest, "ProjectA.Run.ItemAiRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FRunItemAiRulesTest::RunTest(const FString& Parameters)
{
    TArray<FGameplayTag> Rules;
    FString Error;
    TestTrue(TEXT("An empty cell is the default nearest-enemy rule"), RunItemAiRules::Parse(TEXT(" "), Rules, Error) && Rules.IsEmpty());
    if (!TestTrue(TEXT("A filter and a sort combine in authored order"), RunItemAiRules::Parse(TEXT("AI.Target.Filter.Healer; AI.Target.Sort.LowestHealth"), Rules, Error) && Rules.Num() == 2)) return false;
    TestEqual(TEXT("The authored first line stays first"), Rules[0].ToString(), FString(TEXT("AI.Target.Filter.Healer")));
    TestTrue(TEXT("Two filters may chain"), RunItemAiRules::Parse(TEXT("AI.Target.Filter.Healer;AI.Target.Filter.Disabled"), Rules, Error));
    TestFalse(TEXT("Two sorts conflict"), RunItemAiRules::Parse(TEXT("AI.Target.Sort.LowestHealth;AI.Target.Sort.Farthest"), Rules, Error));
    TestFalse(TEXT("Two moves conflict"), RunItemAiRules::Parse(TEXT("AI.Move.Kite;AI.Move.Backline"), Rules, Error));
    TestFalse(TEXT("A duplicate line is rejected"), RunItemAiRules::Parse(TEXT("AI.Skill.Defensive;AI.Skill.Defensive"), Rules, Error));
    TestFalse(TEXT("More than two lines are rejected"), RunItemAiRules::Parse(TEXT("AI.Target.Filter.Healer;AI.Target.Sort.Farthest;AI.Move.Kite"), Rules, Error));
    TestFalse(TEXT("A group parent is not a line"), RunItemAiRules::Parse(TEXT("AI.Target.Sort"), Rules, Error));
    TestFalse(TEXT("Unknown tags are rejected"), RunItemAiRules::Parse(TEXT("AI.Target.Sort.Unknown"), Rules, Error));

    // Every authored helmet line set in the production CSV must parse, and only helmets may carry lines.
    // 실제 CSV의 투구 AI 줄은 모두 읽혀야 하며 투구만 줄을 가질 수 있습니다.
    TArray<FRunItemDefinition> Items;
    FText LoadError;
    if (!TestTrue(TEXT("The production catalog loads with AI lines"), RunItemCatalog::Load(Items, nullptr, LoadError)))
    {
        AddError(LoadError.ToString());
        return false;
    }
    int32 HelmetsWithLines = 0;
    for (const FRunItemDefinition& Item : Items)
    {
        if (Item.AiRules.IsEmpty()) continue;
        ++HelmetsWithLines;
        TestTrue(*FString::Printf(TEXT("Only helmets carry AI lines: %s"), *Item.ItemId.ToString()), Item.Tags.HasTag(RunItemCatalog::GetHeadTag()));
    }
    TestEqual(TEXT("Twelve existing and nine green helmets carry AI lines"), HelmetsWithLines, 21);
    return true;
}

#endif
