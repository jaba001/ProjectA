#pragma once

#include "CoreMinimal.h"

class USkillDefinitionDataAsset;
class UClass;

// Share content limits across authoring, live units and serialized snapshots without actor dependencies.
// 액터 의존성 없이 제작 데이터, 실제 유닛과 저장 Snapshot의 콘텐츠 제한을 공유합니다.
namespace UnitDataRules
{
    inline constexpr float MaxStatValue = 1000000.0f;
    inline constexpr int32 MaxMPValue = 10000;
    inline constexpr int32 MaxSkillMPCost = 100;

    PROJECTA_API bool IsValidMaxHP(float MaxHP);
    PROJECTA_API bool IsValidHealth(float MaxHP, float CurrentHP);
    PROJECTA_API bool IsValidAttribute(float Value);
    PROJECTA_API bool IsValidSpeed(float Speed);
    // MP starts every auto battle at zero and never exceeds its maximum.
    // MP는 자동 전투마다 0에서 시작하며 최대치를 넘지 않습니다.
    PROJECTA_API bool IsValidMP(int32 MaxMP, int32 CurrentMP);
    PROJECTA_API bool IsValidMPCost(int32 Cost);
    PROJECTA_API bool IsValidSkillCount(int32 Count, bool bRequireSkill);
    PROJECTA_API bool ValidateSkills(const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills, bool bRequireSkill, FText& OutError);
    // A class is usable when it exists and is not abstract, deprecated or superseded by a recompiled Blueprint.
    // 클래스가 존재하고 추상·사용 중단·Blueprint 재컴파일로 대체된 클래스가 아니면 사용 가능합니다.
    PROJECTA_API bool IsUsableClass(const UClass* Class);
}
