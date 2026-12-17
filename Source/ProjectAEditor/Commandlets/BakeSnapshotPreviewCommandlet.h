#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BakeSnapshotPreviewCommandlet.generated.h"

UCLASS()
class PROJECTAEDITOR_API UBakeSnapshotPreviewCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};
