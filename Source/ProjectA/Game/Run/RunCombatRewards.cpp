#include "Game/Run/RunCombatRewards.h"

#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Types/ProjectACsv.h"

namespace
{
    constexpr int32 ItemChoiceCount = 3;

    constexpr int32 BasisPoints = 10000;
    constexpr int32 PveCount = 10;

    bool ValidHuntRows(const TArray<FRunMonsterHuntRule>& Rows, const TArray<FRunItemDefinition>& Catalog)
    {
        TMap<int32, FName> Monsters;
        TMap<int32, int32> Totals;
        TSet<TPair<int32, FName>> Unique;
        for (const FRunMonsterHuntRule& Rule : Rows)
        {
            if (Rule.PveNumber < 1 || Rule.PveNumber > PveCount
                || Rule.MonsterId.IsNone()
                || Rule.ItemId.IsNone()
                || Rule.ProbabilityBasisPoints < 0
                || Rule.ProbabilityBasisPoints > BasisPoints) return false;
            FName& Target = Monsters.FindOrAdd(Rule.PveNumber);
            if (!Target.IsNone() && Target != Rule.MonsterId) return false;
            Target = Rule.MonsterId;
            const TPair<int32, FName> Key(Rule.PveNumber, Rule.ItemId);
            if (Unique.Contains(Key)) return false;
            Unique.Add(Key);
            int32& Total = Totals.FindOrAdd(Rule.PveNumber);
            Total += Rule.ProbabilityBasisPoints;
            if (Total > BasisPoints) return false;
            if (!Catalog.ContainsByPredicate([&Rule](const FRunItemDefinition& Item)
            {
                return Item.ItemId == Rule.ItemId
                    && Item.DropMonsterId == Rule.MonsterId
                    && Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag());
            })) return false;
        }
        return true;
    }

    // Draw once on victory. Restore the identical interval from the saved roll without advancing an RNG.
    // 승리 시 한 번만 추첨하고 복귀할 때는 난수를 다시 뽑지 않고 저장된 구간을 확인합니다.
    bool ResolveDrop(const FRunItemShopState& Shop, const RunCombatRewards::FHuntEncounter* Hunt, FRandomStream* Random, int32& Roll, int32& OutIndex)
    {
        OutIndex = INDEX_NONE;
        if (Shop.HuntRules.IsEmpty()) return Roll == INDEX_NONE;
        if (!Hunt || !ValidHuntRows(Shop.HuntRules, Shop.Catalog)) return false;
        const FRunMonsterHuntRule* First = Shop.HuntRules.FindByPredicate([Hunt](const FRunMonsterHuntRule& Rule)
        {
            return Rule.PveNumber == Hunt->PveNumber && Rule.ProbabilityBasisPoints > 0;
        });
        if (!First || !Hunt->Roster.ContainsByPredicate([First](const FRunMonsterDefinition& Monster) { return Monster.MonsterId == First->MonsterId; })) return Roll == INDEX_NONE;
        const TArray<int32> Candidates = RunCombatRewards::FindMonsterDrops(Shop, Hunt->Roster, First->MonsterId);
        if (Random) Roll = Random->RandRange(0, BasisPoints - 1);
        if (Roll < 0 || Roll >= BasisPoints) return false;
        int32 Threshold = 0;
        for (const FRunMonsterHuntRule& Rule : Shop.HuntRules)
        {
            if (Rule.PveNumber != Hunt->PveNumber) continue;
            const int32* Index = Candidates.FindByPredicate([&Shop, &Rule](int32 Candidate) { return Shop.Catalog[Candidate].ItemId == Rule.ItemId; });
            if (!Index) return false;
            Threshold += Rule.ProbabilityBasisPoints;
            if (Roll < Threshold)
            {
                OutIndex = *Index;
                break;
            }
        }
        return true;
    }

    bool ResolveGoldRange(const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices, int32& OutMinimum, int32& OutMaximum, FText& OutError)
    {
        OutError = NSLOCTEXT("RunCombatRewards", "InvalidSource", "전투 보상의 저장된 아이템·스킬 규칙 또는 골드 범위가 올바르지 않습니다.");
        if (Shop.SchemaVersion != 1 || Rules.SchemaVersion != 1 || GoldChoices.Num() != ItemChoiceCount) return false;
        int32 Minimum = MAX_int32;
        int32 Maximum = 0;
        for (const int32 Amount : GoldChoices)
        {
            if (Amount <= 0 || Amount > 1000) return false;
            Minimum = FMath::Min(Minimum, Amount);
            Maximum = FMath::Max(Maximum, Amount);
        }
        OutMinimum = Minimum;
        OutMaximum = Maximum;
        return true;
    }
}

