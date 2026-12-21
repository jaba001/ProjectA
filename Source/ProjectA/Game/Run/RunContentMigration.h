#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

class URunSaveGame;

namespace RunContentMigration
{
    PROJECTA_API bool IsRemovedSkill(const FSoftObjectPath& Path);
    PROJECTA_API bool IsRemovedSkillId(FName SkillId);
    PROJECTA_API bool RemoveDeletedSkillIds(TArray<FName>& SkillIds);
    PROJECTA_API bool RemoveDeletedSkills(URunSaveGame& Save, FText& OutError);
    PROJECTA_API bool RestoreBowLoadouts(URunSaveGame& Save, FText& OutError);
    PROJECTA_API void RemoveTownSpecialtyOffers(URunSaveGame& Save);

    // Drops the innate unarmed attack that older saves kept beside equipped weapon skills.
    // 이전 저장이 장착 무기 스킬과 함께 보관한 기본 비무장 공격을 뺍니다.
    PROJECTA_API void DropUnarmedBesideWeapons(URunSaveGame& Save);
}
