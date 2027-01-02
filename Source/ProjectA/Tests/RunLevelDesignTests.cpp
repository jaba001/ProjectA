#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Types/ProjectACsv.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#include <limits>

namespace
{
    class FPreviousLevelPolicyArchive : public FObjectAndNameAsStringProxyArchive
    {
    public:
        FPreviousLevelPolicyArchive(FArchive& Inner, bool bSkipMinimum) : FObjectAndNameAsStringProxyArchive(Inner, true), bSkipMinimumProperty(bSkipMinimum)
        {
            ArNoDelta = true;
        }

        virtual bool ShouldSkipProperty(const FProperty* Property) const override
        {
            if (bSkipMinimumProperty)
            {
                const FName Name = Property->GetFName();
                if (Name == TEXT("MinimumEnemyCount") || Name == TEXT("bUsesMonsterIntelligenceMP")) return true;
                if (Property->GetOwnerStruct() == FRunMonsterDefinition::StaticStruct()
                    && (Name == TEXT("ExtraSkill") || Name == TEXT("Strength") || Name == TEXT("Intelligence") || Name == TEXT("Armor") || Name == TEXT("HPScale"))) return true;
            }
            return FObjectAndNameAsStringProxyArchive::ShouldSkipProperty(Property);
        }

    private:
        bool bSkipMinimumProperty;
    };

    struct FLevelDesignCsvFixture
    {
        FString Stats = TEXT("몬스터 ID,몬스터 이름,Blueprint 클래스 경로,분류 태그,최대 HP,최대 MP,속도,스킬 경로,공격 피해(참고),공격 선딜(초·참고),비고\n");
        FString Weights = TEXT("몬스터 ID,출현 가중치,전체 후보 기준 확률(%),활성 여부,비고\n");
        FString Levels = TEXT("묶음,구간 이름,필수 태그,제외 태그,필수 선봉 태그,기준 몬스터 수,HP 배율,속도 배율,골드 최소,골드 최대,아군 HP 성장,아군 속도 성장,승리 휴식 회복량,Snapshot 기준 인원,Snapshot HP,Snapshot 속도,설계 의도\n");
        TArray<FString> StatsRows;
        TArray<FString> WeightRows;
        TArray<FString> LevelRows;

