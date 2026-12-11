#include "Unit/UnitDataRules.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunRecoveryTypes.h"

bool UnitDataRules::IsValidMaxHP(float MaxHP)
{
    return FMath::IsFinite(MaxHP) && MaxHP > 0.0f && MaxHP <= MaxStatValue;
}

bool UnitDataRules::IsValidHealth(float MaxHP, float CurrentHP)
{
    return IsValidMaxHP(MaxHP) && FMath::IsFinite(CurrentHP) && CurrentHP >= 0.0f && CurrentHP <= MaxHP;
}

bool UnitDataRules::IsValidAttribute(float Value)
{
    return FMath::IsFinite(Value) && Value >= 0.0f && Value <= MaxStatValue;
}

bool UnitDataRules::IsValidSpeed(float Speed)
{
    return IsValidAttribute(Speed);
}

bool UnitDataRules::IsValidMP(int32 MaxMP, int32 CurrentMP)
{
    return MaxMP >= 0 && MaxMP <= MaxMPValue && CurrentMP >= 0 && CurrentMP <= MaxMP;
}

bool UnitDataRules::IsValidMPAndSAP(int32 MaxMP, int32 SubAP)
{
    return IsValidMP(MaxMP, 0) && SubAP >= 0 && SubAP <= MaxSubActionPoints;
}

bool UnitDataRules::IsValidMPCost(int32 Cost)
{
    return Cost >= 0 && Cost <= MaxSkillMPCost;
}

bool UnitDataRules::IsValidMoveRange(int32 MoveRange)
{
    return MoveRange >= 0 && MoveRange <= MaxMoveRange;
}

bool UnitDataRules::IsValidSkillCount(int32 Count, bool bRequireSkill)
{
    return Count >= (bRequireSkill ? 1 : 0);
}

bool UnitDataRules::ValidateSkills(const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills, bool bRequireSkill, FText& OutError)
{
    OutError = FText::GetEmpty();
    if (!IsValidSkillCount(Skills.Num(), bRequireSkill))
    {
        OutError = NSLOCTEXT("UnitDataRules", "SkillCount", "At least one skill is required. / 스킬이 한 개 이상 필요합니다.");
        return false;
    }
    TSet<FName> SkillIds;
    for (int32 Index = 0; Index < Skills.Num(); ++Index)
    {
        USkillDefinitionDataAsset* Skill = Skills[Index];
        if (!IsValid(Skill) || RunContentMigration::IsRemovedSkill(FSoftObjectPath(Skill)) || RunContentMigration::IsRemovedSkillId(FName(*Skill->GetPrimaryAssetId().ToString())))
        {
            OutError = FText::Format(NSLOCTEXT("UnitDataRules", "MissingSkill", "StartingSkills[{0}] is missing or invalid. / StartingSkills[{0}] 참조가 없거나 유효하지 않습니다."), FText::AsNumber(Index));
            return false;
        }
        FCombatRoundSkill Definition;
        if (!Skill->ResolveRoundSkill(Definition, OutError)) return false;
        if (RunRecoveryRules::IsConsumable(Definition))
        {
            OutError = NSLOCTEXT("UnitDataRules", "ConsumableStockRequired", "Consumables require tagged Run stock instead of an acquired skill slot. / 소모품은 습득 스킬 슬롯 대신 태그가 지정된 Run 재고가 필요합니다.");
            return false;
        }
        if (SkillIds.Contains(Definition.SkillId))
        {
            OutError = FText::Format(NSLOCTEXT("UnitDataRules", "DuplicateSkill", "Skill asset ID is duplicated: {0}. / 스킬 에셋 ID가 중복됩니다: {0}."), FText::FromName(Definition.SkillId));
            return false;
        }
        SkillIds.Add(Definition.SkillId);
    }
    return true;
}

bool UnitDataRules::IsUsableClass(const UClass* Class)
{
    return Class && !Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists);
}
