#include "Game/Run/RunRecoveryTypes.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Heal.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "Serialization/Csv/CsvParser.h"
#include "Unit/UnitDataRules.h"

namespace
{
    UE_DEFINE_GAMEPLAY_TAG_STATIC(ConsumableTag, "Item.Consumable");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(HealingItemTag, "Item.Consumable.Healing");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(HealthPotionTag, "Item.Consumable.Potion.Health");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(ManaPotionTag, "Item.Consumable.Potion.Mana");

    bool IsValidPotionId(const FString& Value)
    {
        if (Value.IsEmpty() || Value.Len() > 64) return false;
        for (const TCHAR Character : Value)
        {
            if (!FChar::IsAlnum(Character) && Character != TEXT('_')) return false;
        }
        return true;
    }

    bool IsValidPotion(const FRunPotionDefinition& Potion)
    {
        const bool bKnownKind = Potion.ItemTag == HealthPotionTag || Potion.ItemTag == ManaPotionTag;
        const bool bValidAmount = Potion.bRestoreFull ? Potion.Amount == 0.0f : FMath::IsFinite(Potion.Amount) && Potion.Amount > 0.0f && Potion.Amount <= UnitDataRules::MaxStatValue;
        return !Potion.PotionId.IsNone() && !Potion.DisplayName.IsEmpty() && bKnownKind && Potion.RarityTag.IsValid() && bValidAmount && Potion.Price > 0 && Potion.Price <= RunRecoveryRules::MaximumQuantity;
    }
}

float RunRecoveryRules::GetMaxMP(float Intelligence) { return FMath::Max(0.0f, Intelligence) * MPPerIntelligence; }
int32 RunRecoveryRules::GetMaxMPValue(float Intelligence) { return FMath::Clamp(FMath::RoundToInt(GetMaxMP(Intelligence)), 0, UnitDataRules::MaxMPValue); }
FGameplayTag RunRecoveryRules::GetHealthPotionTag() { return HealthPotionTag; }
FGameplayTag RunRecoveryRules::GetManaPotionTag() { return ManaPotionTag; }

bool RunRecoveryRules::LoadPotionCatalog(TArray<FRunPotionDefinition>& OutPotions, FText& OutError)
{
    OutError = NSLOCTEXT("RunRecoveryTypesText", "InvalidPotionCsv", "물약 CSV의 열·ID·태그·회복량 또는 가격이 올바르지 않습니다.");
    FString CsvText;
    if (!FFileHelper::LoadFileToString(CsvText, *FPaths::Combine(FPaths::ProjectDir(), TEXT("DataCatalogs/POTIONS.csv")))) return false;
    const FCsvParser Parser(MoveTemp(CsvText));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const TCHAR* Headers[] = {TEXT("물약 ID"), TEXT("게임 내 이름"), TEXT("분류 태그"), TEXT("등급 태그"), TEXT("회복량"), TEXT("가격(G)"), TEXT("비고")};
    if (Rows.Num() < 2 || Rows.Num() > MaximumPotionTypes + 1 || Rows[0].Num() != UE_ARRAY_COUNT(Headers)) return false;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Headers); ++Index) if (FCString::Strcmp(Rows[0][Index], Headers[Index]) != 0) return false;
    TArray<FRunPotionDefinition> Potions;
    for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
    {
        const TArray<const TCHAR*>& Row = Rows[RowIndex];
        if (Row.Num() != UE_ARRAY_COUNT(Headers) || !IsValidPotionId(Row[0])) return false;
        FRunPotionDefinition& Potion = Potions.AddDefaulted_GetRef();
        Potion.PotionId = FName(Row[0]);
        Potion.DisplayName = FText::FromString(FString(Row[1]).TrimStartAndEnd());
        Potion.ItemTag = FGameplayTag::RequestGameplayTag(FName(Row[2]), false);
        Potion.RarityTag = FGameplayTag::RequestGameplayTag(FName(Row[3]), false);
        const FString Amount = FString(Row[4]).TrimStartAndEnd();
        Potion.bRestoreFull = Amount == TEXT("전부");
        if (!Potion.bRestoreFull)
        {
            if (!Amount.IsNumeric()) return false;
            Potion.Amount = FCString::Atof(*Amount);
        }
        const FString Price = FString(Row[5]).TrimStartAndEnd();
        if (!Price.IsNumeric() || Price.Contains(TEXT("."))) return false;
        Potion.Price = FCString::Atoi(*Price);
        if (!IsValidPotion(Potion) || Potions.FilterByPredicate([&Potion](const FRunPotionDefinition& Other) { return Other.PotionId == Potion.PotionId; }).Num() > 1) return false;
    }
    OutPotions = MoveTemp(Potions);
    OutError = FText::GetEmpty();
    return true;
}

const FRunPotionDefinition* RunRecoveryRules::FindPotion(const FRunRecoveryState& State, FName PotionId)
{
    return State.SchemaVersion == PotionSchemaVersion ? State.Potions.FindByPredicate([PotionId](const FRunPotionDefinition& Potion) { return Potion.PotionId == PotionId; }) : nullptr;
}

bool RunRecoveryRules::ValidatePotionStacks(const FRunRecoveryState& State, const TArray<FRunPotionStack>& Stacks)
{
    if (Stacks.Num() > MaximumPotionTypes) return false;
    TSet<FName> Ids;
    for (const FRunPotionStack& Stack : Stacks)
    {
        if (!FindPotion(State, Stack.PotionId) || Ids.Contains(Stack.PotionId) || Stack.Quantity <= 0 || Stack.Quantity > MaximumQuantity) return false;
        Ids.Add(Stack.PotionId);
    }
    return true;
}

