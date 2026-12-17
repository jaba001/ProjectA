#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunGoldRewardTypes.h"
#include "Game/Run/RunLevelDesignTypes.h"

struct FRunWeaponSkillRulesState;

namespace RunCombatRewards
{
    // Both generation and validation resolve the authoritative roster for this PvE encounter.
    // PvE 보상 생성 시와 저장 검증 시 같은 서버 편성을 확인합니다.
    struct FHuntEncounter
    {
        TConstArrayView<FRunMonsterDefinition> Roster;
        int32 PveNumber = 0;
    };

    PROJECTA_API bool LoadHuntRules(FRunItemShopState& Shop, FText& OutError);
    PROJECTA_API bool LoadHuntRulesFromString(FString Csv, FRunItemShopState& Shop, FText& OutError);
    PROJECTA_API bool ValidateHuntRules(const FRunItemShopState& Shop, FText& OutError);
    PROJECTA_API TArray<int32> FindMonsterDrops(const FRunItemShopState& Shop, TConstArrayView<FRunMonsterDefinition> Roster, FName MonsterId);
    PROJECTA_API bool Build(FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
        FRandomStream& Random, FRunGoldRewardState& OutState, FText& OutError, const FHuntEncounter* Hunt = nullptr);
    PROJECTA_API bool Validate(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
        FText& OutError, const FHuntEncounter* Hunt = nullptr);
}
