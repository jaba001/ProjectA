#include "Game/Run/RunTownPairs.h"

#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"

namespace RunTownPairs
{
    using namespace RunTownEncounters;

    bool Same(FGuid A, FGuid B, FGuid X, FGuid Y)
    {
        return (A == X && B == Y) || (A == Y && B == X);
    }

    static bool Matches(const FRunTownEncounterCommand& A, const FRunTownEncounterCommand& B)
    {
        return A.Visit == B.Visit && A.EncounterId == B.EncounterId
            && A.OptionId == B.OptionId && A.ExpectedUses == B.ExpectedUses
            && A.CharacterId == B.PartnerId && A.PartnerId == B.CharacterId;
    }

    static const FRunPartyMember* Person(const URunSaveGame& Save, FGuid Id)
    {
        return Save.Party.FindByPredicate([Id](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == Id; });
    }

    static bool Owners(const URunSaveGame& Save, const FRunTownEncounterCommand& Command, bool bActive)
    {
        const auto* A = Person(Save, Command.CharacterId);
        const auto* B = Person(Save, Command.PartnerId);
        if (!A || !B || A == B || A->OwnerAccountId == B->OwnerAccountId
            || Command.CharacterId != Command.TargetId || Command.Wager != 0
            || Command.EquipmentRevision != INDEX_NONE || !Command.Materials.IsEmpty() || Command.WorkshopId.IsValid()) return false;
        const auto& Humans = Save.Participation.HumanParticipants;
        return !bActive || (A->CurrentHP > 0.f && B->CurrentHP > 0.f
            && Humans.Contains(A->OwnerAccountId) && Humans.Contains(B->OwnerAccountId));
    }

    TOptional<bool> Replay(const FRunTownEncounterState& State, const FRunTownEncounterCommand& Command, const FGuid& OwnedId)
    {
        for (const auto& Consent : State.PairConsents)
        {
            const auto& Offer = Consent.Proposal;
            if (Offer.RequestId == Command.RequestId) return OwnedId == Offer.CharacterId && Command == Offer;
            if (Consent.bWithdrawn && Consent.ReplyId == Command.RequestId)
            {
                FRunTownEncounterCommand Expected = Offer;
                Expected.RequestId = Consent.ReplyId;
                Expected.PairOfferId = Offer.RequestId;
                Expected.bWithdrawPair = true;
                return OwnedId == Offer.CharacterId && Expected == Command;
            }
        }
        return {};
    }

    bool Respond(URunSaveGame& Save, const FRunTownEncounterCommand& Command, bool& bApply, FText& Error)
    {
        bApply = false;
        Error = FText::FromString(TEXT("서로 다른 두 사람이 각자 살아 있는 본인 캐릭터로 동의해야 합니다."));
        if (!Owners(Save, Command, true)) return false;
        auto& Consents = Save.TargetRun.TownEncounter.PairConsents;
        Error = FText::FromString(TEXT("제안이 바뀌었습니다. 상대와 선택을 다시 확인해 주세요."));
        if (!Command.PairOfferId.IsValid())
        {
            if (Command.bWithdrawPair) return false;
            for (const auto& Consent : Consents)
            {
                if (Consent.ReplyId.IsValid()) continue;
                const auto& Offer = Consent.Proposal;
                if (Offer.Visit != Command.Visit || Offer.EncounterId != Command.EncounterId) continue;
                if (Offer.CharacterId == Command.CharacterId || (Offer.CharacterId == Command.PartnerId && Offer.PartnerId == Command.CharacterId)) return false;
            }
            Consents.AddDefaulted_GetRef().Proposal = Command;
        }
        else
        {
            auto* Consent = Consents.FindByPredicate([&](const auto& Entry) { return Entry.Proposal.RequestId == Command.PairOfferId; });
            if (!Consent || Consent->ReplyId.IsValid()) return false;
            if (Command.bWithdrawPair)
            {
                auto Expected = Consent->Proposal;
                Expected.RequestId = Command.RequestId;
                Expected.PairOfferId = Command.PairOfferId;
                Expected.bWithdrawPair = true;
                if (!(Expected == Command)) return false;
                Consent->bWithdrawn = true;
            }
            else
            {
                if (!Matches(Consent->Proposal, Command)) return false;
                bApply = true;
            }
            Consent->ReplyId = Command.RequestId;
        }
        Error = FText::GetEmpty();
        return true;
    }

    // A pending proposal grants no effect or use. A completed one stays alongside its single committed receipt.
    // 미응답 제안에는 효과나 이용 횟수가 없습니다. 두 사람이 동의한 기록은 한 건의 확정 영수증과 함께 남깁니다.
    void Expire(URunSaveGame& Save)
    {
        auto& State = Save.TargetRun.TownEncounter;
        const int32 Visit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
        State.PairConsents.RemoveAll([&](const FRunTownPairConsent& Consent)
        {
            if (Consent.ReplyId.IsValid()) return false;
            const auto& Offer = Consent.Proposal;
            const auto* Event = Find(Offer.EncounterId);
            if (!Event || Visit != Offer.Visit || Save.Phase == ERunPhase::Defeat
                || Save.Phase == ERunPhase::Complete || !Owners(Save, Offer, true)) return true;
            return GetRemaining(State, *Event, Offer.CharacterId, Visit, Offer.PartnerId) < 1;
        });
    }

