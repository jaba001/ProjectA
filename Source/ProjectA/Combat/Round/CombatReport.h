#pragma once

#include "CoreMinimal.h"
#include "CombatReport.generated.h"

UENUM()
enum class ECombatReportKind : uint8
{
    Damage,
    Heal,
    Shield
};

// Where one recorded effect came from. Every effect has exactly one origin, so a unit's origins always add up to its total.
// 기록한 효과 하나의 출처입니다. 효과마다 출처가 하나뿐이므로 유닛의 출처별 합은 항상 전체 합계와 같습니다.
UENUM()
enum class ECombatReportOrigin : uint8
{
    Skill,
    BasicAttack,
    Passive,
    Status,
    Reflect,
    Environment
};

// Report-only description of an effect; it never changes how the effect is applied.
// 전투 기록에만 쓰는 효과 설명이며 효과를 적용하는 방식은 바꾸지 않습니다.
struct FCombatReportSource
{
    ECombatReportOrigin Origin = ECombatReportOrigin::Skill;

    // Skill id or status tag that identifies the origin for icons and use counts.
    // 아이콘과 사용 횟수에 쓰는 스킬 ID 또는 상태 태그입니다.
    FName Id;

    // Round unit id credited in the report when it differs from the GAS instigator, such as the unit that applied a status.
    // GAS 원인자와 다른 유닛에게 기록을 귀속할 때 쓰는 라운드 유닛 ID이며 상태를 건 유닛이 그 예입니다.
    int32 CreditUnitId = INDEX_NONE;
};

USTRUCT()
struct PROJECTA_API FCombatReportUnit
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FString Name;

    UPROPERTY(SaveGame)
    bool bEnemy = false;

    // Catalog id of a PvE monster; empty for party characters and PvP opponents. Units sharing an id are one species.
    // PvE 몬스터의 목록 ID이며 파티 캐릭터와 PvP 상대는 비어 있습니다. ID가 같은 유닛은 같은 종입니다.
    UPROPERTY(SaveGame)
    FName MonsterId;
};

USTRUCT()
struct PROJECTA_API FCombatReportLine
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Source = INDEX_NONE;

    UPROPERTY(SaveGame)
    int32 Target = INDEX_NONE;

    UPROPERTY(SaveGame)
    FString Action;

    UPROPERTY(SaveGame)
    ECombatReportKind Kind = ECombatReportKind::Damage;

    UPROPERTY(SaveGame)
    ECombatReportOrigin Origin = ECombatReportOrigin::Skill;

    UPROPERTY(SaveGame)
    FName OriginId;

    UPROPERTY(SaveGame)
    int32 Count = 0;

    UPROPERTY(SaveGame)
    float Amount = 0.f;

    UPROPERTY(SaveGame)
    float Absorbed = 0.f;

    // Largest single amount of this line.
    // 이 행에서 한 번에 기록한 가장 큰 수치입니다.
    UPROPERTY(SaveGame)
    float MaxHit = 0.f;

    UPROPERTY(SaveGame)
    int32 Kills = 0;
};

// Each impact references one aggregate so the timeline never repeats character or skill names.
// 개별 효과는 집계 행을 참조하여 시간순 기록에 캐릭터명과 스킬명을 반복 저장하지 않습니다.
USTRUCT()
struct PROJECTA_API FCombatReportEvent
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Line = INDEX_NONE;

    UPROPERTY(SaveGame)
    int32 Round = 0;

    UPROPERTY(SaveGame)
    float Seconds = 0.f;

    UPROPERTY(SaveGame)
    float Amount = 0.f;

    UPROPERTY(SaveGame)
    float Absorbed = 0.f;

    UPROPERTY(SaveGame)
    bool bKill = false;
};

// How many times a unit started one skill; hits are counted by the lines that share the skill id.
// 유닛이 스킬 하나를 시작한 횟수이며 적중 횟수는 같은 스킬 ID의 집계 행에서 셉니다.
USTRUCT()
struct PROJECTA_API FCombatReportUse
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Unit = INDEX_NONE;

    UPROPERTY(SaveGame)
    FName SkillId;

    UPROPERTY(SaveGame)
    FString Action;

    UPROPERTY(SaveGame)
    int32 Count = 0;
};

USTRUCT()
struct PROJECTA_API FCombatReportTotals
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    float Dealt = 0.f;

    UPROPERTY(SaveGame)
    float Taken = 0.f;

    UPROPERTY(SaveGame)
    float Absorbed = 0.f;

    UPROPERTY(SaveGame)
    float Healing = 0.f;

    UPROPERTY(SaveGame)
    float Shield = 0.f;

    UPROPERTY(SaveGame)
    int32 Kills = 0;
};

USTRUCT()
struct PROJECTA_API FCombatReport
{
    GENERATED_BODY()

    // Keep the replicated detail bounded without discarding earlier damage from totals.
    // 복제하는 상세 내역의 크기를 제한하되 이전 피해도 합계에 유지합니다.
    static constexpr int32 MaxEvents = 512;

    UPROPERTY(SaveGame)
    TArray<FCombatReportUnit> Units;

    UPROPERTY(SaveGame)
    TArray<FCombatReportLine> Lines;

    UPROPERTY(SaveGame)
    TArray<FCombatReportEvent> Events;

    UPROPERTY(SaveGame)
    TArray<FCombatReportUse> Uses;

    // Per-unit totals kept up to date by Record, so the live meter never walks the lines.
    // Record가 갱신하는 유닛별 합계이며 실시간 미터가 집계 행을 순회하지 않게 합니다.
    UPROPERTY(SaveGame)
    TArray<FCombatReportTotals> UnitTotals;

    UPROPERTY(SaveGame)
    int32 TotalEvents = 0;

    // Seconds the combat spent resolving actions, without the intro and planning.
    // 시작 연출과 계획 시간을 뺀 전투 진행 시간(초)입니다.
    UPROPERTY(SaveGame)
    double Duration = 0.0;

    UPROPERTY(SaveGame)
    bool bAutoBattle = false;

    void Record(int32 Source, int32 Target, const FString& Action, ECombatReportKind Kind, FCombatReportEvent Event, ECombatReportOrigin Origin = ECombatReportOrigin::Skill, FName OriginId = NAME_None);
    void RecordUse(int32 Unit, FName SkillId, const FString& Action);

    // The running totals, so the live meter and every result page show the same numbers; rebuilt only when they are missing.
    // 누적 합계를 돌려주어 실시간 미터와 결과 화면이 같은 수치를 보이게 하며 합계가 없을 때만 다시 만듭니다.
    TArray<FCombatReportTotals> Totals() const;

    // Totals summed again from every line, used when the running totals are missing and to verify them.
    // 모든 집계 행을 다시 더한 합계이며 누적 합계가 없을 때와 누적 합계를 검증할 때 씁니다.
    TArray<FCombatReportTotals> RebuildTotals() const;

    // One rule shared by the running totals and the rebuilt totals.
    // 누적 합계와 다시 만든 합계가 함께 쓰는 단일 규칙입니다.
    static void AddToTotals(TArray<FCombatReportTotals>& Totals, int32 Source, int32 Target, ECombatReportKind Kind, float Amount, float Absorbed, int32 Kills);
};
