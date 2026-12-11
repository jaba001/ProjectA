#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CombatTargetingLibrary.generated.h"

class USkillDefinitionDataAsset;

// Shared validation helpers for combat skill data.
// 전투 스킬 데이터 검증을 위한 공용 함수 모음입니다.
UCLASS()
class PROJECTA_API UCombatTargetingLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // Validate supported shapes before selection and MP consumption.
    // 선택과 MP 소비 전에 지원 범위 타입을 검증합니다.
    static bool IsSupportedSkillArea(const USkillDefinitionDataAsset* SkillData);
};
