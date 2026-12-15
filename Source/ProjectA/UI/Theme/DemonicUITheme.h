#pragma once

#include "CoreMinimal.h"
#include "Components/ComboBoxString.h"
#include "UObject/Object.h"
#include "DemonicUITheme.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UWidgetTree;
struct FGameplayTagContainer;

UCLASS()
class PROJECTA_API UDemonicUITheme : public UObject
{
    GENERATED_BODY()

public:
    UDemonicUITheme();
    static const UDemonicUITheme& Get();

    void ApplyControls(UWidgetTree* Tree) const;
    void StyleButton(UButton* Button, bool bPrimary = false) const;
    void StyleText(UTextBlock* Text, bool bHeading = false, int32 FontSize = 0) const;
    void StylePanel(UBorder* Panel) const;
    void StyleInset(UBorder* Panel) const;
    void StyleSlot(UBorder* Panel, bool bOccupied = false) const;
    void StyleSectionHeader(UBorder* Panel) const;
    void StyleBackdrop(UBorder* Background) const;
    void StyleBackgroundImage(UImage* Background) const;
    void SetEquipmentIcon(UImage* Image, FName SlotId) const;
    void SetItemIcon(UImage* Image, const FGameplayTagContainer& ItemTags) const;
    bool SetMonsterPortrait(UImage* Image, FName MonsterId, float Size) const;
    void SetEquipmentBackdrop(UImage* Image) const;
    void AddDivider(UWidgetTree* Tree, UVerticalBox* Parent) const;

private:
    FButtonStyle MakeButtonStyle(const FButtonStyle& Existing, bool bPrimary, bool bCompact = false) const;

    // Keep native default-object references visible to garbage collection and asset cooking.
    // 네이티브 기본 객체의 에셋 참조를 가비지 수집과 에셋 쿠킹에 유지합니다.
    UPROPERTY()
    TObjectPtr<UTexture2D> ButtonReady;
    UPROPERTY()
    TObjectPtr<UTexture2D> ButtonHovered;
    UPROPERTY()
    TObjectPtr<UTexture2D> ButtonPressed;
    UPROPERTY()
    TObjectPtr<UTexture2D> CompactReady;
    UPROPERTY()
    TObjectPtr<UTexture2D> CompactHovered;
    UPROPERTY()
    TObjectPtr<UTexture2D> CompactPressed;
    UPROPERTY()
    TObjectPtr<UTexture2D> PanelTexture;
    UPROPERTY()
    TObjectPtr<UTexture2D> BackdropTexture;
    UPROPERTY()
    TObjectPtr<UTexture2D> CheckReady;
    UPROPERTY()
    TObjectPtr<UTexture2D> CheckSelected;
    UPROPERTY()
    TObjectPtr<UTexture2D> DividerTexture;
    UPROPERTY()
    TObjectPtr<UTexture2D> SlotTexture;
    UPROPERTY()
    TObjectPtr<UTexture2D> SectionHeaderTexture;
    UPROPERTY()
    TObjectPtr<UTexture2D> EquipmentBackdropTexture;
    UPROPERTY()
    TObjectPtr<UTexture2D> ItemFallbackTexture;
    UPROPERTY()
    TMap<FName, TObjectPtr<UTexture2D>> EquipmentIcons;
    UPROPERTY()
    TMap<FName, TObjectPtr<UTexture2D>> ItemCategoryIcons;
};

UCLASS()
class PROJECTA_API UDemonicComboBoxString : public UComboBoxString
{
    GENERATED_BODY()

public:
    UDemonicComboBoxString();
};
