#include "Controller/GameplayPlayerController.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/GameState/GameplayGameState.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunSkillDependencies.h"
#include "Misc/ScopeExit.h"
#include "ProjectA.h"
#include "UI/Gameplay/InventoryNoticeWidget.h"

void AGameplayPlayerController::PublishPrivateInventory(const FGameplayViewState& View)
{
    if (!HasAuthority() || IsLocalController()) return;
    const AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    FRunAccountId Account;
    PrivateInventory = FRunPartyMember();
    PrivatePortrait = FRunPartyPortraitView();
    PrivateTown = FGameplayPersonalView();
    if (Mode && Mode->ResolveRunParticipant(this, Account))
    {
        const FRunPartyMember* Member = View.PartyMembers.FindByPredicate([&Account](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.OwnerAccountId == Account; });
        if (Member)
        {
            PrivateInventory = *Member;
            if (const FRunPartyPortraitView* Profile = View.FindPartyPortrait(Member->CharacterId)) PrivatePortrait = *Profile;
            if (View.bPersonalTown) PrivateTown = FGameplayPersonalView::FromRun(GetGameInstance()->GetSubsystem<URunStateSubsystem>(), Member->CharacterId);
        }
    }
    ForceNetUpdate();
}

void AGameplayPlayerController::ServerPreviewPartyGear_Implementation(FGuid RequestId, FGuid OwnerId, FName OfferId, int32 BagIndex, int32 Revision)
{
    // Resolve the copy in the caller's own shop or bag. Only readiness text leaves the server.
    // 요청자의 개인 상점이나 가방에서 사본을 찾고 서버에서는 적용 여부 문구만 보냅니다.
    if (!RequestId.IsValid()) return;
    TArray<FPartyGearPreview> Results;
    ON_SCOPE_EXIT
    {
        ClientPreviewPartyGear(RequestId, Results);
    };
    const AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    FRunAccountId Account;
    if (!Mode || !Mode->ResolveRunParticipant(this, Account)
        || IsDevelopmentLobbyBlockingRunCommands()) return;
    URunStateSubsystem* CurrentRun = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (!CurrentRun) return;
    FGameplayViewState View = FGameplayViewState::FromRun(CurrentRun, FText::GetEmpty());
    const FRunPartyMember* Sender = View.FindCreatedMember(OwnerId);
    if (!Sender || Sender->OwnerAccountId != Account
        || View.bTownPaused || !View.ShopBuyerCharacterIds.Contains(OwnerId)) return;
    if (View.bPersonalTown) FGameplayPersonalView::FromRun(CurrentRun, OwnerId).ApplyTo(View);
    const FRunItemDefinition* Item = nullptr;
    if (OfferId.IsNone())
    {
        if (View.EquipmentEditableCharacterIds.Contains(OwnerId)
            && Sender->Equipment.Revision == Revision
            && Sender->Items.IsValidIndex(BagIndex)
            && !RunEquipmentRules::IsItemEquipped(*Sender, BagIndex)) Item = &Sender->Items[BagIndex];
    }
    else if (View.Phase == ERunPhase::Shop && View.EncounterProgress.IsItemShop()
        && View.ShopBuyerCharacterIds.Contains(OwnerId) && View.ItemShopState.Revision == Revision)
    {
        const auto* Offer = View.ItemShopState.Offers.FindByPredicate([OfferId](const FRunItemShopOffer& Entry) { return Entry.OfferId == OfferId && !Entry.bSold; });
        if (Offer) Item = &Offer->Item;
    }
    if (Item)
    {
        for (const FRunPartyMember& Ally : View.PartyMembers)
        {
            if (!Ally.bCreated || Ally.CharacterId == OwnerId
                || !Ally.bHasSkillLoadout || Ally.CurrentHP <= 0.f) continue;
            FPartyGearPreview& Result = Results.AddDefaulted_GetRef();
            Result.CharacterId = Ally.CharacterId;
            Result.Summary = RunSkillDependencies::PreviewGift(Ally, *Item).ToString();
        }
    }
}

