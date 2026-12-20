#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"
#include "Types/GameplayTagCandidateSelection.h"

struct FRunWeaponSkillRulesState;

namespace RunItemShopCatalog
{
    class FCatalogIndex;
}

namespace RunItemRarityProbabilities
{
    // Filter once to determine capacity and draw from the same ordered candidates.
    // 진열 수량 판정과 실제 추첨에 같은 순서의 후보를 쓰도록 한 번만 선별합니다.
    class FSelectionPool
    {
    public:
        bool Prepare(const TArray<FRunItemDefinition>& Catalog, const FRunItemRarityProbabilityState& State, const FGameplayTagQuery& Query,
            FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules, bool bRequireEquipment);
        int32 Num() const { return EligibleCount; }
        bool Draw(int32 Count, bool bAllowDuplicates, FRandomStream& Random, TArray<int32>& OutIndices, FText& OutError) &&;

    private:
        struct FGroup
        {
            TArray<int32> CatalogIndices;
            TArray<FGameplayTagWeightedCandidate> Items;
        };

        int32 EligibleCount = 0;
        TArray<FGroup> Groups;
        TArray<FGameplayTagWeightedCandidate> Rarities;
    };

    PROJECTA_API bool Load(FRunItemRarityProbabilityState& OutState, FText& OutError);
    PROJECTA_API bool LoadFromString(FString CsvText, FRunItemRarityProbabilityState& OutState, FText& OutError);
    PROJECTA_API bool Validate(const FRunItemRarityProbabilityState& State, FText& OutError);
    PROJECTA_API bool GetEligibleShopTags(const FRunItemShopState& Shop, TArray<FGameplayTagContainer>& OutTags, FText& OutError,
        const FRunWeaponSkillRulesState* WeaponSkillRules, TArray<int32>* OutActiveIndices = nullptr, RunItemShopCatalog::FCatalogIndex* OutIndex = nullptr);
    PROJECTA_API bool GetEligibleIndices(const TArray<FRunItemDefinition>& Catalog, const FRunItemRarityProbabilityState& State, const FGameplayTagQuery& Query,
        TArray<int32>& OutIndices, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr, bool bRequireEquipment = false,
        RunItemShopCatalog::FCatalogIndex* OutIndex = nullptr, TConstArrayView<FRunItemShopOffer> SavedOffers = {});
    PROJECTA_API bool Select(const TArray<FRunItemDefinition>& Catalog, const FRunItemRarityProbabilityState& State, const FGameplayTagQuery& Query, int32 Count, bool bAllowDuplicates, FRandomStream& Random, TArray<int32>& OutIndices, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr, bool bRequireEquipment = false);
}
