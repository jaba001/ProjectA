#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Unit/CharacterAppearanceTypes.h"
#include "InventoryWidget.generated.h"

class UBorder;
class UButton;
class UCharacterEquipmentPanel;
class UCharacterInventoryPanel;
class UImage;
class UTextBlock;
class UTextureRenderTarget2D;
struct FGameplayViewState;
struct FRunPartyMember;
struct FRunPartyPortraitView;
struct FSnapshotPortraitSession;

UCLASS()
class PROJECTA_API UInventoryWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    UInventoryWidget();
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    void RefreshInventory(const FGameplayViewState& View, FGuid CharacterId);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeDestruct() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

private:
    UFUNCTION()
    void HandleClose();

    void RefreshCharacter(const FGameplayViewState& View, FGuid CharacterId);
    void RefreshPortrait(const FRunPartyMember& Member, const FRunPartyPortraitView& Profile);
    void FinishPortrait();
    void ClearPortrait();

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> CharacterPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> CharacterHeader;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterProfession;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> CharacterPortrait;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> PortraitStatus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> CharacterStats;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterHP;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterMP;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterStrength;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterAgility;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterIntelligence;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> PortraitTexture;

    struct FPortraitKey
    {
        FGuid CharacterId;
        TWeakObjectPtr<UClass> ModelClass;
        FCharacterAppearanceSelection Appearance;
        int32 EquipmentRevision = 0;
        bool operator==(const FPortraitKey&) const = default;
    };
    FPortraitKey DisplayedPortrait;
    bool bCharacterPanelReady = false;
    FTimerHandle DetailTimer;
    TSharedPtr<FSnapshotPortraitSession> Session;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCharacterEquipmentPanel> EquipmentPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCharacterInventoryPanel> InventoryPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> InventoryFooter;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_CloseInventory;
};
