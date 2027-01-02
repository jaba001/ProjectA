#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Game/Run/RunEncounterPool.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Kismet/GameplayStatics.h"
#include "Types/ProjectACsv.h"
#include "UObject/StrongObjectPtr.h"

namespace RunTownSquadTests
{
    bool LoadBase(FAutomationTestBase& Test, FRunTargetState& State, int32 Seed)
    {
        FString Stats;
        FString Weights;
        FString Levels;
        FString Encounters;
        const bool bRead = ProjectACsv::LoadDataCatalog(TEXT("MONSTER_STATS.csv"), Stats)
            && ProjectACsv::LoadDataCatalog(TEXT("MONSTER_SPAWN_PROBABILITIES.csv"), Weights)
            && ProjectACsv::LoadDataCatalog(TEXT("MONSTER_ENCOUNTERS.csv"), Levels)
            && ProjectACsv::LoadDataCatalog(TEXT("ENCOUNTER_POOL.csv"), Encounters);
        if (!Test.TestTrue(TEXT("운영 목록을 읽는다"), bRead)) return false;
        const UTargetRunDefinitionDataAsset* Definition = GetDefault<UTargetRunDefinitionDataAsset>();
        State.SchemaVersion = 1;
        State.Groups = Definition->Groups;
        State.EncounterQuery = Definition->EncounterQuery;
        FText Error;
        const bool bLoaded = RunLevelDesign::LoadFromStrings(MoveTemp(Stats), MoveTemp(Weights), MoveTemp(Levels), Seed, 4, State, Error)
            && RunPveDifficulty::Load(State.PveDifficulty, Error)
            && RunEncounterPool::LoadFromString(MoveTemp(Encounters), 731, State, Error)
            && RunTownLayout::Load(State, Error);
        return Test.TestTrue(TEXT("구간과 마을 규칙을 읽는다. ") + Error.ToString(), bLoaded);
    }

    bool Load(FAutomationTestBase& Test, FRunTargetState& State, int32 Seed)
    {
        FText Error;
        if (!LoadBase(Test, State, Seed)) return false;
        const bool bLoaded = RunLevelDesign::LoadTownSquads(State, Error) && RunLevelDesign::Validate(State, Error);
        return Test.TestTrue(TEXT("마을 스쿼드를 읽는다. ") + Error.ToString(), bLoaded);
    }

