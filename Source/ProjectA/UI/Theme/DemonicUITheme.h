#pragma once

#include "CoreMinimal.h"
#include "Components/ComboBoxString.h"
#include "UObject/Object.h"
#include "DemonicUITheme.generated.h"

class UBorder;
class UButton;
class UImage;
class UJourneyUIStyle;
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
    void StyleHud(UBorder* Panel) const;
    void StyleNameplate(UBorder* Panel, UTextBlock* Text, bool bFocused) const;
    void StyleInset(UBorder* Panel) const;
    void StyleSlot(UBorder* Panel, bool bOccupied = false) const;
    void StyleSectionHeader(UBorder* Panel) const;
    void StyleBackdrop(UBorder* Matte, UImage* Illustration) const;
    void StyleBackgroundImage(UImage* Background) const;
    // Fills a full-screen border with the menu illustration at the main menu's aspect-preserving framing.
    // 전체 화면 Border를 메인 메뉴와 같은 비율 유지 배치의 메뉴 일러스트로 채웁니다.
    void StyleMenuBackdrop(UWidgetTree* Tree, UBorder* Matte) const;
    void SetEquipmentIcon(UImage* Image, FName SlotId) const;
    void SetItemIcon(UImage* Image, const FGameplayTagContainer& ItemTags) const;
    bool SetMonsterPortrait(UImage* Image, FName MonsterId, float Size) const;
    void RequestMonsterPortrait(UImage* Image, FName MonsterId, float Size) const;
    void SetEquipmentBackdrop(UImage* Image) const;
    void AddDivider(UWidgetTree* Tree, UVerticalBox* Parent) const;

private:
    UPROPERTY()
    TObjectPtr<UJourneyUIStyle> Palette;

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
