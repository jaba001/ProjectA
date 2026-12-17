#include "Game/Snapshot/PartySnapshotSelectionLibrary.h"

#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "Game/Snapshot/SnapshotDummy.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace
{
    enum class ESnapshotDraw : uint8
    {
        Selected,
        NoCandidate,
        Rejected
    };

    bool ValidateSelectionRequest(const UOpponentSnapshotCatalogDataAsset* Catalog, int32 ProgressStage, int32 FormationSlotCount, FText& OutError)
    {
        OutError = NSLOCTEXT("SnapshotSelection", "InvalidRequest", "상대 후보 선정에 유효한 카탈로그·진행 단계·1~4개 배치 슬롯이 필요합니다.");
        return IsValid(Catalog) && Catalog->ContentVersion > 0 && ProgressStage >= 0 && FormationSlotCount >= 1 && FormationSlotCount <= 4;
    }

    // Shared filter and weighted draw: every entry point applies the same stage, version, tag and encounter checks.
    // A weight of zero or less leaves the candidate out. Only a successful draw advances the random stream.
    // 공통 필터와 가중 추첨이며 모든 진입점이 같은 진행 단계·버전·태그·Encounter 검증을 적용합니다.
    // 가중치가 0 이하인 후보는 제외합니다. 추첨에 성공했을 때만 난수 상태를 진행합니다.
    ESnapshotDraw DrawCandidate(const TArray<FPartySnapshotCandidate>& Candidates, const UOpponentSnapshotCatalogDataAsset& Catalog, int32 ProgressStage, const FGameplayTagQuery& Query,
        int32 FormationSlotCount, TFunctionRef<float(const FPartySnapshotCandidate&)> GetWeight, FRandomStream& Random, int32& OutIndex, FText& OutError)
    {
        TArray<FGameplayTagWeightedCandidate> Eligible;
        TArray<int32> CandidateIndices;
        TSet<FName> SnapshotIds;
        // Every candidate is checked against the same item catalog, read once for the whole draw.
        // 모든 후보를 같은 아이템 카탈로그로 검사하며 추첨 전체에서 한 번만 읽습니다.
        FSnapshotItemCatalog ItemCatalog;
        for (int32 Index = 0; Index < Candidates.Num(); ++Index)
        {
            const FPartySnapshotCandidate& Candidate = Candidates[Index];
            const bool bSameContent = Candidate.ProgressStage == ProgressStage && Candidate.Snapshot.ContentVersion == Catalog.ContentVersion;
            if (!bSameContent || (!Query.IsEmpty() && !Query.Matches(Candidate.Tags))) continue;
            const float Weight = GetWeight(Candidate);
            if (!FMath::IsFinite(Weight) || Weight <= 0.0f) continue;
            FText ValidationError;
            if (!Catalog.ValidateForEncounter(Candidate.Snapshot, FormationSlotCount, ValidationError, &ItemCatalog)) continue;
            if (SnapshotIds.Contains(Candidate.Snapshot.SnapshotId))
            {
                OutError = NSLOCTEXT("SnapshotSelection", "DuplicateId", "동일한 Snapshot 식별자가 적격 후보에 중복되어 추첨할 수 없습니다.");
                return ESnapshotDraw::Rejected;
            }
            SnapshotIds.Add(Candidate.Snapshot.SnapshotId);
            FGameplayTagWeightedCandidate& Entry = Eligible.AddDefaulted_GetRef();
            Entry.Tags = Candidate.Tags;
            Entry.BaseWeight = Weight;
            CandidateIndices.Add(Index);
        }

        FRandomStream SelectedRandom = Random;
        TArray<int32> SelectedIndices;
        if (!GameplayTagCandidateSelection::Select(Eligible, Query, 1, false, SelectedRandom, SelectedIndices))
        {
            OutError = NSLOCTEXT("SnapshotSelection", "NoCandidate", "동일 콘텐츠 버전·진행 단계·태그 조건을 만족하는 생존 상대 후보가 없습니다.");
            return ESnapshotDraw::NoCandidate;
        }
        OutIndex = CandidateIndices[SelectedIndices[0]];
        Random = SelectedRandom;
        return ESnapshotDraw::Selected;
    }
}

bool UPartySnapshotSelectionLibrary::SelectOpponent(const TArray<FPartySnapshotCandidate>& Candidates, const UOpponentSnapshotCatalogDataAsset* Catalog, int32 ProgressStage, const FGameplayTagQuery& Query, int32 FormationSlotCount, FRandomStream& Random, FPartySnapshot& OutSnapshot, FText& OutError)
{
    if (!ValidateSelectionRequest(Catalog, ProgressStage, FormationSlotCount, OutError)) return false;
    int32 SelectedIndex = INDEX_NONE;
    const auto UniformWeight = [](const FPartySnapshotCandidate&) { return 1.0f; };
    if (DrawCandidate(Candidates, *Catalog, ProgressStage, Query, FormationSlotCount, UniformWeight, Random, SelectedIndex, OutError) != ESnapshotDraw::Selected) return false;
    OutSnapshot = Candidates[SelectedIndex].Snapshot;
    OutError = FText::GetEmpty();
    return true;
}

