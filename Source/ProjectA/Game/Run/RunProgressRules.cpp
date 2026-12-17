#include "Game/Run/RunProgressRules.h"
#include "Game/Run/TargetRunTypes.h"

namespace
{
    // Collects target-run offer ids; fails on a missing or duplicate id, an empty name, or an unsupported encounter.
    // 타겟 런 제안 ID를 수집하며 ID 누락·중복, 빈 이름, 지원하지 않는 조우가 있으면 실패합니다.
    bool CollectTargetOfferIds(const TArray<FRunEncounterOffer>& Offers, TSet<FName>& OutIds)
    {
        for (const FRunEncounterOffer& Offer : Offers)
        {
            if (Offer.EncounterId.IsNone() || OutIds.Contains(Offer.EncounterId) || Offer.DisplayName.IsEmpty() || !Offer.IsSupportedEncounter()) return false;
            OutIds.Add(Offer.EncounterId);
        }
        return true;
    }

    // A target-run visit waits either at run start or right after a won node.
    // 타겟 런 방문은 런 시작 시점이나 승리한 노드 직후에만 대기합니다.
    bool IsAwaitingTargetVisit(const FRunProgressView& Progress, int32 Completed)
    {
        const bool bInitial = Completed == 0 && Progress.CurrentNode.IsNone() && Progress.Result == ECombatResult::None;
        const bool bLater = Completed > 0 && Progress.CurrentNode == Progress.Nodes[Completed - 1].NodeId && Progress.Result == ECombatResult::Victory;
        return bInitial || bLater;
    }
}

const FRunRouteDefinition& RunProgressRules::GetLegacyPrototypeRoute()
{
    static const FRunRouteDefinition Route = []()
    {
        FRunRouteDefinition Definition;
        Definition.EncounterAfterCompletedNodes = 1;
        Definition.EncounterOfferCount = 3;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            FRunNodeDefinition& Node = Definition.Nodes.AddDefaulted_GetRef();
            Node.NodeId = FName(*FString::Printf(TEXT("Combat_%02d"), Index + 1));
            Node.DisplayName = FText::FromString(FString::Printf(TEXT("Combat %d / 전투 %d"), Index + 1, Index + 1));
            Node.EncounterId = TEXT("DefaultEncounter");
        }
        return Definition;
    }();
    return Route;
}

const FRunRouteDefinition& RunProgressRules::GetPrototypeRoute()
{
    static const FRunRouteDefinition Route = []()
    {
        FRunRouteDefinition Definition = GetLegacyPrototypeRoute();
        Definition.bRepeatEncounters = true;
        for (int32 Index = Definition.Nodes.Num(); Index < 10; ++Index)
        {
            FRunNodeDefinition& Node = Definition.Nodes.AddDefaulted_GetRef();
            Node.NodeId = FName(*FString::Printf(TEXT("Combat_%02d"), Index + 1));
            Node.DisplayName = FText::FromString(FString::Printf(TEXT("Combat %d / 전투 %d"), Index + 1, Index + 1));
            Node.EncounterId = TEXT("DefaultEncounter");
        }
        return Definition;
    }();
    return Route;
}

