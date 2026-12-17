#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BakeJourneyStyleCommandlet.generated.h"

UCLASS()
class PROJECTAEDITOR_API UBakeJourneyStyleCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};
