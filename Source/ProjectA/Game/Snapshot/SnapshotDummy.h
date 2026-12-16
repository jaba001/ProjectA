#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"

struct FPartySnapshot;
struct FRunLevelRule;

// Everything that decides one generated opponent party; the same values always build the same opponent.
// 생성 상대 파티 하나를 결정하는 값 전부이며 같은 값은 항상 같은 상대를 만듭니다.
struct PROJECTA_API FSnapshotDummyRequest
{
    // 1-based ordinal of the PvP battle within the Run; names the opponent and seeds its equipment.
    // Run 안에서 몇 번째 PvP인지(1부터)이며 상대 이름과 장비 시드에 씁니다.
    int32 ProgressStage = 1;

    // Level-rule rows added to the stage's own row to set strength; rating-based matching derives it from the match rules.
    // 강도를 정할 때 해당 회차의 행에 더하는 레벨 규칙 행 수이며 평점 기반 매칭은 매칭 규칙에서 구합니다.
    int32 LevelShift = 0;

    // One opponent per original party member.
    // 원래 파티원마다 상대 하나를 둡니다.
    int32 PartySize = 1;

    // Seeds the equipment picks together with the stage and slot; stats and names do not depend on it.
    // 회차·슬롯과 함께 장비 추첨의 시드이며 능력치와 이름은 이 값과 무관합니다.
    int32 Seed = 0;
};

// Reads the production item catalog on first use, so an opponent whose equipment is already frozen never loads the CSV.
// 처음 쓸 때 실제 아이템 카탈로그를 읽으므로 장비가 이미 고정된 상대는 CSV를 읽지 않습니다.
struct PROJECTA_API FSnapshotDummyItems
{
    const TArray<FRunItemDefinition>& Get();

private:
    TArray<FRunItemDefinition> Catalog;
    bool bLoaded = false;
};

namespace SnapshotDummy
{
    // Sanity bound for stage numbers, not a balance value.
    // 회차 번호의 검증용 상한이며 밸런스 수치가 아닙니다.
    inline constexpr int32 MaxProgressStage = 999;

    // Fills the members in place. A snapshot ID, skills and equipment already present are kept, so a frozen opponent never changes.
    // Strength uses level-rule row (stage + shift), at least the first row; rows past the table repeat its last step.
    // 멤버를 제자리에서 채웁니다. 이미 있는 Snapshot ID·스킬·장비는 유지하므로 고정된 상대는 바뀌지 않습니다.
    // 강도는 레벨 규칙의 (회차 + 보정)번째 행을 쓰되 첫 행보다 낮아지지 않고, 표를 넘는 행은 마지막 증가폭을 반복합니다.
    PROJECTA_API bool Build(const FSnapshotDummyRequest& Request, TConstArrayView<FRunLevelRule> LevelRules, FSnapshotDummyItems& Items, FPartySnapshot& InOutSnapshot);
}
