#pragma once

#include "CoreMinimal.h"
#include "Components/TextBlock.h"

class UBorder;
class UCanvasPanel;
class UWidgetTree;

namespace WheatLayout
{
    UClass* Bake(UClass* Parent, const TCHAR* Name, bool bReplace, TFunctionRef<void(UWidgetTree*)> Build);
    UClass* BakeAt(const FString& Directory, UClass* Parent, const TCHAR* Name, bool bReplace, TFunctionRef<void(UWidgetTree*)> Build);
    UCanvasPanel* Root(UWidgetTree* Tree);
    UWidget* Place(UCanvasPanel* Canvas, UClass* Type, const TCHAR* Name, float X, float Y, float W, float H);
    UTextBlock* Label(UCanvasPanel* Canvas, const TCHAR* Name, const TCHAR* Text, float X, float Y, float W, float H, int32 Size, FColor Color = FColor(251, 238, 208),
        ETextJustify::Type Align = ETextJustify::Left);
    UBorder* Box(UCanvasPanel* Canvas, const TCHAR* Name, float X, float Y, float W, float H, FColor Color);
}
