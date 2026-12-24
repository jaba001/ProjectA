#pragma once

#include "CoreMinimal.h"
#include "Game/Snapshot/PartySnapshotTypes.h"

class UPartyDefinitionDataAsset;
struct FRunTargetState;

// Imaginary players from DataCatalogs/PVP_DUMMIES.csv stand in for published opponents until real ones exist.
// 실제 게시 상대가 생기기 전까지 DataCatalogs/PVP_DUMMIES.csv의 가상 유저가 상대를 대신합니다.
namespace RunPvpDummies
{
    // Builds every dummy of one PvP stage. A rating is the Run's rating plus the authored distance, so each stage can be matched at any rating.
    // 한 PvP 회차의 더미를 모두 만듭니다. 평점은 Run 평점에 표의 차이를 더하므로 어떤 평점에서도 매칭됩니다.
    PROJECTA_API bool BuildCandidates(const FRunTargetState& State, int32 Stage, const UPartyDefinitionDataAsset& PartyCatalog, TArray<FPartySnapshotCandidate>& OutCandidates, FText& OutError);
}