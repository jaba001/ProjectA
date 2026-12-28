#include "Controller/GameplayPlayerController.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/GameState/GameplayGameState.h"
#include "Game/Run/RunStateSubsystem.h"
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
    const FString Item = ItemName.Replace(TEXT("_"), TEXT(" "));
    const TCHAR Last = Item.IsEmpty() ? 0 : Item[Item.Len() - 1];
    const bool bHangul = Last >= 0xAC00 && Last <= 0xD7A3;
    const TCHAR* Particle = bHangul && (Last - 0xAC00) % 28 != 0 ? TEXT("을") : TEXT("를");
    const TCHAR* Pattern = bReturned ? TEXT("{0}님이 {1}{2} 돌려주었습니다.") : TEXT("{0}님에게서 {1}{2} 받았습니다.");
    ShowBagMessage(FText::Format(FText::FromString(Pattern), Sender, FText::FromString(Item), FText::FromString(Particle)));
}

void AGameplayPlayerController::ClientReceiveCompanionReport_Implementation(const FText& Report)
{
    ShowBagMessage(Report);
}

void AGameplayPlayerController::ShowBagMessage(const FText& Message)
{
    if (!IsLocalController() || bPresentationEnding) return;
    if (!BagNotice)
    {
        UClass* WidgetClass = LoadClass<UInventoryNoticeWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_InventoryNoticeWidget.WBP_InventoryNoticeWidget_C"));
        if (WidgetClass) BagNotice = CreateWidget<UInventoryNoticeWidget>(this, WidgetClass);
        if (!BagNotice)
        {
            UE_LOG(LogProjectA, Warning, TEXT("인벤토리 알림 위젯을 불러오지 못했습니다."));
            return;
        }
        // The gameplay root lives on the viewport, above the player layer. Only the receiving controller creates this notice.
        // 게임 화면은 플레이어 레이어 위의 뷰포트에 있으므로 수신 컨트롤러만 그 위에 알림을 올립니다.
        BagNotice->AddToViewport(90);
    }
    BagNotice->Enqueue(Message);
}
