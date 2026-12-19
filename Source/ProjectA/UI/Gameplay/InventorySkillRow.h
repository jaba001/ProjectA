#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "InventorySkillRow.generated.h"

class UBorder;
class UImage;
class USkillIconSet;
class UTextBlock;

UCLASS()
class PROJECTA_API UInventorySkillRow : public UUserWidget
{
    GENERATED_BODY()

public:
    void ShowSkill(const RunItemPresentation::FItemSkillDetails& Detail, FGameplayTag ActiveTag, const FText& Source, const USkillIconSet* Icons);

private:
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> SkillCard;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> SkillIcon;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> SkillName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> SkillSource;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> SkillValues;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> SkillCondition;
};
