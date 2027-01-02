#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"

struct FRunWeaponSkillRulesState;

namespace RunItemShopCatalog
{
    constexpr int32 OfferCount = 5;
    class FCatalogIndex;

    PROJECTA_API FGameplayTag GetWeaponTag();
    PROJECTA_API FGameplayTag ResolveRarityTag(const FString& Name);
    PROJECTA_API bool IsSupportedRarityTag(FGameplayTag Tag);
    // Parse a whole positive int32 price, rejecting separators, decimals, suffixes and overflow.
    // 구분자·소수점·접미사·정수 범위 초과를 거절하고 양의 정수 가격만 해석합니다.
    PROJECTA_API bool ParsePrice(const TCHAR* Text, int32& OutPrice);
    PROJECTA_API bool Load(TArray<FRunItemDefinition>& OutCatalog, FText& OutError);
    PROJECTA_API bool LoadFromString(FString CsvText, TArray<FRunItemDefinition>& OutCatalog, FText& OutError);
    PROJECTA_API bool Roll(FRunItemShopState& State, bool bAllowDuplicates, const FGameplayTagQuery& Query, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr);
    // Replaying a shop comparison supplies the seed stream. Ordinary visits draw a fresh seed per display.
    // 상점 비교를 재현할 때는 시드 스트림을 전달하며 일반 방문은 진열마다 새 시드를 뽑습니다.
    PROJECTA_API bool BeginVisit(FRunItemShopState& State, FName EncounterId, const FGameplayTagQuery& Query, int32 StockPolicyVersion, FText& OutError,
        const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr, FGameplayTag TownTag = FGameplayTag(), FGameplayTag VisitTag = FGameplayTag(), FRandomStream* Seeds = nullptr);
    PROJECTA_API bool Reroll(FRunItemShopState& State, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr, FRandomStream* Seeds = nullptr);
    PROJECTA_API bool CanReroll(const FRunItemShopState& State, const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr);
    PROJECTA_API bool Validate(const FRunItemShopState& State, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr,
        TArray<FGameplayTagContainer>* OutEligibleTags = nullptr, FCatalogIndex* OutIndex = nullptr);
    PROJECTA_API bool ValidateItem(const FRunItemDefinition& Item);
    PROJECTA_API bool MatchesStockSource(const FRunItemDefinition& Item, FGameplayTag TownTag = FGameplayTag());
    // True when the item is a catalog base definition without any per-copy generation result.
    // 아이템이 복사본 생성 결과가 전혀 없는 카탈로그 기본 정의인지 확인합니다.
    PROJECTA_API bool IsUngeneratedBase(const FRunItemDefinition& Item);
    // True for a valid top-level object path under /Game/ without a sub-object path.
    // 하위 객체 경로가 없는 유효한 /Game/ 최상위 객체 경로인지 확인합니다.
    PROJECTA_API bool IsTopLevelGameObjectPath(const FSoftObjectPath& Path);
    PROJECTA_API bool IsSameDefinition(const FRunItemDefinition& Left, const FRunItemDefinition& Right);
    PROJECTA_API bool IsSameBaseDefinition(const FRunItemDefinition& Left, const FRunItemDefinition& Right);
    // Catalog items are identified by design ID plus representative asset, so designed items may share one mesh while ID-less items keep asset identity.
    // 카탈로그 아이템은 기획 ID와 대표 에셋 쌍으로 구분하므로 기획 아이템은 메시를 공유할 수 있고 ID 없는 아이템은 에셋으로 구분됩니다.
    using FCatalogItemKey = TPair<FName, FSoftObjectPath>;
    inline FCatalogItemKey GetCatalogItemKey(const FRunItemDefinition& Item) { return FCatalogItemKey(Item.ItemId, Item.Asset); }
    inline bool IsSameCatalogItem(const FRunItemDefinition& Left, const FRunItemDefinition& Right) { return Left.ItemId == Right.ItemId && Left.Asset == Right.Asset; }

    // Built in catalog order before filtering, including drops, specialties and unavailable grades.
    // 추첨 조건을 적용하기 전에 드롭·특산품·미판매 등급까지 카탈로그 순서로 등록합니다.
    class FCatalogIndex
    {
    public:
        explicit FCatalogIndex(int32 Capacity = 0)
        {
            if (Capacity > 0) Indices.Reserve(Capacity);
        }

        bool Add(const FRunItemDefinition& Item, int32 Index)
        {
            const int32 PreviousCount = Indices.Num();
            Indices.Add(GetCatalogItemKey(Item), Index);
            return Indices.Num() > PreviousCount;
        }

        int32 Find(const FRunItemDefinition& Item) const
        {
            const int32* Index = Indices.Find(GetCatalogItemKey(Item));
            return Index ? *Index : INDEX_NONE;
        }

    private:
        TMap<FCatalogItemKey, int32> Indices;
    };
}
