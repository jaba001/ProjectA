#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"

bool RunPersonalRules::Uses(const FRunIdentityData& Identity, const FRunTargetState& Target)
{
    return Target.SchemaVersion == 1 && Target.IsTownRun() && Identity.OriginalParticipants.Num() > 1;
}

FRunPersonalSlots RunPersonalRules::SlotsOf(URunSaveGame& Save)
{
    return {Save.Phase, Save.EncounterProgress, Save.ItemShopState, Save.TargetRun.Recovery.Revision, Save.GoldRewardState};
}

void RunPersonalRules::Initialize(URunSaveGame& Save)
{
    Save.PersonalStates.Reset();
    Save.QuestVote = FRunQuestVoteState();
    Save.TargetRun.TownEncounter.bPerCharacter = Uses(Save.Identity, Save.TargetRun);
    if (!Save.TargetRun.TownEncounter.bPerCharacter) return;
    for (const FRunPartyMember& Member : Save.Party)
    {
        if (Member.bCreated) Save.PersonalStates.AddDefaulted_GetRef().CharacterId = Member.CharacterId;
    }
}

void RunPersonalRules::Open(const FRunPersonalState& State, const FRunPersonalSlots& Slots)
{
    Slots.Reward = State.Reward;
    Slots.ServiceRevision = State.ServiceRevision;
    Slots.Progress.TownStocks = State.Stocks;
    if (Slots.Phase != ERunPhase::EncounterChoice || State.OpenEncounterId.IsNone()) return;
    Slots.Phase = ERunPhase::Shop;
    Slots.Progress.SelectedEncounterId = State.OpenEncounterId;
    const FRunEncounterOffer* Offer = Slots.Progress.FindSelectedOffer();
    const FRunTownShopStock* Stock = Slots.Progress.FindTownStock(State.OpenEncounterId);
    if (!Offer || !Offer->IsItemShop() || !Stock) return;
    FRunItemShopState& Shop = Slots.Shop;
    Shop.Offers = Stock->Offers;
    Shop.RerollPrice = Stock->RerollPrice;
    Shop.Revision = State.ShopRevision;
    Shop.EquipmentSelectionVersion = 1;
    Shop.ActiveEncounterId = Offer->EncounterId;
    Shop.ActiveTownTag = Slots.Progress.TownTag;
    Shop.ActiveVisitTag = Shop.TownRarities.IsEmpty() ? FGameplayTag() : RunTownLayout::GetVisitTag(RunTownServices::VisitNumber(Slots.Progress.AfterCompletedNodeCount));
    Shop.ActiveItemQuery = Offer->ItemQuery;
    Shop.ActiveStockPolicyVersion = Offer->ItemStockPolicyVersion;
}

void RunPersonalRules::Close(FRunPersonalState& State, const FRunPersonalSlots& Slots)
{
    const bool bInside = Slots.Phase == ERunPhase::Shop;
    const FName OpenId = bInside ? Slots.Progress.SelectedEncounterId : NAME_None;
    FRunItemShopState& Shop = Slots.Shop;
    if (bInside && Slots.Progress.IsItemShop() && Shop.ActiveEncounterId == OpenId)
    {
        FRunTownShopStock* Stock = Slots.Progress.TownStocks.FindByPredicate([OpenId](const FRunTownShopStock& Entry) { return Entry.EncounterId == OpenId; });
        if (!Stock)
        {
            Stock = &Slots.Progress.TownStocks.AddDefaulted_GetRef();
            Stock->EncounterId = OpenId;
        }
        Stock->Offers = Shop.Offers;
        Stock->RerollPrice = Shop.RerollPrice;
        // Another building never reuses a revision the previous one already showed.
        // 다른 건물은 이전 건물에서 이미 보여 준 revision을 다시 쓰지 않습니다.
        State.ShopRevision = State.OpenEncounterId == OpenId ? Shop.Revision : State.ShopRevision + 1;
    }
    State.OpenEncounterId = OpenId;
    if (bInside) State.bQuestBoard = false;
    State.ServiceRevision = Slots.ServiceRevision;
    State.Stocks = MoveTemp(Slots.Progress.TownStocks);
    State.Reward = MoveTemp(Slots.Reward);

    if (bInside) Slots.Phase = ERunPhase::EncounterChoice;
    Slots.Progress.SelectedEncounterId = NAME_None;
    Slots.Progress.TownStocks.Reset();
    Slots.ServiceRevision = 0;
    Slots.Reward = FRunGoldRewardState();
    Shop.Offers.Reset();
    Shop.Revision = 0;
    Shop.RerollPrice = 1;
    Shop.EquipmentSelectionVersion = 0;
    Shop.ActiveEncounterId = NAME_None;
    Shop.ActiveTownTag = FGameplayTag();
    Shop.ActiveVisitTag = FGameplayTag();
    Shop.ActiveItemQuery = FGameplayTagQuery();
    Shop.ActiveStockPolicyVersion = 0;
}

