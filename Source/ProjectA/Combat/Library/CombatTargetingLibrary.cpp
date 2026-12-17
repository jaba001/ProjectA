#include "Combat/Library/CombatTargetingLibrary.h"
#include "DataAsset/SkillDefinitionDataAsset.h"

bool UCombatTargetingLibrary::IsSupportedSkillArea(const USkillDefinitionDataAsset* SkillData)
{
    if (!IsValid(SkillData)) return false;
    const float RadiusCm = SkillData->GetAreaRadiusCm();
    if (!FMath::IsFinite(RadiusCm) || RadiusCm <= 0.f) return false;
    return SkillData->AreaType == ESkillAreaType::Single
        || SkillData->AreaType == ESkillAreaType::AroundTarget
        || SkillData->AreaType == ESkillAreaType::AroundSelf
        || SkillData->AreaType == ESkillAreaType::TargetAndSides;
}
