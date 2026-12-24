#include "Misc/AutomationTest.h"
#include "Combat/Round/CombatStatusRules.h"
#include "GAS/CombatGameplayTags.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatStatusRulesTest, "ProjectA.Combat.StatusRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatStatusRulesTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    CombatStatusRules::FTuning Tuning;

    const FVector Center(250.0, -150.0, 80.0);
    TestTrue(TEXT("Shock includes a diagonal ally exactly one metre away despite a different capsule height."), CombatStatusRules::IsWithinShockRadius(Center, Center + FVector(60.0, 80.0, 60.0)));
    TestFalse(TEXT("Shock excludes an ally just beyond one metre."), CombatStatusRules::IsWithinShockRadius(Center, Center + FVector(100.01, 0.0, 0.0)));
    TestFalse(TEXT("Shock uses a circle, not a square."), CombatStatusRules::IsWithinShockRadius(Center, Center + FVector(80.0, 80.0, 0.0)));
    TestTrue(TEXT("Shock includes a nearby ally in any direction."), CombatStatusRules::IsWithinShockRadius(Center, Center + FVector(-70.0, -70.0, 0.0)));

    // SE-01·SE-02: damage the current burn first, then decay with either formula.
    // SE-01·SE-02: 현재 화상만큼 먼저 피해를 주고 각 공식으로 감소합니다.
    const auto BurnSequence = [&Tuning](ECombatBurnDecay Decay)
    {
        CombatStatusRules::FTuning Local = Tuning;
        Local.BurnDecay = Decay;
        TArray<FCombatStatusEntry> Entries;
        CombatStatusRules::AddValueStatus(Entries, Status_Burning, 9, Local);
        TArray<int32> Damage;
        for (int32 Round = 0; Round < 10 && CombatStatusRules::Has(Entries, Status_Burning); ++Round)
        {
            for (const CombatStatusRules::FRoundEndDamage& Tick : CombatStatusRules::TickRoundEnd(Entries, Local)) Damage.Add(Tick.Amount);
        }
        return Damage;
    };
    TestTrue(TEXT("Burn A deals 9, 4, 2, 1."), BurnSequence(ECombatBurnDecay::HalfFloor) == TArray<int32>{9, 4, 2, 1});
    TestTrue(TEXT("Burn B deals 9, 3."), BurnSequence(ECombatBurnDecay::HalfFloorMinusOne) == TArray<int32>{9, 3});
    TestEqual(TEXT("Burn 1 still deals its damage before removal."), CombatStatusRules::NextBurn(1, ECombatBurnDecay::HalfFloorMinusOne), 0);

    // SE-04: poison 3 deals 3, 2, 1 and is removed.
    // SE-04: 중독 3은 3, 2, 1 피해 후 제거됩니다.
    TArray<FCombatStatusEntry> Poison;
    CombatStatusRules::AddValueStatus(Poison, Status_Poisoned, 3, Tuning);
    TArray<int32> PoisonDamage;
    for (int32 Round = 0; Round < 5; ++Round)
    {
        for (const CombatStatusRules::FRoundEndDamage& Tick : CombatStatusRules::TickRoundEnd(Poison, Tuning)) PoisonDamage.Add(Tick.Amount);
    }
    TestTrue(TEXT("Poison deals 3, 2, 1."), PoisonDamage == TArray<int32>{3, 2, 1});
    TestTrue(TEXT("Poison is removed at zero."), Poison.IsEmpty());

    // Reapplying a value status adds the value; duration statuses refresh their rounds.
    // 수치형 상태 재부여는 합산하며 지속형 상태는 라운드를 갱신합니다.
    TArray<FCombatStatusEntry> Stacked;
    CombatStatusRules::AddValueStatus(Stacked, Status_Burning, 2, Tuning);
    CombatStatusRules::AddValueStatus(Stacked, Status_Burning, 3, Tuning);
    TestEqual(TEXT("Burn stacks by addition."), CombatStatusRules::GetValue(Stacked, Status_Burning), 5);
    CombatStatusRules::AddValueStatus(Stacked, Status_Poisoned, 0, Tuning);
    TestFalse(TEXT("Zero or negative values are ignored."), CombatStatusRules::Has(Stacked, Status_Poisoned));

    // Chill lowers speed for two planning boundaries, then expires; it never raises a slower unit.
    // 냉각은 두 계획 경계 동안 속도를 낮춘 뒤 만료되며 더 느린 유닛을 올리지 않습니다.
    TArray<FCombatStatusEntry> Chill;
    CombatStatusRules::AddValueStatus(Chill, Status_Chilled, 3, Tuning);
    CombatStatusRules::AdvancePlanningBoundary(Chill);
    TestEqual(TEXT("Chill 3 reduces speed 10 to 7."), CombatStatusRules::ChilledSpeed(10.f, Chill, Tuning), 7.f);
    TestEqual(TEXT("Chill keeps the minimum speed."), CombatStatusRules::ChilledSpeed(2.f, Chill, Tuning), 1.f);
    TestEqual(TEXT("Chill never raises a slower unit."), CombatStatusRules::ChilledSpeed(0.5f, Chill, Tuning), 0.5f);
    CombatStatusRules::AdvancePlanningBoundary(Chill);
    TestTrue(TEXT("Chill is still active on the second boundary."), CombatStatusRules::Has(Chill, Status_Chilled));
    CombatStatusRules::AdvancePlanningBoundary(Chill);
    TestFalse(TEXT("Chill expires on the third boundary."), CombatStatusRules::Has(Chill, Status_Chilled));

    // Timed chill: every application expires on its own second, and consumed chill leaves the oldest stack first.
    // 시간제 냉각은 건 만큼 각자 1초 뒤 풀리며 소모한 냉각은 오래된 것부터 빠집니다.
    TArray<CombatStatusRules::FChillStack> Stacks;
    const auto ChillAt = [&](double Now) { CombatStatusRules::AdvanceChill(Chill, Stacks, Now, 1.0); return CombatStatusRules::GetValue(Chill, Status_Chilled); };
    TestFalse(TEXT("냉각이 없으면 바뀌지 않음"), CombatStatusRules::AdvanceChill(Chill, Stacks, 0.0, 1.0));
    CombatStatusRules::AddValueStatus(Chill, Status_Chilled, 2, Tuning);
    TestEqual(TEXT("첫 냉각 2"), ChillAt(0.0), 2);
    CombatStatusRules::AdvancePlanningBoundary(Chill, true);
    CombatStatusRules::AdvancePlanningBoundary(Chill, true);
    CombatStatusRules::AdvancePlanningBoundary(Chill, true);
    TestEqual(TEXT("시간제 냉각은 상태 경계로 풀리지 않음"), ChillAt(0.5), 2);
    CombatStatusRules::AddValueStatus(Chill, Status_Chilled, 3, Tuning);
    TestEqual(TEXT("다시 걸면 합산"), ChillAt(0.5), 5);
    TestEqual(TEXT("첫 냉각은 1초 직전까지 유지"), ChillAt(0.99), 5);
    TestEqual(TEXT("다시 걸어도 첫 냉각은 1초에 풀림"), ChillAt(1.0), 3);
    TestEqual(TEXT("두 번째 냉각은 1.5초에 풀림"), ChillAt(1.5), 0);
    TestTrue(TEXT("모두 풀리면 상태와 기록을 제거"), Chill.IsEmpty() && Stacks.IsEmpty());
    CombatStatusRules::AddValueStatus(Chill, Status_Chilled, 2, Tuning);
    ChillAt(2.0);
    CombatStatusRules::AddValueStatus(Chill, Status_Chilled, 2, Tuning);
    ChillAt(2.5);
    Chill[0].Value -= 3;
    TestEqual(TEXT("3을 소모하면 1이 남음"), ChillAt(2.6), 1);
    TestEqual(TEXT("소모는 오래된 냉각부터이므로 남은 1은 유지"), ChillAt(3.0), 1);
    TestEqual(TEXT("남은 냉각은 자기 시각에 풀림"), ChillAt(3.5), 0);
    CombatStatusRules::AddValueStatus(Chill, Status_Chilled, 2, Tuning);
    ChillAt(4.0);
    CombatStatusRules::Remove(Chill, Status_Chilled);
    TestTrue(TEXT("정화하면 기록도 비움"), CombatStatusRules::AdvanceChill(Chill, Stacks, 4.1, 1.0) && Stacks.IsEmpty());

    FCombatStatusEntry Stun;
    Stun.Status = Status_Stunned;
    Stun.Value = 1;
    TestFalse(TEXT("Stun never persists as an entry."), CombatStatusRules::IsValidEntry(Stun));
    TestEqual(TEXT("지원하는 상태이상 수"), CombatStatusRules::SupportedStatuses().Num(), 6);
    const FGameplayTag Expected[] = {Status_Burning, Status_Poisoned, Status_Bleeding, Status_Chilled, Status_Stunned, Status_Shocked};
    for (const FGameplayTag& Status : Expected) TestTrue(*Status.ToString(), CombatStatusRules::IsSupportedStatus(Status));
    return true;
}

#endif
