#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "Game/Snapshot/PartySnapshotSelectionLibrary.h"
#include "Game/Snapshot/PartySnapshotSaveGame.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "GAS/Ability/GA_AreaAttack.h"
#include "GAS/Ability/GA_DefaultAttack.h"
#include "Kismet/GameplayStatics.h"
#include "NativeGameplayTags.h"
#include "Tests/SnapshotTestHelpers.h"
#include "Unit/EnemyUnit.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

namespace
{
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SnapshotSelectionAllowed, "Validation.Snapshot.Allowed");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SnapshotSelectionExcluded, "Validation.Snapshot.Excluded");

    struct FSnapshotCatalogFixture
    {
        UOpponentSnapshotCatalogDataAsset* Catalog = NewObject<UOpponentSnapshotCatalogDataAsset>();
        USkillDefinitionDataAsset* BasicAttack = NewObject<USkillDefinitionDataAsset>(Catalog);
        USkillDefinitionDataAsset* AreaAttack = NewObject<USkillDefinitionDataAsset>(Catalog);
        FPartySnapshot Snapshot;

        FSnapshotCatalogFixture()
        {
            Catalog->EnemyClasses.Add(TEXT("Archer"), AEnemyUnit::StaticClass());
            BasicAttack->SkillId = TEXT("BasicAttack");
            BasicAttack->AbilityClass = UGA_DefaultAttack::StaticClass();
            AreaAttack->SkillId = TEXT("AreaAttack");
            AreaAttack->AbilityClass = UGA_AreaAttack::StaticClass();
            AreaAttack->AreaType = ESkillAreaType::AroundTarget;
            AreaAttack->AreaRadiusCm = 200.f;
            Catalog->Skills.Add(BasicAttack->SkillId, BasicAttack);
            Catalog->Skills.Add(AreaAttack->SkillId, AreaAttack);
            Snapshot.SnapshotId = TEXT("CatalogTest");
            FPartySnapshotMember& Member = Snapshot.Members.AddDefaulted_GetRef();
            Member.MemberId = TEXT("Archer_01");
            Member.ClassId = TEXT("Archer");
            Member.CharacterName = TEXT("Snapshot Archer");
            Member.FormationSlot = 2;
            Member.SkillIds = { BasicAttack->SkillId, AreaAttack->SkillId };
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpponentSnapshotCatalogValidationTest, "ProjectA.Snapshot.CatalogValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOpponentSnapshotCatalogValidationTest::RunTest(const FString& Parameters)
{
    FSnapshotCatalogFixture Fixture;
    FText Error = FText::FromString(TEXT("Previous error"));
    TestTrue(TEXT("Trusted class and skill identifiers allow encounter execution"), Fixture.Catalog->ValidateForEncounter(Fixture.Snapshot, 4, Error));
    TestTrue(TEXT("Successful validation clears an earlier error"), Error.IsEmpty());

    FPartySnapshot Candidate = Fixture.Snapshot;
    Candidate.Members[0].ClassId = TEXT("UnknownClass");
    TestFalse(TEXT("Unknown class cannot select a fallback enemy"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));
    TestFalse(TEXT("Unknown class explains the rejection"), Error.IsEmpty());
    Candidate = Fixture.Snapshot;
    Candidate.Members[0].SkillIds[1] = TEXT("UnknownSkill");
    TestFalse(TEXT("Unknown skill cannot silently change the opponent build"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));

    USkillDefinitionDataAsset* Alias = NewObject<USkillDefinitionDataAsset>(Fixture.Catalog);
    Alias->SkillId = TEXT("BasicAttackAlias");
    Alias->AbilityClass = UGA_DefaultAttack::StaticClass();
    Fixture.Catalog->Skills.Add(Alias->SkillId, Alias);
    Candidate = Fixture.Snapshot;
    Candidate.Members[0].SkillIds[1] = Alias->SkillId;
    TestTrue(TEXT("Distinct skill identifiers remain structurally valid storage data"), UPartySnapshotLibrary::ValidateSnapshot(Candidate, Error));
    TestTrue(TEXT("Distinct authored skills may share a retired ability class"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));
    Fixture.Catalog->Skills.Add(TEXT("SameAssetAlias"), Fixture.BasicAttack);
    Candidate.Members[0].SkillIds[1] = TEXT("SameAssetAlias");
    TestTrue(TEXT("Catalog aliases remain structurally distinct snapshot identifiers"), UPartySnapshotLibrary::ValidateSnapshot(Candidate, Error));
    TestFalse(TEXT("Two catalog identifiers cannot duplicate one resolved skill asset"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));

    Candidate = Fixture.Snapshot;
    ++Candidate.SchemaVersion;
    TestFalse(TEXT("Unsupported snapshot schema cannot execute"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));
    Candidate = Fixture.Snapshot;
    ++Candidate.ContentVersion;
    TestTrue(TEXT("Storage can retain another positive content version"), UPartySnapshotLibrary::ValidateSnapshot(Candidate, Error));
    TestFalse(TEXT("Mismatched content version cannot execute with this catalog"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));
    Fixture.Catalog->ContentVersion = 0;
    TestFalse(TEXT("An invalid catalog version cannot execute"), Fixture.Catalog->ValidateForEncounter(Fixture.Snapshot, 4, Error));
    Fixture.Catalog->ContentVersion = Fixture.Snapshot.ContentVersion;

    Candidate = Fixture.Snapshot;
    Candidate.Members[0].EquipmentIds.Add(TEXT("Weapon_Sword_White"));
    TestTrue(TEXT("Storage preserves equipment identifiers"), UPartySnapshotLibrary::ValidateSnapshot(Candidate, Error));
    TestTrue(TEXT("Catalog equipment executes like a party member's loadout"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));
    Candidate = Fixture.Snapshot;
    Candidate.Members[0].TacticsId = TEXT("Defensive");
    TestTrue(TEXT("Storage preserves a future tactics identifier"), UPartySnapshotLibrary::ValidateSnapshot(Candidate, Error));
    TestFalse(TEXT("Unsupported tactics cannot be silently ignored during execution"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));

    Candidate = Fixture.Snapshot;
    Candidate.Members[0].Stats.CurrentHP = 0.0f;
    TestTrue(TEXT("Storage can preserve a defeated party member"), UPartySnapshotLibrary::ValidateSnapshot(Candidate, Error));
    TestFalse(TEXT("Zero HP cannot spawn a living opponent"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));
    Candidate = Fixture.Snapshot;
    Candidate.Members[0].FormationSlot = -1;
    TestFalse(TEXT("Negative formation cannot execute"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));
    TestFalse(TEXT("A formation index equal to arena slot count cannot execute"), Fixture.Catalog->ValidateForEncounter(Fixture.Snapshot, 2, Error));
    TestFalse(TEXT("An arena with no slots cannot execute"), Fixture.Catalog->ValidateForEncounter(Fixture.Snapshot, 0, Error));
    Candidate = Fixture.Snapshot;
    Candidate.Members[0].FormationSlot = 3;
    TestTrue(TEXT("The final supported formation slot can execute"), Fixture.Catalog->ValidateForEncounter(Candidate, 4, Error));
    Candidate.Members[0].FormationSlot = 4;
    TestFalse(TEXT("Storage formation bounds remain enforced even with a larger arena"), Fixture.Catalog->ValidateForEncounter(Candidate, 8, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpponentSnapshotSkillResolutionTest, "ProjectA.Snapshot.SkillResolution", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOpponentSnapshotSkillResolutionTest::RunTest(const FString& Parameters)
{
    FSnapshotCatalogFixture Fixture;
    FPartySnapshotMember Member = Fixture.Snapshot.Members[0];
    Member.SkillIds = { Fixture.AreaAttack->SkillId, Fixture.BasicAttack->SkillId };
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Resolved;
    FText Error = FText::FromString(TEXT("Previous error"));
    if (!TestTrue(TEXT("Ordered skill identifiers resolve through the trusted catalog"), Fixture.Catalog->ResolveSkills(Member, Resolved, Error)))
    {
        return false;
    }
    TestTrue(TEXT("Successful skill resolution clears an earlier error"), Error.IsEmpty());
    if (!TestEqual(TEXT("Every requested skill is resolved"), Resolved.Num(), 2))
    {
        return false;
    }
    TestEqual(TEXT("The first identifier retains the default attack position"), Resolved[0].Get(), Fixture.AreaAttack);
    TestEqual(TEXT("The second identifier retains its slot position"), Resolved[1].Get(), Fixture.BasicAttack);

    const TArray<TObjectPtr<USkillDefinitionDataAsset>> Previous = Resolved;
    for (FName DeletedId : {FName(TEXT("SweepingStrike")), FName(TEXT("AOE")), FName(TEXT("RangedAttack"))})
    {
        Fixture.Catalog->Skills.Add(DeletedId, Fixture.AreaAttack);
        Member.SkillIds = {Fixture.BasicAttack->SkillId, DeletedId};
        TestFalse(TEXT("Each deleted identifier cannot resolve even when a catalog still maps it to a valid skill"), Fixture.Catalog->ResolveSkills(Member, Resolved, Error));
        TestTrue(TEXT("Each deleted identifier preserves the caller's previous loadout"), Resolved == Previous);
        TestFalse(TEXT("Each deleted identifier explains rejection"), Error.IsEmpty());
    }
    Member.SkillIds = { Fixture.BasicAttack->SkillId, TEXT("MissingAfterValidSkill") };
    TestFalse(TEXT("A later unresolved identifier rejects the whole skill list"), Fixture.Catalog->ResolveSkills(Member, Resolved, Error));
    TestTrue(TEXT("Partial resolution preserves the caller's previous loadout"), Resolved == Previous);
    TestFalse(TEXT("Failed skill resolution explains the rejection"), Error.IsEmpty());

    Member.SkillIds.Reset();
    TestFalse(TEXT("An empty skill list cannot execute"), Fixture.Catalog->ResolveSkills(Member, Resolved, Error));
    TestTrue(TEXT("Empty input preserves the caller's previous loadout"), Resolved == Previous);
    Member.SkillIds.Init(Fixture.BasicAttack->SkillId, 6);
    TestFalse(TEXT("Six duplicate identifiers cannot execute"), Fixture.Catalog->ResolveSkills(Member, Resolved, Error));
    TestTrue(TEXT("Duplicate skill slots preserve the caller's previous loadout"), Resolved == Previous);

    Member.SkillIds = { Fixture.BasicAttack->SkillId, Fixture.BasicAttack->SkillId };
    TestFalse(TEXT("Duplicate skill asset resolution cannot collapse two slots into one"), Fixture.Catalog->ResolveSkills(Member, Resolved, Error));
    TestTrue(TEXT("Duplicate skill asset rejection preserves the caller's previous loadout"), Resolved == Previous);
    // MP 0 is a valid free skill; only costs above 100 are invalid content.
    // MP 0은 유효한 무료 스킬이며 100을 넘는 비용만 잘못된 콘텐츠입니다.
    Fixture.AreaAttack->MPCost = 101;
    Member.SkillIds = { Fixture.BasicAttack->SkillId, Fixture.AreaAttack->SkillId };
    TestFalse(TEXT("Invalid trusted skill content still cannot execute"), Fixture.Catalog->ResolveSkills(Member, Resolved, Error));
    TestTrue(TEXT("Invalid trusted content preserves the caller's previous loadout"), Resolved == Previous);
    FCombatRoundSkill InvalidDefinition;
    FText AssetError;
    Fixture.AreaAttack->ResolveRoundSkill(InvalidDefinition, AssetError);
    TestEqual(TEXT("Catalog propagates the exact round definition error"), Error.ToString(), AssetError.ToString());
    Fixture.AreaAttack->bUseRoundDefinition = true;
    Fixture.AreaAttack->AbilityClass = nullptr;
    Fixture.AreaAttack->RoundDefinition.Kind = ECombatRoundSkillKind::Wait;
    Fixture.AreaAttack->RoundDefinition.Approach = ECombatRoundApproach::None;
    Fixture.AreaAttack->RoundDefinition.MPCost = 0;
    Fixture.AreaAttack->RoundDefinition.Power = 0.0f;
    TestTrue(TEXT("Explicit round profile resolves without an executable ability class"), Fixture.Catalog->ResolveSkills(Member, Resolved, Error));
    TestEqual(TEXT("Explicit profile preserves its ordered data asset"), Resolved[1].Get(), Fixture.AreaAttack);
    TestTrue(TEXT("Snapshot encounter accepts a trusted null-GA round profile"), Fixture.Catalog->ValidateForEncounter(Fixture.Snapshot, 4, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartySnapshotCandidateSelectionTest, "ProjectA.Snapshot.CandidateSelection.InMemory", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartySnapshotCandidateSelectionTest::RunTest(const FString& Parameters)
{
    FSnapshotCatalogFixture Fixture;
    FPartySnapshotCandidate Valid;
    Valid.Snapshot = Fixture.Snapshot;
    Valid.Snapshot.Members[0].Stats.CurrentHP = 37.0f;
    Valid.ProgressStage = 7;
    Valid.Tags.AddTag(TAG_SnapshotSelectionAllowed);
    TArray<FPartySnapshotCandidate> Candidates;
    FPartySnapshotCandidate Rejected = Valid;
    Rejected.Snapshot.SnapshotId = TEXT("WrongVersion");
    ++Rejected.Snapshot.ContentVersion;
    Candidates.Add(Rejected);
    Rejected = Valid;
    Rejected.Snapshot.SnapshotId = TEXT("WrongStage");
    ++Rejected.ProgressStage;
    Candidates.Add(Rejected);
    Rejected = Valid;
    Rejected.Snapshot.SnapshotId = TEXT("WrongTags");
    Rejected.Tags.Reset();
    Rejected.Tags.AddTag(TAG_SnapshotSelectionExcluded);
    Candidates.Add(Rejected);
    Rejected = Valid;
    Rejected.Snapshot.SnapshotId = TEXT("DeadOpponent");
    Rejected.Snapshot.Members[0].Stats.CurrentHP = 0.0f;
    Candidates.Add(Rejected);
    Rejected = Valid;
    Rejected.Snapshot.SnapshotId = TEXT("UntrustedClass");
    Rejected.Snapshot.Members[0].ClassId = TEXT("/Game/Untrusted/BP_Opponent.BP_Opponent_C");
    Candidates.Add(Rejected);
    Rejected = Valid;
    Rejected.Snapshot.SnapshotId = TEXT("UnknownSkill");
    Rejected.Snapshot.Members[0].SkillIds = {TEXT("UnknownSkill")};
    Candidates.Add(Rejected);
    Rejected = Valid;
    Rejected.Snapshot.SnapshotId = TEXT("UnsupportedSchema");
    ++Rejected.Snapshot.SchemaVersion;
    Candidates.Add(Rejected);

    const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchTag(TAG_SnapshotSelectionAllowed);
    FRandomStream Random(731);
    FPartySnapshot Selected = Fixture.Snapshot;
    Selected.SnapshotId = TEXT("PreviousSelection");
    const FPartySnapshot Previous = Selected;
    FText Error;
    TestFalse(TEXT("A pool without a compatible living trusted opponent is rejected"), UPartySnapshotSelectionLibrary::SelectOpponent(Candidates, Fixture.Catalog, 7, Query, 4, Random, Selected, Error));
    TestTrue(TEXT("Rejected pools preserve the previous selection"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &Previous, 0));
    TestEqual(TEXT("Rejected pools do not consume the seeded draw"), Random.GetCurrentSeed(), 731);
    TestFalse(TEXT("Rejected pools explain why no selection was made"), Error.IsEmpty());

    Candidates.Add(Valid);
    TestTrue(TEXT("The matching living candidate is selected through the trusted catalog"), UPartySnapshotSelectionLibrary::SelectOpponent(Candidates, Fixture.Catalog, 7, Query, 4, Random, Selected, Error));
    TestTrue(TEXT("Selection preserves the complete submitted stats, ordered skills and formation"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &Valid.Snapshot, 0));
    TestTrue(TEXT("Successful selection clears prior failure text"), Error.IsEmpty());
    Selected.Members[0].Stats.CurrentHP = 1.0f;
    TestEqual(TEXT("Changing the selected value cannot consume the candidate owner's stored HP"), Candidates.Last().Snapshot.Members[0].Stats.CurrentHP, 37.0f);

    Candidates.Add(Valid);
    const FPartySnapshot BeforeDuplicate = Selected;
    const int32 BeforeDuplicateSeed = Random.GetCurrentSeed();
    TestFalse(TEXT("Duplicate eligible snapshot IDs cannot bias the uniform draw"), UPartySnapshotSelectionLibrary::SelectOpponent(Candidates, Fixture.Catalog, 7, Query, 4, Random, Selected, Error));
    TestTrue(TEXT("Duplicate rejection preserves the previous selection"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &BeforeDuplicate, 0));
    TestEqual(TEXT("Duplicate rejection preserves the random stream"), Random.GetCurrentSeed(), BeforeDuplicateSeed);
    TestFalse(TEXT("Missing trusted catalogs cannot select an opponent"), UPartySnapshotSelectionLibrary::SelectOpponent(Candidates, nullptr, 7, Query, 4, Random, Selected, Error));
    TestFalse(TEXT("Unspecified progress stages cannot select an opponent"), UPartySnapshotSelectionLibrary::SelectOpponent(Candidates, Fixture.Catalog, INDEX_NONE, Query, 4, Random, Selected, Error));
    TestFalse(TEXT("Unsupported formation slot counts cannot select an opponent"), UPartySnapshotSelectionLibrary::SelectOpponent(Candidates, Fixture.Catalog, 7, Query, 5, Random, Selected, Error));

    Candidates = {Valid, Valid};
    Candidates[1].Snapshot.SnapshotId = TEXT("SecondEligible");
    FRandomStream SelectionRandom(961);
    FRandomStream ReplayRandom(961);
    FPartySnapshot Replayed;
    if (!TestTrue(TEXT("Multiple valid opponents can be selected with a saved seed"), UPartySnapshotSelectionLibrary::SelectOpponent(Candidates, Fixture.Catalog, 7, Query, 4, SelectionRandom, Selected, Error))) return false;
    if (!TestTrue(TEXT("The same pool and seed can reproduce a local selection"), UPartySnapshotSelectionLibrary::SelectOpponent(Candidates, Fixture.Catalog, 7, Query, 4, ReplayRandom, Replayed, Error))) return false;
    TestTrue(TEXT("Selection resolves back to an eligible submitted snapshot"), Candidates.ContainsByPredicate([&Selected](const FPartySnapshotCandidate& Candidate) { return FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &Candidate.Snapshot, 0); }));
    TestTrue(TEXT("Replaying the draw preserves the complete selected opponent"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &Replayed, 0));
    TestEqual(TEXT("Replayed selection advances the random stream identically"), SelectionRandom.GetCurrentSeed(), ReplayRandom.GetCurrentSeed());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartySnapshotConsumableBoundaryTest, "ProjectA.Snapshot.ConsumableBoundary", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartySnapshotConsumableBoundaryTest::RunTest(const FString& Parameters)
{
    FSnapshotCatalogFixture Fixture;
    FText Error;
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Resolved;
    if (!TestTrue(TEXT("Ordinary trusted skills resolve before the boundary check"), Fixture.Catalog->ResolveSkills(Fixture.Snapshot.Members[0], Resolved, Error))) return false;
    const TArray<TObjectPtr<USkillDefinitionDataAsset>> Previous = Resolved;
    USkillDefinitionDataAsset* Consumable = NewObject<USkillDefinitionDataAsset>(Fixture.Catalog);
    Consumable->SkillId = TEXT("ConsumableAlias");
    Consumable->bUseRoundDefinition = true;
    Consumable->RoundDefinition.Kind = ECombatRoundSkillKind::Wait;
    Consumable->RoundDefinition.Approach = ECombatRoundApproach::None;
    Consumable->RoundDefinition.MPCost = 0;
    Consumable->RoundDefinition.Power = 0.f;
    Consumable->RoundDefinition.EffectTags.AddTag(RunRecoveryRules::GetHealingItemTag());
    FCombatRoundSkill ConsumableProfile;
    if (!TestTrue(TEXT("The fixture has a valid round profile carrying the consumable child tag"), Consumable->ResolveRoundSkill(ConsumableProfile, Error))) return false;
    Fixture.Catalog->Skills.Add(Consumable->SkillId, Consumable);
    Fixture.Snapshot.Members[0].SkillIds.Add(Consumable->SkillId);
    TestTrue(TEXT("Opaque snapshot storage does not resolve catalog skill semantics"), UPartySnapshotLibrary::ValidateSnapshot(Fixture.Snapshot, Error));
    TestFalse(TEXT("Consumable tags cannot enter an opponent's ordinary skill slots"), Fixture.Catalog->ResolveSkills(Fixture.Snapshot.Members[0], Resolved, Error));
    TestTrue(TEXT("A late consumable rejection preserves the complete previous resolved list"), Resolved == Previous);
    TestFalse(TEXT("Encounter validation rejects quantity-free consumable execution"), Fixture.Catalog->ValidateForEncounter(Fixture.Snapshot, 4, Error));
    FPartySnapshotCandidate Candidate;
    Candidate.Snapshot = Fixture.Snapshot;
    Candidate.ProgressStage = 3;
    FPartySnapshot Selected;
    Selected.SnapshotId = TEXT("PreservedBeforeConsumable");
    const FPartySnapshot PreviousSelection = Selected;
    FRandomStream Random(213);
    TestFalse(TEXT("The candidate selector also rejects consumable-bearing opponents"), UPartySnapshotSelectionLibrary::SelectOpponent({Candidate}, Fixture.Catalog, 3, FGameplayTagQuery(), 4, Random, Selected, Error));
    TestTrue(TEXT("Consumable rejection preserves the prior selection"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &PreviousSelection, 0));
    TestEqual(TEXT("Consumable rejection preserves the draw seed"), Random.GetCurrentSeed(), 213);

    Fixture.Snapshot.Members[0].SkillIds.Reset();
    for (int32 Index = 0; Index < 6; ++Index)
    {
        USkillDefinitionDataAsset* Skill = NewObject<USkillDefinitionDataAsset>(Fixture.Catalog);
        Skill->SkillId = FName(*FString::Printf(TEXT("TrustedOrderedSkill_%d"), Index));
        Skill->AbilityClass = UGA_DefaultAttack::StaticClass();
        Fixture.Catalog->Skills.Add(Skill->SkillId, Skill);
        Fixture.Snapshot.Members[0].SkillIds.Add(Skill->SkillId);
    }
    if (!TestTrue(TEXT("Six distinct trusted nonconsumable skills retain the current unlimited loadout contract"), Fixture.Catalog->ResolveSkills(Fixture.Snapshot.Members[0], Resolved, Error))) return false;
    TestEqual(TEXT("No former five-skill limit truncates the opponent loadout"), Resolved.Num(), 6);
    for (int32 Index = 0; Index < Resolved.Num(); ++Index) TestEqual(TEXT("Every skill retains its submitted order"), Resolved[Index]->SkillId, Fixture.Snapshot.Members[0].SkillIds[Index]);
    TestTrue(TEXT("The extended ordinary loadout remains encounter-compatible"), Fixture.Catalog->ValidateForEncounter(Fixture.Snapshot, 4, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartySnapshotLocalSlotSelectionTest, "ProjectA.Snapshot.CandidateSelection.LocalSlots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartySnapshotLocalSlotSelectionTest::RunTest(const FString& Parameters)
{
    struct FSnapshotSelectionSlot
    {
        const FName Id = FName(*(TEXT("T14_Selection_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));

        ~FSnapshotSelectionSlot()
        {
            UGameplayStatics::DeleteGameInSlot(UPartySnapshotLibrary::GetSaveSlotName(Id), 0);
        }
    };

    FSnapshotCatalogFixture Fixture;
    TStrongObjectPtr<UOpponentSnapshotCatalogDataAsset> KeepCatalog(Fixture.Catalog);
    FSnapshotSelectionSlot FirstSlot;
    FSnapshotSelectionSlot SecondSlot;
    FSnapshotSelectionSlot MissingSlot;
    FSnapshotSelectionSlot InvalidSlot;
    FText Error;
    FPartySnapshot First = Fixture.Snapshot;
    First.SnapshotId = TEXT("StoredFirstOpponent");
    First.Members[0].Stats.CurrentHP = 37.f;
    FPartySnapshot Second = First;
    Second.SnapshotId = TEXT("StoredSecondOpponent");
    Second.Members[0].Stats.CurrentHP = 63.f;
    if (!TestTrue(TEXT("The first disposable opponent is saved"), UPartySnapshotLibrary::SaveSnapshot(FirstSlot.Id, First, Error))) return false;
    if (!TestTrue(TEXT("The second disposable opponent is saved"), UPartySnapshotLibrary::SaveSnapshot(SecondSlot.Id, Second, Error))) return false;
    TArray<uint8> FirstBytes;
    TArray<uint8> SecondBytes;
    if (!TestTrue(TEXT("The first original save bytes are captured"), UGameplayStatics::LoadDataFromSlot(FirstBytes, UPartySnapshotLibrary::GetSaveSlotName(FirstSlot.Id), 0))) return false;
    if (!TestTrue(TEXT("The second original save bytes are captured"), UGameplayStatics::LoadDataFromSlot(SecondBytes, UPartySnapshotLibrary::GetSaveSlotName(SecondSlot.Id), 0))) return false;
    FPartySnapshotSlotCandidate FirstEntry;
    FirstEntry.SlotId = FirstSlot.Id;
    FirstEntry.ProgressStage = 7;
    FirstEntry.Tags.AddTag(TAG_SnapshotSelectionAllowed);
    FPartySnapshotSlotCandidate SecondEntry = FirstEntry;
    SecondEntry.SlotId = SecondSlot.Id;
    const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchTag(TAG_SnapshotSelectionAllowed);
    FRandomStream Random(819);
    FRandomStream ReplayRandom(819);
    FPartySnapshot Selected;
    FPartySnapshot Replayed;
    if (!TestTrue(TEXT("Matching local saved slots feed the common candidate selector"), UPartySnapshotSelectionLibrary::LoadAndSelectOpponent({FirstEntry, SecondEntry}, Fixture.Catalog, 7, Query, 4, Random, Selected, Error))) return false;
    if (!TestTrue(TEXT("The same saved slots and seed replay the same selection"), UPartySnapshotSelectionLibrary::LoadAndSelectOpponent({FirstEntry, SecondEntry}, Fixture.Catalog, 7, Query, 4, ReplayRandom, Replayed, Error))) return false;
    TestTrue(TEXT("Local slot selection preserves the full saved value"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &First, 0) || FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &Second, 0));
    TestTrue(TEXT("Local replay preserves the complete selected build"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &Replayed, 0));
    TestEqual(TEXT("Local replay advances the stream identically"), Random.GetCurrentSeed(), ReplayRandom.GetCurrentSeed());
    TestTrue(TEXT("Successful local selection clears the error"), Error.IsEmpty());
    Selected.Members[0].Stats.CurrentHP = 1.f;
    const FPartySnapshot BeforeFailure = Selected;
    const int32 SeedBeforeFailure = Random.GetCurrentSeed();
    const auto Reject = [this, &Fixture, &Query, &Random, &Selected, &Error, &BeforeFailure, SeedBeforeFailure](const TArray<FPartySnapshotSlotCandidate>& Entries, const TCHAR* Label)
    {
        TestFalse(Label, UPartySnapshotSelectionLibrary::LoadAndSelectOpponent(Entries, Fixture.Catalog, 7, Query, 4, Random, Selected, Error));
        TestTrue(TEXT("Rejected local requests preserve the previous opponent"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Selected, &BeforeFailure, 0));
        TestEqual(TEXT("Rejected local requests preserve the exact next draw"), Random.GetCurrentSeed(), SeedBeforeFailure);
        TestFalse(TEXT("Rejected local requests explain the failure"), Error.IsEmpty());
    };
    Reject({}, TEXT("An empty local pool cannot select a fallback opponent"));
    Reject({FirstEntry, FirstEntry}, TEXT("One save slot cannot be submitted twice to bias a draw"));
    FPartySnapshotSlotCandidate RejectedEntry = FirstEntry;
    RejectedEntry.SlotId = TEXT("../InvalidSlot");
    Reject({FirstEntry, RejectedEntry}, TEXT("Invalid slot syntax fails before reading the local pool"));
    RejectedEntry = FirstEntry;
    RejectedEntry.ProgressStage = INDEX_NONE;
    Reject({RejectedEntry}, TEXT("Unspecified candidate progress cannot enter the local pool"));
    RejectedEntry = FirstEntry;
    RejectedEntry.SlotId = MissingSlot.Id;
    Reject({FirstEntry, RejectedEntry}, TEXT("A later missing matching slot fails instead of drawing from a reduced pool"));
    TStrongObjectPtr<UPartySnapshotSaveGame> InvalidSave(NewObject<UPartySnapshotSaveGame>());
    InvalidSave->Snapshot = First;
    InvalidSave->Snapshot.SchemaVersion = 99;
    if (!TestTrue(TEXT("The disposable malformed snapshot fixture is saved"), UGameplayStatics::SaveGameToSlot(InvalidSave.Get(), UPartySnapshotLibrary::GetSaveSlotName(InvalidSlot.Id), 0))) return false;
    RejectedEntry.SlotId = InvalidSlot.Id;
    Reject({FirstEntry, RejectedEntry}, TEXT("A later malformed matching slot preserves the previous selection"));
    if (!TestTrue(TEXT("The disposable alternate slot can represent a duplicate stored snapshot ID"), UPartySnapshotLibrary::SaveSnapshot(InvalidSlot.Id, First, Error))) return false;
    Reject({FirstEntry, RejectedEntry}, TEXT("Distinct slot files cannot duplicate one eligible snapshot ID"));

    RejectedEntry.SlotId = MissingSlot.Id;
    RejectedEntry.ProgressStage = 8;
    if (!TestTrue(TEXT("Metadata from another progress stage is filtered before local file loading"), UPartySnapshotSelectionLibrary::LoadAndSelectOpponent({FirstEntry, RejectedEntry}, Fixture.Catalog, 7, Query, 4, Random, Selected, Error))) return false;
    RejectedEntry.ProgressStage = 7;
    RejectedEntry.Tags.Reset();
    RejectedEntry.Tags.AddTag(TAG_SnapshotSelectionExcluded);
    if (!TestTrue(TEXT("GameplayTagQuery excludes an unrelated missing slot before file loading"), UPartySnapshotSelectionLibrary::LoadAndSelectOpponent({FirstEntry, RejectedEntry}, Fixture.Catalog, 7, Query, 4, Random, Selected, Error))) return false;
    TArray<uint8> AfterBytes;
    TestTrue(TEXT("The first source slot remains readable"), UGameplayStatics::LoadDataFromSlot(AfterBytes, UPartySnapshotLibrary::GetSaveSlotName(FirstSlot.Id), 0));
    TestTrue(TEXT("Selection and caller mutations preserve first source bytes"), AfterBytes == FirstBytes);
    TestTrue(TEXT("The second source slot remains readable"), UGameplayStatics::LoadDataFromSlot(AfterBytes, UPartySnapshotLibrary::GetSaveSlotName(SecondSlot.Id), 0));
    TestTrue(TEXT("Selection and failures preserve second source bytes"), AfterBytes == SecondBytes);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartySnapshotMatchRulesTest, "ProjectA.Snapshot.Match.Rules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartySnapshotMatchRulesTest::RunTest(const FString& Parameters)
{
    const FPartySnapshotMatchRules Rules = SnapshotTests::MakeMatchRules();
    TestTrue(TEXT("Ascending bands with non-negative weights are valid"), Rules.IsValid());
    TestEqual(TEXT("An equal rating draws with the nearest band"), Rules.GetWeight(1000, 1000), 1.0f);
    TestEqual(TEXT("A band includes its own boundary"), Rules.GetWeight(1000, 1100), 1.0f);
    TestEqual(TEXT("One point past a band falls into the next"), Rules.GetWeight(1000, 1101), 0.5f);
    TestEqual(TEXT("Distance counts the same below the requester"), Rules.GetWeight(1000, 800), 0.5f);
    TestEqual(TEXT("The last band includes its boundary"), Rules.GetWeight(1000, 600), 0.25f);
    TestEqual(TEXT("A candidate past the last band is never matched"), Rules.GetWeight(1000, 599), 0.0f);
    TestEqual(TEXT("Extreme ratings cannot overflow the distance"), Rules.GetWeight(MIN_int32, MAX_int32), 0.0f);

    TestEqual(TEXT("The baseline rating keeps the authored strength"), Rules.GetDummyLevelShift(1000), 0);
    TestEqual(TEXT("Less than one step above the baseline does not shift"), Rules.GetDummyLevelShift(1099), 0);
    TestEqual(TEXT("A full step above the baseline raises one row"), Rules.GetDummyLevelShift(1100), 1);
    TestEqual(TEXT("Two and a half steps raise two rows"), Rules.GetDummyLevelShift(1250), 2);
    TestEqual(TEXT("Less than one step below the baseline does not shift"), Rules.GetDummyLevelShift(901), 0);
    TestEqual(TEXT("A full step below the baseline lowers one row"), Rules.GetDummyLevelShift(900), -1);
    TestEqual(TEXT("The upward shift stops at the limit"), Rules.GetDummyLevelShift(5000), 3);
    TestEqual(TEXT("The downward shift stops at the limit"), Rules.GetDummyLevelShift(-5000), -3);
    TestEqual(TEXT("An extreme high rating cannot overflow"), Rules.GetDummyLevelShift(MAX_int32), 3);
    TestEqual(TEXT("An extreme low rating cannot overflow"), Rules.GetDummyLevelShift(MIN_int32), -3);

    const FPartySnapshotMatchRules Neutral;
    TestTrue(TEXT("Rules without any numbers are valid"), Neutral.IsValid());
    TestEqual(TEXT("Without bands every rating draws evenly"), Neutral.GetWeight(MIN_int32, MAX_int32), 1.0f);
    TestEqual(TEXT("Without a rating step a dummy never shifts"), Neutral.GetDummyLevelShift(MAX_int32), 0);

    FPartySnapshotMatchRules Invalid = Rules;
    Invalid.RatingBands[1].MaxDistance = Invalid.RatingBands[0].MaxDistance;
    TestFalse(TEXT("Bands must strictly ascend"), Invalid.IsValid());
    Invalid = Rules;
    Invalid.RatingBands[0].MaxDistance = -1;
    TestFalse(TEXT("A negative distance is invalid"), Invalid.IsValid());
    Invalid = Rules;
    Invalid.RatingBands[2].Weight = -0.5f;
    TestFalse(TEXT("A negative weight is invalid"), Invalid.IsValid());
    Invalid = Rules;
    Invalid.RatingBands[2].Weight = std::numeric_limits<float>::quiet_NaN();
    TestFalse(TEXT("A non-finite weight is invalid"), Invalid.IsValid());
    Invalid = Rules;
    Invalid.DummyRatingPerLevel = -1;
    TestFalse(TEXT("A negative rating step is invalid"), Invalid.IsValid());
    Invalid = Rules;
    Invalid.DummyMaxLevelShift = -1;
    TestFalse(TEXT("A negative shift limit is invalid"), Invalid.IsValid());

    const FPartySnapshotMatchRules& ProjectRules = GetDefault<UProjectASnapshotMatchSettings>()->Rules;
    TestTrue(TEXT("The project's matching settings are valid"), ProjectRules.IsValid());
    TestTrue(TEXT("The project's settings match an opponent of equal rating"), ProjectRules.GetWeight(1000, 1000) > 0.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartySnapshotMatchRatingTest, "ProjectA.Snapshot.Match.RatingBandsAndFilters", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartySnapshotMatchRatingTest::RunTest(const FString& Parameters)
{
    FSnapshotCatalogFixture Fixture;
    TStrongObjectPtr<UOpponentSnapshotCatalogDataAsset> KeepCatalog(Fixture.Catalog);
    const FPartySnapshotMatchRules Rules = SnapshotTests::MakeMatchRules();
    const TArray<FRunLevelRule> LevelRules = SnapshotTests::MakeLevelRules();
    FPartySnapshotMatchRequest Request;
    Request.ProgressStage = 3;
    Request.Rating = 1000;
    Request.PartySize = 1;
    Request.Seed = 4242;
    const auto MakeCandidate = [&Fixture](const TCHAR* Id, int32 Stage, int32 Rating)
    {
        FPartySnapshotCandidate Candidate;
        Candidate.Snapshot = Fixture.Snapshot;
        Candidate.Snapshot.SnapshotId = Id;
        Candidate.ProgressStage = Stage;
        Candidate.Rating = Rating;
        return Candidate;
    };
    // Rating distances from the requester: Near 50, Mid 150, Far 300, Outside 500.
    // 요청자와의 평점 차이: Near 50, Mid 150, Far 300, Outside 500.
    const FPartySnapshotCandidate Near = MakeCandidate(TEXT("Near"), 3, 1050);
    const FPartySnapshotCandidate Mid = MakeCandidate(TEXT("Mid"), 3, 1150);
    const FPartySnapshotCandidate Far = MakeCandidate(TEXT("Far"), 3, 700);
    const FPartySnapshotCandidate Outside = MakeCandidate(TEXT("Outside"), 3, 1500);
    const FPartySnapshotCandidate OtherStage = MakeCandidate(TEXT("OtherStage"), 4, 1000);
    FRandomStream Random(20261216);
    FText Error;
    const auto Match = [&](const FPartySnapshotMatchRequest& InRequest, const TArray<FPartySnapshotCandidate>& Pool, const FPartySnapshotMatchRules& InRules, FPartySnapshotMatch& OutMatch)
    {
        return UPartySnapshotSelectionLibrary::MatchOpponent(InRequest, Pool, Fixture.Catalog, InRules, LevelRules, Random, OutMatch, Error);
    };

    // Weights 1 : 0.5 : 0.25 over 700 draws expect about 400, 200 and 100.
    // 가중치 1 : 0.5 : 0.25로 700번 추첨하면 약 400·200·100번이 기대됩니다.
    const TArray<FPartySnapshotCandidate> Pool = {Near, Mid, Far, Outside, OtherStage};
    TMap<FName, int32> Counts;
    for (int32 Draw = 0; Draw < 700; ++Draw)
    {
        FPartySnapshotMatch Drawn;
        if (!TestTrue(TEXT("A pool with in-band same-stage candidates always matches"), Match(Request, Pool, Rules, Drawn))) return false;
        ++Counts.FindOrAdd(Drawn.Snapshot.SnapshotId);
    }
    const int32 NearCount = Counts.FindRef(TEXT("Near"));
    const int32 MidCount = Counts.FindRef(TEXT("Mid"));
    const int32 FarCount = Counts.FindRef(TEXT("Far"));
    TestEqual(TEXT("Only same-stage candidates inside a rating band are ever drawn"), NearCount + MidCount + FarCount, 700);
    TestTrue(TEXT("A nearer rating band is drawn more often than the next"), NearCount > MidCount && MidCount > FarCount);
    TestTrue(TEXT("The nearest band is drawn about four times in seven"), FMath::Abs(NearCount - 400) < 70);
    TestTrue(TEXT("The farthest band is drawn about once in seven"), FMath::Abs(FarCount - 100) < 50);

    FPartySnapshotMatch Selected;
    if (!TestTrue(TEXT("A single in-band candidate matches"), Match(Request, {Mid}, Rules, Selected))) return false;
    TestTrue(TEXT("The match carries the complete published snapshot"), SnapshotTests::SameSnapshot(Selected.Snapshot, Mid.Snapshot));
    TestEqual(TEXT("The match records the stage"), Selected.ProgressStage, 3);
    TestEqual(TEXT("The match records the opponent's published rating"), Selected.Rating, 1150);
    TestFalse(TEXT("A published opponent is not a dummy"), Selected.bDummy);
    TestTrue(TEXT("A successful match clears the error"), Error.IsEmpty());

    // Several draws from one pool must all return the expected opponent.
    // 한 후보군에서 여러 번 추첨해도 매번 기대한 상대여야 합니다.
    const auto AlwaysMatches = [&Match](const FPartySnapshotMatchRequest& InRequest, const TArray<FPartySnapshotCandidate>& InPool, const FPartySnapshotMatchRules& InRules, FName ExpectedId)
    {
        for (int32 Draw = 0; Draw < 20; ++Draw)
        {
            FPartySnapshotMatch Drawn;
            if (!Match(InRequest, InPool, InRules, Drawn) || Drawn.Snapshot.SnapshotId != ExpectedId) return false;
        }
        return true;
    };
    FPartySnapshotMatchRules NoBands = Rules;
    NoBands.RatingBands.Reset();
    TestTrue(TEXT("Rules without bands ignore rating"), AlwaysMatches(Request, {Outside}, NoBands, TEXT("Outside")));
    FPartySnapshotMatchRequest AlreadyMet = Request;
    AlreadyMet.ExcludedSnapshotIds = {TEXT("Near"), TEXT("Mid")};
    TestTrue(TEXT("Opponents already met are never drawn again"), AlwaysMatches(AlreadyMet, {Near, Mid, Far}, Rules, TEXT("Far")));
    FPartySnapshotMatchRules ZeroNearest = Rules;
    ZeroNearest.RatingBands[0].Weight = 0.0f;
    TestTrue(TEXT("A zero-weight band keeps its candidates out"), AlwaysMatches(Request, {Near, Mid}, ZeroNearest, TEXT("Mid")));
    FPartySnapshotMatchRequest Tagged = Request;
    Tagged.Query = FGameplayTagQuery::MakeQuery_MatchTag(TAG_SnapshotSelectionAllowed);
    FPartySnapshotCandidate Allowed = Mid;
    Allowed.Tags.AddTag(TAG_SnapshotSelectionAllowed);
    FPartySnapshotCandidate Disallowed = Near;
    Disallowed.Tags.AddTag(TAG_SnapshotSelectionExcluded);
    TestTrue(TEXT("The tag query filters candidates before the rating draw"), AlwaysMatches(Tagged, {Disallowed, Allowed}, Rules, TEXT("Mid")));
    FPartySnapshotCandidate Dead = Near;
    Dead.Snapshot.Members[0].Stats.CurrentHP = 0.0f;
    FPartySnapshotCandidate OtherVersion = MakeCandidate(TEXT("OtherVersion"), 3, 1000);
    ++OtherVersion.Snapshot.ContentVersion;
    TestTrue(TEXT("Dead or other-version candidates are skipped however close their rating"), AlwaysMatches(Request, {Dead, OtherVersion, Far}, Rules, TEXT("Far")));
    FPartySnapshotMatchRequest MetNear = Request;
    MetNear.ExcludedSnapshotIds = {TEXT("Near")};
    TestTrue(TEXT("Duplicate IDs left out of the draw do not block it"), AlwaysMatches(MetNear, {Outside, Outside, Near, Near, Mid}, Rules, TEXT("Mid")));

    // A rejected request explains itself and leaves the previous match and the random stream untouched.
    // 거절된 요청은 이유를 알리며 이전 매칭 결과와 난수 상태를 그대로 둡니다.
    FPartySnapshotMatch Previous;
    Previous.Snapshot.SnapshotId = TEXT("PreviousMatch");
    Previous.ProgressStage = 9;
    Previous.Rating = 77;
    Selected = Previous;
    const int32 SeedBefore = Random.GetCurrentSeed();
    const auto ExpectUntouched = [this, &Selected, &Previous, &Random, &Error, SeedBefore]()
    {
        TestTrue(TEXT("A rejected match preserves the previous result"), FPartySnapshotMatch::StaticStruct()->CompareScriptStruct(&Selected, &Previous, 0));
        TestEqual(TEXT("A rejected match preserves the random stream"), Random.GetCurrentSeed(), SeedBefore);
        TestFalse(TEXT("A rejected match explains the failure"), Error.IsEmpty());
    };
    const auto Rejects = [&](const FPartySnapshotMatchRequest& InRequest, const TArray<FPartySnapshotCandidate>& InPool, const FPartySnapshotMatchRules& InRules, const TCHAR* Label)
    {
        Error = FText::GetEmpty();
        TestFalse(Label, Match(InRequest, InPool, InRules, Selected));
        ExpectUntouched();
    };
    Rejects(Request, {Near, Near}, Rules, TEXT("Duplicate eligible snapshot IDs cannot bias the draw"));
    Rejects(Request, {}, Rules, TEXT("A catalog that cannot host the dummy rejects an empty pool"));
    Rejects(Request, {Outside, OtherStage}, Rules, TEXT("Out-of-band and other-stage candidates are never matched in place of the dummy"));
    FPartySnapshotMatchRequest Bad = Request;
    Bad.ProgressStage = 0;
    Rejects(Bad, {Near}, Rules, TEXT("Stage zero is not a PvP ordinal"));
    Bad.ProgressStage = INDEX_NONE;
    Rejects(Bad, {Near}, Rules, TEXT("An unspecified stage cannot match"));
    Bad.ProgressStage = SnapshotDummy::MaxProgressStage + 1;
    Rejects(Bad, {Near}, Rules, TEXT("A stage past the supported range cannot match"));
    Bad = Request;
    Bad.PartySize = 0;
    Rejects(Bad, {Near}, Rules, TEXT("An empty party cannot match"));
    Bad.PartySize = 5;
    Rejects(Bad, {Near}, Rules, TEXT("A party larger than four cannot match"));
    Bad = Request;
    Bad.FormationSlotCount = 2;
    Bad.PartySize = 3;
    Rejects(Bad, {Near}, Rules, TEXT("A party larger than the formation cannot match"));
    Bad = Request;
    Bad.FormationSlotCount = 5;
    Rejects(Bad, {Near}, Rules, TEXT("An unsupported formation slot count cannot match"));
    FPartySnapshotMatchRules Unordered = Rules;
    Unordered.RatingBands[1].MaxDistance = 50;
    Rejects(Request, {Near}, Unordered, TEXT("Unordered rating bands cannot match"));

    const TArray<FPartySnapshotCandidate> NearOnly = {Near};
    const TArray<FRunLevelRule> NoLevelRules;
    Error = FText::GetEmpty();
    TestFalse(TEXT("A missing catalog cannot match"), UPartySnapshotSelectionLibrary::MatchOpponent(Request, NearOnly, nullptr, Rules, LevelRules, Random, Selected, Error));
    ExpectUntouched();
    Error = FText::GetEmpty();
    TestFalse(TEXT("Missing level rules cannot match"), UPartySnapshotSelectionLibrary::MatchOpponent(Request, NearOnly, Fixture.Catalog, Rules, NoLevelRules, Random, Selected, Error));
    ExpectUntouched();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartySnapshotMatchDummyTest, "ProjectA.Snapshot.Match.DummyFallback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartySnapshotMatchDummyTest::RunTest(const FString& Parameters)
{
    const TCHAR* CatalogPath = TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Snapshots/DA_OpponentSnapshotCatalog.DA_OpponentSnapshotCatalog");
    TStrongObjectPtr<UOpponentSnapshotCatalogDataAsset> Catalog(LoadObject<UOpponentSnapshotCatalogDataAsset>(nullptr, CatalogPath));
    if (!TestTrue(TEXT("The trusted opponent catalog loads"), Catalog.IsValid())) return false;
    const FPartySnapshotMatchRules Rules = SnapshotTests::MakeMatchRules();
    const TArray<FRunLevelRule> LevelRules = SnapshotTests::MakeLevelRules();
    FPartySnapshotMatchRequest Request;
    Request.ProgressStage = 4;
    Request.Rating = 1000;
    Request.PartySize = 3;
    Request.Seed = 4242;
    FRandomStream Random(555);
    FText Error = FText::FromString(TEXT("Previous error"));
    // Matches against the production catalog and reports why a match failed.
    // 실제 카탈로그로 매칭하며 실패하면 이유를 보고합니다.
    const auto Match = [&](const FPartySnapshotMatchRequest& InRequest, const TArray<FPartySnapshotCandidate>& Pool, FPartySnapshotMatch& OutMatch)
    {
        if (UPartySnapshotSelectionLibrary::MatchOpponent(InRequest, Pool, Catalog.Get(), Rules, LevelRules, Random, OutMatch, Error)) return true;
        AddError(FString::Printf(TEXT("Stage %d at rating %d found no opponent: %s"), InRequest.ProgressStage, InRequest.Rating, *Error.ToString()));
        return false;
    };

    FPartySnapshotMatch Dummy;
    if (!Match(Request, {}, Dummy)) return false;
    TestTrue(TEXT("An empty pool falls back to a generated dummy"), Dummy.bDummy);
    TestEqual(TEXT("The dummy records the stage"), Dummy.ProgressStage, 4);
    TestEqual(TEXT("A dummy stands at the requester's rating"), Dummy.Rating, 1000);
    TestEqual(TEXT("The dummy mirrors the original party size"), Dummy.Snapshot.Members.Num(), 3);
    TestEqual(TEXT("At the baseline rating the dummy keeps its stage's level"), Dummy.Snapshot.SnapshotId, FName(TEXT("LocalDummy_Stage04_Level04")));
    TestEqual(TEXT("The dummy carries the catalog's content version"), Dummy.Snapshot.ContentVersion, Catalog->ContentVersion);
    TestEqual(TEXT("A dummy needs no draw, so the random stream is untouched"), Random.GetCurrentSeed(), 555);
    TestTrue(TEXT("A successful fallback clears the error"), Error.IsEmpty());

    // The requester's rating moves the dummy by level rows: one row per 100 points around 1000, three rows at most, never below the first row.
    // 요청자 평점이 더미를 레벨 행 단위로 옮깁니다. 1000을 기준으로 100점마다 한 행, 최대 세 행이며 첫 행 아래로는 내려가지 않습니다.
    struct FLevelCase
    {
        int32 Stage;
        int32 Rating;
        int32 Level;
    };
    const FLevelCase Cases[] = {{4, 1000, 4}, {4, 1250, 6}, {4, 1999, 7}, {4, 1099, 4}, {4, 901, 4}, {4, 900, 3}, {2, 0, 1}, {12, 1000, 12}, {10, 1300, 13}};
    FSnapshotDummyItems Items;
    for (const FLevelCase& Case : Cases)
    {
        FPartySnapshotMatchRequest Shifted = Request;
        Shifted.ProgressStage = Case.Stage;
        Shifted.Rating = Case.Rating;
        FPartySnapshotMatch Leveled;
        if (!Match(Shifted, {}, Leveled)) return false;
        const FString Label = FString::Printf(TEXT("Stage %d at rating %d uses level %d"), Case.Stage, Case.Rating, Case.Level);
        TestEqual(*Label, Leveled.Snapshot.SnapshotId, FName(*FString::Printf(TEXT("LocalDummy_Stage%02d_Level%02d"), Case.Stage, Case.Level)));
        FPartySnapshot Expected;
        Expected.ContentVersion = Catalog->ContentVersion;
        const bool bBuilt = SnapshotDummy::Build(SnapshotTests::MakeDummyRequest(Case.Stage, 3, Request.Seed, Case.Level - Case.Stage), LevelRules, Items, Expected);
        TestTrue(TEXT("The fallback is exactly the generator's dummy for the Run seed, stage, party size and level"), bBuilt && SnapshotTests::SameSnapshot(Expected, Leveled.Snapshot));
    }

    // A published opponent this catalog can spawn, built by the generator under its own ID.
    // 이 카탈로그가 생성할 수 있는 게시 상대이며 생성기로 만들고 자체 ID를 붙입니다.
    FPartySnapshotCandidate Published;
    Published.Snapshot.SnapshotId = TEXT("PublishedOpponent");
    Published.Snapshot.ContentVersion = Catalog->ContentVersion;
    Published.ProgressStage = 4;
    Published.Rating = 1080;
    if (!TestTrue(TEXT("A publishable opponent builds"), SnapshotDummy::Build(SnapshotTests::MakeDummyRequest(4, 3, 99), LevelRules, Items, Published.Snapshot))) return false;
    FPartySnapshotMatch Real;
    if (!Match(Request, {Published}, Real)) return false;
    TestFalse(TEXT("A published in-band opponent is preferred over a dummy"), Real.bDummy);
    TestEqual(TEXT("The published opponent is returned"), Real.Snapshot.SnapshotId, FName(TEXT("PublishedOpponent")));
    TestEqual(TEXT("The match records the published rating"), Real.Rating, 1080);

    FPartySnapshotMatch Fallback;
    FPartySnapshotMatchRequest AlreadyMet = Request;
    AlreadyMet.ExcludedSnapshotIds = {TEXT("PublishedOpponent")};
    if (!Match(AlreadyMet, {Published}, Fallback)) return false;
    TestTrue(TEXT("When the only candidate was already met, a dummy takes its place"), Fallback.bDummy);
    FPartySnapshotMatchRequest Distant = Request;
    Distant.Rating = 1600;
    if (!Match(Distant, {Published}, Fallback)) return false;
    TestTrue(TEXT("When the only candidate is outside every rating band, a dummy takes its place"), Fallback.bDummy);
    TestEqual(TEXT("That dummy is raised for the requester's rating"), Fallback.Snapshot.SnapshotId, FName(TEXT("LocalDummy_Stage04_Level07")));
    FPartySnapshotMatchRequest Later = Request;
    Later.ProgressStage = 5;
    if (!Match(Later, {Published}, Fallback)) return false;
    TestTrue(TEXT("A candidate from another stage is never used in place of a dummy"), Fallback.bDummy);

    FPartySnapshotCandidate Second = Published;
    Second.Snapshot.SnapshotId = TEXT("SecondPublished");
    Second.Rating = 950;
    const TArray<FPartySnapshotCandidate> Pool = {Published, Second};
    FRandomStream FirstRandom(961);
    FRandomStream ReplayRandom(961);
    FPartySnapshotMatch First;
    FPartySnapshotMatch Replayed;
    const bool bFirst = UPartySnapshotSelectionLibrary::MatchOpponent(Request, Pool, Catalog.Get(), Rules, LevelRules, FirstRandom, First, Error);
    const bool bReplayed = UPartySnapshotSelectionLibrary::MatchOpponent(Request, Pool, Catalog.Get(), Rules, LevelRules, ReplayRandom, Replayed, Error);
    if (!TestTrue(TEXT("Two published opponents can be drawn with a saved seed"), bFirst && bReplayed)) return false;
    TestTrue(TEXT("The same request, pool and seed replay the same opponent"), FPartySnapshotMatch::StaticStruct()->CompareScriptStruct(&First, &Replayed, 0));
    TestEqual(TEXT("Replay advances the random stream identically"), FirstRandom.GetCurrentSeed(), ReplayRandom.GetCurrentSeed());
    TestNotEqual(TEXT("Drawing a published opponent consumes the seeded draw"), FirstRandom.GetCurrentSeed(), 961);
    return true;
}

#endif
