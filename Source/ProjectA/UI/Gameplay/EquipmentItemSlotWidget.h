#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "Game/Run/RunItemShopTypes.h"
#include "Game/Run/RunWeaponSkillTypes.h"
#include "EquipmentItemSlotWidget.generated.h"

class UBorder;
class UEquipmentDragDropOperation;
class UImage;
class USizeBox;
class UShopItemTooltipWidget;
class UTextBlock;

DECLARE_DELEGATE_RetVal_TwoParams(bool, FEquipmentSlotDropDelegate, const UEquipmentDragDropOperation*, FGameplayTag);
DECLARE_DELEGATE_OneParam(FEquipmentItemSelectedDelegate, int32);
DECLARE_DELEGATE_TwoParams(FEquipmentItemMenuDelegate, int32, FVector2D);

UCLASS()
class PROJECTA_API UEquipmentItemSlotWidget : public UCommonUserWidget
{
    GENERATED_BODY()

public:
    void UseListPresentation();
    void SetSelected(bool bSelected);
    void RefreshSlot(FGuid CharacterId, int32 Revision, int32 ItemIndex, const FRunItemDefinition* Item, FGameplayTag TargetSlot, FName EmptyIcon, const FText& SlotLabel, bool bCanDrag, const TArray<FRunWeaponRarityRule>& Rarities = {});
    FEquipmentSlotDropDelegate CanAcceptDrop;
    FEquipmentSlotDropDelegate ReceiveDrop;
    FEquipmentItemSelectedDelegate ItemSelected;
    FEquipmentItemSelectedDelegate EquipRequested;
    FEquipmentItemMenuDelegate ItemMenuRequested;

protected:
    virtual UImage* GetInscriptionIcon() const { return Icon; }
    virtual void NativeOnInitialized() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip, FSlateWindowElementList& Elements,
        int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

    UPROPERTY(Transient)
    FSlateBrush InscriptionBrush;
    // Designer cells share the inventory drag identity and validation with native slots.
    // 디자이너 셀도 기존 슬롯과 같은 인벤토리 드래그 식별 정보와 검증을 사용합니다.
    virtual void InitializeSlotVisuals();
    virtual void RefreshSlotVisuals(const FRunItemDefinition* Item, FName EmptyIcon, const FText& SlotLabel, bool bSupported);
    virtual void UpdateSlotHighlight();
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
    virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
    virtual void NativeOnMouseLeave(const FPointerEvent& MouseEvent) override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
    virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
    virtual void NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& MouseEvent, UDragDropOperation*& OutOperation) override;
    virtual bool NativeOnDragOver(const FGeometry& Geometry, const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation) override;
    virtual void NativeOnDragLeave(const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation) override;
    virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation) override;

    UPROPERTY(Transient)
    TArray<FRunWeaponRarityRule> DisplayedRarities;

    bool bCanDrag = false;
    bool bSelected = false;
    bool bListHovered = false;
    bool bDropHighlighted = false;
    bool bDropAccepted = false;

private:
    void ResetDropHighlight();

    UPROPERTY(Transient)
    TObjectPtr<UBorder> Card;

    UPROPERTY(Transient)
    TObjectPtr<UBorder> Frame;

    UPROPERTY(Transient)
    TObjectPtr<USizeBox> IconSize;

    UPROPERTY(Transient)
    TObjectPtr<UImage> Icon;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> SlotText;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> ItemText;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> StateText;

    UPROPERTY(Transient)
    TObjectPtr<UShopItemTooltipWidget> ItemTooltip;

    UPROPERTY(Transient)
    FRunItemDefinition DisplayedItem;

    FGuid CharacterId;
    FGameplayTag TargetSlot;
    int32 ItemIndex = INDEX_NONE;
    int32 Revision = INDEX_NONE;
    bool bListPresentation = false;
};
