#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/Round/CombatItemPassives.h"
#include "Game/Run/RunItemCatalog.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemPassiveBudgetTest, "ProjectA.Combat.Round.Equipment.PassiveBudget", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemPassiveBudgetTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemPassives;
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!RunItemCatalog::Load(Items, nullptr, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    int32 Speed = 0;
    int32 Boost = 0;
    int32 Evasion = 0;
    int32 Maneuvers = 0;
    for (const auto& Item : Items)
    {
        FState State;
        State.Equip(Item.Tags);
        if (State.BaseSpeed > 0.f) ++Speed;
        if (State.Boost > 0.f) ++Boost;
        const FRule* Motion = RunItemPassives::Find(State.Motion);
        if (!Motion) continue;
        if (Motion->Cost > 0) ++Evasion;
        else ++Maneuvers;
        TestTrue(*Item.ItemId.ToString(), Motion->Limit > 0 && Motion->RangeCm > 0.f);
        for (int32 Use = 0; Use < Motion->Limit; ++Use)
        {
            const double Now = Use * Motion->Interval;
            TestTrue(*Item.ItemId.ToString(), State.Use(State.Motion, Now));
            TestFalse(*Item.ItemId.ToString(), State.Use(State.Motion, Now + 0.1));
        }
        TestFalse(*Item.ItemId.ToString(), State.Use(State.Motion, 1000.0));
        TestTrue(*Item.ItemId.ToString(), State.EvadePoints >= 0);
    }
    TestEqual(TEXT("상시 이동 속도"), Speed, 49);
    TestEqual(TEXT("조건 가속"), Boost, 8);
    TestEqual(TEXT("기동"), Maneuvers, 17);
    TestEqual(TEXT("회피"), Evasion, 9);
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Common_Feet_Roll", Tags);
    RunItemPassives::AppendTags("Common_Feet_Blink", Tags);
    FState Changes;
    Changes.Equip(Tags);
    TestTrue(TEXT("첫 구르기"), Changes.Use("Roll", 0.0));
    TestFalse(TEXT("신발 교체로 점수를 충전할 수 없음"), Changes.Use("Blink", 10.0));
    TestFalse(TEXT("구르기 5초 제한"), Changes.Use("Roll", 4.99));
    TestTrue(TEXT("두 번째 구르기"), Changes.Use("Roll", 5.0));
    TestEqual(TEXT("남은 회피 점수"), Changes.EvadePoints, 0);
    TestTrue(TEXT("첫 반격 기회"), Changes.ConfirmEvade(7, true, 1.0));
    TestFalse(TEXT("다른 적을 피해도 6초 동안 재충전 불가"), Changes.ConfirmEvade(9, false, 5.0));
    TestEqual(TEXT("반격 대상 유지"), Changes.EvadedCasterId, 7);
    TestEqual(TEXT("기회 연장 금지"), Changes.EvadedUntil, 6.0);
    TestTrue(TEXT("공유 쿨타임 이후 다시 반격"), Changes.ConfirmEvade(9, false, 7.0));
    TestFalse(TEXT("30초 전투의 세 번째 구르기 차단"), Changes.Use("Roll", 30.0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemPassiveContactTest, "ProjectA.Combat.Round.Equipment.Contact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemPassiveContactTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    FState State;
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Common_Feet_Rush", Tags);
    RunItemPassives::AppendTags("Common_Hands_Wick", Tags);
    State.Equip(Tags);
    State.WalkStart = 3.0;
    TestEqual(TEXT("첫 접근 가속"), State.SpeedScale(3.0), 1.35f);
    TestEqual(TEXT("2초 후 도보"), State.SpeedScale(5.0), 1.08f);
    State.ChargeCredit = 0.3f;
    TestTrue(TEXT("첫 물리 적중"), State.Use("BurnHit", 1.0));
    TestFalse(TEXT("재발동 제한"), State.Use("BurnHit", 6.9));
    TestTrue(TEXT("내부 쿨타임 경과"), State.Use("BurnHit", 7.0));
    TestEqual(TEXT("무기 충전 유지"), State.ChargeCredit, 0.3f);
    FCombatRoundSkill Skill;
    Add(Skill, Status_Burning, 3);
    Add(Skill, Status_Burning, 1);
    TestEqual(TEXT("같은 태그 한 번 적용"), Skill.StatusApplications.Num(), 1);
    TestEqual(TEXT("화상 합계"), Skill.StatusApplications[0].Value, 4);
    return true;
}

#endif
