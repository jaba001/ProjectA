#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/Run/RunItemShopTypes.h"
#include "Game/Run/RunWeaponSkillTypes.h"
#include "ShopItemTooltipWidget.generated.h"

class UImage;
class USizeBox;
class UTextBlock;
class UVerticalBox;

UCLASS()
class PROJECTA_API UShopItemTooltipWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void AttachToItem(UWidget* Anchor);
    void ConfigureItem(const FRunItemDefinition& Item, const TArray<FRunWeaponRarityRule>& Rarities, const FText& Status);
    void ConfigureDetails(const FRunItemDefinition& Item, const TArray<FRunWeaponRarityRule>& Rarities, const FText& Summary);

protected:
    virtual void NativeOnInitialized() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip, FSlateWindowElementList& Elements,
        int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

    UPROPERTY(Transient)
    FSlateBrush InscriptionBrush;

private:
    UTextBlock* AddText(UVerticalBox* Parent, int32 FontSize, float WrapWidth, bool bHeading = false);
    void AddSkillRow();
    void UpdateMaximumHeight();

    UPROPERTY(Transient)
    TObjectPtr<USizeBox> TooltipBounds;

    UPROPERTY(Transient)
    TObjectPtr<UImage> ItemIcon;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> ItemName;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> PriceStatus;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> EquipmentText;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> StatusHelp;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> StatusHint;

    UPROPERTY(Transient)
    TObjectPtr<UVerticalBox> SkillList;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UVerticalBox>> SkillRows;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> SkillNames;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> SkillDescriptions;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> SkillStats;
};
