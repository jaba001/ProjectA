#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Unit/PlayerUnit.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Profession/ProfessionBase.h"
#include "Unit/UnitDataRules.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "DataAsset/CharacterAppearanceCatalog.h"

TSubclassOf<APlayerUnit> UPartyDefinitionDataAsset::ResolvePlayerClass(FName ClassId) const
{
    const FProfessionDefinition* Profession = Professions.Find(ClassId);
    if (Profession && Profession->CombatClass)
    {
        return Profession->CombatClass;
    }
    const TSubclassOf<APlayerUnit>* Found = PlayerUnitClasses.Find(ClassId);
    if (Found && *Found)
    {
        return *Found;
    }

    return FallbackPlayerUnitClass;
}

UPartyDefinitionDataAsset::UPartyDefinitionDataAsset()
{
    UnarmedStartingSkill = TSoftObjectPtr<USkillDefinitionDataAsset>(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack")));
    for (TSubclassOf<UProfessionBase> ProfessionClass : UProfessionBase::GetPlayableClasses())
    {
        const UProfessionBase* Profession = ProfessionClass->GetDefaultObject<UProfessionBase>();
        FProfessionDefinition& Definition = Professions.Add(Profession->ClassId);
        Definition.ProfessionClass = ProfessionClass;
        Definition.DisplayName = Profession->DisplayName;
        Definition.Description = Profession->Description;
        Definition.MaxHP = Profession->MaxHP;
        Definition.Speed = Profession->Speed;
        Definition.Strength = Profession->Strength;
        Definition.Intelligence = Profession->Intelligence;
    }
}

bool UPartyDefinitionDataAsset::ResolveProfession(FName ClassId, FProfessionDefinition& OutDefinition) const
{
    FText Error;
    return ResolveProfession(ClassId, OutDefinition, Error);
}

bool UPartyDefinitionDataAsset::ResolveProfession(FName ClassId, FProfessionDefinition& OutDefinition, FText& OutError) const
{
    OutError = FText::GetEmpty();
    const auto Fail = [this, ClassId, &OutError](const FText& Reason)
    {
        OutError = FText::FromString(FString::Printf(TEXT("%s [%s] · %s"), *GetPathName(), *ClassId.ToString(), *Reason.ToString()));
        return false;
    };
    if (!UProfessionBase::FindProfession(ClassId))
    {
        return Fail(FText::FromString(TEXT("전사·마법사·궁수·도적 중 하나를 선택하세요. 이전 테스트 직업으로 저장했다면 새 게임을 시작해 주세요.")));
    }
    const FProfessionDefinition* Definition = Professions.Find(ClassId);
    if (!Definition)
    {
        return Fail(FText::FromString(TEXT("직업 정의가 없습니다.")));
    }
    OutDefinition = *Definition;
    if (!UnitDataRules::IsUsableClass(OutDefinition.ProfessionClass.Get()))
    {
        return Fail(FText::FromString(TEXT("ProfessionClass에 생성 가능한 직업 클래스를 지정하세요.")));
    }
    const UProfessionBase* Profession = OutDefinition.ProfessionClass->GetDefaultObject<UProfessionBase>();
    if (Profession->ClassId != ClassId)
    {
        return Fail(FText::FromString(TEXT("ProfessionClass의 ClassId가 직업 목록의 ClassId와 일치해야 합니다.")));
    }
    OutDefinition.DisplayName = Profession->DisplayName;
    OutDefinition.Description = Profession->Description;
    OutDefinition.CombatClass = ResolvePlayerClass(ClassId);
    if (!OutDefinition.CombatClass)
    {
        return Fail(FText::FromString(TEXT("CombatClass, PlayerUnitClasses 또는 FallbackPlayerUnitClass를 지정하세요.")));
    }
    if (!UnitDataRules::IsUsableClass(OutDefinition.CombatClass.Get()))
    {
        return Fail(FText::Format(FText::FromString(TEXT("추상 클래스나 사용 중단된 클래스는 CombatClass로 사용할 수 없습니다. ({0})")), FText::FromString(OutDefinition.CombatClass->GetPathName())));
    }
    const APlayerUnit* Defaults = OutDefinition.CombatClass->GetDefaultObject<APlayerUnit>();
    UCharacterAppearanceCatalog* ClassCatalog = Defaults->CharacterAppearance ? Defaults->CharacterAppearance->AppearanceCatalog.Get() : nullptr;
    if (!OutDefinition.AppearanceCatalog) OutDefinition.AppearanceCatalog = ClassCatalog;
    if (OutDefinition.AppearanceCatalog != ClassCatalog)
    {
        return Fail(NSLOCTEXT("PartyDefinition", "AppearanceCatalogMismatch", "직업과 전투 클래스의 의상 목록이 일치해야 합니다."));
    }
    if (OutDefinition.bUseUnitClassDefaults)
    {
        OutDefinition.MaxHP = Profession->MaxHP;
        OutDefinition.Speed = Profession->Speed;
        OutDefinition.Strength = Profession->Strength;
        OutDefinition.Intelligence = Profession->Intelligence;
        OutDefinition.StartingSkills = Defaults->GetEquippedSkillDataAssets();
    }
    if (!UnitDataRules::IsValidMaxHP(OutDefinition.MaxHP))
    {
        return Fail(FText::FromString(TEXT("최대 체력(MaxHP)은 1000000 이하의 유한한 양수여야 합니다.")));
    }
    if (!UnitDataRules::IsValidSpeed(OutDefinition.Speed))
    {
        return Fail(FText::FromString(TEXT("속도(Speed)는 0~1000000 범위의 유한한 값이어야 합니다.")));
    }
    if (!UnitDataRules::IsValidAttribute(OutDefinition.Strength) || !UnitDataRules::IsValidAttribute(OutDefinition.Intelligence))
    {
        return Fail(NSLOCTEXT("PartyDefinition", "InvalidStrengthIntelligence", "힘과 지능은 0~1000000 범위의 유한한 값이어야 합니다."));
    }
    OutDefinition.MaxMP = RunRecoveryRules::GetMaxMPValue(OutDefinition.Intelligence);
    if (!UnitDataRules::IsValidMP(OutDefinition.MaxMP, 0))
    {
        return Fail(FText::FromString(TEXT("최대 마나(MaxMP)는 0~10000이어야 합니다.")));
    }
    FText SkillsError;
    if (!UnitDataRules::ValidateSkills(OutDefinition.StartingSkills, true, SkillsError)) return Fail(SkillsError);
    return true;
}

bool UPartyDefinitionDataAsset::ValidateMemberAppearance(const FRunPartyMember& Member, FText& OutError) const
{
    OutError = FText::GetEmpty();
    if (Member.Appearance.IsEmpty()) return true;
    FProfessionDefinition Definition;
    return ResolveProfession(Member.ClassId, Definition, OutError) && Definition.ValidateAppearance(Member.Appearance, OutError);
}

bool FProfessionDefinition::ValidateAppearance(const FCharacterAppearanceSelection& Appearance, FText& OutError) const
{
    OutError = FText::GetEmpty();
    if (Appearance.IsEmpty()) return true;
    if (AppearanceCatalog) return AppearanceCatalog->ValidateSelection(Appearance, OutError);
    OutError = FText::FromString(TEXT("이 직업에서 사용할 수 없는 외형입니다."));
    return false;
}

bool UPartyDefinitionDataAsset::ResolveStartingSkills(FName ClassId, TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const
{
    OutSkills.Reset();
    OutError = FText::GetEmpty();
    if (!UProfessionBase::FindProfession(ClassId))
    {
        OutError = NSLOCTEXT("PartyDefinition", "UnsupportedStartingProfession", "비무장 시작 스킬을 받을 수 없는 직업입니다.");
        return false;
    }
    USkillDefinitionDataAsset* Skill = UnarmedStartingSkill.LoadSynchronous();
    FCombatRoundSkill Definition;
    if (!IsValid(Skill))
    {
        OutError = NSLOCTEXT("PartyDefinition", "MissingUnarmedSkill", "비무장 시작 스킬 에셋을 불러올 수 없습니다.");
        return false;
    }
    if (!Skill->ResolveRoundSkill(Definition, OutError)) return false;
    OutSkills.Add(Skill);
    return true;
}

bool UPartyDefinitionDataAsset::ResolveMemberSkills(const FRunPartyMember& Member, TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const
{
    FProfessionDefinition Profession;
    if (!ResolveProfession(Member.ClassId, Profession, OutError))
    {
        OutSkills.Reset();
        return false;
    }
    return Profession.ResolveMemberSkills(Member, OutSkills, OutError);
}

bool FProfessionDefinition::ResolveMemberSkills(const FRunPartyMember& Member, TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const
{
    OutError = FText::GetEmpty();
    OutSkills.Reset();
    if (!Member.bHasSkillLoadout)
    {
        if (!Member.Skills.IsEmpty())
        {
            OutError = NSLOCTEXT("PartyDefinition", "UnversionedMemberSkills", "이전 저장 형식에 명시되지 않은 스킬 장착 데이터가 있습니다.");
            return false;
        }
        OutSkills = StartingSkills;
        return true;
    }
    if (!UnitDataRules::IsValidSkillCount(Member.Skills.Num(), true))
    {
        OutError = NSLOCTEXT("PartyDefinition", "InvalidMemberSkillCount", "캐릭터의 저장된 스킬이 한 개 이상 필요합니다.");
        return false;
    }
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
    Skills.Reserve(Member.Skills.Num());
    for (const FSoftObjectPath& Path : Member.Skills)
    {
        USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
        if (!IsValid(Skill))
        {
            OutError = FText::Format(NSLOCTEXT("PartyDefinition", "MissingMemberSkill", "저장된 스킬 에셋을 불러올 수 없습니다: {0}"), FText::FromString(Path.ToString()));
            return false;
        }
        Skills.Add(Skill);
    }
    if (!UnitDataRules::ValidateSkills(Skills, true, OutError)) return false;
    OutSkills = MoveTemp(Skills);
    return true;
}

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UPartyDefinitionDataAsset::IsDataValid(FDataValidationContext& Context) const
{
    const EDataValidationResult ParentResult = Super::IsDataValid(Context);
    bool bValid = ParentResult != EDataValidationResult::Invalid;
    if (Professions.IsEmpty())
    {
        Context.AddError(FText::FromString(TEXT("직업 정의가 한 개 이상 필요합니다.")));
        bValid = false;
    }
    for (const TPair<FName, FProfessionDefinition>& Entry : Professions)
    {
        if (Entry.Key.IsNone())
        {
            Context.AddError(FText::FromString(TEXT("직업 ID는 None일 수 없습니다.")));
            bValid = false;
            continue;
        }
        FProfessionDefinition Definition;
        FText Error;
        if (!ResolveProfession(Entry.Key, Definition, Error))
        {
            Context.AddError(Error);
            bValid = false;
        }
        else
        {
            TArray<TObjectPtr<USkillDefinitionDataAsset>> StartingSkills;
            if (!ResolveStartingSkills(Entry.Key, StartingSkills, Error))
            {
                Context.AddError(Error);
                bValid = false;
            }
        }
    }
    return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif

FText UPartyDefinitionDataAsset::GetProfessionSummary(FName ClassId) const
{
    FProfessionDefinition Definition;
    if (!ResolveProfession(ClassId, Definition)) return FText::FromString(TEXT("직업 전투 설정을 확인해 주세요."));

    FNumberFormattingOptions HPFormat;
    HPFormat.SetMaximumFractionalDigits(0);
    return FText::Format(FText::FromString(TEXT("{0} · HP {1} · MP {2}\n힘 {3} · 민첩 {4} · 지능 {5}")),
        Definition.DisplayName, FText::AsNumber(Definition.MaxHP, &HPFormat), Definition.MaxMP,
        FText::AsNumber(Definition.Strength), FText::AsNumber(Definition.Speed), FText::AsNumber(Definition.Intelligence));
}

FText UPartyDefinitionDataAsset::GetProfessionDetails(FName ClassId) const
{
    const FText Summary = GetProfessionSummary(ClassId);
    const TArray<FRunItemDefinition> Items = RunEquipmentRules::GetStartingItemPreviews(ClassId);
    if (Items.IsEmpty()) return Summary;
    // The encyclopedia lists quantities while character creation shows each equipped item separately.
    // 도감에서는 수량을 합치고 캐릭터 생성창에서는 착용할 아이템을 각각 표시합니다.
    TMap<FName, int32> Counts;
    for (const FRunItemDefinition& Item : Items) ++Counts.FindOrAdd(Item.ItemId);
    TArray<FText> Names;
    for (const FRunItemDefinition& Item : Items)
    {
        int32 Count;
        if (!Counts.RemoveAndCopyValue(Item.ItemId, Count)) continue;
        Names.Add(Count > 1 ? FText::Format(FText::FromString(TEXT("{0} ×{1}")), Item.DisplayName, Count) : Item.DisplayName);
    }
    return FText::Format(FText::FromString(TEXT("{0}\n\n시작 아이템\n• {1}")), Summary, FText::Join(FText::FromString(TEXT("\n• ")), Names));
}
