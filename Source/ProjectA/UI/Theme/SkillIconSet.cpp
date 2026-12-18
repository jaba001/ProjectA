#include "UI/Theme/SkillIconSet.h"

#include "DataAsset/SkillDefinitionDataAsset.h"

const FSkillIconTile* USkillIconSet::Find(FGameplayTag ActiveTag, const FSoftObjectPath& Definition) const
{
    if (ActiveTag.IsValid()) return ActiveIcons.Find(ActiveTag);
    return DefinitionIcons.Find(TSoftObjectPtr<USkillDefinitionDataAsset>(Definition));
}

const FSoftObjectPath& USkillIconSet::DefaultPath()
{
    static const FSoftObjectPath Path(TEXT("/Game/User_JeHoon/UI/Shared/SkillIcons/DA_SkillIcons.DA_SkillIcons"));
    return Path;
}
