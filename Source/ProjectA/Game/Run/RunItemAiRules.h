#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"

struct FRunPartyMember;

// Fixed helmet AI lines: target filters narrow candidates, one sort picks among them, and skill, move and party lines adjust behavior.
// 고정 투구 AI 줄: 대상 조건이 후보를 거르고 정렬 하나가 그중에서 고르며, 스킬·이동·파티 줄이 행동을 조정합니다.
namespace RunItemAiRules
{
    // A helmet carries at most this many AI lines.
    // 투구 하나에 붙는 AI 줄의 최대 개수입니다.
    constexpr int32 MaximumLines = 2;

    // Parses ';'-separated AI line tags in authored order, rejecting unknown tags, duplicates and lines that exceed their group limit.
    // ';'로 구분한 AI 줄 태그를 작성 순서대로 읽으며, 알 수 없는 태그·중복·그룹 한도를 넘는 줄을 거절합니다.
    PROJECTA_API bool Parse(const FString& Text, TArray<FGameplayTag>& OutRules, FString& OutError);

    // Describe the equipped tactics in their authored order without a heading.
    // 장비의 전술을 작성 순서대로 제목 없이 설명합니다.
    PROJECTA_API FText Description(const TArray<FGameplayTag>& Rules);

    PROJECTA_API bool CanAssignAlly(const FRunPartyMember& Member);
    PROJECTA_API int32 ResolveAllySlot(const FRunPartyMember& Member, TConstArrayView<FRunPartyMember> Party, bool bRequireAlive = true);
    PROJECTA_API FGuid ChooseCompanionAlly(const FRunPartyMember& Member, TConstArrayView<FRunPartyMember> Party);
}

// Helmet AI line tags read by the auto battle AI.
// 자동 전투 AI가 읽는 투구 AI 줄 태그입니다.
namespace RunItemAiTags
{
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterRangedWeapon);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterHealer);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterLastAttacker);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterNoStatus);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterDisabled);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterAllyAttacker);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterGuardedAllyAttacker);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SortLowestHealth);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SortHighestHealth);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SortFarthest);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SortHighestIntelligence);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SortHighestPower);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SortMostCrowded);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillHighestDamage);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillDefensive);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillProtectAlly);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(MoveKite);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(MoveStayNearAlly);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(MoveBackline);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PartyShareTarget);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterPoisoned);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterShocked);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillAreaThree);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(MoveRetreat);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterCasting);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterPursue);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(MoveClearLine);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillSaveAmmo);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterChilled);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterShielded);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterBleeding);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterBurning);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterNearby);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterUnburned);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterUnpoisoned);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterApproaching);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterOpenShot);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SortHighestStrength);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SortNearest);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillInterrupt);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterIsolated);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterEvadedCaster);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillQuickResponse);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterUnengaged);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterRevenge);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillRevenge);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(MoveRegroup);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillSpreadShield);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillProjectile);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(MoveCounterRange);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(MoveHoldPosition);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterEvadedShooter);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillMultiHit);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillMelee);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillReaction);
    PROJECTA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FilterTwinAim);
}
