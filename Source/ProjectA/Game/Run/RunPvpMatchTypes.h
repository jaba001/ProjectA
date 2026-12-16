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

    // The rating every round is matched with. Nothing rates a player yet, so a new Run takes the dummy baseline and meets dummies of authored strength.
    // 모든 회차를 매칭하는 평점입니다. 아직 플레이어 평점이 없어 새 Run은 더미 기준 평점을 쓰며 제작 강도의 더미를 만납니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 Rating = 0;

    // Equipment seed of generated dummies; zero gives every Run the same dummy equipment.
    // 생성 더미의 장비 시드이며 0이면 모든 Run의 더미 장비가 같습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 DummySeed = 0;

    // One entry per Snapshot battle the party has set out for, in order: Rounds[N - 1] is the Nth PvP of the Run.
    // 파티가 출발한 Snapshot 전투마다 순서대로 한 항목이며 Rounds[N - 1]이 Run의 N번째 PvP입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<FPartySnapshotMatch> Rounds;
};