bool RunCombatRewards::LoadHuntRules(FRunItemShopState& Shop, FText& OutError)
{
    FString Csv;
    if (!ProjectACsv::LoadDataCatalog(TEXT("MONSTER_DROPS.csv"), Csv))
    {
        OutError = FText::FromString(TEXT("몬스터 전리품 CSV를 읽을 수 없습니다."));
        return false;
    }
    return LoadHuntRulesFromString(MoveTemp(Csv), Shop, OutError);
}

bool RunCombatRewards::LoadHuntRulesFromString(FString Csv, FRunItemShopState& Shop, FText& OutError)
{
    OutError = FText::FromString(TEXT("몬스터 전리품의 PvE 번호·사냥 목표·전리품 ID 또는 만분율을 확인하세요."));
    const FCsvParser Parser(MoveTemp(Csv));
    const auto& Rows = Parser.GetRows();
    const TCHAR* Headers[] = {TEXT("PvE 번호"), TEXT("사냥 목표 몬스터 ID"), TEXT("전리품 ID"), TEXT("드롭 확률(만분율)")};
    if (!ProjectACsv::HasExactHeader(Rows, Headers)) return false;
    TArray<FRunMonsterHuntRule> Pending;
    for (int32 Index = 1; Index < Rows.Num(); ++Index)
    {
        const auto& Row = Rows[Index];
        if (Row.Num() != UE_ARRAY_COUNT(Headers)) return false;
        FRunMonsterHuntRule& Rule = Pending.AddDefaulted_GetRef();
        if (!RunItemShopCatalog::ParsePrice(Row[0], Rule.PveNumber)) return false;
        Rule.MonsterId = FName(Row[1]);
        Rule.ItemId = FName(Row[2]);
        if (FCString::Strcmp(Row[3], TEXT("0")) != 0 && !RunItemShopCatalog::ParsePrice(Row[3], Rule.ProbabilityBasisPoints)) return false;
    }
    if (!ValidHuntRows(Pending, Shop.Catalog)) return false;
    Shop.HuntRules = MoveTemp(Pending);
    OutError = FText::GetEmpty();
    return true;
}

bool RunCombatRewards::ValidateHuntRules(const FRunItemShopState& Shop, FText& OutError)
{
    if (ValidHuntRows(Shop.HuntRules, Shop.Catalog)) return true;
    OutError = FText::FromString(TEXT("저장된 몬스터 전리품 규칙이 장비 카탈로그와 일치하지 않습니다."));
    return false;
}

TArray<int32> RunCombatRewards::FindMonsterDrops(const FRunItemShopState& Shop, TConstArrayView<FRunMonsterDefinition> Roster, FName MonsterId)
{
    TArray<int32> Candidates;
    if (MonsterId.IsNone() || !Roster.ContainsByPredicate([MonsterId](const FRunMonsterDefinition& Monster) { return Monster.MonsterId == MonsterId; })) return Candidates;
    const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchTag(RunItemCatalog::GetMonsterUniqueTag());
    for (int32 Index = 0; Index < Shop.Catalog.Num(); ++Index)
    {
        const FRunItemDefinition& Item = Shop.Catalog[Index];
        if (Item.DropMonsterId == MonsterId
            && Query.Matches(Item.Tags)
            && RunItemShopCatalog::IsUngeneratedBase(Item)
            && RunItemShopCatalog::ValidateItem(Item)
            && URunEquipmentCatalog::Get().ResolveProfile(Item)) Candidates.Add(Index);
    }
    return Candidates;
}

