#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/RunRewardTestHelpers.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    struct FChoiceLogFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        FString Slot = TEXT("ChoiceLog_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FString Directory = FPaths::ProjectIntermediateDir() / TEXT("ChoiceLogTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FText Error;

        FChoiceLogFixture()
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            Run->EnableCheckpointSaving(Slot);
            Run->SetChoiceHistoryDirectory(Directory, TEXT("Test"));
        }

        ~FChoiceLogFixture()
        {
            Run->OnRunStateChanged.Clear();
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
            IFileManager::Get().DeleteDirectory(*Directory, false, true);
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
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("Choice owner %d"), Index));
                Member.bCreated = true;
                Member.bPlayerControlled = Index == 0;
            }
            return bTarget ? Run->InitializeTargetRun(Party, Error) : Run->InitializeRun(Party, Error);
        }

        bool WinFirstPrototypeCombat()
        {
            if (!Run->BeginEncounter(TEXT("Combat_01")) || !Run->MarkCombatStarted()) return false;
            for (const FRunPartyMember& Member : Run->GetPartyMembers()) Run->UpdatePartyMemberHP(Member.SlotIndex, 70.0f);
            return Run->CompleteEncounter(ECombatResult::Victory);
        }

        TSharedPtr<FJsonObject> ReadHistory(FGuid RunId) const
        {
            FString Text;
            TSharedPtr<FJsonObject> History;
            if (!FFileHelper::LoadFileToString(Text, *(Directory / (RunId.ToString(EGuidFormats::DigitsWithHyphensLower) + TEXT(".json"))))) return nullptr;
            FJsonSerializer::Deserialize(TJsonReaderFactory<TCHAR>::Create(Text), History);
            return History;
        }
    };

    TArray<FRunChoiceRecord> RecordsOf(const FRunChoiceLog& Log, ERunChoiceKind Kind)
    {
        return Log.Records.FilterByPredicate([Kind](const FRunChoiceRecord& Record) { return Record.Kind == Kind; });
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunChoiceLogCommandsTest, "ProjectA.Run.ChoiceLog.CommandsRecordAtomicallyReloadAndExport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunChoiceLogCommandsTest::RunTest(const FString& Parameters)
{
    FChoiceLogFixture Fixture;
    if (!TestTrue(TEXT("A prototype Run starts"), Fixture.Initialize())) return false;
    const FRunChoiceLog& Log = Fixture.Run->GetChoiceLog();
    const TArray<FRunChoiceRecord> Starts = RecordsOf(Log, ERunChoiceKind::Start);
    const FRunPartyMember Buyer = Fixture.Run->GetPartyMembers()[0];
    TestTrue(TEXT("A new Run logs with a data version"), Log.SchemaVersion == RunChoiceLog::CurrentSchemaVersion && Log.DataVersion.Len() == 8);
    TestTrue(TEXT("Each character starts with its class and starting items"), Starts.Num() == 2 && Starts[0].CharacterId == Buyer.CharacterId && Starts[0].Picked == Buyer.ClassId && Starts[0].Offered.Num() == Buyer.Items.Num());

    if (!TestTrue(TEXT("The first combat is won"), Fixture.WinFirstPrototypeCombat())) return false;
    const TArray<FRunChoiceRecord> Combats = RecordsOf(Log, ERunChoiceKind::Combat);
    TestTrue(TEXT("A won combat records its own route index and outcome"), Combats.Num() == 1 && Combats[0].Step == 0 && Combats[0].Outcome == TEXT("Victory") && Combats[0].Context == Fixture.Run->GetCurrentEncounterId());

    const TArray<FName> RewardOffer = RunChoiceLog::RewardChoices(Fixture.Run->GetGoldRewardState());
    if (!TestTrue(TEXT("Rewards are collected"), RunRewardTests::CollectPendingGoldRewards(Fixture.Run.Get()))) return false;
    const TArray<FRunChoiceRecord> Rewards = RecordsOf(Log, ERunChoiceKind::Reward);
    TestTrue(TEXT("A reward records every offered choice, the picked one and its gold"), Rewards.Num() == Fixture.Run->GetGoldRewardRecipientIds().Num() && Rewards.Num() > 0 && Rewards[0].Offered == RewardOffer && RewardOffer.Num() == 3 && Rewards[0].Picked == RewardOffer[0] && Rewards[0].Gold > 0 && Rewards[0].Step == 1);

    if (!TestTrue(TEXT("The item shop opens"), Fixture.Run->ContinueRun() && Fixture.Run->SelectRunEncounter(TEXT("Shop_02")))) return false;
    const TArray<FRunChoiceRecord> Buildings = RecordsOf(Log, ERunChoiceKind::Building);
    const TArray<FRunChoiceRecord> Stocks = RecordsOf(Log, ERunChoiceKind::Stock);
    TestTrue(TEXT("Entering a shop records the doors and the picked one"), Buildings.Num() == 1 && Buildings[0].Picked == TEXT("Shop_02") && Buildings[0].Offered.Contains(TEXT("Shop_02")));
    TestTrue(TEXT("New stock records every product on sale"), Stocks.Num() == 1 && Stocks[0].Context == TEXT("Shop_02") && Stocks[0].Offered == RunChoiceLog::ItemStock(Fixture.Run->GetItemShopState().Offers) && !Stocks[0].Offered.IsEmpty());

    const FRunItemShopOffer Offer = Fixture.Run->GetItemShopState().Offers[0];
    const FRunChoiceLog BeforePurchase = Log;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("A failed save rejects the purchase"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, Offer.OfferId, Fixture.Error, Fixture.Run->GetItemShopState().Revision));
    TestTrue(TEXT("A rejected purchase records nothing"), FRunChoiceLog::StaticStruct()->CompareScriptStruct(&BeforePurchase, &Log, 0));
    if (!TestTrue(TEXT("The purchase succeeds on retry"), Fixture.Run->PurchaseShopOffer(Buyer.OwnerAccountId, Buyer.CharacterId, Offer.OfferId, Fixture.Error, Fixture.Run->GetItemShopState().Revision))) return false;
    const TArray<FRunChoiceRecord> Purchases = RecordsOf(Log, ERunChoiceKind::Purchase);
    const FName Bought = RunChoiceLog::ItemKey(Offer.Item);
    TestTrue(TEXT("A purchase records the product, its price and what was on sale"), Purchases.Num() == 1 && Purchases[0].Picked == Bought && Purchases[0].Gold == -Offer.Item.Price && Purchases[0].CharacterId == Buyer.CharacterId && Purchases[0].Offered == Stocks[0].Offered);

    const FRunPartyMember Owner = Fixture.Run->GetPartyMembers()[0];
    FRunItemSaleCommand Sale;
    Sale.CharacterId = Owner.CharacterId;
    Sale.ItemIndex = Owner.Items.Num() - 1;
    Sale.Asset = Owner.Items.Last().Asset;
    Sale.ItemInstanceId = Owner.Items.Last().ItemInstanceId;
    Sale.ExpectedEquipmentRevision = Owner.Equipment.Revision;
    Sale.ExpectedShopRevision = Fixture.Run->GetItemShopState().Revision;
    Sale.EncounterId = Fixture.Run->GetEncounterProgress().SelectedEncounterId;
    if (!TestTrue(TEXT("The bought copy is sold"), Fixture.Run->SellItem(Owner.OwnerAccountId, Sale, Fixture.Error))) return false;
    const TArray<FRunChoiceRecord> Sales = RecordsOf(Log, ERunChoiceKind::Sale);
    TestTrue(TEXT("A sale records the item and the gold gained"), Sales.Num() == 1 && Sales[0].Picked == Bought && Sales[0].Gold == Fixture.Run->GetPartyMembers()[0].Gold - Owner.Gold && Sales[0].Gold > 0);

    const TSharedPtr<FJsonObject> History = Fixture.ReadHistory(Fixture.Run->GetRunIdentity().RunId);
    if (!TestTrue(TEXT("The Run exports one history file"), History.IsValid())) return false;
    FString Exported;
    FFileHelper::LoadFileToString(Exported, *(Fixture.Directory / (Fixture.Run->GetRunIdentity().RunId.ToString(EGuidFormats::DigitsWithHyphensLower) + TEXT(".json"))));
    TestTrue(TEXT("The export holds every record of the Run in progress"), History->GetArrayField(TEXT("records")).Num() == Log.Records.Num() && History->GetStringField(TEXT("outcome")) == TEXT("InProgress") && History->GetStringField(TEXT("source")) == TEXT("Test") && History->GetStringField(TEXT("dataVersion")) == Log.DataVersion);
    TestTrue(TEXT("The export leaves out accounts and character names"), !Exported.Contains(Buyer.OwnerAccountId.Subject) && !Exported.Contains(TEXT("Choice owner")));

    const FRunChoiceLog Saved = Log;
    TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Restored->EnableCheckpointSaving(Fixture.Slot);
    if (!TestTrue(TEXT("The Run reloads"), Restored->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestTrue(TEXT("Continue restores the same records without duplicates"), FRunChoiceLog::StaticStruct()->CompareScriptStruct(&Saved, &Restored->GetChoiceLog(), 0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunChoiceLogTargetTest, "ProjectA.Run.ChoiceLog.TargetCombatRecordsDifficultyAndItemReward", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunChoiceLogTargetTest::RunTest(const FString& Parameters)
{
    FChoiceLogFixture Fixture;
    if (!TestTrue(TEXT("A target Run starts"), Fixture.Initialize(true))) return false;
    URunStateSubsystem* Run = Fixture.Run.Get();
    while (Run->GetPhase() == ERunPhase::EncounterChoice)
    {
        // A town departs from its overview after one building.
        // 마을은 건물 하나를 들른 뒤 전경에서 출발합니다.
        const bool bOverview = Run->GetEncounterProgress().IsTownVisit() && Run->GetEncounterProgress().SelectedEncounterId.IsNone();
        if (!TestTrue(TEXT("A building is visited"), !Run->GetEncounterProgress().Offers.IsEmpty() && Run->SelectRunEncounter(Run->GetEncounterProgress().Offers[0].EncounterId) && Run->LeaveRunEncounter())) return false;
        if (bOverview && !TestTrue(TEXT("The party departs"), Run->LeaveRunEncounter())) return false;
    }
    const FRunChoiceLog& Log = Run->GetChoiceLog();
    TestTrue(TEXT("Each visited building is recorded"), RecordsOf(Log, ERunChoiceKind::Building).Num() >= 1);
    const FName Medium = RunPveDifficulty::GetMediumTag().GetTagName();
    if (!TestTrue(TEXT("The first PvE is won on medium"), Run->BeginEncounter(TEXT("TargetCombat_01"), RunPveDifficulty::GetMediumTag()) && Run->MarkCombatStarted() && Run->CompleteEncounter(ECombatResult::Victory))) return false;
    const TArray<FRunChoiceRecord> Combats = RecordsOf(Log, ERunChoiceKind::Combat);
    const bool bSkipOffered = Combats.Num() == 1 && Combats[0].Offered.Contains(RunPveDifficulty::GetSkippedTag().GetTagName());
    TestTrue(TEXT("A PvE records the picked difficulty among the offered ones"), Combats.Num() == 1 && Combats[0].Picked == Medium && Combats[0].Offered.Contains(Medium) && Combats[0].Outcome == TEXT("Victory") && bSkipOffered == Run->GetTargetRunState().IsTownRun());
    const TArray<FName> RewardOffer = RunChoiceLog::RewardChoices(Run->GetGoldRewardState());
    if (!TestTrue(TEXT("Rewards are collected"), RunRewardTests::CollectPendingGoldRewards(Run))) return false;
    const TArray<FRunChoiceRecord> Rewards = RecordsOf(Log, ERunChoiceKind::Reward);
    TestTrue(TEXT("전리품은 받은 장비마다 따로 기록하고 골드는 한 번만 적는다"), Rewards.Num() == RewardOffer.Num() && !RewardOffer.IsEmpty() && Rewards[0].Offered == TArray<FName>{RewardOffer[0]} && Rewards[0].Gold > 0 && (Rewards.Num() == 1 || Rewards[1].Gold == 0) && Rewards[0].Picked == RewardOffer[0] && !RewardOffer[0].ToString().StartsWith(TEXT("Gold_")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunChoiceLogOutcomeTest, "ProjectA.Run.ChoiceLog.DefeatSurrenderAndLegacySave", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunChoiceLogOutcomeTest::RunTest(const FString& Parameters)
{
    {
        FChoiceLogFixture Fixture;
        if (!TestTrue(TEXT("A Run is lost"), Fixture.Initialize() && Fixture.Run->BeginEncounter(TEXT("Combat_01")) && Fixture.Run->MarkCombatStarted() && Fixture.Run->CompleteEncounter(ECombatResult::Defeat, {{0, 0.0f}, {1, 0.0f}}))) return false;
        const TArray<FRunChoiceRecord> Combats = RecordsOf(Fixture.Run->GetChoiceLog(), ERunChoiceKind::Combat);
        const TSharedPtr<FJsonObject> History = Fixture.ReadHistory(Fixture.Run->GetRunIdentity().RunId);
        TestTrue(TEXT("A lost Run closes its history as a defeat"), Combats.Num() == 1 && Combats[0].Outcome == TEXT("Defeat") && History.IsValid() && History->GetStringField(TEXT("outcome")) == TEXT("Defeat"));
    }
    {
        FChoiceLogFixture Fixture;
        FString Token;
        if (!TestTrue(TEXT("A saved Run can be surrendered"), Fixture.Initialize() && Fixture.Run->GetStandaloneSurrenderToken(Token, Fixture.Error))) return false;
        const FGuid RunId = Fixture.Run->GetRunIdentity().RunId;
        if (!TestTrue(TEXT("The Run is surrendered"), Fixture.Run->SurrenderStandaloneSavedRun(Token, Fixture.Error))) return false;
        const TSharedPtr<FJsonObject> History = Fixture.ReadHistory(RunId);
        TestTrue(TEXT("A surrendered Run closes its history instead of staying in progress"), History.IsValid() && History->GetStringField(TEXT("outcome")) == TEXT("Surrendered") && Fixture.Run->GetChoiceLog().Records.IsEmpty());
    }
    {
        FChoiceLogFixture Fixture;
        if (!TestTrue(TEXT("A Run starts"), Fixture.Initialize())) return false;
        TStrongObjectPtr<URunSaveGame> Legacy(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
        if (!TestTrue(TEXT("The save loads"), Legacy.IsValid())) return false;
        // A save written before choice logging has no log at all.
        // 선택 기록 도입 전에 쓴 저장에는 기록 자체가 없습니다.
        Legacy->ChoiceLog = FRunChoiceLog();
        if (!TestTrue(TEXT("The legacy save continues"), FRunCheckpointStorage::Save(Legacy.Get(), Fixture.Slot, Fixture.Error) && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error) && Fixture.WinFirstPrototypeCombat())) return false;
        FString Json;
        TStrongObjectPtr<URunSaveGame> Continued(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Fixture.Error)));
        TestTrue(TEXT("A Run that predates logging records and exports nothing"), Fixture.Run->GetChoiceLog().SchemaVersion == 0 && Fixture.Run->GetChoiceLog().Records.IsEmpty() && Continued.IsValid() && !RunChoiceLog::BuildJson(*Continued, TEXT("InProgress"), TEXT("Test"), Json));
    }
    return true;
}

#endif
