#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "GameplayTagContainer.h"
#include "RunEncounterWidget.generated.h"

class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UGameplayActionButton;
class UBorder;
class UImage;
class USizeBox;
class UCharacterInventoryPanel;
class UShopItemTooltipWidget;
class UPartyGearMenu;
class UScaleBox;
class UCanvasPanel;
class ATownBuilding;
class UTownNameplate;
struct FGameplayViewState;
class AGameplayPlayerController;
struct FRunPartyMember;
struct FRunShopBuyerView;
struct FRunSkillShopState;
struct FRunRecoveryState;

UCLASS()
class PROJECTA_API URunEncounterWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    void RefreshEncounter(const FGameplayViewState& View, bool bAllowRunCommands, bool bWorldPresentation = false);
    void FocusInventory();
#if WITH_DEV_AUTOMATION_TESTS
    int32 GetRefreshCountForTesting() const { return RefreshCount; }
    UPartyGearMenu* CompareForTesting(int32 Row, FVector2D Position) { return OpenGearComparison(Row, Position) ? GearComparison.Get() : nullptr; }
#endif

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnDeactivated() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
    virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
    virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    int32 RefreshCount = 0;
#endif
    void RefreshTownHeading(const FGameplayViewState& View, bool bVisible);
    void SetEmblem(UImage* Image, const FBox2D& Region) const;
    void RefreshTownLabels(const FGameplayViewState& View, bool bVisible);
    // Follow each labeled building on screen while the overview camera moves, and emphasize the focused one.
    // 전경 카메라가 움직이는 동안 이름표가 각 건물의 화면 위치를 따라가고 포커스된 건물의 이름표를 강조합니다.
    void UpdateTownLabelPositions();
    // Hovering the open town layer focuses the building under the cursor; hovering anything else clears it.
    // 열린 마을 레이어 위의 호버는 커서 아래 건물에 포커스를 두고 다른 곳 위에서는 해제합니다.
    void UpdateTownHover(const FVector2D& ScreenSpacePosition);
    void StyleTownLabel(int32 Index, bool bFocused);
    int32 FocusedLabelIndex = INDEX_NONE;
    void HandleSelection(FName EncounterId);
    void HandleLeave(FName ActionId);
    void HandleTownDepart(FName ActionId);
    void HandleQuest(FName ActionId);
    void HandleTownEvents(FName ActionId);
    void RefreshTownInterruption(const FGameplayViewState& View, FText& MessageText);
    int32 PendingAIOrdinal = INDEX_NONE;
    void HandlePurchase(FName OfferId);
    bool OpenGearComparison(int32 Row, FVector2D Position);

    UPROPERTY(Transient)
    TObjectPtr<UPartyGearMenu> GearComparison;

    TArray<int32> ItemOfferIndices;
    void EnsureShopCards(int32 OfferCount);
    void RefreshItemCard(int32 Index, int32 OfferIndex, const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer);
    void RefreshSkillCard(int32 Index, const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer);
    void RefreshSkillRecovery(const FRunSkillShopState& Shop, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer, const FRunShopBuyerView* BuyerView);
    void RefreshReroll(const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer, bool bItemShop);
    void RefreshService(const FRunRecoveryState& Rules, const FGameplayTag& Service, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer, const FRunShopBuyerView* BuyerView);
    void RefreshChoiceButtons(const FGameplayViewState& View, bool bAllowRunCommands, bool bDungeonChoice);
    bool bRunCommandsAllowed = false;
    FGuid BuyerCharacterId;
    int32 ShopRevision = INDEX_NONE;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> Backdrop;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> BackdropImage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UScaleBox> ContentFit;

    UPROPERTY(EditDefaultsOnly, Category = "Town")
    TObjectPtr<UTexture2D> TownEmblemAtlas;

    UPROPERTY(EditDefaultsOnly, Category = "Town", meta = (Categories = "Town.Theme"))
    TMap<FGameplayTag, FBox2D> TownEmblemRegions;

    // Half width and bottom edge of the top-center area kept clear for the town name and clock.
    // 마을 이름과 시계를 위해 비워 두는 상단 중앙 영역의 절반 폭과 아래쪽 끝입니다.
    UPROPERTY(EditDefaultsOnly, Category = "Town")
    FVector2D TownClockArea = FVector2D(170.0, 160.0);

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> TownHeading;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> TownEmblemSize;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> TownEmblem;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TownName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UScaleBox> DungeonChoiceBar;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> DungeonPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_DungeonChoiceTitle;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_DungeonChoiceMessage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> TownDepartSize;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> TownQuestSize;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> Button_TownDepart;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> Button_TownQuest;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<USizeBox> TownEventsSize;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UGameplayActionButton> Button_TownEvents;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> TownClickCatcher;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCanvasPanel> TownLabelCanvas;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTownNameplate>> TownLabels;

    TArray<TWeakObjectPtr<ATownBuilding>> TownLabelBuildings;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Title;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Message;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> ShopBalance;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> ShopHint;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> InventorySize;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> ShopNpcFocusGap;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> EncounterPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> MerchantContent;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> MerchantSize;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCharacterInventoryPanel> InventoryPanel;

    UPROPERTY(Transient)
    TObjectPtr<UVerticalBox> ShopActions;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UGameplayActionButton>> ShopButtons;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UBorder>> ShopCards;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UShopItemTooltipWidget>> ShopTooltips;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UImage>> ShopIcons;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> ShopNames;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> ShopPrices;

    UPROPERTY(Transient)
    TObjectPtr<UGameplayActionButton> RecoveryButton;

    UPROPERTY(Transient)
    TObjectPtr<UGameplayActionButton> RerollButton;

    UPROPERTY(Transient)
    TObjectPtr<UVerticalBox> Actions;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UGameplayActionButton>> ChoiceButtons;

    UPROPERTY(Transient)
    TObjectPtr<UGameplayActionButton> LeaveButton;
};