bool RunCombatRewards::Build(FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
    FRandomStream& Random, FRunGoldRewardState& OutState, FText& OutError, const FHuntEncounter* Hunt)
{
    int32 Minimum = 0;
    int32 Maximum = 0;
    if (!ResolveGoldRange(Shop, Rules, GoldChoices, Minimum, Maximum, OutError)) return false;
    OutError = NSLOCTEXT("RunCombatRewards", "MissingNode", "전투 보상을 생성할 노드가 유효하지 않습니다.");
    if (NodeId.IsNone()) return false;
    // Use equippable items from the frozen pool independently of the last visited shop's profile.
    // 마지막 방문 상점 조건과 무관하게 저장된 풀의 장착 가능한 아이템으로 전투 보상을 생성합니다.
    FRandomStream RewardRandom = Random;
    const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag());
    TArray<int32> Indices;
    int32 DropIndex = INDEX_NONE;
    int32 HuntRoll = INDEX_NONE;
    if (!ResolveDrop(Shop, Hunt, &RewardRandom, HuntRoll, DropIndex))
    {
        OutError = NSLOCTEXT("RunCombatRewards", "InvalidDrop", "사냥 목표가 실제 전투 편성에 없거나 목표의 전리품이 아닙니다.");
        return false;
    }
    const int32 WeaponCount = DropIndex != INDEX_NONE ? ItemChoiceCount - 1 : ItemChoiceCount;
    if (!RunItemRarityProbabilities::Select(Shop.Catalog, Shop.RarityProbabilities, Query, WeaponCount, false, RewardRandom, Indices, OutError, &Rules, true)) return false;
    if (DropIndex != INDEX_NONE) Indices.Add(DropIndex);
    FRunGoldRewardState State;
    State.HuntRoll = HuntRoll;
    State.SchemaVersion = 2;
    State.NodeId = NodeId;
    for (const int32 Index : Indices)
    {
        FRunItemDefinition Item;
        if (!RunWeaponSkillRules::Generate(Shop.Catalog[Index], Rules, RewardRandom, Item, OutError)) return false;
        State.ItemChoices.Add(MoveTemp(Item));
    }
    State.BonusGold = RewardRandom.RandRange(Minimum, Maximum);
    if (!Validate(State, Shop, Rules, GoldChoices, OutError, Hunt)) return false;
    OutState = MoveTemp(State);
    Random = RewardRandom;
    return true;
}

bool RunCombatRewards::Validate(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
    FText& OutError, const FHuntEncounter* Hunt)
{
    int32 Minimum = 0;
    int32 Maximum = 0;
    if (!ResolveGoldRange(Shop, Rules, GoldChoices, Minimum, Maximum, OutError)) return false;
    const auto Fail = [&OutError]()
    {
        OutError = NSLOCTEXT("RunCombatRewards", "InvalidReward", "저장된 전투 보상의 아이템·등급·스킬 또는 골드가 고정된 규칙과 일치하지 않습니다.");
        return false;
    };
    if (State.SchemaVersion != 2 || State.NodeId.IsNone()
        || !State.GoldChoices.IsEmpty()
        || State.ItemChoices.Num() != ItemChoiceCount
        || State.BonusGold < Minimum
        || State.BonusGold > Maximum) return Fail();
    const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag());
    TArray<int32> EligibleIndices;
    if (!RunItemRarityProbabilities::GetEligibleIndices(Shop.Catalog, Shop.RarityProbabilities, Query, EligibleIndices, OutError, &Rules)) return false;
    TSet<RunItemShopCatalog::FCatalogItemKey> Keys;
    TSet<FGuid> ItemIds;
    int32 DropIndex = INDEX_NONE;
    int32 HuntRoll = State.HuntRoll;
    if (!ResolveDrop(Shop, Hunt, nullptr, HuntRoll, DropIndex)) return Fail();
    for (int32 Index = 0; Index < State.ItemChoices.Num(); ++Index)
    {
        const FRunItemDefinition& Item = State.ItemChoices[Index];
        const int32 CatalogIndex = Shop.Catalog.IndexOfByPredicate([&Item](const FRunItemDefinition& Base) { return RunItemShopCatalog::IsSameCatalogItem(Base, Item); });
        const bool bDropSlot = DropIndex != INDEX_NONE && Index == ItemChoiceCount - 1;
        if (CatalogIndex == INDEX_NONE
            || (bDropSlot ? CatalogIndex != DropIndex : !EligibleIndices.Contains(CatalogIndex))
            || !RunItemShopCatalog::IsSameBaseDefinition(Shop.Catalog[CatalogIndex], Item)
            || !RunItemShopCatalog::ValidateItem(Item)
            || Item.GenerationVersion != 1
            || Keys.Contains(RunItemShopCatalog::GetCatalogItemKey(Item))
            || ItemIds.Contains(Item.ItemInstanceId)) return Fail();
        if (!RunWeaponSkillRules::ValidateGeneratedCopy(Item, Rules, OutError)) return false;
        Keys.Add(RunItemShopCatalog::GetCatalogItemKey(Item));
        ItemIds.Add(Item.ItemInstanceId);
    }
    OutError = FText::GetEmpty();
    return true;
}
