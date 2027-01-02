#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTypes.h"
#include "UI/Gameplay/EquipmentItemSlotWidget.h"
#include "WheatGearPanel.generated.h"

class UProgressBar;
class UScrollBox;
class UWrapBox;
struct FGameplayViewState;

UCLASS(Abstract)
class PROJECTA_API UWheatGearCell : public UEquipmentItemSlotWidget
{
    GENERATED_BODY()

protected:
    virtual UImage* GetInscriptionIcon() const override { return CellIcon; }
    virtual void InitializeSlotVisuals() override;
    virtual void RefreshSlotVisuals(const FRunItemDefinition* Item, FName EmptyIcon, const FText& SlotLabel, bool bSupported) override;
    virtual void UpdateSlotHighlight() override;

private:
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> CellEdge;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> CellIcon;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CellCaption;

    FLinearColor IdleColor;
};

UCLASS(Abstract)
class PROJECTA_API UWheatGearPanel : public UCommonUserWidget
{
    GENERATED_BODY()

public:
    void RefreshGear(const FGameplayViewState& View, FGuid CharacterId, const FRunItemDefinition* SelectedItem);
    void PreviewItem(const FRunItemDefinition* SelectedItem);

protected:
    virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation) override;

private:
    void RefreshResources(const FGameplayViewState& View);
    void RefreshCell(UWheatGearCell* Cell, int32 ItemIndex, FGameplayTag SlotTag, FName EmptyIcon, const TArray<FRunWeaponRarityRule>& Rarities);
    bool CanAcceptDrop(const UEquipmentDragDropOperation* Operation, FGameplayTag TargetSlot) const;
    bool HandleDrop(const UEquipmentDragDropOperation* Operation, FGameplayTag TargetSlot);

    UPROPERTY(Transient)
    FRunPartyMember Member;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UWheatGearCell>> EquippedCells;

    bool bCanChangeEquipment = false;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> GearName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> GearClass;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> HealthText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ManaText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UProgressBar> HealthBar;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UProgressBar> ManaBar;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> GearHint;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWheatGearCell> MainHandCell;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWheatGearCell> OffHandCell;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWheatGearCell> HeadCell;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWheatGearCell> HandsCell;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWheatGearCell> FeetCell;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWheatGearCell> BodyCell;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWheatGearCell> AccessoryCell;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> BagCount;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> EmptyBag;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UScrollBox> BagScroll;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWrapBox> BagItems;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CompareSlot;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CurrentName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CurrentStats;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> OfferName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> OfferStats;
};
