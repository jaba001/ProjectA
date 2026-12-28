#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TownChoiceBakeLibrary.generated.h"

UCLASS()
class PROJECTAEDITOR_API UTownChoiceBakeLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "ProjectA|Town")
    static bool BakeTownChoices(bool bOverwrite, bool bDryRun);
};