float RunRecoveryRules::ApplyPotion(const FRunPotionDefinition& Potion, float Current, float Maximum)
{
    return Potion.bRestoreFull ? Maximum : FMath::Min(Maximum, Current + Potion.Amount);
}

FGameplayTag RunRecoveryRules::GetConsumableTag() { return ConsumableTag; }
FGameplayTag RunRecoveryRules::GetHealingItemTag() { return HealingItemTag; }
FSoftObjectPath RunRecoveryRules::GetHealingSkillPath() { return FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Consumables/DA_HealthPotion.DA_HealthPotion")); }
bool RunRecoveryRules::IsConsumable(const FCombatRoundSkill& Skill) { return Skill.EffectTags.HasTag(GetConsumableTag()); }

bool RunRecoveryRules::ResolveStack(const FRunConsumableStack& Stack, FCombatRoundSkill& OutSkill, FText& OutError)
{
    OutError = NSLOCTEXT("RunRecoveryTypesText", "M_1D288C28", "소모품 태그, 수량 또는 회복 스킬이 올바르지 않습니다.");
    if (!Stack.ItemTag.IsValid() || !Stack.ItemTag.MatchesTag(GetConsumableTag()) || Stack.Quantity < 0 || Stack.Quantity > MaximumQuantity || !Stack.Skill.IsValid() || !Stack.Skill.GetAssetPathString().StartsWith(TEXT("/Game/User_JeHoon/"))) return false;
    const USkillDefinitionDataAsset* Definition = Cast<USkillDefinitionDataAsset>(Stack.Skill.TryLoad());
    if (!Definition || !Definition->ResolveRoundSkill(OutSkill, OutError)) return false;
    return IsConsumable(OutSkill) && OutSkill.EffectTags.HasTagExact(Stack.ItemTag) && OutSkill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal) && !OutSkill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage) && !OutSkill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield) && OutSkill.TargetRule == ESkillTargetRule::AllyUnit && OutSkill.Kind == ECombatRoundSkillKind::Melee && OutSkill.Approach == ECombatRoundApproach::None && !OutSkill.bUseEffectCollision && !OutSkill.bUseWeaponTrace && !OutSkill.bUseMeleeAreaCollision && OutSkill.Chain.MaxTargets == 1 && OutSkill.Power > 0.f && OutSkill.EffectClass == UGE_Heal::StaticClass();
}

bool RunRecoveryRules::ValidateStacks(const TArray<FRunConsumableStack>& Stacks, FText& OutError)
{
    if (Stacks.Num() > MaximumStackTypes) return false;
    TSet<FGameplayTag> Tags;
    TSet<FName> Skills;
    for (const FRunConsumableStack& Stack : Stacks)
    {
        FCombatRoundSkill Skill;
        if (!ResolveStack(Stack, Skill, OutError) || Tags.Contains(Stack.ItemTag) || Skills.Contains(Skill.SkillId)) return false;
        Tags.Add(Stack.ItemTag);
        Skills.Add(Skill.SkillId);
    }
    return true;
}

bool RunRecoveryRules::ValidateState(const FRunRecoveryState& State, FText& OutError)
{
    if (State.SchemaVersion == PotionSchemaVersion)
    {
        // Potion Runs keep the spring service but own no combat consumable.
        // 물약 Run은 샘물 서비스를 유지하되 전투용 소모품을 갖지 않습니다.
        OutError = NSLOCTEXT("RunRecoveryTypesText", "InvalidPotionRules", "저장된 물약·회복 규칙이 올바르지 않습니다.");
        if (State.Revision < 0 || State.ConsumableTag.IsValid() || State.HealingSkill.IsValid() || State.StartingQuantity != 0 || State.RecoveryPrice <= 0 || !FMath::IsFinite(State.RecoveryHP) || State.RecoveryHP <= 0.f || State.RecoveryHP > UnitDataRules::MaxStatValue) return false;
        if (State.Potions.IsEmpty() || State.Potions.Num() > MaximumPotionTypes) return false;
        TSet<FName> Ids;
        for (const FRunPotionDefinition& Potion : State.Potions)
        {
            if (!IsValidPotion(Potion) || Ids.Contains(Potion.PotionId)) return false;
            Ids.Add(Potion.PotionId);
        }
        return true;
    }
    if (State.SchemaVersion != 1 || !State.Potions.IsEmpty() || State.Revision < 0 || State.StartingQuantity < 0 || State.StartingQuantity > MaximumQuantity || State.ConsumablePrice <= 0 || State.RecoveryPrice <= 0 || State.RevivalPrice <= 0 || !FMath::IsFinite(State.RecoveryHP) || State.RecoveryHP <= 0.f || State.RecoveryHP > UnitDataRules::MaxStatValue || !FMath::IsFinite(State.RevivalFraction) || State.RevivalFraction <= 0.f || State.RevivalFraction > 1.f) return false;
    FRunConsumableStack Stack;
    Stack.ItemTag = State.ConsumableTag;
    Stack.Skill = State.HealingSkill;
    Stack.Quantity = State.StartingQuantity;
    FCombatRoundSkill Skill;
    return ResolveStack(Stack, Skill, OutError);
}
