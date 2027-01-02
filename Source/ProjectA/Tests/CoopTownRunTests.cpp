#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/Authority/LocalRunAuthorityRecord.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunWeaponOrders.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Tests/RunRewardTestHelpers.h"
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

        TArray<uint8> FileBytes() const
        {
            TArray<uint8> Bytes;
            UGameplayStatics::LoadDataFromSlot(Bytes, FLocalRunAuthorityStore(Namespace).GetSlotName(Identity.RunId), 0);
            return Bytes;
        }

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopShopGiftTest, "ProjectA.Run.Coop.PurchaseAndGive", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopShopGiftTest::RunTest(const FString& Parameters)
{
    FCoopTownFixture Fixture(2);
    URunStateSubsystem* Run = Fixture.StartTown();
    if (!TestNotNull(TEXT("두 참가자가 협동 마을을 시작한다"), Run)) return false;
    const FGuid Host = Fixture.Character(0);
    const FGuid Guest = Fixture.Character(1);
    const FName Shop = FCoopTownFixture::FindShop(Run);
    const bool bOpened = Run->EnterTownBuilding(Fixture.Account(0), Host, Shop, Fixture.Error) && Run->EnterTownBuilding(Fixture.Account(1), Guest, Shop, Fixture.Error);
    if (!TestTrue(TEXT("두 참가자가 같은 장비 상점을 연다"), bOpened)) return false;
    const FGameplayPersonalView HostView = FGameplayPersonalView::FromRun(Run, Host);
    const FGameplayPersonalView GuestView = FGameplayPersonalView::FromRun(Run, Guest);
    if (!TestFalse(TEXT("손님 진열에 상품이 있다"), GuestView.ItemShopState.Offers.IsEmpty())) return false;
    const FRunItemShopOffer& Offer = GuestView.ItemShopState.Offers[0];
    const TArray<FRunPartyMember> Before = Run->GetPartyMembers();
    const TArray<uint8> Bytes = Fixture.FileBytes();
    FRunShopPurchaseCommand Command{Guest, Offer.OfferId, GuestView.ItemShopState.Revision, Host};
    TArray<FRunBagItemNotice> Notices;
    const auto Submit = [&]() { return Run->PurchaseShopOffer(Fixture.Account(1), Command, Notices, Fixture.Error); };
    TestFalse(TEXT("호스트도 다른 참가자의 돈으로 자신에게 전달할 수 없다"), Run->PurchaseShopOffer(Fixture.Account(0), Command, Notices, Fixture.Error));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("협동 저장 실패 시 구매와 전달을 모두 거절한다"), Submit());
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("실패하면 개인 진열·가방·잔액·알림과 저장 파일을 유지한다"), Notices.IsEmpty()
        && Run->FindPersonalState(Guest)->ShopRevision == Command.ExpectedShopRevision
        && Run->GetPartyMembers()[0].Items.Num() == Before[0].Items.Num()
        && Run->GetPartyMembers()[1].Gold == Before[1].Gold
        && Fixture.FileBytes() == Bytes);
    if (!TestTrue(TEXT("손님이 자기 진열에서 사서 호스트에게 전달한다"), Submit())) return false;
    TestTrue(TEXT("실제 수신자에게만 전달 알림을 만든다"), Notices.Num() == 1
        && Notices[0].RecipientId == Host
        && Notices[0].SenderId == Guest
        && !Notices[0].bReturned);
    TestFalse(TEXT("이전 진열 버전으로 중복 구매할 수 없다"), Submit());
    Command.ExpectedShopRevision = Run->FindPersonalState(Guest)->ShopRevision;
    TestFalse(TEXT("현재 버전으로도 동일한 사본을 다시 전달할 수 없다"), Submit());
    TestTrue(TEXT("중복 요청에는 알림이 없다"), Notices.IsEmpty());
    const FRunAuthorityStamp Stamp = Run->GetManagedStamp();
    Run->CloseManagedRun();
    Run = Fixture.NewSession(0);
    if (!TestTrue(TEXT("두 사람이 같은 Run을 재개한다"), Run
        && Run->ResumeManagedRun(Stamp, {Fixture.Account(0), Fixture.Account(1)}, Fixture.Error)
        && Run->ConfirmManagedResumeStarted(Fixture.Error))) return false;
    const FGameplayPersonalView HostAfter = FGameplayPersonalView::FromRun(Run, Host);
    const FGameplayPersonalView GuestAfter = FGameplayPersonalView::FromRun(Run, Guest);
    const TArray<FRunPartyMember>& After = Run->GetPartyMembers();
    TestTrue(TEXT("구매자가 한 번만 지불하고 자기 진열만 품절된다"), GuestAfter.ItemShopState.Offers.IsValidIndex(0)
        && GuestAfter.ItemShopState.Offers[0].bSold
        && After[1].Gold == Before[1].Gold - Offer.Item.Price
        && After[1].Items.Num() == Before[1].Items.Num());
    TestTrue(TEXT("수신자의 진열과 골드는 유지하고 구매한 사본 하나만 가방에 넣는다"), HostAfter.ItemShopState.Revision == HostView.ItemShopState.Revision
        && HostAfter.ItemShopState.Offers.IsValidIndex(0)
        && !HostAfter.ItemShopState.Offers[0].bSold
        && After[0].Gold == Before[0].Gold
        && After[0].Items.Num() == Before[0].Items.Num() + 1
        && After[0].Items.Last().ItemInstanceId == Offer.Item.ItemInstanceId);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopWeaponOrderTest, "ProjectA.Run.Coop.WeaponOrder", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopWeaponOrderTest::RunTest(const FString& Parameters)
{
    FCoopTownFixture Fixture(2);
    URunStateSubsystem* Run = Fixture.StartTown();
    if (!TestNotNull(TEXT("두 명이 함께 출발한다"), Run)) return false;
    const FGuid Host = Fixture.Character(0);
    const FGuid Guest = Fixture.Character(1);
    const FGameplayTag Skip = RunPveDifficulty::GetSkippedTag();
    for (int32 Visit = 1; Visit < 9; ++Visit)
    {
        const bool bDepart = Run->VoteQuest(Fixture.Account(0), Skip, Fixture.Error)
            && Run->VoteQuest(Fixture.Account(1), Skip, Fixture.Error)
            && Run->ApplyQuestDecision();
        if (!TestTrue(TEXT("두 참가자가 함께 퀘스트를 건너뛴다"), bDepart)) return false;
        const FName Node = Run->GetNodes()[Visit * 2 - 1].NodeId;
        const bool bWon = Run->BeginEncounter(Node)
            && Run->MarkCombatStarted()
            && Run->CompleteEncounter(ECombatResult::Victory);
        if (!TestTrue(TEXT("다음 구간으로 가는 전투에 승리한다"), bWon)) return false;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            const FGuid Id = Fixture.Character(Index);
            if (Run->FindPersonalState(Id)->Reward.SchemaVersion == 0) continue;
            if (!TestTrue(TEXT("개인 보상을 정산한다"), Run->SelectGoldReward(Fixture.Account(Index), Id, Node, 0, Fixture.Error))) return false;
        }
        if (!TestTrue(TEXT("함께 다음 마을을 정한다"), RunRewardTests::ContinueWithFirstTown(*Run))) return false;
    }
    const FRunEncounterOffer* WeaponShop = Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer)
    {
        return Offer.GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag();
    });
    if (!TestNotNull(TEXT("9구간 무기 상점"), WeaponShop)) return false;
    const FName ShopId = WeaponShop->EncounterId;
    if (!TestTrue(TEXT("방장이 먼저 상점을 연다"), Run->EnterTownBuilding(Fixture.Account(0), Host, ShopId, Fixture.Error))) return false;
    const FGameplayViewState Shared = FGameplayViewState::FromRun(Run, FText::GetEmpty());
    TestTrue(TEXT("공개 화면은 진열과 주문을 포함하지 않는다"), Shared.ItemShopState.Offers.IsEmpty() && Shared.ItemShopState.PartyOrders.IsEmpty());
    TestTrue(TEXT("밖에 있는 손님에게도 주문을 보내지 않는다"), FGameplayPersonalView::FromRun(Run, Guest).ItemShopState.Offers.IsEmpty());
    if (!TestTrue(TEXT("손님도 같은 무기 상점을 연다"), Run->EnterTownBuilding(Fixture.Account(1), Guest, ShopId, Fixture.Error))) return false;
    const FGameplayPersonalView HostView = FGameplayPersonalView::FromRun(Run, Host);
    FGameplayViewState GuestView = FGameplayViewState::FromRun(Run, FText::GetEmpty());
    FGameplayPersonalView::FromRun(Run, Guest).ApplyTo(GuestView);
    const auto& HostCards = HostView.ItemShopState.Offers;
    const auto& GuestCards = GuestView.ItemShopState.Offers;
    if (!TestTrue(TEXT("각 개인 화면에 일반 5종과 주문 3종을 표시한다"), HostCards.Num() == 8 && GuestCards.Num() == 8)) return false;
    TestTrue(TEXT("일반 진열은 개인별로 다르다"), HostCards[0].OfferId != GuestCards[0].OfferId);
    for (int32 Index = 5; Index < 8; ++Index)
    {
        TestTrue(TEXT("주문 번호와 실제 사본은 두 화면에서 일치한다"), HostCards[Index].bPartyOrder && GuestCards[Index].bPartyOrder
            && HostCards[Index].OfferId == GuestCards[Index].OfferId
            && HostCards[Index].Item.ItemInstanceId == GuestCards[Index].Item.ItemInstanceId);
    }
    const FRunShopPurchaseCommand Order{Guest, GuestCards[5].OfferId, GuestView.ItemShopState.Revision, Host};
    TArray<FRunBagItemNotice> Notices;
    const auto Submit = [&]() { return Run->PurchaseShopOffer(Fixture.Account(1), Order, Notices, Fixture.Error); };
    const int32 Gold = Run->GetPartyMembers()[1].Gold;
    const TArray<uint8> Before = Fixture.FileBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("주문과 전달 저장 실패"), Submit());
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("파티 주문권과 지갑을 복원하고 전달 알림을 보류한다"), !RunWeaponOrders::IsComplete(Run->GetItemShopState())
        && Run->GetPartyMembers()[1].Gold == Gold
        && Notices.IsEmpty() && Fixture.FileBytes() == Before);
    if (!TestTrue(TEXT("손님이 자기 돈으로 주문해 방장에게 준다"), Submit())) return false;
    TestTrue(TEXT("손님은 23G를 내고 방장은 주문 사본을 받는다"), Run->GetPartyMembers()[1].Gold == Gold - 23
        && Run->GetPartyMembers()[0].Items.Last().ItemInstanceId == GuestCards[5].Item.ItemInstanceId
        && Notices.Num() == 1 && Notices[0].RecipientId == Host);
    const auto Buy = [&](int32 Index) { return Run->PurchaseShopOffer(Fixture.Account(0), Host, HostCards[Index].OfferId, Fixture.Error, HostView.ItemShopState.Revision); };
    TestFalse(TEXT("동시에 다른 주문을 보낸 방장도 중복 구매할 수 없다"), Buy(6));
    const FGameplayPersonalView Updated = FGameplayPersonalView::FromRun(Run, Host);
    TestTrue(TEXT("방장에게도 주문 3종이 모두 마감된다"), Updated.ItemShopState.Offers.Num() == 8
        && Updated.ItemShopState.Offers[5].bSold && Updated.ItemShopState.Offers[6].bSold && Updated.ItemShopState.Offers[7].bSold);
    TestTrue(TEXT("방장의 개인 상품은 기존 번호로 구매 가능하다"), Buy(0));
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
    TestFalse(TEXT("결과 화면은 마을 체류 단계가 아니다"), Run->IsTownStayOpen());
    TestFalse(TEXT("보상 대기 중에 출발 준비를 미리 기록할 수 없다"), Run->ReadyForTownPvp(Fixture.Account(0), Run->GetNodes()[1].NodeId, Fixture.Error));
    TestFalse(TEXT("결과를 정산할 때 체류 시계는 흐르지 않는다"), Run->AdvanceTownStay(100000.f));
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

    const FName Pvp = Run->GetNodes()[1].NodeId;
    TestFalse(TEXT("방장이 혼자 출발할 수 없다"), Run->LeaveRunEncounter());
    TestFalse(TEXT("다른 구간의 준비 요청을 거절한다"), Run->ReadyForTownPvp(Fixture.Account(0), Node, Fixture.Error));
    TestFalse(TEXT("관전자의 준비 요청을 거절한다"), Run->ReadyForTownPvp(FRunAccountId(), Pvp, Fixture.Error));
    TestTrue(TEXT("방장도 본인만 준비한다"), Run->ReadyForTownPvp(Fixture.Account(0), Pvp, Fixture.Error));
    TestFalse(TEXT("준비를 중복 집계하지 않는다"), Run->ReadyForTownPvp(Fixture.Account(0), Pvp, Fixture.Error));
    TestTrue(TEXT("두 번째 참가자가 준비한다"), Run->ReadyForTownPvp(Fixture.Account(1), Pvp, Fixture.Error));
    TestFalse(TEXT("전원이 준비하기 전에는 출발할 수 없다"), Run->LeaveRunEncounter());
    TestTrue(TEXT("세 번째 참가자가 연결을 잃는다"), Run->SuspendTownFor(Fixture.Account(2)));
    TestFalse(TEXT("대기 중에는 준비 요청을 처리하지 않는다"), Run->ReadyForTownPvp(Fixture.Account(2), Pvp, Fixture.Error));
    TestTrue(TEXT("연결이 복구된다"), Run->ConfirmTownReturn(Fixture.Account(2)));
    TestTrue(TEXT("마지막 참가자도 준비한다"), Run->ReadyForTownPvp(Fixture.Account(2), Pvp, Fixture.Error));
    TestTrue(TEXT("전원이 준비하면 출발할 수 있다"), Run->IsTownPartyReady());
    if (!TestTrue(TEXT("파티 전체가 PvP로 출발한다"), Run->LeaveRunEncounter() && Run->GetPhase() == ERunPhase::Map)) AddError(Run->GetSaveError().ToString());
    TestFalse(TEXT("출발하면 준비 상태가 초기화된다"), Run->FindPersonalState(Seller)->bPvpReady);
    TestTrue(TEXT("Departure closes every building"), Run->FindPersonalState(Seller)->OpenEncounterId.IsNone());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopDestinationVoteTest, "ProjectA.Run.Coop.DestinationVoteAndRetry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopDestinationVoteTest::RunTest(const FString& Parameters)
{
    ON_SCOPE_EXIT
    {
        FRunCheckpointStorage::ClearFailuresForTesting();
    };
    enum class EBallotCase : uint8
    {
        Unanimous,
        Tie,
        GuestResumesAlone
    };
    for (const EBallotCase BallotCase : {EBallotCase::Unanimous, EBallotCase::Tie, EBallotCase::GuestResumesAlone})
    {
        FCoopTownFixture Fixture(2);
        URunStateSubsystem* Run = Fixture.StartTown();
        if (!TestNotNull(TEXT("두 명이 첫 마을에 도착한다"), Run)) return false;
        const FRunAccountId& Host = Fixture.Account(0);
        const FRunAccountId& Guest = Fixture.Account(1);
        const FGameplayTag Skip = RunPveDifficulty::GetSkippedTag();
        const bool bDepart = Run->VoteQuest(Host, Skip, Fixture.Error)
            && Run->VoteQuest(Guest, Skip, Fixture.Error)
            && Run->ApplyQuestDecision();
        if (!TestTrue(TEXT("두 사람이 퀘스트를 건너뛴다"), bDepart)) return false;
        const FName Node = Run->GetNodes()[1].NodeId;
        const bool bWon = Run->BeginEncounter(Node)
            && Run->MarkCombatStarted()
            && Run->CompleteEncounter(ECombatResult::Victory);
        if (!TestTrue(TEXT("첫 PvP에 승리한다"), bWon)) return false;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            const FGuid Id = Fixture.Character(Index);
            if (Run->FindPersonalState(Id)->Reward.SchemaVersion == 0) continue;
            if (!TestTrue(TEXT("각자 약탈 보상을 정산한다"), Run->SelectGoldReward(Fixture.Account(Index), Id, Node, 0, Fixture.Error))) return false;
        }
        if (!TestTrue(TEXT("계속하기로 두 명에게 다음 마을 후보를 제시한다"), Run->ContinueRun() && Run->GetTargetRunState().IsChoosingTown())) return false;
        const TArray<FGameplayTag> Candidates = Run->GetTargetRunState().Destinations.Last().Candidates;
        if (!TestTrue(TEXT("동점과 미득표 후보를 구분할 수 있다"), Candidates.Num() >= 3)) return false;
        const FGameplayTag GuestChoice = Candidates[1];
        const FGameplayTag HostChoice = BallotCase == EBallotCase::Tie ? Candidates[0] : GuestChoice;
        TestFalse(TEXT("관전자 투표 거절"), Run->VoteTown(FRunAccountId(), Node, GuestChoice));
        TestFalse(TEXT("이전 전투에 대한 투표 거절"), Run->VoteTown(Guest, Run->GetNodes()[0].NodeId, GuestChoice));
        TestFalse(TEXT("마을 후보 밖의 태그 거절"), Run->VoteTown(Guest, Node, Skip));
        if (!TestTrue(TEXT("참가자의 첫 투표만 저장한다"), Run->VoteTown(Guest, Node, GuestChoice))) return false;
        const FRunAuthorityStamp FirstVote = Run->GetManagedStamp();
        TestFalse(TEXT("같은 마을 중복 투표 거절"), Run->VoteTown(Guest, Node, GuestChoice));
        TestFalse(TEXT("다른 마을로 중복 투표 거절"), Run->VoteTown(Guest, Node, Candidates[2]));
        TestFalse(TEXT("방장이 계속하기로 투표를 우회할 수 없다"), Run->ContinueRun());
        TestTrue(TEXT("거절한 요청은 저장 버전을 바꾸지 않는다"), Run->GetManagedStamp() == FirstVote);
        if (!TestTrue(TEXT("결과 대기 중 연결이 끊긴다"), Run->SuspendTownFor(Guest) && Run->IsTownPaused())) return false;
        const FGameplayViewState Paused = FGameplayViewState::FromRun(Run, FText::GetEmpty());
        TestTrue(TEXT("결과 화면과 재접속 대기를 함께 표시한다"), Paused.Phase == ERunPhase::Result && Paused.bTownPaused);
        TestFalse(TEXT("결과 대기는 마을 체류가 아니다"), Run->IsTownStayOpen());
        TestFalse(TEXT("마을 재개로 결과 대기를 건너뛰지 못한다"), Run->ResumeTown(Host));
        TestFalse(TEXT("재접속 대기 중 마지막 표를 거절한다"), Run->VoteTown(Host, Node, HostChoice));
        TestTrue(TEXT("본인이 복귀하면 결과 화면으로 돌아온다"), Run->ConfirmTownReturn(Guest) && !Run->IsTownPaused());

        const FRunAuthorityStamp BeforeReload = Run->GetManagedStamp();
        Run->CloseManagedRun();
        if (BallotCase == EBallotCase::GuestResumesAlone)
        {
            Run = Fixture.NewSession(1);
            const bool bSucceeded = Run
                && Run->ResumeManagedRun(BeforeReload, {Guest}, Fixture.Error)
                && Run->ConfirmManagedResumeStarted(Fixture.Error);
            if (!TestTrue(TEXT("투표한 인간 한 명만 방장을 승계해 재개한다"), bSucceeded))
            {
                AddError(Fixture.Error.ToString());
                return false;
            }
            const bool bArrived = Run->GetPhase() == ERunPhase::EncounterChoice
                && Run->GetEncounterProgress().TownTag == GuestChoice
                && Run->GetTargetRunState().DestinationVote.Votes.IsEmpty()
                && !Run->GetTargetRunState().IsChoosingTown();
            TestTrue(TEXT("남은 투표가 전부이면 AI의 표를 기다리지 않고 도착한다"), bArrived);
            TestFalse(TEXT("AI로 전환된 방장의 지연 투표를 거절한다"), Run->VoteTown(Host, Node, Candidates[0]));
            continue;
        }
        Run = Fixture.NewSession(0);
        const bool bResumed = Run
            && Run->ResumeManagedRun(BeforeReload, {Host, Guest}, Fixture.Error)
            && Run->ConfirmManagedResumeStarted(Fixture.Error);
        if (!TestTrue(TEXT("두 명이 마지막 투표 전 저장에서 재개한다"), bResumed))
        {
            AddError(Fixture.Error.ToString());
            return false;
        }
        const FRunTargetState& Pending = Run->GetTargetRunState();
        if (!TestTrue(TEXT("동일한 후보와 순서로 재개한다"), Pending.IsChoosingTown() && Pending.Destinations.Last().Candidates == Candidates)) return false;
        const FGameplayViewState View = FGameplayViewState::FromRun(Run, FText::GetEmpty());
        const FRunTownChoiceView* Card = View.TownChoices.FindByPredicate([GuestChoice](const FRunTownChoiceView& Entry) { return Entry.TownTag == GuestChoice; });
        const bool bSameBallot = Card
            && Card->Votes == 1
            && Card->Voters == TArray<FGuid>{Fixture.Character(1)};
        TestTrue(TEXT("복원한 표를 원래 투표자의 캐릭터로 표시한다"), bSameBallot);
        TestFalse(TEXT("재로드 후에도 투표자를 다시 세지 않는다"), Run->VoteTown(Guest, Node, Candidates[2]));

        const FRunAuthorityStamp BeforeFinal = Run->GetManagedStamp();
        const TArray<uint8> Bytes = Fixture.FileBytes();
        if (!TestFalse(TEXT("투표 중인 저장이 존재한다"), Bytes.IsEmpty())) return false;
        const FRunPartyMember Before = Run->GetPartyMembers()[0];
        FRunCheckpointStorage::FailNextWriteForTesting();
        TestFalse(TEXT("마지막 표 저장 실패 시 도착을 보류한다"), Run->VoteTown(Host, Node, HostChoice));
        FRunCheckpointStorage::ClearFailuresForTesting();
        const bool bUnchanged = Run->GetPhase() == ERunPhase::Result
            && Run->GetManagedStamp() == BeforeFinal
            && Fixture.FileBytes() == Bytes
            && Pending.IsChoosingTown()
            && Pending.Destinations.Last().Candidates == Candidates
            && Pending.DestinationVote.Votes.Num() == 1
            && Pending.DestinationVote.Votes[0].AccountId == Guest
            && Pending.DestinationVote.Votes[0].Choice == GuestChoice;
        TestTrue(TEXT("실패하면 저장과 메모리에 원래 후보와 첫 표만 남는다"), bUnchanged);
        TestEqual(TEXT("저장 실패 시 도착 이자를 미리 지급하지 않는다"), Run->GetPartyMembers()[0].Gold, Before.Gold);
        if (!TestTrue(TEXT("마지막 표를 재시도하여 이동한다"), Run->VoteTown(Host, Node, HostChoice)))
        {
            AddError(Run->GetSaveError().ToString());
            return false;
        }
        const FGameplayTag Arrived = Run->GetEncounterProgress().TownTag;
        if (BallotCase == EBallotCase::Tie) TestTrue(TEXT("서버는 동점인 두 마을 중 하나를 고른다"), Arrived == HostChoice || Arrived == GuestChoice);
        else TestTrue(TEXT("두 표가 일치한 마을로 이동한다"), Arrived == GuestChoice);
        const FRunTargetState& ArrivedState = Run->GetTargetRunState();
        const bool bSettled = Run->GetPhase() == ERunPhase::EncounterChoice
            && !ArrivedState.IsChoosingTown()
            && ArrivedState.DestinationVote.Votes.IsEmpty()
            && ArrivedState.Destinations.Num() == 1
            && ArrivedState.Destinations.Last().Selected == Arrived;
        TestTrue(TEXT("한 번만 도착하고 미확정 표를 비운다"), bSettled);
        TestFalse(TEXT("도착 뒤 마지막 투표의 재전송을 거절한다"), Run->VoteTown(Host, Node, HostChoice));
        TestEqual(TEXT("재시도 후에도 도착 이자를 한 번만 지급한다"), Run->GetPartyMembers()[0].Gold, Before.Gold + RunTownEffects::GoldInterest(Before));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopTownPauseTest, "ProjectA.Run.Coop.TownPauseAndResume",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopTownPauseTest::RunTest(const FString& Parameters)
{
    FCoopTownFixture Fixture(3);
    URunStateSubsystem* Run = Fixture.StartTown();
    if (!TestNotNull(TEXT("세 명이 협동 마을에 도착한다"), Run)) return false;
    const FGameplayTag Easy = FCoopTownFixture::Difficulty(Run, 0);
    const FRunAccountId& Host = Fixture.Account(0);
    const FRunAccountId& B = Fixture.Account(1);
    const FRunAccountId& C = Fixture.Account(2);
    const FGuid Owner = Fixture.Character(0);
    const FName Shop = FCoopTownFixture::FindShop(Run);
    TestTrue(TEXT("방장이 상점에 들어간다"), Run->EnterTownBuilding(Host, Owner, Shop, Fixture.Error));
    const FGameplayPersonalView ShopView = FGameplayPersonalView::FromRun(Run, Owner);
    if (!TestTrue(TEXT("진열된 장비가 있다"), !ShopView.ItemShopState.Offers.IsEmpty())) return false;
    const int32 Gold = Run->GetPartyMembers()[0].Gold;
    Run->AdvanceTownStay(7.f);
    const float Seconds = Run->GetTownSecondsLeft();
    TestFalse(TEXT("관전자 이탈은 무시한다"), Run->SuspendTownFor(FRunAccountId()));
    TestTrue(TEXT("한 사람만 끊겨도 대기한다"), Run->SuspendTownFor(B) && Run->IsTownPaused());
    const FGameplayViewState Paused = FGameplayViewState::FromRun(Run, FText::GetEmpty());
    TestTrue(TEXT("전원에게 중단과 원래 참가 번호가 보인다"), Paused.bTownPaused && Paused.MissingTownOrdinals == TArray<int32>{2});
    TestTrue(TEXT("대기 중 사용자에게 거래와 장비 변경 권한이 없다"), Paused.ShopBuyerCharacterIds.IsEmpty() && Paused.EquipmentEditableCharacterIds.IsEmpty());
    const FRunAuthorityStamp Stamp = Run->GetManagedStamp();
    TestFalse(TEXT("시간이 지나도 자동 출발하지 않는다"), Run->AdvanceTownStay(100000.f));
    TestFalse(TEXT("직접 만료 처리를 요청해도 거절한다"), Run->EndTownStay());
    TestFalse(TEXT("방장도 건물을 나갈 수 없다"), Run->ExitTownBuilding(Host, Owner, Fixture.Error));
    const FName Offer = ShopView.ItemShopState.Offers[0].OfferId;
    TestFalse(TEXT("대기 중 구매를 거절한다"), Run->PurchaseShopOffer(Host, Owner, Offer, Fixture.Error, ShopView.ItemShopState.Revision));
    TestFalse(TEXT("대기 중 장비 변경을 막는다"), Run->CanChangeEquipment(C, Fixture.Character(2), Fixture.Error));
    TestFalse(TEXT("대기 중 투표를 막는다"), Run->VoteQuest(C, Easy, Fixture.Error));
    TestFalse(TEXT("대기 중에는 계속하기로 진행하지 못한다"), Run->ContinueRun());
    TestFalse(TEXT("대기 중에는 이미 받은 표를 적용하지 않는다"), Run->ApplyQuestDecision(true));
    TestFalse(TEXT("방장이 아닌 참가자의 진행 재개를 거절한다"), Run->ResumeTown(C));
    TestFalse(TEXT("방장이 아닌 참가자의 AI 전환을 거절한다"), Run->ConvertMissingToAI(C, B, Fixture.Error));
    TestFalse(TEXT("접속 중인 사람을 AI로 바꿀 수 없다"), Run->ConvertMissingToAI(Host, C, Fixture.Error));
    TestEqual(TEXT("거절된 요청은 재화를 바꾸지 않는다"), Run->GetPartyMembers()[0].Gold, Gold);
    TestTrue(TEXT("거절된 요청은 저장 기록을 바꾸지 않는다"), Run->GetManagedStamp() == Stamp);
    TestTrue(TEXT("두 번째 연결도 끊긴다"), Run->SuspendTownFor(C));
    TestTrue(TEXT("한 명이 돌아와도 나머지를 기다린다"), Run->ConfirmTownReturn(B) && Run->IsTownPaused());
    TestTrue(TEXT("전원이 돌아오면 진행한다"), Run->ConfirmTownReturn(C) && !Run->IsTownPaused());
    TestEqual(TEXT("남은 시간을 유지한다"), Run->GetTownSecondsLeft(), Seconds);
    TestTrue(TEXT("기존 상점에서 계속 구매한다"), Run->PurchaseShopOffer(Host, Owner, Offer, Fixture.Error, ShopView.ItemShopState.Revision));
    TestTrue(TEXT("다시 끊기면 방장이 재개를 선택할 수 있다"), Run->SuspendTownFor(B) && Run->ResumeTown(Host));
    TestTrue(TEXT("재개만으로 AI 전환은 발생하지 않는다"), Run->GetHumanAccounts().Contains(B) && Run->GetMissingTownAccounts().Contains(B));
    TestFalse(TEXT("연결이 끊긴 참가자가 장비를 바꾸지 못한다"), Run->CanChangeEquipment(B, Fixture.Character(1), Fixture.Error));
    TestTrue(TEXT("재개 후 다시 마을을 이용한다"), Run->ExitTownBuilding(Host, Owner, Fixture.Error));
    if (!TestTrue(TEXT("방장이 별도로 AI 전환을 확정한다"), Run->ConvertMissingToAI(Host, B, Fixture.Error)))
    {
        AddError(Fixture.Error.ToString());
        return false;
    }
    TestFalse(TEXT("바뀐 참가자는 다시 조작할 수 없다"), Run->ConfirmTownReturn(B));
    TestFalse(TEXT("AI의 원래 소유자도 구매할 수 없다"), Run->EnterTownBuilding(B, Fixture.Character(1), Shop, Fixture.Error));
    TestTrue(TEXT("이전 소유권이 유지된다"), Run->GetPartyMembers()[1].OwnerAccountId == B);
    TestEqual(TEXT("방장 세대가 바뀌지 않는다"), Run->GetRunIdentity().HostEpoch, Fixture.Identity.HostEpoch);
    const FRunAuthorityStamp Converted = Run->GetManagedStamp();
    Run->CloseManagedRun();
    URunStateSubsystem* Next = Fixture.NewSession(0);
    if (!TestNotNull(TEXT("새 실행을 준비한다"), Next)) return false;
    TestFalse(TEXT("AI 전환된 참가자를 인간으로 되돌릴 수 없다"), Next->ResumeManagedRun(Converted, {Host, B, C}, Fixture.Error));
    if (!TestTrue(TEXT("저장한 두 명의 인간이 재개한다"), Next->ResumeManagedRun(Converted, {Host, C}, Fixture.Error) && Next->ConfirmManagedResumeStarted(Fixture.Error))) return false;
    TestEqual(TEXT("재개 시에도 시계를 유지한다"), Next->GetTownSecondsLeft(), Seconds);
    TestTrue(TEXT("남은 두 명의 표로 결정한다"), Next->VoteQuest(Host, Easy, Fixture.Error)
        && Next->VoteQuest(C, Easy, Fixture.Error)
        && Next->GetQuestVote().Decision == Easy);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopLocalTownPauseTest, "ProjectA.Run.Coop.LocalTownCheckpoint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopLocalTownPauseTest::RunTest(const FString& Parameters)
{
    FCoopTownFixture Fixture(2);
    const FString Slot = TEXT("ProjectA_DevCoop_") + Fixture.Identity.RunId.ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT
    {
        UGameplayStatics::DeleteGameInSlot(Slot, 0);
    };
    URunStateSubsystem* Run = Fixture.NewSession(0);
    if (!TestNotNull(TEXT("개발 협동 방을 준비한다"), Run)) return false;
    Run->EnableCheckpointSaving(Slot);
    if (!TestTrue(TEXT("개발 협동 방과 같은 비관리 저장을 사용한다"), Run->InitializeRunWithIdentity(Fixture.Party, Fixture.Identity, Fixture.Error, true))) return false;
    const FRunAccountId& Host = Fixture.Account(0);
    const FRunAccountId& B = Fixture.Account(1);
    const FGameplayTag Skip = RunPveDifficulty::GetSkippedTag();
    TestTrue(TEXT("방장이 건너뛰기에 투표한다"), Run->VoteQuest(Host, Skip, Fixture.Error));
    TestTrue(TEXT("마을에서 연결이 끊긴다"), Run->SuspendTownFor(B));
    TestTrue(TEXT("방장이 복구 불가능한 참가자를 AI로 바꾼다"), Run->ConvertMissingToAI(Host, B, Fixture.Error));
    TestTrue(TEXT("AI 전환과 진행 재개는 별개의 결정이다"), Run->IsTownPaused() && !Run->ApplyQuestDecision());
    TestTrue(TEXT("방장이 마을을 재개한다"), Run->ResumeTown(Host));
    URunStateSubsystem* Restored = Fixture.NewSession(0);
    if (!TestNotNull(TEXT("개발 협동 체크포인트 확인"), Restored)) return false;
    Restored->EnableCheckpointSaving(Slot);
    TestFalse(TEXT("비관리 협동도 싱글플레이로 우회할 수 없다"), Restored->CanContinueStandaloneSavedRun(Fixture.Error));
    if (!TestTrue(TEXT("체크포인트를 읽는다"), Restored->LoadCheckpoint(Fixture.Error))) return false;
    TestTrue(TEXT("재접속 불가능한 참가자의 AI 전환을 저장한다"), Restored->GetHumanAccounts() == TArray<FRunAccountId>{Host});
    TestTrue(TEXT("건너뛰기는 전원 준비를 기다리지 않는다"), Restored->ApplyQuestDecision() && Restored->GetPhase() == ERunPhase::Map);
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
    TestTrue(TEXT("부분 투표 마감"), Closing->AdvanceTownStay(100000.f));
    const TArray<uint8> Before = Partial.FileBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("마감 저장 실패를 건너뛰기로 처리하지 않는다"), Closing->EndTownStay());
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("실패 전의 저장과 한 표를 유지한다"), Before == Partial.FileBytes() && Closing->GetQuestVote().Votes.Num() == 1);
    TestFalse(TEXT("개표 저장 재시도 전 마감된 표 변경 거절"), Closing->VoteQuest(Partial.Account(2), Skip, Partial.Error));
    TestFalse(TEXT("개표 저장 재시도 전 새 투표 거절"), Closing->VoteQuest(Partial.Account(0), Skip, Partial.Error));
    TestTrue(TEXT("마감 재시도는 받은 표로 결정한다"), Closing->EndTownStay()
        && Closing->GetPhase() == ERunPhase::Map
        && Closing->GetQuestVote().Decision == Easy
        && Closing->GetCompletedNodes().IsEmpty());
    TestTrue(TEXT("The decided quest can start and is not skipped by a repeated deadline"), Closing->EndTownStay() && Closing->GetCompletedNodes().IsEmpty() && Closing->CanStartNode(Closing->GetNodes()[0].NodeId));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopTownAiTest, "ProjectA.Run.Coop.AiErrands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCoopTownAiTest::RunTest(const FString& Parameters)
{
    FCoopTownFixture Fixture(2);
    URunStateSubsystem* Run = Fixture.StartTown();
    if (!TestNotNull(TEXT("Two participants start a town Run"), Run))
    {
        AddError(Fixture.Error.ToString());
        return false;
    }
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
    TestTrue(TEXT("인간 한 명이 준비하면 AI는 따로 기다리지 않는다"), Resumed->ReadyForTownPvp(Fixture.Account(0), Resumed->GetNodes()[1].NodeId, Fixture.Error) && Resumed->IsTownPartyReady());
    TestTrue(TEXT("AI가 섞인 파티도 바로 출발한다"), Resumed->LeaveRunEncounter());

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
