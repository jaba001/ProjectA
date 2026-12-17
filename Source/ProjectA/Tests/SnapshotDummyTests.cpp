#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Math/RandomStream.h"
#include "Profession/ProfessionBase.h"
#include "Tests/SnapshotTestHelpers.h"
#include "Unit/UnitDataRules.h"

namespace
{
    bool SameFirstMemberStats(const FPartySnapshot& Left, const FPartySnapshot& Right)
    {
        return FPartySnapshotStats::StaticStruct()->CompareScriptStruct(&Left.Members[0].Stats, &Right.Members[0].Stats, 0);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnapshotDummyStageTableTest, "ProjectA.Snapshot.Dummy.StageTableAndFrozenValues", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnapshotDummyStageTableTest::RunTest(const FString& Parameters)
{
    const TArray<FRunLevelRule> Rules = SnapshotTests::MakeLevelRules();
    const FName ClassIds[] = {TEXT("Warrior"), TEXT("Archer"), TEXT("Mage"), TEXT("Rogue")};
    const TArray<FName> DefaultSkills = {TEXT("DefaultAttack")};
    const int32 Seed = 271828;
    TArray<FRunItemDefinition> ItemCatalog;
    FText Error;
    if (!TestTrue(TEXT("The production item catalog loads"), RunItemShopCatalog::Load(ItemCatalog, Error))) return false;
    const URunEquipmentCatalog& Equipment = URunEquipmentCatalog::Get();
    const auto FindItem = [&ItemCatalog](FName Id)
    {
        return ItemCatalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
    };
    FSnapshotDummyItems Items;
    for (int32 PartySize = 1; PartySize <= 4; ++PartySize)
    {
        for (int32 Stage = 1; Stage <= Rules.Num(); ++Stage)
        {
            const FRunLevelRule& Rule = Rules[Stage - 1];
            FPartySnapshot Dummy;
            const bool bBuilt = SnapshotDummy::Build(SnapshotTests::MakeDummyRequest(Stage, PartySize, Seed), Rules, Items, Dummy);
            if (!TestTrue(TEXT("Every stage of the table builds for every supported party size"), bBuilt)) return false;
            TestEqual(TEXT("One opponent stands for each original party member"), Dummy.Members.Num(), PartySize);
            TestEqual(TEXT("A new dummy names its stage and level"), Dummy.SnapshotId, FName(*FString::Printf(TEXT("LocalDummy_Stage%02d_Level%02d"), Stage, Stage)));
            for (int32 Slot = 0; Slot < Dummy.Members.Num(); ++Slot)
            {
                const FPartySnapshotMember& Member = Dummy.Members[Slot];
                const UProfessionBase* Profession = UProfessionBase::FindProfession(ClassIds[Slot]);
                if (!TestNotNull(TEXT("Every dummy slot uses a playable profession"), Profession)) return false;
                TestEqual(TEXT("Slots fill in warrior, archer, mage, rogue order"), Member.ClassId, ClassIds[Slot]);
                TestEqual(TEXT("Member IDs follow the slot"), Member.MemberId, FName(*FString::Printf(TEXT("Opponent_%02d"), Slot + 1)));
                TestEqual(TEXT("Formation follows the slot"), Member.FormationSlot, Slot);
                TestTrue(TEXT("The name shows the stage"), Member.CharacterName.EndsWith(FString::Printf(TEXT(" %d"), Stage)));
                TestTrue(TEXT("A dummy starts with the default attack"), Member.SkillIds == DefaultSkills);
                // Compare exactly: saved Runs are validated against these values without tolerance.
                // 정확히 비교합니다. 저장된 Run은 이 값들과 오차 없이 대조됩니다.
                TestTrue(TEXT("HP is the stage row's Snapshot HP and starts full"), Member.Stats.MaxHP == Rule.SnapshotHP && Member.Stats.CurrentHP == Rule.SnapshotHP);
                TestTrue(TEXT("Speed is profession speed plus the stage row's bonus"), Member.Stats.Speed == Profession->Speed + Rule.SnapshotSpeed);
                TestTrue(TEXT("Strength grows one point per stage"), Member.Stats.Strength == Profession->Strength + static_cast<float>(Stage));
                TestTrue(TEXT("Intelligence grows one point per stage"), Member.Stats.Intelligence == Profession->Intelligence + static_cast<float>(Stage));
                const int32 ExpectedMP = RunRecoveryRules::GetMaxMPValue(Member.Stats.Intelligence);
                TestTrue(TEXT("MP follows intelligence and starts full"), Member.Stats.MaxMP == ExpectedMP && Member.Stats.CurrentMP == ExpectedMP);
                // The frozen Run contract: grade (stage - 1) * 4 / rows, seeded by the Run seed, stage and slot.
                // 고정 Run 계약: 등급은 (회차 - 1) * 4 / 행 수이며 Run 시드·회차·슬롯으로 시드를 정합니다.
                FRandomStream ItemRandom(Seed ^ ((Stage - 1) * 7919 + Slot * 104729 + 1));
                TArray<FName> ExpectedItems;
                SnapshotLoadout::PickItems(ClassIds[Slot], (Stage - 1) * 4 / Rules.Num(), ItemRandom, ItemCatalog, ExpectedItems);
                TestTrue(TEXT("Equipment keeps the frozen Run's grade and seed formula"), Member.EquipmentIds == ExpectedItems);
                for (FName ItemId : Member.EquipmentIds)
                {
                    const FRunItemDefinition* Item = FindItem(ItemId);
                    if (!TestNotNull(TEXT("더미 장비는 카탈로그에 존재"), Item)) return false;
                    TestTrue(TEXT("더미 장비는 공통품만 추첨"), Item->Tags.HasTag(RunItemCatalog::GetCommonTag()));
                }
                // Catalog IDs no longer imply weapon type. Check each hand against its profession's starting profile.
                // 카탈로그 ID로 무기 종류를 추정하지 않고 직업별 시작 장비의 손마다 실제 프로필을 대조합니다.
                if (!TestFalse(TEXT("직업별 시작 무기 보유"), Profession->StartingEquipment.IsEmpty())) return false;
                for (int32 Hand = 0; Hand < Profession->StartingEquipment.Num(); ++Hand)
                {
                    const FRunItemDefinition* Base = FindItem(Profession->StartingEquipment[Hand].ItemId);
                    const FRunItemDefinition* Worn = Member.EquipmentIds.IsValidIndex(Hand) ? FindItem(Member.EquipmentIds[Hand]) : nullptr;
                    if (!TestNotNull(TEXT("직업별 시작 무기"), Base) || !TestNotNull(TEXT("더미가 착용한 무기"), Worn)) return false;
                    TestTrue(TEXT("더미가 실제 무기 착용"), Worn->Tags.HasTag(RunItemShopCatalog::GetWeaponTag()));
                    const FRunEquipmentProfile* BaseProfile = Equipment.ResolveProfile(*Base);
                    const FRunEquipmentProfile* WornProfile = Equipment.ResolveProfile(*Worn);
                    if (!TestNotNull(TEXT("시작 무기 프로필"), BaseProfile) || !TestNotNull(TEXT("더미 무기 프로필"), WornProfile)) return false;
                    if (BaseProfile != WornProfile)
                    {
                        // A different mesh grip must still fit the same hand, weapon type and stage grade.
                        // 메시 손잡이 설정이 달라도 같은 손의 장착 형태, 무기 종류와 구간 등급을 모두 지켜야 합니다.
                        const FGameplayTag Anchor = Profession->StartingEquipment[Hand].SlotTag;
                        const FGameplayTagContainer Occupied = URunEquipmentCatalog::GetOccupiedSlots(*BaseProfile, Anchor);
                        TestTrue(TEXT("더미의 손별 장비 형태 유지"), !Occupied.IsEmpty() && URunEquipmentCatalog::GetOccupiedSlots(*WornProfile, Anchor) == Occupied);
                        TestTrue(TEXT("직업 시작 무기의 종류 유지"), BaseProfile->RequiredTags.Matches(Worn->Tags) && WornProfile->RequiredTags.Matches(Base->Tags));
                        const TCHAR* Grades[] = {TEXT("흰색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
                        TestEqual(TEXT("다른 프로필의 무기는 구간 등급과 일치"), Worn->CatalogRarityTag, RunItemShopCatalog::ResolveRarityTag(Grades[(Stage - 1) * 4 / Rules.Num()]));
                    }
                    if (Stage == 1) TestTrue(TEXT("첫 회차에 기본 무기 우선"), Member.EquipmentIds.Contains(Base->ItemId));
                }
            }
        }
    }

    const FSnapshotDummyRequest Request = SnapshotTests::MakeDummyRequest(4, 4, Seed);
    FPartySnapshot First;
    FPartySnapshot Second;
    const bool bBuiltTwice = SnapshotDummy::Build(Request, Rules, Items, First) && SnapshotDummy::Build(Request, Rules, Items, Second);
    TestTrue(TEXT("The same request rebuilds the same opponent"), bBuiltTwice && SnapshotTests::SameSnapshot(First, Second));
    FPartySnapshot Rebuilt = First;
    const bool bRebuilt = SnapshotDummy::Build(Request, Rules, Items, Rebuilt);
    TestTrue(TEXT("Rebuilding a built opponent in place changes nothing"), bRebuilt && SnapshotTests::SameSnapshot(First, Rebuilt));

    FPartySnapshot Frozen = First;
    Frozen.SnapshotId = TEXT("FrozenOpponent");
    Frozen.Members[0].SkillIds = {TEXT("FrozenSkill")};
    Frozen.Members[0].EquipmentIds = {TEXT("FrozenItem")};
    const FPartySnapshot BeforeOtherSeed = Frozen;
    TestTrue(TEXT("Another seed can rebuild a frozen opponent"), SnapshotDummy::Build(SnapshotTests::MakeDummyRequest(4, 4, Seed + 1), Rules, Items, Frozen));
    TestTrue(TEXT("A frozen opponent keeps its ID, skills and equipment whatever the seed"), SnapshotTests::SameSnapshot(Frozen, BeforeOtherSeed));

    TArray<FSnapshotDummyRequest> InvalidRequests;
    InvalidRequests.Add(SnapshotTests::MakeDummyRequest(0, 4, Seed));
    InvalidRequests.Add(SnapshotTests::MakeDummyRequest(SnapshotDummy::MaxProgressStage + 1, 4, Seed));
    InvalidRequests.Add(SnapshotTests::MakeDummyRequest(4, 0, Seed));
    InvalidRequests.Add(SnapshotTests::MakeDummyRequest(4, 5, Seed));
    FPartySnapshot Kept = First;
    for (const FSnapshotDummyRequest& Invalid : InvalidRequests)
    {
        TestFalse(TEXT("A stage or party size out of range builds nothing"), SnapshotDummy::Build(Invalid, Rules, Items, Kept));
        TestTrue(TEXT("A rejected request leaves the snapshot untouched"), SnapshotTests::SameSnapshot(Kept, First));
    }
    const TArray<FRunLevelRule> NoRules;
    TestFalse(TEXT("An empty level table builds nothing"), SnapshotDummy::Build(Request, NoRules, Items, Kept));
    TestTrue(TEXT("A missing level table leaves the snapshot untouched"), SnapshotTests::SameSnapshot(Kept, First));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnapshotDummyLevelShiftTest, "ProjectA.Snapshot.Dummy.LevelShiftAndStagesPastTable", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnapshotDummyLevelShiftTest::RunTest(const FString& Parameters)
{
    const TArray<FRunLevelRule> Rules = SnapshotTests::MakeLevelRules();
    const int32 Seed = 314159;
    FSnapshotDummyItems Items;
    const UProfessionBase* Warrior = UProfessionBase::FindProfession(TEXT("Warrior"));
    if (!TestNotNull(TEXT("The warrior profession exists"), Warrior)) return false;
    // Builds a fresh one-warrior dummy and reports a failed build once.
    // 전사 한 명짜리 더미를 새로 만들며 생성 실패를 한 번 보고합니다.
    const auto BuildWarrior = [this, &Items, Seed](const TArray<FRunLevelRule>& LevelRules, int32 Stage, int32 Shift, FPartySnapshot& OutDummy)
    {
        OutDummy = FPartySnapshot();
        const bool bBuilt = SnapshotDummy::Build(SnapshotTests::MakeDummyRequest(Stage, 1, Seed, Shift), LevelRules, Items, OutDummy);
        return TestTrue(*FString::Printf(TEXT("Stage %d with level shift %d builds"), Stage, Shift), bBuilt);
    };

    FPartySnapshot Dummy;
    FPartySnapshot Other;
    if (!BuildWarrior(Rules, 3, 2, Dummy) || !BuildWarrior(Rules, 5, 0, Other)) return false;
    TestTrue(TEXT("A raised dummy takes the HP of the later row"), Dummy.Members[0].Stats.MaxHP == Rules[4].SnapshotHP);
    TestTrue(TEXT("A raised dummy has exactly the stats of the stage two rows later"), SameFirstMemberStats(Dummy, Other));
    TestTrue(TEXT("The name still shows the stage being played"), Dummy.Members[0].CharacterName.EndsWith(TEXT(" 3")));
    TestEqual(TEXT("The ID records both the stage and the level"), Dummy.SnapshotId, FName(TEXT("LocalDummy_Stage03_Level05")));

    if (!BuildWarrior(Rules, 3, -5, Dummy) || !BuildWarrior(Rules, 1, 0, Other)) return false;
    TestTrue(TEXT("A lowered dummy stops at the first row"), SameFirstMemberStats(Dummy, Other));
    TestEqual(TEXT("A lowered dummy records the first level"), Dummy.SnapshotId, FName(TEXT("LocalDummy_Stage03_Level01")));

    if (!BuildWarrior(Rules, 11, 0, Dummy)) return false;
    TestTrue(TEXT("The first stage past the table adds the table's last HP step"), Dummy.Members[0].Stats.MaxHP == Rules.Last().SnapshotHP + 5.0f);
    TestTrue(TEXT("The first stage past the table adds the table's last speed step"), Dummy.Members[0].Stats.Speed == Warrior->Speed + 10.0f);
    TestTrue(TEXT("Strength keeps growing one point per level past the table"), Dummy.Members[0].Stats.Strength == Warrior->Strength + 11.0f);
    if (!BuildWarrior(Rules, 14, 0, Dummy)) return false;
    TestTrue(TEXT("Each further stage repeats the last HP step"), Dummy.Members[0].Stats.MaxHP == Rules.Last().SnapshotHP + 20.0f);
    if (!BuildWarrior(Rules, 10, 3, Dummy) || !BuildWarrior(Rules, 13, 0, Other)) return false;
    TestTrue(TEXT("A shift past the table equals the later stage's strength"), SameFirstMemberStats(Dummy, Other));

    float PreviousHP = 0.0f;
    float PreviousStrength = 0.0f;
    for (int32 Stage = 1; Stage <= 30; ++Stage)
    {
        if (!BuildWarrior(Rules, Stage, 0, Dummy)) return false;
        TestTrue(TEXT("A later stage never has less HP"), Dummy.Members[0].Stats.MaxHP >= PreviousHP);
        TestTrue(TEXT("A later stage always has more strength"), Dummy.Members[0].Stats.Strength > PreviousStrength);
        PreviousHP = Dummy.Members[0].Stats.MaxHP;
        PreviousStrength = Dummy.Members[0].Stats.Strength;
    }

    TArray<FRunLevelRule> Falling = Rules;
    Falling.Last().SnapshotHP = Rules[8].SnapshotHP - 20.0f;
    if (!BuildWarrior(Falling, 12, 0, Dummy)) return false;
    TestTrue(TEXT("A falling last step never weakens stages past the table"), Dummy.Members[0].Stats.MaxHP == Falling.Last().SnapshotHP);
    const TArray<FRunLevelRule> Single = {Rules[0]};
    if (!BuildWarrior(Single, 7, 0, Dummy)) return false;
    TestTrue(TEXT("A one-row table has no step to repeat"), Dummy.Members[0].Stats.MaxHP == Rules[0].SnapshotHP);
    TestTrue(TEXT("A one-row table still grows strength by level"), Dummy.Members[0].Stats.Strength == Warrior->Strength + 7.0f);

    TArray<FRunItemDefinition> ItemCatalog;
    FText Error;
    if (!TestTrue(TEXT("The production item catalog loads"), RunItemShopCatalog::Load(ItemCatalog, Error))) return false;
    if (!BuildWarrior(Rules, 15, 0, Dummy)) return false;
    FRandomStream ItemRandom(Seed ^ (14 * 7919 + 1));
    TArray<FName> TopGradeItems;
    SnapshotLoadout::PickItems(TEXT("Warrior"), 3, ItemRandom, ItemCatalog, TopGradeItems);
    TestTrue(TEXT("Stages past the table keep the top item grade"), Dummy.Members[0].EquipmentIds == TopGradeItems);

    if (!BuildWarrior(Rules, 1, MAX_int32, Dummy)) return false;
    TestTrue(TEXT("An extreme upward shift keeps HP within stat limits"), UnitDataRules::IsValidMaxHP(Dummy.Members[0].Stats.MaxHP));
    TestTrue(TEXT("An extreme upward shift keeps strength within stat limits"), UnitDataRules::IsValidAttribute(Dummy.Members[0].Stats.Strength));
    if (!BuildWarrior(Rules, SnapshotDummy::MaxProgressStage, MIN_int32, Dummy)) return false;
    TestTrue(TEXT("An extreme downward shift stops at the first row"), Dummy.Members[0].Stats.MaxHP == Rules[0].SnapshotHP);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnapshotDummyProductionTest, "ProjectA.Snapshot.Dummy.ProductionRunAndCatalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnapshotDummyProductionTest::RunTest(const FString& Parameters)
{
    FText Error;
    FRunTargetState Initial;
    if (!TestTrue(TEXT("The native target Run definition builds its state"), GetDefault<UTargetRunDefinitionDataAsset>()->BuildState(Initial, Error))) return false;
    FRunTargetState State = Initial;
    if (!RunLevelDesign::Load(State, 4, Error))
    {
        AddError(FString::Printf(TEXT("The production level design did not freeze a four-member Run: %s"), *Error.ToString()));
        return false;
    }
    const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(State.OpponentCatalog.TryLoad());
    if (!TestNotNull(TEXT("The trusted opponent catalog loads"), Catalog)) return false;

    FSnapshotDummyItems Items;
    const int32 Seed = State.LevelDesign.Seed;
    // A new Run first builds with seed 0 to validate its inputs and keeps the equipment picked then,
    // so frozen dummies wear the seed-zero equipment whatever seed the Run draws afterwards.
    // 새 Run은 입력 검증을 위해 먼저 시드 0으로 만들고 그때 고른 장비를 유지하므로,
    // 고정 더미는 이후 Run이 뽑는 시드와 무관하게 시드 0의 장비를 착용합니다.
    for (int32 GroupIndex = 0; GroupIndex < State.Groups.Num(); ++GroupIndex)
    {
        FPartySnapshot Expected = Initial.Groups[GroupIndex].Opponent;
        const bool bBuilt = SnapshotDummy::Build(SnapshotTests::MakeDummyRequest(GroupIndex + 1, 4, 0), State.LevelDesign.Rules, Items, Expected);
        TestTrue(TEXT("A frozen Run opponent is the unshifted dummy of its stage with seed-zero equipment"), bBuilt && SnapshotTests::SameSnapshot(Expected, State.Groups[GroupIndex].Opponent));
    }

    // Stages inside and past the production table, lowered, unshifted and raised, must all be spawnable opponents.
    // 실제 표 안팎의 회차를 낮춤·보정 없음·높임으로 만든 더미가 모두 생성 가능한 상대여야 합니다.
    const int32 Stages[] = {1, 5, 10, 11, 14};
    const int32 Shifts[] = {-3, 0, 3};
    for (const int32 Stage : Stages)
    {
        for (const int32 Shift : Shifts)
        {
            FPartySnapshot Dummy;
            Dummy.ContentVersion = Catalog->ContentVersion;
            const bool bBuilt = SnapshotDummy::Build(SnapshotTests::MakeDummyRequest(Stage, 4, Seed, Shift), State.LevelDesign.Rules, Items, Dummy);
            if (bBuilt && Catalog->ValidateForEncounter(Dummy, 4, Error)) continue;
            AddError(FString::Printf(TEXT("Stage %d with level shift %d is not a spawnable opponent: %s"), Stage, Shift, *Error.ToString()));
        }
    }
    return true;
}

#endif