void RunPersonalRules::LeaveBuildings(TArray<FRunPersonalState>& States)
{
    for (FRunPersonalState& State : States)
    {
        State.OpenEncounterId = NAME_None;
        State.bQuestBoard = false;
        State.bPvpReady = false;
    }
}

FRunGoldRewardClaim* RunPersonalRules::FindItemClaim(URunSaveGame& Save, FGuid ItemInstanceId)
{
    if (FRunGoldRewardClaim* Claim = Save.GoldRewardState.FindItemClaim(ItemInstanceId)) return Claim;
    for (FRunPersonalState& State : Save.PersonalStates)
    {
        if (FRunGoldRewardClaim* Claim = State.Reward.FindItemClaim(ItemInstanceId)) return Claim;
    }
    return nullptr;
}

bool RunPersonalRules::Decide(FRunQuestVoteState& State, TConstArrayView<FRunAccountId> Voters, FRandomStream& Random, bool bTimeUp)
{
    if (State.Decision.IsValid()) return true;
    if (Voters.IsEmpty()) return false;
    TArray<FGameplayTag> Leaders;
    int32 Most = 0;
    TMap<FGameplayTag, int32> Counts;
    for (const FRunAccountId& Voter : Voters)
    {
        const FRunQuestVote* Vote = State.Votes.FindByPredicate([&Voter](const FRunQuestVote& Entry) { return Entry.AccountId == Voter; });
        if (!Vote && bTimeUp) continue;
        if (!Vote) return false;
        Most = FMath::Max(Most, ++Counts.FindOrAdd(Vote->Choice));
    }
    for (const TPair<FGameplayTag, int32>& Entry : Counts)
    {
        if (Entry.Value == Most) Leaders.Add(Entry.Key);
    }
    if (Leaders.IsEmpty()) return false;
    State.Decision = Leaders[Random.RandHelper(Leaders.Num())];
    return true;
}

