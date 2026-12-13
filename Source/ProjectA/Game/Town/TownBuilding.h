#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "TownBuilding.generated.h"

class UBoxComponent;
class UCameraComponent;

// An editor-placed building whose slot receives one town encounter; its camera frames the entrance or NPC.
// 에디터에 배치하는 건물로 슬롯마다 마을 인카운터 하나를 받으며 카메라가 입구나 NPC를 비춥니다.
UCLASS()
class PROJECTA_API ATownBuilding : public AActor
{
    GENERATED_BODY()

public:
    ATownBuilding();

    int32 GetSlotIndex() const { return SlotIndex; }
    bool IsDeparture() const { return bDeparture; }
    bool IsQuestGiver() const { return bQuestGiver; }
    // Untagged buildings belong to the basic town placed before themes existed.
    // 태그가 없는 건물은 테마 도입 전에 배치한 기본 마을에 속합니다.
    bool BelongsToTown(FGameplayTag VisitedTownTag) const;
    // Test only the authored click volume so decorative meshes never steal a building click.
    // 장식 메시가 건물 클릭을 가로채지 않도록 제작된 클릭 범위만 검사합니다.
    bool TraceClick(const FVector& Start, const FVector& End, float& OutDistance) const;
    // World point just above the click volume where the town overview draws this building's shop name.
    // 마을 전경에서 이 건물의 상점 이름을 그리는 클릭 범위 바로 위 월드 지점입니다.
    FVector GetLabelLocation() const;

protected:
    UPROPERTY(VisibleAnywhere, Category = "Town")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, Category = "Town")
    TObjectPtr<UBoxComponent> ClickBox;

    UPROPERTY(VisibleAnywhere, Category = "Town")
    TObjectPtr<UCameraComponent> FocusCamera;

    // Zero-based index of this building's offer in the visited town's TOWNS.csv slot columns (slot 1 = index 0).
    // 방문한 마을 TOWNS.csv 슬롯 열에서 이 건물이 받는 제안의 0부터 시작하는 순번입니다(슬롯 1 = 0).
    UPROPERTY(EditAnywhere, Category = "Town", meta = (ClampMin = "0", ClampMax = "7", EditCondition = "!bDeparture"))
    int32 SlotIndex = 0;

    // The town exit: clicking it leaves the town for the next combat instead of entering a shop.
    // 마을 출구이며 클릭하면 상점에 들어가는 대신 마을을 떠나 다음 전투로 갑니다.
    UPROPERTY(EditAnywhere, Category = "Town")
    bool bDeparture = false;

    // The quest NPC: clicking it takes the PvE quest (choose one of three monsters) instead of entering a shop.
    // 퀘스트 NPC이며 클릭하면 상점 대신 PvE 퀘스트(세 몬스터 중 선택)를 받습니다.
    UPROPERTY(EditAnywhere, Category = "Town", meta = (EditCondition = "!bDeparture"))
    bool bQuestGiver = false;

    // Theme of the town this building stands in, matching TOWNS.csv.
    // 이 건물이 속한 마을 테마이며 TOWNS.csv와 일치합니다.
    UPROPERTY(EditAnywhere, Category = "Town", meta = (Categories = "Town.Theme"))
    FGameplayTag TownTag;
};
