#pragma once

#include "CoreMinimal.h"
#include "Game/Snapshot/PartySnapshotMatchRules.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "RunPvpMatchTypes.generated.h"

// How one PvP round of a Run ended.
// Run의 PvP 한 회차가 어떻게 끝났는지입니다.
UENUM(BlueprintType)
enum class ERunPvpRoundResult : uint8
{
    Pending,
    Won,
    Lost
};

// PvP matching of one Run: the policy frozen at creation and the opponent matched for each round so far.
// Run 하나의 PvP 매칭이며 생성 때 고정한 정책과 지금까지 회차마다 배정한 상대입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunPvpMatchState
{
    GENERATED_BODY()

    // Version zero keeps the opponents frozen in the groups; version one matches an opponent right before each Snapshot battle.
    // 버전 0은 묶음에 고정한 상대를 유지하며 버전 1은 Snapshot 전투 직전에 상대를 배정합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 SchemaVersion = 0;

    // Matching numbers frozen from the project settings, so a later settings change never moves a Run in progress.
    // 프로젝트 설정에서 고정한 매칭 수치이며 이후 설정을 바꿔도 진행 중인 Run은 달라지지 않습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    FPartySnapshotMatchRules Rules;

    // All rounds use the rating frozen at the start of the Run.
    // 모든 회차가 Run 시작 시 고정한 평점을 사용합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 Rating = 0;

    // Upgrading a Run that began before matching must never enroll it in rating settlement.
    // 매칭 도입 전 시작한 Run을 변환해도 평점 정산에 새로 편입하지 않습니다.
    UPROPERTY(SaveGame)
    bool bUnratedLegacy = false;

    // One entry per Snapshot battle the party has set out for, in order: Rounds[N - 1] is the Nth PvP of the Run.
    // 파티가 출발한 Snapshot 전투마다 순서대로 한 항목이며 Rounds[N - 1]이 Run의 N번째 PvP입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<FPartySnapshotMatch> Rounds;
};
