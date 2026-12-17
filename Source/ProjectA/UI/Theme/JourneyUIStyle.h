#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Styling/SlateTypes.h"
#include "JourneyUIStyle.generated.h"

class UFont;

// One editable set of brushes for both designer widgets and data-driven rows.
// 디자이너 위젯과 데이터에 맞춰 만들어지는 행이 함께 쓰는 편집 가능한 브러시 모음입니다.
UCLASS(BlueprintType)
class PROJECTA_API UJourneyUIStyle : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category = "Type")
    TObjectPtr<UFont> HeadingFont;

    UPROPERTY(EditAnywhere, Category = "Type")
    FLinearColor Body;

    UPROPERTY(EditAnywhere, Category = "Type")
    FLinearColor Heading;

    UPROPERTY(EditAnywhere, Category = "Type")
    FLinearColor Muted;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Panel;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Inset;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Section;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Slot;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Equipped;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Backdrop;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Divider;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Hud;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush Nameplate;

    UPROPERTY(EditAnywhere, Category = "Surface")
    FSlateBrush FocusedNameplate;

    UPROPERTY(EditAnywhere, Category = "Controls")
    FButtonStyle Action;

    UPROPERTY(EditAnywhere, Category = "Controls")
    FButtonStyle Primary;

    UPROPERTY(EditAnywhere, Category = "Controls")
    FCheckBoxStyle Toggle;
};
