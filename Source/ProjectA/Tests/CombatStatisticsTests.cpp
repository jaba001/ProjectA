#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatReport.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusRules.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "GAS/Effect/GE_Heal.h"
#include "GAS/Effect/GE_Shield.h"
#include "Game/Run/RunSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/ProjectATestWorld.h"
#include "UI/Combat/CombatStatPresentation.h"
#include "UObject/StrongObjectPtr.h"
#include "Unit/PlayerUnit.h"

namespace CombatStatisticsTests
{
    FCombatReportEvent Hit(float Amount, float Absorbed = 0.f, bool bKill = false)
    {
        FCombatReportEvent Event;
        Event.Amount = Amount;
        Event.Absorbed = Absorbed;
        Event.bKill = bKill;
        return Event;
    }

    float Sum(const TArray<CombatStats::FEffect>& Effects)
    {
        float Total = 0.f;
        for (const CombatStats::FEffect& Effect : Effects) Total += Effect.Amount;
        return Total;
    }

    bool SameTotals(const TArray<FCombatReportTotals>& Left, const TArray<FCombatReportTotals>& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FCombatReportTotals::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    }

    const CombatStats::FEffect* Find(const TArray<CombatStats::FEffect>& Effects, const TCHAR* Name)
    {
        return Effects.FindByPredicate([Name](const CombatStats::FEffect& Effect) { return Effect.Name == Name; });
    }