const FRunRouteDefinition& RunProgressRules::GetTargetRoute(int32 ExtraTiers)
{
    // Routes differ only in length, so each length is built once and kept for the process.
    // 경로는 길이만 다르므로 길이마다 한 번 만들어 프로세스 동안 보관합니다.
    static FCriticalSection Lock;
    static TMap<int32, TUniquePtr<FRunRouteDefinition>> Routes;
    const int32 Tiers = FRunTargetState::PvpWinGoal + FMath::Clamp(ExtraTiers, 0, FRunTargetState::MaxRouteNodeCount / 2 - FRunTargetState::PvpWinGoal);
    FScopeLock Scope(&Lock);
    if (const TUniquePtr<FRunRouteDefinition>* Found = Routes.Find(Tiers)) return **Found;
    TUniquePtr<FRunRouteDefinition> Definition = MakeUnique<FRunRouteDefinition>();
    Definition->bTargetRun = true;
    Definition->bRepeatEncounters = true;
    Definition->EncounterAfterCompletedNodes = 0;
    Definition->EncounterOfferCount = 3;
    for (int32 Index = 0; Index < Tiers * 2; ++Index)
    {
        FRunNodeDefinition& Node = Definition->Nodes.AddDefaulted_GetRef();
        const int32 Tier = Index / 2 + 1;
        const int32 ExtraTier = Tier - FRunTargetState::PvpWinGoal;
        const TCHAR* Kind = Index % 2 == 0 ? TEXT("PvE") : TEXT("로컬 Snapshot");
        Node.NodeId = FName(*FString::Printf(TEXT("TargetCombat_%02d"), Index + 1));
        Node.EncounterId = Index % 2 == 0 ? TEXT("TargetPvE") : TEXT("TargetSnapshot");
        // Tiers past the win goal exist only because a PvP was lost, so they are numbered as extras.
        // 목표 승수를 넘는 구간은 PvP를 졌을 때만 생기므로 추가 구간으로 번호를 매깁니다.
        Node.DisplayName = FText::FromString(ExtraTier > 0 ? FString::Printf(TEXT("추가 %d · %s"), ExtraTier, Kind) : FString::Printf(TEXT("%d / 10 · %s"), Tier, Kind));
    }
    return *Routes.Add(Tiers, MoveTemp(Definition));
}

const FRunRouteDefinition* RunProgressRules::GetRouteForNodes(TConstArrayView<FRunNodeDefinition> Nodes)
{
    // Preserve saved route lengths; node identity and ordering are validated separately.
    // 저장된 경로 길이를 보존하며 노드 식별자와 순서는 별도로 검증합니다.
    if (Nodes.Num() == GetPrototypeRoute().Nodes.Num()) return &GetPrototypeRoute();
    if (Nodes.Num() == GetLegacyPrototypeRoute().Nodes.Num()) return &GetLegacyPrototypeRoute();
    // A target route holds whole tiers: the win goal's worth plus one per passed PvP loss.
    // 목표 경로는 구간 단위이며 목표 승수만큼에 넘긴 PvP 패배마다 하나를 더한 길이입니다.
    const int32 BaseNodes = FRunTargetState::PvpWinGoal * 2;
    const bool bTargetLength = Nodes.Num() >= BaseNodes
        && Nodes.Num() <= FRunTargetState::MaxRouteNodeCount
        && Nodes.Num() % 2 == 0;
    return bTargetLength ? &GetTargetRoute((Nodes.Num() - BaseNodes) / 2) : nullptr;
}

bool RunProgressRules::ValidateNodes(const FRunRouteDefinition& Route, const FRunProgressView& Progress)
{
    if (Route.Nodes.IsEmpty() || Progress.Nodes.Num() != Route.Nodes.Num() || Progress.CompletedNodes.Num() > Progress.Nodes.Num()) return false;
    for (int32 Index = 0; Index < Route.Nodes.Num(); ++Index)
    {
        const FRunNodeDefinition& Expected = Route.Nodes[Index];
        const FRunNodeDefinition& Actual = Progress.Nodes[Index];
        if (Actual.NodeId != Expected.NodeId || Actual.EncounterId != Expected.EncounterId || Actual.NodeType != Expected.NodeType || (Progress.CompletedNodes.IsValidIndex(Index) && Progress.CompletedNodes[Index] != Expected.NodeId)) return false;
    }
    return true;
}

