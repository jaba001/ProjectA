#include "Game/Run/RunNoonDuel.h"

#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/GameplayTagCandidateSelection.h"
#include "Types/ProjectACsv.h"

namespace RunNoonDuel
{
    TConstArrayView<FMove> Moves()
    {
        static const auto Draw = FGameplayTag::RequestGameplayTag(TEXT("Town.Duel.Draw"));
        static const auto Cover = FGameplayTag::RequestGameplayTag(TEXT("Town.Duel.Cover"));
        static const auto Aim = FGameplayTag::RequestGameplayTag(TEXT("Town.Duel.Aim"));
        static const TArray<FMove> All =
        {
            {Draw, Aim, FText::FromString(TEXT("선공")), FText::FromString(TEXT("조준하기 전에 공격합니다. 엄폐에 막힙니다."))},
            {Cover, Draw, FText::FromString(TEXT("엄폐")), FText::FromString(TEXT("선공을 피합니다. 조준할 틈을 줍니다."))},
            {Aim, Cover, FText::FromString(TEXT("조준")), FText::FromString(TEXT("엄폐의 빈틈을 노립니다. 선공에 당합니다."))}
        };
        return All;
    }

    const FMove* FindMove(FGameplayTag Tag)
    {
        return Moves().FindByPredicate([Tag](const FMove& Move) { return Move.Tag == Tag; });
    }

