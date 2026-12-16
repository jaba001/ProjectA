#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunPvpMatchTypes.h"

class UOpponentSnapshotCatalogDataAsset;
struct FRunProgressView;
struct FRunTargetState;

namespace RunPvpMatch
{
    // Freeze the matching policy of a new Run from the project settings and start it at the dummy baseline rating.
    // 프로젝트 설정에서 새 Run의 매칭 정책을 고정하고 더미 기준 평점으로 시작합니다.
    PROJECTA_API bool Load(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool LoadFromRules(const FPartySnapshotMatchRules& Rules, int32 Rating, FRunTargetState& State, FText& OutError);

    // Match the opponent of the Snapshot battle at CombatIndex and record its round: a same-stage candidate the Run has not met, otherwise a generated dummy.
    // Does nothing for a PvE battle, a Run that keeps its frozen opponents or a round already matched. Failure leaves the state unchanged.
    // CombatIndex의 Snapshot 전투 상대를 매칭해 회차로 기록합니다. 이 Run에서 만난 적 없는 같은 회차 후보를 고르고, 없으면 더미를 생성합니다.
    // PvE 전투, 고정 상대를 유지하는 Run, 이미 배정한 회차에는 아무것도 하지 않습니다. 실패하면 상태를 바꾸지 않습니다.
    PROJECTA_API bool Assign(FRunTargetState& State, int32 CombatIndex, const TArray<FPartySnapshotCandidate>& Candidates, FText& OutError);

    PROJECTA_API bool Validate(const FRunTargetState& State, const FRunProgressView& Progress, FText& OutError);

    // True when every class and skill of the opponent still resolves to the content this Run froze.
    // 상대의 모든 직업과 스킬이 이 Run이 고정한 콘텐츠로 여전히 해석되면 참입니다.
    PROJECTA_API bool IsFrozenContent(const FRunTargetState& State, const UOpponentSnapshotCatalogDataAsset& Catalog, const FPartySnapshot& Snapshot);
}
