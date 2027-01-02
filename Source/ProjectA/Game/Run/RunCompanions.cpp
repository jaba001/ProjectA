#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunRobots.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Unit/UnitBase.h"
#include "Combat/Round/CombatReport.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownContracts.h"
#include "Game/Run/RunDragonTrial.h"
#include "Game/Run/RunNoonDuel.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunEquipmentRules.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace
{
    bool ReadContracts(TMap<FGameplayTag, RunCompanions::FRule>& Rows)
    {
        FString Text;
        if (!ProjectACsv::LoadDataCatalog(TEXT("COMPANIONS.csv"), Text)) return false;
        FCsvParser Parser(MoveTemp(Text));
        const auto& Lines = Parser.GetRows();
        const TCHAR* Header[] = {TEXT("동반자 태그"), TEXT("몬스터 ID"), TEXT("평균 체력 배율"), TEXT("전투 횟수"), TEXT("생존 보상 ID"), TEXT("북 주기"), TEXT("북 지속"), TEXT("속도 증가")};
        if (!ProjectACsv::HasExactHeader(Lines, Header)) return false;
        for (int32 Index = 1; Index < Lines.Num(); ++Index)
        {
            const auto& Line = Lines[Index];
            if (Line.Num() != static_cast<int32>(UE_ARRAY_COUNT(Header))) return false;
            RunCompanions::FRule Rule;
            const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Line[0]), false);
            Rule.Monster = FName(Line[1]);
            Rule.Gift = FName(Line[4]);
            if (!Tag.IsValid() || Rows.Contains(Tag)
                || Rule.Monster.IsNone()
                || !ProjectACsv::ParseUnsignedFloat(Line[2], Rule.HealthScale)
                || !ProjectACsv::ParseUnsignedInt(Line[3], Rule.Fights) || Rule.Fights < 1
                || !ProjectACsv::ParseUnsignedInt(Line[5], Rule.Period)
                || !ProjectACsv::ParseUnsignedInt(Line[6], Rule.Duration)
                || !ProjectACsv::ParseUnsignedInt(Line[7], Rule.Speed)
                || Rule.Duration > Rule.Period
                || (Rule.IsHire() && Rule.HealthScale <= 0.f)) return false;
            Rows.Add(Tag, Rule);
        }
        return !Rows.IsEmpty();
    }
}

FText RunCompanions::Status(const FCombatRoundView& Round, int32 UnitId)
{
    TArray<FString> Lines;
    for (const auto& Entry : Round.Units)
    {
        if (Entry.CompanionOf != UnitId || !Entry.CompanionTag.IsValid()) continue;
        const auto* Robot = RunRobots::Find(Entry.CompanionTag);
        const FString Name = IsValid(Entry.Unit) ? Entry.Unit->RuntimeCharacterName.ToString() : TEXT("동반자");
        const TCHAR* Broken = Robot ? TEXT("부서짐") : TEXT("전투 불능");
        const FString Health = Entry.HP > 0.f ? FString::Printf(TEXT("HP %d"), FMath::CeilToInt(Entry.HP)) : FString(Broken);
        Lines.Add(FString::Printf(TEXT("%s%s %s"), *Name, Entry.bTurned ? TEXT(" · 반역") : TEXT(""), *Health));
    }
    return FText::FromString(FString::Join(Lines, TEXT(" · ")));
}

