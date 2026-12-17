#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BakeWheatShopCommandlet.generated.h"

UCLASS()
class PROJECTAEDITOR_API UBakeWheatShopCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};
