#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "Game/Run/RunSkillPriority.h"
#include "InventorySkillRow.generated.h"

class UBorder;
class UButton;
class UImage;
class USkillIconSet;
class UTextBlock;

UCLASS()
class PROJECTA_API UInventorySkillRow : public UUserWidget
{
    GENERATED_BODY()

public:
    void ShowSkill(const RunItemPresentation::FItemSkillDetails& Detail, FGameplayTag ActiveTag, const FText& Source, const USkillIconSet* Icons);

    void SetPriority(const FRunSkillCommand& Command, const TArray<FName>& Order, int32 Index, bool bEditable);

protected:
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
    virtual void NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& MouseEvent, UDragDropOperation*& OutOperation) override;
    virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;

private:
    UFUNCTION()
    void MoveUp();

    UFUNCTION()
    void MoveDown();

    void MoveTo(FName Destination);
    FRunSkillCommand Request;
    FName Previous;
    FName Next;
    bool bMovable = false;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_SkillUp;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_SkillDown;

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
