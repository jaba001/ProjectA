#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunGoldRewardTypes.h"
#include "Game/Run/RunIdentityTypes.h"
#include "RunPersonalTypes.generated.h"

// What one co-op character does alone while the party shares the town: its open building, shop stock and spoils.
// 협동 파티가 마을을 공유하는 동안 캐릭터마다 따로 갖는 이용 중인 건물·상점 진열·전투 보상입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunPersonalState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    FGuid CharacterId;

    // None while the character is outside every building.
    // 건물 밖에 있으면 비어 있습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    FName OpenEncounterId;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    bool bQuestBoard = false;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    bool bPvpReady = false;

    // These advance on every visit and trade, so a request aimed at an earlier view is rejected.
    // 방문과 거래마다 올라가므로 이전 화면을 향한 요청을 거절합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    int32 ShopRevision = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    int32 ServiceRevision = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    TArray<FRunTownShopStock> Stocks;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward")
    FRunGoldRewardState Reward;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunQuestVote
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Vote")
    FRunAccountId AccountId;

    // A PvE difficulty, or the skipped tag to pass the quest.
    // PvE 난이도이며 건너뛰기 태그는 퀘스트를 받지 않는다는 뜻입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Vote")
    FGameplayTag Choice;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunQuestVoteState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Vote")
    TArray<FRunQuestVote> Votes;

    // Stored with the last vote, so a reload never draws a tie again.
    // 마지막 표와 함께 저장하므로 다시 불러와도 동점을 새로 뽑지 않습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Vote")
    FGameplayTag Decision;
};
