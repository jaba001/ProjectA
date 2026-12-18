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

USTRUCT()
struct PROJECTA_API FCombatReportUnit
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FString Name;

    UPROPERTY(SaveGame)
    bool bEnemy = false;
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
    int32 Count = 0;

    UPROPERTY(SaveGame)
    float Amount = 0.f;

    UPROPERTY(SaveGame)
    float Absorbed = 0.f;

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

struct PROJECTA_API FCombatReportTotals
{
    float Dealt = 0.f;
    float Taken = 0.f;
    float Absorbed = 0.f;
    float Healing = 0.f;
    float Shield = 0.f;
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
    int32 TotalEvents = 0;

    UPROPERTY(SaveGame)
    bool bAutoBattle = false;

    void Record(int32 Source, int32 Target, const FString& Action, ECombatReportKind Kind, FCombatReportEvent Event);
    TArray<FCombatReportTotals> Totals() const;
};
