#include "Game/Run/ManagedRunTypes.h"

TArray<FManagedTownChoice> FManagedTownChoice::Build(const FManagedRunPreview& Save, const FRunAccountId& Caller, bool bCoop)
{
    TArray<FManagedTownChoice> Choices;
    const auto& Active = Save.Participation.HumanParticipants;
    if (!Active.Contains(Caller) || Save.Phase == ERunPhase::Complete
        || Save.Phase == ERunPhase::Defeat || Active.Num() > 4) return Choices;
    auto Participants = Save.Identity.OriginalParticipants;
    Participants.RemoveAll([&](const FRunParticipantData& Entry) { return !Active.Contains(Entry.AccountId); });
    Participants.Sort([](const FRunParticipantData& A, const FRunParticipantData& B) { return A.JoinOrdinal < B.JoinOrdinal; });
    const int32 Self = Participants.IndexOfByPredicate([&](const FRunParticipantData& Entry) { return Entry.AccountId == Caller; });
    if (Self == INDEX_NONE || Participants.Num() != Active.Num()) return Choices;
    const bool bAllowRoom = bCoop && Save.bTownRun;
    if (bAllowRoom && Self > 0)
    {
        FManagedTownChoice& Join = Choices.AddDefaulted_GetRef();
        Join.bJoin = true;
        Join.Button = TEXT("열린 방에 참가");
        Join.Description = TEXT("먼저 참가한 동료가 같은 PC에서 이 파티의 방을 열면 내 캐릭터로 돌아갑니다.");
    }

    // Only higher original ordinals can accompany this caller as Host. The authority validates the roster again.
    // 본인이 방장인 경우에는 최초 번호가 더 큰 참가자만 함께할 수 있습니다. 확정할 때 서버가 명단을 다시 검증합니다.
    const int32 Additional = bAllowRoom ? Participants.Num() - Self - 1 : 0;
    for (int32 Mask = (1 << Additional) - 1; Mask >= 0; --Mask)
    {
        FManagedTownChoice& Choice = Choices.AddDefaulted_GetRef();
        TArray<FString> Included;
        TArray<FString> Excluded;
        for (int32 Index = 0; Index < Participants.Num(); ++Index)
        {
            const FRunParticipantData& Player = Participants[Index];
            const FString Number = FString::Printf(TEXT("%d번"), Player.JoinOrdinal);
            if (Index == Self || (Index > Self && (Mask & (1 << (Index - Self - 1)))))
            {
                Choice.Humans.Add(Player.AccountId);
                Included.Add(Number);
            }
            else Excluded.Add(Number);
        }
        Choice.bConvertsToAI = !Excluded.IsEmpty();
        Choice.Button = Mask != 0 ? TEXT("협동 방 열기") : TEXT("혼자 이어하기");
        Choice.Description = FString::Printf(TEXT("방장  %d번 (나)\n참가  %s"), Participants[Self].JoinOrdinal, *FString::Join(Included, TEXT(", ")));
        if (Choice.bConvertsToAI)
        {
            Choice.Description += FString::Printf(TEXT("\n\n%s은 이 여정이 끝날 때까지 AI가 맡습니다. 다시 직접 조작할 수 없습니다."), *FString::Join(Excluded, TEXT(", ")));
        }
        else if (Mask != 0) Choice.Description += TEXT("\n모두 입장하면 이어갑니다.");
    }
    return Choices;
}
