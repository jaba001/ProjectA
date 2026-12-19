#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BakeOptionsWidgetCommandlet.generated.h"

UCLASS()
class PROJECTAEDITOR_API UBakeOptionsWidgetCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};