    bool Validate(const URunSaveGame& Save, TSet<FGuid>& Requests)
    {
        const auto& State = Save.TargetRun.TownEncounter;
        TSet<FGuid> Accepted;
        TSet<TTuple<int32, FName, FGuid>> Pending;
        for (const auto& Consent : State.PairConsents)
        {
            const auto& Offer = Consent.Proposal;
            const auto* Event = Find(Offer.EncounterId);
            if (!State.bPerCharacter || !Event || !Event->bPairTarget
                || !Event->FindOption(Offer.OptionId) || !Offer.RequestId.IsValid() || Requests.Contains(Offer.RequestId)
                || Offer.bWithdrawPair || Offer.PairOfferId.IsValid() || !Owners(Save, Offer, !Consent.ReplyId.IsValid())
                || !FMath::IsWithinInclusive(Offer.Visit, 1, RunTownServices::VisitNumber(Save.CompletedNodes.Num()))) return false;
            const auto* Town = RunTownLayout::SelectTown(Save.TargetRun, 2 * (Offer.Visit - 1));
            if (!Town || !Event->TownTags.HasTagExact(Town->TownTag)) return false;
            Requests.Add(Offer.RequestId);
            if (Consent.bWithdrawn)
            {
                if (!Consent.ReplyId.IsValid() || Requests.Contains(Consent.ReplyId)) return false;
                Requests.Add(Consent.ReplyId);
            }
            else if (Consent.ReplyId.IsValid())
            {
                const auto* Record = State.Records.FindByPredicate([&](const auto& Entry) { return Entry.Request.RequestId == Consent.ReplyId; });
                if (!Record || Record->Request.PairOfferId != Offer.RequestId
                    || !Matches(Offer, Record->Request) || Accepted.Contains(Consent.ReplyId)) return false;
                Accepted.Add(Consent.ReplyId);
            }
            else
            {
                const auto Key = MakeTuple(Offer.Visit, Offer.EncounterId, Offer.CharacterId);
                if (Pending.Contains(Key) || Offer.Visit != RunTownServices::VisitNumber(Save.CompletedNodes.Num())
                    || Offer.ExpectedUses != GetUses(State, *Event, Offer.CharacterId, Offer.Visit, Offer.PartnerId)
                    || GetRemaining(State, *Event, Offer.CharacterId, Offer.Visit, Offer.PartnerId) <= 0) return false;
                Pending.Add(Key);
            }
        }
        for (const auto& Record : State.Records)
        {
            const auto& Request = Record.Request;
            const auto* Event = Find(Request.EncounterId);
            const bool bPair = Event && Event->bPairTarget && State.bPerCharacter;
            if (Request.bWithdrawPair || Request.PairOfferId.IsValid() != bPair) return false;
            if (!bPair) continue;
            if (!Accepted.Contains(Request.RequestId) || Request.OptionId != Record.OptionId
                || !Owners(Save, Request, false)
                || GetUses(State, *Event, Request.CharacterId, Request.Visit, Request.PartnerId) > Event->Uses) return false;
            if (Event->StoryId.IsNone())
            {
                const auto* A = Person(Save, Request.CharacterId);
                const auto* B = Person(Save, Request.PartnerId);
                const auto* Option = Event->FindOption(Record.OptionId);
                if (!Option || A->TownGrowth.Bond != Request.Visit || B->TownGrowth.Bond != Request.Visit
                    || !A->TownGrowth.Effects.HasTagExact(Option->Effect) || !B->TownGrowth.Effects.HasTagExact(Option->Effect)) return false;
            }
        }
        return true;
    }

    void FillView(FRunTownEncounterView& View, const FRunTownEncounterState& State, const FEncounter& Event,
        const FRunPartyMember& Owner, TConstArrayView<FRunPartyMember> Party, TConstArrayView<FRunAccountId> Humans, int32 Visit)
    {
        if (!State.bPerCharacter || !Event.bPairTarget || !Humans.Contains(Owner.OwnerAccountId)) return;
        View.Remaining = 0;
        for (const auto& Partner : Party)
        {
            if (!Humans.Contains(Partner.OwnerAccountId) || Owner.OwnerAccountId == Partner.OwnerAccountId
                || !CanPair(Event, Owner, Partner)) continue;
            auto& Row = View.Pairs.AddDefaulted_GetRef();
            Row.PartnerId = Partner.CharacterId;
            Row.Uses = GetUses(State, Event, Owner.CharacterId, Visit, Partner.CharacterId);
            Row.Remaining = GetRemaining(State, Event, Owner.CharacterId, Visit, Partner.CharacterId);
            View.Remaining = FMath::Max(View.Remaining, Row.Remaining);
            for (const auto& Consent : State.PairConsents)
            {
                const auto& Offer = Consent.Proposal;
                if (Consent.ReplyId.IsValid() || Offer.EncounterId != Event.Id || Offer.Visit != Visit
                    || !Same(Owner.CharacterId, Partner.CharacterId, Offer.CharacterId, Offer.PartnerId)) continue;
                Row.OfferId = Offer.RequestId;
                Row.OfferedOption = Offer.OptionId;
                Row.bIncoming = Offer.PartnerId == Owner.CharacterId;
            }
        }
    }
}
