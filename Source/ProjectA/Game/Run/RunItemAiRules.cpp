#include "Game/Run/RunItemAiRules.h"

#include "Algo/Count.h"
#include "Algo/Find.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiTargetFilter, "AI.Target.Filter");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiTargetSort, "AI.Target.Sort");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiSkill, "AI.Skill");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiMove, "AI.Move");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AiParty, "AI.Party");

namespace RunItemAiTags
{
    UE_DEFINE_GAMEPLAY_TAG(FilterRangedWeapon, "AI.Target.Filter.RangedWeapon");
    UE_DEFINE_GAMEPLAY_TAG(FilterHealer, "AI.Target.Filter.Healer");
    UE_DEFINE_GAMEPLAY_TAG(FilterLastAttacker, "AI.Target.Filter.LastAttacker");
    UE_DEFINE_GAMEPLAY_TAG(FilterNoStatus, "AI.Target.Filter.NoStatus");
    UE_DEFINE_GAMEPLAY_TAG(FilterDisabled, "AI.Target.Filter.Disabled");
    UE_DEFINE_GAMEPLAY_TAG(FilterAllyAttacker, "AI.Target.Filter.AllyAttacker");
    UE_DEFINE_GAMEPLAY_TAG(FilterGuardedAllyAttacker, "AI.Target.Filter.GuardedAllyAttacker");
    UE_DEFINE_GAMEPLAY_TAG(SortLowestHealth, "AI.Target.Sort.LowestHealth");
    UE_DEFINE_GAMEPLAY_TAG(SortHighestHealth, "AI.Target.Sort.HighestHealth");
    UE_DEFINE_GAMEPLAY_TAG(SortFarthest, "AI.Target.Sort.Farthest");
    UE_DEFINE_GAMEPLAY_TAG(SortHighestIntelligence, "AI.Target.Sort.HighestIntelligence");
    UE_DEFINE_GAMEPLAY_TAG(SortHighestPower, "AI.Target.Sort.HighestPower");
    UE_DEFINE_GAMEPLAY_TAG(SortMostCrowded, "AI.Target.Sort.MostCrowded");
    UE_DEFINE_GAMEPLAY_TAG(SkillHighestDamage, "AI.Skill.HighestDamage");
    UE_DEFINE_GAMEPLAY_TAG(SkillDefensive, "AI.Skill.Defensive");
    UE_DEFINE_GAMEPLAY_TAG(SkillProtectAlly, "AI.Skill.ProtectAlly");
    UE_DEFINE_GAMEPLAY_TAG(MoveKite, "AI.Move.Kite");
    UE_DEFINE_GAMEPLAY_TAG(MoveStayNearAlly, "AI.Move.StayNearAlly");
    UE_DEFINE_GAMEPLAY_TAG(MoveBackline, "AI.Move.Backline");
    UE_DEFINE_GAMEPLAY_TAG(PartyShareTarget, "AI.Party.ShareTarget");
    UE_DEFINE_GAMEPLAY_TAG(FilterPoisoned, "AI.Target.Filter.Poisoned");
    UE_DEFINE_GAMEPLAY_TAG(FilterShocked, "AI.Target.Filter.Shocked");
    UE_DEFINE_GAMEPLAY_TAG(SkillAreaThree, "AI.Skill.AreaThree");
    UE_DEFINE_GAMEPLAY_TAG(MoveRetreat, "AI.Move.Retreat");
    UE_DEFINE_GAMEPLAY_TAG(FilterCasting, "AI.Target.Filter.Casting");
    UE_DEFINE_GAMEPLAY_TAG(FilterPursue, "AI.Target.Filter.Pursue");
    UE_DEFINE_GAMEPLAY_TAG(MoveClearLine, "AI.Move.ClearLine");
    UE_DEFINE_GAMEPLAY_TAG(SkillSaveAmmo, "AI.Skill.SaveAmmo");
    UE_DEFINE_GAMEPLAY_TAG(FilterChilled, "AI.Target.Filter.Chilled");
    UE_DEFINE_GAMEPLAY_TAG(SkillInterrupt, "AI.Skill.Interrupt");
    UE_DEFINE_GAMEPLAY_TAG(FilterIsolated, "AI.Target.Filter.Isolated");
    UE_DEFINE_GAMEPLAY_TAG(FilterEvadedCaster, "AI.Target.Filter.EvadedCaster");
    UE_DEFINE_GAMEPLAY_TAG(SkillQuickResponse, "AI.Skill.QuickResponse");
    UE_DEFINE_GAMEPLAY_TAG(FilterUnengaged, "AI.Target.Filter.Unengaged");
    UE_DEFINE_GAMEPLAY_TAG(FilterRevenge, "AI.Target.Filter.Revenge");
    UE_DEFINE_GAMEPLAY_TAG(SkillRevenge, "AI.Skill.Revenge");
    UE_DEFINE_GAMEPLAY_TAG(MoveRegroup, "AI.Move.Regroup");
    UE_DEFINE_GAMEPLAY_TAG(SkillSpreadShield, "AI.Skill.SpreadShield");
    UE_DEFINE_GAMEPLAY_TAG(SkillProjectile, "AI.Skill.Projectile");
    UE_DEFINE_GAMEPLAY_TAG(MoveCounterRange, "AI.Move.CounterRange");
    UE_DEFINE_GAMEPLAY_TAG(MoveHoldPosition, "AI.Move.HoldPosition");
    UE_DEFINE_GAMEPLAY_TAG(FilterEvadedShooter, "AI.Target.Filter.EvadedShooter");
    UE_DEFINE_GAMEPLAY_TAG(SkillMultiHit, "AI.Skill.MultiHit");
    UE_DEFINE_GAMEPLAY_TAG(SkillMelee, "AI.Skill.Melee");
    UE_DEFINE_GAMEPLAY_TAG(SkillReaction, "AI.Skill.Reaction");
    UE_DEFINE_GAMEPLAY_TAG(FilterTwinAim, "AI.Target.Filter.TwinAim");
}

namespace
{
    using namespace RunItemAiTags;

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
        &FilterRangedWeapon, &FilterHealer, &FilterLastAttacker, &FilterNoStatus, &FilterDisabled, &FilterAllyAttacker, &FilterGuardedAllyAttacker,
        &SortLowestHealth, &SortHighestHealth, &SortFarthest, &SortHighestIntelligence, &SortHighestPower, &SortMostCrowded,
        &SkillHighestDamage, &SkillDefensive, &SkillProtectAlly, &MoveKite, &MoveStayNearAlly, &MoveBackline, &PartyShareTarget,
        &FilterPoisoned, &FilterShocked, &SkillAreaThree, &MoveRetreat, &FilterCasting, &FilterPursue,
        &MoveClearLine, &SkillSaveAmmo, &FilterChilled, &SkillInterrupt, &FilterIsolated, &FilterEvadedCaster,
        &SkillQuickResponse, &FilterUnengaged, &FilterRevenge, &SkillRevenge, &MoveRegroup, &SkillSpreadShield,
        &SkillProjectile, &MoveCounterRange, &MoveHoldPosition, &FilterEvadedShooter, &SkillMultiHit, &SkillMelee,
        &SkillReaction, &FilterTwinAim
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
