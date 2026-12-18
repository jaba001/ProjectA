#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunPvpMatchTypes.h"

class UOpponentSnapshotCatalogDataAsset;
class UPartyDefinitionDataAsset;
class URunSaveGame;
struct FRunPartyMember;
struct FRunProgressView;
struct FRunTargetState;

namespace RunPvpMatch
{
    PROJECTA_API bool Load(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool LoadFromRules(const FPartySnapshotMatchRules& Rules, int32 Rating, FRunTargetState& State, FText& OutError);

    // Keep a published opponent when eligible, otherwise capture the living party once at departure.
    // 적격 게시 상대가 있으면 유지하고 없으면 출발 시 생존 파티를 한 번 기록합니다.
    PROJECTA_API bool Assign(FRunTargetState& State, int32 CombatIndex, const TArray<FPartySnapshotCandidate>& Candidates, TConstArrayView<FRunPartyMember> Party,
        const UPartyDefinitionDataAsset& PartyCatalog, FText& OutError);
    PROJECTA_API bool Validate(const FRunTargetState& State, const FRunProgressView& Progress, TConstArrayView<FRunPartyMember> Party, FText& OutError);
    PROJECTA_API bool UpgradeOpponents(URunSaveGame& Save, FText& OutError);

    // True when every class and skill of the opponent still resolves to the content this Run froze.
    // 상대의 모든 직업과 스킬이 이 Run이 고정한 콘텐츠로 여전히 해석되면 참입니다.
    PROJECTA_API bool IsFrozenContent(const FRunTargetState& State, const UOpponentSnapshotCatalogDataAsset& Catalog, const FPartySnapshot& Snapshot);
}