    static bool ReadPosters(TArray<FPoster>& Result)
    {
        FString Text;
        if (!ProjectACsv::LoadDataCatalog(TEXT("NOON_DUELS.csv"), Text)) return false;
        const TCHAR* Header[] = {TEXT("수배 대상"), TEXT("이름"), TEXT("선호 행동"), TEXT("HP 배율"), TEXT("현상금")};
        FCsvParser Parser(MoveTemp(Text));
        const auto& Rows = Parser.GetRows();
        if (!ProjectACsv::HasExactHeader(Rows, Header) || Rows.Num() != 4) return false;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const auto& Row = Rows[Index];
            if (Row.Num() != static_cast<int32>(UE_ARRAY_COUNT(Header))) return false;
            FPoster Poster;
            Poster.Monster = FName(Row[0]);
            Poster.Name = FText::FromString(Row[1]);
            Poster.Preferred = FGameplayTag::RequestGameplayTag(FName(Row[2]), false);
            if (!FindMove(Poster.Preferred) || Poster.Name.IsEmpty() || Poster.Monster.IsNone()
                || !ProjectACsv::ParseUnsignedFloat(Row[3], Poster.Health) || Poster.Health <= 0.f
                || !ProjectACsv::ParseUnsignedInt(Row[4], Poster.Gold) || Poster.Gold <= 0
                || Result.ContainsByPredicate([&](const FPoster& Entry) { return Entry.Monster == Poster.Monster; })) return false;
            Result.Add(MoveTemp(Poster));
        }
        return true;
    }

    TConstArrayView<FPoster> Posters()
    {
        static const auto Table = []()
        {
            TArray<FPoster> Result;
            if (!ReadPosters(Result))
            {
                UE_LOG(LogProjectA, Error, TEXT("정오의 결투 수배서를 확인하세요."));
                Result.Reset();
            }
            return Result;
        }();
        return Table;
    }

    static const FPoster* FindPoster(FName Monster)
    {
        return Posters().FindByPredicate([Monster](const auto& Entry) { return Entry.Monster == Monster; });
    }

    static const FRunNoonDuel* Pending(const FRunTargetState& State, int32 Index)
    {
        return State.TownEncounter.Duels.FindByPredicate([Index](const auto& Duel) { return Duel.Index == Index && !Duel.bResolved; });
    }

    FGuid Participant(const FRunTargetState& State, int32 Index)
    {
        const auto* Duel = Pending(State, Index);
        return Duel ? Duel->Character : FGuid();
    }

    // The enemy draw uses only the visit and poster, never the player's move or the network request.
    // 상대의 첫 수는 방문과 수배서로만 정하며 플레이어의 선택이나 네트워크 요청과 무관합니다.
    static FGameplayTag Reply(const FRunTargetState& State, int32 Index, const FPoster& Poster)
    {
        const uint32 Seed = HashCombine(GetTypeHash(State.EncounterSeed), HashCombine(GetTypeHash(Index), GetTypeHash(Poster.Monster.ToString())));
        FRandomStream Random(static_cast<int32>(Seed));
        TArray<FGameplayTagWeightedCandidate> Candidates;
        for (const auto& Move : Moves())
        {
            auto& Entry = Candidates.AddDefaulted_GetRef();
            Entry.Tags.AddTag(Move.Tag);
            Entry.BaseWeight = Move.Tag == Poster.Preferred ? 2.f : 1.f;
        }
        TArray<int32> Picks;
        if (!GameplayTagCandidateSelection::Select(Candidates, {}, 1, false, Random, Picks) || Picks.Num() != 1) return {};
        return Moves()[Picks[0]].Tag;
    }

    float Delay(const FRunTargetState& State, int32 Index, bool bEnemy)
    {
        const auto* Duel = Pending(State, Index);
        if (!Duel) return 0.f;
        const auto* Other = FindMove(bEnemy ? Duel->Opening : Duel->Reply);
        return Other && Other->Beats == (bEnemy ? Duel->Reply : Duel->Opening) ? 1.f : 0.f;
    }

    FText Reveal(const FRunTargetState& State, int32 Index)
    {
        const auto* Duel = Pending(State, Index);
        if (!Duel) return {};
        const auto* Player = FindMove(Duel->Opening);
        const auto* Enemy = FindMove(Duel->Reply);
        const auto* Poster = FindPoster(Duel->Wanted);
        if (!Player || !Enemy || !Poster) return {};
        const TCHAR* Outcome = Player == Enemy ? TEXT("동시 시작") : Player->Beats == Enemy->Tag ? TEXT("상대 1초 지연") : TEXT("내 충전 1초 지연");
        return FText::Format(FText::FromString(TEXT("나 {0} · {1} {2} · {3}")), Player->Name, Poster->Name, Enemy->Name, FText::FromString(Outcome));
    }

    bool Build(const FRunTargetState& State, int32 Index, TArray<FRunMonsterDefinition>& Roster)
    {
        const auto* Duel = Pending(State, Index);
        const auto* Poster = Duel ? FindPoster(Duel->Wanted) : nullptr;
        if (!Poster) return false;
        const auto& Design = State.LevelDesign;
        const int32 Stage = State.GetGroupIndex(Index);
        const auto* Source = Design.Catalog.FindByPredicate([Poster](const auto& Entry) { return Entry.MonsterId == Poster->Monster; });
        const auto* Scale = RunLevelDesign::FindSquadScale(Design, Stage, 0);
        if (!Source || !Scale || !Design.Rules.IsValidIndex(Stage)) return false;
        Roster = {*Source};
        Roster[0].MaxHP = FMath::RoundToFloat(Scale->TotalHP * Poster->Health);
        Roster[0].Speed *= Design.Rules[Stage].SpeedScale;
        return true;
    }

    bool Start(URunSaveGame& Save, const FRunPartyMember& Member, const FRunTownEncounterCommand& Request, FText& Error)
    {
        Error = FText::FromString(TEXT("정오의 결투는 퀘스트 전 파티당 한 번입니다. 수배서와 첫 수를 확인하세요."));
        const int32 Index = Save.CompletedNodes.Num();
        auto& Events = Save.TargetRun.TownEncounter;
        if (Index % 2 != 0 || Request.CharacterId != Member.CharacterId || Request.TargetId != Member.CharacterId
            || Request.EquipmentRevision != INDEX_NONE || !Request.Materials.IsEmpty() || Request.WorkshopId.IsValid()
            || Request.ExpectedUses || Request.Wager || Save.QuestVote.Decision.IsValid() || Events.Crate.bMimicPending
            || Events.Duels.ContainsByPredicate([Index](const auto& Duel) { return Duel.Index == Index; })) return false;
        for (const auto& Poster : Posters())
        {
            for (const auto& Move : Moves())
            {
                if (Request.OptionId != Poster.Choice(Move.Tag)) continue;
                auto& Duel = Events.Duels.AddDefaulted_GetRef();
                Duel.Character = Request.CharacterId;
                Duel.Index = Index;
                Duel.Wanted = Poster.Monster;
                Duel.Opening = Move.Tag;
                Duel.Reply = Reply(Save.TargetRun, Index, Poster);
                TArray<FRunMonsterDefinition> Roster;
                if (!Duel.Reply.IsValid() || !Build(Save.TargetRun, Index, Roster) || !Roster[0].CheckContent(Error)) return false;
                Save.QuestVote = FRunQuestVoteState();
                auto& Record = Events.Records.AddDefaulted_GetRef();
                Record.Request = Request;
                Record.OptionId = Request.OptionId;
                Record.Item = Reveal(Save.TargetRun, Index);
                RunChoiceLog::Add(Save, ERunChoiceKind::Service, Request.EncounterId, Member.CharacterId, Request.OptionId, {Duel.Reply.GetTagName()});
                Error = FText::GetEmpty();
                return true;
            }
        }
        return false;
    }

    static bool Matches(const FRunTownEncounterRecord& Record, int32 Index)
    {
        return Record.Request.EncounterId == TEXT("Outlaw_Duel") && Record.Request.Visit == Index / 2 + 1;
    }

    bool Resolve(URunSaveGame& Save, bool bWin, FText& Error)
    {
        auto& Events = Save.TargetRun.TownEncounter;
        const int32 Index = Save.CompletedNodes.Num();
        auto* Duel = Events.Duels.FindByPredicate([Index](const auto& Entry) { return Entry.Index == Index && !Entry.bResolved; });
        auto* Record = Events.Records.FindByPredicate([Index](const auto& Entry) { return Matches(Entry, Index); });
        if (!Duel || !Record) return false;
        auto* Member = Save.Party.FindByPredicate([&](const auto& Entry) { return Entry.CharacterId == Duel->Character && Entry.bCreated; });
        const auto* Poster = FindPoster(Duel->Wanted);
        if (!Member || !Poster || Member->Gold > MAX_int32 - Poster->Gold) return false;
        Duel->bResolved = true;
        Duel->bVictory = bWin;
        Record->Gold = bWin ? Poster->Gold : 0;
        Member->Gold += Record->Gold;
        const FText Outcome = bWin ? FText::Format(FText::FromString(TEXT("승리 · 현상금 {0}G")), FText::AsNumber(Record->Gold)) : FText::FromString(TEXT("패배 · 목숨 유지"));
        Record->Item = FText::Format(FText::FromString(TEXT("{0}\n{1}")), Record->Item, Outcome);
        RunChoiceLog::Add(Save, ERunChoiceKind::Combat, Record->Request.EncounterId, Member->CharacterId, Duel->Wanted, {}, Record->Gold, bWin ? TEXT("Victory") : TEXT("Defeat"));
        Error = FText::GetEmpty();
        return true;
    }

    bool Validate(const URunSaveGame& Save)
    {
        const auto& Events = Save.TargetRun.TownEncounter;
        int32 Count = 0;
        for (const auto& Record : Events.Records) if (Record.Request.EncounterId == TEXT("Outlaw_Duel")) ++Count;
        if (Count != Events.Duels.Num()) return false;
        int32 Prev = INDEX_NONE;
        for (const auto& Duel : Events.Duels)
        {
            if (Duel.Index <= Prev || Duel.Index % 2 || Duel.Index > Save.CompletedNodes.Num()
                || (!Duel.bResolved && (Duel.Index != Save.CompletedNodes.Num() || Events.Crate.bMimicPending || Duel.bVictory))) return false;
            Prev = Duel.Index;
            const auto* Town = RunTownLayout::SelectTown(Save.TargetRun, Duel.Index);
            const auto* Poster = FindPoster(Duel.Wanted);
            const auto* Record = Events.Records.FindByPredicate([&](const auto& Entry) { return Matches(Entry, Duel.Index); });
            if (!Town || Town->TownTag != FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Outlaw"))
                || !Record || !Poster || !FindMove(Duel.Opening) || !FindMove(Duel.Reply)
                || Duel.Reply != Reply(Save.TargetRun, Duel.Index, *Poster)
                || Record->Request.CharacterId != Duel.Character || Record->Request.TargetId != Duel.Character
                || Record->Request.OptionId != Poster->Choice(Duel.Opening) || Record->OptionId != Record->Request.OptionId
                || Record->Request.ExpectedUses || Record->Gold != (Duel.bVictory ? Poster->Gold : 0)) return false;
        }
        return true;
    }
}
