#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunGoldRewardTypes.h"
#include "Game/Run/RunLevelDesignTypes.h"

struct FPartySnapshot;
struct FRunPveDifficultyOffer;
struct FRunTargetState;
struct FRunWeaponSkillRulesState;

namespace RunCombatRewards
{
    // Generation, preview and validation share the authoritative starting roster, so summons and revivals never add drops.
    // 생성·미리보기·검증이 서버가 확정한 최초 편성을 함께 쓰므로 소환·부활은 전리품을 늘리지 않습니다.
    struct FLootEncounter
    {
        TConstArrayView<FRunMonsterDefinition> Roster;
        FGameplayTag DifficultyTag;
    };

    PROJECTA_API bool LoadDropRules(FRunItemShopState& Shop, FText& OutError);
    PROJECTA_API bool LoadDropRulesFromString(FString DropCsv, FString RateCsv, FRunItemShopState& Shop, FText& OutError);
    PROJECTA_API bool ValidateDropRules(const FRunItemShopState& Shop, FText& OutError);
    PROJECTA_API int32 GetUniqueBasisPoints(const FRunItemShopState& Shop, FGameplayTag DifficultyTag);
    // Catalog indices of one species' drops that can still be drawn and equipped.
    // 한 종의 드롭 중 지금 추첨하고 장착할 수 있는 카탈로그 인덱스입니다.
    PROJECTA_API TArray<int32> FindMonsterDrops(const FRunItemShopState& Shop, FName MonsterId, bool bUnique);

    // Gold of one character that takes no equipment, drawn from the same range as the spoils.
    // 장비를 받지 않는 캐릭터의 골드이며 전리품과 같은 범위에서 뽑습니다.
    PROJECTA_API bool RollGold(const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices, FRandomStream& Random, int32& OutGold, FText& OutError);

    PROJECTA_API void BuildPreviews(const FRunItemShopState& Shop, TArrayView<FRunPveDifficultyOffer> Offers);

    // One guaranteed common and at most one extra unique, all granted together with the gold.
    // 일반 장비 하나를 보장하고 고유 장비를 최대 하나 더하며 골드와 함께 모두 지급합니다.
    PROJECTA_API bool BuildLoot(FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
        const FLootEncounter& Encounter, FRandomStream& Random, FRunGoldRewardState& OutState, FText& OutError);
    PROJECTA_API bool ValidateLoot(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
        const FLootEncounter& Encounter, FText& OutError);

    // Leaves an empty state when the opponent mirrors the party or wears nothing that can be drawn.
    // 상대가 자기 파티의 복제이거나 추첨할 착용 장비가 없으면 빈 보상을 남깁니다.
    PROJECTA_API bool BuildPlunder(FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const FPartySnapshot& Opponent,
        FRandomStream& Random, FRunGoldRewardState& OutState, FText& OutError);
    PROJECTA_API bool ValidatePlunder(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const FPartySnapshot& Opponent, FText& OutError);
    // The battle whose victory reaches the PvP win goal ends the Run, so it leaves nothing to take.
    // 목표 승수에 도달한 PvP는 Run을 끝내므로 약탈할 것이 없습니다.
    PROJECTA_API bool AllowsPlunder(const FRunTargetState& State, int32 CombatIndex);

    PROJECTA_API bool Build(FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
        FRandomStream& Random, FRunGoldRewardState& OutState, FText& OutError);
    PROJECTA_API bool Validate(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
        FText& OutError);
}
