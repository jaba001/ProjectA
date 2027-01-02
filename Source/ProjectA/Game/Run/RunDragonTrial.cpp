#include "Game/Run/RunDragonTrial.h"

#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWorkshop.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace RunDragonTrial
{
    static bool Read(TArray<FRule>& Rules)
    {
        FString Text;
        if (!ProjectACsv::LoadDataCatalog(TEXT("DRAGON_TRIALS.csv"), Text)) return false;
        const TCHAR* Header[] = {TEXT("몬스터 ID"), TEXT("이름"), TEXT("전용 장비 태그"), TEXT("적중 상태"), TEXT("상태량"), TEXT("추가 방어도"), TEXT("추가 힘"), TEXT("위험")};
        FCsvParser Parser(MoveTemp(Text));
        const auto& Rows = Parser.GetRows();
        if (!ProjectACsv::HasExactHeader(Rows, Header) || Rows.Num() != 4) return false;
        const auto Root = FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Trial"));
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const auto& Row = Rows[Index];
            if (Row.Num() != static_cast<int32>(UE_ARRAY_COUNT(Header))) return false;
            FRule Rule;
            Rule.Monster = FName(Row[0]);
            Rule.Name = FText::FromString(Row[1]);
            Rule.Trophy = FGameplayTag::RequestGameplayTag(FName(Row[2]), false);
            if (*Row[3]) Rule.Status = FGameplayTag::RequestGameplayTag(FName(Row[3]), false);
            Rule.Danger = FText::FromString(Row[7]);
            if (Rule.Monster.IsNone() || Rule.Name.IsEmpty() || Rule.Danger.IsEmpty()
                || !Rule.Trophy.MatchesTag(Root) || Rule.Trophy == Root
                || !ProjectACsv::ParseUnsignedInt(Row[4], Rule.Amount) || (*Row[3] && !Rule.Status.IsValid())
                || Rule.Status.IsValid() != (Rule.Amount > 0)
                || !ProjectACsv::ParseUnsignedFloat(Row[5], Rule.ArmorBonus) || !ProjectACsv::ParseUnsignedFloat(Row[6], Rule.StrengthBonus)
                || Rules.ContainsByPredicate([&](const auto& Other) { return Other.Monster == Rule.Monster || Other.Trophy == Rule.Trophy; })) return false;
            Rules.Add(MoveTemp(Rule));
        }
        return true;
    }

    TConstArrayView<FRule> Choices()
    {
        static const auto Rules = []()
        {
            TArray<FRule> Result;
            if (!Read(Result))
            {
                UE_LOG(LogProjectA, Error, TEXT("용의 시련 표를 읽지 못했습니다."));
                Result.Reset();
            }
            return Result;
        }();
        return Rules;
    }

    const FRunItemDefinition* Reward(TConstArrayView<FRunItemDefinition> Items, FGameplayTag Trophy)
    {
        if (!Trophy.IsValid()) return nullptr;
        return Items.FindByPredicate([Trophy](const auto& Item) { return Item.Tags.HasTagExact(Trophy) && RunWorkshop::Rank(Item) == 4; });
    }

    static const FRunDragonTrial* Pending(const FRunTargetState& State, int32 Index)
    {
        return State.TownEncounter.DragonTrials.FindByPredicate([Index](const auto& Entry) { return Entry.CombatIndex == Index && !Entry.bResolved; });
    }

    static const FRule* Find(const FRunDragonTrial& Trial)
    {
        return Choices().FindByPredicate([&](const auto& Entry) { return Entry.Trophy == Trial.Trophy; });
    }

    bool IsTrial(const FRunTargetState& State, int32 Index)
    {
        return Pending(State, Index) != nullptr;
    }

    bool Build(const FRunTargetState& State, int32 Index, TArray<FRunMonsterDefinition>& Roster)
    {
        const auto* Trial = Pending(State, Index);
        const auto* Rule = Trial ? Find(*Trial) : nullptr;
        if (!Rule) return false;
        const int32 Stage = State.GetGroupIndex(Index);
        const auto& Design = State.LevelDesign;
        const auto* Scale = RunLevelDesign::FindSquadScale(Design, Stage, 2);
        const auto* Source = Design.Catalog.FindByPredicate([Rule](const auto& Monster) { return Monster.MonsterId == Rule->Monster; });
        if (!Source || !Scale || !Design.Rules.IsValidIndex(Stage)) return false;
        Roster.Reset(1);
        auto& Dragon = Roster.Add_GetRef(*Source);
        Dragon.MaxHP = FMath::RoundToFloat(Scale->TotalHP * 1.5f);
        Dragon.Speed *= Design.Rules[Stage].SpeedScale;
        Dragon.Armor += Rule->ArmorBonus;
        Dragon.Strength += Rule->StrengthBonus;
        return true;
    }

    float DamageScale(const FRunTargetState& State, int32 Index)
    {
        const auto* Trial = Pending(State, Index);
        return Trial && Trial->bOath ? 1.25f : 1.f;
    }

    void AddStatuses(const FRunTargetState& State, int32 Index, TArray<FRunTownEnemyStatus>& Statuses)
    {
        const auto* Trial = Pending(State, Index);
        const auto* Rule = Trial ? Find(*Trial) : nullptr;
        if (!Rule || !Rule->Status.IsValid()) return;
        auto& Entry = Statuses.AddDefaulted_GetRef();
        Entry.StatusTag = Rule->Status;
        Entry.Value = Rule->Amount;
    }

    bool Start(URunSaveGame& Save, const FRunPartyMember& Host, const FRunTownEncounterCommand& Command, FText& Error)
    {
        Error = FText::FromString(TEXT("현재 호스트가 퀘스트를 받기 전에 한 번 도전할 수 있습니다."));
        const int32 Index = Save.CompletedNodes.Num();
        auto& State = Save.TargetRun.TownEncounter;
        if (Index % 2 != 0 || Host.OwnerAccountId != Save.Identity.HostAccountId
            || Command.CharacterId != Host.CharacterId || Command.TargetId != Host.CharacterId
            || !Command.Materials.IsEmpty() || Command.EquipmentRevision != INDEX_NONE || Command.WorkshopId.IsValid()
            || Command.Wager || Command.ExpectedUses || Save.QuestVote.Decision.IsValid()
            || State.Crate.bMimicPending || State.DragonTrials.ContainsByPredicate([Index](const auto& Entry) { return Entry.CombatIndex == Index; })) return false;
        const auto* Rule = Choices().FindByPredicate([&](const auto& Entry) { return Entry.Option(false) == Command.OptionId || Entry.Option(true) == Command.OptionId; });
        const auto* Prize = Rule ? Reward(Save.ItemShopState.Catalog, Rule->Trophy) : nullptr;
        if (!Prize || !RunWeaponSkillRules::CanGenerate(*Prize, Save.WeaponSkillRules)) return false;
        auto& Trial = State.DragonTrials.AddDefaulted_GetRef();
        Trial.CombatIndex = Index;
        Trial.Trophy = Rule->Trophy;
        Trial.bOath = Rule->Option(true) == Command.OptionId;
        TArray<FRunMonsterDefinition> Roster;
        if (!Build(Save.TargetRun, Index, Roster) || !Roster[0].CheckContent(Error)) return false;
        Save.QuestVote = FRunQuestVoteState();
        auto& Record = State.Records.AddDefaulted_GetRef();
        Record.Request = Command;
        Record.OptionId = Command.OptionId;
        Record.Item = FText::Format(FText::FromString(Trial.bOath ? TEXT("{0} · 서약 확정 · 게시판에서 도전") : TEXT("{0} · 게시판에서 도전")), Rule->Name);
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Command.EncounterId, Host.CharacterId, Command.OptionId);
        Error = FText::GetEmpty();
        return true;
    }

    static bool IsReceipt(const FRunTownEncounterRecord& Record, int32 Index)
    {
        return Record.Request.EncounterId == TEXT("Dragon_Trial") && Record.Request.Visit == Index / 2 + 1;
    }

    bool Resolve(URunSaveGame& Save, bool bWin, FText& Error)
    {
        auto& State = Save.TargetRun.TownEncounter;
        const int32 Index = Save.CompletedNodes.Num();
        auto* Trial = State.DragonTrials.FindByPredicate([Index](const auto& Entry) { return Entry.CombatIndex == Index && !Entry.bResolved; });
        auto* Receipt = State.Records.FindByPredicate([Index](const auto& Record) { return IsReceipt(Record, Index); });
        if (!Trial || !Receipt) return false;
        Trial->bResolved = true;
        Trial->bVictory = bWin;
        Receipt->Item = FText::FromString(TEXT("시련 패배 · 목숨을 잃지 않고 마을로 돌아왔습니다."));
        if (!bWin) return true;

        const auto* Prize = Reward(Save.ItemShopState.Catalog, Trial->Trophy);
        if (!Prize) return false;
        const int32 Bonus = Trial->bOath ? 3 : 0;
        const bool bRoster = !Save.Participation.HumanParticipants.IsEmpty();
        FRunControlModes Modes;
        if (bRoster && !URunParticipationLibrary::ResolveControlModes(Save.Participation, Save.Identity, Save.Party, Modes, Error)) return false;
        for (auto& Member : Save.Party)
        {
            if (!Member.bCreated || !Member.bHasSkillLoadout || !Member.CharacterId.IsValid()) continue;
            const auto* Mode = Modes.Find(Member.CharacterId);
            if (bRoster ? !Mode || *Mode != EPartyControlMode::Human : Save.Identity.HasSingleLocalParticipant() && !Member.bPlayerControlled) continue;
            if (Member.Gold > MAX_int32 - Bonus || Member.Equipment.Revision == MAX_int32) return false;
            FRunItemDefinition Copy;
            FRandomStream Random(static_cast<int32>(HashCombine(GetTypeHash(Receipt->Request.RequestId), GetTypeHash(Member.CharacterId))));
            if (!RunWeaponSkillRules::Generate(*Prize, Save.WeaponSkillRules, Random, Copy, Error)) return false;
            Copy.ItemInstanceId = FGuid::Combine(Receipt->Request.RequestId, Member.CharacterId);
            Member.Items.Add(MoveTemp(Copy));
            ++Member.Equipment.Revision;
            Member.Gold += Bonus;
            Trial->Winners.Add(Member.CharacterId);
            RunChoiceLog::Add(Save, ERunChoiceKind::Service, Receipt->Request.EncounterId, Member.CharacterId, Prize->ItemId, {}, Bonus);
        }
        Receipt->Gold = Bonus;
        Receipt->Item = FText::Format(FText::FromString(Trial->bOath ? TEXT("시련 승리 · {0} 및 3G 획득") : TEXT("시련 승리 · {0} 획득")), Prize->DisplayName);
        return !Trial->Winners.IsEmpty();
    }

    bool Validate(const URunSaveGame& Save)
    {
        const auto& State = Save.TargetRun.TownEncounter;
        int32 Records = 0;
        for (const auto& Record : State.Records) if (Record.Request.EncounterId == TEXT("Dragon_Trial")) ++Records;
        if (Records != State.DragonTrials.Num()) return false;
        int32 Prev = INDEX_NONE;
        for (const auto& Trial : State.DragonTrials)
        {
            const int32 Index = Trial.CombatIndex;
            if (Index <= Prev || Index % 2 || Index > Save.CompletedNodes.Num()
                || (!Trial.bResolved && (Index != Save.CompletedNodes.Num() || State.Crate.bMimicPending || Trial.bVictory))) return false;
            Prev = Index;
            const auto* Rule = Find(Trial);
            const auto* Place = RunTownLayout::SelectTown(Save.TargetRun, Index);
            const auto* Record = State.Records.FindByPredicate([Index](const auto& Entry) { return IsReceipt(Entry, Index); });
            if (!Rule || !Place || Place->TownTag != FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.DragonBones"))
                || !Record || Record->Request.ExpectedUses || Record->Request.CharacterId != Record->Request.TargetId
                || Record->OptionId != Rule->Option(Trial.bOath) || Record->OptionId != Record->Request.OptionId
                || Record->Gold != (Trial.bVictory && Trial.bOath ? 3 : 0)
                || Trial.bVictory != !Trial.Winners.IsEmpty()) return false;
            TSet<FGuid> Unique;
            for (const FGuid& Id : Trial.Winners)
            {
                if (Unique.Contains(Id) || !Save.Party.ContainsByPredicate([Id](const auto& Member) { return Member.bCreated && Member.CharacterId == Id; })) return false;
                Unique.Add(Id);
            }
        }
        return true;
    }
}
