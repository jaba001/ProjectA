#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BakeTownEncounterCommandlet.generated.h"

// Bakes the editable layouts of the town encounter screen; -Replace overwrites, -DryRun only checks.
// 마을 인카운터 화면의 편집 가능한 배치를 굽습니다. -Replace는 덮어쓰고 -DryRun은 검사만 합니다.
UCLASS()
class PROJECTAEDITOR_API UBakeTownEncounterCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    virtual int32 Main(const FString& Params) override;
};