    bool SameSpecies(const FRunTownSquad& Squad, const TArray<FRunMonsterDefinition>& Roster)
    {
        TMap<FName, int32> Counts;
        for (const FRunMonsterDefinition& Monster : Roster) ++Counts.FindOrAdd(Monster.MonsterId);
        if (Counts.Num() != Squad.Members.Num()) return false;
        for (const FRunSquadMember& Member : Squad.Members) if (Counts.FindRef(Member.MonsterId) != Member.Count) return false;
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownSquadCardsTest, "ProjectA.Run.TownSquads.EveryTownAndStage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownSquadCardsTest::RunTest(const FString& Parameters)
{
    using namespace RunTownSquadTests;
    FRunTargetState State;
    if (!Load(*this, State, 0)) return false;
    // Totals and damage follow the table in TOWNS.md.
    // 총 체력과 피해는 TOWNS.md의 표를 따릅니다.
    constexpr float HighHP[] = {150.f, 250.f, 310.f, 370.f, 430.f, 490.f, 550.f, 610.f, 670.f, 730.f};
    constexpr float HighBase[] = {2.f, 2.f, 2.f, 2.f, 2.f, 2.5f, 2.5f, 3.f, 3.f, 4.f};
    TSet<TPair<FGameplayTag, int32>> Seen;
    for (int32 Stage = 0; Stage < 10; ++Stage)
    {
        State.PveDifficulty.SelectedTags.Init(RunPveDifficulty::GetMediumTag(), Stage);
        for (int32 Seed = 0; Seed < 1500; ++Seed)
        {
            State.EncounterSeed = Seed;
            State.LevelDesign.Seed = Seed * 7919;
            const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, Stage * 2);
            if (!TestNotNull(TEXT("방문할 마을이 있다"), Town)) return false;
            for (int32 Card = 0; Card < 3; ++Card)
            {
                const FRunTownSquad* Squad = RunLevelDesign::SelectSquad(State, Stage * 2, Card);
                if (!TestNotNull(TEXT("난이도에 맞는 스쿼드가 있다"), Squad)) return false;
                if (!Squad->AllowsStage(Stage)) return TestTrue(TEXT("허용 구간에만 편성이 나온다"), false);
                if (Squad->TownTag != Town->TownTag || Squad->DifficultyTag != State.PveDifficulty.Rules[Card].DifficultyTag) return TestTrue(TEXT("방문한 마을의 해당 난이도에서 뽑는다"), false);
                const TPair<FGameplayTag, int32> Key(Squad->TownTag, Squad->Number);
                if (Seen.Contains(Key) && Seed >= 20) continue;
                Seen.Add(Key);
                TArray<FRunPveDifficultyOffer> Offers;
                FText Error;
                const bool bBuilt = RunPveDifficulty::BuildOffers(State, Stage * 2, Offers, Error) && Offers.Num() == 3;
                if (!TestTrue(TEXT("카드 세 장을 만든다. ") + Error.ToString(), bBuilt)) return false;
                const FRunPveDifficultyOffer& Offer = Offers[Card];
                const FString Context = FString::Printf(TEXT("%d구간 %s %d번"), Stage + 1, *Town->TownName.ToString(), Squad->Number);
                float Total = 0.f;
                for (const FRunMonsterDefinition& Monster : Offer.EnemyRoster) Total += Monster.MaxHP;
                float Expected = Card == 2 ? HighHP[Stage] : State.PveDifficulty.Rules[Card].ReferenceHPByGroup[Stage] * 2.f;
                // Only the lava golem has its own HP scale, and it always fights alone.
                // 고유 HP 배율은 용암 골렘에만 있으며 항상 혼자 나옵니다.
                if (Offer.EnemyRoster.Num() == 1) Expected = FMath::RoundToFloat(Expected * Offer.EnemyRoster[0].HPScale);
                else if (!TestFalse(Context + TEXT("의 무리에는 고유 HP 배율이 없다"), Offer.EnemyRoster.ContainsByPredicate([](const FRunMonsterDefinition& Monster) { return Monster.HPScale != 1.f; }))) return false;
                if (!TestTrue(Context + TEXT("의 종과 마릿수가 표와 같다"), SameSpecies(*Squad, Offer.EnemyRoster))) return false;
                if (!TestEqual(Context + TEXT("의 총 체력"), Total, Expected)) return false;
                State.PveDifficulty.SelectedTags.Add(Offer.DifficultyTag);
                TArray<FRunMonsterDefinition> Battle;
                TArray<int32> Gold;
                const bool bResolved = RunPveDifficulty::Resolve(State, Stage * 2, Battle, Gold, Error) && Battle.Num() == Offer.EnemyRoster.Num();
                const RunPveDifficulty::FAttackTuning Tuning = RunPveDifficulty::GetAttackTuning(State, Stage * 2, Battle.Num());
                State.PveDifficulty.SelectedTags.Pop();
                if (!TestTrue(Context + TEXT("의 카드가 전투 편성으로 이어진다"), bResolved)) return false;
                for (int32 Index = 0; Index < Battle.Num(); ++Index)
                {
                    if (!FRunMonsterDefinition::StaticStruct()->CompareScriptStruct(&Battle[Index], &Offer.EnemyRoster[Index], 0)) return TestTrue(Context + TEXT("의 전투 능력치가 카드와 같다"), false);
                }
                const int32 Count = Battle.Num();
                const float Damage = Card == 2 ? 0.72f + 0.02f * Stage : State.PveDifficulty.Rules[Card].DamageScaleByGroup[Stage];
                float Correction = 1.f;
                if (Count == 1) Correction = Card == 2 ? 1.2f + 0.15f * (HighBase[Stage] - 2.f) : 1.2f;
                else if (Count >= 5) Correction = Card == 2 ? 1.25f * HighBase[Stage] / Count : (Count >= 9 ? 20.f / (Count * Count) : 2.5f / Count);
                else if (Card != 2) Correction = 2.f / Count;
                if (!TestTrue(Context + TEXT("의 피해 보정"), FMath::IsNearlyEqual(Tuning.DamageScale, Damage * Correction, 0.001f))) return false;
            }
        }
    }
    return TestEqual(TEXT("켜 둔 스쿼드가 모두 실제로 나온다"), Seen.Num(), State.LevelDesign.Squads.Num());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownSquadSaveTest, "ProjectA.Run.TownSquads.SaveAndReject", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownSquadSaveTest::RunTest(const FString& Parameters)
{
    using namespace RunTownSquadTests;
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    if (!Load(*this, Save->TargetRun, 527)) return false;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("스쿼드를 저장한다"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Copy(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("저장을 복원한다"), Copy.Get())) return false;
    FRunTargetState& State = Copy->TargetRun;
    const FRunLevelDesignState Original = State.LevelDesign;
    FText Error;
    TestTrue(TEXT("복원한 스쿼드가 같다"), FRunLevelDesignState::StaticStruct()->CompareScriptStruct(&Original, &Save->TargetRun.LevelDesign, 0));
    TestTrue(TEXT("복원한 스쿼드가 유효하다"), RunLevelDesign::Validate(State, Error));
    const auto Reject = [this, &State, &Original, &Error](const TCHAR* Label)
    {
        TestFalse(Label, RunLevelDesign::Validate(State, Error));
        State.LevelDesign = Original;
    };
    State.LevelDesign.Squads[0].Members[0].Count = 11;
    Reject(TEXT("10마리를 넘는 스쿼드를 거부한다"));
    State.LevelDesign.Squads[0].StageMask = 1u << 10;
    Reject(TEXT("10구간을 넘긴 출전 조건을 거부한다"));
    const FGameplayTag Mine = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.DwarfMine"));
    const auto* Late = Original.Squads.FindByPredicate([](const FRunTownSquad& Squad) { return Squad.StageMask == ((1u << 8) | (1u << 9)); });
    if (!TestNotNull(TEXT("9~10구간 전용 편성"), Late)) return false;
    TestTrue(TEXT("11·12구간은 마지막 성장 구간을 공유한다"), !Late->AllowsStage(State.GetGroupIndex(14))
        && Late->AllowsStage(State.GetGroupIndex(20)) && Late->AllowsStage(State.GetGroupIndex(22)));
    for (FRunTownSquad& Squad : State.LevelDesign.Squads)
    {
        if (Squad.TownTag == Mine && Squad.DifficultyTag == RunPveDifficulty::GetMediumTag()) Squad.StageMask = 1u << 4;
    }
    Reject(TEXT("마을의 일부 구간에서만 중 난이도가 비어도 거부한다"));
    State.LevelDesign.Squads[0].Members[0].MonsterId = TEXT("Missing");
    Reject(TEXT("목록에 없는 몬스터를 거부한다"));
    State.LevelDesign.Squads[1].Number = State.LevelDesign.Squads[0].Number;
    Reject(TEXT("번호가 중복된 스쿼드를 거부한다"));
    const FRunTownSquad First = State.LevelDesign.Squads[0];
    State.LevelDesign.Squads.RemoveAll([&First](const FRunTownSquad& Squad) { return Squad.TownTag == First.TownTag && Squad.DifficultyTag == First.DifficultyTag; });
    Reject(TEXT("난이도 하나가 빈 마을을 거부한다"));
    State.LevelDesign.SquadScales.Pop();
    Reject(TEXT("구간 배율이 빠진 저장을 거부한다"));
    if (!TestFalse(TEXT("적 상태이상도 저장한다"), State.LevelDesign.EnemyStatuses.IsEmpty())) return false;
    State.LevelDesign.EnemyStatuses[0].Value = 0;
    Reject(TEXT("수치가 없는 적 상태이상을 거부한다"));
    State.LevelDesign.EnemyStatuses.Add(FRunTownEnemyStatus(State.LevelDesign.EnemyStatuses[0]));
    Reject(TEXT("중복된 적 상태이상을 거부한다"));
    State.LevelDesign.EnemyStatuses.Reset();
    TestTrue(TEXT("적 상태이상 표가 없던 Run도 유효하다"), RunLevelDesign::Validate(State, Error));
    State.LevelDesign = Original;

    FRunTargetState Empty;
    if (!LoadBase(*this, Empty, 1)) return false;
    TestFalse(TEXT("잘못된 표를 거부한다"), RunLevelDesign::LoadTownSquadsFromStrings(TEXT("마을 태그\n"), TEXT("묶음\n"), Empty, Error));
    TestEqual(TEXT("실패한 읽기는 Run 상태를 바꾸지 않는다"), Empty.LevelDesign.QuestVersion, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownEnemyStatusTest, "ProjectA.Run.TownSquads.EnemyStatuses", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownEnemyStatusTest::RunTest(const FString& Parameters)
{
    using namespace RunTownSquadTests;
    FRunTargetState State;
    if (!Load(*this, State, 0)) return false;
    // Values follow the trial rules of the two towns in TOWNS.md.
    // 수치는 TOWNS.md의 두 마을 시험 규칙을 따릅니다.
    const FGameplayTag Volcano = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Volcano"));
    const FGameplayTag Mushroom = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Mushroom"));
    const int32 Burns[] = {2, 4, 8};
    TSet<FGameplayTag> Seen;
    for (int32 Draw = 0; Draw < 3000; ++Draw)
    {
        // The mushroom town appears only in visits 2 to 4 and the lava town only from the middle visits on.
        // 버섯 마을은 2~4번째 방문에만, 용암 마을은 중반부터 나옵니다.
        const int32 CombatIndex = Draw % 2 == 0 ? 4 : 12;
        State.EncounterSeed = Draw;
        State.LevelDesign.Seed = Draw * 7919;
        State.PveDifficulty.SelectedTags.Init(RunPveDifficulty::GetMediumTag(), CombatIndex / 2);
        const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, CombatIndex);
        if (!TestNotNull(TEXT("방문할 마을이 있다"), Town)) return false;
        if (Seen.Contains(Town->TownTag)) continue;
        Seen.Add(Town->TownTag);
        TArray<FRunPveDifficultyOffer> Offers;
        FText Error;
        if (!TestTrue(TEXT("카드 세 장을 만든다. ") + Error.ToString(), RunPveDifficulty::BuildOffers(State, CombatIndex, Offers, Error) && Offers.Num() == 3)) return false;
        for (int32 Card = 0; Card < 3; ++Card)
        {
            const TArray<FRunTownEnemyStatus>& Statuses = Offers[Card].EnemyStatuses;
            const FString Name = Town->TownName.ToString();
            if (Town->TownTag != Volcano && Town->TownTag != Mushroom)
            {
                TestTrue(Name + TEXT("의 적은 상태이상을 걸지 않는다"), Statuses.IsEmpty());
                continue;
            }
            if (!TestEqual(Name + TEXT("의 적이 거는 상태 수"), Statuses.Num(), 1)) return false;
            const bool bBurn = Town->TownTag == Volcano;
            TestEqual(Name + TEXT("의 상태"), Statuses[0].StatusTag, FGameplayTag::RequestGameplayTag(bBurn ? TEXT("Status.Burning") : TEXT("Status.Poisoned")));
            TestEqual(Name + TEXT("의 난이도별 수치"), Statuses[0].Value, bBurn ? Burns[Card] : Card + 1);
            TestEqual(Name + TEXT("의 대상별 간격"), Statuses[0].IntervalSeconds, 3.f);
        }
        TestTrue(TEXT("PvP 경로에는 마을 상태이상이 없다"), RunLevelDesign::GetTownEnemyStatuses(State, CombatIndex + 1, RunPveDifficulty::GetHighTag()).IsEmpty());
        TestTrue(TEXT("건너뛴 퀘스트에는 마을 상태이상이 없다"), RunLevelDesign::GetTownEnemyStatuses(State, CombatIndex, RunPveDifficulty::GetSkippedTag()).IsEmpty());
    }
    TestTrue(TEXT("용암 마을과 버섯 마을을 모두 확인한다"), Seen.Contains(Volcano) && Seen.Contains(Mushroom));

    const FString Header = TEXT("마을 태그,난이도 태그,상태 태그,수치,간격(초),비고\n");
    const FString Low = TEXT("Town.Theme.Volcano,Encounter.Combat.PvE.Difficulty.Low,");
    const TArray<FString> Invalid =
    {
        TEXT("마을 태그\n"),
        Header + Low + TEXT("Status.Burning,0,3,\n"),
        Header + Low + TEXT("Status.Burning,2,0,\n"),
        Header + Low + TEXT("Status.Burning,1.5,3,\n"),
        Header + Low + TEXT("Town.Theme.Volcano,2,3,\n"),
        Header + TEXT("Town.Theme,Encounter.Combat.PvE.Difficulty.Low,Status.Burning,2,3,\n"),
        Header + TEXT("Town.Theme.Volcano,Encounter.Combat.PvE,Status.Burning,2,3,\n"),
        Header + Low + TEXT("Status.Burning,2,3,\n") + Low + TEXT("Status.Burning,4,3,\n")
    };
    State.PveDifficulty.SelectedTags.Reset();
    State.LevelDesign.EnemyStatuses.Reset();
    for (const FString& Csv : Invalid)
    {
        FText Error;
        TestFalse(TEXT("잘못된 적 상태이상 표를 거부한다"), RunLevelDesign::LoadTownEnemyStatusesFromString(Csv, State, Error));
        TestTrue(TEXT("거부한 이유를 알리고 Run 상태를 바꾸지 않는다"), !Error.IsEmpty() && State.LevelDesign.EnemyStatuses.IsEmpty());
    }
    return true;
}

#endif
