#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Game/Run/RunEncounterPool.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Kismet/GameplayStatics.h"
#include "Types/ProjectACsv.h"
#include "UObject/StrongObjectPtr.h"

namespace RunMonsterQuestTests
{
    using FCards = TArray<FRunPveDifficultyOffer>;

    // Feed the production catalogs explicit seeds without consuming the game's random stream.
    // 실제 운영 목록에 시드를 직접 전달해 게임의 난수 흐름을 소비하지 않습니다.
    bool Load(FAutomationTestBase& Test, FRunTargetState& State, int32 PartySize, int32 Seed, int32 QuestVersion = 5)
    {
        FString Stats;
        FString Weights;
        FString Levels;
        FString Encounters;
        const bool bRead = ProjectACsv::LoadDataCatalog(TEXT("MONSTER_STATS.csv"), Stats)
            && ProjectACsv::LoadDataCatalog(TEXT("MONSTER_SPAWN_PROBABILITIES.csv"), Weights)
            && ProjectACsv::LoadDataCatalog(TEXT("MONSTER_ENCOUNTERS.csv"), Levels)
            && ProjectACsv::LoadDataCatalog(TEXT("ENCOUNTER_POOL.csv"), Encounters);
        if (!Test.TestTrue(TEXT("몬스터와 마을 인카운터의 운영 목록을 읽는다"), bRead)) return false;
        const UTargetRunDefinitionDataAsset* Definition = GetDefault<UTargetRunDefinitionDataAsset>();
        State.SchemaVersion = 1;
        State.Groups = Definition->Groups;
        State.EncounterQuery = Definition->EncounterQuery;
        FText Error;
        const bool bLoaded = RunLevelDesign::LoadFromStrings(MoveTemp(Stats), MoveTemp(Weights), MoveTemp(Levels), Seed, PartySize, State, Error)
            && RunPveDifficulty::Load(State.PveDifficulty, Error)
            && RunEncounterPool::LoadFromString(MoveTemp(Encounters), 731, State, Error)
            && RunTownLayout::Load(State, Error)
            && (QuestVersion == 0 || RunLevelDesign::LoadQuestWeights(State, Error));
        if (!Test.TestTrue(TEXT("퀘스트에 필요한 구간과 마을 규칙을 읽는다. ") + Error.ToString(), bLoaded)) return false;
        if (QuestVersion > 0 && QuestVersion < 5)
        {
            State.LevelDesign.QuestVersion = QuestVersion;
            FRunQuestMonsterWeight* Goat = State.LevelDesign.QuestWeights.FindByPredicate([](const FRunQuestMonsterWeight& Entry) { return Entry.MonsterId == TEXT("Goat"); });
            if (!Test.TestNotNull(TEXT("기존 저장의 온천 선호종인 바위뿔 산양을 찾는다"), Goat)) return false;
            Goat->PreferredTowns.AddTag(RunTownLayout::GetHotSpringTownTag());
        }
        // Restore the eight weights frozen by earlier saves before the opening cards were fixed.
        // 첫 마을의 편성을 고정하기 전 저장에 담긴 여덟 종의 가중치를 복원합니다.
        if (QuestVersion > 0 && QuestVersion < 4)
        {
            const TMap<FName, float> WeightsById =
            {
                {TEXT("Wolf"), 1.5f}, {TEXT("Boar"), 1.5f}, {TEXT("Goat"), 1.4f}, {TEXT("Wasp"), 1.2f},
                {TEXT("Chicken"), 1.6f}, {TEXT("Cow"), 1.2f}, {TEXT("Sheep"), 1.5f}, {TEXT("Pig"), 1.4f}
            };
            for (FRunMonsterDefinition& Monster : State.LevelDesign.Catalog)
            {
                if (WeightsById.Contains(Monster.MonsterId) && Monster.Weight <= 0.f) Monster.Weight = 12.f;
            }
            for (FRunQuestMonsterWeight& Entry : State.LevelDesign.QuestWeights)
            {
                Entry.StageWeights[0] = WeightsById.FindRef(Entry.MonsterId);
                Entry.OpeningDifficulty = FGameplayTag();
                Entry.OpeningCount = 0;
                if (Entry.StageWeights[0] > 0.f) Entry.PreferredTowns.AddTag(RunTownLayout::GetBasicTownTag());
            }
            if (!Test.TestTrue(TEXT("기존 저장의 출현 후보로 편성을 복원한다"), RunLevelDesign::Build(State, Error))) return false;
        }
        if (!Test.TestEqual(TEXT("퀘스트 편성 규칙 버전 확인"), State.LevelDesign.QuestVersion, QuestVersion)) return false;
        const bool bValid = RunLevelDesign::Validate(State, Error);
        return Test.TestTrue(TEXT("저장할 편성 규칙이 유효하다. ") + Error.ToString(), bValid);
    }

    bool ReadCards(FAutomationTestBase& Test, const FRunTargetState& State, int32 CombatIndex, FCards& Cards)
    {
        FText Error;
        const bool bBuilt = RunPveDifficulty::BuildOffers(State, CombatIndex, Cards, Error) && Cards.Num() == 3;
        return Test.TestTrue(FString::Printf(TEXT("%d인 %d구간에 세 가지 퀘스트를 제시한다. %s"), State.LevelDesign.PartySize, CombatIndex / 2 + 1, *Error.ToString()), bBuilt);
    }

