#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatReport.h"

class UButton;
class UImage;

// The six statistics shown by the live meter and the result analysis, in display order.
// 실시간 미터와 결과 분석표가 표시하는 통계 여섯 가지이며 표시 순서와 같습니다.
enum class ECombatStatMetric : uint8
{
    Dealt,
    Taken,
    Healing,
    Shield,
    Absorbed,
    Kills
};

// Read-only presentation of the combat report shared by the live meter and the result analysis.
// 실시간 미터와 결과 분석표가 함께 쓰는 전투 기록의 읽기 전용 표시 규칙입니다.
namespace CombatStats
{
    constexpr int32 MetricCount = 6;

    struct FEntry
    {
        int32 Unit = INDEX_NONE;
        float Value = 0.f;
    };

    // PvE monsters of one species; a group with one member is shown as that unit.
    // 같은 종의 PvE 몬스터 묶음이며 구성원이 하나면 그 유닛으로 표시합니다.
    struct FGroup
    {
        FName MonsterId;
        FString Name;
        float Value = 0.f;
        TArray<FEntry> Members;
    };

    struct FEffect
    {
        FString Name;
        ECombatReportOrigin Origin = ECombatReportOrigin::Skill;
        FName OriginId;

        // Target unit of a per-target row.
        // 대상별 행의 대상 유닛입니다.
        int32 Unit = INDEX_NONE;
        float Amount = 0.f;
        float MaxHit = 0.f;
        int32 Hits = 0;
        int32 Uses = 0;
    };

    // Everything one unit caused, split so that every effect appears once in each list it belongs to.
    // 유닛 하나가 일으킨 효과 전체이며 효과마다 해당하는 목록에 한 번씩만 들어갑니다.
    struct FBreakdown
    {
        TArray<FEffect> Origins;
        TArray<FEffect> Damage;
        TArray<FEffect> Targets;
        TArray<FEffect> Healing;
        TArray<FEffect> Shields;
        float Dealt = 0.f;
        float Healed = 0.f;
        float Shielded = 0.f;
    };

    PROJECTA_API FText MetricLabel(ECombatStatMetric Metric);
    PROJECTA_API FLinearColor MetricColor(ECombatStatMetric Metric);
    PROJECTA_API void SetMetricIcon(UImage* Image, ECombatStatMetric Metric, float Size);
    PROJECTA_API FText OriginLabel(ECombatReportOrigin Origin);
    PROJECTA_API float MetricValue(const FCombatReportTotals& Totals, ECombatStatMetric Metric);

    // Thousands separators, with one decimal only below one hundred.
    // 천 단위 구분 기호를 쓰고 100 미만일 때만 소수 한 자리를 표시합니다.
    PROJECTA_API FText Number(float Value);

    // Zero when the total is zero, so an empty team never divides by zero.
    // 합계가 0이면 0을 돌려주어 기록이 없는 진영에서도 0으로 나누지 않습니다.
    PROJECTA_API float Share(float Value, float Total);
    PROJECTA_API FText Percent(float Ratio);
    PROJECTA_API FText Duration(double Seconds);

    // Units sharing a name are numbered in report order.
    // 이름이 같은 유닛은 기록 순서대로 번호를 붙입니다.
    PROJECTA_API FString UnitName(const TArray<FCombatReportUnit>& Units, int32 Index);

    // One team sorted by value, highest first; ties keep report order.
    // 한 진영을 수치 내림차순으로 정렬하며 같은 값은 기록 순서를 유지합니다.
    PROJECTA_API float RankTeam(const TArray<FCombatReportUnit>& Units, const TArray<FCombatReportTotals>& Totals, bool bEnemy, ECombatStatMetric Metric, TArray<FEntry>& OutEntries);

    // Ranked entries folded by monster species; units without a monster id stay on their own.
    // 정렬한 항목을 몬스터 종별로 묶으며 몬스터 ID가 없는 유닛은 따로 둡니다.
    PROJECTA_API void GroupSpecies(const TArray<FCombatReportUnit>& Units, const TArray<FEntry>& Entries, TArray<FGroup>& OutGroups);

    PROJECTA_API FBreakdown Describe(const FCombatReport& Report, int32 Unit);

    // Damage nobody is credited with: sudden-death exhaustion, and statuses whose applier is unknown or shared.
    // 누구에게도 귀속하지 않은 피해이며 서든데스 탈진과 부여자를 알 수 없거나 여럿인 상태이상입니다.
    PROJECTA_API void Unattributed(const FCombatReport& Report, float& OutEnvironment, float& OutStatus);

    // Icon of one effect row from existing skill, status and equipment art.
    // 기존 스킬·상태이상·장비 그림에서 효과 행의 아이콘을 고릅니다.
    PROJECTA_API void SetEffectIcon(UImage* Image, const FEffect& Effect, float Size);

    // Borderless button for rows and small icon controls: invisible at rest, lightly tinted on hover.
    // 행과 작은 아이콘 조작에 쓰는 테두리 없는 버튼이며 평소에는 보이지 않고 올려 두면 옅게 밝아집니다.
    PROJECTA_API void StyleFlatButton(UButton* Button);
}
