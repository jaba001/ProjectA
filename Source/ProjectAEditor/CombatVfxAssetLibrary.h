#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NiagaraTypes.h"
#include "CombatVfxAssetLibrary.generated.h"

class UNiagaraSystem;

UCLASS()
class PROJECTAEDITOR_API UCombatVfxAssetLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // Inspect authored emitter spaces, renderers and rapid iteration values without changing the asset.
    // 에셋 변경 없이 작성된 이미터 공간, 렌더러와 빠른 반복 파라미터 값을 검사합니다.
    UFUNCTION(BlueprintCallable, Category = "ProjectA|Asset Authoring")
    static FString InspectNiagaraSpace(UNiagaraSystem* System);

    // Read actual coordinate-space module inputs and their literal or linked overrides without recompiling.
    // 다시 컴파일하지 않고 실제 좌표 공간 모듈 입력과 리터럴 또는 연결된 재정의를 읽습니다.
    UFUNCTION(BlueprintCallable, Category = "ProjectA|Asset Authoring")
    static FString InspectNiagaraModuleInputSpaces(UNiagaraSystem* System);

    // Change one verified World input to Local in an owned derivative; repeated Local writes are harmless.
    // 소유한 파생본에서 검증된 World 입력 하나만 Local로 변경하며 Local 재실행은 변경하지 않습니다.
    UFUNCTION(BlueprintCallable, Category = "ProjectA|Asset Authoring")
    static FString ConfigureNiagaraModuleInputSpace(UNiagaraSystem* System, FName EmitterName, FName FunctionName, FName InputName, ENiagaraCoordinateSpace Space);
};
