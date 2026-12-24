#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TownNameplate.generated.h"

class UBorder;
class UImage;
class UTextBlock;

UCLASS()
class PROJECTA_API UTownNameplate : public UUserWidget
{
    GENERATED_BODY()

public:
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> NameplateBorder;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> NameplateText;

    // Town emblem in front of the name, hidden unless the town marks its shops.
    // 이름 앞의 마을 문장이며 상점에 표시하는 마을에서만 보입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> NameplateEmblem;
};