bool RunPersonalRules::Validate(const URunSaveGame& Save, FText& OutError)
{
    OutError = FText::FromString(TEXT("저장한 협동 참가자별 마을 기록이 올바르지 않습니다."));
    const bool bCoop = Uses(Save.Identity, Save.TargetRun);
    if (!bCoop)
    {
        if (!Save.QuestVote.Votes.IsEmpty() || Save.QuestVote.Decision.IsValid()) return false;
        if (Save.PersonalStates.IsEmpty())
        {
            OutError = FText::GetEmpty();
            return true;
        }
        if (Save.TargetRun.SchemaVersion != 1 || !Save.TargetRun.IsTownRun()) return false;
    }
    const FRunEncounterProgress& Shared = Save.EncounterProgress;
    if (bCoop && (Save.Phase == ERunPhase::Shop || !Shared.TownStocks.IsEmpty() || Save.ItemShopState.Revision != 0)) return false;
    TSet<FGuid> Characters;
    for (const FRunPartyMember& Member : Save.Party)
    {
        if (Member.bCreated && (bCoop || !Member.bPlayerControlled)) Characters.Add(Member.CharacterId);
    }
    if (bCoop && Characters.Num() != Save.PersonalStates.Num()) return false;
    const FRunRouteDefinition* Route = RunProgressRules::GetRouteForNodes(Save.Nodes);
    if (!Route) return false;
    const FGameplayTag VisitTag = RunTownLayout::GetVisitTag(RunTownServices::VisitNumber(Shared.AfterCompletedNodeCount));
    for (const FRunPersonalState& State : Save.PersonalStates)
    {
        if (Characters.Remove(State.CharacterId) != 1 || State.ShopRevision < 0 || State.ServiceRevision < 0) return false;
        const bool bInside = !State.OpenEncounterId.IsNone();
        if (State.bPvpReady)
        {
            if (!bCoop
                || Save.Phase != ERunPhase::EncounterChoice
                || Save.CompletedNodes.Num() % 2 != 1) return false;
            const FRunPartyMember* Member = Save.Party.FindByPredicate([&State](const FRunPartyMember& Entry) { return Entry.CharacterId == State.CharacterId; });
            if (!Member || !Save.Participation.HumanParticipants.Contains(Member->OwnerAccountId)) return false;
        }
        if (!bCoop && (bInside || State.bQuestBoard || State.Reward.SchemaVersion != 0)) return false;
        if ((bInside || State.bQuestBoard) && (Save.Phase != ERunPhase::EncounterChoice || bInside == State.bQuestBoard)) return false;
        ERunPhase Phase = Save.Phase;
        FRunEncounterProgress Progress = Shared;
        FRunGoldRewardState Reward;
        int32 ServiceRevision = 0;
        FRunItemShopState Shop;
        const FRunEncounterOffer* Offer = Shared.Offers.FindByPredicate([&State](const FRunEncounterOffer& Entry) { return Entry.EncounterId == State.OpenEncounterId; });
        const bool bItemShop = Offer && Offer->IsItemShop();
        // Only an open shop needs the frozen catalog to check its goods.
        // 열어 둔 상점만 상품을 확인할 고정 카탈로그가 필요합니다.
        if (bItemShop) Shop = Save.ItemShopState;
        Open(State, {Phase, Progress, Shop, ServiceRevision, Reward});
        const FRunProgressView View{Save.Nodes, Save.CompletedNodes, Save.CurrentNode, Save.CurrentEncounter, Phase, Save.Result};
        if (!RunProgressRules::ValidateEncounterProgress(*Route, View, Progress)) return false;
        if (bItemShop && (Shop.Revision <= 0 || !RunItemShopCatalog::Validate(Shop, OutError, &Save.WeaponSkillRules))) return false;
        if (Save.ItemShopState.TownRarities.IsEmpty()) continue;
        const FRunItemRarityProbabilityState* Probabilities = RunItemRarityProbabilities::FindStockProbabilities(Save.ItemShopState, VisitTag, Shared.TownTag);
        if (!Probabilities) return false;
        for (const FRunTownShopStock& Stock : State.Stocks)
        {
            if (Stock.Offers.ContainsByPredicate([Probabilities](const FRunItemShopOffer& Entry) { return !RunItemRarityProbabilities::AllowsRarity(*Probabilities, Entry.Item.CatalogRarityTag); })) return false;
        }
    }
    OutError = FText::FromString(TEXT("저장한 퀘스트 투표 기록이 올바르지 않습니다."));
    const FRunQuestVoteState& Quest = Save.QuestVote;
    const auto IsChoice = [&Save](FGameplayTag Choice)
    {
        if (Choice == RunPveDifficulty::GetSkippedTag()) return !RunCompanions::IsTrial(Save.TargetRun, Save.CompletedNodes.Num());
        if (!RunGladiators::Allows(Save.TargetRun, Save.CompletedNodes.Num(), Choice)) return false;
        return Save.TargetRun.PveDifficulty.Rules.ContainsByPredicate([Choice](const FRunPveDifficultyRule& Rule) { return Rule.DifficultyTag == Choice; });
    };
    TSet<FString> Voters;
    for (const FRunQuestVote& Vote : Quest.Votes)
    {
        bool bRepeated = false;
        Voters.Add(Vote.AccountId.Provider.ToString() + TEXT(":") + Vote.AccountId.Subject, &bRepeated);
        const bool bParticipant = Save.Identity.OriginalParticipants.ContainsByPredicate([&Vote](const FRunParticipantData& Entry) { return Entry.AccountId == Vote.AccountId; });
        if (bRepeated || !bParticipant || !IsChoice(Vote.Choice)) return false;
    }
    if (Quest.Decision.IsValid() && !IsChoice(Quest.Decision)) return false;
    OutError = FText::GetEmpty();
    return true;
}