    // One applier's part of a status as a fraction of all its parts.
    // 한 유닛이 건 상태의 몫을 전체 몫에 대한 비율로 돌려줍니다.
    float Ratio(TConstArrayView<FCombatStatusShare> Shares, int32 UnitId)
    {
        float Total = 0.f;
        float Own = 0.f;
        for (const FCombatStatusShare& Share : Shares)
        {
            Total += Share.Weight;
            if (Share.UnitId == UnitId) Own += Share.Weight;
        }
        return Total > 0.f ? Own / Total : 0.f;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatStatisticsAggregationTest, "ProjectA.Combat.Statistics.Aggregation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatStatisticsAggregationTest::RunTest(const FString& Parameters)
{
    using namespace CombatStatisticsTests;
    FCombatReport Report;
    Report.Units.SetNum(5);
    Report.Units[0].Name = TEXT("전사");
    Report.Units[1].Name = TEXT("궁수");
    for (int32 Index = 2; Index < 5; ++Index) Report.Units[Index].bEnemy = true;
    Report.Units[2].Name = Report.Units[3].Name = TEXT("슬라임");
    Report.Units[2].MonsterId = Report.Units[3].MonsterId = TEXT("Slime");
    Report.Units[4].Name = TEXT("두목");
    Report.Units[4].MonsterId = TEXT("Boss");
    const FName Slash(TEXT("Skill.Test.Slash"));
    Report.Record(0, 2, TEXT("강타"), ECombatReportKind::Damage, Hit(30.f), ECombatReportOrigin::Skill, Slash);
    Report.Record(0, 2, TEXT("강타"), ECombatReportKind::Damage, Hit(50.f, 0.f, true), ECombatReportOrigin::Skill, Slash);
    Report.Record(0, 3, TEXT("기본 공격"), ECombatReportKind::Damage, Hit(12.f), ECombatReportOrigin::BasicAttack, TEXT("Skill.AI.Fallback"));
    Report.Record(0, 3, TEXT("장비 효과"), ECombatReportKind::Damage, Hit(8.f), ECombatReportOrigin::Passive);
    Report.Record(0, 4, TEXT("화상"), ECombatReportKind::Damage, Hit(6.f), ECombatReportOrigin::Status, TEXT("Status.Burning"));
    Report.Record(0, 4, TEXT("가시 반사"), ECombatReportKind::Damage, Hit(4.f), ECombatReportOrigin::Reflect);
    Report.Record(INDEX_NONE, 0, TEXT("탈진"), ECombatReportKind::Damage, Hit(5.f), ECombatReportOrigin::Environment);
    Report.Record(INDEX_NONE, 4, TEXT("중독"), ECombatReportKind::Damage, Hit(7.f), ECombatReportOrigin::Status, TEXT("Status.Poisoned"));
    Report.Record(1, 0, TEXT("치유"), ECombatReportKind::Heal, Hit(20.f), ECombatReportOrigin::Skill, TEXT("Skill.Test.Heal"));
    Report.Record(1, 0, TEXT("수호"), ECombatReportKind::Shield, Hit(15.f), ECombatReportOrigin::Skill, TEXT("Skill.Test.Ward"));
    Report.Record(4, 0, TEXT("내려찍기"), ECombatReportKind::Damage, Hit(10.f, 15.f), ECombatReportOrigin::Skill, TEXT("Skill.Test.Smash"));
    for (int32 Use = 0; Use < 3; ++Use) Report.RecordUse(0, Slash, TEXT("강타"));
    Report.RecordUse(0, TEXT("Skill.Test.Miss"), TEXT("헛손질"));
    Report.RecordUse(1, TEXT("Skill.Test.Heal"), TEXT("치유"));

    const TArray<FCombatReportTotals> Totals = Report.Totals();
    TestTrue(TEXT("누적 합계는 집계 행을 다시 더한 값과 같다"), SameTotals(Totals, Report.RebuildTotals()));
    TestEqual(TEXT("전사가 가한 피해"), Totals[0].Dealt, 110.f);
    TestEqual(TEXT("환경 피해는 받은 피해에만 들어간다"), Totals[0].Taken, 15.f);
    TestEqual(TEXT("보호막이 흡수한 피해는 따로 센다"), Totals[0].Absorbed, 15.f);
    TestEqual(TEXT("회복량"), Totals[1].Healing, 20.f);
    TestEqual(TEXT("보호막 제공량"), Totals[1].Shield, 15.f);
    TestEqual(TEXT("처치 수"), Totals[0].Kills, 1);
    TestEqual(TEXT("부여자가 없는 지속 피해도 받은 피해에 넣는다"), Totals[4].Taken, 17.f);
    float Dealt = 0.f;
    for (const FCombatReportTotals& Each : Totals) Dealt += Each.Dealt;
    TestEqual(TEXT("환경·무귀속 피해는 누구의 가한 피해도 아니다"), Dealt, 120.f);
    float Environment = 0.f;
    float Status = 0.f;
    CombatStats::Unattributed(Report, Environment, Status);
    TestEqual(TEXT("환경 피해 합계"), Environment, 5.f);
    TestEqual(TEXT("무귀속 지속 피해 합계"), Status, 7.f);

    // Every hit belongs to exactly one origin, one effect and one target, so each list adds up to the unit's total.
    // 모든 피해는 출처·효과·대상에 하나씩만 속하므로 목록마다 합이 유닛 합계와 같습니다.
    const CombatStats::FBreakdown Breakdown = CombatStats::Describe(Report, 0);
    TestEqual(TEXT("상세 합계"), Breakdown.Dealt, Totals[0].Dealt);
    TestEqual(TEXT("출처별 합"), Sum(Breakdown.Origins), Totals[0].Dealt);
    TestEqual(TEXT("효과별 합"), Sum(Breakdown.Damage), Totals[0].Dealt);
    TestEqual(TEXT("대상별 합"), Sum(Breakdown.Targets), Totals[0].Dealt);
    TestEqual(TEXT("출처 다섯 가지"), Breakdown.Origins.Num(), 5);
    TestTrue(TEXT("가장 큰 출처가 먼저"), Breakdown.Origins[0].Origin == ECombatReportOrigin::Skill && Breakdown.Origins[0].Amount == 80.f);
    const CombatStats::FEffect* Strike = Find(Breakdown.Damage, TEXT("강타"));
    if (!TestNotNull(TEXT("스킬 행"), Strike)) return false;
    TestEqual(TEXT("스킬 사용 횟수"), Strike->Uses, 3);
    TestEqual(TEXT("스킬 적중 횟수"), Strike->Hits, 2);
    TestEqual(TEXT("최대 단일 피해"), Strike->MaxHit, 50.f);
    const CombatStats::FEffect* Miss = Find(Breakdown.Damage, TEXT("헛손질"));
    TestTrue(TEXT("한 번도 맞지 않은 스킬도 사용 횟수를 남긴다"), Miss && Miss->Uses == 1 && Miss->Hits == 0 && Miss->Amount == 0.f);
    const CombatStats::FBreakdown Support = CombatStats::Describe(Report, 1);
    TestTrue(TEXT("효과별 회복"), Support.Healing.Num() == 1 && Support.Healed == 20.f && Support.Healing[0].Uses == 1);
    TestTrue(TEXT("효과별 보호막"), Support.Shields.Num() == 1 && Support.Shielded == 15.f);
    TestTrue(TEXT("지원 효과는 피해 목록에 넣지 않는다"), Support.Damage.IsEmpty() && Support.Dealt == 0.f);

    // Ranking and the shared scale of the two sides.
    // 순위와 양쪽 진영이 함께 쓰는 기준입니다.
    TArray<CombatStats::FEntry> Allies;
    TArray<CombatStats::FEntry> Enemies;
    TestEqual(TEXT("아군 합계"), CombatStats::RankTeam(Report.Units, Totals, false, ECombatStatMetric::Dealt, Allies), 110.f);
    TestEqual(TEXT("적군 받은 피해 합계"), CombatStats::RankTeam(Report.Units, Totals, true, ECombatStatMetric::Taken, Enemies), 117.f);
    TestTrue(TEXT("아군 내림차순"), Allies.Num() == 2 && Allies[0].Unit == 0 && Allies[1].Unit == 1);
    TestTrue(TEXT("적군 내림차순"), Enemies.Num() == 3 && Enemies[0].Unit == 2 && Enemies[1].Unit == 3 && Enemies[2].Unit == 4);
    TArray<CombatStats::FGroup> Groups;
    CombatStats::GroupSpecies(Report.Units, Enemies, Groups);
    if (!TestEqual(TEXT("같은 종은 한 묶음"), Groups.Num(), 2)) return false;
    TestTrue(TEXT("종별 합산"), Groups[0].MonsterId == TEXT("Slime") && Groups[0].Value == 100.f && Groups[0].Members.Num() == 2);
    TestEqual(TEXT("한 마리뿐인 종은 유닛 이름"), Groups[1].Name, FString(TEXT("두목")));
    TestEqual(TEXT("같은 이름에는 번호를 붙인다"), CombatStats::UnitName(Report.Units, 3), FString(TEXT("슬라임 2")));
    // A mirror match repeats names across the two sides; only the side holding the duplicates numbers them.
    // 같은 편성끼리 싸우면 양 진영에 같은 이름이 있으며 번호는 이름이 겹치는 진영 안에서만 붙입니다.
    TArray<FCombatReportUnit> Mirror;
    Mirror.SetNum(3);
    for (FCombatReportUnit& Unit : Mirror) Unit.Name = TEXT("전사 1");
    Mirror[1].bEnemy = Mirror[2].bEnemy = true;
    TestEqual(TEXT("상대 진영의 같은 이름은 번호를 붙이지 않는다"), CombatStats::UnitName(Mirror, 0), FString(TEXT("전사 1")));
    TestEqual(TEXT("숫자로 끝나는 이름의 번호는 괄호에 넣는다"), CombatStats::UnitName(Mirror, 2), FString(TEXT("전사 1 (2)")));
    CombatStats::GroupSpecies(Report.Units, Allies, Groups);
    TestEqual(TEXT("캐릭터는 묶지 않는다"), Groups.Num(), 2);

    // An effect several units caused together is divided in the ratio of their parts, and the kill goes to the largest part.
    // 여러 유닛이 함께 일으킨 효과는 몫의 비율로 나누고 처치는 가장 큰 몫이 가져갑니다.
    FCombatReport Shared;
    Shared.Units.SetNum(3);
    Shared.Units[2].bEnemy = true;
    const FCombatReportCredit Both[] = {{0, 6.f}, {1, 4.f}};
    Shared.RecordShared(Both, 2, TEXT("화상"), ECombatReportKind::Damage, Hit(10.f, 5.f, true), ECombatReportOrigin::Status, TEXT("Status.Burning"));
    TestEqual(TEXT("몫이 큰 유닛의 가한 피해"), Shared.Totals()[0].Dealt, 6.f);
    TestEqual(TEXT("몫이 작은 유닛의 가한 피해"), Shared.Totals()[1].Dealt, 4.f);
    TestEqual(TEXT("나눈 피해의 합은 받은 피해와 같다"), Shared.Totals()[2].Taken, 10.f);
    TestEqual(TEXT("나눈 흡수량의 합은 흡수량과 같다"), Shared.Totals()[2].Absorbed, 5.f);
    TestTrue(TEXT("처치는 가장 큰 몫이 가져간다"), Shared.Totals()[0].Kills == 1 && Shared.Totals()[1].Kills == 0);
    const FCombatReportCredit Partly[] = {{INDEX_NONE, 3.f}, {1, 1.f}, {0, 0.f}};
    Shared.RecordShared(Partly, 2, TEXT("중독"), ECombatReportKind::Damage, Hit(8.f), ECombatReportOrigin::Status, TEXT("Status.Poisoned"));
    TestEqual(TEXT("귀속하지 않는 몫은 누구의 가한 피해도 아니다"), Shared.Totals()[1].Dealt, 6.f);
    TestEqual(TEXT("몫이 0인 유닛은 받지 않는다"), Shared.Totals()[0].Dealt, 6.f);
    TestEqual(TEXT("귀속하지 않는 몫도 받은 피해에 넣는다"), Shared.Totals()[2].Taken, 18.f);
    Shared.RecordShared(TConstArrayView<FCombatReportCredit>(), 2, TEXT("중독"), ECombatReportKind::Damage, Hit(2.f), ECombatReportOrigin::Status, TEXT("Status.Poisoned"));
    TestEqual(TEXT("몫이 없으면 받은 피해에만 넣는다"), Shared.Totals()[2].Taken, 20.f);
    TestTrue(TEXT("나눈 기록도 누적 합계와 집계 행이 일치한다"), SameTotals(Shared.Totals(), Shared.RebuildTotals()));
    const TArray<FCombatReportTotals> TotalsBeforeLinks = Shared.Totals();
    Shared.RecordLink(0, 1, ECombatLinkKind::Absorbed, 4.f);
    Shared.RecordLink(0, 1, ECombatLinkKind::Absorbed, 3.f);
    Shared.RecordLink(1, 0, ECombatLinkKind::SharedDamage, 1.f);
    Shared.RecordLink(0, 1, ECombatLinkKind::BonusDamage, 5.f);
    Shared.RecordLink(0, 1, ECombatLinkKind::TwinBoost);
    Shared.RecordLink(0, 1, ECombatLinkKind::GuardianBoost);
    Shared.RecordLink(0, 2, ECombatLinkKind::TwinBoost);
    Shared.RecordLink(0, 0, ECombatLinkKind::TwinBoost);
    Shared.RecordLink(INDEX_NONE, 1, ECombatLinkKind::TwinBoost);
    Shared.RecordLink(0, 1, ECombatLinkKind::Absorbed, -1.f);
    TestEqual(TEXT("동료 관계만 종류별로 합산"), Shared.PartyLinks.Num(), 5);
    if (!Shared.PartyLinks.IsEmpty()) TestEqual(TEXT("같은 동료의 보호막 흡수량"), Shared.PartyLinks[0].Amount, 7.f);
    TestTrue(TEXT("연계 기록은 총량에 다시 더하지 않음"), SameTotals(TotalsBeforeLinks, Shared.Totals()) && SameTotals(TotalsBeforeLinks, Shared.RebuildTotals()));

    // An empty side must not divide by zero.
    // 기록이 없는 진영에서도 0으로 나누지 않습니다.
    TestEqual(TEXT("합계가 0이면 점유율 0"), CombatStats::Share(0.f, 0.f), 0.f);
    TestEqual(TEXT("점유율"), CombatStats::Share(25.f, 100.f), 0.25f);
    TestEqual(TEXT("천 단위 구분"), CombatStats::Number(1234567.f).ToString(), FString(TEXT("1,234,567")));
    TestEqual(TEXT("전투 시간"), CombatStats::Duration(83.4).ToString(), FString(TEXT("1분 23초")));

    // The timeline keeps its cap while the totals keep every hit.
    // 시간순 기록은 상한을 지키고 합계는 모든 피해를 유지합니다.
    for (int32 Index = 0; Index < FCombatReport::MaxEvents + 40; ++Index) Report.Record(1, 4, TEXT("연사"), ECombatReportKind::Damage, Hit(2.f), ECombatReportOrigin::Skill, TEXT("Skill.Test.Volley"));
    TestEqual(TEXT("시간순 기록 상한"), Report.Events.Num(), FCombatReport::MaxEvents);
    TestEqual(TEXT("상한을 넘긴 피해도 합계에 남는다"), Report.Totals()[1].Dealt, (FCombatReport::MaxEvents + 40) * 2.f);
    TestTrue(TEXT("상한 이후에도 누적 합계와 다시 더한 합계가 같다"), SameTotals(Report.Totals(), Report.RebuildTotals()));

    // Totals missing from a record are rebuilt from its lines instead of reading as zero.
    // 기록에 합계가 없으면 0으로 읽지 않고 집계 행에서 다시 만듭니다.
    FCombatReport Bare = Report;
    Bare.UnitTotals.Reset();
    TestTrue(TEXT("합계가 없는 기록"), SameTotals(Bare.Totals(), Report.Totals()));

    // Basic attacks are told apart by the skill's own tags, not by its name.
    // 기본 공격은 스킬 이름이 아니라 스킬의 태그로 구분합니다.
    TestTrue(TEXT("AI 대체 행동은 기본 공격"), UCombatEffectLibrary::IsBasicAction(FGameplayTagContainer(ProjectACombatTags::Skill_AI_Fallback)));
    TestTrue(TEXT("연속 사용 가능 기본기는 기본 공격"), UCombatEffectLibrary::IsBasicAction(FGameplayTagContainer(ProjectACombatTags::Skill_Repeatable)));
    TestFalse(TEXT("그 밖의 스킬"), UCombatEffectLibrary::IsBasicAction(FGameplayTagContainer(ProjectACombatTags::Skill_Element_Fire)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatStatisticsCostTest, "ProjectA.Combat.Statistics.Cost", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatStatisticsCostTest::RunTest(const FString& Parameters)
{
    using namespace CombatStatisticsTests;
    // A long four-on-four combat: every unit hits every opponent with twelve different effects.
    // 긴 4대4 전투를 가정해 모든 유닛이 모든 상대를 열두 가지 효과로 공격합니다.
    constexpr int32 Records = 20000;
    FCombatReport Report;
    Report.Units.SetNum(8);
    for (int32 Index = 0; Index < 8; ++Index)
    {
        Report.Units[Index].Name = FString::Printf(TEXT("유닛 %d"), Index);
        Report.Units[Index].bEnemy = Index >= 4;
    }
    TArray<FString> Actions;
    TArray<FName> Ids;
    for (int32 Index = 0; Index < 12; ++Index)
    {
        Actions.Add(FString::Printf(TEXT("효과 %d"), Index));
        Ids.Add(FName(*FString::Printf(TEXT("Skill.Test.Cost%d"), Index)));
    }
    const double RecordStart = FPlatformTime::Seconds();
    for (int32 Index = 0; Index < Records; ++Index)
    {
        const int32 Source = Index % 8;
        Report.Record(Source, (Source < 4 ? 4 : 0) + (Source + Index / 8) % 4, Actions[Index % 12], ECombatReportKind::Damage, Hit(3.f), ECombatReportOrigin::Skill, Ids[Index % 12]);
    }
    const double RecordSeconds = FPlatformTime::Seconds() - RecordStart;
    TestEqual(TEXT("모든 기록이 합계에 남는다"), Report.TotalEvents, Records);
    TestTrue(TEXT("긴 전투에서도 누적 합계와 다시 더한 합계가 같다"), SameTotals(Report.Totals(), Report.RebuildTotals()));

    // What the meter does when the totals change, and what the analysis does when a unit is opened.
    // 합계가 바뀔 때 미터가 하는 일과 유닛을 열 때 분석이 하는 일입니다.
    constexpr int32 Reads = 1000;
    TArray<CombatStats::FEntry> Entries;
    float Ranked = 0.f;
    const double RankStart = FPlatformTime::Seconds();
    for (int32 Index = 0; Index < Reads; ++Index) Ranked += CombatStats::RankTeam(Report.Units, Report.Totals(), Index % 2 == 1, ECombatStatMetric::Dealt, Entries);
    const double RankSeconds = FPlatformTime::Seconds() - RankStart;
    float Described = 0.f;
    const double DescribeStart = FPlatformTime::Seconds();
    for (int32 Index = 0; Index < Reads; ++Index) Described += CombatStats::Describe(Report, Index % 8).Dealt;
    const double DescribeSeconds = FPlatformTime::Seconds() - DescribeStart;
    TestEqual(TEXT("순위 합계"), Ranked, Records * 3.f / 2.f * Reads);
    TestEqual(TEXT("상세 합계"), Described, Records * 3.f / 8.f * Reads);
    AddInfo(FString::Printf(TEXT("전투 통계 비용: 기록 %d건 %.1fms(건당 %.2fμs), 집계 행 %d개, 미터 순위 계산 %.2fμs/회, 유닛 상세 계산 %.1fμs/회"),
        Records, RecordSeconds * 1000.0, RecordSeconds * 1000000.0 / Records, Report.Lines.Num(), RankSeconds * 1000000.0 / Reads, DescribeSeconds * 1000000.0 / Reads));
    // A generous ceiling that only an accidental per-record scan of the whole combat would break.
    // 기록할 때마다 전투 전체를 훑는 실수가 생겼을 때만 넘는 넉넉한 상한입니다.
    TestTrue(TEXT("기록 비용이 전투 길이에 비례해 늘지 않는다"), RecordSeconds < 1.0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatStatisticsApplierTest, "ProjectA.Combat.Statistics.StatusApplier", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatStatisticsApplierTest::RunTest(const FString& Parameters)
{
    using namespace CombatStatisticsTests;
    using namespace CombatStatusRules;
    const FTuning Tuning;
    const FGameplayTag Burn = ProjectACombatTags::Status_Burning;
    const FGameplayTag Poison = ProjectACombatTags::Status_Poisoned;
    TArray<FCombatStatusEntry> Entries;
    AddValueStatus(Entries, Burn, 5, Tuning, 1);
    AddValueStatus(Entries, Burn, 3, Tuning, 1);
    AddValueStatus(Entries, Burn, 1, Tuning);
    TestTrue(TEXT("한 유닛이 건 상태는 그 유닛의 몫뿐이다"), GetShares(Entries, Burn).Num() == 1 && Ratio(GetShares(Entries, Burn), 1) == 1.f);
    const FRoundEndDamageList Single = TickRoundEnd(Entries, Tuning);
    TestTrue(TEXT("지속 피해에 건 유닛을 싣는다"), Single.Num() == 1 && Single[0].Amount == 9 && Ratio(Single[0].Shares, 1) == 1.f);

    // Burn 9 decays to 3, so a second unit adding 1 holds a quarter of the 4 that burn now.
    // 화상 9는 3으로 줄어 있으므로 다른 유닛이 1을 더하면 지금 타는 4 중 4분의 1이 그 유닛의 몫입니다.
    TestEqual(TEXT("줄어든 화상"), GetValue(Entries, Burn), 3);
    AddValueStatus(Entries, Burn, 1, Tuning, 2);
    TestEqual(TEXT("먼저 건 유닛의 몫"), Ratio(GetShares(Entries, Burn), 1), 0.75f);
    TestEqual(TEXT("나중에 건 유닛의 몫"), Ratio(GetShares(Entries, Burn), 2), 0.25f);
    const FRoundEndDamageList Stacked = TickRoundEnd(Entries, Tuning);
    TestTrue(TEXT("중첩한 상태의 지속 피해는 유닛별 몫을 싣는다"), Stacked.Num() == 1 && Stacked[0].Amount == 4 && Stacked[0].Shares.Num() == 2);

    // Decay leaves the ratio alone; a new stack moves it only by what it adds, and a kept value does not move it.
    // 줄어들 때는 비율이 그대로이고 새로 중첩하면 더한 만큼만 바뀌며 유지 효과로 더한 수치는 비율을 바꾸지 않습니다.
    TestEqual(TEXT("다시 줄어든 화상"), GetValue(Entries, Burn), 1);
    TestEqual(TEXT("줄어도 비율은 그대로"), Ratio(GetShares(Entries, Burn), 1), 0.75f);
    AddValueStatus(Entries, Burn, 3, Tuning, 2);
    TestEqual(TEXT("다시 중첩한 뒤 먼저 건 유닛의 몫"), Ratio(GetShares(Entries, Burn), 1), 0.1875f);
    AddValueStatus(Entries, Burn, 2, Tuning);
    TestEqual(TEXT("유지 효과는 비율을 바꾸지 않는다"), Ratio(GetShares(Entries, Burn), 1), 0.1875f);
    Remove(Entries, Burn);
    AddValueStatus(Entries, Burn, 4, Tuning, 2);
    TestTrue(TEXT("없어진 뒤 다시 걸면 새로 건 유닛의 몫뿐이다"), GetShares(Entries, Burn).Num() == 1 && Ratio(GetShares(Entries, Burn), 2) == 1.f);
    TestTrue(TEXT("없는 상태에는 몫이 없다"), GetShares(Entries, Poison).IsEmpty());

    // A value nobody is credited with stays uncredited when a unit stacks on top of it.
    // 누구에게도 귀속하지 않는 수치는 다른 유닛이 그 위에 중첩해도 귀속하지 않습니다.
    AddValueStatus(Entries, Poison, 3, Tuning);
    TestTrue(TEXT("건 유닛을 모르는 상태에는 몫이 없다"), GetShares(Entries, Poison).IsEmpty());
    AddValueStatus(Entries, Poison, 1, Tuning, 2);
    TestEqual(TEXT("모르는 수치는 귀속하지 않는 몫으로 남는다"), Ratio(GetShares(Entries, Poison), UnknownApplier), 0.75f);
    TestEqual(TEXT("그 위에 중첩한 유닛의 몫"), Ratio(GetShares(Entries, Poison), 2), 0.25f);

    // A status that ended on its last tick gets its appliers back when an effect keeps it alive.
    // 마지막 피해로 끝난 상태를 유지 효과가 되살리면 그때의 건 유닛들도 되살립니다.
    TArray<FCombatStatusEntry> Kept;
    AddValueStatus(Kept, Poison, 1, Tuning, 1);
    const FRoundEndDamageList Final = TickRoundEnd(Kept, Tuning);
    if (!TestTrue(TEXT("마지막 피해 뒤 상태가 끝난다"), Final.Num() == 1 && !Has(Kept, Poison))) return false;
    KeepValueStatus(Kept, Poison, 1, Tuning, Final[0].Shares);
    TestEqual(TEXT("유지 효과가 끝난 상태의 건 유닛을 되살린다"), Ratio(GetShares(Kept, Poison), 1), 1.f);

    // The parts survive the combat checkpoint, and a damaged part is rejected on load.
    // 몫은 전투 체크포인트 저장을 거쳐도 유지되고 손상된 몫은 불러올 때 거부합니다.
    TStrongObjectPtr<URunSaveGame> Original(NewObject<URunSaveGame>());
    Original->CombatCheckpoint.Units.SetNum(1);
    Original->CombatCheckpoint.Units[0].Statuses = Entries;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("몫 저장"), UGameplayStatics::SaveGameToMemory(Original.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Loaded(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestTrue(TEXT("몫 불러오기"), Loaded && Loaded->CombatCheckpoint.Units.Num() == 1 && Loaded->CombatCheckpoint.Units[0].Statuses.Num() == 2)) return false;
    const TArray<FCombatStatusEntry>& Restored = Loaded->CombatCheckpoint.Units[0].Statuses;
    TestEqual(TEXT("저장한 몫을 그대로 불러온다"), Ratio(GetShares(Restored, Poison), 2), 0.25f);
    for (const FCombatStatusEntry& Entry : Restored) TestTrue(TEXT("불러온 상태가 유효하다"), IsValidEntry(Entry));
    FCombatStatusEntry Broken = Restored[0];
    if (!TestEqual(TEXT("불러온 화상의 몫"), Broken.Shares.Num(), 1)) return false;
    Broken.Shares[0].Weight = -1.f;
    TestFalse(TEXT("음수 몫은 거부한다"), IsValidEntry(Broken));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatStatisticsAttributionTest, "ProjectA.Combat.Statistics.Attribution", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatStatisticsAttributionTest::RunTest(const FString& Parameters)
{
    using namespace CombatStatisticsTests;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!World) return false;
    ACombatRoundCoordinator* Coordinator = World->SpawnActor<ACombatRoundCoordinator>();
    if (!TestNotNull(TEXT("전투 조정자"), Coordinator)) return false;
    Coordinator->bAutoBattle = true;
    Coordinator->View.Phase = ECombatRoundPhase::Resolving;
    Coordinator->View.CombatId = FGuid::NewGuid();
    // Units 1 and 2 are allies, 3 through 8 are enemies. Each report index is the unit id minus one.
    // 유닛 1·2는 아군, 3~8은 적이며 기록 번호는 유닛 ID에서 1을 뺀 값입니다.
    TArray<APlayerUnit*> Units;
    for (int32 Index = 0; Index < 8; ++Index)
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        APlayerUnit* Unit = World->SpawnActor<APlayerUnit>(FVector(Index * 300.f, 0.f, 0.f), FRotator::ZeroRotator, Spawn);
        if (!TestNotNull(TEXT("유닛"), Unit)) return false;
        Unit->GetAbilitySystemComponent()->InitAbilityActorInfo(Unit, Unit);
        Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
        Unit->GetAttributeSet()->InitMaxHP(100.f);
        Unit->GetAttributeSet()->InitHP(100.f);
        Unit->UnitIndex = Index + 1;
        Units.Add(Unit);
        FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
        Entry.Unit = Unit;
        Entry.UnitId = Index + 1;
        Entry.bEnemy = Index >= 2;
        Entry.HP = 100.f;
        Coordinator->RegisterReportUnit(Index);
    }
    Coordinator->ResetAutoBattleRuntime();
    const FCombatReport& Report = Coordinator->CombatReport;

    // A direct hit larger than the remaining HP counts only the HP it removed; the shielded part is kept apart.
    // 남은 체력보다 큰 직접 피해는 실제로 줄인 체력만 세고 보호막이 막은 양은 따로 둡니다.
    Units[2]->GetAttributeSet()->SetHP(40.f);
    Units[2]->GetAttributeSet()->SetShield(10.f);
    TestTrue(TEXT("초과 피해 적용"), UCombatEffectLibrary::ApplyDamageToUnit(Units[0], Units[2], UGE_Damage::StaticClass(), 500.f));
    TestFalse(TEXT("대상 사망"), Units[2]->IsUnitAlive());
    TestEqual(TEXT("남은 체력만큼만 가한 피해"), Report.Totals()[0].Dealt, 40.f);
    TestEqual(TEXT("보호막 흡수량은 별도"), Report.Totals()[2].Absorbed, 10.f);
    TestEqual(TEXT("처치 수"), Report.Totals()[0].Kills, 1);

    // Healing counts the HP actually restored, and a shield counts what was granted.
    // 회복은 실제로 회복된 체력만, 보호막은 제공한 양을 셉니다.
    Units[1]->GetAttributeSet()->SetHP(90.f);
    TestTrue(TEXT("회복 적용"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Units[0], Units[1], UGE_Heal::StaticClass(), 50.f, FGameplayTagContainer(ProjectACombatTags::Skill_Effect_Heal)));
    TestEqual(TEXT("초과 회복 제외"), Report.Totals()[0].Healing, 10.f);
    TestTrue(TEXT("보호막 적용"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Units[1], Units[0], UGE_Shield::StaticClass(), 25.f, FGameplayTagContainer(ProjectACombatTags::Skill_Effect_Shield)));
    TestEqual(TEXT("보호막 제공량"), Report.Totals()[1].Shield, 25.f);
    TestEqual(TEXT("제공만 한 보호막은 흡수량이 아니다"), Report.Totals()[0].Absorbed, 0.f);

    // A burn applied by one unit is credited to it; the tick has no GAS source.
    // 한 유닛이 건 화상은 그 유닛에게 귀속하며 지속 피해에는 GAS 원인자가 없습니다.
    FCombatRoundUnitView& Burned = Coordinator->View.Units[3];
    CombatStatusRules::AddValueStatus(Burned.Statuses, ProjectACombatTags::Status_Burning, 12, Coordinator->StatusTuning, 2);
    Coordinator->ApplyRoundEndStatuses();
    TestEqual(TEXT("화상 피해는 건 유닛의 가한 피해"), Report.Totals()[1].Dealt, 12.f);
    const CombatStats::FBreakdown Applier = CombatStats::Describe(Report, 1);
    TestTrue(TEXT("상태이상 출처로 분류"), Applier.Origins.Num() == 1 && Applier.Origins[0].Origin == ECombatReportOrigin::Status && Applier.Origins[0].Amount == 12.f);

    // A burn stacked by two units is divided between them in the ratio of what each applied.
    // 두 유닛이 중첩한 화상은 각자 건 수치의 비율로 나눠 귀속합니다.
    CombatStatusRules::Remove(Burned.Statuses, ProjectACombatTags::Status_Burning);
    CombatStatusRules::AddValueStatus(Burned.Statuses, ProjectACombatTags::Status_Burning, 6, Coordinator->StatusTuning, 1);
    CombatStatusRules::AddValueStatus(Burned.Statuses, ProjectACombatTags::Status_Burning, 4, Coordinator->StatusTuning, 2);
    const float FirstBefore = Report.Totals()[0].Dealt;
    const float SecondBefore = Report.Totals()[1].Dealt;
    const float TakenBefore = Report.Totals()[3].Taken;
    Coordinator->ApplyRoundEndStatuses();
    TestEqual(TEXT("중첩 화상은 받은 피해에 전부 들어간다"), Report.Totals()[3].Taken, TakenBefore + 10.f);
    TestEqual(TEXT("화상 6을 건 유닛의 몫"), Report.Totals()[0].Dealt, FirstBefore + 6.f);
    TestEqual(TEXT("화상 4를 건 유닛의 몫"), Report.Totals()[1].Dealt, SecondBefore + 4.f);
    const float DealtBefore = Report.Totals()[0].Dealt + Report.Totals()[1].Dealt;

    // Sudden-death exhaustion is environment damage for everyone it hits.
    // 서든데스 탈진은 맞은 모두에게 환경 피해입니다.
    Units[0]->GetAttributeSet()->SetShield(0.f);
    for (int32 Index = 0; Index < 4; ++Index) Coordinator->ApplyStatusDamage(Index, nullptr, ProjectACombatTags::Skill_Effect_Damage_Exhaustion, 3.f, TEXT("탈진"));
    float Environment = 0.f;
    float Status = 0.f;
    CombatStats::Unattributed(Report, Environment, Status);
    TestEqual(TEXT("탈진은 환경 피해"), Environment, 9.f);
    TestEqual(TEXT("나눠 귀속한 지속 피해는 무귀속으로 남지 않는다"), Status, 0.f);
    TestEqual(TEXT("탈진은 가한 피해에 넣지 않는다"), Report.Totals()[0].Dealt + Report.Totals()[1].Dealt, DealtBefore);
    float SelfDealt = 0.f;
    for (int32 Index = 2; Index < 4; ++Index) SelfDealt += Report.Totals()[Index].Dealt;
    TestEqual(TEXT("피해자가 스스로 가한 피해로 세지 않는다"), SelfDealt, 0.f);

    // A stacked tick that kills divides only the HP it removed, and the larger part takes the kill.
    // 중첩한 지속 피해로 쓰러지면 실제로 줄인 체력만 나누고 처치는 더 큰 몫이 가져갑니다.
    CombatStatusRules::Remove(Burned.Statuses, ProjectACombatTags::Status_Burning);
    Units[3]->GetAttributeSet()->SetHP(8.f);
    CombatStatusRules::AddValueStatus(Burned.Statuses, ProjectACombatTags::Status_Burning, 9, Coordinator->StatusTuning, 2);
    CombatStatusRules::AddValueStatus(Burned.Statuses, ProjectACombatTags::Status_Burning, 3, Coordinator->StatusTuning, 1);
    const FCombatReportTotals Smaller = Report.Totals()[0];
    const FCombatReportTotals Larger = Report.Totals()[1];
    Coordinator->ApplyRoundEndStatuses();
    TestFalse(TEXT("중첩 화상으로 사망"), Units[3]->IsUnitAlive());
    TestEqual(TEXT("줄인 체력을 큰 몫에 나눈다"), Report.Totals()[1].Dealt, Larger.Dealt + 6.f);
    TestEqual(TEXT("줄인 체력을 작은 몫에 나눈다"), Report.Totals()[0].Dealt, Smaller.Dealt + 2.f);
    TestTrue(TEXT("처치는 큰 몫의 유닛이 가져간다"), Report.Totals()[1].Kills == Larger.Kills + 1 && Report.Totals()[0].Kills == Smaller.Kills);
    TestEqual(TEXT("화상 처치 효과도 큰 몫을 가진 유닛의 인덱스 사용"), Coordinator->TownStates[3].Killer, 1);

    // Exercise the bleed hit after its consumption and three simultaneous lethal ticks. Each target has only 5 HP left.
    // 출혈 소모 후 타격과 같은 시점에 쓰러지는 세 대상의 지속 피해를 확인합니다. 남은 HP는 각각 5입니다.
    const TArray<FCombatReportTotals> Before = Report.Totals();
    for (int32 Index = 4; Index < Units.Num(); ++Index) Units[Index]->GetAttributeSet()->SetHP(5.f);
    const auto Stack = [&](int32 Index, FGameplayTag Tag, int32 Amount, int32 CasterId)
    {
        CombatStatusRules::AddValueStatus(Coordinator->View.Units[Index].Statuses, Tag, Amount, Coordinator->StatusTuning, CasterId);
    };
    const FGameplayTag Bleed = ProjectACombatTags::Status_Bleeding;
    Stack(4, Bleed, 6, 1);
    Stack(4, Bleed, 4, 2);
    auto& Bleeding = Coordinator->View.Units[4].Statuses;
    const CombatStatusRules::FShares Credits = CombatStatusRules::GetShares(Bleeding, Bleed);
    CombatStatusRules::Remove(Bleeding, Bleed);
    CombatStatusRules::KeepValueStatus(Bleeding, Bleed, 9, Coordinator->StatusTuning, Credits);
    Coordinator->ApplyStatusDamage(4, nullptr, Bleed, 10.f, nullptr, nullptr, ECombatReportOrigin::Status, Credits);
    TestEqual(TEXT("출혈 처치자는 첫 번째 시전자"), Coordinator->TownStates[4].Killer, 0);

    // A stale burn owner cannot take an unattributed kill. An unknown largest share cannot pass its kill to a smaller known one.
    // 지난 화상 부여자가 무귀속 처치를 가져가거나 가장 큰 무귀속 몫의 처치가 작은 몫의 유닛에게 넘어가면 안 됩니다.
    Coordinator->Passives[5].BurnSource = 2;
    Stack(5, ProjectACombatTags::Status_Burning, 10, CombatStatusRules::KeepApplier);
    Stack(6, ProjectACombatTags::Status_Poisoned, 6, CombatStatusRules::UnknownApplier);
    Stack(6, ProjectACombatTags::Status_Poisoned, 4, 2);
    Stack(7, ProjectACombatTags::Status_Burning, 5, 2);
    Stack(7, ProjectACombatTags::Status_Burning, 5, 1);
    Coordinator->ApplyRoundEndStatuses();
    TestEqual(TEXT("화상 출처가 없으면 처치자 없음"), Coordinator->TownStates[5].Killer, static_cast<int32>(INDEX_NONE));
    TestEqual(TEXT("무귀속 몫이 더 큰 중독은 처치자 없음"), Coordinator->TownStates[6].Killer, static_cast<int32>(INDEX_NONE));
    TestEqual(TEXT("동률은 먼저 건 시전자가 처치"), Coordinator->TownStates[7].Killer, 1);
    const TArray<FCombatReportTotals> After = Report.Totals();
    for (int32 Index = 4; Index < Units.Num(); ++Index)
    {
        TestFalse(TEXT("남은 HP를 소진해 사망"), Units[Index]->IsUnitAlive());
        TestEqual(TEXT("잔여 HP만큼 받은 피해"), After[Index].Taken, 5.f);
    }
    TestEqual(TEXT("출혈 3과 동률 화상 2.5"), After[0].Dealt - Before[0].Dealt, 5.5f);
    TestEqual(TEXT("출혈 2와 중독 2와 동률 화상 2.5"), After[1].Dealt - Before[1].Dealt, 6.5f);
    TestEqual(TEXT("첫 번째 시전자의 출혈 처치 한 번"), After[0].Kills - Before[0].Kills, 1);
    TestEqual(TEXT("두 번째 시전자의 동률 처치 한 번"), After[1].Kills - Before[1].Kills, 1);
    CombatStats::Unattributed(Report, Environment, Status);
    TestEqual(TEXT("주인 없는 화상 5와 중독 3"), Status, 8.f);
    TestEqual(TEXT("무귀속 상태와 탈진 분리"), Environment, 9.f);

    // The live meter reads the same totals the result will show.
    // 실시간 미터는 결과 화면이 보여 줄 합계와 같은 값을 읽습니다.
    Coordinator->PublishLiveReport();
    TestEqual(TEXT("실시간 유닛 수"), Coordinator->GetLiveUnits().Num(), Units.Num());
    TestTrue(TEXT("실시간 합계와 최종 합계 일치"), SameTotals(Coordinator->GetLiveTotals(), Report.Totals()));
    TestTrue(TEXT("누적 합계와 다시 더한 합계 일치"), SameTotals(Report.Totals(), Report.RebuildTotals()));
    const int32 Published = Coordinator->PublishedReportEvents;
    Coordinator->PublishLiveReport();
    TestEqual(TEXT("변화가 없으면 다시 복사하지 않는다"), Coordinator->PublishedReportEvents, Published);
    Coordinator->CleanupUnits();
    return true;
}

#endif
