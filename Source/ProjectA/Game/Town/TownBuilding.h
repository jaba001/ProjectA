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
    // Untagged buildings belong to the basic town placed before themes existed.
    // 태그가 없는 건물은 테마 도입 전에 배치한 기본 마을에 속합니다.
    bool BelongsToTown(FGameplayTag VisitedTownTag) const;
    UCameraComponent* GetFocusCamera() const { return FocusCamera; }
    // Test only the authored click volume so decorative meshes never steal a building click.
    // 장식 메시가 건물 클릭을 가로채지 않도록 제작된 클릭 범위만 검사합니다.
    bool TraceClick(const FVector& Start, const FVector& End, float& OutDistance) const;

protected:
    UPROPERTY(VisibleAnywhere, Category = "Town")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, Category = "Town")
    TObjectPtr<UBoxComponent> ClickBox;

    UPROPERTY(VisibleAnywhere, Category = "Town")
    TObjectPtr<UCameraComponent> FocusCamera;

    // Matches the town CSV slot order: 0 basic shop, 1 specialty shop, 2 optional encounter.
    // 마을 CSV 슬롯 순서와 같습니다: 0 기본 상점, 1 전문점, 2 선택 인카운터.
    UPROPERTY(EditAnywhere, Category = "Town", meta = (ClampMin = "0", ClampMax = "7"))
    int32 SlotIndex = 0;

    // Theme of the town this building stands in, matching TOWNS.csv.
    // 이 건물이 속한 마을 테마이며 TOWNS.csv와 일치합니다.
    UPROPERTY(EditAnywhere, Category = "Town", meta = (Categories = "Town.Theme"))
    FGameplayTag TownTag;
};
