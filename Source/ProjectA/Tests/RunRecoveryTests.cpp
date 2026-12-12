#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Unit/UnitDataRules.h"
#include "Engine/GameInstance.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    struct FRecoveryFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        FString Slot = TEXT("Recovery_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FText Error;

        FRecoveryFixture()
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            Run->EnableCheckpointSaving(Slot);
        }

        ~FRecoveryFixture()
        {
            Run->OnRunStateChanged.Clear();
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
        }

        bool Initialize(bool bTarget = true)
        {
            if (!Run->PartyDefinition) return false;
            TArray<FRunPartyMember> Party;
            for (int32 Index = 0; Index < 4; ++Index)
            {
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.ClassId = TEXT("Warrior");
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("Recovery %d"), Index));
                Member.bCreated = true;
                Member.bPlayerControlled = Index == 0;
            }
            return bTarget ? Run->InitializeTargetRun(Party, Error) : Run->InitializeRun(Party, Error);
        }

        bool SetFixtureHealth(float HP, bool bNoGold = false)
        {
            TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Save) return false;
            // Seed only this disposable saved scenario; production purchase still runs through its public transaction.
            // 일회성 저장 시나리오만 구성하며 실제 구매는 공개 트랜잭션을 통해 실행합니다.
            Save->Party[0].CurrentHP = HP;
            if (bNoGold) Save->Party[0].Gold = 0;
            return FRunCheckpointStorage::Save(Save.Get(), Slot, Error) && Run->LoadStandaloneCheckpoint(Error);
        }

        bool FreezeInitialService(FGameplayTag Tag)
        {
            TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Save || Save->Phase != ERunPhase::EncounterChoice || Save->TargetRun.EncounterSelectionVersion != 1 || !Save->TargetRun.CompletedEncounterChoices.IsEmpty() || Save->EncounterProgress.AfterCompletedNodeCount != 0 || Save->EncounterProgress.VisitIndex != 0 || !Save->EncounterProgress.SelectedEncounterId.IsNone()) return false;
            // Towns no longer place the spring, so the disposable save's last slot accepts any service missing from every slot.
            // 마을에 샘이 더 이상 배치되지 않으므로 일회성 저장의 마지막 슬롯이 어느 슬롯에도 없는 서비스를 받게 합니다.
            for (FRunTownDefinition& Town : Save->TargetRun.Towns)
            {
                if (!Town.Slots.ContainsByPredicate([Tag](const FRunTownSlot& Slot) { return Slot.EncounterTags.HasTagExact(Tag); }) && !Town.Slots.IsEmpty()) Town.Slots.Last().EncounterTags = FGameplayTagContainer(Tag);
            }
            // Freeze a deterministic service fixture through the real weighted selector; three random visits cannot guarantee every service.
            // 실제 가중치 선택기로 결정적인 서비스 시나리오를 고정하며 무작위 세 방문 안의 서비스 등장을 가정하지 않습니다.
            for (int32 Seed = 0; Seed < 10000; ++Seed)
            {
                Save->TargetRun.EncounterSeed = Seed;
                if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, 0, 0, Save->EncounterProgress.Offers)) return false;
                if (!Save->EncounterProgress.Offers.ContainsByPredicate([Tag](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag() == Tag; })) continue;
                // A new seed may draw another town, so the saved visit follows the town of this seed.
                // 새 시드는 다른 마을을 뽑을 수 있으므로 저장된 방문도 이 시드의 마을을 따릅니다.
                if (Save->TargetRun.IsTownRun() && !RunTownLayout::ApplyVisit(Save->TargetRun, 0, Save->EncounterProgress)) return false;
                return FRunCheckpointStorage::Save(Save.Get(), Slot, Error) && Run->LoadStandaloneCheckpoint(Error);
            }
            return false;
        }

        bool SelectService(FGameplayTag Tag)
        {
            if (Run->GetPhase() != ERunPhase::EncounterChoice) return false;
            const TArray<FRunEncounterOffer> Offers = Run->GetEncounterProgress().Offers;
            const FRunEncounterOffer* Desired = Offers.FindByPredicate([Tag](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag() == Tag; });
            return Desired && Run->SelectRunEncounter(Desired->EncounterId);
        }

        TArray<uint8> Bytes() const
        {
            TArray<uint8> Result;
            UGameplayStatics::LoadDataFromSlot(Result, Slot, 0);
            return Result;
        }
    };

    bool SameRecoveryParty(const TArray<FRunPartyMember>& Left, const TArray<FRunPartyMember>& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FRunPartyMember::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRecoveryLegacyCompatibilityTest, "ProjectA.Run.Recovery.LegacyNoGrantAndNewRunFrozenStock", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRecoveryLegacyCompatibilityTest::RunTest(const FString& Parameters)
{
    FRecoveryFixture Legacy;
    if (!TestTrue(TEXT("The existing prototype initializes unchanged"), Legacy.Initialize(false))) return false;
    TestEqual(TEXT("The old route remains ten combats"), Legacy.Run->GetNodes().Num(), 10);
    TestTrue(TEXT("The prototype retains the historical acquired-skill and shop policy"), !Legacy.Run->UsesWeaponSkills() && Legacy.Run->GetWeaponSkillRules().SchemaVersion == 0 && Legacy.Run->GetSkillShopState().SchemaVersion == 1);
    TestTrue(TEXT("Older run initialization grants no consumables"), Legacy.Run->GetPartyMembers().ContainsByPredicate([](const FRunPartyMember& Member) { return Member.Consumables.IsEmpty(); }));
    if (!TestTrue(TEXT("The old save reloads without recovery migration"), Legacy.Run->LoadStandaloneCheckpoint(Legacy.Error))) return false;
    for (const FRunPartyMember& Member : Legacy.Run->GetPartyMembers()) TestTrue(TEXT("Reload grants no retroactive stock"), Member.Consumables.IsEmpty());
    FRecoveryFixture Target;
    if (!TestTrue(TEXT("The new target route creates its frozen trial recovery contract"), Target.Initialize())) return false;
    TestEqual(TEXT("The new target route contains twenty combats"), Target.Run->GetNodes().Num(), 20);
    const FRunRecoveryState Rules = Target.Run->GetRecoveryState();
    const FRunWeaponSkillRulesState WeaponRules = Target.Run->GetWeaponSkillRules();
    TestTrue(TEXT("The new recovery services operate without a skill shop"), Target.Run->UsesWeaponSkills() && WeaponRules.SchemaVersion == 1 && Target.Run->GetSkillShopState().SchemaVersion == 0);
    USkillDefinitionDataAsset* Consumable = Cast<USkillDefinitionDataAsset>(RunRecoveryRules::GetHealingSkillPath().TryLoad());
    TestFalse(TEXT("The stock-only ability cannot be equipped or acquired as a normal skill"), UnitDataRules::ValidateSkills({Consumable}, true, Target.Error));
    TestTrue(TEXT("Potion rules and spring values are frozen without a combat consumable"), Rules.SchemaVersion == RunRecoveryRules::PotionSchemaVersion && Rules.StartingQuantity == 0 && !Rules.HealingSkill.IsValid() && Rules.RecoveryHP == 25.f && Rules.RecoveryPrice == 1 && Rules.Potions.Num() == 8);
    const FRunPotionDefinition* FullMana = RunRecoveryRules::FindPotion(Rules, TEXT("Potion_Mana_Orange"));
    TestTrue(TEXT("POTIONS.csv values are frozen as data"), FullMana && FullMana->bRestoreFull && FullMana->Price == 15 && FullMana->ItemTag == RunRecoveryRules::GetManaPotionTag());
    const TArray<FRunPartyMember> Before = Target.Run->GetPartyMembers();
    for (const FRunPartyMember& Member : Before)
    {
        TArray<FSoftObjectPath> EquippedSkills;
        FProfessionDefinition Profession;
        TestTrue(TEXT("Each new character starts with no potions or combat consumables at maximum MP of Intelligence x10"), Member.Consumables.IsEmpty() && Member.Potions.IsEmpty() && Target.Run->ResolveMemberProfession(Member, Profession, Target.Error) && Member.CurrentMP == Profession.Intelligence * 10.f && !Member.InnateSkills.IsEmpty() && !Member.Skills.IsEmpty() && RunEquipmentRules::BuildEquippedSkills(Member, EquippedSkills, Target.Error) && Member.Skills == EquippedSkills);
    }
    if (!Target.Run->LoadStandaloneCheckpoint(Target.Error)) return false;
    TestTrue(TEXT("Continue preserves quantities weapon copies and both frozen contracts without another starting grant"), SameRecoveryParty(Before, Target.Run->GetPartyMembers()) && FRunRecoveryState::StaticStruct()->CompareScriptStruct(&Rules, &Target.Run->GetRecoveryState(), 0) && FRunWeaponSkillRulesState::StaticStruct()->CompareScriptStruct(&WeaponRules, &Target.Run->GetWeaponSkillRules(), 0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRecoveryTransactionTest, "ProjectA.Run.Recovery.ServiceOwnershipAtomicWriteDuplicateAndReload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRecoveryTransactionTest::RunTest(const FString& Parameters)
{
    // New Runs no longer offer the revival shrine; its legacy path stays covered by saved-Run compatibility.
    // 새 Run은 부활소를 제시하지 않으며 기존 경로는 저장 호환으로 유지합니다.
    for (FGameplayTag Tag : {FRunEncounterOffer::GetRecoveryTag(), FRunEncounterOffer::GetConsumableShopTag()})
    {
        const bool bConsumable = Tag == FRunEncounterOffer::GetConsumableShopTag();
        FRecoveryFixture Fixture;
        if (!TestTrue(TEXT("A deterministic weighted fixture reaches the tagged service through the public route: ") + Tag.ToString(), Fixture.Initialize() && Fixture.SetFixtureHealth(30.f) && Fixture.FreezeInitialService(Tag) && Fixture.SelectService(Tag))) return false;
        const TArray<FRunPartyMember> Before = Fixture.Run->GetPartyMembers();
        const FRunWeaponSkillRulesState WeaponRules = Fixture.Run->GetWeaponSkillRules();
        TestTrue(TEXT("Each service is available under the new weapon policy with no skill shop"), Fixture.Run->UsesWeaponSkills() && Fixture.Run->GetSkillShopState().SchemaVersion == 0);
        const FRunPartyMember Buyer = Before[0];
        const FName OfferId = bConsumable ? FName(TEXT("Potion_Health_White")) : Tag.GetTagName();
        const int32 Revision = Fixture.Run->GetRecoveryState().Revision;
        const TArray<uint8> OriginalBytes = Fixture.Bytes();
        const FGameplayViewState View = FGameplayViewState::FromRun(Fixture.Run.Get(), FText::GetEmpty());
        TestTrue(TEXT("The server presentation exposes only the eligible original human buyer, including revival after death"), View.ShopBuyerCharacterIds.Contains(Buyer.CharacterId) && !View.ShopBuyerCharacterIds.Contains(Before[1].CharacterId));
        FRunAccountId Stranger = Buyer.OwnerAccountId;
        Stranger.Subject += TEXT("-other");
        TestFalse(TEXT("A different account cannot purchase for this character"), Fixture.Run->PurchaseShopOffer(Stranger, Buyer.CharacterId, OfferId, Fixture.Error, Revision));
        TestFalse(TEXT("The owner cannot purchase for an AI companion"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Before[1].CharacterId, OfferId, Fixture.Error, Revision));
        TestFalse(TEXT("A stale revision cannot execute a service"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, OfferId, Fixture.Error, Revision - 1));
        TestFalse(TEXT("A content tag from another service cannot replace the selected offer"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, TEXT("Encounter.Service.Unknown"), Fixture.Error, Revision));
        int32 Publications = 0;
        Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
        FRunCheckpointStorage::FailNextWriteForTesting();
        TestFalse(TEXT("The service rejects a failed durable write"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, OfferId, Fixture.Error, Revision));
        TestTrue(TEXT("Failed writes retain all HP, balances, stock, bytes and revision"), SameRecoveryParty(Before, Fixture.Run->GetPartyMembers()) && OriginalBytes == Fixture.Bytes() && Fixture.Run->GetRecoveryState().Revision == Revision && Publications == 0);
        if (!TestTrue(TEXT("Retry commits the service atomically"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, OfferId, Fixture.Error, Revision))) return false;
        const FRunPartyMember After = Fixture.Run->GetPartyMembers()[0];
        FProfessionDefinition Profession;
        if (!Fixture.Run->ResolveMemberProfession(After, Profession, Fixture.Error)) return false;
        TestEqual(TEXT("Exactly one trial price is charged"), After.Gold, Buyer.Gold - 1);
        TestTrue(TEXT("The potion shop adds one bag potion and the spring adds none"), bConsumable ? After.Potions.Num() == 1 && After.Potions[0].PotionId == OfferId && After.Potions[0].Quantity == 1 : After.Potions.IsEmpty());
        TestEqual(TEXT("Buying a potion does not heal; the spring uses its frozen value"), After.CurrentHP, bConsumable ? 30.f : 55.f);
        FRunPartyMember UnchangedEquipment = After;
        UnchangedEquipment.CurrentHP = Buyer.CurrentHP;
        UnchangedEquipment.Gold = Buyer.Gold;
        UnchangedEquipment.Potions = Buyer.Potions;
        TestTrue(TEXT("Recovery purchases preserve all fixed weapon copies equipment innate skills and active skill rights"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Buyer, &UnchangedEquipment, 0));
        const TArray<uint8> Committed = Fixture.Bytes();
        TestFalse(TEXT("A duplicated accepted revision never charges or applies twice"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, OfferId, Fixture.Error, Revision));
        TestTrue(TEXT("Duplicate rejection preserves durable bytes and emits no extra publication"), Committed == Fixture.Bytes() && Publications == 1);
        Fixture.Run->OnRunStateChanged.Clear();
        if (!TestTrue(TEXT("Continue restores the service visit"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
        TestTrue(TEXT("Resume preserves healed or revived HP, gold and consumable quantity"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&After, &Fixture.Run->GetPartyMembers()[0], 0));
        TestTrue(TEXT("Recovery Continue preserves the frozen weapon generation contract"), FRunWeaponSkillRulesState::StaticStruct()->CompareScriptStruct(&WeaponRules, &Fixture.Run->GetWeaponSkillRules(), 0));
        for (int32 Index = 1; Index < Before.Num(); ++Index) TestTrue(TEXT("Every AI companion remains unchanged"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Before[Index], &Fixture.Run->GetPartyMembers()[Index], 0));
    }
    FRecoveryFixture Full;
    if (!TestTrue(TEXT("The full-health fixture reaches recovery deterministically"), Full.Initialize() && Full.FreezeInitialService(FRunEncounterOffer::GetRecoveryTag()) && Full.SelectService(FRunEncounterOffer::GetRecoveryTag()))) return false;
    const FRunPartyMember FullBuyer = Full.Run->GetPartyMembers()[0];
    TestFalse(TEXT("Full HP rejects paid recovery"), Full.Run->PurchaseShopOffer(FullBuyer.OwnerAccountId, FullBuyer.CharacterId, FRunEncounterOffer::GetRecoveryTag().GetTagName(), Full.Error, Full.Run->GetRecoveryState().Revision));
    FRecoveryFixture Poor;
    if (!TestTrue(TEXT("The empty-wallet fixture reaches the consumable shop deterministically"), Poor.Initialize() && Poor.SetFixtureHealth(30.f, true) && Poor.FreezeInitialService(FRunEncounterOffer::GetConsumableShopTag()) && Poor.SelectService(FRunEncounterOffer::GetConsumableShopTag()))) return false;
    const FRunPartyMember PoorBuyer = Poor.Run->GetPartyMembers()[0];
    TestFalse(TEXT("Insufficient gold cannot buy a potion"), Poor.Run->PurchaseShopOffer(PoorBuyer.OwnerAccountId, PoorBuyer.CharacterId, TEXT("Potion_Health_White"), Poor.Error, Poor.Run->GetRecoveryState().Revision));
    TestFalse(TEXT("The old service identifier cannot buy from the potion shop"), Poor.Run->PurchaseShopOffer(PoorBuyer.OwnerAccountId, PoorBuyer.CharacterId, FRunEncounterOffer::GetConsumableShopTag().GetTagName(), Poor.Error, Poor.Run->GetRecoveryState().Revision));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunPotionUseTest, "ProjectA.Run.Recovery.PotionUseOutsideCombat", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunPotionUseTest::RunTest(const FString& Parameters)
{
    FRecoveryFixture Fixture;
    if (!TestTrue(TEXT("The target Run starts with potion rules"), Fixture.Initialize())) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Save) return false;
    // Seed bag stock and reduced HP/MP in a disposable save; use runs through the public transaction.
    // 일회성 저장에 가방 재고와 줄어든 HP·MP를 넣고 사용은 공개 트랜잭션으로 실행합니다.
    Save->Party[0].CurrentHP = 30.f;
    Save->Party[0].CurrentMP = 2.f;
    auto Stack = [](const TCHAR* PotionId, int32 Quantity)
    {
        FRunPotionStack Result;
        Result.PotionId = PotionId;
        Result.Quantity = Quantity;
        return Result;
    };
    Save->Party[0].Potions = {Stack(TEXT("Potion_Health_White"), 1), Stack(TEXT("Potion_Mana_Orange"), 2)};
    Save->Party[1].Potions = {Stack(TEXT("Potion_Health_White"), 1)};
    if (!TestTrue(TEXT("The seeded potion save validates and loads"), FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
    FProfessionDefinition Profession;
    if (!Fixture.Run->ResolveMemberProfession(Buyer, Profession, Fixture.Error)) return false;
    const float MaxMP = Profession.Intelligence * 10.f;
    TestTrue(TEXT("Potions are usable at the encounter choice outside combat"), Fixture.Run->GetPhase() == ERunPhase::EncounterChoice && Fixture.Run->CanUsePotions());
    int32 Revision = Fixture.Run->GetRecoveryState().Revision;
    TestFalse(TEXT("The owner cannot drink an AI companion's potion"), Fixture.Run->UsePotion(Buyer.OwnerAccountId, Fixture.Run->GetPartyMembers()[1].CharacterId, TEXT("Potion_Health_White"), Fixture.Error, Revision));
    TestFalse(TEXT("A stale revision cannot use a potion"), Fixture.Run->UsePotion(Buyer.OwnerAccountId, Buyer.CharacterId, TEXT("Potion_Health_White"), Fixture.Error, Revision + 1));
    TestFalse(TEXT("An unowned potion cannot be used"), Fixture.Run->UsePotion(Buyer.OwnerAccountId, Buyer.CharacterId, TEXT("Potion_Health_Blue"), Fixture.Error, Revision));
    if (!TestTrue(TEXT("A health potion restores its fixed amount"), Fixture.Run->UsePotion(Buyer.OwnerAccountId, Buyer.CharacterId, TEXT("Potion_Health_White"), Fixture.Error, Revision))) return false;
    FRunPartyMember After = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("The last health potion is removed and HP rises by 25"), After.CurrentHP == 55.f && After.Potions.Num() == 1 && After.Potions[0].PotionId == TEXT("Potion_Mana_Orange") && After.Gold == Buyer.Gold);
    TestFalse(TEXT("The same revision cannot be replayed"), Fixture.Run->UsePotion(Buyer.OwnerAccountId, Buyer.CharacterId, TEXT("Potion_Mana_Orange"), Fixture.Error, Revision));
    Revision = Fixture.Run->GetRecoveryState().Revision;
    if (!TestTrue(TEXT("A full mana potion restores MP to Intelligence x10"), Fixture.Run->UsePotion(Buyer.OwnerAccountId, Buyer.CharacterId, TEXT("Potion_Mana_Orange"), Fixture.Error, Revision))) return false;
    After = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("MP is full and one mana potion remains"), After.CurrentMP == MaxMP && After.Potions.Num() == 1 && After.Potions[0].Quantity == 1);
    TestFalse(TEXT("Full MP rejects another mana potion"), Fixture.Run->UsePotion(Buyer.OwnerAccountId, Buyer.CharacterId, TEXT("Potion_Mana_Orange"), Fixture.Error, Fixture.Run->GetRecoveryState().Revision));
    if (!TestTrue(TEXT("Continue restores potion stock and MP"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestTrue(TEXT("Reload preserves the used result"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&After, &Fixture.Run->GetPartyMembers()[0], 0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunConsumableCheckpointTest, "ProjectA.Run.Recovery.ReadyBoundaryStockPlanSerializationAndValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunConsumableCheckpointTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    FRunConsumableStack Stack;
    Stack.ItemTag = RunRecoveryRules::GetHealingItemTag();
    Stack.Skill = RunRecoveryRules::GetHealingSkillPath();
    Stack.Quantity = 1;
    FCombatRoundSkill Skill;
    FText Error;
    if (!RunRecoveryRules::ResolveStack(Stack, Skill, Error)) return false;
    FCombatCheckpointData& Checkpoint = Save->CombatCheckpoint;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FCombatCheckpointUnit& Unit = Checkpoint.Units.AddDefaulted_GetRef();
        Unit.RoundUnitId = Index + 1;
        Unit.Team = Index == 0 ? ETeam::Player : ETeam::Enemy;
        Unit.HP = Index == 0 ? 40.f : 100.f;
        Unit.MaxHP = 100.f;
        Unit.MP = 2;
        Unit.GridCoord = FIntPoint(0, Index * 3);
        if (Index == 0) Unit.Consumables = {Stack};
        FCombatCheckpointRoundPlan& Plan = Checkpoint.RoundPlans.AddDefaulted_GetRef();
        Plan.UnitId = Unit.RoundUnitId;
        Plan.bReady = true;
        Plan.Command.UnitId = Unit.RoundUnitId;
        Plan.Command.TargetCoord = Plan.Command.DestinationCoord = Unit.GridCoord;
        if (Index == 0)
        {
            Plan.Command.SkillId = Skill.SkillId;
            Plan.Command.TargetUnitId = Unit.RoundUnitId;
        }
    }
    if (!TestTrue(TEXT("A Ready consumable command validates separately from acquired and equipped weapon skills"), CombatPlanValidation::ValidateCheckpointPlans(Checkpoint, Error))) return false;
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes)) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("The standard SaveGame serializer retains the Ready state"), Restored.Get())) return false;
    TestTrue(TEXT("Resume keeps exactly the pre-release HP, MP, stock, tag, stable DA path and request"), FCombatCheckpointData::StaticStruct()->CompareScriptStruct(&Checkpoint, &Restored->CombatCheckpoint, 0) && CombatPlanValidation::ValidateCheckpointPlans(Restored->CombatCheckpoint, Error));
    const auto Rejected = [this, &Checkpoint, &Error](TFunctionRef<void(FCombatCheckpointData&)> Mutate, const TCHAR* Reason)
    {
        FCombatCheckpointData Invalid = Checkpoint;
        Mutate(Invalid);
        TestFalse(Reason, CombatPlanValidation::ValidateCheckpointPlans(Invalid, Error));
    };
    Rejected([](FCombatCheckpointData& Value) { Value.Units[0].Consumables[0].Quantity = 0; }, TEXT("An empty saved stack cannot fund a prepared action"));
    Rejected([](FCombatCheckpointData& Value) { Value.Units[0].Consumables[0].ItemTag = FGameplayTag(); }, TEXT("Missing content classification cannot bypass item validation"));
    Rejected([](FCombatCheckpointData& Value) { Value.Units[0].Consumables[0].Skill = FSoftObjectPath(TEXT("/Engine/Transient.HealthPotion")); }, TEXT("A transient asset cannot become a persistent action identity"));
    Rejected([](FCombatCheckpointData& Value) { Value.Units[0].PartyControlMode = EPartyControlMode::ServerAI; }, TEXT("An AI cannot author a saved consumable request"));
    Rejected([](FCombatCheckpointData& Value) { Value.Units[0].HP = 100.f; }, TEXT("Saved full HP rejects redundant recovery"));
    Rejected([](FCombatCheckpointData& Value) { Value.RoundPlans[0].Command.TargetUnitId = 2; }, TEXT("Saved consumables remain self-targeted"));
    return true;
}

#endif
