#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InventoryNoticeWidget.generated.h"

class UBorder;
class UTextBlock;

UCLASS()
class PROJECTA_API UInventoryNoticeWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void Enqueue(const FText& Message);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeDestruct() override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> NoticePanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> NoticeText;

private:
    void ShowNext();
    TArray<FText> Messages;
    FTimerHandle NoticeTimer;
};
