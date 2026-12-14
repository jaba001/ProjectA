#include "UI/Theme/ProjectATextFit.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ScaleBox.h"
#include "Components/TextBlock.h"

UScaleBox* ProjectATextFit::ShrinkToFit(UWidgetTree& Tree, UTextBlock* Label)
{
    UScaleBox* Box = Tree.ConstructWidget<UScaleBox>();
    // One-line labels only need to fit the width; the height follows the label, so it never feeds back a zero scale.
    // 한 줄 라벨은 폭만 맞추면 되며 높이는 라벨을 따르므로 배율 0이 되먹임되지 않습니다.
    Box->SetStretch(EStretch::ScaleToFitX);
    Box->SetStretchDirection(EStretchDirection::DownOnly);
    if (Label)
    {
        Label->SetAutoWrapText(false);
        Box->SetContent(Label);
    }
    return Box;
}
