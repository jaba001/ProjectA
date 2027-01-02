#include "Game/Run/RunItemAiRules.h"

#include "Algo/Count.h"
#include "Algo/Find.h"
#include "Game/Run/RunTypes.h"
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
    UE_DEFINE_GAMEPLAY_TAG(FilterShielded, "AI.Target.Filter.Shielded");
    UE_DEFINE_GAMEPLAY_TAG(FilterBleeding, "AI.Target.Filter.Bleeding");
    UE_DEFINE_GAMEPLAY_TAG(FilterBurning, "AI.Target.Filter.Burning");
    UE_DEFINE_GAMEPLAY_TAG(FilterNearby, "AI.Target.Filter.Nearby");
    UE_DEFINE_GAMEPLAY_TAG(FilterUnburned, "AI.Target.Filter.Unburned");
    UE_DEFINE_GAMEPLAY_TAG(FilterUnpoisoned, "AI.Target.Filter.Unpoisoned");
    UE_DEFINE_GAMEPLAY_TAG(FilterApproaching, "AI.Target.Filter.Approaching");
    UE_DEFINE_GAMEPLAY_TAG(FilterOpenShot, "AI.Target.Filter.OpenShot");
    UE_DEFINE_GAMEPLAY_TAG(SortHighestStrength, "AI.Target.Sort.HighestStrength");
    UE_DEFINE_GAMEPLAY_TAG(SortNearest, "AI.Target.Sort.Nearest");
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

    struct FAiRule
    {
        const FNativeGameplayTag* Tag;
        const TCHAR* Description;
    };

    // Keep each accepted rule and its player-facing priority together.
    // 허용하는 전술 규칙과 플레이어에게 보여 줄 우선순위를 함께 관리합니다.
    const FAiRule KnownAiRules[] =
    {
        {&FilterRangedWeapon, TEXT("투사체 스킬을 가진 적 우선")},
        {&FilterHealer, TEXT("회복 스킬을 가진 적 우선")},
        {&FilterLastAttacker, TEXT("마지막으로 자신에게 피해를 준 적 우선")},
        {&FilterNoStatus, TEXT("상태이상이 없는 적 우선")},
        {&FilterDisabled, TEXT("스턴 상태인 적 우선")},
        {&FilterAllyAttacker, TEXT("엄호 · 지정 동료에게 접근하는 적 우선, 기본은 HP 비율이 가장 낮은 아군의 공격자")},
        {&FilterGuardedAllyAttacker, TEXT("호위 · 지정 동료의 공격자 우선, 기본은 가장 가까운 아군의 공격자")},
        {&FilterPoisoned, TEXT("중독된 적 우선")},
        {&FilterShocked, TEXT("감전된 적 우선")},
        {&FilterChilled, TEXT("냉각된 적 우선")},
        {&FilterShielded, TEXT("보호막이 있는 적 우선")},
        {&FilterBleeding, TEXT("출혈 중인 적 우선")},
        {&FilterBurning, TEXT("화상 중인 적 우선")},
        {&FilterNearby, TEXT("3m 안의 적 우선")},
        {&FilterUnburned, TEXT("화상이 없는 적 우선")},
        {&FilterUnpoisoned, TEXT("중독되지 않은 적 우선")},
        {&FilterApproaching, TEXT("접근 중인 적 우선")},
        {&FilterOpenShot, TEXT("사선이 열린 적 우선")},
        {&SortHighestStrength, TEXT("힘이 가장 높은 적 우선")},
        {&SortNearest, TEXT("가장 가까운 적 우선")},
        {&FilterCasting, TEXT("스킬을 시전 중인 적 우선")},
        {&FilterIsolated, TEXT("반경 3m에 다른 적이 없는 대상 우선")},
        {&FilterPursue, TEXT("직전 공격 대상을 한 번 더 추적")},
        {&FilterEvadedCaster, TEXT("회피 후 5초 내 첫 공격은 시전자 우선")},
        {&FilterEvadedShooter, TEXT("투사체 회피 후 5초 내 첫 공격은 발사자 우선")},
        {&FilterUnengaged, TEXT("다른 아군이 공격하지 않는 적 우선")},
        {&FilterRevenge, TEXT("첫 아군 사망 후 다음 공격은 처치자 우선")},
        {&FilterTwinAim, TEXT("적 둘 이상을 함께 맞힐 수 있는 표적 우선")},
        {&SortLowestHealth, TEXT("현재 HP가 가장 낮은 적 우선")},
        {&SortHighestHealth, TEXT("현재 HP가 가장 높은 적 우선")},
        {&SortFarthest, TEXT("가장 먼 적 우선")},
        {&SortHighestIntelligence, TEXT("지능이 가장 높은 적 우선")},
        {&SortHighestPower, TEXT("힘과 지능 중 가장 높은 수치를 가진 적 우선")},
        {&SortMostCrowded, TEXT("반경 4m에 다른 적이 가장 많은 대상 우선")},
        {&SkillHighestDamage, TEXT("위력이 가장 높은 공격 우선")},
        {&SkillDefensive, TEXT("HP 50% 이하일 때 자신부터 회복·보호")},
        {&SkillProtectAlly, TEXT("지원 · 다친 아군 중 지정 동료에게 회복·보호막 우선 사용")},
        {&SkillAreaThree, TEXT("적 셋 이상을 맞힐 수 있으면 다중 공격, 아니면 단일 공격 우선")},
        {&SkillSaveAmmo, TEXT("탄약이 1~5발이면 탄약 소모가 가장 적은 사격 우선")},
        {&SkillInterrupt, TEXT("적의 시전이 끝나기 전에 닿는 차단기 우선")},
        {&SkillQuickResponse, TEXT("충전된 공격 중 선딜이 가장 짧은 스킬 우선")},
        {&SkillRevenge, TEXT("복수할 때 위력이 가장 높은 공격 우선")},
        {&SkillSpreadShield, TEXT("지원 · 보호막이 없거나 HP가 30% 이하인 아군 중 지정 동료에게 보호막 우선 부여")},
        {&SkillProjectile, TEXT("투사체 공격 우선")},
        {&SkillMultiHit, TEXT("적 둘 이상을 맞힐 수 있으면 가장 많이 맞히는 공격 우선")},
        {&SkillMelee, TEXT("근접 공격 우선")},
        {&SkillReaction, TEXT("자신을 노린 적이 3m 안에 있거나 시전 중일 때만 반격기 우선")},
        {&MoveKite, TEXT("신발 이동기 사용 시 가장 가까운 적과 거리 벌리기")},
        {&MoveStayNearAlly, TEXT("동행 · 신발 이동기 사용 시 지정 동료 곁 선호, 기본은 가장 가까운 아군")},
        {&MoveBackline, TEXT("신발 이동기 사용 시 표적과 가까운 위치 선호")},
        {&MoveRetreat, TEXT("HP 30% 이하일 때 전투당 한 번 2m 후퇴")},
        {&MoveClearLine, TEXT("신발 이동기 사용 시 표적까지 시야가 트인 위치만 선택")},
        {&MoveRegroup, TEXT("HP 30% 이하일 때 전투당 한 번 아군 쪽으로 최대 2m 이동, 혼자면 후퇴")},
        {&MoveCounterRange, TEXT("신발 이동기 사용 시 가장 가까운 적 쪽을 선호")},
        {&MoveHoldPosition, TEXT("공격을 피할 때만 신발 이동기 사용")},
        {&PartyShareTarget, TEXT("협공 · 지정 동료의 표적 우선, 기본은 가장 많은 아군이 공격하는 적")}
    };

    const FAiRule* FindAiRule(FName Name)
    {
        return Algo::FindByPredicate(KnownAiRules, [Name](const FAiRule& Rule) { return Rule.Tag->GetTag().GetTagName() == Name; });
    }
}