    bool VisitHotSpring(FAutomationTestBase& Test, FRunTargetState& State, int32 CombatIndex)
    {
        // New runs visit through the middle phase only. Saves that froze the late phase must still build valid cards.
        // 새 Run은 중반까지만 방문하지만 후반 방문이 고정된 기존 저장에서도 편성이 유효해야 합니다.
        for (FRunTownDefinition& Town : State.Towns)
        {
            if (Town.TownTag == RunTownLayout::GetHotSpringTownTag()) Town.VisitTags.AddTag(RunTownLayout::GetVisitTag(CombatIndex / 2 + 1));
        }
        for (int32 Seed = 0; Seed < 4096; ++Seed)
        {
            State.EncounterSeed = Seed;
            const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, CombatIndex);
            if (Town && Town->TownTag == RunTownLayout::GetHotSpringTownTag()) return true;
        }
        Test.AddError(FString::Printf(TEXT("%d구간에 온천을 방문하는 시드를 찾을 수 없습니다."), CombatIndex / 2 + 1));
        return false;
    }

    bool SameCards(const FCards& Left, const FCards& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FRunPveDifficultyOffer::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    }

    bool SameFormations(const FCards& Left, const FCards& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (Left[Index].Formation != Right[Index].Formation) return false;
        }
        return true;
    }

    // Reordering the same species inside a card does not count as a different encounter.
    // 같은 카드 안에서 자리만 바뀐 경우는 다른 편성으로 세지 않습니다.
    bool DifferentMonsters(const FCards& Left, const FCards& Right)
    {
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (Left[Index].EnemyRoster.Num() != Right[Index].EnemyRoster.Num()) return true;
            TMap<FName, int32> Counts;
            for (const FRunMonsterDefinition& Monster : Left[Index].EnemyRoster) ++Counts.FindOrAdd(Monster.MonsterId);
            for (const FRunMonsterDefinition& Monster : Right[Index].EnemyRoster)
            {
                if (--Counts.FindOrAdd(Monster.MonsterId) < 0) return true;
            }
        }
        return false;
    }

    bool MatchesBattle(const FRunTargetState& State, int32 CombatIndex, const FRunPveDifficultyOffer& Card)
    {
        FText Error;
        TArray<FRunMonsterDefinition> Roster;
        TArray<int32> Gold;
        if (!RunPveDifficulty::Resolve(State, CombatIndex, Roster, Gold, Error) || Roster.Num() != Card.EnemyRoster.Num()) return false;
        for (int32 Index = 0; Index < Roster.Num(); ++Index)
        {
            if (!FRunMonsterDefinition::StaticStruct()->CompareScriptStruct(&Roster[Index], &Card.EnemyRoster[Index], 0)) return false;
        }
        return Gold.Num() == 3 && FMath::Min3(Gold[0], Gold[1], Gold[2]) == Card.GoldMin
            && FMath::Max3(Gold[0], Gold[1], Gold[2]) == Card.GoldMax;
    }

    bool ValidCount(const FRunPveDifficultyOffer& Card, int32 StandardCount, bool bHotSpring)
    {
        switch (Card.Formation)
        {
        case ERunPveFormation::Standard: return Card.EnemyCount == (bHotSpring ? FMath::Min(3, StandardCount) : StandardCount);
        case ERunPveFormation::Swarm: return Card.EnemyCount == StandardCount + 6;
        case ERunPveFormation::Elite: return Card.EnemyCount == 1;
        default: return false;
        }
    }

    bool IsWheatFieldCard(const FRunPveDifficultyOffer& Card, int32 Index)
    {
        static const FName Species[] = {TEXT("Wasp"), TEXT("Wolf"), TEXT("Cow")};
        constexpr int32 Counts[] = {5, 1, 10};
        constexpr ERunPveFormation Forms[] = {ERunPveFormation::Swarm, ERunPveFormation::Elite, ERunPveFormation::Swarm};
        if (Card.Formation != Forms[Index]
            || Card.EnemyCount != Counts[Index]
            || Card.EnemyRoster.Num() != Counts[Index]) return false;
        for (const FRunMonsterDefinition& Monster : Card.EnemyRoster)
        {
            if (Monster.MonsterId != Species[Index]) return false;
        }
        return true;
    }

    bool CheckTownSpecies(FAutomationTestBase& Test, const FRunLevelDesignState& Policy, int32 Stage, FGameplayTag Town, const TSet<FName>& Board)
    {
        static const FGameplayTag TownOrigin = FGameplayTag::RequestGameplayTag(TEXT("Monster.Origin.Town"));
        const bool bHotSpring = Policy.QuestVersion >= 5 && Town == RunTownLayout::GetHotSpringTownTag();
        const FString Context = FString::Printf(TEXT("%d구간 %s"), Stage + 1, *Town.ToString());
        bool bPreferredAppeared = false;
        // Inspect the final card rosters, since the single champion can replace other drawn species.
        // 단독 강적을 고르면 추첨한 다른 종이 빠지므로 실제 카드에 남은 종을 검사합니다.
        for (int32 Index = 0; Index < Policy.Catalog.Num(); ++Index)
        {
            const FRunMonsterDefinition& Monster = Policy.Catalog[Index];
            const FRunQuestMonsterWeight& Weight = Policy.QuestWeights[Index];
            const bool bPresent = Board.Contains(Monster.MonsterId);
            const bool bPreferred = Weight.PreferredTowns.HasTagExact(Town);
            const bool bStage = Weight.StageWeights[Stage] > 0.f && Policy.Rules[Stage].EnemyQuery.Matches(Monster.Tags);
            const bool bEligible = Monster.Weight > 0.f && (bHotSpring ? bPreferred : bStage);
            if (bPresent && !bEligible) return Test.TestTrue(Context + TEXT("에 출전할 수 없는 종 ") + Monster.MonsterId.ToString(), false);
            if (Monster.Tags.HasTagExact(TownOrigin))
            {
                if (!Test.TestEqual(Context + TEXT("의 전용종 출전 여부 ") + Monster.MonsterId.ToString(), bPresent, bPreferred && bEligible)) return false;
            }
            bPreferredAppeared |= bPresent && bPreferred;
        }
        return Test.TestTrue(Context + TEXT("의 세 카드 중 한 장 이상에 마을 선호종이 출전한다"), bPreferredAppeared);
    }

    bool CheckTier(FAutomationTestBase& Test, FRunTargetState& State, int32 CombatIndex)
    {
        FCards Cards;
        if (!ReadCards(Test, State, CombatIndex, Cards)) return false;
        const int32 Group = State.GetGroupIndex(CombatIndex);
        const FRunLevelRule& Rule = State.LevelDesign.Rules[Group];
        const FGameplayTag Tags[] = {RunPveDifficulty::GetLowTag(), RunPveDifficulty::GetMediumTag(), RunPveDifficulty::GetHighTag()};
        const int32 StandardCount = State.Groups[Group].EnemyRoster.Num();
        const bool bFixedOpening = State.LevelDesign.QuestVersion >= 4 && Group == 0;
        const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, CombatIndex);
        if (!Test.TestNotNull(TEXT("퀘스트를 제시할 마을이 있다"), Town)) return false;
        const bool bHotSpring = State.LevelDesign.QuestVersion >= 5 && Town->TownTag == RunTownLayout::GetHotSpringTownTag();
        TSet<ERunPveFormation> Formations;
        TSet<FName> Seen;
        for (int32 Index = 0; Index < Cards.Num(); ++Index)
        {
            const FRunPveDifficultyOffer& Card = Cards[Index];
            const FString Context = FString::Printf(TEXT("%d인 %d구간 %s"), State.LevelDesign.PartySize, CombatIndex / 2 + 1, *Card.DisplayName.ToString());
            const bool bValidCard = Card.DifficultyTag == Tags[Index]
                && Card.EnemyCount == Card.EnemyRoster.Num()
                && (bFixedOpening ? IsWheatFieldCard(Card, Index) : ValidCount(Card, StandardCount, bHotSpring));
            if (!Test.TestTrue(Context + TEXT("의 난이도 순서와 편성 유형별 인원 확인"), bValidCard)) return false;
            if (State.LevelDesign.QuestVersion == 1 && !Test.TestTrue(Context + TEXT("의 기존 편성 인원 유지"), Card.Formation == ERunPveFormation::Standard)) return false;
            Formations.Add(Card.Formation);
            if (!bHotSpring
                && (Group == 4 || Group == FRunTargetState::PvpWinGoal - 1))
            {
                if (!Test.TestFalse(Context + TEXT("의 필수 선봉 태그 조건 누락"), Rule.LeaderQuery.IsEmpty())) return false;
                const FGameplayTag Role = FGameplayTag::RequestGameplayTag(Group == 4 ? TEXT("Monster.Role.Brute") : TEXT("Monster.Role.Boss"));
                if (!Test.TestTrue(Context + TEXT("의 첫 개체가 구간에 지정된 강적 또는 보스다"), Card.EnemyRoster[0].Tags.HasTagExact(Role))) return false;
            }
            if (!bHotSpring
                && !Test.TestTrue(Context + TEXT("의 필수 선봉 유지"), Rule.LeaderQuery.IsEmpty() || Rule.LeaderQuery.Matches(Card.EnemyRoster[0].Tags))) return false;
            float MaxHP = 0.f;
            float TotalHP = 0.f;
            TSet<FName> Kinds;
            for (const FRunMonsterDefinition& Monster : Card.EnemyRoster)
            {
                if (!Test.TestFalse(Context + TEXT("의 다른 카드와 중복된 몬스터 ") + Monster.MonsterId.ToString(), Seen.Contains(Monster.MonsterId))) return false;
                Kinds.Add(Monster.MonsterId);
                MaxHP = FMath::Max(MaxHP, Monster.MaxHP);
                TotalHP += Monster.MaxHP;
            }
            Seen.Append(Kinds);
            if (bHotSpring
                && Card.Formation == ERunPveFormation::Swarm
                && !Test.TestEqual(Context + TEXT("의 온천 무리를 구성하는 종 수"), Kinds.Num(), FMath::Min(3, StandardCount))) return false;
            if (Card.Formation != ERunPveFormation::Swarm && !Test.TestEqual(Context + TEXT("에서 같은 종이 반복되지 않는다"), Kinds.Num(), Card.EnemyCount)) return false;
            if (!Test.TestEqual(Context + TEXT("의 총 체력은 출전하는 개체를 모두 합산한다"), Card.TotalEnemyHP, TotalHP)) return false;
            const float ReferenceHP = State.PveDifficulty.Rules[Index].ReferenceHPByGroup[Group];
            if (Card.DifficultyTag != RunPveDifficulty::GetHighTag())
            {
                const float Budget = FMath::RoundToFloat(ReferenceHP * 2.f);
                if (!Test.TestEqual(Context + TEXT("의 하·중 총 체력은 항상 4인 기준이다"), TotalHP, Budget)) return false;
            }
            else if (bFixedOpening)
            {
                if (!Test.TestEqual(Context + TEXT("의 황소 무리는 상급 기준 체력을 나눠 갖는다"), TotalHP, ReferenceHP)) return false;
            }
            else if (Card.Formation == ERunPveFormation::Standard && !Test.TestEqual(Context + TEXT("의 상급 최고 체력은 난이도 곡선을 따른다"), MaxHP, ReferenceHP)) return false;
            State.PveDifficulty.SelectedTags.Add(Card.DifficultyTag);
            if (!Test.TestTrue(Context + TEXT("의 선택과 전투 편성·능력치·스킬·보상이 일치한다"), MatchesBattle(State, CombatIndex, Card))) return false;
            State.PveDifficulty.SelectedTags.Pop();
            FCards Reopened;
            if (!ReadCards(Test, State, CombatIndex, Reopened) || !Test.TestTrue(Context + TEXT("의 선택 취소 후 카드가 유지된다"), SameCards(Cards, Reopened))) return false;
        }
        if (State.LevelDesign.QuestVersion >= 2
            && !bFixedOpening
            && !Test.TestEqual(TEXT("일반·무리·강적 편성을 한 장씩 제시한다"), Formations.Num(), 3)) return false;
        if (State.LevelDesign.QuestVersion >= 3 && !CheckTownSpecies(Test, State.LevelDesign, Group, Town->TownTag, Seen)) return false;
        State.PveDifficulty.SelectedTags.Add(Cards[1].DifficultyTag);
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterQuestCardsTest, "ProjectA.Run.MonsterQuests.PartiesAndExtendedRoute", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterQuestCardsTest::RunTest(const FString& Parameters)
{
    for (int32 PartySize = 1; PartySize <= 4; ++PartySize)
    {
        FRunTargetState State;
        if (!RunMonsterQuestTests::Load(*this, State, PartySize, 9173)) return false;
        const int32 BaseNodes = State.GetRouteNodeCount();
        for (int32 CombatIndex = 0; CombatIndex < BaseNodes; CombatIndex += 2)
        {
            if (!RunMonsterQuestTests::CheckTier(*this, State, CombatIndex)) return false;
        }
        State.LostCombats.Add(BaseNodes - 1);
        if (!TestEqual(TEXT("마지막 스냅샷 패배로 한 구간이 추가된다"), State.GetRouteNodeCount(), BaseNodes + 2)) return false;
        if (!RunMonsterQuestTests::CheckTier(*this, State, BaseNodes)) return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterQuestVersionOneTest, "ProjectA.Run.MonsterQuests.VersionOneUniformCounts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterQuestVersionOneTest::RunTest(const FString& Parameters)
{
    using namespace RunMonsterQuestTests;
    FRunTargetState State;
    if (!Load(*this, State, 4, 9173, 1)) return false;
    for (int32 CombatIndex = 0; CombatIndex < State.GetRouteNodeCount(); CombatIndex += 2)
    {
        FRunTargetState Current = State;
        Current.LevelDesign.QuestVersion = 2;
        TArray<FTargetRunGroup> FirstDraw;
        TArray<FTargetRunGroup> SecondDraw;
        if (!TestTrue(TEXT("버전 1과 2로 각각 세 카드의 종을 뽑는다"), RunLevelDesign::BuildQuestGroups(State, CombatIndex, FirstDraw)
            && RunLevelDesign::BuildQuestGroups(Current, CombatIndex, SecondDraw)
            && FirstDraw.Num() == 3
            && SecondDraw.Num() == 3)) return false;
        FCards Uniform;
        FCards Mixed;
        if (!ReadCards(*this, State, CombatIndex, Uniform) || !ReadCards(*this, Current, CombatIndex, Mixed)) return false;
        for (int32 Index = 0; Index < Uniform.Num(); ++Index)
        {
            TestTrue(TEXT("버전 1과 2의 편성 적용 전 추첨 결과가 일치한다"), FTargetRunGroup::StaticStruct()->CompareScriptStruct(&FirstDraw[Index], &SecondDraw[Index], 0));
            TestEqual(TEXT("같은 난이도와 추첨 결과의 총 체력을 유지한다"), Mixed[Index].TotalEnemyHP, Uniform[Index].TotalEnemyHP);
            TestEqual(TEXT("편성에 따라 골드 최솟값이 바뀌지 않는다"), Mixed[Index].GoldMin, Uniform[Index].GoldMin);
            TestEqual(TEXT("편성에 따라 골드 최댓값이 바뀌지 않는다"), Mixed[Index].GoldMax, Uniform[Index].GoldMax);
        }
        if (!CheckTier(*this, State, CombatIndex)) return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterQuestSeedTest, "ProjectA.Run.MonsterQuests.SeedAndTown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterQuestSeedTest::RunTest(const FString& Parameters)
{
    using namespace RunMonsterQuestTests;
    FRunTargetState State;
    FRunTargetState Replay;
    FRunTargetState Legacy;
    if (!Load(*this, State, 4, 9173)
        || !Load(*this, Replay, 4, 9173)
        || !Load(*this, Legacy, 4, 9173, 3)) return false;
    FRunTargetState Other = State;
    Other.LevelDesign.Seed = 29431;
    FText Error;
    if (!TestTrue(TEXT("다른 몬스터 시드로 편성을 재구성한다"), RunLevelDesign::Build(Other, Error))) return false;
    const int32 BaseNodes = State.GetRouteNodeCount();
    State.LostCombats.Add(BaseNodes - 1);
    Replay.LostCombats.Add(BaseNodes - 1);
    Other.LostCombats.Add(BaseNodes - 1);
    Legacy.LostCombats.Add(BaseNodes - 1);
    bool bDifferentSeed = false;
    bool bDifferentTown = false;
    bool bExtensionRedrawn = false;
    bool bSeedChangesFormation = false;
    bool bStageChangesFormation = false;
    FCards FirstRandomTier;
    for (int32 CombatIndex = 0; CombatIndex < State.GetRouteNodeCount(); CombatIndex += 2)
    {
        FCards Original;
        FCards Repeated;
        FCards Changed;
        if (!ReadCards(*this, State, CombatIndex, Original) || !ReadCards(*this, Replay, CombatIndex, Repeated)
            || !ReadCards(*this, Other, CombatIndex, Changed)) return false;
        if (!TestTrue(TEXT("같은 시드로 새로 구성한 세 카드가 모두 같다"), SameCards(Original, Repeated))) return false;
        const FRunTownDefinition* OriginalTown = RunTownLayout::SelectTown(State, CombatIndex);
        if (!TestNotNull(TEXT("구간에 확정된 마을이 있다"), OriginalTown)) return false;
        if (CombatIndex == 0)
        {
            if (!TestTrue(TEXT("황금밀밭은 몬스터 시드를 바꿔도 세 카드가 같다"), SameCards(Original, Changed))) return false;
        }
        else
        {
            if (OriginalTown->TownTag != RunTownLayout::GetHotSpringTownTag())
            {
                FCards Previous;
                if (!ReadCards(*this, Legacy, CombatIndex, Previous) || !TestTrue(TEXT("온천을 제외한 2구간 이후에는 버전 3의 편성과 보상을 유지한다"), SameCards(Original, Previous))) return false;
            }
            if (CombatIndex == 2) FirstRandomTier = Original;
            bStageChangesFormation |= !SameFormations(FirstRandomTier, Original);
            bSeedChangesFormation |= !SameFormations(Original, Changed);
            bDifferentSeed |= DifferentMonsters(Original, Changed);
        }
        // Change only the town draw, keeping the monster seed and route index fixed.
        // 몬스터 시드와 전투 순번을 고정하고 마을 추첨만 바꿉니다.
        FRunTargetState Visit = State;
        for (int32 Seed = 0; Seed < 12; ++Seed)
        {
            Visit.EncounterSeed = Seed;
            const FRunTownDefinition* Town = RunTownLayout::SelectTown(Visit, CombatIndex);
            if (!TestNotNull(TEXT("변경한 시드로 마을을 고른다"), Town) || !ReadCards(*this, Visit, CombatIndex, Changed)) return false;
            if (!TestTrue(TEXT("마을만 바꿔도 난이도별 편성 유형을 유지한다"), SameFormations(Original, Changed))) return false;
            if (Town->TownTag == OriginalTown->TownTag)
            {
                if (!TestTrue(TEXT("마을이 같으면 마을 추첨 시드만으로 몬스터가 달라지지 않는다"), SameCards(Original, Changed))) return false;
            }
            else bDifferentTown |= DifferentMonsters(Original, Changed);
            if (CombatIndex == BaseNodes)
            {
                FCards LastTier;
                if (!ReadCards(*this, Visit, BaseNodes - 2, LastTier)) return false;
                bExtensionRedrawn |= DifferentMonsters(LastTier, Changed);
            }
        }
    }
    TestTrue(TEXT("몬스터 시드에 따라 편성이 달라진다"), bDifferentSeed);
    TestTrue(TEXT("몬스터 시드에 따라 난이도별 편성 유형이 달라진다"), bSeedChangesFormation);
    TestTrue(TEXT("같은 시드에서도 전투 순번에 따라 난이도별 편성 유형이 달라진다"), bStageChangesFormation);
    TestTrue(TEXT("같은 몬스터 시드와 구간에서도 마을에 따라 편성이 달라진다"), bDifferentTown);
    TestTrue(TEXT("추가 구간은 마지막 구간 규칙으로 새 편성을 추첨한다"), bExtensionRedrawn);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterQuestSaveTest, "ProjectA.Run.MonsterQuests.SaveAndLegacy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterQuestSaveTest::RunTest(const FString& Parameters)
{
    using namespace RunMonsterQuestTests;
    struct FSaveCase
    {
        int32 QuestVersion;
        bool bOpening;
    };
    const FSaveCase Cases[] = {{3, true}, {4, true}, {5, true}, {0, false}, {1, false}, {2, false}, {3, false}, {4, false}, {5, false}};
    for (const auto& [QuestVersion, bOpening] : Cases)
    {
        TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
        FRunTargetState& State = Save->TargetRun;
        if (!Load(*this, State, 3, 8219, QuestVersion)) return false;
        if (!bOpening) State.LostCombats.Add(State.GetRouteNodeCount() - 1);
        Save->Nodes = RunProgressRules::GetTargetRoute(State.GetExtraTiers()).Nodes;
        const int32 CombatIndex = bOpening ? 0 : Save->Nodes.Num() - 2;
        if (!bOpening
            && QuestVersion >= 4
            && !VisitHotSpring(*this, State, CombatIndex)) return false;
        if (bOpening)
        {
            FRunTargetState Opening = State;
            if (!CheckTier(*this, Opening, CombatIndex)) return false;
        }
        for (int32 Index = 0; Index < CombatIndex; ++Index) Save->CompletedNodes.Add(Save->Nodes[Index].NodeId);
        State.PveDifficulty.SelectedTags.Init(RunPveDifficulty::GetMediumTag(), CombatIndex / 2);
        FCards Before;
        if (!ReadCards(*this, State, CombatIndex, Before)) return false;
        if (QuestVersion == 0)
        {
            const TArray<FRunMonsterDefinition>& Frozen = State.Groups.Last().EnemyRoster;
            for (const FRunPveDifficultyOffer& Card : Before)
            {
                if (!TestEqual(TEXT("종전 편성은 모든 난이도에서 기존 몬스터 수를 유지한다"), Card.EnemyRoster.Num(), Frozen.Num())) return false;
                for (int32 Index = 0; Index < Frozen.Num(); ++Index)
                {
                    if (!TestEqual(TEXT("종전 편성은 난이도별 재추첨 없이 기존 몬스터 순서를 유지한다"), Card.EnemyRoster[Index].MonsterId, Frozen[Index].MonsterId)) return false;
                }
            }
        }
        Save->CurrentNode = Save->Nodes[CombatIndex].NodeId;
        Save->CurrentEncounter = Save->Nodes[CombatIndex].EncounterId;
        Save->Phase = ERunPhase::Combat;
        for (const FRunPveDifficultyOffer& Selected : Before)
        {
            State.PveDifficulty.SelectedTags.Add(Selected.DifficultyTag);
            TArray<uint8> Bytes;
            if (!TestTrue(TEXT("선택한 퀘스트와 규칙을 메모리에 직렬화한다"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
            TStrongObjectPtr<URunSaveGame> Copy(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
            if (!TestNotNull(TEXT("직렬화한 퀘스트를 복원한다"), Copy.Get())) return false;
            const FRunTargetState& Restored = Copy->TargetRun;
            if (!TestEqual(TEXT("저장된 퀘스트 정책 버전을 유지한다"), Restored.LevelDesign.QuestVersion, QuestVersion)) return false;
            if (!TestTrue(TEXT("선택한 난이도를 복원한다"), Restored.PveDifficulty.SelectedTags == State.PveDifficulty.SelectedTags)) return false;
            const auto OriginalAttack = RunPveDifficulty::GetAttackTuning(State, CombatIndex, Selected.EnemyCount);
            const auto LoadedAttack = RunPveDifficulty::GetAttackTuning(Restored, CombatIndex, Selected.EnemyCount);
            TestEqual(TEXT("저장한 피해 배율을 적용한다"), LoadedAttack.DamageScale, OriginalAttack.DamageScale);
            TestEqual(TEXT("저장한 충전 배율을 적용한다"), LoadedAttack.ChargeScale, OriginalAttack.ChargeScale);
            TestEqual(TEXT("저장한 첫 공격 간격을 적용한다"), LoadedAttack.OpeningStep, OriginalAttack.OpeningStep);
            if (!TestTrue(TEXT("저장한 편성 목록과 가중치가 그대로 복원된다"), FRunLevelDesignState::StaticStruct()->CompareScriptStruct(&Restored.LevelDesign, &State.LevelDesign, 0))) return false;
            const FRunProgressView Progress{Copy->Nodes, Copy->CompletedNodes, Copy->CurrentNode, Copy->CurrentEncounter, Copy->Phase, Copy->Result};
            FText Error;
            const bool bValid = RunTownLayout::Validate(Restored, Error)
                && RunLevelDesign::Validate(Restored, Error)
                && RunPveDifficulty::Validate(Restored, Progress, Error);
            if (!TestTrue(TEXT("복원된 마을·편성·난이도 기록이 유효하다. ") + Error.ToString(), bValid)) return false;
            FCards After;
            if (!ReadCards(*this, Restored, CombatIndex, After)) return false;
            TestTrue(TEXT("복원 후 세 카드의 유형과 출전 개체가 모두 동일하다"), SameCards(Before, After));
            TestTrue(TEXT("복원된 전투는 저장 직전 선택한 카드와 일치한다"), MatchesBattle(Restored, CombatIndex, Selected));
            State.PveDifficulty.SelectedTags.Pop();
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterQuestInvalidWeightsTest, "ProjectA.Run.MonsterQuests.InvalidSavedWeights", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterQuestInvalidWeightsTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    if (!RunMonsterQuestTests::Load(*this, Save->TargetRun, 4, 527)) return false;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("실제 퀘스트 가중치를 저장한다"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Copy(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("변조 검사에 사용할 별도 저장을 읽는다"), Copy.Get())) return false;
    FRunTargetState& State = Copy->TargetRun;
    auto& Weights = State.LevelDesign.QuestWeights;
    FText Error;
    if (!TestTrue(TEXT("변조 전에는 저장한 가중치가 유효하다"), RunLevelDesign::Validate(State, Error) && Weights.Num() >= 2)) return false;
    for (const auto& Entry : Weights)
    {
        if (!TestEqual(TEXT("각 몬스터에 열 구간의 가중치가 있다"), Entry.StageWeights.Num(), FRunTargetState::PvpWinGoal)) return false;
    }
    const auto Reject = [this, &State, &Save, &Error](const TCHAR* Label)
    {
        Error = FText::GetEmpty();
        TestFalse(Label, RunLevelDesign::Validate(State, Error));
        TestFalse(TEXT("잘못된 퀘스트 설정을 거부한 이유가 있다"), Error.IsEmpty());
        State.LevelDesign = Save->TargetRun.LevelDesign;
    };
    Weights[0].StageWeights[0] = -1.f;
    Reject(TEXT("음수 구간 가중치를 거부한다"));
    Weights[0].TownScale = -1.f;
    Reject(TEXT("음수 마을 배율을 거부한다"));
    Weights[0].StageWeights.Pop();
    Reject(TEXT("마지막 구간의 가중치가 누락된 저장을 거부한다"));
    Swap(Weights[0].MonsterId, Weights[1].MonsterId);
    Reject(TEXT("몬스터 목록과 가중치 목록의 식별자 순서가 다르면 거부한다"));
    const int32 Exclusive = State.LevelDesign.Catalog.IndexOfByPredicate(RunLevelDesign::IsTownExclusive);
    if (!TestTrue(TEXT("마을 전용종의 저장된 가중치가 있다"), Weights.IsValidIndex(Exclusive))) return false;
    Weights[Exclusive].PreferredTowns.Reset();
    Reject(TEXT("전용종의 마을이 누락된 저장을 거부한다"));
    Weights[Exclusive].PreferredTowns.AddTag(RunTownLayout::GetBasicTownTag());
    Reject(TEXT("전용종에 여러 마을이 지정된 저장을 거부한다"));
    const int32 Wasp = Weights.IndexOfByPredicate([](const FRunQuestMonsterWeight& Entry) { return Entry.MonsterId == TEXT("Wasp"); });
    if (!TestTrue(TEXT("첫 구간 하급 퀘스트의 말벌이 저장된다"), Weights.IsValidIndex(Wasp) && Weights[Wasp].OpeningDifficulty == RunPveDifficulty::GetLowTag())) return false;
    Weights[Wasp].OpeningDifficulty = FGameplayTag();
    Reject(TEXT("첫 구간 난이도가 누락된 저장을 거부한다"));
    Weights[Wasp].OpeningDifficulty = RunPveDifficulty::GetMediumTag();
    Reject(TEXT("첫 구간 난이도가 중복된 저장을 거부한다"));
    Weights[Wasp].OpeningCount = 0;
    Reject(TEXT("첫 구간에 적이 없는 편성을 거부한다"));
    Weights[Wasp].OpeningCount = 11;
    Reject(TEXT("첫 구간에 적이 10마리를 넘는 편성을 거부한다"));
    Weights[Wasp].StageWeights[0] = 0.f;
    Reject(TEXT("첫 구간 지정 종의 가중치가 없는 저장을 거부한다"));
    const FGameplayTag HotSpring = RunTownLayout::GetHotSpringTownTag();
    Weights[Wasp].PreferredTowns.AddTag(HotSpring);
    Reject(TEXT("온천 선호종이 여덟 종보다 많은 저장을 거부한다"));
    const int32 HotSpringSlot = Weights.IndexOfByPredicate([HotSpring](const FRunQuestMonsterWeight& Entry) { return Entry.PreferredTowns.HasTagExact(HotSpring); });
    if (!TestTrue(TEXT("온천 선호종이 있다"), Weights.IsValidIndex(HotSpringSlot))) return false;
    Weights[HotSpringSlot].PreferredTowns.RemoveTag(HotSpring);
    Reject(TEXT("온천의 세 카드를 중복 없이 채울 수 없는 저장을 거부한다"));
    RunMonsterQuestTests::FCards Cards;
    if (!RunMonsterQuestTests::ReadCards(*this, State, 2, Cards)) return false;
    TSet<FName> TwoCards;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        for (const FRunMonsterDefinition& Monster : Cards[Index].EnemyRoster) TwoCards.Add(Monster.MonsterId);
    }
    for (FRunQuestMonsterWeight& Entry : Weights)
    {
        if (!TwoCards.Contains(Entry.MonsterId)) Entry.StageWeights[1] = 0.f;
    }
    Reject(TEXT("두 카드만 채울 수 있는 불충분한 후보 목록을 거부한다"));
    State.LevelDesign.QuestVersion = 0;
    Reject(TEXT("종전 퀘스트에 새 가중치가 섞인 저장을 거부한다"));
    State.LevelDesign.QuestVersion = 6;
    Reject(TEXT("지원하지 않는 편성 버전의 저장을 거부한다"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterQuestTownTest, "ProjectA.Run.MonsterQuests.EveryTownAndStage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterQuestTownTest::RunTest(const FString& Parameters)
{
    using namespace RunMonsterQuestTests;
    FRunTargetState State;
    if (!Load(*this, State, 4, 9173)) return false;
    const FGameplayTag Origin = FGameplayTag::RequestGameplayTag(TEXT("Monster.Origin.Town"));
    const TMap<FName, FGameplayTag> Homes =
    {
        {TEXT("ArmoredGolem"), FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Moonlight"))},
        {TEXT("TreeEnt"), FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.WorldTree"))},
        {TEXT("Dragon"), FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.DragonBones"))},
        {TEXT("Vampire"), FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Vampire"))}
    };
    int32 ExclusiveCount = 0;
    for (int32 Index = 0; Index < State.LevelDesign.Catalog.Num(); ++Index)
    {
        const FRunMonsterDefinition& Monster = State.LevelDesign.Catalog[Index];
        if (!Monster.Tags.HasTagExact(Origin)) continue;
        const FGameplayTagContainer& Towns = State.LevelDesign.QuestWeights[Index].PreferredTowns;
        const FGameplayTag* Home = Homes.Find(Monster.MonsterId);
        if (!TestTrue(Monster.DisplayName.ToString() + TEXT("은 지정된 마을 한 곳에서만 등장한다"), Home
            && Towns.Num() == 1
            && Towns.HasTagExact(*Home))) return false;
        ++ExclusiveCount;
    }
    if (!TestEqual(TEXT("마을 전용종을 모두 등록한다"), ExclusiveCount, Homes.Num())) return false;
    const FGameplayTag Start = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Start"));
    const FGameplayTag Early = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Early"));
    const FGameplayTag Middle = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Middle"));
    const FGameplayTag Late = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Late"));
    // Two lost PvP rounds add the extra towns, so the longest route without bonus lives is covered.
    // PvP를 두 번 져서 늘어난 마을까지 더해 추가 목숨이 없는 가장 긴 경로를 검사합니다.
    for (int32 Lost = 1; Lost < FRunTargetState::BaseLives; ++Lost) State.LostCombats.Add(State.GetRouteNodeCount() - 1);
    const FGameplayTag Visits[FRunTargetState::MaxBaseTiers] = {Start, Early, Early, Early, Middle, Middle, Middle, Middle, Late, Late, Late, Late};
    int32 Checked = 0;
    int32 Expected = 0;
    for (int32 Stage = 0; Stage < UE_ARRAY_COUNT(Visits); ++Stage)
    {
        TSet<FGameplayTag> Missing;
        for (const FRunTownDefinition& Town : State.Towns) if (Town.VisitTags.HasTagExact(Visits[Stage])) Missing.Add(Town.TownTag);
        if (!TestFalse(TEXT("모든 구간에 방문할 활성 마을이 있다"), Missing.IsEmpty())) return false;
        Expected += Missing.Num();
        // Reach each allowed pair with a real town seed and check the same cards the player can select.
        // 실제 마을 추첨 시드로 가능한 조합을 하나씩 찾아 플레이어가 고를 수 있는 카드를 검사합니다.
        for (int32 Seed = 0; Seed < 4096 && !Missing.IsEmpty(); ++Seed)
        {
            State.EncounterSeed = Seed;
            const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, Stage * 2);
            if (!Town || !Town->VisitTags.HasTagExact(Visits[Stage])) return TestTrue(TEXT("방문 구간에 맞는 마을을 선택한다"), false);
            if (!Missing.Remove(Town->TownTag)) continue;
            State.PveDifficulty.SelectedTags.Init(RunPveDifficulty::GetMediumTag(), Stage);
            if (!CheckTier(*this, State, Stage * 2)) return false;
            ++Checked;
        }
        for (const FGameplayTag Tag : Missing) AddError(FString::Printf(TEXT("%d구간에 %s 방문 누락"), Stage + 1, *Tag.ToString()));
    }
    return TestEqual(TEXT("활성 마을과 방문 구간의 모든 조합을 검사한다"), Checked, Expected);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterQuestHotSpringTest, "ProjectA.Run.MonsterQuests.HotSpring", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterQuestHotSpringTest::RunTest(const FString& Parameters)
{
    using namespace RunMonsterQuestTests;
    FRunTargetState State;
    FRunTargetState Legacy;
    if (!Load(*this, State, 4, 4721) || !Load(*this, Legacy, 4, 4721, 4)) return false;
    State.LostCombats.Add(State.GetRouteNodeCount() - 1);
    Legacy.LostCombats = State.LostCombats;
    const TSet<FName> Expected = {TEXT("SnowWolf"), TEXT("SnowBear"), TEXT("SnowTiger"), TEXT("IceBoar"), TEXT("FrostRaptor"), TEXT("FrostGolem"), TEXT("Eagle"), TEXT("Viking")};
    TSet<FName> Seen;
    for (int32 CombatIndex = 2; CombatIndex < State.GetRouteNodeCount(); CombatIndex += 2)
    {
        if (!VisitHotSpring(*this, State, CombatIndex)) return false;
        Legacy.EncounterSeed = State.EncounterSeed;
        Legacy.Towns = State.Towns;
        State.PveDifficulty.SelectedTags.Init(RunPveDifficulty::GetMediumTag(), CombatIndex / 2);
        Legacy.PveDifficulty.SelectedTags = State.PveDifficulty.SelectedTags;
        if (!CheckTier(*this, State, CombatIndex) || !CheckTier(*this, Legacy, CombatIndex)) return false;
        TArray<FTargetRunGroup> Groups;
        bool bHasLeader = true;
        if (!TestTrue(TEXT("온천은 전 구간에서 지역 선봉 없이 세 카드를 구성한다"), RunLevelDesign::BuildQuestGroups(State, CombatIndex, Groups, &bHasLeader)
            && Groups.Num() == 3
            && !bHasLeader)) return false;
        const int32 Count = State.Groups[State.GetGroupIndex(CombatIndex)].EnemyRoster.Num();
        TSet<FName> Board;
        for (int32 Card = 0; Card < Groups.Num(); ++Card)
        {
            const bool bElite = RunLevelDesign::FormationForCard(State.LevelDesign, CombatIndex, Card) == ERunPveFormation::Elite;
            const TArray<FRunMonsterDefinition>& Roster = Groups[Card].EnemyRoster;
            if (!TestEqual(TEXT("온천 단독 강적은 두 종, 일반과 무리는 최대 세 종을 추첨한다"), Roster.Num(), bElite ? 2 : FMath::Min(3, Count))) return false;
            for (const FRunMonsterDefinition& Monster : Roster)
            {
                if (!TestTrue(TEXT("온천 여덟 종 안에서 중복 없이 선택한다. ") + Monster.MonsterId.ToString(), Expected.Contains(Monster.MonsterId) && !Board.Contains(Monster.MonsterId))) return false;
                Board.Add(Monster.MonsterId);
            }
        }
        Seen.Append(Board);
    }
    return TestEqual(TEXT("온천 후보 여덟 종 모두 실제 추첨에 포함된다"), Seen.Num(), Expected.Num());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterAttackTuningTest, "ProjectA.Run.MonsterQuests.AttackTuning", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterAttackTuningTest::RunTest(const FString& Parameters)
{
    using namespace RunMonsterQuestTests;
    for (int32 PartySize = 1; PartySize <= 4; ++PartySize)
    {
        FRunTargetState State;
        if (!Load(*this, State, PartySize, 9173)) return false;
        for (int32 Stage = 0; Stage < State.Groups.Num(); ++Stage)
        {
            const int32 CombatIndex = Stage * 2;
            const int32 StandardCount = State.Groups[Stage].EnemyRoster.Num();
            FCards Cards;
            if (!ReadCards(*this, State, CombatIndex, Cards)) return false;
            for (const FRunPveDifficultyOffer& Offer : Cards)
            {
                State.PveDifficulty.SelectedTags.Add(Offer.DifficultyTag);
                const auto Tuning = RunPveDifficulty::GetAttackTuning(State, CombatIndex, Offer.EnemyCount);
                State.PveDifficulty.SelectedTags.Pop();
                const bool bBudget = Offer.DifficultyTag != RunPveDifficulty::GetHighTag();
                const int32 Card = State.PveDifficulty.Rules.IndexOfByPredicate([&Offer](const FRunPveDifficultyRule& Rule) { return Rule.DifficultyTag == Offer.DifficultyTag; });
                const float PartyDamage = bBudget ? State.PveDifficulty.Rules[Card].DamageScaleByGroup[Stage] : 1.f;
                const float StandardDamage = bBudget ? PartyDamage * 2.f / StandardCount : 1.f;
                if (Offer.Formation == ERunPveFormation::Swarm)
                {
                    const float Ratio = Tuning.DamageScale * Offer.EnemyCount / (StandardCount * StandardDamage);
                    const float Coverage = bBudget ? FMath::Min(1.f, 8.f / Offer.EnemyCount) : 1.f;
                    TestTrue(TEXT("무리의 최초 편성 전체 위력과 첫 공격 분산"), Tuning.OpeningStep > 0.f
                        && Tuning.DamageScale < StandardDamage
                        && Tuning.ChargeScale == 1.1f
                        && FMath::IsNearlyEqual(Ratio, 1.25f * Coverage, UE_KINDA_SMALL_NUMBER));
                }
                else if (Offer.Formation == ERunPveFormation::Elite)
                {
                    const float Power = bBudget ? PartyDamage * 1.2f : 1.2f + 0.15f * (StandardCount - 2);
                    TestTrue(TEXT("단독 강적의 4인 기준 위력과 충전 단축"), FMath::IsNearlyEqual(Tuning.DamageScale, Power, UE_KINDA_SMALL_NUMBER)
                        && Tuning.ChargeScale < 1.f
                        && Tuning.OpeningStep == 0.f);
                }
                else
                {
                    TestTrue(TEXT("일반 편성은 기본 종 수에 맞춰 위력 분배"), FMath::IsNearlyEqual(Tuning.DamageScale, StandardDamage, UE_KINDA_SMALL_NUMBER)
                        && Tuning.ChargeScale == 1.f
                        && Tuning.OpeningStep == 0.f);
                }
            }
            State.PveDifficulty.SelectedTags.Add(Cards[0].DifficultyTag);
            const auto Snapshot = RunPveDifficulty::GetAttackTuning(State, CombatIndex + 1, 1);
            TestTrue(TEXT("스냅샷은 PvE 적 보정 제외"), Snapshot.DamageScale == 1.f && Snapshot.ChargeScale == 1.f);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterQuestDistributionTest, "ProjectA.Run.MonsterQuests.Distribution", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterQuestDistributionTest::RunTest(const FString& Parameters)
{
    FRunTargetState State;
    if (!RunMonsterQuestTests::Load(*this, State, 4, 0)) return false;
    const bool bExport = FParse::Param(FCommandLine::Get(), TEXT("MonsterQuestReport"));
    FString Report = TEXT("표본,구간,마을,하,중,상\n");
    FRandomStream Seeds(19402);
    TSet<FName> Seen;
    TSet<FGameplayTag> Towns;
    bool bRepeatedInSwarm = false;
    for (int32 Sample = 0; Sample < (bExport ? 4096 : 128); ++Sample)
    {
        State.EncounterSeed = static_cast<int32>(Seeds.GetUnsignedInt());
        State.LevelDesign.Seed = static_cast<int32>(Seeds.GetUnsignedInt());
        // Only the frozen group sizes are needed to sample the quest draw. Rebuilding snapshots here would measure unrelated work.
        // 퀘스트 추첨에는 고정된 구간 인원만 필요하므로 반복 표본에서 스냅샷은 다시 만들지 않습니다.
        for (int32 Stage = 0; Stage < State.Groups.Num(); ++Stage)
        {
            const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, Stage * 2);
            RunMonsterQuestTests::FCards Offers;
            FText Error;
            if (!Town
                || !RunPveDifficulty::BuildOffers(State, Stage * 2, Offers, Error)
                || Offers.Num() != 3)
            {
                AddError(FString::Printf(TEXT("표본 %d의 %d구간 추첨 실패. %s"), Sample, Stage + 1, *Error.ToString()));
                return false;
            }
            Towns.Add(Town->TownTag);
            if (bExport) Report += FString::Printf(TEXT("%d,%d,%s"), Sample, Stage + 1, *Town->TownTag.ToString());
            const bool bHotSpring = Town->TownTag == RunTownLayout::GetHotSpringTownTag();
            TSet<FName> Board;
            for (int32 Index = 0; Index < Offers.Num(); ++Index)
            {
                const FRunPveDifficultyOffer& Offer = Offers[Index];
                if (Stage == 0 && !RunMonsterQuestTests::IsWheatFieldCard(Offer, Index))
                {
                    AddError(FString::Printf(TEXT("표본 %d의 황금밀밭 %s 편성이 고정 규칙과 다릅니다."), Sample, *Offer.DisplayName.ToString()));
                    return false;
                }
                TArray<FString> Names;
                TSet<FName> Kinds;
                for (const FRunMonsterDefinition& Monster : Offer.EnemyRoster)
                {
                    const bool bRepeated = Kinds.Contains(Monster.MonsterId);
                    if (Board.Contains(Monster.MonsterId)
                        || (bRepeated && Offer.Formation != ERunPveFormation::Swarm)
                        || (!bHotSpring && !State.LevelDesign.Rules[Stage].EnemyQuery.Matches(Monster.Tags)))
                    {
                        AddError(FString::Printf(TEXT("표본 %d의 %d구간에 중복 또는 지역 조건을 벗어난 몬스터가 있습니다."), Sample, Stage + 1));
                        return false;
                    }
                    bRepeatedInSwarm |= bRepeated;
                    Kinds.Add(Monster.MonsterId);
                    if (bExport) Names.Add(Monster.MonsterId.ToString());
                }
                Board.Append(Kinds);
                if (bExport) Report += TEXT(",") + FString::Join(Names, TEXT("|"));
            }
            if (!RunMonsterQuestTests::CheckTownSpecies(*this, State.LevelDesign, Stage, Town->TownTag, Board)) return false;
            Seen.Append(Board);
            if (bExport) Report += TEXT("\n");
        }
    }
    TestTrue(TEXT("무리 편성에 같은 종의 여러 개체가 실제로 등장한다"), bRepeatedInSwarm);
    // Town-exclusive monsters cannot appear while every home town is disabled in TOWNS.csv.
    // 마을 전용 몬스터는 TOWNS.csv에서 출신 마을이 모두 꺼져 있으면 나오지 않습니다.
    const FGameplayTag Origin = FGameplayTag::RequestGameplayTag(TEXT("Monster.Origin.Town"));
    FGameplayTagContainer ActiveTowns;
    for (const FRunTownDefinition& Town : State.Towns) ActiveTowns.AddTag(Town.TownTag);
    for (int32 Index = 0; Index < State.LevelDesign.Catalog.Num(); ++Index)
    {
        const FRunMonsterDefinition& Monster = State.LevelDesign.Catalog[Index];
        const bool bReachable = !Monster.Tags.HasTagExact(Origin) || State.LevelDesign.QuestWeights[Index].PreferredTowns.HasAnyExact(ActiveTowns);
        TestEqual(Monster.DisplayName.ToString() + TEXT("의 활성 여부와 출현 여부 일치"), Seen.Contains(Monster.MonsterId), Monster.Weight > 0.f && bReachable);
    }
    if (bExport)
    {
        TestEqual(TEXT("활성 마을 전체 출현"), Towns.Num(), State.Towns.Num());
        const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation/MonsterQuestDistribution.csv"));
        TestTrue(TEXT("편성 표본 저장"), FFileHelper::SaveStringToFile(Report, *Path, FFileHelper::EEncodingOptions::ForceUTF8));
    }
    return true;
}

#endif