void AGameplayPlayerController::ClientPreviewPartyGear_Implementation(FGuid RequestId, const TArray<FPartyGearPreview>& Results)
{
    OnPartyGearPreview.Broadcast(RequestId, Results);
}

bool AGameplayPlayerController::CanChangeBagItems(const FGameplayViewState& View, FGuid CharacterId) const
{
    return CanChangeEquipment(View, CharacterId) && GetInventoryCharacterId(View) == CharacterId;
}

void AGameplayPlayerController::RequestChangeBagItem(const FRunBagItemCommand& Command)
{
    if ((!Command.ItemInstanceId.IsValid() && Command.ItemIndex == INDEX_NONE)
        || !CanChangeBagItems(GetCurrentViewState(), Command.CharacterId)) return;
    PendingBagRequestId = FGuid::NewGuid();
    PendingBagCharacterId = Command.CharacterId;
    PendingBagRevision = INDEX_NONE;
    EquipmentMessage = FText::GetEmpty();
    ItemSaleMessage = FText::GetEmpty();
    const FRunBagItemCommand Request = Command;
    RefreshGameplayFlow();
    ServerChangeBagItem(PendingBagRequestId, Request);
}

void AGameplayPlayerController::ServerChangeBagItem_Implementation(FGuid RequestId, const FRunBagItemCommand& Command)
{
    const AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    AEncounterManager* Manager = Mode ? Mode->GetEncounterManager() : nullptr;
    const URunStateSubsystem* CurrentRun = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    FRunAccountId AccountId;
    TArray<FRunBagItemNotice> Notices;
    FText Error = FText::FromString(TEXT("현재 연결에서 아이템을 변경할 수 없습니다."));
    if (!RequestId.IsValid()
        || !CurrentRun
        || !Manager
        || IsDevelopmentLobbyBlockingRunCommands()
        || !Mode->ResolveRunParticipant(this, AccountId)
        || !Manager->ChangeBagItem(AccountId, Command, Notices, Error))
    {
        ClientReceiveBagResult(RequestId, INDEX_NONE, Error);
        return;
    }

    const FRunPartyMember* Member = CurrentRun->GetPartyMembers().FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; });
    ClientReceiveBagResult(RequestId, Member ? Member->Equipment.Revision : INDEX_NONE, FText::GetEmpty());
    RouteBagNotices(Notices, *CurrentRun);
}

void AGameplayPlayerController::RouteBagNotices(const TArray<FRunBagItemNotice>& Notices, const URunStateSubsystem& CurrentRun)
{
    const AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    if (!Mode || Notices.IsEmpty()) return;
    const auto FindMember = [&CurrentRun](FGuid Id)
    {
        return CurrentRun.GetPartyMembers().FindByPredicate([Id](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.CharacterId == Id; });
    };
    for (const FRunBagItemNotice& Notice : Notices)
    {
        const FRunPartyMember* Receiver = FindMember(Notice.RecipientId);
        const FRunPartyMember* Sender = FindMember(Notice.SenderId);
        if (!Receiver || !Sender) continue;
        // A solo party shares one account. Only its human character receives private notices.
        // 싱글 파티는 계정을 공유하므로 직접 조작하는 캐릭터에게만 개인 알림을 보냅니다.
        if (CurrentRun.GetRunIdentity().OriginalParticipants.Num() == 1 && !Receiver->bPlayerControlled) continue;
        for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            AGameplayPlayerController* Target = Cast<AGameplayPlayerController>(It->Get());
            FRunAccountId TargetAccount;
            if (!Target
                || !Mode->ResolveRunParticipant(Target, TargetAccount)
                || TargetAccount != Receiver->OwnerAccountId) continue;
            Target->ClientReceiveBagNotice(Sender->CharacterName, Notice.ItemName, Notice.bReturned);
            break;
        }
    }
}

