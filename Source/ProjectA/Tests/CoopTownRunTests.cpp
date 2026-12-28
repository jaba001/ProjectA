#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/Authority/LocalRunAuthorityRecord.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunStateSubsystem.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    // A managed Run validates and writes the whole save on every request, so each step also checks its saved form.
    // 관리 Run은 요청마다 저장 전체를 검증하고 기록하므로 각 단계의 저장 형식도 함께 확인합니다.
    struct FCoopTownFixture
    {
        FString Namespace = TEXT("C_") + FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(28);
        FRunIdentityData Identity;
        TArray<FRunPartyMember> Party;
        TArray<TStrongObjectPtr<UGameInstance>> Instances;
        TArray<TStrongObjectPtr<URunStateSubsystem>> Runs;
        FText Error;

        explicit FCoopTownFixture(int32 Count)
        {
            Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
            Identity.Origin = ERunIdentityOrigin::LocalDevelopment;
            Identity.RunId = FGuid::NewGuid();
            Identity.HostEpoch = 1;
            for (int32 Index = 0; Index < Count; ++Index)
            {
                FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
                Participant.AccountId.Provider = TEXT("Development");
                Participant.AccountId.Subject = FString::Printf(TEXT("CoopOwner%d"), Index + 1);
                Participant.JoinOrdinal = Index + 1;
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("Coop Archer %d"), Index + 1));
                Member.ClassId = TEXT("Archer");
                Member.bCreated = true;
                Member.CharacterId = FGuid::NewGuid();
                Member.OwnerAccountId = Participant.AccountId;
            }
            Identity.HostAccountId = Account(0);
        }

        ~FCoopTownFixture()
        {
            for (const TStrongObjectPtr<URunStateSubsystem>& Run : Runs) Run->CloseManagedRun();
            const FString Slot = FLocalRunAuthorityStore(Namespace).GetSlotName(Identity.RunId);
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
            const FString Path = FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav"));
            IFileManager::Get().Delete(*(Path + TEXT(".lease")), false, true);
            IFileManager::Get().Delete(*(Path + TEXT(".txn")), false, true);
        }

        const FRunAccountId& Account(int32 Index) const { return Identity.OriginalParticipants[Index].AccountId; }
        FGuid Character(int32 Index) const { return Party[Index].CharacterId; }

        URunStateSubsystem* NewSession(int32 Index)
        {
            Instances.Emplace(NewObject<UGameInstance>());
            Runs.Emplace(NewObject<URunStateSubsystem>(Instances.Last().Get()));
            URunStateSubsystem* Run = Runs.Last().Get();
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            FLocalDevelopmentCallerContext Context;
            Context.StoreNamespace = Namespace;
            Context.AccountId = Account(Index);
            return Run->ConfigureLocalDevelopmentCaller(Context, Error) ? Run : nullptr;
        }

        URunStateSubsystem* StartTown()
        {
            URunStateSubsystem* Run = NewSession(0);
            if (!Run || !Run->CreateManagedRun(Party, Identity, Error, true)) return nullptr;
            for (const FRunPartyMember& Member : Run->GetPartyMembers()) const_cast<FRunPartyMember&>(Member).Gold = 100000;
            return Run;
        }

        static FName FindShop(const URunStateSubsystem* Run)
        {
            const FRunEncounterOffer* Shop = Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsItemShop(); });
            return Shop ? Shop->EncounterId : NAME_None;
        }

        static FGameplayTag Difficulty(const URunStateSubsystem* Run, int32 Index) { return Run->GetTargetRunState().PveDifficulty.Rules[Index].DifficultyTag; }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopTownShopTest, "ProjectA.Run.Coop.PersonalShops", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopTownShopTest::RunTest(const FString& Parameters)
{
    FCoopTownFixture Fixture(2);
    URunStateSubsystem* Run = Fixture.StartTown();
    if (!TestNotNull(TEXT("Two participants start a town Run"), Run))
    {
        AddError(Fixture.Error.ToString());
        return false;
    }
    TestTrue(TEXT("The party starts in a shared town with personal states"), Run->UsesPersonalTown() && Run->GetPhase() == ERunPhase::EncounterChoice);
    const FName Shop = FCoopTownFixture::FindShop(Run);
    const FGuid A = Fixture.Character(0);
    const FGuid B = Fixture.Character(1);
    TestFalse(TEXT("The party cannot enter a building as one"), Run->SelectRunEncounter(Shop));
    TestFalse(TEXT("The Host cannot enter for another character"), Run->EnterTownBuilding(Fixture.Account(0), B, Shop, Fixture.Error));
    if (!TestTrue(TEXT("A opens a shop"), Run->EnterTownBuilding(Fixture.Account(0), A, Shop, Fixture.Error))) AddError(Fixture.Error.ToString());
    TestTrue(TEXT("The party phase stays in town"), Run->GetPhase() == ERunPhase::EncounterChoice && Run->GetEncounterProgress().SelectedEncounterId.IsNone() && Run->GetItemShopState().Offers.IsEmpty());
    TestTrue(TEXT("B is still outside"), Run->FindPersonalState(B)->OpenEncounterId.IsNone());
    TestTrue(TEXT("B opens the same shop"), Run->EnterTownBuilding(Fixture.Account(1), B, Shop, Fixture.Error));

    const FGameplayPersonalView ViewA = FGameplayPersonalView::FromRun(Run, A);
    const FGameplayPersonalView ViewB = FGameplayPersonalView::FromRun(Run, B);
    if (!TestTrue(TEXT("Both see stock"), !ViewA.ItemShopState.Offers.IsEmpty() && !ViewB.ItemShopState.Offers.IsEmpty())) return false;
    TestTrue(TEXT("Every copy is a separate item"), ViewA.ItemShopState.Offers[0].Item.ItemInstanceId != ViewB.ItemShopState.Offers[0].Item.ItemInstanceId);
    const FName OfferA = ViewA.ItemShopState.Offers[0].OfferId;
    const int32 GoldB = Run->GetPartyMembers()[1].Gold;
    if (!TestTrue(TEXT("A buys"), Run->PurchaseShopOffer(Fixture.Account(0), A, OfferA, Fixture.Error, ViewA.ItemShopState.Revision))) AddError(Fixture.Error.ToString());
    TestFalse(TEXT("The Host cannot buy with B's gold"), Run->PurchaseShopOffer(Fixture.Account(0), B, OfferA, Fixture.Error, ViewB.ItemShopState.Revision));
    TestTrue(TEXT("A rerolls"), Run->PurchaseShopOffer(Fixture.Account(0), A, FRunItemShopState::GetRerollOfferId(), Fixture.Error, Run->FindPersonalState(A)->ShopRevision));
    const FGameplayPersonalView AfterB = FGameplayPersonalView::FromRun(Run, B);
    TestTrue(TEXT("B's stock, price and gold are untouched"), AfterB.ItemShopState.Revision == ViewB.ItemShopState.Revision && AfterB.ItemShopState.RerollPrice == ViewB.ItemShopState.RerollPrice
        && !AfterB.ItemShopState.Offers[0].bSold && Run->GetPartyMembers()[1].Gold == GoldB);
    TestTrue(TEXT("B still buys from the view it had"), Run->PurchaseShopOffer(Fixture.Account(1), B, ViewB.ItemShopState.Offers[0].OfferId, Fixture.Error, ViewB.ItemShopState.Revision));

    const int32 RevisionA = Run->FindPersonalState(A)->ShopRevision;
    const FGuid FirstItem = FGameplayPersonalView::FromRun(Run, A).ItemShopState.Offers[0].Item.ItemInstanceId;
    TestTrue(TEXT("A leaves"), Run->ExitTownBuilding(Fixture.Account(0), A, Fixture.Error));
    TestFalse(TEXT("A purchase outside the shop is rejected"), Run->PurchaseShopOffer(Fixture.Account(0), A, OfferA, Fixture.Error, RevisionA));
    TestTrue(TEXT("A comes back"), Run->EnterTownBuilding(Fixture.Account(0), A, Shop, Fixture.Error));
    const FGameplayPersonalView Reopened = FGameplayPersonalView::FromRun(Run, A);
    TestTrue(TEXT("The same stock reopens under a new revision"), Reopened.ItemShopState.Offers[0].Item.ItemInstanceId == FirstItem && Reopened.ItemShopState.Revision > RevisionA);

    // The remaining human keeps A's stock while B leaves its shop as an AI.
    // 남은 인간은 A의 진열을 유지하고 AI가 된 B는 상점에서 나옵니다.
    const FRunAuthorityStamp Stamp = Run->GetManagedStamp();
    Run->CloseManagedRun();
    URunStateSubsystem* Resumed = Fixture.NewSession(0);
    if (!TestTrue(TEXT("The Host resumes alone"), Resumed && Resumed->ResumeManagedRun(Stamp, {Fixture.Account(0)}, Fixture.Error) && Resumed->ConfirmManagedResumeStarted(Fixture.Error)))
    {
        AddError(Fixture.Error.ToString());
        return false;
    }
    TestTrue(TEXT("A is still inside with its stock"), Resumed->FindPersonalState(A)->OpenEncounterId == Shop && FGameplayPersonalView::FromRun(Resumed, A).ItemShopState.Offers[0].Item.ItemInstanceId == FirstItem);
    TestTrue(TEXT("B left but its stock is kept"), Resumed->FindPersonalState(B)->OpenEncounterId.IsNone() && !Resumed->FindPersonalState(B)->Stocks.IsEmpty());
    TestFalse(TEXT("The owner cannot take back an AI character"), Resumed->EnterTownBuilding(Fixture.Account(1), B, Shop, Fixture.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopTownVoteTest, "ProjectA.Run.Coop.QuestVoteAndSpoils", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopTownVoteTest::RunTest(const FString& Parameters)
{
    FCoopTownFixture Fixture(3);
    URunStateSubsystem* Run = Fixture.StartTown();
    if (!TestNotNull(TEXT("Three participants start a town Run"), Run))
    {
        AddError(Fixture.Error.ToString());
        return false;
    }
    const FGameplayTag Easy = FCoopTownFixture::Difficulty(Run, 0);
    const FGameplayTag Skip = RunPveDifficulty::GetSkippedTag();
    TestFalse(TEXT("The Host cannot skip the quest alone"), Run->SkipPveQuest());
    TestFalse(TEXT("The Host cannot leave for the quest alone"), Run->LeaveRunEncounter());
    TestTrue(TEXT("A personal board opens"), Run->ShowQuestBoard(Fixture.Account(1), Fixture.Character(1), true, Fixture.Error));
    TestTrue(TEXT("First vote"), Run->VoteQuest(Fixture.Account(0), Skip, Fixture.Error));
    TestTrue(TEXT("Second vote"), Run->VoteQuest(Fixture.Account(1), Easy, Fixture.Error));
    TestTrue(TEXT("A vote may change"), Run->VoteQuest(Fixture.Account(0), Easy, Fixture.Error));
    TestTrue(TEXT("Two of three voters decide nothing"), Run->GetQuestVote().Votes.Num() == 2 && !Run->GetQuestVote().Decision.IsValid() && !Run->ApplyQuestDecision());
    TestTrue(TEXT("Third vote"), Run->VoteQuest(Fixture.Account(2), Skip, Fixture.Error));
    TestTrue(TEXT("The majority wins"), Run->GetQuestVote().Decision == Easy);
    TestFalse(TEXT("A decided vote is closed"), Run->VoteQuest(Fixture.Account(2), Easy, Fixture.Error));
    TestTrue(TEXT("The party departs and leaves every board"), Run->ApplyQuestDecision() && Run->GetPhase() == ERunPhase::Map && !Run->FindPersonalState(Fixture.Character(1))->bQuestBoard);
    const FName Node = Run->GetNodes()[0].NodeId;
    TestFalse(TEXT("Another difficulty than the decision cannot start"), Run->BeginEncounter(Node, FCoopTownFixture::Difficulty(Run, 1)));
    if (!TestTrue(TEXT("The decided quest is won"), Run->BeginEncounter(Node, Easy) && Run->MarkCombatStarted() && Run->CompleteEncounter(ECombatResult::Victory)))
    {
        AddError(Run->GetSaveError().ToString());
        return false;
    }

    TSet<FGuid> Copies;
    int32 Total = 0;
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const FRunGoldRewardState& Reward = Run->FindPersonalState(Fixture.Character(Index))->Reward;
        TestTrue(TEXT("Each participant has its own spoils"), Reward.HasValidChoiceCount());
        for (const FRunItemDefinition& Item : Reward.ItemChoices) Copies.Add(Item.ItemInstanceId);
        Total += Reward.ItemChoices.Num();
    }
    TestEqual(TEXT("No copy is shared"), Copies.Num(), Total);
    TestFalse(TEXT("The Host cannot claim for another participant"), Run->SelectGoldReward(Fixture.Account(0), Fixture.Character(1), Node, 0, Fixture.Error));
    for (int32 Index = 0; Index < 3; ++Index)
    {
        TestFalse(TEXT("The party waits for every claim"), Run->ContinueRun());
        const int32 Before = Run->GetPartyMembers()[Index].Items.Num();
        if (!TestTrue(TEXT("Claim"), Run->SelectGoldReward(Fixture.Account(Index), Fixture.Character(Index), Node, 0, Fixture.Error))) AddError(Fixture.Error.ToString());
        TestTrue(TEXT("The claim adds items to its owner"), Run->GetPartyMembers()[Index].Items.Num() > Before);
        TestFalse(TEXT("A second claim is rejected"), Run->SelectGoldReward(Fixture.Account(Index), Fixture.Character(Index), Node, 0, Fixture.Error));
    }
    if (!TestTrue(TEXT("The party returns to the town"), Run->ContinueRun() && Run->GetPhase() == ERunPhase::EncounterChoice)) AddError(Run->GetSaveError().ToString());
    TestTrue(TEXT("The finished vote is cleared"), Run->GetQuestVote().Votes.IsEmpty() && !Run->GetQuestVote().Decision.IsValid());

    // Selling a received copy must be recorded on the owner's own claim to keep the save valid.
    // 받은 사본의 판매는 본인 수령 내역에 기록해야 저장이 유효합니다.
    const FGuid Seller = Fixture.Character(2);
    const FGuid Received = Run->FindPersonalState(Seller)->Reward.ItemChoices[0].ItemInstanceId;
    TestTrue(TEXT("A participant opens a shop after the quest"), Run->EnterTownBuilding(Fixture.Account(2), Seller, FCoopTownFixture::FindShop(Run), Fixture.Error));
    const FRunPartyMember& Member = Run->GetPartyMembers()[2];
    FRunItemSaleCommand Sale;
    Sale.CharacterId = Seller;
    Sale.ItemIndex = Member.Items.IndexOfByPredicate([&Received](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Received; });
    if (!TestTrue(TEXT("The copy is in the bag"), Member.Items.IsValidIndex(Sale.ItemIndex))) return false;
    Sale.Asset = Member.Items[Sale.ItemIndex].Asset;
    Sale.ItemInstanceId = Received;
    Sale.ExpectedEquipmentRevision = Member.Equipment.Revision;
    Sale.ExpectedShopRevision = Run->FindPersonalState(Seller)->ShopRevision;
    Sale.EncounterId = Run->FindPersonalState(Seller)->OpenEncounterId;
    if (!TestTrue(TEXT("The copy sells"), Run->SellItem(Fixture.Account(2), Sale, Fixture.Error))) AddError(Fixture.Error.ToString());
    TestTrue(TEXT("The sale is on the owner's claim"), Run->FindPersonalState(Seller)->Reward.Claims[0].bItemSold);

    if (!TestTrue(TEXT("The Host departs for the PvP"), Run->LeaveRunEncounter() && Run->GetPhase() == ERunPhase::Map)) AddError(Run->GetSaveError().ToString());
    TestTrue(TEXT("Departure closes every building"), Run->FindPersonalState(Seller)->OpenEncounterId.IsNone());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopTownTieTest, "ProjectA.Run.Coop.QuestTieAndTimeUp", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopTownTieTest::RunTest(const FString& Parameters)
{
    TArray<FRunAccountId> Voters;
    FRunQuestVoteState Tie;
    const FGameplayTag Skip = RunPveDifficulty::GetSkippedTag();
    FCoopTownFixture Fixture(2);
    URunStateSubsystem* Run = Fixture.StartTown();
    if (!TestNotNull(TEXT("Two participants start a town Run"), Run)) return false;
    const FGameplayTag Easy = FCoopTownFixture::Difficulty(Run, 0);
    for (int32 Index = 0; Index < 2; ++Index)
    {
        Voters.Add(Fixture.Account(Index));
        FRunQuestVote& Vote = Tie.Votes.AddDefaulted_GetRef();
        Vote.AccountId = Fixture.Account(Index);
        Vote.Choice = Index == 0 ? Easy : Skip;
    }
    TSet<FGameplayTag> Results;
    for (int32 Seed = 0; Seed < 64; ++Seed)
    {
        FRunQuestVoteState State = Tie;
        FRandomStream Random(Seed);
        RunPersonalRules::Decide(State, Voters, Random);
        Results.Add(State.Decision);
    }
    TestTrue(TEXT("A tie is drawn only among the leading choices"), Results.Num() == 2 && Results.Contains(Easy) && Results.Contains(Skip));

    // The only missing vote belongs to the participant who left, so resuming decides the quest.
    // 투표하지 않은 사람만 빠졌으므로 재개하면 퀘스트가 확정됩니다.
    TestTrue(TEXT("The Host votes to skip"), Run->VoteQuest(Fixture.Account(0), Skip, Fixture.Error));
    const FRunAuthorityStamp Stamp = Run->GetManagedStamp();
    Run->CloseManagedRun();
    URunStateSubsystem* Resumed = Fixture.NewSession(0);
    if (!TestTrue(TEXT("The Host resumes alone"), Resumed && Resumed->ResumeManagedRun(Stamp, {Fixture.Account(0)}, Fixture.Error) && Resumed->ConfirmManagedResumeStarted(Fixture.Error))) return false;
    TestTrue(TEXT("The remaining vote skips the quest"), Resumed->ApplyQuestDecision() && Resumed->GetPhase() == ERunPhase::Map && Resumed->GetCompletedNodes().Num() == 1);

    FCoopTownFixture Late(2);
    URunStateSubsystem* Idle = Late.StartTown();
    if (!TestNotNull(TEXT("Another town Run starts"), Idle)) return false;
    TestTrue(TEXT("One participant is shopping"), Idle->EnterTownBuilding(Late.Account(1), Late.Character(1), FCoopTownFixture::FindShop(Idle), Late.Error));
    TestTrue(TEXT("The end of the stay takes everyone to the PvP"), Idle->AdvanceTownStay(100000.f) && Idle->EndTownStay() && Idle->GetPhase() == ERunPhase::Map && Idle->GetCompletedNodes().Num() == 1);
    TestTrue(TEXT("The shop closed behind them"), Idle->FindPersonalState(Late.Character(1))->OpenEncounterId.IsNone());

    FCoopTownFixture Partial(3);
    URunStateSubsystem* Closing = Partial.StartTown();
    if (!TestNotNull(TEXT("A third town Run starts"), Closing)) return false;
    TestTrue(TEXT("One of three votes"), Closing->VoteQuest(Partial.Account(2), Easy, Partial.Error));
    TestTrue(TEXT("The deadline decides on the votes received"), Closing->AdvanceTownStay(100000.f) && Closing->EndTownStay() && Closing->GetPhase() == ERunPhase::Map && Closing->GetQuestVote().Decision == Easy && Closing->GetCompletedNodes().IsEmpty());
    TestTrue(TEXT("The decided quest can start and is not skipped by a repeated deadline"), Closing->EndTownStay() && Closing->GetCompletedNodes().IsEmpty() && Closing->CanStartNode(Closing->GetNodes()[0].NodeId));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopTownAiTest, "ProjectA.Run.Coop.AiErrands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopTownAiTest::RunTest(const FString& Parameters)
{
    FCoopTownFixture Fixture(2);
    URunStateSubsystem* Run = Fixture.StartTown();
    if (!TestNotNull(TEXT("Two participants start a town Run"), Run)) return false;
    const FGameplayTag Easy = FCoopTownFixture::Difficulty(Run, 0);
    const FGuid A = Fixture.Character(0);
    const FGuid B = Fixture.Character(1);
    TestTrue(TEXT("Both vote for the quest"), Run->VoteQuest(Fixture.Account(0), Easy, Fixture.Error) && Run->VoteQuest(Fixture.Account(1), Easy, Fixture.Error));
    const FRunAuthorityStamp Stamp = Run->GetManagedStamp();
    Run->CloseManagedRun();
    URunStateSubsystem* Resumed = Fixture.NewSession(0);
    if (!TestTrue(TEXT("The Host resumes alone"), Resumed && Resumed->ResumeManagedRun(Stamp, {Fixture.Account(0)}, Fixture.Error) && Resumed->ConfirmManagedResumeStarted(Fixture.Error))) return false;
    const FRunPartyMember HumanBefore = Resumed->GetPartyMembers()[0];
    const FRunPartyMember AiBefore = Resumed->GetPartyMembers()[1];
    TestTrue(TEXT("Becoming an AI alone does nothing"), Resumed->FindPersonalState(B)->Stocks.IsEmpty());
    TArray<FRunCompanionReport> Reports;
    Resumed->OnCompanionsActed.AddLambda([&Reports](const TArray<FRunCompanionReport>& New) { Reports = New; });
    if (!TestTrue(TEXT("The party departs"), Resumed->ApplyQuestDecision() && Resumed->GetPhase() == ERunPhase::Map)) AddError(Resumed->GetSaveError().ToString());
    const FRunPartyMember& Human = Resumed->GetPartyMembers()[0];
    const FRunPartyMember& Ai = Resumed->GetPartyMembers()[1];
    TestTrue(TEXT("The human is untouched"), Human.Gold == HumanBefore.Gold && Human.Items.Num() == HumanBefore.Items.Num() && Resumed->FindPersonalState(A)->Stocks.IsEmpty());
    TestTrue(TEXT("The AI buys with the balance it kept"), Ai.Gold <= AiBefore.Gold && !Resumed->FindPersonalState(B)->Stocks.IsEmpty());
    TestTrue(TEXT("The owner's effects stay as they were"), Ai.TownGrowth.Effects == AiBefore.TownGrowth.Effects);
    TestTrue(TEXT("Only the AI reports"), !Reports.ContainsByPredicate([&A](const FRunCompanionReport& Report) { return Report.CharacterId == A; }));
    TestTrue(TEXT("The shared town keeps no stock"), Resumed->GetEncounterProgress().TownStocks.IsEmpty() && Resumed->GetItemShopState().Revision == 0);

    const FName Node = Resumed->GetNodes()[0].NodeId;
    if (!TestTrue(TEXT("The quest is won"), Resumed->BeginEncounter(Node, Easy) && Resumed->MarkCombatStarted() && Resumed->CompleteEncounter(ECombatResult::Victory) && Resumed->SelectGoldReward(Fixture.Account(0), A, Node, 0, Fixture.Error))) return false;
    const int32 Purse = Resumed->GetPartyMembers()[1].Gold;
    const int32 Bag = Resumed->GetPartyMembers()[1].Items.Num();
    TestTrue(TEXT("The AI needs no confirmation"), Resumed->ContinueRun() && Resumed->GetPhase() == ERunPhase::EncounterChoice);
    TestTrue(TEXT("The AI is paid once on the return"), Resumed->GetPartyMembers()[1].Gold > Purse && Resumed->GetPartyMembers()[1].Items.Num() > Bag && !Resumed->ContinueRun());

    // Leaving on the result screen neither loses an unclaimed offer nor pays a claimed one twice.
    // 결과 화면에서 떠나도 받지 않은 보상은 잃지 않고 이미 받은 보상은 다시 받지 않습니다.
    for (const bool bClaimed : {false, true})
    {
        FCoopTownFixture Left(2);
        URunStateSubsystem* Won = Left.StartTown();
        if (!TestNotNull(TEXT("Another town Run starts"), Won)) return false;
        const FName Quest = Won->GetNodes()[0].NodeId;
        const FGuid Leaver = Left.Character(1);
        TestTrue(TEXT("Both vote again"), Won->VoteQuest(Left.Account(0), Easy, Left.Error) && Won->VoteQuest(Left.Account(1), Easy, Left.Error) && Won->ApplyQuestDecision());
        if (!TestTrue(TEXT("The quest is won together"), Won->BeginEncounter(Quest, Easy) && Won->MarkCombatStarted() && Won->CompleteEncounter(ECombatResult::Victory) && Won->SelectGoldReward(Left.Account(0), Left.Character(0), Quest, 0, Left.Error))) return false;
        if (bClaimed) TestTrue(TEXT("The leaver claims first"), Won->SelectGoldReward(Left.Account(1), Leaver, Quest, 0, Left.Error));
        const FRunGoldRewardState Offer = Won->FindPersonalState(Leaver)->Reward;
        const FRunPartyMember Before = Won->GetPartyMembers()[1];
        const FRunAuthorityStamp ResultStamp = Won->GetManagedStamp();
        Won->CloseManagedRun();
        URunStateSubsystem* Alone = Left.NewSession(0);
        if (!TestTrue(TEXT("The Host resumes the result alone"), Alone && Alone->ResumeManagedRun(ResultStamp, {Left.Account(0)}, Left.Error) && Alone->ConfirmManagedResumeStarted(Left.Error)))
        {
            AddError(Left.Error.ToString());
            return false;
        }
        if (!TestTrue(TEXT("The party returns"), Alone->ContinueRun())) AddError(Alone->GetSaveError().ToString());
        const FRunPartyMember& After = Alone->GetPartyMembers()[1];
        TestEqual(TEXT("Only an unclaimed offer adds items"), After.Items.Num(), Before.Items.Num() + (bClaimed ? 0 : Offer.ItemChoices.Num()));
        TestTrue(TEXT("Only an unclaimed offer adds gold"), bClaimed ? After.Gold == Before.Gold : After.Gold > Before.Gold);
        if (!bClaimed) TestTrue(TEXT("The offer drawn earlier is granted"), After.Items.Last().ItemInstanceId == Offer.ItemChoices.Last().ItemInstanceId && Alone->FindPersonalState(Leaver)->Reward.Claims.Num() == Offer.ItemChoices.Num());
    }
    return true;
}

#endif
