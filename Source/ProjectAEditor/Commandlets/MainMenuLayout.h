#pragma once

#include "CoreMinimal.h"

class UWidget;

namespace MainMenuLayout
{
    bool Apply(const TMap<FString, UWidget*>& Widgets);
}