bool RunProgressRules::ValidateEncounterProgress(const FRunRouteDefinition& Route, const FRunProgressView& Progress, const FRunEncounterProgress& Encounter)
{
    const bool bChoice = Progress.Phase == ERunPhase::EncounterChoice;
    const bool bShop = Progress.Phase == ERunPhase::Shop;
    if (Route.bTargetRun)
    {
        const int32 Completed = Progress.CompletedNodes.Num();
        const bool bAfterBattle = Progress.Phase == ERunPhase::Result || Progress.Phase == ERunPhase::Complete;
        const int32 Boundary = Completed - (bAfterBattle ? 1 : 0);
        if (Encounter.IsTownVisit())
        {
            // A town stays at visit zero; leaving a building returns to the overview and departure completes the visit.
            // 마을은 방문 0을 유지하며 건물에서 나오면 전경으로 돌아가고 출발하면 방문을 완료합니다.
            if (Boundary < 0 || Boundary >= Progress.Nodes.Num() || Encounter.AfterCompletedNodeCount != Boundary || Encounter.VisitIndex != 0 || Encounter.Offers.IsEmpty() || Encounter.Offers.Num() > 8) return false;
            TSet<FName> TownIds;
            if (!CollectTargetOfferIds(Encounter.Offers, TownIds)) return false;
            if (Encounter.TownId.IsNone() || Encounter.TownName.IsEmpty() || !Encounter.TownTag.IsValid()) return false;
            TSet<FName> StockIds;
            for (const FRunTownShopStock& Stock : Encounter.TownStocks)
            {
                const FRunEncounterOffer* Shop = Encounter.Offers.FindByPredicate([&Stock](const FRunEncounterOffer& Offer) { return Offer.EncounterId == Stock.EncounterId; });
                if (!Shop || !Shop->IsItemShop()
                    || StockIds.Contains(Stock.EncounterId)
                    || Stock.Offers.Num() > 6
                    || Stock.RerollPrice <= 0) return false;
                StockIds.Add(Stock.EncounterId);
            }
            const bool bTownSelected = !Encounter.SelectedEncounterId.IsNone();
            if (bTownSelected && !TownIds.Contains(Encounter.SelectedEncounterId)) return false;
            if (bChoice || bShop)
            {
                return !Encounter.bCompleted && bTownSelected == bShop && Progress.CurrentEncounter.IsNone() && IsAwaitingTargetVisit(Progress, Completed);
            }
            // A departed party keeps the town's stock through its battles for a return to the same town.
            // 출발한 파티는 같은 마을로 돌아올 때를 위해 전투 중에도 마을 진열을 보관합니다.
            return Encounter.bCompleted && !bTownSelected;
        }
        if (Encounter.SchemaVersion != 2 || Boundary < 0 || Boundary >= Progress.Nodes.Num() || Encounter.AfterCompletedNodeCount != Boundary || Encounter.VisitIndex < 0 || Encounter.VisitIndex >= 3 || Encounter.Offers.Num() != 3) return false;
        TSet<FName> Ids;
        if (!CollectTargetOfferIds(Encounter.Offers, Ids)) return false;
        const bool bSelected = !Encounter.SelectedEncounterId.IsNone();
        if (bSelected && !Ids.Contains(Encounter.SelectedEncounterId)) return false;
        if (bChoice || bShop)
        {
            return !Encounter.bCompleted && bSelected == bShop && Progress.CurrentEncounter.IsNone() && IsAwaitingTargetVisit(Progress, Completed);
        }
        return Encounter.VisitIndex == 2 && Encounter.bCompleted && bSelected;
    }
    if (Encounter.VisitIndex != 0) return false;
    if (Encounter.SchemaVersion == 0) return !bChoice && !bShop && Encounter.Offers.IsEmpty() && Encounter.SelectedEncounterId.IsNone() && !Encounter.bCompleted;
    const int32 Boundary = Route.bRepeatEncounters ? Encounter.AfterCompletedNodeCount : Route.EncounterAfterCompletedNodes;
    if (Encounter.SchemaVersion != 1 || Boundary < 1 || !Progress.Nodes.IsValidIndex(Boundary) || Encounter.Offers.Num() != Route.EncounterOfferCount) return false;
    if (Route.bRepeatEncounters)
    {
        const bool bAfterBattle = Progress.Phase == ERunPhase::Result || Progress.Phase == ERunPhase::Complete;
        const int32 ExpectedBoundary = FMath::Max(Progress.CompletedNodes.Num() - (bAfterBattle ? 1 : 0), Route.EncounterAfterCompletedNodes);
        if (Boundary != ExpectedBoundary) return false;
    }
    TSet<FName> Ids;
    for (const FRunEncounterOffer& Offer : Encounter.Offers)
    {
        if (Offer.EncounterId.IsNone() || Ids.Contains(Offer.EncounterId) || Offer.DisplayName.ToString().TrimStartAndEnd().IsEmpty() || !Offer.IsSupportedShop()) return false;
        Ids.Add(Offer.EncounterId);
    }
    const bool bSelected = !Encounter.SelectedEncounterId.IsNone();
    if ((bSelected && !Ids.Contains(Encounter.SelectedEncounterId)) || (Encounter.bCompleted && !bSelected)) return false;
    const int32 Completed = Progress.CompletedNodes.Num();
    if (Completed < Boundary) return !bChoice && !bShop && !bSelected && !Encounter.bCompleted;
    if (bChoice || bShop) return Completed == Boundary && Progress.CurrentNode == Progress.Nodes[Completed - 1].NodeId && Progress.CurrentEncounter.IsNone() && Progress.Result == ECombatResult::Victory && !Encounter.bCompleted && bSelected == bShop;
    if (Progress.Phase == ERunPhase::Result && Completed == Boundary) return !bSelected && !Encounter.bCompleted;
    return Encounter.bCompleted;
}

