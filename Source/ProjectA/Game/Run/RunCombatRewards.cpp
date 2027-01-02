#include "Game/Run/RunCombatRewards.h"

#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPveDifficultyTypes.h"
#include "Game/Run/TargetRunTypes.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Types/ProjectACsv.h"

namespace
{
    constexpr int32 ItemChoiceCount = 3;

    constexpr int32 BasisPoints = 10000;

    // A catalog may list an item ID again; the first entry is the one every lookup here uses.
    // 카탈로그에 같은 아이템 ID가 또 있을 수 있으며, 여기서는 모두 첫 항목을 사용합니다.
    TMap<FName, int32> IndexById(const TArray<FRunItemDefinition>& Catalog)
    {
        TMap<FName, int32> Indices;
        Indices.Reserve(Catalog.Num());
        for (int32 Index = 0; Index < Catalog.Num(); ++Index) if (!Catalog[Index].ItemId.IsNone() && !Indices.Contains(Catalog[Index].ItemId)) Indices.Add(Catalog[Index].ItemId, Index);
        return Indices;
    }

    // Tags decide whether an item may drop; the table only names the candidates of a species.
    // 드롭 자격은 태그로 판정하고 표는 종별 후보만 지정합니다.
    bool IsDropSource(const FRunItemDefinition& Item, FName MonsterId, bool bUnique)
    {
        if (!bUnique) return Item.Tags.HasTag(RunItemCatalog::GetCommonTag());
        return Item.DropMonsterId == MonsterId && Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag());
    }

    bool CanDraw(const FRunItemDefinition& Item)
    {
        return !Item.Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag())
            && RunItemShopCatalog::IsUngeneratedBase(Item)
            && RunItemShopCatalog::ValidateItem(Item)
            && URunEquipmentCatalog::Get().ResolveProfile(Item);
    }

    TArray<FName> GetSpecies(TConstArrayView<FRunMonsterDefinition> Roster)
    {
        TArray<FName> Species;
        for (const FRunMonsterDefinition& Monster : Roster) if (!Monster.MonsterId.IsNone()) Species.AddUnique(Monster.MonsterId);
        return Species;
    }

    // Draw a species first and then one of its items, so a species with more candidates is not favoured.
    // 종을 먼저 뽑고 그 종의 장비를 뽑으므로 후보가 많은 종이 유리해지지 않습니다.
    int32 DrawDrop(const FRunItemShopState& Shop, TConstArrayView<FName> Species, bool bUnique, FRandomStream& Random)
    {
        TArray<TArray<int32>> Pools;
        for (const FName MonsterId : Species)
        {
            TArray<int32> Pool = RunCombatRewards::FindMonsterDrops(Shop, MonsterId, bUnique);
            if (!Pool.IsEmpty()) Pools.Add(MoveTemp(Pool));
        }
        if (Pools.IsEmpty()) return INDEX_NONE;
        const TArray<int32>& Pool = Pools[Random.RandRange(0, Pools.Num() - 1)];
        return Pool[Random.RandRange(0, Pool.Num() - 1)];
    }

    bool SplitIds(const FString& Text, TArray<FName>& OutIds)
    {
        // An empty cell means no candidates, but the engine would split it into one empty name.
        // 빈 칸은 후보 없음이지만 엔진은 빈 이름 하나로 나누므로 먼저 처리합니다.
        if (Text.TrimStartAndEnd().IsEmpty()) return true;
        TArray<FString> Parts;
        Text.ParseIntoArray(Parts, TEXT(";"), false);
        for (const FString& Part : Parts)
        {
            const FName Id(*Part.TrimStartAndEnd());
            if (Id.IsNone() || OutIds.Contains(Id)) return false;
            OutIds.Add(Id);
        }
        return true;
    }

    // Common checks of saved copies: each one still matches its frozen base and has its own identity.
    // 저장된 사본의 공통 검사이며, 사본마다 고정된 원본과 일치하고 고유 식별자를 가져야 합니다.
    bool ValidateCopies(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, FText& OutError)
    {
        TSet<FName> ItemIds;
        TSet<FGuid> InstanceIds;
        for (const FRunItemDefinition& Item : State.ItemChoices)
        {
            const FRunItemDefinition* Base = Shop.Catalog.FindByPredicate([&Item](const FRunItemDefinition& Entry) { return RunItemShopCatalog::IsSameCatalogItem(Entry, Item); });
            if (!Base
                || !RunItemShopCatalog::IsSameBaseDefinition(*Base, Item)
                || !RunItemShopCatalog::ValidateItem(Item)
                || Item.GenerationVersion != 1
                || ItemIds.Contains(Item.ItemId)
                || InstanceIds.Contains(Item.ItemInstanceId)) return false;
            if (!RunWeaponSkillRules::ValidateGeneratedCopy(Item, Rules, OutError)) return false;
            ItemIds.Add(Item.ItemId);
            InstanceIds.Add(Item.ItemInstanceId);
        }
        return true;
    }

    // Equipment the opponent actually wears, read from the frozen catalog and listed once per item.
    // 상대가 실제로 착용한 장비를 고정된 카탈로그에서 찾아 아이템마다 한 번만 모읍니다.
    TArray<int32> FindWornItems(const FRunItemShopState& Shop, const FPartySnapshot& Opponent)
    {
        TArray<int32> Worn;
        const TMap<FName, int32> Indices = IndexById(Shop.Catalog);
        for (const FPartySnapshotMember& Member : Opponent.Members)
        {
            FRunPartyMember Wearer;
            SnapshotLoadout::BuildMember(Member, {}, Shop.Catalog, Wearer);
            for (const FRunEquipmentSlot& Slot : Wearer.Equipment.Slots)
            {
                if (!Wearer.Items.IsValidIndex(Slot.ItemIndex)) continue;
                const int32* Index = Indices.Find(Wearer.Items[Slot.ItemIndex].ItemId);
                if (Index && CanDraw(Shop.Catalog[*Index])) Worn.AddUnique(*Index);
            }
        }
        return Worn;
    }

    bool IsMirror(const FPartySnapshot& Opponent)
    {
        return Opponent.Members.ContainsByPredicate([](const FPartySnapshotMember& Member) { return Member.bPartyMirror; });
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

bool RunCombatRewards::LoadDropRules(FRunItemShopState& Shop, FText& OutError)
{
    FString DropCsv;
    FString RateCsv;
    if (!ProjectACsv::LoadDataCatalog(TEXT("MONSTER_DROPS.csv"), DropCsv) || !ProjectACsv::LoadDataCatalog(TEXT("MONSTER_DROP_RATES.csv"), RateCsv))
    {
        OutError = FText::FromString(TEXT("몬스터 전리품 CSV를 읽을 수 없습니다."));
        return false;
    }
    return LoadDropRulesFromString(MoveTemp(DropCsv), MoveTemp(RateCsv), Shop, OutError);
}

bool RunCombatRewards::LoadDropRulesFromString(FString DropCsv, FString RateCsv, FRunItemShopState& Shop, FText& OutError)
{
    const FCsvParser DropParser(MoveTemp(DropCsv));
    const FCsvParser RateParser(MoveTemp(RateCsv));
    const auto& DropRows = DropParser.GetRows();
    const auto& RateRows = RateParser.GetRows();
    const TCHAR* DropHeaders[] = {TEXT("몬스터 ID"), TEXT("일반 장비 ID"), TEXT("고유 장비 ID")};
    const TCHAR* RateHeaders[] = {TEXT("난이도 태그"), TEXT("고유 확률(만분율)")};
    OutError = FText::FromString(TEXT("몬스터 전리품 CSV의 열 구성이 올바르지 않습니다."));
    if (!ProjectACsv::HasExactHeader(DropRows, DropHeaders) || !ProjectACsv::HasExactHeader(RateRows, RateHeaders)) return false;
    FRunItemShopState Pending;
    Pending.Catalog = Shop.Catalog;
    for (int32 Index = 1; Index < DropRows.Num(); ++Index)
    {
        const auto& Row = DropRows[Index];
        OutError = FText::Format(FText::FromString(TEXT("몬스터 전리품 CSV {0}행의 몬스터 ID 또는 장비 ID를 확인하세요.")), FText::AsNumber(Index + 1));
        if (Row.Num() != UE_ARRAY_COUNT(DropHeaders)) return false;
        FRunMonsterDropRule& Rule = Pending.DropRules.AddDefaulted_GetRef();
        Rule.MonsterId = FName(Row[0]);
        if (!SplitIds(Row[1], Rule.CommonItemIds) || !SplitIds(Row[2], Rule.UniqueItemIds)) return false;
    }
    for (int32 Index = 1; Index < RateRows.Num(); ++Index)
    {
        const auto& Row = RateRows[Index];
        OutError = FText::Format(FText::FromString(TEXT("몬스터 전리품 확률 CSV {0}행의 난이도 태그 또는 만분율을 확인하세요.")), FText::AsNumber(Index + 1));
        if (Row.Num() != UE_ARRAY_COUNT(RateHeaders)) return false;
        FRunMonsterDropRate& Rate = Pending.DropRates.AddDefaulted_GetRef();
        Rate.DifficultyTag = FGameplayTag::RequestGameplayTag(FName(Row[0]), false);
        if (!ProjectACsv::ParseUnsignedInt(Row[1], Rate.UniqueBasisPoints)) return false;
    }
    if (!ValidateDropRules(Pending, OutError)) return false;
    Shop.DropRules = MoveTemp(Pending.DropRules);
    Shop.DropRates = MoveTemp(Pending.DropRates);
    OutError = FText::GetEmpty();
    return true;
}

bool RunCombatRewards::ValidateDropRules(const FRunItemShopState& Shop, FText& OutError)
{
    if (Shop.DropRules.IsEmpty() && Shop.DropRates.IsEmpty()) return true;
    const TMap<FName, int32> Indices = IndexById(Shop.Catalog);
    TSet<FName> Monsters;
    for (const FRunMonsterDropRule& Rule : Shop.DropRules)
    {
        OutError = FText::Format(FText::FromString(TEXT("{0}의 전리품 규칙이 장비 카탈로그와 일치하지 않습니다.")), FText::FromName(Rule.MonsterId));
        if (Rule.MonsterId.IsNone() || Monsters.Contains(Rule.MonsterId) || Rule.CommonItemIds.IsEmpty()) return false;
        Monsters.Add(Rule.MonsterId);
        const auto Matches = [&Shop, &Indices, &Rule](const TArray<FName>& Ids, bool bUnique)
        {
            for (const FName Id : Ids)
            {
                const int32* Index = Indices.Find(Id);
                if (!Index || !IsDropSource(Shop.Catalog[*Index], Rule.MonsterId, bUnique)) return false;
            }
            return true;
        };
        if (!Matches(Rule.CommonItemIds, false) || !Matches(Rule.UniqueItemIds, true)) return false;
    }
    OutError = FText::FromString(TEXT("난이도별 고유 전리품 확률이 올바르지 않습니다."));
    FGameplayTagContainer Difficulties;
    for (const FRunMonsterDropRate& Rate : Shop.DropRates)
    {
        if (!Rate.DifficultyTag.IsValid()
            || Difficulties.HasTagExact(Rate.DifficultyTag)
            || Rate.UniqueBasisPoints < 0
            || Rate.UniqueBasisPoints > BasisPoints) return false;
        Difficulties.AddTag(Rate.DifficultyTag);
    }
    OutError = FText::GetEmpty();
    return true;
}

int32 RunCombatRewards::GetUniqueBasisPoints(const FRunItemShopState& Shop, FGameplayTag DifficultyTag)
{
    const FRunMonsterDropRate* Rate = Shop.DropRates.FindByPredicate([DifficultyTag](const FRunMonsterDropRate& Entry) { return Entry.DifficultyTag == DifficultyTag; });
    return Rate ? Rate->UniqueBasisPoints : 0;
}

TArray<int32> RunCombatRewards::FindMonsterDrops(const FRunItemShopState& Shop, FName MonsterId, bool bUnique)
{
    TArray<int32> Candidates;
    const FRunMonsterDropRule* Rule = Shop.DropRules.FindByPredicate([MonsterId](const FRunMonsterDropRule& Entry) { return Entry.MonsterId == MonsterId; });
    if (!Rule) return Candidates;
    for (const FName ItemId : bUnique ? Rule->UniqueItemIds : Rule->CommonItemIds)
    {
        const int32 Index = Shop.Catalog.IndexOfByPredicate([ItemId](const FRunItemDefinition& Item) { return Item.ItemId == ItemId; });
        if (Index != INDEX_NONE && IsDropSource(Shop.Catalog[Index], MonsterId, bUnique) && CanDraw(Shop.Catalog[Index])) Candidates.Add(Index);
    }
    return Candidates;
}

void RunCombatRewards::BuildPreviews(const FRunItemShopState& Shop, TArrayView<FRunPveDifficultyOffer> Offers)
{
    for (FRunPveDifficultyOffer& Offer : Offers)
    {
        Offer.Drops.Reset();
        Offer.UniqueBasisPoints = 0;
        for (const FName MonsterId : GetSpecies(Offer.EnemyRoster))
        {
            FRunPveDropPreview Preview;
            Preview.MonsterId = MonsterId;
            for (const int32 Index : FindMonsterDrops(Shop, MonsterId, false)) Preview.CommonItems.Add(Shop.Catalog[Index].DisplayName);
            for (const int32 Index : FindMonsterDrops(Shop, MonsterId, true)) Preview.UniqueItems.Add(Shop.Catalog[Index].DisplayName);
            if (Preview.CommonItems.IsEmpty()) continue;
            if (!Preview.UniqueItems.IsEmpty()) Offer.UniqueBasisPoints = GetUniqueBasisPoints(Shop, Offer.DifficultyTag);
            Offer.Drops.Add(MoveTemp(Preview));
        }
    }
}

bool RunCombatRewards::BuildLoot(FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
    const FLootEncounter& Encounter, FRandomStream& Random, FRunGoldRewardState& OutState, FText& OutError)
{
    int32 Minimum = 0;
    int32 Maximum = 0;
    if (!ResolveGoldRange(Shop, Rules, GoldChoices, Minimum, Maximum, OutError)) return false;
    OutError = FText::FromString(TEXT("처치한 몬스터에게 지정된 전리품이 없습니다."));
    if (NodeId.IsNone()) return false;
    FRandomStream LootRandom = Random;
    const TArray<FName> Species = GetSpecies(Encounter.Roster);
    TArray<int32> Drops;
    const int32 Common = DrawDrop(Shop, Species, false, LootRandom);
    if (Common == INDEX_NONE) return false;
    Drops.Add(Common);
    if (LootRandom.RandRange(0, BasisPoints - 1) < GetUniqueBasisPoints(Shop, Encounter.DifficultyTag))
    {
        // Species whose uniques are not made yet are left out of the draw.
        // 고유 장비가 아직 없는 종은 추첨에서 빠집니다.
        const int32 Unique = DrawDrop(Shop, Species, true, LootRandom);
        if (Unique != INDEX_NONE) Drops.Add(Unique);
    }
    FRunGoldRewardState State;
    State.SchemaVersion = FRunGoldRewardState::LootVersion;
    State.NodeId = NodeId;
    for (const int32 Index : Drops) if (!RunWeaponSkillRules::Generate(Shop.Catalog[Index], Rules, LootRandom, State.ItemChoices.AddDefaulted_GetRef(), OutError)) return false;
    State.BonusGold = LootRandom.RandRange(Minimum, Maximum);
    if (!ValidateLoot(State, Shop, Rules, GoldChoices, Encounter, OutError)) return false;
    OutState = MoveTemp(State);
    Random = LootRandom;
    return true;
}

bool RunCombatRewards::ValidateLoot(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
    const FLootEncounter& Encounter, FText& OutError)
{
    int32 Minimum = 0;
    int32 Maximum = 0;
    if (!ResolveGoldRange(Shop, Rules, GoldChoices, Minimum, Maximum, OutError)) return false;
    OutError = FText::FromString(TEXT("저장된 전리품이 처치한 몬스터의 드롭 규칙과 일치하지 않습니다."));
    if (!State.IsLoot()
        || State.NodeId.IsNone()
        || !State.GoldChoices.IsEmpty()
        || !State.HasValidChoiceCount()
        || State.BonusGold < Minimum
        || State.BonusGold > Maximum) return false;
    const TArray<FName> Species = GetSpecies(Encounter.Roster);
    for (int32 Index = 0; Index < State.ItemChoices.Num(); ++Index)
    {
        // The first copy is the guaranteed common and the second the extra unique.
        // 첫 사본은 보장된 일반 장비이고 두 번째는 추가 고유 장비입니다.
        const bool bUnique = Index > 0;
        const FRunItemDefinition& Item = State.ItemChoices[Index];
        if (bUnique && GetUniqueBasisPoints(Shop, Encounter.DifficultyTag) <= 0) return false;
        if (!Shop.DropRules.ContainsByPredicate([&Species, &Item, bUnique](const FRunMonsterDropRule& Rule)
        {
            return Species.Contains(Rule.MonsterId)
                && (bUnique ? Rule.UniqueItemIds : Rule.CommonItemIds).Contains(Item.ItemId)
                && IsDropSource(Item, Rule.MonsterId, bUnique);
        })) return false;
    }
    if (!ValidateCopies(State, Shop, Rules, OutError)) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool RunCombatRewards::BuildPlunder(FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const FPartySnapshot& Opponent,
    FRandomStream& Random, FRunGoldRewardState& OutState, FText& OutError)
{
    OutError = FText::FromString(TEXT("약탈 후보를 만들 전투 노드 또는 저장된 장비 규칙이 올바르지 않습니다."));
    if (NodeId.IsNone() || Shop.SchemaVersion != 1 || Rules.SchemaVersion != 1) return false;
    TArray<int32> Pool;
    if (!IsMirror(Opponent)) Pool = FindWornItems(Shop, Opponent);
    FRandomStream PlunderRandom = Random;
    FRunGoldRewardState State;
    if (!Pool.IsEmpty())
    {
        State.SchemaVersion = FRunGoldRewardState::PlunderVersion;
        State.NodeId = NodeId;
        for (int32 Count = FMath::Min(ItemChoiceCount, Pool.Num()); Count > 0; --Count)
        {
            const int32 Picked = PlunderRandom.RandRange(0, Pool.Num() - 1);
            // Generate a new copy, so the opponent's snapshot keeps its own equipment.
            // 새 사본을 만들므로 상대 스냅샷의 장비는 그대로 남습니다.
            if (!RunWeaponSkillRules::Generate(Shop.Catalog[Pool[Picked]], Rules, PlunderRandom, State.ItemChoices.AddDefaulted_GetRef(), OutError)) return false;
            Pool.RemoveAt(Picked);
        }
        if (!ValidatePlunder(State, Shop, Rules, Opponent, OutError)) return false;
    }
    OutState = MoveTemp(State);
    Random = PlunderRandom;
    OutError = FText::GetEmpty();
    return true;
}

bool RunCombatRewards::ValidatePlunder(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const FPartySnapshot& Opponent, FText& OutError)
{
    OutError = FText::FromString(TEXT("저장된 약탈 후보가 상대의 착용 장비와 일치하지 않습니다."));
    if (!State.IsPlunder()
        || State.NodeId.IsNone()
        || !State.GoldChoices.IsEmpty()
        || State.BonusGold != 0
        || !State.HasValidChoiceCount()
        || IsMirror(Opponent)) return false;
    for (const FRunItemDefinition& Item : State.ItemChoices)
    {
        if (!Opponent.Members.ContainsByPredicate([&Item](const FPartySnapshotMember& Member) { return Member.EquipmentIds.Contains(Item.ItemId); })) return false;
    }
    if (!ValidateCopies(State, Shop, Rules, OutError)) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool RunCombatRewards::AllowsPlunder(const FRunTargetState& State, int32 CombatIndex)
{
    return CombatIndex > 0
        && CombatIndex % 2 != 0
        && !State.IsLostCombat(CombatIndex)
        && State.GetPvpWins(CombatIndex + 1) < FRunTargetState::PvpWinGoal;
}

bool RunCombatRewards::GrantsFreeReroll(const FRunTargetState& State, int32 CombatIndex, const FRunItemShopState& Shop)
{
    if (!AllowsPlunder(State, CombatIndex)
        || Shop.SchemaVersion != 1
        || Shop.Catalog.IsEmpty()) return false;
    const FPartySnapshot* Opponent = State.FindPvpOpponent(CombatIndex);
    return Opponent && (IsMirror(*Opponent) || FindWornItems(Shop, *Opponent).IsEmpty());
}

bool RunCombatRewards::Build(FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
    FRandomStream& Random, FRunGoldRewardState& OutState, FText& OutError)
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
    if (!RunItemRarityProbabilities::Select(Shop.Catalog, Shop.RarityProbabilities, Query, ItemChoiceCount, false, RewardRandom, Indices, OutError, &Rules, true)) return false;
    FRunGoldRewardState State;
    State.SchemaVersion = FRunGoldRewardState::ItemChoiceVersion;
    State.NodeId = NodeId;
    for (const int32 Index : Indices)
    {
        FRunItemDefinition Item;
        if (!RunWeaponSkillRules::Generate(Shop.Catalog[Index], Rules, RewardRandom, Item, OutError)) return false;
        State.ItemChoices.Add(MoveTemp(Item));
    }
    State.BonusGold = RewardRandom.RandRange(Minimum, Maximum);
    if (!Validate(State, Shop, Rules, GoldChoices, OutError)) return false;
    OutState = MoveTemp(State);
    Random = RewardRandom;
    return true;
}

bool RunCombatRewards::Validate(const FRunGoldRewardState& State, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldChoices,
    FText& OutError)
{
    int32 Minimum = 0;
    int32 Maximum = 0;
    if (!ResolveGoldRange(Shop, Rules, GoldChoices, Minimum, Maximum, OutError)) return false;
    const auto Fail = [&OutError]()
    {
        OutError = NSLOCTEXT("RunCombatRewards", "InvalidReward", "저장된 전투 보상의 아이템·등급·스킬 또는 골드가 고정된 규칙과 일치하지 않습니다.");
        return false;
    };
    if (State.SchemaVersion != FRunGoldRewardState::ItemChoiceVersion || State.NodeId.IsNone()
        || !State.GoldChoices.IsEmpty()
        || State.ItemChoices.Num() != ItemChoiceCount
        || State.BonusGold < Minimum
        || State.BonusGold > Maximum) return Fail();
    const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag());
    TArray<int32> EligibleIndices;
    if (!RunItemRarityProbabilities::GetEligibleIndices(Shop.Catalog, Shop.RarityProbabilities, Query, EligibleIndices, OutError, &Rules)) return false;
    TSet<RunItemShopCatalog::FCatalogItemKey> Keys;
    TSet<FGuid> ItemIds;
    for (const FRunItemDefinition& Item : State.ItemChoices)
    {
        const int32 CatalogIndex = Shop.Catalog.IndexOfByPredicate([&Item](const FRunItemDefinition& Base) { return RunItemShopCatalog::IsSameCatalogItem(Base, Item); });
        if (CatalogIndex == INDEX_NONE
            || !EligibleIndices.Contains(CatalogIndex)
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
