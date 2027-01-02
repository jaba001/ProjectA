#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunBagItemRules.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunSkillDependencies.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/RunRewardTestHelpers.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    FRunItemDefinition MakeSaleTestItem(const TCHAR* Name, const TCHAR* Tag, int32 Price = 5)
    {
        FRunItemDefinition Item;
        Item.Asset = FSoftObjectPath(FString::Printf(TEXT("/Game/User_JeHoon/Validation/T12/%s.%s"), Name, Name));
        Item.DisplayName = FText::FromString(Name);
        Item.Tags.AddTag(FGameplayTag::RequestGameplayTag(Tag));
        Item.Price = Price;
        return Item;
    }

    FRunItemSaleCommand MakeSaleCommand(const FRunPartyMember& Member, const FRunItemShopState& Shop, const FRunEncounterProgress& Encounter, int32 ItemIndex)
    {
        FRunItemSaleCommand Command;
        Command.CharacterId = Member.CharacterId;
        Command.ItemIndex = ItemIndex;
        Command.Asset = Member.Items[ItemIndex].Asset;
        Command.ItemInstanceId = Member.Items[ItemIndex].ItemInstanceId;
        Command.ExpectedEquipmentRevision = Member.Equipment.Revision;
        Command.ExpectedShopRevision = Shop.Revision;
        Command.EncounterId = Encounter.SelectedEncounterId;
        return Command;
    }

    bool SameSaleParty(const TArray<FRunPartyMember>& Left, const TArray<FRunPartyMember>& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FRunPartyMember::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    }

    struct FItemSaleFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        FString Slot = TEXT("ItemSale_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FText Error;

        FItemSaleFixture()
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            Run->EnableCheckpointSaving(Slot);
        }

        ~FItemSaleFixture()
        {
            Run->OnRunStateChanged.Clear();
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
        }

        bool Initialize(bool bTarget = false)
        {
            if (!Run->PartyDefinition) return false;
            TArray<FRunPartyMember> Party;
            for (int32 Index = 0; Index < 2; ++Index)
            {
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.ClassId = Index == 0 ? TEXT("Warrior") : TEXT("Archer");
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("Sale owner %d"), Index));
                Member.bCreated = true;
                Member.bPlayerControlled = Index == 0;
            }
            return bTarget ? Run->InitializeTargetRun(Party, Error) : Run->InitializeRun(Party, Error);
        }

        TArray<uint8> ReadBytes() const
        {
            TArray<uint8> Bytes;
            UGameplayStatics::LoadDataFromSlot(Bytes, Slot, 0);
            return Bytes;
        }

        bool ReachPrototypeItemShop()
        {
            if (!Initialize() || !Run->BeginEncounter(TEXT("Combat_01")) || !Run->MarkCombatStarted()) return false;
            for (const FRunPartyMember& Member : Run->GetPartyMembers()) Run->UpdatePartyMemberHP(Member.SlotIndex, 70.0f);
            return Run->CompleteEncounter(ECombatResult::Victory) && RunRewardTests::CollectPendingGoldRewards(Run.Get()) && Run->ContinueRun() && Run->SelectRunEncounter(TEXT("Shop_02"));
        }

        bool ReachRewardItemShop()
        {
            if (!Initialize(true)) return false;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Saved) return false;
            bool bFound = false;
            for (int32 Seed = 0; Seed < 10000; ++Seed)
            {
                // Freeze a basic shop after the first reward so the transaction test is independent of random themes.
                // 거래 검증이 무작위 테마와 무관하도록 첫 보상 뒤의 기본상점을 고정합니다.
                Saved->TargetRun.EncounterSeed = Seed;
                TArray<FRunEncounterOffer> AfterReward;
                if (!UTargetRunDefinitionDataAsset::BuildOffers(Saved->TargetRun, 1, 0, AfterReward)) return false;
                if (!AfterReward.ContainsByPredicate([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag(); })) continue;
                if (!UTargetRunDefinitionDataAsset::BuildOffers(Saved->TargetRun, 0, 0, Saved->EncounterProgress.Offers)) return false;
                // Town Runs follow the town of the new seed.
                // 마을 Run은 새 시드의 마을을 따릅니다.
                if (Saved->TargetRun.IsTownRun() && !RunTownLayout::ApplyVisit(Saved->TargetRun, 0, Saved->EncounterProgress)) return false;
                bFound = true;
                break;
            }
            if (!bFound || !FRunCheckpointStorage::Save(Saved.Get(), Slot, Error) || !Run->LoadStandaloneCheckpoint(Error)) return false;
            while (Run->GetPhase() == ERunPhase::EncounterChoice)
            {
                // A town departs from its overview after one building.
                // 마을은 건물 하나를 들른 뒤 전경에서 출발합니다.
                const bool bOverview = Run->GetEncounterProgress().IsTownVisit() && Run->GetEncounterProgress().SelectedEncounterId.IsNone() && Run->GetPhase() == ERunPhase::EncounterChoice;
                if (Run->GetEncounterProgress().Offers.IsEmpty() || !Run->SelectRunEncounter(Run->GetEncounterProgress().Offers[0].EncounterId) || !Run->LeaveRunEncounter()) return false;
                if (bOverview && !Run->LeaveRunEncounter()) return false;
            }
            if (!Run->BeginEncounter(TEXT("TargetCombat_01"), RunPveDifficulty::GetMediumTag()) || !Run->MarkCombatStarted() || !Run->CompleteEncounter(ECombatResult::Victory) || !RunRewardTests::CollectPendingGoldRewards(Run.Get()) || !Run->ContinueRun()) return false;
            const FRunEncounterOffer* Basic = Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag(); });
            return Basic && Run->SelectRunEncounter(Basic->EncounterId);
        }

        bool Reload()
        {
            TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Instance.Get()));
            Restored->EnableCheckpointSaving(Slot);
            if (!Restored->LoadStandaloneCheckpoint(Error)) return false;
            Run->OnRunStateChanged.Clear();
            Run.Reset(Restored.Get());
            return true;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemSaleRulesTest, "ProjectA.Run.ItemSale.PriceOwnershipIdentityAndShiftedEquipment", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemSaleRulesTest::RunTest(const FString& Parameters)
{
    FRunPartyMember Member;
    Member.CharacterId = FGuid::NewGuid();
    Member.bCreated = true;
    Member.bHasSkillLoadout = true;
    Member.CurrentHP = 20.0f;
    Member.Gold = 10;
    Member.Equipment.bHasLoadout = true;
    Member.Equipment.Revision = 4;
    Member.Items = {MakeSaleTestItem(TEXT("UnsupportedSaleSword"), TEXT("Item.Weapon.Sword")), MakeSaleTestItem(TEXT("SaleDagger"), TEXT("Item.Weapon.Dagger")), MakeSaleTestItem(TEXT("SaleShield"), TEXT("Item.Weapon.Shield"))};
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FRunEquipmentSlot& Slot = Member.Equipment.Slots.AddDefaulted_GetRef();
        Slot.SlotTag = URunEquipmentCatalog::GetWeaponSlot(Index);
        Slot.ItemIndex = Index + 1;
    }
    Member.Skills = {FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack"))};
    FRunEncounterProgress Encounter;
    Encounter.SchemaVersion = 2;
    FRunEncounterOffer& Visit = Encounter.Offers.AddDefaulted_GetRef();
    Visit.EncounterId = TEXT("SaleShop");
    Visit.EncounterTag = FRunEncounterOffer::GetBasicItemShopTag();
    Encounter.SelectedEncounterId = Visit.EncounterId;
    FRunItemShopState Shop;
    Shop.SchemaVersion = 1;
    Shop.Revision = 5;
    const FRunItemSaleCommand Command = MakeSaleCommand(Member, Shop, Encounter, 0);
    FText Error;
    TestFalse(TEXT("The bag item intentionally has no supported equipment profile"), URunEquipmentCatalog::Get().ResolveProfile(Member.Items[0]) != nullptr);
    const int32 Prices[] = {MIN_int32, -1, 0, 1, 2, 3, 5, MAX_int32};
    const int32 ExpectedPrices[] = {0, 0, 0, 1, 1, 1, 2, 1073741823};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Prices); ++Index)
    {
        FRunItemDefinition Item = Member.Items[0];
        Item.Price = Prices[Index];
        TestEqual(TEXT("Price uses a safe half floor with a one-gold minimum only for positive prices"), RunItemSaleRules::GetPrice(Item), ExpectedPrices[Index]);
    }
    for (const FGameplayTag Tag : {FRunEncounterOffer::GetBasicItemShopTag(), FRunEncounterOffer::GetRarityItemShopTag(), FRunEncounterOffer::GetTagItemShopTag(), FRunEncounterOffer::GetItemShopTag()})
    {
        Encounter.Offers[0].EncounterTag = Tag;
        TestTrue(TEXT("All item shop tags buy eligible inventory regardless of their sale-stock query"), RunItemSaleRules::Validate(Member, Shop, Encounter, Command, Error));
    }
    Encounter.Offers[0].EncounterTag = FRunEncounterOffer::GetBasicItemShopTag();
    for (int32 Case = 0; Case < 14; ++Case)
    {
        FRunPartyMember Candidate = Member;
        FRunItemShopState CandidateShop = Shop;
        FRunEncounterProgress CandidateEncounter = Encounter;
        FRunItemSaleCommand Invalid = Command;
        if (Case == 0) Invalid.CharacterId = FGuid::NewGuid();
        else if (Case == 1) Invalid.Asset = Member.Items[1].Asset;
        else if (Case == 2) Invalid.ItemInstanceId = FGuid::NewGuid();
        else if (Case == 3) --Invalid.ExpectedEquipmentRevision;
        else if (Case == 4) --Invalid.ExpectedShopRevision;
        else if (Case == 5) Invalid.EncounterId = TEXT("AnotherVisit");
        else if (Case == 6) Invalid = MakeSaleCommand(Member, Shop, Encounter, 1);
        else if (Case == 7) Candidate.Gold = MAX_int32;
        else if (Case == 8) Candidate.CurrentHP = 0.0f;
        else if (Case == 9) Candidate.Items[0].Price = 0;
        else if (Case == 10) Candidate.Equipment.Revision = Invalid.ExpectedEquipmentRevision = MAX_int32;
        else if (Case == 11) CandidateShop.Revision = Invalid.ExpectedShopRevision = MAX_int32;
        else if (Case == 12) CandidateEncounter.Offers[0].EncounterTag = FRunEncounterOffer::GetConsumableShopTag();
        else Candidate.Items[0].bSaleLocked = true;
        const FRunPartyMember Before = Candidate;
        const FRunItemShopState BeforeShop = CandidateShop;
        TestFalse(FString::Printf(TEXT("Invalid sale case %d is rejected"), Case), RunItemSaleRules::Apply(Candidate, CandidateShop, CandidateEncounter, Invalid, Error));
        TestTrue(TEXT("Rejected sale preserves all item, equipment, skill and stock fields"), !Error.IsEmpty() && FRunPartyMember::StaticStruct()->CompareScriptStruct(&Before, &Candidate, 0) && FRunItemShopState::StaticStruct()->CompareScriptStruct(&BeforeShop, &CandidateShop, 0));
    }
    const FRunPartyMember Before = Member;
    if (!TestTrue(TEXT("An unsupported legacy bag item can be sold"), RunItemSaleRules::Apply(Member, Shop, Encounter, Command, Error))) return false;
    TestTrue(TEXT("Removing an earlier bag copy shifts both equipped indices without changing copies, skills or loadout mode"), Member.Items.Num() == 2 && RunItemShopCatalog::IsSameDefinition(Member.Items[0], Before.Items[1]) && RunItemShopCatalog::IsSameDefinition(Member.Items[1], Before.Items[2]) && Member.Equipment.Slots[0].ItemIndex == 0 && Member.Equipment.Slots[1].ItemIndex == 1 && Member.Equipment.bHasLoadout == Before.Equipment.bHasLoadout && Member.Skills == Before.Skills && Member.InnateSkills == Before.InnateSkills && Member.Gold == 12 && Member.Equipment.Revision == 5 && Shop.Revision == 6);
    TestFalse(TEXT("An old request cannot sell the item shifted into its former index"), RunItemSaleRules::Apply(Member, Shop, Encounter, Command, Error));
    Member = Before;
    Member.Equipment = FRunEquipmentState();
    const FRunItemSaleCommand LegacyCommand = MakeSaleCommand(Member, Shop, Encounter, 0);
    if (!TestTrue(TEXT("A legacy inventory sale advances its revision without enabling equipment"), RunItemSaleRules::Apply(Member, Shop, Encounter, LegacyCommand, Error))) return false;
    TestTrue(TEXT("Legacy skills and visual policy remain unchanged after sale"), !Member.Equipment.bHasLoadout && Member.Equipment.Revision == 1 && Member.Equipment.Slots.IsEmpty() && Member.Skills == Before.Skills && RunEquipmentRules::Validate(Member, Error));
    FRunPartyMember Uncreated;
    Uncreated.Equipment.Revision = 1;
    TestFalse(TEXT("An uncreated empty slot cannot acquire an inventory revision"), RunEquipmentRules::Validate(Uncreated, Error));
    Uncreated.bCreated = true;
    TestFalse(TEXT("A character without a skill loadout cannot acquire a legacy sale revision"), RunEquipmentRules::Validate(Uncreated, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemSaleAtomicTest, "ProjectA.Run.ItemSale.PublicAuthorityAtomicWriteRetryAndReload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemSaleAtomicTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!TestTrue(TEXT("A durable prototype item shop opens through public APIs"), Fixture.ReachPrototypeItemShop())) return false;
    const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
    const FRunItemShopOffer Offer = Fixture.Run->GetItemShopState().Offers[0];
    if (!TestTrue(TEXT("Purchase creates a real bag copy"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, Offer.OfferId, Fixture.Error, Fixture.Run->GetItemShopState().Revision))) return false;
    const FRunPartyMember Purchased = Fixture.Run->GetPartyMembers()[0];
    const FRunItemSaleCommand Command = MakeSaleCommand(Purchased, Fixture.Run->GetItemShopState(), Fixture.Run->GetEncounterProgress(), Purchased.Items.Num() - 1);
    FRunAccountId WrongOwner = Buyer.OwnerAccountId;
    WrongOwner.Subject += TEXT("_other");
    TestFalse(TEXT("A foreign account cannot sell the player's copy"), Fixture.Run->SellItem(WrongOwner, Command, Fixture.Error));
    const FRunPartyMember Companion = Fixture.Run->GetPartyMembers()[1];
    FRunItemSaleCommand CompanionCommand = MakeSaleCommand(Companion, Fixture.Run->GetItemShopState(), Fixture.Run->GetEncounterProgress(), 0);
    TestFalse(TEXT("The shared owner cannot sell an AI companion's inventory"), Fixture.Run->CanSellItem(Buyer.OwnerAccountId, CompanionCommand, Fixture.Error));
    const TArray<FRunPartyMember> Before = Fixture.Run->GetPartyMembers();
    const FRunItemShopState Stock = Fixture.Run->GetItemShopState();
    const TArray<uint8> Bytes = Fixture.ReadBytes();
    int32 Publications = 0;
    bool bDurableWhenPublished = false;
    Fixture.Run->OnRunStateChanged.AddLambda([&Fixture, &Publications, &bDurableWhenPublished]()
    {
        ++Publications;
        TStrongObjectPtr<URunSaveGame> Durable(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
        bDurableWhenPublished = Durable && SameSaleParty(Durable->Party, Fixture.Run->GetPartyMembers()) && FRunItemShopState::StaticStruct()->CompareScriptStruct(&Durable->ItemShopState, &Fixture.Run->GetItemShopState(), 0);
    });
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Injected save failure rejects the complete sale"), Fixture.Run->SellItem(Buyer.OwnerAccountId, Command, Fixture.Error));
    TestTrue(TEXT("Save failure preserves party, gold, equipment, skills, stock, bytes and publications"), SameSaleParty(Before, Fixture.Run->GetPartyMembers()) && FRunItemShopState::StaticStruct()->CompareScriptStruct(&Stock, &Fixture.Run->GetItemShopState(), 0) && Bytes == Fixture.ReadBytes() && Publications == 0);
    if (!TestTrue(TEXT("The same captured sale can retry after write failure"), Fixture.Run->SellItem(Buyer.OwnerAccountId, Command, Fixture.Error))) return false;
    const FRunPartyMember Sold = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("The half-price sale preserves every prior copy and publishes only after saving"), Publications == 1 && bDurableWhenPublished && Sold.Items.Num() == Purchased.Items.Num() - 1 && Sold.Gold == Purchased.Gold + RunItemSaleRules::GetPrice(Purchased.Items.Last()) && Sold.Skills == Purchased.Skills && Sold.InnateSkills == Purchased.InnateSkills && Sold.Equipment.Revision == Purchased.Equipment.Revision + 1);
    FRunItemShopState ExpectedStock = Stock;
    ++ExpectedStock.Revision;
    TestTrue(TEXT("Sale has no buyback or reroll and preserves every displayed product"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&ExpectedStock, &Fixture.Run->GetItemShopState(), 0));
    TestFalse(TEXT("Duplicate sale request cannot grant gold twice"), Fixture.Run->SellItem(Buyer.OwnerAccountId, Command, Fixture.Error));
    FRunEquipmentCommand OldDrag;
    OldDrag.CharacterId = Buyer.CharacterId;
    OldDrag.ItemIndex = Command.ItemIndex;
    OldDrag.TargetSlot = URunEquipmentCatalog::GetWeaponSlot(0);
    OldDrag.ExpectedRevision = Command.ExpectedEquipmentRevision;
    TestFalse(TEXT("A pre-sale drag is invalid after inventory removal"), Fixture.Run->ChangeEquipment(Buyer.OwnerAccountId, OldDrag, Fixture.Error));
    const TArray<FRunPartyMember> SoldParty = Fixture.Run->GetPartyMembers();
    const TArray<uint8> SoldBytes = Fixture.ReadBytes();
    if (!TestTrue(TEXT("A fresh subsystem reloads the sold inventory"), Fixture.Reload())) return false;
    TestTrue(TEXT("Continue preserves sale results without rewriting or paying again"), SameSaleParty(SoldParty, Fixture.Run->GetPartyMembers()) && SoldBytes == Fixture.ReadBytes());
    TestFalse(TEXT("Duplicate sale remains rejected after Continue"), Fixture.Run->SellItem(Buyer.OwnerAccountId, Command, Fixture.Error));
    if (!TestTrue(TEXT("Leave the item shop normally"), Fixture.Run->LeaveRunEncounter())) return false;
    TestFalse(TEXT("An old sale is unavailable after leaving the shop"), Fixture.Run->CanSellItem(Buyer.OwnerAccountId, Command, Fixture.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemSaleRewardReceiptTest, "ProjectA.Run.ItemSale.RewardReceiptAtomicSaleContinueAndCorruption", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemSaleRewardReceiptTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!TestTrue(TEXT("A new target reaches a real item reward and its following basic shop"), Fixture.ReachRewardItemShop())) return false;
    const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
    const FRunGoldRewardState Reward = Fixture.Run->GetGoldRewardState();
    if (!TestTrue(TEXT("판매하지 않은 전리품 수령 내역이 있다"), Reward.IsLoot() && Reward.Claims.Num() == Reward.ItemChoices.Num() && !Reward.Claims[0].bItemSold)) return false;
    const FRunItemDefinition Award = Reward.ItemChoices[Reward.Claims[0].ChoiceIndex];
    const int32 ItemIndex = Buyer.Items.IndexOfByPredicate([&Award](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Award.ItemInstanceId; });
    if (!TestTrue(TEXT("The selected award is owned as its exact original bag copy"), Buyer.Items.IsValidIndex(ItemIndex) && RunItemShopCatalog::IsSameDefinition(Award, Buyer.Items[ItemIndex]))) return false;
    const FRunItemSaleCommand Command = MakeSaleCommand(Buyer, Fixture.Run->GetItemShopState(), Fixture.Run->GetEncounterProgress(), ItemIndex);
    const TArray<uint8> Before = Fixture.ReadBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("A failed reward sale cannot publish a sold receipt"), Fixture.Run->SellItem(Buyer.OwnerAccountId, Command, Fixture.Error));
    TestTrue(TEXT("Failure retains the award, its unsold receipt, gold and exact bytes"), Before == Fixture.ReadBytes() && !Fixture.Run->GetGoldRewardState().Claims[0].bItemSold && Fixture.Run->GetPartyMembers()[0].Gold == Buyer.Gold && RunItemShopCatalog::IsSameDefinition(Fixture.Run->GetPartyMembers()[0].Items[ItemIndex], Award));
    if (!TestTrue(TEXT("Reward sale succeeds without discarding the prior claim"), Fixture.Run->SellItem(Buyer.OwnerAccountId, Command, Fixture.Error) && Fixture.Reload())) return false;
    TestTrue(TEXT("The sold receipt survives Continue and cannot pay or claim twice"), Fixture.Run->GetGoldRewardState().Claims[0].bItemSold && Fixture.Run->GetGoldRewardState().Claims[0].CharacterId == Buyer.CharacterId && Fixture.Run->GetGoldRewardState().Claims[0].ChoiceIndex == Reward.Claims[0].ChoiceIndex && !Fixture.Run->SelectGoldReward(Buyer.OwnerAccountId, Buyer.CharacterId, Reward.NodeId, Reward.Claims[0].ChoiceIndex, Fixture.Error) && !Fixture.Run->SellItem(Buyer.OwnerAccountId, Command, Fixture.Error));
    TStrongObjectPtr<URunSaveGame> Sold(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Sold) return false;
    for (int32 Case = 0; Case < 3; ++Case)
    {
        TStrongObjectPtr<URunSaveGame> Corrupt(DuplicateObject<URunSaveGame>(Sold.Get(), GetTransientPackage()));
        if (Case == 0) Corrupt->GoldRewardState.Claims[0].bItemSold = false;
        else if (Case == 1) Corrupt->Party[0].Items.Add(Award);
        else Corrupt->GoldRewardState.Claims[0].CharacterId = Corrupt->Party[1].CharacterId;
        if (!TestTrue(TEXT("Write an isolated malformed receipt fixture"), FRunCheckpointStorage::Save(Corrupt.Get(), Fixture.Slot, Fixture.Error))) return false;
        TStrongObjectPtr<URunStateSubsystem> Rejected(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
        Rejected->EnableCheckpointSaving(Fixture.Slot);
        TestFalse(TEXT("Missing sold marker, reintroduced sold copy or changed recipient cannot load"), Rejected->LoadStandaloneCheckpoint(Fixture.Error));
    }
    if (!FRunCheckpointStorage::Save(Sold.Get(), Fixture.Slot, Fixture.Error) || !Fixture.Reload()) return false;
    const FRunItemShopOffer NextOffer = Fixture.Run->GetItemShopState().Offers[0];
    TestTrue(TEXT("Subsequent shop commits continue to accept the valid sold receipt"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, NextOffer.OfferId, Fixture.Error, Fixture.Run->GetItemShopState().Revision) && Fixture.Run->LeaveRunEncounter() && Fixture.Reload());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunFirstArmorPurchaseTest, "ProjectA.Run.Equipment.FirstArmorPurchase", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunFirstArmorPurchaseTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!Fixture.ReachPrototypeItemShop()) return false;
    TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Saved || Saved->Party.IsEmpty()) return false;
    const FGameplayTag Body = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Body"));
    const FGameplayTagQuery Armor = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body")));
    // Use an armor-only stock and the exact purchase price to isolate the first equipment transaction.
    // 처음 방어구를 사서 장착하는 동작을 검증하도록 갑옷만 진열하고 구매가만큼 골드를 준비합니다.
    if (!RunItemShopCatalog::Roll(Saved->ItemShopState, false, Armor, Fixture.Error) || Saved->ItemShopState.Offers.IsEmpty()) return false;
    const FRunItemShopOffer& Offer = Saved->ItemShopState.Offers[0];
    Saved->Party[0].Gold = Offer.Item.Price;
    if (!FRunCheckpointStorage::Save(Saved.Get(), Fixture.Slot, Fixture.Error) || !Fixture.Reload()) return false;
    const FRunPartyMember Before = Fixture.Run->GetPartyMembers()[0];
    TestEqual(TEXT("첫 갑옷을 사기 전에는 몸통 슬롯이 비어 있다"), RunEquipmentRules::FindItemIndexAtSlot(Before, Body), INDEX_NONE);
    if (!Fixture.Run->PurchaseShopOffer(Before.OwnerAccountId, Before.CharacterId, Offer.OfferId, Fixture.Error, Saved->ItemShopState.Revision)) return false;
    const FRunPartyMember& Purchased = Fixture.Run->GetPartyMembers()[0];
    if (!TestTrue(TEXT("구매한 갑옷 한 벌을 가방에 추가한다"), Purchased.Gold == 0 && Purchased.Items.Num() == Before.Items.Num() + 1
        && RunItemShopCatalog::IsSameDefinition(Purchased.Items.Last(), Offer.Item) && RunEquipmentRules::FindItemIndexAtSlot(Purchased, Body) == INDEX_NONE)) return false;
    FRunEquipmentCommand Equip;
    Equip.CharacterId = Before.CharacterId;
    Equip.TargetSlot = Body;
    Equip.ItemIndex = Purchased.Items.Num() - 1;
    Equip.ExpectedRevision = Purchased.Equipment.Revision;
    if (!Fixture.Run->ChangeEquipment(Before.OwnerAccountId, Equip, Fixture.Error) || !Fixture.Reload()) return false;
    const FRunPartyMember& Restored = Fixture.Run->GetPartyMembers()[0];
    TestEqual(TEXT("이어하기 후에도 처음 산 갑옷이 장착되어 있다"), RunEquipmentRules::FindItemIndexAtSlot(Restored, Body), Equip.ItemIndex);
    TestFalse(TEXT("장비 변경과 이어하기는 회색 시작 의상을 추가하지 않는다"), Restored.Items.ContainsByPredicate(RunEquipmentRules::IsStartingOutfit));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunStartingOutfitSaleTest, "ProjectA.Run.ItemSale.StartingOutfitOwnership", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunStartingOutfitSaleTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!Fixture.ReachPrototypeItemShop()) return false;
    TStrongObjectPtr<URunSaveGame> Legacy(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Legacy || Legacy->Party.IsEmpty()) return false;
    if (!TestTrue(TEXT("회색 의상을 보유한 기존 저장을 복원한다"), RunEquipmentRules::EquipStartingOutfit(Legacy->Party[0], Fixture.Error)
        && FRunCheckpointStorage::Save(Legacy.Get(), Fixture.Slot, Fixture.Error) && Fixture.Reload())) return false;
    const FRunPartyMember Before = Fixture.Run->GetPartyMembers()[0];
    const FGameplayTag Slot = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Hands"));
    FRunEquipmentCommand Change;
    Change.CharacterId = Before.CharacterId;
    Change.ItemIndex = RunEquipmentRules::FindItemIndexAtSlot(Before, Slot);
    Change.ExpectedRevision = Before.Equipment.Revision;
    if (!TestTrue(TEXT("시작 장갑을 해제하고 저장을 다시 읽는다"), Fixture.Run->ChangeEquipment(Before.OwnerAccountId, Change, Fixture.Error) && Fixture.Reload())) return false;
    const FRunPartyMember Owner = Fixture.Run->GetPartyMembers()[0];
    if (!TestTrue(TEXT("저장 후 가방에 같은 장갑이 남아 있다"), Owner.Items.IsValidIndex(Change.ItemIndex)
        && !RunEquipmentRules::IsItemEquipped(Owner, Change.ItemIndex)
        && RunItemShopCatalog::IsSameDefinition(Before.Items[Change.ItemIndex], Owner.Items[Change.ItemIndex]))) return false;
    const FRunItemSaleCommand Sale = MakeSaleCommand(Owner, Fixture.Run->GetItemShopState(), Fixture.Run->GetEncounterProgress(), Change.ItemIndex);
    const TArray<uint8> Bytes = Fixture.ReadBytes();
    TestFalse(TEXT("해제한 시작 장갑도 판매할 수 없다"), Fixture.Run->SellItem(Owner.OwnerAccountId, Sale, Fixture.Error));
    TestTrue(TEXT("거부한 판매는 골드와 저장을 바꾸지 않는다"), Fixture.ReadBytes() == Bytes && Fixture.Run->GetPartyMembers()[0].Gold == Before.Gold);
    Change.TargetSlot = Slot;
    Change.ExpectedRevision = Owner.Equipment.Revision;
    TestTrue(TEXT("시작 장갑을 다시 장착해도 사본을 추가하지 않는다"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Change, Fixture.Error)
        && Fixture.Reload()
        && RunEquipmentRules::IsItemEquipped(Fixture.Run->GetPartyMembers()[0], Change.ItemIndex)
        && Fixture.Run->GetPartyMembers()[0].Items.Num() == Before.Items.Num());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemSaleLegacyTest, "ProjectA.Run.ItemSale.LegacyInventoryAndGoldReceiptCompatibility", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemSaleLegacyTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!TestTrue(TEXT("A prototype with original acquired-skill policy reaches its item shop"), Fixture.ReachPrototypeItemShop())) return false;
    TStrongObjectPtr<URunSaveGame> Legacy(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Legacy || Legacy->WeaponSkillAcquisitionVersion != 0 || Legacy->GoldRewardState.Claims.Num() != 1) return false;
    const FRunItemDefinition Unsupported = MakeSaleTestItem(TEXT("LegacySaleSword"), TEXT("Item.Weapon.Sword"));
    Legacy->ItemShopState.Catalog.Add(Unsupported);
    Legacy->Party[0].Items.RemoveAll(RunEquipmentRules::IsStartingOutfit);
    Legacy->Party[0].Items.Add(Unsupported);
    Legacy->Party[0].Equipment = FRunEquipmentState();
    if (!TestTrue(TEXT("An old no-loadout inventory and unsupported bag copy remain loadable"), FRunCheckpointStorage::Save(Legacy.Get(), Fixture.Slot, Fixture.Error) && Fixture.Reload())) return false;
    const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
    const FRunItemSaleCommand Command = MakeSaleCommand(Buyer, Fixture.Run->GetItemShopState(), Fixture.Run->GetEncounterProgress(), Buyer.Items.Num() - 1);
    if (!TestTrue(TEXT("Selling a legacy unsupported copy persists its new inventory revision"), Fixture.Run->SellItem(Buyer.OwnerAccountId, Command, Fixture.Error) && Fixture.Reload())) return false;
    const FRunPartyMember Sold = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("Old skills, unconfigured equipment visuals and schema-one gold receipt remain unchanged"), Sold.Equipment.Revision == 1 && !Sold.Equipment.bHasLoadout && Sold.Equipment.Slots.IsEmpty() && Sold.Skills == Buyer.Skills && Sold.InnateSkills == Buyer.InnateSkills && Sold.Gold == Buyer.Gold + 2 && Fixture.Run->GetGoldRewardState().SchemaVersion == 1 && !Fixture.Run->GetGoldRewardState().Claims[0].bItemSold);
    TStrongObjectPtr<URunSaveGame> Corrupt(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Corrupt) return false;
    Corrupt->GoldRewardState.Claims[0].bItemSold = true;
    if (!FRunCheckpointStorage::Save(Corrupt.Get(), Fixture.Slot, Fixture.Error)) return false;
    TStrongObjectPtr<URunStateSubsystem> Rejected(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Rejected->EnableCheckpointSaving(Fixture.Slot);
    TestFalse(TEXT("A gold-only receipt cannot claim that an item was sold"), Rejected->LoadStandaloneCheckpoint(Fixture.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunBagCompanionTest, "ProjectA.Run.BagItems.CompanionEquipmentAndReturn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunBagCompanionTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!Fixture.Initialize(true)) return false;
    TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Saved || !Saved->EncounterProgress.IsTownVisit()) return false;
    FRandomStream Random(17);
    TArray<FRunItemDefinition> Gifts;
    for (const FName Id : {FName(TEXT("Armor_Chest_White")), FName(TEXT("Armor_Chest_White")), FName(TEXT("Armor_Chest_Blue_Agi")), FName(TEXT("Weapon_Staff_White"))})
    {
        const FRunItemDefinition* Base = Saved->ItemShopState.Catalog.FindByPredicate([Id](const FRunItemDefinition& Entry) { return Entry.ItemId == Id; });
        if (!Base || !RunWeaponSkillRules::Generate(*Base, Saved->WeaponSkillRules, Random, Gifts.AddDefaulted_GetRef(), Fixture.Error)) return false;
    }
    // Lock the copies that are worn, returned and passed back, so each exact comparison also checks the sale lock.
    // 장착·반환·재전달하는 사본에 판매 제한을 걸어 아래의 사본 비교가 제한 유지까지 확인합니다.
    Gifts[0].bSaleLocked = Gifts[1].bSaleLocked = true;
    Saved->Party[0].Items.Append(Gifts);
    if (!FRunCheckpointStorage::Save(Saved.Get(), Fixture.Slot, Fixture.Error) || !Fixture.Reload()) return false;
    const TArray<FRunPartyMember> InitialParty = Fixture.Run->GetPartyMembers();
    const FRunPartyMember& Sender = InitialParty[0];
    const FRunPartyMember& Ally = InitialParty[1];
    if (!TestFalse(TEXT("전달자의 초기 장비가 있다"), Sender.Equipment.Slots.IsEmpty())) return false;
    const FGameplayTag Body = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Body"));
    const auto IsWearing = [&Fixture, Body](const FRunItemDefinition& Expected)
    {
        const FRunPartyMember& Member = Fixture.Run->GetPartyMembers()[1];
        const int32 Index = RunEquipmentRules::FindItemIndexAtSlot(Member, Body);
        return Member.Items.IsValidIndex(Index) && RunItemShopCatalog::IsSameDefinition(Member.Items[Index], Expected);
    };
    TArray<FRunBagItemNotice> Notices;
    FRunBagItemCommand Command;
    Command.CharacterId = Sender.CharacterId;
    Command.ItemInstanceId = Gifts[0].ItemInstanceId;
    Command.ExpectedRevision = Sender.Equipment.Revision;
    Command.RecipientId = Sender.CharacterId;
    const auto Submit = [&]() { return Fixture.Run->ChangeBagItem(Sender.OwnerAccountId, Command, Notices, Fixture.Error); };
    TestFalse(TEXT("자기 자신에게 전달할 수 없다"), Submit());
    Command.RecipientId = FGuid::NewGuid();
    TestFalse(TEXT("파티에 없는 캐릭터에게 전달할 수 없다"), Submit());
    Command.RecipientId = Ally.CharacterId;
    FRunAccountId Stranger = Sender.OwnerAccountId;
    Stranger.Subject += TEXT("_other");
    TestFalse(TEXT("제삼자는 전달할 수 없다"), Fixture.Run->ChangeBagItem(Stranger, Command, Notices, Fixture.Error));
    Command.ItemInstanceId = Sender.Items[Sender.Equipment.Slots[0].ItemIndex].ItemInstanceId;
    TestFalse(TEXT("장착한 아이템은 보낼 수 없다"), Submit());
    Command.ItemInstanceId = Gifts[0].ItemInstanceId;
    const TArray<uint8> Before = Fixture.ReadBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장이 실패하면 AI 장착도 취소한다"), Submit());
    TestTrue(TEXT("저장 실패 시 저장 파일과 두 가방과 알림을 유지한다"), Before == Fixture.ReadBytes() && Notices.IsEmpty()
        && SameSaleParty(InitialParty, Fixture.Run->GetPartyMembers()));
    if (!TestTrue(TEXT("첫 갑옷은 동료가 받아서 장착한다"), Submit() && Fixture.Reload()
        && IsWearing(Gifts[0]) && Notices.IsEmpty())) return false;
    TestFalse(TEXT("이미 처리한 명령을 재실행하지 않는다"), Submit());
    for (const int32 Index : {1, 3})
    {
        Command.ItemInstanceId = Gifts[Index].ItemInstanceId;
        Command.ExpectedRevision = Fixture.Run->GetPartyMembers()[0].Equipment.Revision;
        if (!TestTrue(TEXT("동급 중복 갑옷과 궁수의 활 조합에 맞지 않는 지팡이는 원래 보낸 이에게 반환한다"), Submit() && Notices.Num() == 1)) return false;
        const FRunBagItemNotice& Notice = Notices[0];
        TestTrue(TEXT("반환 알림은 원래 보낸 사람에게만 보낸다"), Notice.bReturned
            && Notice.RecipientId == Sender.CharacterId
            && Notice.SenderId == Ally.CharacterId
            && Notice.ItemName == Gifts[Index].DisplayName.ToString());
        const FRunPartyMember& Owner = Fixture.Run->GetPartyMembers()[0];
        TestTrue(TEXT("반환 후 기존 장비와 전달한 정확한 사본을 유지한다"), IsWearing(Gifts[0])
            && Owner.Items.ContainsByPredicate([&](const FRunItemDefinition& Item) { return RunItemShopCatalog::IsSameDefinition(Item, Gifts[Index]); }));
        TestFalse(TEXT("같은 요청으로 반환 알림을 다시 유발하지 않는다"), Submit());
    }
    Command.ExpectedRevision = Fixture.Run->GetPartyMembers()[0].Equipment.Revision;
    Command.ItemInstanceId = Gifts[2].ItemInstanceId;
    if (!TestTrue(TEXT("상위 갑옷으로 교체하고 벗은 갑옷을 비어 있는 동료에게 전달한다"), Submit() && Fixture.Reload()
        && IsWearing(Gifts[2]) && Notices.Num() == 1)) return false;
    TestTrue(TEXT("AI가 준 장비는 새 사본을 만들지 않는다"), !Notices[0].bReturned
        && Notices[0].RecipientId == Sender.CharacterId
        && Notices[0].SenderId == Ally.CharacterId
        && RunItemShopCatalog::IsSameDefinition(Fixture.Run->GetPartyMembers()[0].Items.Last(), Gifts[0]));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTacticAllyTest, "ProjectA.Run.Equipment.TacticAlly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTacticAllyTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!TestTrue(TEXT("두 명이 마을에 도착한다"), Fixture.Initialize(true))) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Save) return false;
    const FRunItemDefinition* Helmet = Save->ItemShopState.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Armor_Head_Green_Bodyguard"); });
    FRandomStream Random(45);
    FRunPartyMember& Owner = Save->Party[0];
    if (!Helmet || !RunWeaponSkillRules::Generate(*Helmet, Save->WeaponSkillRules, Random, Owner.Items.AddDefaulted_GetRef(), Fixture.Error)) return false;
    if (!FRunCheckpointStorage::Save(Save.Get(), Fixture.Slot, Fixture.Error) || !Fixture.Reload()) return false;
    FRunTacticAllyCommand Command{Owner.CharacterId, Save->Party[1].CharacterId, Owner.Equipment.Revision};
    const auto Submit = [&]() { return Fixture.Run->ChangeTacticAlly(Owner.OwnerAccountId, Command, Fixture.Error); };
    TestFalse(TEXT("투구가 가방에만 있으면 지정할 수 없다"), Submit());
    FRunEquipmentCommand Equip;
    Equip.CharacterId = Owner.CharacterId;
    Equip.ExpectedRevision = Owner.Equipment.Revision;
    Equip.ItemIndex = Owner.Items.Num() - 1;
    Equip.TargetSlot = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"));
    if (!TestTrue(TEXT("호위병의 투구 착용"), Fixture.Run->ChangeEquipment(Owner.OwnerAccountId, Equip, Fixture.Error))) return false;
    TestFalse(TEXT("이전 장비 버전으로 지정할 수 없다"), Submit());
    Command.ExpectedRevision = Fixture.Run->GetPartyMembers()[0].Equipment.Revision;
    Command.AllyId = Owner.CharacterId;
    TestFalse(TEXT("자기 자신은 지정할 수 없다"), Submit());
    Command.AllyId = FGuid::NewGuid();
    TestFalse(TEXT("파티에 없는 대상 거절"), Submit());
    Command.AllyId = Save->Party[1].CharacterId;
    FRunAccountId Stranger = Owner.OwnerAccountId;
    Stranger.Subject += TEXT("_other");
    TestFalse(TEXT("다른 소유자의 전술 변경 거절"), Fixture.Run->ChangeTacticAlly(Stranger, Command, Fixture.Error));
    const TArray<uint8> Before = Fixture.ReadBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 지정을 취소한다"), Submit());
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("실패한 대상과 버전을 공개하지 않는다"), Fixture.ReadBytes() == Before
        && !Fixture.Run->GetPartyMembers()[0].Equipment.TacticAllyId.IsValid()
        && Fixture.Run->GetPartyMembers()[0].Equipment.Revision == Command.ExpectedRevision);
    if (!TestTrue(TEXT("동료 지정과 이어하기"), Submit() && Fixture.Reload())) return false;
    TArray<FRunPartyMember> Party = Fixture.Run->GetPartyMembers();
    TestEqual(TEXT("지정한 동료의 ID를 복원한다"), Party[0].Equipment.TacticAllyId, Command.AllyId);
    TestEqual(TEXT("전술 대상으로 생존 동료를 자동 선택한다"), RunItemAiRules::ChooseCompanionAlly(Party[0], Party), Command.AllyId);
    FSnapshotItemCatalog Catalog(Party);
    FPartySnapshot Mirror;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FPartySnapshotMember& Copy = Mirror.Members.AddDefaulted_GetRef();
        Copy.FormationSlot = Index;
        Copy.MirrorSourceSlot = Party[Index % 2].SlotIndex;
        Copy.bPartyMirror = true;
    }
    TestEqual(TEXT("첫 복제 조는 같은 조의 두 번째 동료를 호위한다"), Catalog.ResolveMirrorAllySlot(Mirror, Mirror.Members[0]), 1);
    TestEqual(TEXT("두 번째 복제 조의 호위 대상이 첫 조와 섞이지 않는다"), Catalog.ResolveMirrorAllySlot(Mirror, Mirror.Members[2]), 3);
    Mirror.Members.Pop();
    TestEqual(TEXT("불완전한 복제 조는 다른 조에서 대상을 빌리지 않는다"), Catalog.ResolveMirrorAllySlot(Mirror, Mirror.Members[2]), INDEX_NONE);
    Party[1].CurrentHP = 0.f;
    TestEqual(TEXT("지정 동료가 사망하면 기본 전술을 쓴다"), RunItemAiRules::ResolveAllySlot(Party[0], Party), INDEX_NONE);
    TestEqual(TEXT("전멸 후 저장해도 상대는 출전 당시 지정 동료를 유지한다"), Catalog.ResolveMirrorAllySlot(Mirror, Mirror.Members[0]), 1);
    TestEqual(TEXT("출전하지 않은 동료는 전멸 후에도 지정하지 않는다"), Catalog.ResolveMirrorAllySlot(Mirror, Mirror.Members[2]), INDEX_NONE);
    Command.AllyId.Invalidate();
    TestFalse(TEXT("오래된 장비 버전으로 해제할 수 없다"), Submit());
    Command.ExpectedRevision = Party[0].Equipment.Revision;
    if (!TestTrue(TEXT("지정 해제와 이어하기"), Submit() && Fixture.Reload())) return false;
    TestFalse(TEXT("해제 상태가 유지된다"), Fixture.Run->GetPartyMembers()[0].Equipment.TacticAllyId.IsValid());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunBagPurchaseTest, "ProjectA.Run.BagItems.PurchaseAndGive", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunBagPurchaseTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!TestTrue(TEXT("첫 마을 갑옷 상점에 입장"), Fixture.Initialize(true) && Fixture.Run->SelectRunEncounter(TEXT("Shop_Item_Body")))) return false;
    const TArray<FRunPartyMember> Before = Fixture.Run->GetPartyMembers();
    const FRunPartyMember& Buyer = Before[0];
    const FRunPartyMember& Ally = Before[1];
    const FRunItemShopState Stock = Fixture.Run->GetItemShopState();
    const FRunChoiceLog Log = Fixture.Run->GetChoiceLog();
    const TArray<uint8> Bytes = Fixture.ReadBytes();

    // Use the current stock and the same AI rules as a manual transfer to cover acceptance followed by return.
    // 실제 진열에서 수동 전달과 같은 AI 판정으로 첫 장착 뒤 반환할 상품을 고릅니다.
    const FRunItemShopOffer* Returned = nullptr;
    const FRunItemShopOffer* Accepted = Stock.Offers.FindByPredicate([&](const FRunItemShopOffer& First)
    {
        FRunPartyMember Equipped;
        if (!RunBagItemRules::FindUpgrade(Ally, First.Item, Equipped)) return false;
        Returned = Stock.Offers.FindByPredicate([&](const FRunItemShopOffer& Second)
        {
            FRunPartyMember Trial;
            return First.OfferId != Second.OfferId && !RunBagItemRules::FindUpgrade(Equipped, Second.Item, Trial);
        });
        return Returned != nullptr;
    });
    if (!TestNotNull(TEXT("장착할 갑옷과 그다음에 반환할 갑옷이 있다"), Accepted)) return false;
    FRunShopPurchaseCommand Command{Buyer.CharacterId, Accepted->OfferId, Stock.Revision, Buyer.CharacterId};
    TArray<FRunBagItemNotice> Notices;
    const auto Submit = [&]() { return Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Command, Notices, Fixture.Error); };
    int32 Publications = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Publications]() { ++Publications; });
    TestFalse(TEXT("자기 자신을 수신자로 지정할 수 없다"), Submit());
    Command.RecipientId = FGuid::NewGuid();
    TestFalse(TEXT("파티 밖 수신자를 거절한다"), Submit());
    Command.RecipientId = Ally.CharacterId;
    Command.OfferId = FRunItemShopState::GetRerollOfferId();
    TestFalse(TEXT("전달 요청으로 리롤할 수 없다"), Submit());
    Command.OfferId = Accepted->OfferId;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장이 실패하면 구매와 전달을 모두 취소한다"), Submit());
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("실패하면 결제·장착·진열·선택 기록·알림이 남지 않는다"), Publications == 0
        && Notices.IsEmpty()
        && Fixture.ReadBytes() == Bytes
        && SameSaleParty(Before, Fixture.Run->GetPartyMembers())
        && FRunItemShopState::StaticStruct()->CompareScriptStruct(&Stock, &Fixture.Run->GetItemShopState(), 0)
        && FRunChoiceLog::StaticStruct()->CompareScriptStruct(&Log, &Fixture.Run->GetChoiceLog(), 0));
    if (!TestTrue(TEXT("재시도로 결제와 전달을 한 번만 확정한다"), Submit()
        && Publications == 1
        && Notices.IsEmpty())) return false;
    TestFalse(TEXT("이미 확정한 구매와 전달은 반복할 수 없다"), Submit());
    if (!TestTrue(TEXT("장착한 상태를 다시 불러온다"), Fixture.Reload())) return false;
    const FRunPartyMember& Equipped = Fixture.Run->GetPartyMembers()[1];
    const int32 Index = RunEquipmentRules::FindItemIndexAtSlot(Equipped, FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Body")));
    TestTrue(TEXT("구매한 사본 하나만 동료에게 장착한다"), Equipped.Items.IsValidIndex(Index)
        && RunItemShopCatalog::IsSameDefinition(Equipped.Items[Index], Accepted->Item)
        && Equipped.Items.Num() == Ally.Items.Num() + 1
        && Fixture.Run->GetPartyMembers()[0].Items.Num() == Buyer.Items.Num());
    const TArray<FRunChoiceRecord>& Records = Fixture.Run->GetChoiceLog().Records;
    TestTrue(TEXT("선택 기록과 비용은 구매한 사람에게 한 번만 귀속한다"), Records.Num() == Log.Records.Num() + 1
        && Records.Last().Kind == ERunChoiceKind::Purchase
        && Records.Last().CharacterId == Buyer.CharacterId
        && Records.Last().Gold == -Accepted->Item.Price
        && Fixture.Run->GetPartyMembers()[0].Gold == Buyer.Gold - Accepted->Item.Price);
    Command.ExpectedShopRevision = Fixture.Run->GetItemShopState().Revision;
    Command.OfferId = Returned->OfferId;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("반환 결과도 저장에 실패하면 결제하지 않는다"), Submit());
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("저장하지 못한 반환은 통지하지 않는다"), Notices.IsEmpty() && Fixture.Run->GetPartyMembers()[0].Gold == Buyer.Gold - Accepted->Item.Price);
    if (!TestTrue(TEXT("재시도하면 반환과 구매를 함께 저장한다"), Submit() && Fixture.Reload())) return false;
    TestTrue(TEXT("동료가 쓰지 않는 사본은 원래 구매자만 받는다"), Notices.Num() == 1
        && Notices[0].bReturned
        && Notices[0].RecipientId == Buyer.CharacterId
        && Notices[0].SenderId == Ally.CharacterId
        && Fixture.Run->GetPartyMembers()[0].Items.Num() == Buyer.Items.Num() + 1
        && RunItemShopCatalog::IsSameDefinition(Fixture.Run->GetPartyMembers()[0].Items.Last(), Returned->Item));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunBagSkillDependenciesTest, "ProjectA.Run.BagItems.SkillDependencies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunBagSkillDependenciesTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!Fixture.Initialize(true)) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
    if (!Save || Save->Party.Num() < 2) return false;
    FRunPartyMember& Sender = Save->Party[0];
    FRunPartyMember& Archer = Save->Party[1];
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    const int32 Worn = RunEquipmentRules::FindItemIndexAtSlot(Archer, Off);
    if (!Archer.Items.IsValidIndex(Worn)) return false;
    const auto FindItem = [&Save](FName Id)
    {
        return Save->ItemShopState.Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
    };
    const FRunItemDefinition* Quiver = FindItem(TEXT("Quiver_Blue"));
    FRandomStream Random(319);
    FRunItemDefinition Gift;
    if (!Quiver || !RunWeaponSkillRules::Generate(*Quiver, Save->WeaponSkillRules, Random, Gift, Fixture.Error)) return false;
    TestTrue(TEXT("탄약이 충분한 상위 화살통은 교체 가능"), RunSkillDependencies::PreviewChange(Archer, Gift, Off).IsEmpty());
    Gift.AmmoSpent = RunEquipmentRules::GetQuiverCapacity(Gift);
    const FString Warning = RunSkillDependencies::PreviewChange(Archer, Gift, Off).ToString();
    TestTrue(TEXT("빈 화살통 교체 시 막히는 사격과 이유를 알림"), Warning.Contains(TEXT("사격")) && Warning.Contains(TEXT("탄약 부족")));
    const int32 Bow = RunEquipmentRules::FindItemIndexAtSlot(Archer, URunEquipmentCatalog::GetWeaponSlot(0));
    if (!Archer.Items.IsValidIndex(Bow)) return false;
    const FString RemoveBow = RunSkillDependencies::PreviewChange(Archer, Archer.Items[Bow], FGameplayTag(), Bow).ToString();
    TestTrue(TEXT("활을 빼면 필수 무기와 함께 사격이 사라진다"), RemoveBow.Contains(TEXT("사격")) && RemoveBow.Contains(TEXT("필수 무기")));
    FRunBagItemCommand Command;
    Command.CharacterId = Sender.CharacterId;
    Command.RecipientId = Archer.CharacterId;
    Command.ItemIndex = Sender.Items.Add(Gift);
    Command.ItemInstanceId = Gift.ItemInstanceId;
    Command.ExpectedRevision = Sender.Equipment.Revision;
    const TArray<FGuid> Humans = {Sender.CharacterId};
    TArray<FRunBagItemNotice> Notices;
    if (!TestTrue(TEXT("빈 화살통 전달 처리"), RunBagItemRules::Apply(*Save, Command, Humans, Notices, Fixture.Error))) return false;
    TestTrue(TEXT("AI가 사격을 잃는 교체를 보류하고 원래 사본을 돌려줌"), Notices.Num() == 1
        && Notices[0].bReturned
        && RunEquipmentRules::FindItemIndexAtSlot(Archer, Off) == Worn
        && Sender.Items.Last().ItemInstanceId == Gift.ItemInstanceId);

    // Isolate conversion by first omitting the dagger's independent poison-on-hit rule.
    // 우선 단검 자체의 별도 중독 적중 효과를 빼고 전환을 검증합니다.
    const FRunItemDefinition* Gloves = FindItem(TEXT("Common_Hands_Miasma"));
    if (!Gloves) return false;
    FRunEquipmentVisual Weapon;
    Weapon.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
    Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
    Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Strike")));
    Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Cut")));
    Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Extract")));
    FRunEquipmentVisual Hands;
    Hands.ItemTags = Gloves->Tags;
    FCombatRoundUnitView Entry;
    Entry.UnitId = 0;
    TArray<FCombatRoundSkill> Actions;
    TSet<FSoftObjectPath> Replaced;
    if (!RunWeaponActives::Append({Weapon, Hands}, Entry, Actions, Replaced, Fixture.Error)) return false;
    const auto* Extract = Actions.FindByPredicate([](const FCombatRoundSkill& Skill) { return Skill.SkillId == TEXT("Skill.Active.Extract"); });
    if (!Extract) return false;
    TestTrue(TEXT("출혈을 중독으로 바꾸는 장갑이 공급 경로를 연다"), RunSkillDependencies::DescribeSupply(*Extract, Actions, {Weapon, Hands}).ToString().Contains(TEXT("핏줄 긋기")));
    TestTrue(TEXT("마지막 전환 장비를 빼면 중독 공급이 끊긴다"), RunSkillDependencies::DescribeSupply(*Extract, Actions, {Weapon}).ToString().Contains(TEXT("부여 불가")));
    const FRunItemDefinition* Needle = FindItem(TEXT("Common_Dagger_Open"));
    if (!Needle) return false;
    Weapon.ItemTags.AppendTags(Needle->Tags);
    const FString Alternate = RunSkillDependencies::DescribeSupply(*Extract, Actions, {Weapon}).ToString();
    TestTrue(TEXT("단검의 별도 적중 규칙이 남으면 장갑 없이도 공급 가능"), Alternate.Contains(TEXT("적중 효과")) && !Alternate.Contains(TEXT("부여 불가")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunBagDiscardTest, "ProjectA.Run.BagItems.DiscardRewardAndReload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunBagDiscardTest::RunTest(const FString& Parameters)
{
    FItemSaleFixture Fixture;
    if (!Fixture.ReachRewardItemShop()) return false;
    const FRunPartyMember Owner = Fixture.Run->GetPartyMembers()[0];
    const FRunGoldRewardState Reward = Fixture.Run->GetGoldRewardState();
    if (!TestTrue(TEXT("전리품을 모두 수령했다"), Reward.IsLoot() && Reward.Claims.Num() == Reward.ItemChoices.Num())) return false;
    FRunBagItemCommand Command;
    Command.CharacterId = Owner.CharacterId;
    Command.ItemInstanceId = Reward.ItemChoices[Reward.Claims[0].ChoiceIndex].ItemInstanceId;
    Command.ExpectedRevision = Owner.Equipment.Revision;
    TArray<FRunBagItemNotice> Notices;
    const auto Submit = [&]() { return Fixture.Run->ChangeBagItem(Owner.OwnerAccountId, Command, Notices, Fixture.Error); };
    if (!TestTrue(TEXT("버린 보상은 저장 후에도 제거 상태로 남는다"), Submit() && Fixture.Reload())) return false;
    const FRunGoldRewardClaim& Claim = Fixture.Run->GetGoldRewardState().Claims[0];
    const FRunPartyMember& After = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("골드 지급·판매·재수령 없이 기존 수령 기록만 유지한다"), Notices.IsEmpty()
        && Claim.CharacterId == Owner.CharacterId
        && Claim.bItemDiscarded
        && !Claim.bItemSold
        && After.Gold == Owner.Gold
        && After.Items.Num() == Owner.Items.Num() - 1
        && !After.Items.ContainsByPredicate([&](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Command.ItemInstanceId; }));
    TestFalse(TEXT("버린 보상은 다시 버릴 수 없다"), Submit());
    return true;
}

#endif
