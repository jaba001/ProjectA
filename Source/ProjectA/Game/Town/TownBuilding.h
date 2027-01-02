#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "TownBuilding.generated.h"

class UBoxComponent;
class UCameraComponent;
class UPointLightComponent;
class UPrimitiveComponent;

// An editor-placed building whose slot receives one town encounter; its camera frames the entrance or NPC.
// 에디터에 배치하는 건물로 슬롯마다 마을 인카운터 하나를 받으며 카메라가 입구나 NPC를 비춥니다.
UCLASS()
class PROJECTA_API ATownBuilding : public AActor
{
    GENERATED_BODY()

public:
    ATownBuilding();
    virtual void BecomeViewTarget(APlayerController* PC) override;
    virtual void EndViewTarget(APlayerController* PC) override;
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

    int32 GetSlotIndex() const { return SlotIndex; }
    bool IsDeparture() const { return bDeparture; }
    bool IsQuestGiver() const { return bQuestGiver; }
    bool IsVillageChief() const { return bVillageChief; }
    bool IsInn() const { return bInn; }
    bool IsEncounterSite() const { return bEncounterSite; }
    const TArray<TObjectPtr<AActor>>& GetHighlightActors() const { return HighlightActors; }
    bool IsShop() const
    {
        return !bDeparture && !bQuestGiver
            && !bVillageChief && !bInn
            && !bEncounterSite;
    }
    // Untagged buildings belong to the basic town placed before themes existed.
    // 태그가 없는 건물은 테마 도입 전에 배치한 기본 마을에 속합니다.
    bool BelongsToTown(FGameplayTag VisitedTownTag) const;
    // Test only the authored click volume so decorative meshes never steal a building click.
    // 장식 메시가 건물 클릭을 가로채지 않도록 제작된 클릭 범위만 검사합니다.
    bool TraceClick(const FVector& Start, const FVector& End, float& OutDistance) const;
    // World point just above the click volume where the town overview draws this building's shop name.
    // 마을 전경에서 이 건물의 상점 이름을 그리는 클릭 범위 바로 위 월드 지점입니다.
    FVector GetLabelLocation() const;
    // Show or clear the selected-building highlight: focus outline on the highlight meshes and the focus light.
    // 선택 건물 강조를 켜거나 끄며 강조 메시의 포커스 외곽선과 포커스 조명을 바꿉니다.
    void SetFocused(bool bInFocused);
    bool IsFocused() const { return bFocused; }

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

    // The quest NPC: clicking it takes the PvE quest (choose one of three enemy groups) instead of entering a shop.
    // 퀘스트 NPC이며 클릭하면 상점 대신 PvE 퀘스트(세 편성 중 선택)를 받습니다.
    UPROPERTY(EditAnywhere, Category = "Town", meta = (EditCondition = "!bDeparture"))
    bool bQuestGiver = false;

    UPROPERTY(EditAnywhere, Category = "Town")
    bool bVillageChief = false;

    UPROPERTY(EditAnywhere, Category = "Town")
    bool bInn = false;

    // The place of the town's special encounters. It receives no shop offer, so SlotIndex only names its keeper for the town tools.
    // 마을의 특수 인카운터 장소입니다. 상점 제안을 받지 않으며 SlotIndex는 마을 도구가 담당자를 찾을 때만 씁니다.
    UPROPERTY(EditAnywhere, Category = "Town")
    bool bEncounterSite = false;

    // Theme of the town this building stands in, matching TOWNS.csv.
    // 이 건물이 속한 마을 테마이며 TOWNS.csv와 일치합니다.
    UPROPERTY(EditAnywhere, Category = "Town", meta = (Categories = "Town.Theme"))
    FGameplayTag TownTag;

    // How far left of the screen center the NPC stands while the conversation panel covers the right (0 = center, 1 = edge).
    // 오른쪽에 대화 창이 열린 동안 NPC를 화면 중앙에서 왼쪽으로 옮기는 정도입니다(0 = 중앙, 1 = 끝).
    UPROPERTY(EditAnywhere, Category = "Town", meta = (ClampMin = "0", ClampMax = "1"))
    float ConversationShift = 0.55f;

    // Hidden glow light switched on while this building is focused; tune color, intensity and position per building.
    // 이 건물에 포커스가 있을 때만 켜는 숨은 강조 조명이며 색·밝기·위치는 건물마다 조정합니다.
    UPROPERTY(VisibleAnywhere, Category = "Town|Focus")
    TObjectPtr<UPointLightComponent> FocusLight;

    // Level actors outlined while focused, baked by the town recipe in BuildTownThemes.py and editable in the level.
    // 포커스 중 외곽선을 그리는 레벨 액터이며 BuildTownThemes.py 마을 레시피로 굽고 레벨에서 수정할 수 있습니다.
    UPROPERTY(EditAnywhere, Category = "Town|Focus")
    TArray<TObjectPtr<AActor>> HighlightActors;

    // Custom stencil value that M_Town_Outline draws with its focus color and thickness.
    // M_Town_Outline이 포커스 색과 두께로 그리는 커스텀 스텐실 값입니다.
    UPROPERTY(EditAnywhere, Category = "Town|Focus", meta = (ClampMin = "1", ClampMax = "255"))
    int32 FocusStencilValue = 1;

private:
    TSharedPtr<class ISceneViewExtension, ESPMode::ThreadSafe> PortraitViewExtension;

    struct FFocusedPrimitive
    {
        TWeakObjectPtr<UPrimitiveComponent> Component;
        bool bRenderCustomDepth = false;
        int32 StencilValue = 0;
    };

    // Render settings saved on focus so clearing restores the baked outline flags exactly.
    // 포커스 시 저장한 렌더 설정이며 해제할 때 구운 외곽선 설정으로 정확히 되돌립니다.
    TArray<FFocusedPrimitive> FocusedPrimitives;
    bool bFocused = false;
    bool bInConversation = false;
    bool bReportedMissingHighlight = false;
};