bool RunItemAiRules::CanAssignAlly(const FRunPartyMember& Member)
{
    static const FGameplayTag Head = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"));
    const FRunEquipmentSlot* Helmet = Member.Equipment.Slots.FindByPredicate([](const FRunEquipmentSlot& Slot) { return Slot.SlotTag == Head; });
    if (!Helmet || !Member.Items.IsValidIndex(Helmet->ItemIndex)) return false;
    const TArray<FGameplayTag>& Rules = Member.Items[Helmet->ItemIndex].AiRules;
    return Rules.Contains(RunItemAiTags::FilterGuardedAllyAttacker)
        || Rules.Contains(RunItemAiTags::FilterAllyAttacker)
        || Rules.Contains(RunItemAiTags::PartyShareTarget)
        || Rules.Contains(RunItemAiTags::SkillProtectAlly)
        || Rules.Contains(RunItemAiTags::SkillSpreadShield)
        || Rules.Contains(RunItemAiTags::MoveStayNearAlly);
}

int32 RunItemAiRules::ResolveAllySlot(const FRunPartyMember& Member, TConstArrayView<FRunPartyMember> Party, bool bRequireAlive)
{
    const FGuid Id = Member.Equipment.TacticAllyId;
    if (!Id.IsValid()
        || Id == Member.CharacterId
        || !CanAssignAlly(Member)) return INDEX_NONE;
    const FRunPartyMember* Ally = Party.FindByPredicate([Id](const FRunPartyMember& Other) { return Other.bCreated && Other.CharacterId == Id; });
    return Ally && (!bRequireAlive || Ally->CurrentHP > 0.f) ? Ally->SlotIndex : INDEX_NONE;
}

FGuid RunItemAiRules::ChooseCompanionAlly(const FRunPartyMember& Member, TConstArrayView<FRunPartyMember> Party)
{
    if (!CanAssignAlly(Member)) return {};
    const FRunPartyMember* Best = nullptr;
    for (const FRunPartyMember& Other : Party)
    {
        if (!Other.bCreated
            || Other.CharacterId == Member.CharacterId
            || !Other.CharacterId.IsValid()
            || !(Other.CurrentHP > 0.f)) continue;
        if (!Best
            || Other.CurrentHP < Best->CurrentHP
            || (Other.CurrentHP == Best->CurrentHP && Other.SlotIndex < Best->SlotIndex)) Best = &Other;
    }
    return Best ? Best->CharacterId : FGuid();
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
        const FAiRule* Known = FindAiRule(Name);
        if (!Known)
        {
            OutError = FString::Printf(TEXT("알 수 없는 AI 줄입니다: %s"), *Name.ToString());
            return false;
        }
        const FGameplayTag Rule = Known->Tag->GetTag();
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

FText RunItemAiRules::Description(const TArray<FGameplayTag>& Rules)
{
    if (Rules.IsEmpty()) return FText::GetEmpty();
    FString Result;
    for (const FGameplayTag& Tag : Rules)
    {
        const FAiRule* Rule = FindAiRule(Tag.GetTagName());
        if (!Rule) continue;
        if (!Result.IsEmpty()) Result += TEXT(" · ");
        Result += Rule->Description;
    }
    return FText::FromString(MoveTemp(Result));
}
