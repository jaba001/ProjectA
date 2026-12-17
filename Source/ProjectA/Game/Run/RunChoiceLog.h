#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunChoiceLogTypes.h"

class URunSaveGame;
struct FRunItemDefinition;
struct FRunItemShopOffer;
struct FRunSkillShopOffer;
struct FRunGoldRewardState;
struct FRunPveDifficultyState;

// Records Run choices into the save candidate and exports one JSON history per Run for offline statistics.
// Run 선택을 저장 후보에 기록하고 오프라인 통계를 위해 Run마다 JSON 기록 하나를 내보냅니다.
namespace RunChoiceLog
{
    inline constexpr int32 CurrentSchemaVersion = 1;

    // Save sanity bound, not a balance value; later choices are dropped with a warning.
    // 저장 검증용 상한이며 밸런스 수치가 아닙니다. 넘는 선택은 경고와 함께 버립니다.
    inline constexpr int32 MaxRecords = 4096;

    PROJECTA_API FName ItemKey(const FRunItemDefinition& Item);
    PROJECTA_API FName SkillKey(const FSoftObjectPath& Skill);
    PROJECTA_API TArray<FName> ItemStock(const TArray<FRunItemShopOffer>& Offers);
    PROJECTA_API TArray<FName> SkillStock(const TArray<FRunSkillShopOffer>& Offers);
    PROJECTA_API TArray<FName> RewardChoices(const FRunGoldRewardState& Reward);
    // Town Runs may also skip the PvE quest, so skipping counts as one of the offered difficulties.
    // 마을 Run은 PvE 퀘스트를 건너뛸 수도 있으므로 건너뛰기를 제시된 난이도에 포함합니다.
    PROJECTA_API TArray<FName> DifficultyChoices(const FRunPveDifficultyState& Difficulty, bool bCanSkip);

    // Starts logging for a new Run and records each character's class and starting items.
    // 새 Run의 기록을 시작하고 캐릭터별 직업과 시작 아이템을 기록합니다.
    PROJECTA_API void Begin(URunSaveGame& Save);

    // Does nothing for Runs that predate logging.
    // 기록 도입 전의 Run에는 아무것도 하지 않습니다.
    PROJECTA_API void Add(URunSaveGame& Save, ERunChoiceKind Kind, FName Context, const FGuid& CharacterId, FName Picked, TArray<FName> Offered = {}, int32 Gold = 0, FName Outcome = NAME_None);

    // InProgress, Complete or Defeat as the save stands.
    // 저장 상태 그대로의 InProgress, Complete, Defeat입니다.
    PROJECTA_API FString ResolveOutcome(const URunSaveGame& Save);

    PROJECTA_API FString GetDefaultDirectory();

    // Accounts and character names are left out; characters appear by party slot.
    // 계정과 캐릭터 이름은 넣지 않으며 캐릭터는 파티 슬롯으로 표시합니다.
    PROJECTA_API bool BuildJson(const URunSaveGame& Save, const FString& Outcome, const FString& Source, FString& OutJson);

    // Overwrites <Directory>/<RunId>.json with the whole history.
    // <Directory>/<RunId>.json을 전체 기록으로 덮어씁니다.
    PROJECTA_API bool Export(const URunSaveGame& Save, const FString& Outcome, const FString& Source, const FString& Directory);
}
