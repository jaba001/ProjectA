#pragma once

#include "CoreMinimal.h"
#include "RunChoiceLogTypes.generated.h"

UENUM()
enum class ERunChoiceKind : uint8
{
    // A character's class and starting items.
    // 캐릭터의 직업과 시작 아이템입니다.
    Start,
    // A town building or encounter door that was entered.
    // 들어간 마을 건물 또는 인카운터 문입니다.
    Building,
    // Shop stock shown for the first time in a visit.
    // 방문에서 처음 보여 준 상점 진열입니다.
    Stock,
    // A paid reroll; Offered is the new stock.
    // 유료 리롤이며 Offered는 새 진열입니다.
    Reroll,
    Purchase,
    // Recovery, revival or potion bought from a service building.
    // 서비스 건물에서 산 회복·부활·물약입니다.
    Service,
    Reward,
    Sale,
    QuestSkip,
    Combat
};

// One decision with everything that was on offer, so pick rates need no other state.
// 선택 하나와 그때 제시된 후보 전체이며 다른 상태 없이 선택률을 계산할 수 있습니다.
USTRUCT()
struct PROJECTA_API FRunChoiceRecord
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    ERunChoiceKind Kind = ERunChoiceKind::Start;

    // Completed combats when recorded; a Combat record holds that combat's own route index.
    // 기록 시점의 완료 전투 수이며 Combat 기록은 그 전투의 경로 인덱스입니다.
    UPROPERTY(SaveGame)
    int32 Step = 0;

    // Where it happened: town, shop, reward node or combat encounter.
    // 선택이 일어난 마을·상점·보상 노드·전투 인카운터입니다.
    UPROPERTY(SaveGame)
    FName Context;

    // Invalid for party-wide choices.
    // 파티 전체의 선택이면 비어 있습니다.
    UPROPERTY(SaveGame)
    FGuid CharacterId;

    UPROPERTY(SaveGame)
    TArray<FName> Offered;

    UPROPERTY(SaveGame)
    FName Picked;

    // Gold change of the acting character: negative when paid, positive when gained.
    // 행동한 캐릭터의 골드 변화이며 지불은 음수, 획득은 양수입니다.
    UPROPERTY(SaveGame)
    int32 Gold = 0;

    // Combat only: Victory, Revived (lost with a life left) or Defeat.
    // Combat 전용이며 Victory, Revived(목숨이 남은 패배), Defeat입니다.
    UPROPERTY(SaveGame)
    FName Outcome;
};

// Lives in the Run save so records publish in the same transaction as the choice and survive Continue without duplicates.
// Run 저장에 함께 두어 선택과 같은 트랜잭션으로 공개하고 이어하기에서도 중복 없이 유지합니다.
USTRUCT()
struct PROJECTA_API FRunChoiceLog
{
    GENERATED_BODY()

    // Zero is a Run saved before choice logging; it is never recorded or exported.
    // 0은 선택 기록 도입 전에 저장한 Run이며 기록하거나 내보내지 않습니다.
    UPROPERTY(SaveGame)
    int32 SchemaVersion = 0;

    UPROPERTY(SaveGame)
    FString GameVersion;

    // Hash of DataCatalogs when the Run froze them, so statistics never mix balance versions.
    // Run이 DataCatalogs를 고정한 시점의 해시이며 통계에서 밸런스 버전이 섞이지 않게 합니다.
    UPROPERTY(SaveGame)
    FString DataVersion;

    UPROPERTY(SaveGame)
    TArray<FRunChoiceRecord> Records;
};