bool RunProgressRules::ValidatePhase(const FRunProgressView& Progress, bool bHasCreatedMember, bool bHasLivingMember)
{
    if (!bHasCreatedMember || Progress.Nodes.IsEmpty() || Progress.CompletedNodes.Num() > Progress.Nodes.Num()) return false;
    const int32 Completed = Progress.CompletedNodes.Num();
    const bool bHasNext = Progress.Nodes.IsValidIndex(Completed);
    const FRunNodeDefinition* Previous = Completed > 0 ? &Progress.Nodes[Completed - 1] : nullptr;
    const FRunNodeDefinition* Next = bHasNext ? &Progress.Nodes[Completed] : nullptr;
    const bool bMapEntry = Progress.Result == ECombatResult::None && Progress.CurrentNode.IsNone();
    const bool bMapContinue = Previous && Progress.Result == ECombatResult::Victory && Progress.CurrentNode == Previous->NodeId;
    const bool bMap = Progress.Phase == ERunPhase::Map && bHasNext && Progress.CurrentEncounter.IsNone() && (bMapEntry || bMapContinue);
    const bool bResult = Progress.Phase == ERunPhase::Result && Previous && Progress.Result == ECombatResult::Victory && Progress.CurrentNode == Previous->NodeId && Progress.CurrentEncounter == Previous->EncounterId;
    const bool bComplete = Progress.Phase == ERunPhase::Complete && Completed == Progress.Nodes.Num() && Progress.Result == ECombatResult::Victory && Progress.CurrentNode == Progress.Nodes.Last().NodeId && Progress.CurrentEncounter.IsNone();
    const bool bDefeat = Progress.Phase == ERunPhase::Defeat && Next && Progress.Result == ECombatResult::Defeat && !bHasLivingMember && Progress.CurrentNode == Next->NodeId && Progress.CurrentEncounter == Next->EncounterId;
    const bool bCombat = Progress.Phase == ERunPhase::Combat && Next && Progress.Result == ECombatResult::None && Progress.CurrentNode == Next->NodeId && Progress.CurrentEncounter == Next->EncounterId;
    const bool bRunEncounter = Progress.Phase == ERunPhase::EncounterChoice || Progress.Phase == ERunPhase::Shop;
    return (bMap || bResult || bComplete || bDefeat || bCombat || bRunEncounter) && (bDefeat || bHasLivingMember);
}

ERunPhase RunProgressRules::GetContinuationPhase(const FRunRouteDefinition& Route, int32 CompletedNodeCount, const FRunEncounterProgress& Encounter)
{
    if (CompletedNodeCount >= Route.Nodes.Num()) return ERunPhase::Complete;
    if (Route.bTargetRun) return Encounter.bCompleted ? ERunPhase::Map : ERunPhase::EncounterChoice;
    const int32 Boundary = Route.bRepeatEncounters ? Encounter.AfterCompletedNodeCount : Route.EncounterAfterCompletedNodes;
    if (Encounter.SchemaVersion == 1 && !Encounter.bCompleted && CompletedNodeCount == Boundary) return ERunPhase::EncounterChoice;
    return ERunPhase::Map;
}
