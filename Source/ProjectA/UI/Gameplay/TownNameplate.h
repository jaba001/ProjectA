#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TownNameplate.generated.h"

class UBorder;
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
};