void AGameplayPlayerController::ClientReceiveBagResult_Implementation(FGuid RequestId, int32 Revision, const FText& Error)
{
    if (RequestId != PendingBagRequestId) return;
    UProjectUIAudio::Play(this, Error.IsEmpty() ? EProjectUISound::Drop : EProjectUISound::Error);
    PendingBagRevision = Revision;
    if (Revision == INDEX_NONE) PendingBagRequestId.Invalidate();
    if (!Error.IsEmpty()) ShowBagMessage(Error);
    RefreshGameplayFlow();
}

void AGameplayPlayerController::ReconcileBagRequest()
{
    const ERunPhase Phase = GetViewedPhase();
    const bool bCanWait = Phase == ERunPhase::Shop || Phase == ERunPhase::EncounterChoice;
    if (bCanWait && PendingBagRevision == INDEX_NONE) return;
    if (bCanWait)
    {
        const FGameplayViewState View = GetCurrentViewState();
        const FRunPartyMember* Member = View.FindCreatedMember(PendingBagCharacterId);
        if (Member && Member->Equipment.Revision < PendingBagRevision) return;
    }
    PendingBagRequestId.Invalidate();
    PendingBagCharacterId.Invalidate();
    PendingBagRevision = INDEX_NONE;
}

void AGameplayPlayerController::ClientReceiveBagNotice_Implementation(const FText& Sender, const FString& ItemName, bool bReturned)
{
    UProjectUIAudio::Play(this, EProjectUISound::Notice);
    const FString Item = ItemName.Replace(TEXT("_"), TEXT(" "));
    const TCHAR Last = Item.IsEmpty() ? 0 : Item[Item.Len() - 1];
    const bool bHangul = Last >= 0xAC00 && Last <= 0xD7A3;
    const TCHAR* Particle = bHangul && (Last - 0xAC00) % 28 != 0 ? TEXT("을") : TEXT("를");
    const TCHAR* Pattern = bReturned ? TEXT("{0}님이 {1}{2} 돌려주었습니다.") : TEXT("{0}님에게서 {1}{2} 받았습니다.");
    ShowBagMessage(FText::Format(FText::FromString(Pattern), Sender, FText::FromString(Item), FText::FromString(Particle)));
}

void AGameplayPlayerController::ClientReceiveCompanionReport_Implementation(const FText& Report)
{
    // What companions did is only background information, so it stays behind the gameplay root and any open screen covers it.
    // 동료의 행동은 참고용이므로 게임 화면 뒤에 두어 열린 창에 가려지게 합니다.
    ShowNotice(CompanionLog, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CompanionLogWidget.WBP_CompanionLogWidget_C"), -1, Report);
}

void AGameplayPlayerController::ShowBagMessage(const FText& Message)
{
    // The gameplay root lives on the viewport, above the player layer, so this notice goes above the root.
    // 게임 화면은 플레이어 레이어 위의 뷰포트에 있으므로 이 알림은 그 위에 올립니다.
    ShowNotice(BagNotice, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_InventoryNoticeWidget.WBP_InventoryNoticeWidget_C"), 90, Message);
}

void AGameplayPlayerController::ShowNotice(TObjectPtr<UInventoryNoticeWidget>& Notice, const TCHAR* WidgetPath, int32 ZOrder, const FText& Message)
{
    // Only the receiving controller creates its notices.
    // 알림은 수신한 컨트롤러만 만듭니다.
    if (!IsLocalController() || bPresentationEnding) return;
    if (!Notice)
    {
        UClass* WidgetClass = LoadClass<UInventoryNoticeWidget>(nullptr, WidgetPath);
        if (WidgetClass) Notice = CreateWidget<UInventoryNoticeWidget>(this, WidgetClass);
        if (!Notice)
        {
            UE_LOG(LogProjectA, Warning, TEXT("알림 위젯을 불러오지 못했습니다. %s"), WidgetPath);
            return;
        }
        Notice->AddToViewport(ZOrder);
    }
    Notice->Enqueue(Message);
}
