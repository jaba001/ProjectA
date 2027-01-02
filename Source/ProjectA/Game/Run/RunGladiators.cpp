#include "Game/Run/RunGladiators.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownLayout.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace
{
    FGameplayTag ColosseumTag()
    {
        static const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Colosseum"));
        return Tag;
    }

    FGameplayTag SpeciesTag()
    {
        static const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TEXT("Monster.Gladiator"));
        return Tag;
    }

    FRandomStream BoutStream(const FRunTargetState& State, int32 Number, uint32 Salt)
    {
        const uint32 Seed = HashCombine(GetTypeHash(State.EncounterSeed), HashCombine(GetTypeHash(State.Gladiators.CombatIndex), Salt));
        return FRandomStream(static_cast<int32>(HashCombine(Seed, GetTypeHash(Number))));
    }

    int32 Prize(const FRunTargetState& State, int32 Number)
    {
        const int32 Stage = State.GetGroupIndex(State.Gladiators.CombatIndex);
        const int32 Card = FMath::Min(2, Number);
        if (!State.Groups.IsValidIndex(Stage) || !State.PveDifficulty.Rules.IsValidIndex(Card)) return 0;
        TArray<int32> Amounts;
        const FRunPveDifficultyRule& Rule = State.PveDifficulty.Rules[Card];
        if (!RunPveDifficulty::ScaleGold(State.Groups[Stage].GoldChoices, Rule.GoldScale, Amounts) || Amounts.IsEmpty()) return 0;
        return Amounts[BoutStream(State, Number, 0x413cbbeu).RandRange(0, Amounts.Num() - 1)];
    }

    bool Advance(FRunTargetState& Run)
    {
        FRunGladiatorSeries& Series = Run.Gladiators;
        TArray<FName> Order;
        if (!RunGladiators::DrawCycle(Run, 0, Order)) return false;
        const int32 Number = Series.Results.Num();
        if (Number >= Order.Num() && !RunGladiators::DrawCycle(Run, Number / Order.Num(), Order)) return false;
        Series.NextOpponent = Order[Number % Order.Num()];
        return true;
    }
}

bool RunGladiators::DrawCycle(const FRunTargetState& State, int32 Cycle, TArray<FName>& Out)
{
    // Give every species one ticket and choose a look only after the species draw.
    // 종마다 추첨권을 한 장만 주고 종을 정한 뒤 그 안에서 외형을 고릅니다.
    TArray<FGameplayTagWeightedCandidate> Candidates;
    TMap<FGameplayTag, TArray<FName>> Groups;
    const FGameplayTag Root = SpeciesTag();
    for (const FRunMonsterDefinition& Monster : State.LevelDesign.Catalog)
    {
        if (Monster.Weight <= 0.f || !Monster.Tags.HasTag(Root)) continue;
        const FGameplayTagContainer Family = Monster.Tags.Filter(FGameplayTagContainer(Root));
        if (Family.Num() != 1 || Family.First() == Root) return false;
        TArray<FName>& Variants = Groups.FindOrAdd(Family.First());
        if (Variants.IsEmpty())
        {
            FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
            Candidate.Tags = Family;
            Candidate.BaseWeight = 1.f;
        }
        Variants.Add(Monster.MonsterId);
    }
    if (Candidates.IsEmpty()) return false;
    FRandomStream Stream = BoutStream(State, Cycle, 0x4124d23u);
    TArray<int32> Picks;
    const FGameplayTagQuery Eligible = FGameplayTagQuery::MakeQuery_MatchTag(Root);
    if (!GameplayTagCandidateSelection::Select(Candidates, Eligible, Candidates.Num(), false, Stream, Picks)) return false;
    Out.Reset(Picks.Num());
    for (int32 Index : Picks)
    {
        const TArray<FName>& Variants = Groups.FindChecked(Candidates[Index].Tags.First());
        Out.Add(Variants[Stream.RandRange(0, Variants.Num() - 1)]);
    }
    return !Out.IsEmpty();
}

bool RunGladiators::Prepare(URunSaveGame& Save, FText& Error)
{
    FRunTargetState& Run = Save.TargetRun;
    const int32 Index = Save.CompletedNodes.Num();
    if (Save.Phase != ERunPhase::EncounterChoice || Index % 2 != 0
        || Save.EncounterProgress.TownTag != ColosseumTag() || !Run.LevelDesign.UsesSquads()
        || Run.Gladiators.CombatIndex != INDEX_NONE) return true;
    if (!Run.LevelDesign.Catalog.ContainsByPredicate([](const FRunMonsterDefinition& Monster) { return Monster.Tags.HasTag(SpeciesTag()); })) return true;
    Run.Gladiators.CombatIndex = Index;
    if (Advance(Run)) return true;
    Error = FText::FromString(TEXT("검투사 연전의 상대를 고를 수 없습니다."));
    return false;
}

bool RunGladiators::Allows(const FRunTargetState& State, int32 Index, FGameplayTag Choice)
{
    if (RunCompanions::IsTrial(State, Index)) return Choice == RunPveDifficulty::GetLowTag();
    const FRunGladiatorSeries& Series = State.Gladiators;
    if (!Series.IsOpen(Index)) return true;
    return State.PveDifficulty.Rules.IsValidIndex(Series.Card()) && State.PveDifficulty.Rules[Series.Card()].DifficultyTag == Choice;
}

