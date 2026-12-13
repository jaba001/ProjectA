#include "Game/Run/RunItemAiRules.h"

#include "Algo/Count.h"
#include "Algo/Find.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiTargetFilter, "AI.Target.Filter");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiTargetSort, "AI.Target.Sort");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSkill, "AI.Skill");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiMove, "AI.Move");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiParty, "AI.Party");

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiFilterRangedWeapon, "AI.Target.Filter.RangedWeapon");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiFilterHealer, "AI.Target.Filter.Healer");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiFilterLastAttacker, "AI.Target.Filter.LastAttacker");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiFilterNoStatus, "AI.Target.Filter.NoStatus");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiFilterDisabled, "AI.Target.Filter.Disabled");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiFilterAllyAttacker, "AI.Target.Filter.AllyAttacker");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiFilterGuardedAllyAttacker, "AI.Target.Filter.GuardedAllyAttacker");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSortLowestHealth, "AI.Target.Sort.LowestHealth");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSortHighestHealth, "AI.Target.Sort.HighestHealth");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSortFarthest, "AI.Target.Sort.Farthest");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSortHighestIntelligence, "AI.Target.Sort.HighestIntelligence");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSortHighestPower, "AI.Target.Sort.HighestPower");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSortMostCrowded, "AI.Target.Sort.MostCrowded");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSkillHighestDamage, "AI.Skill.HighestDamage");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSkillDefensive, "AI.Skill.Defensive");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiMoveKite, "AI.Move.Kite");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiMoveStayNearAlly, "AI.Move.StayNearAlly");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiMoveBackline, "AI.Move.Backline");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiPartyShareTarget, "AI.Party.ShareTarget");

namespace
{
    struct FAiRuleGroup
    {
        const FNativeGameplayTag* Parent;
        int32 MaximumLines;
    };

    // Two filters chain in authored order; every other group allows one line.
    // 대상 조건 두 줄은 작성 순서대로 이어지고, 나머지 그룹은 한 줄만 허용합니다.
    const FAiRuleGroup AiRuleGroups[] = {{&TAG_AiTargetFilter, 2}, {&TAG_AiTargetSort, 1}, {&TAG_AiSkill, 1}, {&TAG_AiMove, 1}, {&TAG_AiParty, 1}};

    const FNativeGameplayTag* const KnownAiRules[] =
    {
        &TAG_AiFilterRangedWeapon, &TAG_AiFilterHealer, &TAG_AiFilterLastAttacker, &TAG_AiFilterNoStatus, &TAG_AiFilterDisabled, &TAG_AiFilterAllyAttacker, &TAG_AiFilterGuardedAllyAttacker,
        &TAG_AiSortLowestHealth, &TAG_AiSortHighestHealth, &TAG_AiSortFarthest, &TAG_AiSortHighestIntelligence, &TAG_AiSortHighestPower, &TAG_AiSortMostCrowded,
        &TAG_AiSkillHighestDamage, &TAG_AiSkillDefensive, &TAG_AiMoveKite, &TAG_AiMoveStayNearAlly, &TAG_AiMoveBackline, &TAG_AiPartyShareTarget
    };
}

bool RunItemAiRules::Parse(const FString& Text, TArray<FGameplayTag>& OutRules, FString& OutError)
{
    TArray<FGameplayTag> Rules;
    TArray<FString> Parts;
    Text.ParseIntoArray(Parts, TEXT(";"));
    for (const FString& Part : Parts)
    {
        const FName Name(*Part.TrimStartAndEnd());
        if (Name.IsNone()) continue;
        const FNativeGameplayTag* const* Known = Algo::FindByPredicate(KnownAiRules, [Name](const FNativeGameplayTag* Rule) { return Rule->GetTag().GetTagName() == Name; });
        if (!Known)
        {
            OutError = FString::Printf(TEXT("알 수 없는 AI 줄입니다: %s"), *Name.ToString());
            return false;
        }
        const FGameplayTag Rule = (*Known)->GetTag();
        if (Rules.Contains(Rule))
        {
            OutError = FString::Printf(TEXT("AI 줄이 중복됩니다: %s"), *Name.ToString());
            return false;
        }
        Rules.Add(Rule);
    }
    if (Rules.Num() > MaximumLines)
    {
        OutError = FString::Printf(TEXT("AI 줄은 최대 %d줄입니다."), MaximumLines);
        return false;
    }
    for (const FAiRuleGroup& Group : AiRuleGroups)
    {
        const FGameplayTag Parent = Group.Parent->GetTag();
        if (Algo::CountIf(Rules, [&Parent](const FGameplayTag& Rule) { return Rule.MatchesTag(Parent); }) > Group.MaximumLines)
        {
            OutError = FString::Printf(TEXT("같은 그룹의 AI 줄이 충돌합니다: %s"), *Parent.ToString());
            return false;
        }
    }
    OutRules = MoveTemp(Rules);
    OutError.Reset();
    return true;
}