bool UPartySnapshotSelectionLibrary::LoadAndSelectOpponent(const TArray<FPartySnapshotSlotCandidate>& Slots, const UOpponentSnapshotCatalogDataAsset* Catalog, int32 ProgressStage, const FGameplayTagQuery& Query, int32 FormationSlotCount, FRandomStream& Random, FPartySnapshot& OutSnapshot, FText& OutError)
{
    if (!ValidateSelectionRequest(Catalog, ProgressStage, FormationSlotCount, OutError)) return false;
    TSet<FName> SlotIds;
    for (const FPartySnapshotSlotCandidate& Slot : Slots)
    {
        if (Slot.ProgressStage < 0 || UPartySnapshotLibrary::GetSaveSlotName(Slot.SlotId).IsEmpty() || SlotIds.Contains(Slot.SlotId))
        {
            OutError = NSLOCTEXT("SnapshotSelection", "InvalidLocalSlots", "로컬 상대 후보에는 중복 없는 유효한 Snapshot 슬롯과 진행 단계가 필요합니다.");
            return false;
        }
        SlotIds.Add(Slot.SlotId);
    }

    TArray<FPartySnapshotCandidate> Candidates;
    for (const FPartySnapshotSlotCandidate& Slot : Slots)
    {
        if (Slot.ProgressStage != ProgressStage || (!Query.IsEmpty() && !Query.Matches(Slot.Tags))) continue;
        FPartySnapshotCandidate Candidate;
        // A missing or corrupt matching slot is a failed request, not permission to reroll a reduced pool.
        // 일치하는 슬롯의 누락·손상은 축소된 후보군 재추첨의 허가가 아니라 요청 실패입니다.
        if (!UPartySnapshotLibrary::LoadSnapshot(Slot.SlotId, Candidate.Snapshot, OutError)) return false;
        Candidate.ProgressStage = Slot.ProgressStage;
        Candidate.Tags = Slot.Tags;
        Candidates.Add(MoveTemp(Candidate));
    }
    return SelectOpponent(Candidates, Catalog, ProgressStage, Query, FormationSlotCount, Random, OutSnapshot, OutError);
}

bool UPartySnapshotSelectionLibrary::MatchOpponent(const FPartySnapshotMatchRequest& Request, const TArray<FPartySnapshotCandidate>& Candidates, const UOpponentSnapshotCatalogDataAsset* Catalog,
    const FPartySnapshotMatchRules& Rules, const TArray<FRunLevelRule>& LevelRules, FRandomStream& Random, FPartySnapshotMatch& OutMatch, FText& OutError)
{
    if (!ValidateSelectionRequest(Catalog, Request.ProgressStage, Request.FormationSlotCount, OutError)) return false;
    OutError = NSLOCTEXT("SnapshotSelection", "InvalidMatchRequest", "상대 매칭에는 1 이상의 회차, 배치 슬롯 이하의 파티 인원, 오름차순 평점 밴드와 레벨 규칙이 필요합니다.");
    const bool bValidStage = Request.ProgressStage >= 1 && Request.ProgressStage <= SnapshotDummy::MaxProgressStage;
    const bool bValidParty = Request.PartySize >= 1 && Request.PartySize <= Request.FormationSlotCount;
    const bool bValidRules = Rules.IsValid() && !LevelRules.IsEmpty();
    if (!(bValidStage && bValidParty) || !bValidRules) return false;

    TSet<FName> Excluded;
    Excluded.Append(Request.ExcludedSnapshotIds);
    const auto RatingWeight = [&Request, &Rules, &Excluded](const FPartySnapshotCandidate& Candidate)
    {
        return Excluded.Contains(Candidate.Snapshot.SnapshotId) ? 0.0f : Rules.GetWeight(Request.Rating, Candidate.Rating);
    };
    int32 SelectedIndex = INDEX_NONE;
    const ESnapshotDraw Draw = DrawCandidate(Candidates, *Catalog, Request.ProgressStage, Request.Query, Request.FormationSlotCount, RatingWeight, Random, SelectedIndex, OutError);
    if (Draw == ESnapshotDraw::Rejected) return false;

    FPartySnapshotMatch Match;
    Match.ProgressStage = Request.ProgressStage;
    if (Draw == ESnapshotDraw::Selected)
    {
        Match.Snapshot = Candidates[SelectedIndex].Snapshot;
        Match.Rating = Candidates[SelectedIndex].Rating;
    }
    else
    {
        // The dummy is the last resort, so the exclusion list does not apply to it; it must still pass the trusted catalog.
        // 더미는 마지막 수단이므로 제외 목록을 적용하지 않으며, 신뢰된 카탈로그 검증은 그대로 통과해야 합니다.
        FSnapshotDummyRequest DummyRequest;
        DummyRequest.ProgressStage = Request.ProgressStage;
        DummyRequest.LevelShift = Rules.GetDummyLevelShift(Request.Rating);
        DummyRequest.PartySize = Request.PartySize;
        DummyRequest.Seed = Request.Seed;
        FSnapshotDummyItems DummyItems;
        Match.Snapshot.ContentVersion = Catalog->ContentVersion;
        if (!SnapshotDummy::Build(DummyRequest, LevelRules, DummyItems, Match.Snapshot))
        {
            OutError = NSLOCTEXT("SnapshotSelection", "DummyBuild", "맞는 상대 후보가 없고 대체할 더미 상대도 만들지 못했습니다.");
            return false;
        }
        if (!Catalog->ValidateForEncounter(Match.Snapshot, Request.FormationSlotCount, OutError)) return false;
        Match.Rating = Request.Rating;
        Match.bDummy = true;
    }
    OutMatch = MoveTemp(Match);
    OutError = FText::GetEmpty();
    return true;
}