        FLevelDesignCsvFixture()
        {
            const TCHAR* Ids[] = {TEXT("ScoutA"), TEXT("ScoutB"), TEXT("ScoutC"), TEXT("Brute"), TEXT("Boss"), TEXT("Zero"), TEXT("Disabled")};
            const TCHAR* Percentages[] = {TEXT("6.666667"), TEXT("13.333333"), TEXT("20"), TEXT("26.666667"), TEXT("33.333333"), TEXT("0"), TEXT("0")};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Ids); ++Index)
            {
                FString Tags = Index == 2 ? TEXT("Monster.Role.Common|Monster.Region.Swamp") : TEXT("Monster.Role.Common|Monster.Region.Forest");
                if (Index == 3) Tags += TEXT("|Monster.Role.Brute");
                if (Index == 4) Tags += TEXT("|Monster.Role.Boss");
                if (Index == 6) Tags += TEXT("|Monster.Development");
                const FString Row = FString::Printf(TEXT("%s,시험 %s,/Game/User_JeHoon/Validation/T12/BP_%s.BP_%s_C,%s,90,2,5,/Game/User_JeHoon/Validation/T12/DA_Attack.DA_Attack,50,0.3,fixture\n"),
                    Ids[Index], Ids[Index], Ids[Index], Ids[Index], *Tags);
                StatsRows.Add(Row);
                Stats += Row;
                const int32 Weight = Index < 5 ? Index + 1 : Index == 5 ? 0 : 100;
                const FString WeightRow = FString::Printf(TEXT("%s,%d,%s,%d,fixture\n"), Ids[Index], Weight, Percentages[Index], Index == 6 ? 0 : 1);
                WeightRows.Add(WeightRow);
                Weights += WeightRow;
            }
            for (int32 Index = 0; Index < 10; ++Index)
            {
                const TCHAR* Leader = Index == 4 ? TEXT("Monster.Role.Brute") : Index == 9 ? TEXT("Monster.Role.Boss") : TEXT("");
                const int32 Count = 1 + Index / 3;
                const FString Row = FString::Printf(TEXT("%d,구간 %d,Monster.Role.Common|Monster.Region.Forest,Monster.Development,%s,%d,1.25,1.2,3,7,5,1,25,%d,85,7,fixture\n"), Index + 1, Index + 1, Leader, Count, Count);
                LevelRows.Add(Row);
                Levels += Row;
            }
        }

        FRunTargetState EmptyTarget() const
        {
            FRunTargetState State;
            State.SchemaVersion = 1;
            State.Groups.SetNum(10);
            const FName Classes[] = {TEXT("Warrior"), TEXT("Mage"), TEXT("Archer"), TEXT("Rogue")};
            for (int32 GroupIndex = 0; GroupIndex < State.Groups.Num(); ++GroupIndex)
            {
                FTargetRunGroup& Group = State.Groups[GroupIndex];
                Group.Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Run.Content.Development")));
                Group.Opponent.SnapshotId = FName(*FString::Printf(TEXT("FixtureSnapshot_%d"), GroupIndex));
                for (int32 Index = 0; Index < UE_ARRAY_COUNT(Classes); ++Index)
                {
                    FPartySnapshotMember& Member = Group.Opponent.Members.AddDefaulted_GetRef();
                    Member.MemberId = FName(*FString::Printf(TEXT("Member_%d"), Index));
                    Member.ClassId = Classes[Index];
                    Member.CharacterName = TEXT("Fixture");
                    Member.FormationSlot = Index;
                    Member.SkillIds.Add(TEXT("DefaultAttack"));
                }
            }
            return State;
        }

        bool Load(FRunTargetState& State, int32 PartySize, int32 Seed, FText& Error) const
        {
            return RunLevelDesign::LoadFromStrings(Stats, Weights, Levels, Seed, PartySize, State, Error);
        }
    };

    bool SameLevelDesignTarget(const FRunTargetState& Left, const FRunTargetState& Right)
    {
        return FRunTargetState::StaticStruct()->CompareScriptStruct(&Left, &Right, 0);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunLevelDesignStrictCsvTest, "ProjectA.Run.LevelDesign.StrictCsvJoinsAndAtomicity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunLevelDesignStrictCsvTest::RunTest(const FString& Parameters)
{
    const FLevelDesignCsvFixture Fixture;
    FRunTargetState Valid = Fixture.EmptyTarget();
    FText Error;
    if (!TestTrue(TEXT("Synthetic paths support pure CSV validation without loading their assets"), Fixture.Load(Valid, 4, 12345, Error) && RunLevelDesign::Validate(Valid, Error))) return false;
    const auto Reject = [this, &Fixture, &Error](const TCHAR* Label, const FLevelDesignCsvFixture& Invalid, int32 PartySize = 4)
    {
        FRunTargetState Candidate = Fixture.EmptyTarget();
        Candidate.EncounterSeed = 7654;
        const FRunTargetState Before = Candidate;
        TestFalse(Label, Invalid.Load(Candidate, PartySize, 90210, Error));
        TestTrue(TEXT("Rejected CSV returns an explanation and leaves the complete initial target unchanged"), !Error.IsEmpty() && SameLevelDesignTarget(Candidate, Before));
    };
    FLevelDesignCsvFixture Invalid = Fixture;
    Invalid.Stats.ReplaceInline(TEXT("최대 HP"), TEXT("WrongHeader"));
    Reject(TEXT("Unexpected stats header is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(TEXT(",90,2,5,"), TEXT(",,2,5,"));
    Reject(TEXT("Missing required HP is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(TEXT(",90,2,5,"), TEXT(",-1,2,5,"));
    Reject(TEXT("Negative HP is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(TEXT(",90,2,5,"), TEXT(",90,1.5,5,"));
    Reject(TEXT("Fractional MP is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(TEXT(",90,2,5,"), TEXT(",90,2,nan,"));
    Reject(TEXT("Nonfinite speed is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(TEXT("Monster.Region.Forest"), TEXT("Monster.UnknownFixture"));
    Reject(TEXT("Unregistered content tags are rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(TEXT("Monster.Region.Forest"), TEXT("Monster.Role.Common"));
    Reject(TEXT("Duplicate tags are rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Stats += Fixture.StatsRows[0];
    Reject(TEXT("Duplicate monster IDs and classes are rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(TEXT("BP_ScoutB.BP_ScoutB_C"), TEXT("BP_ScoutA.BP_ScoutA_C"));
    Reject(TEXT("Distinct IDs cannot alias the same monster class"), Invalid);
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(*Fixture.StatsRows[0], TEXT(""));
    Reject(TEXT("A weight without its monster definition is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Weights.ReplaceInline(*Fixture.WeightRows[0], TEXT(""));
    Reject(TEXT("A monster without its weight row is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Weights.ReplaceInline(TEXT("ScoutA,1,6.666667,1"), TEXT("Ghost,1,6.666667,1"));
    Reject(TEXT("An unknown weight ID is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Weights += Fixture.WeightRows[0];
    Reject(TEXT("Duplicate weight IDs are rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Weights.ReplaceInline(TEXT("ScoutA,1,6.666667,1"), TEXT("ScoutA,-1,6.666667,1"));
    Reject(TEXT("Negative weight is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Weights.ReplaceInline(TEXT("ScoutA,1,6.666667,1"), TEXT("ScoutA,nan,6.666667,1"));
    Reject(TEXT("Nonfinite weight is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Weights.ReplaceInline(TEXT("ScoutA,1,6.666667,1"), TEXT("ScoutA,1,99,1"));
    Reject(TEXT("An incorrect displayed normalization is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Weights.ReplaceInline(TEXT("ScoutA,1,6.666667,1"), TEXT("ScoutA,1,6.666667,2"));
    Reject(TEXT("An unsupported enabled flag is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Weights.ReplaceInline(TEXT(",1,fixture\n"), TEXT(",0,fixture\n"));
    Reject(TEXT("An entirely disabled pool is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Levels.ReplaceInline(*Fixture.LevelRows.Last(), TEXT(""));
    Reject(TEXT("All ten level rows are required"), Invalid);
    Invalid = Fixture;
    Invalid.Levels += Fixture.LevelRows.Last();
    Reject(TEXT("An extra or duplicate level row is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Levels.ReplaceInline(TEXT(",1.25,1.2,3,7,"), TEXT(",0,1.2,3,7,"));
    Reject(TEXT("A zero HP multiplier is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Levels.ReplaceInline(TEXT(",1.25,1.2,3,7,"), TEXT(",1.25,1.2,8,7,"));
    Reject(TEXT("An inverted gold range is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Levels.ReplaceInline(TEXT(",3,7,5,1,25,"), TEXT(",3,7,5,1,nan,"));
    Reject(TEXT("Nonfinite rest HP is rejected"), Invalid);
    Invalid = Fixture;
    Invalid.Levels.ReplaceInline(TEXT(",,1,1.25,"), TEXT(",,5,1.25,"));
    Reject(TEXT("A baseline roster cannot exceed four slots"), Invalid);
    Invalid = Fixture;
    Invalid.Levels.ReplaceInline(TEXT("Monster.Role.Brute"), TEXT("Monster.Role.Skirmisher"));
    Reject(TEXT("A required leader without a positive eligible candidate is rejected"), Invalid);
    // Number errors name the file, the 1-based row counting the header, and the column.
    // 숫자 오류는 파일명, 헤더를 포함해 1부터 센 행 번호, 열 이름을 알려 줍니다.
    const auto RejectNumber = [&](const TCHAR* Label, const FLevelDesignCsvFixture& InvalidNumber, const TCHAR* Expected)
    {
        Reject(Label, InvalidNumber);
        TestTrue(FString::Printf(TEXT("%s: 오류 위치 '%s'"), Label, Expected), Error.ToString().Contains(Expected));
    };
    Invalid = Fixture;
    Invalid.Stats.ReplaceInline(*Fixture.StatsRows[1], *Fixture.StatsRows[1].Replace(TEXT(",90,2,5,"), TEXT(",9x,2,5,")));
    RejectNumber(TEXT("An HP typo on the third stats row is located"), Invalid, TEXT("MONSTER_STATS.csv 3행 '최대 HP'"));
    Invalid = Fixture;
    Invalid.Weights.ReplaceInline(TEXT("ScoutA,1,6.666667,1"), TEXT("ScoutA,1,100.5,1"));
    RejectNumber(TEXT("A percentage above 100 is located"), Invalid, TEXT("MONSTER_SPAWN_PROBABILITIES.csv 2행 '전체 후보 기준 확률(%)'"));
    Invalid = Fixture;
    Invalid.Levels.ReplaceInline(*Fixture.LevelRows[4], *Fixture.LevelRows[4].Replace(TEXT(",3,7,5,1,25,"), TEXT(",3.5,7,5,1,25,")));
    RejectNumber(TEXT("A fractional gold minimum keeps the integer-only grammar"), Invalid, TEXT("MONSTER_ENCOUNTERS.csv 6행 '골드 최소'"));
    Invalid = Fixture;
    Invalid.Levels.ReplaceInline(*Fixture.LevelRows[0], *Fixture.LevelRows[0].Replace(TEXT(",1.25,1.2,"), TEXT(", 1.25,1.2,")));
    RejectNumber(TEXT("Level numbers still reject surrounding spaces"), Invalid, TEXT("MONSTER_ENCOUNTERS.csv 2행 'HP 배율'"));
    Reject(TEXT("Zero original party members are rejected"), Fixture, 0);
    Reject(TEXT("Five original party members are rejected"), Fixture, 5);
    const FRunTargetState BeforeReload = Valid;
    TestFalse(TEXT("CSV loading cannot replace an already frozen level policy"), Fixture.Load(Valid, 4, 67890, Error));
    TestTrue(TEXT("Refusing CSV replacement preserves the original seed catalog rules and lineups"), SameLevelDesignTarget(Valid, BeforeReload));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunLevelDesignNumberGrammarTest, "ProjectA.Run.LevelDesign.SharedNumberGrammar", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunLevelDesignNumberGrammarTest::RunTest(const FString& Parameters)
{
    // Boundaries of the unsigned decimal grammar shared by level design and encounter pool CSVs.
    // 레벨 디자인과 인카운터 풀 CSV가 함께 쓰는 무부호 십진수 문법의 경계입니다.
    const FString SixtyFour = FString::ChrN(63, TEXT('0')) + TEXT("1");
    const FString SixtyFive = TEXT("0") + SixtyFour;
    double Number = -1.0;
    TestTrue(TEXT("Zero is accepted"), ProjectACsv::ParseUnsignedNumber(TEXT("0"), Number) && Number == 0.0);
    TestTrue(TEXT("One inner decimal point is accepted"), ProjectACsv::ParseUnsignedNumber(TEXT("12.5"), Number) && Number == 12.5);
    TestTrue(TEXT("Exactly 64 characters are accepted"), ProjectACsv::ParseUnsignedNumber(SixtyFour, Number) && Number == 1.0);
    TestTrue(TEXT("MAX_flt itself is accepted"), ProjectACsv::ParseUnsignedNumber(TEXT("340282346638528859811704183484516925440"), Number));
    const TCHAR* Rejected[] =
    {
        TEXT(""), TEXT(".5"), TEXT("5."), TEXT("1.2.3"), TEXT("-1"), TEXT("+1"), TEXT(" 1"), TEXT("1 "), TEXT("1e3"), TEXT("nan"),
        TEXT("3402823466385288598117041834845169254400")
    };
    for (const TCHAR* Text : Rejected)
    {
        Number = -1.0;
        TestFalse(FString::Printf(TEXT("'%s' is rejected"), Text), ProjectACsv::ParseUnsignedNumber(Text, Number));
        TestEqual(FString::Printf(TEXT("Rejecting '%s' leaves the output untouched"), Text), Number, -1.0);
    }
    TestFalse(TEXT("65 characters are rejected"), ProjectACsv::ParseUnsignedNumber(SixtyFive, Number));
    int32 Integer = -1;
    TestTrue(TEXT("MAX_int32 is accepted"), ProjectACsv::ParseUnsignedInt(TEXT("2147483647"), Integer) && Integer == MAX_int32);
    TestFalse(TEXT("MAX_int32 + 1 is rejected"), ProjectACsv::ParseUnsignedInt(TEXT("2147483648"), Integer));
    TestFalse(TEXT("Integers take no decimal point"), ProjectACsv::ParseUnsignedInt(TEXT("1.0"), Integer));
    TestEqual(TEXT("Rejected integers leave the output untouched"), Integer, MAX_int32);
    float Float = -1.f;
    TestTrue(TEXT("Floats narrow a valid decimal"), ProjectACsv::ParseUnsignedFloat(TEXT("0.25"), Float) && Float == 0.25f);
    TestTrue(TEXT("무기 선딜의 소수점 앞 0 생략"), ProjectACsv::ParseDecimalFloat(TEXT(".3"), Float) && Float == 0.3f);
    TestTrue(TEXT("양수 보정치"), ProjectACsv::ParseDecimalFloat(TEXT("+4.25"), Float) && Float == 4.25f);
    TestTrue(TEXT("음수 보정치"), ProjectACsv::ParseDecimalFloat(TEXT("-.5"), Float) && Float == -0.5f);
    TestFalse(TEXT("무부호 열에는 짧은 소수를 허용하지 않는다"), ProjectACsv::ParseUnsignedFloat(TEXT(".3"), Float));
    for (const TCHAR* Invalid : {TEXT(""), TEXT("+"), TEXT("-."), TEXT("..2"), TEXT("+-.2"), TEXT("1."), TEXT("1.2.3"), TEXT("2.5%"), TEXT("3초"), TEXT("nan"), TEXT("inf"), TEXT("1e3")})
    {
        TestFalse(FString::Printf(TEXT("잘못된 소수 거절 %s"), Invalid), ProjectACsv::ParseDecimalFloat(Invalid, Float));
        TestEqual(TEXT("실패 시 마지막 성공값 유지"), Float, -0.5f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunLevelDesignSelectionTest, "ProjectA.Run.LevelDesign.PartyScalingTagsAndSeed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunLevelDesignSelectionTest::RunTest(const FString& Parameters)
{
    const FLevelDesignCsvFixture Fixture;
    FText Error;
    for (int32 PartySize = 1; PartySize <= 4; ++PartySize)
    {
        FRunTargetState State = Fixture.EmptyTarget();
        FRunTargetState SameSeed = Fixture.EmptyTarget();
        if (!TestTrue(TEXT("Every supported original party size can freeze a complete seeded Run"), Fixture.Load(State, PartySize, 271828, Error) && Fixture.Load(SameSeed, PartySize, 271828, Error) && RunLevelDesign::Validate(State, Error))) return false;
        TestTrue(TEXT("The same inputs, seed and original party size reproduce the full frozen state"), SameLevelDesignTarget(State, SameSeed));
        TestEqual(TEXT("The original party size is stored independently of subsequent casualties"), State.LevelDesign.PartySize, PartySize);
        TestEqual(TEXT("New Runs freeze a minimum of two PvE enemies independently of party size"), State.LevelDesign.MinimumEnemyCount, 2);
        for (int32 GroupIndex = 0; GroupIndex < State.Groups.Num(); ++GroupIndex)
        {
            const FTargetRunGroup& Group = State.Groups[GroupIndex];
            const FRunLevelRule& Rule = State.LevelDesign.Rules[GroupIndex];
            const int32 ExpectedCount = FMath::Max(2, Rule.EnemyCount);
            TestEqual(TEXT("실제 인원과 관계없이 4인용 적 수 유지"), Group.EnemyRoster.Num(), ExpectedCount);
            TestTrue(TEXT("출전 전에는 미리 만든 상대가 없다"), Group.Opponent.Members.IsEmpty() && Group.Opponent.SnapshotId.IsNone());
            TestEqual(TEXT("Enemy class slots and frozen stat slots stay aligned"), Group.EnemyClasses.Num(), ExpectedCount);
            TSet<FName> Ids;
            TSet<FSoftClassPath> Classes;
            for (int32 Slot = 0; Slot < Group.EnemyRoster.Num(); ++Slot)
            {
                const FRunMonsterDefinition& Enemy = Group.EnemyRoster[Slot];
                const FRunMonsterDefinition* Base = State.LevelDesign.Catalog.FindByPredicate([&Enemy](const FRunMonsterDefinition& Candidate) { return Candidate.MonsterId == Enemy.MonsterId; });
                if (!TestNotNull(TEXT("Every selected identity resolves to its frozen catalog"), Base)) return false;
                TestTrue(TEXT("Selections obey the common tag query and positive weight"), Base->Weight > 0.f && Rule.EnemyQuery.Matches(Base->Tags));
                TestTrue(TEXT("One encounter never repeats an identity or class"), !Ids.Contains(Enemy.MonsterId) && !Classes.Contains(Enemy.UnitClass));
                TestTrue(TEXT("Zero-weight disabled and positive-weight wrong-region definitions never enter a lineup"), Enemy.MonsterId != TEXT("Zero") && Enemy.MonsterId != TEXT("Disabled") && Enemy.MonsterId != TEXT("ScoutC"));
                TestTrue(TEXT("Class and skill remain those of the selected catalog definition"), Enemy.UnitClass == Base->UnitClass && Group.EnemyClasses[Slot] == Enemy.UnitClass && Enemy.Skill == Base->Skill);
                TestEqual(TEXT("모든 파티에서 같은 몬스터 체력 적용"), Enemy.MaxHP, FMath::CeilToFloat(Base->MaxHP * Rule.HPScale));
                TestEqual(TEXT("Speed scaling is applied only to the frozen copy"), Enemy.Speed, Base->Speed * Rule.SpeedScale);
                TestEqual(TEXT("생성된 적의 최대 MP는 원본과 동일"), Enemy.MaxMP, Base->MaxMP);
                Ids.Add(Enemy.MonsterId);
                Classes.Add(Enemy.UnitClass);
            }
            if (!Rule.LeaderQuery.IsEmpty()) TestTrue(TEXT("The first slot satisfies the required leader query even for a one-person party"), !Group.EnemyRoster.IsEmpty() && Rule.LeaderQuery.Matches(Group.EnemyRoster[0].Tags));
            TestTrue(TEXT("Frozen growth and gold endpoints match the level policy"), Group.MaxHPGrowth == Rule.MaxHPGrowth && Group.SpeedGrowth == Rule.SpeedGrowth && Group.GoldChoices.Num() == 3 && Group.GoldChoices[0] == Rule.GoldMin && Group.GoldChoices.Last() == Rule.GoldMax);
        }
        const FRunTargetState BeforeBuild = State;
        TestTrue(TEXT("Rebuilding from frozen inputs is deterministic and idempotent"), RunLevelDesign::Build(State, Error) && SameLevelDesignTarget(State, BeforeBuild));
    }
    FRunTargetState Exhausted = Fixture.EmptyTarget();
    if (!Fixture.Load(Exhausted, 4, 42, Error)) return false;
    for (FRunMonsterDefinition& Monster : Exhausted.LevelDesign.Catalog) if (Monster.MonsterId != TEXT("Brute") && Monster.MonsterId != TEXT("Boss")) Monster.Weight = 0.f;
    const FRunTargetState BeforeExhaustion = Exhausted;
    TestFalse(TEXT("Three- and four-slot encounters reject exhausted weighted pools"), RunLevelDesign::Build(Exhausted, Error));
    TestTrue(TEXT("A failed rebuild cannot partially replace earlier groups"), SameLevelDesignTarget(Exhausted, BeforeExhaustion));
    FRunTargetState SeedBaseline = Fixture.EmptyTarget();
    if (!Fixture.Load(SeedBaseline, 4, 0, Error)) return false;
    bool bSeedChangesRoster = false;
    for (int32 Seed = 1; Seed <= 8; ++Seed)
    {
        FRunTargetState DifferentSeed = Fixture.EmptyTarget();
        if (!Fixture.Load(DifferentSeed, 4, Seed, Error)) return false;
        TestEqual(TEXT("The supplied seed is frozen exactly"), DifferentSeed.LevelDesign.Seed, Seed);
        for (int32 GroupIndex = 0; GroupIndex < DifferentSeed.Groups.Num(); ++GroupIndex) bSeedChangesRoster |= DifferentSeed.Groups[GroupIndex].EnemyClasses != SeedBaseline.Groups[GroupIndex].EnemyClasses;
    }
    TestTrue(TEXT("Distinct fixed seeds affect selection rather than being stored as unused metadata"), bSeedChangesRoster);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterCombatStatsTest, "ProjectA.Run.LevelDesign.MonsterCombatStats", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterCombatStatsTest::RunTest(const FString& Parameters)
{
    FLevelDesignCsvFixture Fixture;
    FText Error;
    FRunTargetState Previous = Fixture.EmptyTarget();
    if (!TestTrue(TEXT("기존 11열 표를 읽는다"), Fixture.Load(Previous, 4, 821, Error))) return false;
    for (const FRunMonsterDefinition& Monster : Previous.LevelDesign.Catalog)
    {
        TestTrue(TEXT("이전 몬스터의 직접 피해 보너스는 0이다"), Monster.Strength == 0.f && Monster.Intelligence == 0.f);
        TestTrue(TEXT("이전 몬스터는 방어도가 없고 HP를 그대로 쓴다"), Monster.Armor == 0.f && Monster.HPScale == 1.f);
    }
    Fixture.Stats.ReplaceInline(TEXT(",비고\n"), TEXT(",비고,힘,지능,방어도,HP 배율\n"));
    Fixture.Stats.ReplaceInline(TEXT(",90,2,5,"), TEXT(",90,120,5,"));
    Fixture.Stats.ReplaceInline(TEXT(",fixture\n"), TEXT(",fixture,7.5,12,18,0.8\n"));
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->TargetRun = Fixture.EmptyTarget();
    if (!TestTrue(TEXT("두 기본 능력치를 읽는다"), Fixture.Load(Save->TargetRun, 4, 821, Error))) return false;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("새 몬스터 능력치를 저장한다"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestTrue(TEXT("기본 능력치를 표 없이 복원한다"), Restored.IsValid() && RunLevelDesign::Validate(Restored->TargetRun, Error))) return false;
    for (int32 Index = 0; Index < Previous.Groups.Num(); ++Index)
    {
        const FTargetRunGroup& Group = Restored->TargetRun.Groups[Index];
        TestTrue(TEXT("기본 능력치가 시드별 추첨에 영향을 주지 않는다"), Group.EnemyClasses == Previous.Groups[Index].EnemyClasses);
        for (const FRunMonsterDefinition& Monster : Group.EnemyRoster)
        {
            TestEqual(TEXT("힘에 HP와 속도 배율을 적용하지 않는다"), Monster.Strength, 7.5f);
            TestEqual(TEXT("지능을 유지한다"), Monster.Intelligence, 12.f);
            TestEqual(TEXT("지능 12인 몬스터의 최대 MP는 120이다"), Monster.MaxMP, 120);
            TestTrue(TEXT("방어도와 HP 배율을 유지한다"), Monster.Armor == 18.f && Monster.HPScale == 0.8f);
        }
    }
    Restored->TargetRun.Groups[0].EnemyRoster[0].Strength += 1.f;
    TestFalse(TEXT("고정 편성에서만 힘이 달라진 저장은 거부한다"), RunLevelDesign::Validate(Restored->TargetRun, Error));
    Save->TargetRun.LevelDesign.Catalog[0].MaxMP = 119;
    TestFalse(TEXT("지능에 맞지 않는 최대 MP로 다시 추첨할 수 없다"), RunLevelDesign::Build(Save->TargetRun, Error));
    Save->TargetRun.LevelDesign.Catalog[0].MaxMP = 120;
    Save->TargetRun.LevelDesign.Catalog[0].Intelligence = std::numeric_limits<float>::infinity();
    TestFalse(TEXT("유한하지 않은 지능으로 다시 추첨할 수 없다"), RunLevelDesign::Build(Save->TargetRun, Error));
    const auto RejectStats = [this, &Fixture, &Error](const TCHAR* Values, const TCHAR* Column)
    {
        FLevelDesignCsvFixture Invalid = Fixture;
        Invalid.Stats.ReplaceInline(TEXT(",fixture,7.5,12,18,0.8\n"), Values);
        FRunTargetState Candidate = Fixture.EmptyTarget();
        const FRunTargetState Before = Candidate;
        TestFalse(TEXT("잘못된 몬스터 능력치를 거부한다"), Invalid.Load(Candidate, 4, 821, Error));
        TestTrue(TEXT("능력치 오류가 원래 상태를 바꾸지 않는다"), SameLevelDesignTarget(Before, Candidate));
        if (Column) TestTrue(TEXT("능력치 오류에서 열을 찾을 수 있다"), Error.ToString().Contains(Column));
    };
    RejectStats(TEXT(",fixture,-1,12,18,0.8\n"), TEXT("MONSTER_STATS.csv 2행 '힘'"));
    RejectStats(TEXT(",fixture,7.5,1000001,18,0.8\n"), TEXT("MONSTER_STATS.csv 2행 '지능'"));
    RejectStats(TEXT(",fixture,7.5,nan,18,0.8\n"), TEXT("MONSTER_STATS.csv 2행 '지능'"));
    RejectStats(TEXT(",fixture,7.5,13,18,0.8\n"), TEXT("MONSTER_STATS.csv 2행 '최대 MP'"));
    RejectStats(TEXT(",fixture,7.5,12,-1,0.8\n"), TEXT("MONSTER_STATS.csv 2행 '방어도'"));
    RejectStats(TEXT(",fixture,7.5,12,18,0\n"), TEXT("MONSTER_STATS.csv 2행 'HP 배율'"));
    RejectStats(TEXT(",fixture,7.5,12\n"), nullptr);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterArmorTableTest, "ProjectA.Run.LevelDesign.MonsterArmorTable", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterArmorTableTest::RunTest(const FString& Parameters)
{
    TArray<FRunMonsterDefinition> Catalog;
    if (!TestTrue(TEXT("운영 몬스터 표를 읽는다"), RunLevelDesign::LoadMonsterCatalog(Catalog))) return false;
    // Each species uses its role's armor, 14 more when it looks hard, or none when it looks soft.
    // 종마다 역할 기본값을 쓰고 단단해 보이면 14를 더하며 물러 보이면 0입니다.
    const TPair<const TCHAR*, float> Roles[] = {{TEXT("Monster.Role.Skirmisher"), 0.f}, {TEXT("Monster.Role.Common"), 5.f}, {TEXT("Monster.Role.Brute"), 18.f}, {TEXT("Monster.Role.Boss"), 33.f}};
    int32 Hard = 0;
    for (const FRunMonsterDefinition& Monster : Catalog)
    {
        const FString Name = Monster.MonsterId.ToString();
        if (Monster.MonsterId == TEXT("MagmaGolem"))
        {
            TestTrue(TEXT("용암 골렘의 암석 피부는 방어도 60과 HP 80%다"), Monster.Armor == 60.f && Monster.HPScale == 0.8f);
            continue;
        }
        TestEqual(Name + TEXT("의 HP는 그대로다"), Monster.HPScale, 1.f);
        for (const TPair<const TCHAR*, float>& Role : Roles)
        {
            if (!Monster.Tags.HasTag(FGameplayTag::RequestGameplayTag(Role.Key))) continue;
            TestTrue(Name + TEXT("의 방어도가 역할 기준을 따른다"), Monster.Armor == 0.f || Monster.Armor == Role.Value || Monster.Armor == Role.Value + 14.f);
            if (Monster.Armor == Role.Value + 14.f) ++Hard;
        }
    }
    return TestTrue(TEXT("단단한 종이 있다"), Hard > 0);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterSkillSlotsTest, "ProjectA.Run.LevelDesign.MonsterSkillSlots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterSkillSlotsTest::RunTest(const FString& Parameters)
{
    FLevelDesignCsvFixture Fixture;
    FText Error;
    const FString Attack = TEXT("/Game/User_JeHoon/Validation/T12/DA_Attack.DA_Attack");
    const FString Spell = TEXT("/Game/User_JeHoon/Validation/T12/DA_Spell.DA_Spell");
    const FString Pair = Attack + TEXT("|") + Spell;
    FRunTargetState Single = Fixture.EmptyTarget();
    if (!TestTrue(TEXT("기본 공격만 있는 기존 표를 읽는다"), Fixture.Load(Single, 4, 92, Error))) return false;
    TestEqual(TEXT("기존 편성에는 기본 공격만 있다"), Single.Groups[0].EnemyRoster[0].SkillPaths().Num(), 1);
    const TArray<FString> InvalidCells{Attack + TEXT("|"), TEXT("|") + Spell, Pair + TEXT("|") + Spell, Attack + TEXT("|") + Attack, Attack + TEXT("|None")};
    for (const FString& Cell : InvalidCells)
    {
        FLevelDesignCsvFixture Invalid = Fixture;
        Invalid.Stats.ReplaceInline(*Attack, *Cell);
        FRunTargetState Candidate = Fixture.EmptyTarget();
        TestFalse(TEXT("빈칸, 중복, 세 번째 스킬과 잘못된 경로를 거부한다"), Invalid.Load(Candidate, 4, 92, Error));
        TestTrue(TEXT("잘못된 스킬은 부분 반영하지 않는다"), SameLevelDesignTarget(Candidate, Fixture.EmptyTarget()));
    }
    Fixture.Stats.ReplaceInline(*Attack, *Pair);
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->TargetRun = Fixture.EmptyTarget();
    if (!TestTrue(TEXT("기본 공격과 주문을 함께 고정한다"), Fixture.Load(Save->TargetRun, 4, 92, Error))) return false;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("스킬 두 개를 저장한다"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestTrue(TEXT("스킬 두 개를 원본 표 없이 복원한다"), Restored.IsValid() && RunLevelDesign::Validate(Restored->TargetRun, Error))) return false;
    const TArray<FSoftObjectPath> Expected{FSoftObjectPath(Attack), FSoftObjectPath(Spell)};
    for (int32 Index = 0; Index < Single.Groups.Num(); ++Index)
    {
        const FTargetRunGroup& Group = Restored->TargetRun.Groups[Index];
        TestTrue(TEXT("스킬 추가로 시드별 편성이 바뀌지 않는다"), Group.EnemyClasses == Single.Groups[Index].EnemyClasses);
        for (const FRunMonsterDefinition& Monster : Group.EnemyRoster) TestTrue(TEXT("기본 공격 다음에 주문을 유지한다"), Monster.SkillPaths() == Expected);
    }
    Restored->TargetRun.Groups[0].EnemyRoster[0].ExtraSkill.Reset();
    return TestFalse(TEXT("고정된 주문이 사라진 편성은 거부한다"), RunLevelDesign::Validate(Restored->TargetRun, Error));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunLevelDesignSavedStateTest, "ProjectA.Run.LevelDesign.FrozenSerializationLegacyAndTampering", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunLevelDesignSavedStateTest::RunTest(const FString& Parameters)
{
    const FLevelDesignCsvFixture Fixture;
    FText Error;
    FRunTargetState Legacy = Fixture.EmptyTarget();
    const FRunTargetState BeforeLegacy = Legacy;
    TestTrue(TEXT("Version zero keeps legacy groups with empty additional policy and rosters"), RunLevelDesign::Validate(Legacy, Error) && SameLevelDesignTarget(Legacy, BeforeLegacy));
    Legacy.LevelDesign.Seed = 1;
    TestFalse(TEXT("Version zero cannot conceal extra policy metadata"), RunLevelDesign::Validate(Legacy, Error));
    Legacy = BeforeLegacy;
    Legacy.Groups[0].EnemyRoster.AddDefaulted();
    TestFalse(TEXT("Version zero cannot contain a versioned monster roster"), RunLevelDesign::Validate(Legacy, Error));
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->TargetRun = Fixture.EmptyTarget();
    if (!TestTrue(TEXT("A versioned policy freezes before serialization"), Fixture.Load(Save->TargetRun, 4, 8675309, Error))) return false;
    FRunTargetState PreviousPolicy = Save->TargetRun;
    PreviousPolicy.LevelDesign.MinimumEnemyCount = FRunLevelDesignState().MinimumEnemyCount;
    if (!TestTrue(TEXT("The missing-field default rebuilds and validates the original one-enemy policy"),
        RunLevelDesign::Build(PreviousPolicy, Error) && RunLevelDesign::Validate(PreviousPolicy, Error))) return false;
    TestEqual(TEXT("Existing frozen policies retain their original single-enemy opening"), PreviousPolicy.Groups[0].EnemyRoster.Num(), 1);
    TArray<uint8> PreviousBytes;
    {
        FMemoryWriter Writer(PreviousBytes);
        FPreviousLevelPolicyArchive Archive(Writer, true);
        // Omit the new property through the engine archive rather than editing opaque SaveGame bytes.
        // 불투명한 SaveGame 바이트를 편집하지 않고 엔진 아카이브로 새 속성을 제외합니다.
        FRunTargetState::StaticStruct()->SerializeItem(Archive, &PreviousPolicy, nullptr);
        if (!TestFalse(TEXT("The previous tagged policy serializes without the new property."), Archive.IsError())) return false;
    }
    FRunTargetState PreviousRestored;
    {
        FMemoryReader Reader(PreviousBytes);
        FPreviousLevelPolicyArchive Archive(Reader, false);
        FRunTargetState::StaticStruct()->SerializeItem(Archive, &PreviousRestored, nullptr);
        if (!TestFalse(TEXT("The engine loads the tagged policy with its new-field default."), Archive.IsError())) return false;
    }
    TestTrue(TEXT("Missing-field deserialization keeps the old roster, seed and policy valid without CSV migration."),
        PreviousRestored.LevelDesign.MinimumEnemyCount == 1 && RunLevelDesign::Validate(PreviousRestored, Error)
        && SameLevelDesignTarget(PreviousRestored, PreviousPolicy));
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("The target policy catalog rules and generated lineups serialize together"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("The frozen SaveGame restores"), Restored.Get())) return false;
    TestTrue(TEXT("Validation needs neither source CSV contents nor loadable synthetic assets"), RunLevelDesign::Validate(Restored->TargetRun, Error) && SameLevelDesignTarget(Restored->TargetRun, Save->TargetRun));
    const auto Reject = [this, &Error](FRunTargetState Invalid, const TCHAR* Label)
    {
        const FRunTargetState Before = Invalid;
        TestFalse(Label, RunLevelDesign::Validate(Invalid, Error));
        TestTrue(TEXT("Validation does not repair or mutate a malformed saved policy"), !Error.IsEmpty() && SameLevelDesignTarget(Invalid, Before));
    };
    FRunTargetState Invalid = Restored->TargetRun;
    Invalid.LevelDesign.MinimumEnemyCount = 0;
    Reject(Invalid, TEXT("A zero minimum enemy count is rejected"));
    Invalid = Restored->TargetRun;
    Invalid.LevelDesign.MinimumEnemyCount = 3;
    Reject(Invalid, TEXT("An unsupported minimum enemy count is rejected"));
    Invalid = Restored->TargetRun;
    Invalid.LevelDesign.MinimumEnemyCount = 1;
    Reject(Invalid, TEXT("Changing the frozen minimum cannot silently shrink saved rosters"));
    Invalid = Restored->TargetRun;
    Invalid.Groups[0].EnemyRoster[0].MaxHP += 0.25f;
    Reject(Invalid, TEXT("A finite fractional HP edit is rejected by exact seeded reconstruction"));
    Invalid = Restored->TargetRun;
    Invalid.Groups[0].EnemyRoster[0].Speed += 0.25f;
    Reject(Invalid, TEXT("A finite fractional speed edit is rejected"));
    Invalid = Restored->TargetRun;
    Invalid.Groups[0].EnemyRoster[0].MaxHP = std::numeric_limits<float>::infinity();
    TestFalse(TEXT("Nonfinite saved combat stats are rejected"), RunLevelDesign::Validate(Invalid, Error));
    Invalid = Restored->TargetRun;
    Invalid.Groups.Last().EnemyRoster[1] = Invalid.Groups.Last().EnemyRoster[0];
    Reject(Invalid, TEXT("A duplicated saved monster is rejected"));
    Invalid = Restored->TargetRun;
    Invalid.Groups[0].EnemyClasses[0] = FSoftClassPath(TEXT("/Game/User_JeHoon/Validation/T12/BP_Changed.BP_Changed_C"));
    Reject(Invalid, TEXT("Class slots cannot diverge from their generated stat roster"));
    Invalid = Restored->TargetRun;
    Invalid.Groups[0].Opponent.Members.AddDefaulted();
    Reject(Invalid, TEXT("기본 Run에 미리 생성한 상대를 끼워 넣을 수 없다"));
    Invalid = Restored->TargetRun;
    ++Invalid.Groups[0].GoldChoices[0];
    Reject(Invalid, TEXT("Saved reward endpoints must match frozen rules"));
    Invalid = Restored->TargetRun;
    Invalid.LevelDesign.PartySize = 0;
    Reject(Invalid, TEXT("참가 인원이 없는 저장은 거부"));
    Invalid = Restored->TargetRun;
    Invalid.LevelDesign.PartySize = 1;
    TestTrue(TEXT("시작 인원을 변경해도 고정 편성은 동일"), RunLevelDesign::Validate(Invalid, Error));
    Invalid.LevelDesign.bFixedPartyBalance = false;
    Reject(Invalid, TEXT("소규모 파티 보정을 다시 켜면 저장된 4인 편성과 일치하지 않는다"));
    Invalid = Restored->TargetRun;
    Invalid.LevelDesign.SchemaVersion = 2;
    Reject(Invalid, TEXT("Unknown policy versions are rejected"));
    return true;
}

#endif
