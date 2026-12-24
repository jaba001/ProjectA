#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TownEncounterOption.generated.h"

class UBorder;
class UButton;
class UTextBlock;

// One selectable row of a town encounter: a choice, an outcome with its chance, or a party member.
// 마을 인카운터에서 고르는 한 줄이며 선택지, 확률이 있는 결과, 파티원을 표시합니다.
UCLASS()
class PROJECTA_API UTownEncounterOption : public UUserWidget
{
    GENERATED_BODY()

public:
    void Show(const FText& Name, const FText& Description, const FText& Note, bool bSelected, bool bSelectable);

    FSimpleDelegate OnPicked;

protected:
    virtual void NativeOnInitialized() override;

private:
    UFUNCTION()
    void Pick();

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Option;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> SelectedMark;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> OptionName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> OptionDescription;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> OptionNote;
};