bool RunGladiators::Record(URunSaveGame& Save, bool bWin, FText& Error)
{
    FRunGladiatorSeries& Series = Save.TargetRun.Gladiators;
    Error = FText::FromString(TEXT("검투사 연전의 경기 결과를 저장할 수 없습니다."));
    if (!Series.IsOpen(Save.CompletedNodes.Num())) return false;
    const int32 Gold = bWin ? Prize(Save.TargetRun, Series.Results.Num()) : 0;
    FRunGladiatorBout& Bout = Series.Results.AddDefaulted_GetRef();
    Bout.Opponent = Series.NextOpponent;
    Bout.Gold = Gold;
    Bout.bDefeat = !bWin;
    Series.bAwaitingReturn = bWin;
    Series.NextOpponent = NAME_None;
    if (!bWin) return true;
    if (Gold <= 0 || !Advance(Save.TargetRun)) return false;
    for (FRunPartyMember& Member : Save.Party)
    {
        if (!Member.bCreated) continue;
        if (Member.Gold > MAX_int32 - Gold) return false;
        Member.Gold += Gold;
        Member.TownGrowth.OpeningPoison = 0;
    }
    return true;
}

bool RunGladiators::Recover(URunSaveGame& Save, FText& Error)
{
    FRunGladiatorSeries& Series = Save.TargetRun.Gladiators;
    if (!Series.IsOpen(Save.CompletedNodes.Num()) || !Series.bAwaitingReturn) return true;
    Series.bAwaitingReturn = false;
    const UPartyDefinitionDataAsset* Catalog = Cast<UPartyDefinitionDataAsset>(Save.Catalog.TryLoad());
    if (!Catalog)
    {
        Error = FText::FromString(TEXT("투기장 귀환에 필요한 파티 정보를 찾지 못했습니다."));
        return false;
    }
    for (FRunPartyMember& Member : Save.Party)
    {
        if (!Member.bCreated) continue;
        FProfessionDefinition Profession;
        if (!URunStateSubsystem::ResolveProfessionAt(*Catalog, Save.TargetRun, Series.CombatIndex, Member, Profession, Error)) return false;
        Member.CurrentHP = RunTownEffects::RecoveryLimit(Member, Profession.MaxHP);
        if (Member.CurrentMP >= 0.f) Member.CurrentMP = static_cast<float>(Profession.MaxMP);
        RunEquipmentRules::RefillQuivers(Member);
    }
    return true;
}

bool RunGladiators::Validate(const URunSaveGame& Save, FText& Error)
{
    const FRunTargetState& Run = Save.TargetRun;
    const FRunGladiatorSeries& Series = Run.Gladiators;
    const int32 Index = Series.CombatIndex;
    const int32 Completed = Save.CompletedNodes.Num();
    Error = FText::FromString(TEXT("투기장 방문과 경기별 상대·승패·상금 기록이 일치하지 않습니다."));
    if (Series.bAwaitingReturn && (Series.Results.IsEmpty() || !Series.IsOpen(Completed))) return false;
    if (Index == INDEX_NONE) return Series.NextOpponent.IsNone() && Series.Results.IsEmpty();
    if (Index < 0 || Index % 2 != 0
        || Index > Completed || !Run.LevelDesign.UsesSquads()) return false;
    const FRunTownDefinition* Town = RunTownLayout::SelectTown(Run, Index);
    if (!Town || Town->TownTag != ColosseumTag()) return false;
    TArray<FName> Cycle;
    int32 Offset = 0;
    for (int32 Number = 0; Number <= Series.Results.Num(); ++Number)
    {
        if (Offset == Cycle.Num())
        {
            const int32 CycleIndex = Cycle.IsEmpty() ? 0 : Number / Cycle.Num();
            if (!DrawCycle(Run, CycleIndex, Cycle)) return false;
            Offset = 0;
        }
        const FName Opponent = Cycle[Offset++];
        if (Number == Series.Results.Num())
        {
            if (Completed > Index) return Series.NextOpponent.IsNone() && RunPveDifficulty::IsSkipped(Run, Index / 2);
            if (Series.NextOpponent != Opponent || Save.Phase == ERunPhase::Defeat) return false;
            break;
        }
        const FRunGladiatorBout& Bout = Series.Results[Number];
        if (Bout.Opponent != Opponent) return false;
        if (Bout.bDefeat)
        {
            const bool bLost = Run.IsLostCombat(Index) || (Completed == Index && Save.Phase == ERunPhase::Defeat);
            return bLost && Number == Series.Results.Num() - 1
                && Bout.Gold == 0 && Series.NextOpponent.IsNone()
                && Run.PveDifficulty.Rules.IsValidIndex(Series.Card())
                && RunPveDifficulty::GetSelectedTag(Run, Index) == Run.PveDifficulty.Rules[Series.Card()].DifficultyTag;
        }
        if (Bout.Gold < 1 || Bout.Gold != Prize(Run, Number)) return false;
    }
    if (Run.PveDifficulty.SelectedTags.IsValidIndex(Index / 2) && !Allows(Run, Index, Run.PveDifficulty.SelectedTags[Index / 2])) return false;
    return true;
}
