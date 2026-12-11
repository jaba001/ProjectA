#include "Combat/Library/CombatTargetingLibrary.h"
#include "DataAsset/SkillDefinitionDataAsset.h"

bool UCombatTargetingLibrary::IsSupportedSkillArea(const USkillDefinitionDataAsset* SkillData)
{
    return IsValid(SkillData) && SkillData->AreaRadius >= 0 && (SkillData->AreaType == ESkillAreaType::Single || SkillData->AreaType == ESkillAreaType::AroundTarget || SkillData->AreaType == ESkillAreaType::AroundSelf || SkillData->AreaType == ESkillAreaType::TargetAndSides);
}