FText RunCompanions::Status(const FRunTargetState& State, const FRunPartyMember& Member)
{
    const auto& Town = State.TownEncounter;
    const auto& Robot = Town.Robot;
    TArray<FString> Lines;
    if (Robot.Owner == Member.CharacterId)
    {
        if (const auto* Rule = RunRobots::Find(Robot.Body.Role))
        {
            const FString StatusText = Robot.bBroken ? FString(TEXT("부서짐")) : FString::Printf(TEXT("HP %d"), Rule->MaxHP + Robot.Body.BonusHP);
            Lines.Add(Rule->Name.ToString() + TEXT(" ") + StatusText);
        }
    }
    if (Robot.Heart(Member.CharacterId).IsValid()) Lines.Add(TEXT("동력핵 이식"));
    if (Town.Orc.Employer == Member.CharacterId)
    {
        const auto* Contract = Find(Town.Orc.Role);
        const auto* Model = Contract ? Resolve(State, *Contract) : nullptr;
        if (Model && Town.Orc.Active()) Lines.Add(FString::Printf(TEXT("%s %d전"), *Model->DisplayName.ToString(), Contract->Fights - Town.Orc.Fights.Num()));
        else if (Town.Orc.bFallen && !Town.Orc.Nemesis.IsNone()) Lines.Add(TEXT("전우의 복수"));
    }
    if (Town.Crate.OwnerId == Member.CharacterId && Town.Crate.CompanionFights > 0) Lines.Add(FString::Printf(TEXT("봉인 기사 %d전"), Town.Crate.CompanionFights));
    if (Member.TownGrowth.Effects.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Shadow.Obey")))) Lines.Add(TEXT("그림자 복종"));
    if (Member.TownGrowth.Effects.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Shadow.Rebel")))) Lines.Add(TEXT("그림자 반역"));
    return FText::FromString(FString::Join(Lines, TEXT(" · ")));
}

const RunCompanions::FRule* RunCompanions::Find(FGameplayTag Key)
{
    if (!Key.IsValid()) return nullptr;
    static const auto Rules = []()
    {
        TMap<FGameplayTag, FRule> Result;
        if (!ReadContracts(Result))
        {
            UE_LOG(LogProjectA, Error, TEXT("COMPANIONS.csv의 동반자 설정을 확인하세요."));
            Result.Reset();
        }
        return Result;
    }();
    return Rules.Find(Key);
}

const FRunMonsterDefinition* RunCompanions::Resolve(const FRunTargetState& State, const FRule& Rule)
{
    return State.LevelDesign.Catalog.FindByPredicate([&Rule](const auto& Row) { return Row.MonsterId == Rule.Monster; });
}

bool RunCompanions::IsMimic(const FRunTargetState& State, int32 CombatIndex)
{
    const auto& Box = State.TownEncounter.Crate;
    return Box.bMimicPending && CombatIndex == Box.MimicIndex;
}

bool RunCompanions::IsTrial(const FRunTargetState& State, int32 CombatIndex)
{
    return IsMimic(State, CombatIndex) || RunDragonTrial::IsTrial(State, CombatIndex)
        || RunNoonDuel::Participant(State, CombatIndex).IsValid();
}

bool RunCompanions::BuildTrial(const FRunTargetState& State, int32 CombatIndex, TArray<FRunMonsterDefinition>& Roster)
{
    if (RunNoonDuel::Participant(State, CombatIndex).IsValid()) return RunNoonDuel::Build(State, CombatIndex, Roster);
    if (!IsMimic(State, CombatIndex)) return RunDragonTrial::Build(State, CombatIndex, Roster);
    const auto* Role = Find(State.TownEncounter.Crate.Contents);
    const auto* Monster = Role ? Resolve(State, *Role) : nullptr;
    if (!Monster) return false;
    Roster = {*Monster};
    Roster[0].DisplayName = FText::FromString(TEXT("미믹"));
    return true;
}

bool RunCompanions::ResolveTrial(URunSaveGame& Save, bool bWin, FText& Error)
{
    if (IsMimic(Save.TargetRun, Save.CompletedNodes.Num()))
    {
        if (!RunTownContracts::ResolveMimic(Save, bWin, Error)) return false;
    }
    else if (RunNoonDuel::Participant(Save.TargetRun, Save.CompletedNodes.Num()).IsValid())
    {
        if (!RunNoonDuel::Resolve(Save, bWin, Error)) return false;
    }
    else if (!RunDragonTrial::IsTrial(Save.TargetRun, Save.CompletedNodes.Num()) || !RunDragonTrial::Resolve(Save, bWin, Error)) return false;
    const auto* Catalog = Cast<UPartyDefinitionDataAsset>(Save.Catalog.TryLoad());
    if (!Catalog) return false;
    for (FRunPartyMember& Member : Save.Party)
    {
        if (!Member.bCreated) continue;
        FProfessionDefinition Profession;
        if (!URunStateSubsystem::ResolveProfessionAt(*Catalog, Save.TargetRun, Save.CompletedNodes.Num(), Member, Profession, Error)) return false;
        Member.CurrentHP = RunTownEffects::RecoveryLimit(Member, Profession.MaxHP);
        if (Member.CurrentMP >= 0.f) Member.CurrentMP = static_cast<float>(Profession.MaxMP);
        RunEquipmentRules::RefillQuivers(Member);
    }
    return true;
}

bool RunCompanions::Validate(const URunSaveGame& Save)
{
    const auto& State = Save.TargetRun.TownEncounter;
    const auto& Hire = State.Orc;
    const auto& Box = State.Crate;
    const FRule* Role = Find(Box.Contents);
    if (Role && !Role->IsHire()
        && Box.OpenedVisit > 0)
    {
        const int32 FirstIndex = 2 * (Box.OpenedVisit - 1);
        if (Box.MimicIndex < FirstIndex || Box.MimicIndex % 2 != 0 || Box.MimicIndex > Save.CompletedNodes.Num() + 1) return false;
        if (Box.Contents.MatchesTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Crate.Companion"))))
        {
            if (Box.MimicIndex > FirstIndex + 2) return false;
            int32 Remaining = Role->Fights;
            for (int32 Index = Box.MimicIndex; Index < Save.CompletedNodes.Num() && Remaining > 0; Index += 2)
            {
                if (!RunPveDifficulty::IsSkipped(Save.TargetRun, Index / 2) && Save.TargetRun.Gladiators.CombatIndex != Index) --Remaining;
            }
            if (Box.CompanionFights != Remaining) return false;
        }
        else if (Box.bMimicPending && Box.MimicIndex < Save.CompletedNodes.Num()) return false;
    }
    else if (Box.MimicIndex != INDEX_NONE) return false;
    bool bConfirmed = false;
    for (const auto& Record : State.Records)
    {
        const auto* Event = RunTownEncounters::Find(Record.Request.EncounterId);
        if (!Event || !Event->Options.ContainsByPredicate([](const auto& Row) { return Row.Companion.IsValid(); })) continue;
        const auto* Option = Event->FindOption(Record.OptionId);
        if (bConfirmed || !Option || Option->Companion != Hire.Role
            || Record.Request.CharacterId != Hire.Employer
            || !Record.Request.RequestId.IsValid() || Record.Request.ExpectedUses != 0
            || Record.OptionId != Record.Request.OptionId || Record.Gold != Option->Gold
            || Record.Request.Visit != RunTownServices::VisitNumber(Hire.FirstCombat)) return false;
        bConfirmed = true;
    }
    if (!bConfirmed)
    {
        const FRunOrcHire Empty;
        return FRunOrcHire::StaticStruct()->CompareScriptStruct(&Empty, &Hire, 0);
    }
    const FRule* Rule = Find(Hire.Role);
    const auto& Target = Save.TargetRun;
    if (!Rule || !Rule->IsHire() || !Resolve(Target, *Rule)
        || !Hire.Employer.IsValid()
        || !Save.Party.ContainsByPredicate([&](const auto& Row) { return Row.bCreated && Row.CharacterId == Hire.Employer; })
        || Hire.FirstCombat < 0 || Hire.FirstCombat > Save.CompletedNodes.Num()
        || Hire.Fights.Num() > Rule->Fights
        || (Hire.bFallen && Hire.Fights.IsEmpty())
        || (!Hire.bFallen && !Hire.Nemesis.IsNone())
        || Hire.Trophy.IsValid() != (!Hire.bFallen && Hire.Fights.Num() == Rule->Fights)) return false;
    // An actual quest consumes one fight. Skips and PvP consume none.
    // 실제 퀘스트 전투만 한 번씩 차감하며 건너뛰기와 PvP는 제외합니다.
    int32 Count = 0;
    for (int32 Index = Hire.FirstCombat; Index < Save.CompletedNodes.Num() && Count < Rule->Fights; ++Index)
    {
        if (Index % 2 != 0 || RunPveDifficulty::IsSkipped(Target, Index / 2)
            || Target.Gladiators.CombatIndex == Index) continue;
        if (!Hire.Fights.IsValidIndex(Count) || Hire.Fights[Count] != Index) return false;
        if (++Count == Hire.Fights.Num() && Hire.bFallen) break;
    }
    if (Count != Hire.Fights.Num()) return false;
    if (!Hire.Nemesis.IsNone())
    {
        TArray<FRunMonsterDefinition> Monsters;
        TArray<int32> Gold;
        FText Ignored;
        if (!RunPveDifficulty::Resolve(Target, Hire.Fights.Last(), Monsters, Gold, Ignored)
            || !Monsters.ContainsByPredicate([&](const auto& Row) { return Row.MonsterId == Hire.Nemesis; })) return false;
    }
    return true;
}

bool RunCompanions::Settle(URunSaveGame& Save, const FCombatReport* Report, FText& Error)
{
    const int32 Index = Save.CompletedNodes.Num();
    auto& State = Save.TargetRun.TownEncounter;
    if (!Save.TargetRun.IsTownRun() || Index % 2 != 0
        || Save.TargetRun.Gladiators.IsOpen(Index) || IsTrial(Save.TargetRun, Index)) return true;
    if (State.Crate.CompanionFights > 0)
    {
        if (!Report || !Report->bFreedCompanion)
        {
            Error = FText::FromString(TEXT("봉인된 동료의 참가 기록이 없습니다."));
            return false;
        }
        --State.Crate.CompanionFights;
    }
    auto& Hire = State.Orc;
    if (!Hire.Active() || Hire.Fights.Contains(Index)) return true;
    const auto* Rule = Find(Hire.Role);
    FRunPartyMember* Member = Save.Party.FindByPredicate([&](const auto& Row) { return Row.CharacterId == Hire.Employer; });
    if (!Member || !Rule || !Report || Report->Mercenary != Hire.Role)
    {
        Error = FText::FromString(TEXT("고용한 용병과 전투 참가 기록이 일치하지 않습니다."));
        return false;
    }
    if (Report->bMercenaryFell)
    {
        Hire.bFallen = true;
        Hire.Nemesis = Report->MercenaryKiller;
    }
    else if (Hire.Fights.Num() + 1 == Rule->Fights)
    {
        const auto* Gift = Save.ItemShopState.Catalog.FindByPredicate([&](const auto& Row) { return Row.ItemId == Rule->Gift; });
        FRandomStream Seed(HashCombine(GetTypeHash(Hire.Employer), GetTypeHash(Save.CurrentNode)));
        FRunItemDefinition Item;
        if (!Gift || Member->Equipment.Revision == MAX_int32
            || !RunWeaponSkillRules::Generate(*Gift, Save.WeaponSkillRules, Seed, Item, Error))
        {
            Error = FText::FromString(TEXT("전우의 증표를 지급할 장비를 확인하세요."));
            return false;
        }
        Hire.Trophy = Item.ItemInstanceId;
        ++Member->Equipment.Revision;
        Member->Items.Add(MoveTemp(Item));
    }
    Hire.Fights.Add(Index);
    return true;
}
