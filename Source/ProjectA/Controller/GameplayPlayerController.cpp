#include "Controller/GameplayPlayerController.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Camera/PlayerCameraManager.h"
#include "Game/Town/TownBuilding.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/GameState/GameplayGameState.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "UI/Gameplay/GameplayRootWidget.h"
#include "UI/Gameplay/InventoryNoticeWidget.h"
#include "UI/Gameplay/TownLoadingScreen.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Game/Development/DevelopmentCoopLobby.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Unit/UnitBase.h"

void AGameplayPlayerController::ServerSetDevelopmentReady_Implementation(bool bReady)
{
    if (!UDevelopmentCoopSubsystem::IsAvailable()) return;
    AGameplayGameState* State = GetWorld()->GetGameState<AGameplayGameState>();
    if (State && State->GetDevelopmentLobby()) State->GetDevelopmentLobby()->SetReady(this, bReady);
}

void AGameplayPlayerController::RequestStartDevelopmentCoop()
{
    if (!HasAuthority() || !IsLocalController() || !UDevelopmentCoopSubsystem::IsAvailable()) return;
    AGameplayGameState* State = GetWorld()->GetGameState<AGameplayGameState>();
    if (State && State->GetDevelopmentLobby()) State->GetDevelopmentLobby()->Start(this);
}

void AGameplayPlayerController::ClientRememberTownConnection_Implementation(FGuid RunId, FGuid Key)
{
    if (IsLocalController() && !HasAuthority()) GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->RememberTownConnection(RunId, Key);
}

void AGameplayPlayerController::ClientRequestTownReconnect_Implementation(FGuid RunId)
{
    if (IsLocalController() && !HasAuthority()) ServerReconnectTown(GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->TownConnectionKey(RunId));
}

void AGameplayPlayerController::ServerReconnectTown_Implementation(FGuid Key)
{
    if (AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>()) Mode->CompleteTownReconnect(this, Key);
}

void AGameplayPlayerController::ManageTownConnection(int32 ConvertOrdinal)
{
    if (!HasAuthority() || !IsLocalController()) return;
    AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    PersonalTownMessage = FText::GetEmpty();
    FText Error;
    if (!Mode || !Mode->HandleTownInterruption(this, ConvertOrdinal, Error)) ClientReceivePersonalTownError(Error);
}

AGameplayPlayerController::AGameplayPlayerController()
{
    bAutoManageActiveCameraTarget = false;
    GameplayRootWidgetClass = UGameplayRootWidget::StaticClass();
}

void AGameplayPlayerController::BeginPlay()
{
    Super::BeginPlay();
    // Initial replication can precede client BeginPlay; keep the server's received context intact.
    // 초기 복제는 클라이언트 BeginPlay보다 먼저 올 수 있으므로 수신한 서버 문맥을 유지합니다.
    if (HasAuthority())
    {
        SetCombatContext(nullptr, false);
    }

    if (!IsLocalController())
    {
        return;
    }

    if (FApp::CanEverRender())
    {
        // Retain the shared board and combat assets during this visit so a click does not start a synchronous load.
        // 게시판과 전투에서 공유하는 에셋은 방문 중 미리 읽어 두어 클릭할 때 동기 로드를 줄입니다.
        TArray<FSoftObjectPath> Assets;
        Assets.Emplace(TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CompanionLogWidget.WBP_CompanionLogWidget_C"));
        Assets.Emplace(TEXT("/Game/User_JeHoon/Audio/Combat/DA_CombatSounds.DA_CombatSounds"));
        Assets.Emplace(TEXT("/HairStrands/Emitters/StableSpringsSystem.StableSpringsSystem"));
        Assets.Emplace(TEXT("/HairStrands/Emitters/StableRodsSystem.StableRodsSystem"));
        TownPresentation = UAssetManager::GetStreamableManager().RequestAsyncLoad(Assets);
    }

    if (UGameInstance* GameInstance = GetGameInstance())
    {
        // Clear the legacy UIOnly viewport lock carried across travel from MainMenu.
        // MainMenu의 기존 UIOnly 설정에서 레벨 이동 후 남은 뷰포트 입력 잠금을 해제합니다.
        if (UGameViewportClient* ViewportClient = GameInstance->GetGameViewportClient())
        {
            ViewportClient->SetIgnoreInput(false);
        }

        if (HasAuthority())
        {
            RunState = GameInstance->GetSubsystem<URunStateSubsystem>();
        }
    }

    if (RunState)
    {
        RunState->OnRunStateChanged.AddUObject(this, &AGameplayPlayerController::RefreshGameplayFlow);
    }

    if (!GameplayRootWidgetClass)
    {
        GameplayRootWidgetClass = UGameplayRootWidget::StaticClass();
    }

    GameplayRootWidget = CreateWidget<UGameplayRootWidget>(this, GameplayRootWidgetClass);

    if (GameplayRootWidget)
    {
        GameplayRootWidget->AddToViewport();
    }

    TryBindGameplayState();
    if (!GameplayState)
    {
        GetWorldTimerManager().SetTimer(BindStateTimer, this, &AGameplayPlayerController::TryBindGameplayState, 0.1f, true);
    }
    RefreshGameplayFlow();

    // Restore this player's viewport focus after travel so CommonUI can apply the active screen's input config.
    // 레벨 이동 후 이 플레이어의 뷰포트 포커스를 복원하여 CommonUI가 활성 화면의 입력 설정을 적용하도록 합니다.
    if (FSlateApplication::IsInitialized())
    {
        if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
        {
            if (TSharedPtr<FSlateUser> SlateUser = LocalPlayer->GetSlateUser())
            {
                FSlateApplication::Get().SetUserFocusToGameViewport(SlateUser->GetUserIndex(), EFocusCause::SetDirectly);
            }
        }
    }
}

void AGameplayPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bPresentationEnding = true;
    if (BagNotice) BagNotice->RemoveFromParent();
    TownPresentation.Reset();
    if (CompanionLog) CompanionLog->RemoveFromParent();
    SetFocusedTownBuilding(nullptr);
    ResetEncounterPresentation();
    if (UTownLevelSubsystem* TownLevels = GetWorld()->GetSubsystem<UTownLevelSubsystem>()) TownLevels->OnTownPresentationChanged.Remove(TownLevelShownHandle);
    GetWorldTimerManager().ClearTimer(BindStateTimer);
    if (GameplayState)
    {
        GameplayState->OnGameplayViewChanged.RemoveAll(this);
    }
    if (RunState)
    {
        RunState->OnRunStateChanged.RemoveAll(this);
    }

    if (EncounterManager)
    {
        EncounterManager->OnFlowChanged.RemoveAll(this);
    }

    if (GameplayRootWidget)
    {
        GameplayRootWidget->RemoveFromParent();
    }

    Super::EndPlay(EndPlayReason);
}

void AGameplayPlayerController::InitializeGameplay(AEncounterManager* InEncounterManager)
{
    if (HasAuthority() && GetGameInstance())
    {
        RunState = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    }
    if (EncounterManager)
    {
        EncounterManager->OnFlowChanged.RemoveAll(this);
    }

    EncounterManager = InEncounterManager;

    if (EncounterManager)
    {
        EncounterManager->OnFlowChanged.AddUObject(this, &AGameplayPlayerController::RefreshGameplayFlow);
    }

    RefreshRunFlowPermissions();
}

void AGameplayPlayerController::RequestStartNode(FName NodeId, FGameplayTag DifficultyTag)
{
    // Once the party has left on the decided quest, only the Host can start it again.
    // 파티가 확정된 퀘스트로 떠난 뒤에는 Host만 다시 시작할 수 있습니다.
    if (DifficultyTag.IsValid() && GetViewedPhase() == ERunPhase::EncounterChoice && GetCurrentViewState().bPersonalTown)
    {
        RequestPersonalTown(ETownRequest::VoteQuest, NAME_None, DifficultyTag);
        return;
    }
    if (CanIssueRunCommands() && EncounterManager)
    {
        EncounterManager->RequestStartNode(NodeId, DifficultyTag, true);
    }
}

void AGameplayPlayerController::RequestContinueRun()
{
    if (CanIssueRunCommands() && EncounterManager)
    {
        EncounterManager->ContinueRun();
    }
}

void AGameplayPlayerController::RequestTownChoice(FGameplayTag TownTag)
{
    if (!IsLocalController() || bEncounterPresentationTransition) return;
    const FGameplayViewState View = GetCurrentViewState();
    if (View.CompletedNodes.IsEmpty() || !View.TownChoices.ContainsByPredicate([TownTag](const FRunTownChoiceView& Card) { return Card.TownTag == TownTag; })) return;
    ServerTownChoice(View.CompletedNodes.Last(), TownTag);
}

void AGameplayPlayerController::ServerTownChoice_Implementation(FName ExpectedNode, FGameplayTag TownTag)
{
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    AEncounterManager* Manager = Mode ? Mode->GetEncounterManager() : nullptr;
    FRunAccountId Account;
    if (!Manager || IsDevelopmentLobbyBlockingRunCommands()
        || !Mode->ResolveRunParticipant(this, Account)) return;
    Manager->VoteTown(Account, ExpectedNode, TownTag);
}

bool AGameplayPlayerController::CanIssueRunCommands() const
{
    if (bEncounterPresentationTransition) return false;
    if (!HasAuthority() || !IsLocalController())
    {
        return false;
    }
    const URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    if (GetNetMode() == NM_Standalone && (!CurrentRun || !CurrentRun->IsManagedRun()))
    {
        return true;
    }
    // Recheck the current Run host against the server's trusted connection assignment for every request.
    // 요청마다 현재 Run Host와 서버가 신뢰 배정한 연결을 다시 대조합니다.
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    return Mode && Mode->CanControlRunFlow(this);
}

void AGameplayPlayerController::RequestSelectRunEncounter(FName EncounterId)
{
    if (GetCurrentViewState().bPersonalTown) RequestPersonalTown(ETownRequest::Enter, EncounterId);
    else if (CanIssueRunCommands() && EncounterManager) EncounterManager->SelectRunEncounter(EncounterId);
}

void AGameplayPlayerController::RequestLeaveRunEncounter()
{
    const FGameplayViewState View = GetCurrentViewState();
    if (View.bPersonalTown && View.Phase == ERunPhase::Shop) RequestPersonalTown(ETownRequest::Exit);
    else if (View.bPersonalTown && View.bPveQuestAvailable) RequestPersonalTown(ETownRequest::OpenQuestBoard);
    else if (View.bPersonalTown && View.Nodes.IsValidIndex(View.CompletedNodes.Num())) RequestPersonalTown(ETownRequest::ReadyForPvp, View.Nodes[View.CompletedNodes.Num()].NodeId);
    else if (!IsShopPurchasePending() && CanIssueRunCommands() && EncounterManager) EncounterManager->LeaveRunEncounter();
}

void AGameplayPlayerController::RequestSkipPveQuest()
{
    if (GetCurrentViewState().bPersonalTown) RequestPersonalTown(ETownRequest::VoteQuest, NAME_None, RunPveDifficulty::GetSkippedTag());
    else if (!IsShopPurchasePending() && CanIssueRunCommands() && EncounterManager) EncounterManager->SkipPveQuest();
}

void AGameplayPlayerController::RequestReturnToTown()
{
    if (GetViewedPhase() == ERunPhase::EncounterChoice && GetCurrentViewState().bPersonalTown) RequestPersonalTown(ETownRequest::CloseQuestBoard);
    else if (CanIssueRunCommands() && EncounterManager) EncounterManager->ReturnToTown();
}

void AGameplayPlayerController::RequestReturnToMainMenu()
{
    if (!IsLocalController() || GetViewedPhase() != ERunPhase::Defeat) return;
    // The defeat is already saved, and a managed Run releases its lease when the game mode ends.
    // 패배는 이미 저장되어 있으며 관리 Run은 게임 모드가 끝날 때 lease를 반환합니다.
    if (GameplayState && GameplayState->GetDevelopmentLobby())
    {
        GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->Leave(this);
        return;
    }
    UGameplayStatics::OpenLevel(this, TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu"), true);
}

void AGameplayPlayerController::RequestTownDeparture()
{
    // Leaving through the gate skips an untaken PvE quest; otherwise it departs for the next combat.
    // 성문으로 떠나면 받지 않은 PvE 퀘스트를 건너뛰고 그렇지 않으면 다음 전투로 출발합니다.
    if (GetCurrentViewState().bPveQuestAvailable) RequestSkipPveQuest();
    else RequestLeaveRunEncounter();
}

FGuid AGameplayPlayerController::FindOwnCharacterId(const TArray<FRunPartyMember>& Members) const
{
    const FRunPartyMember* Member = RunParticipantAccount.IsEmpty() ? nullptr : Members.FindByPredicate([this](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.OwnerAccountId == RunParticipantAccount; });
    return Member ? Member->CharacterId : FGuid();
}

void AGameplayPlayerController::ApplyPersonalTown(FGameplayViewState& View) const
{
    if (!View.bPersonalTown) return;
    const FGuid Voter = FindOwnCharacterId(View.PartyMembers);
    for (FRunTownChoiceView& Card : View.TownChoices) Card.bVoted = Card.Voters.Contains(Voter);
    if (View.bTownPaused)
    {
        if (View.Phase != ERunPhase::Result) View.Phase = ERunPhase::EncounterChoice;
        View.EquipmentEditableCharacterIds.Reset();
        View.ShopBuyerCharacterIds.Reset();
    }
    else if (HasAuthority()) FGameplayPersonalView::FromRun(RunState, FindOwnCharacterId(View.PartyMembers)).ApplyTo(View);
    else if (PrivateTown.CharacterId == FindOwnCharacterId(View.PartyMembers)) PrivateTown.ApplyTo(View);
    if (!PersonalTownMessage.IsEmpty()) View.FlowMessage = PersonalTownMessage;
}

bool AGameplayPlayerController::CanActInPersonalTown(const FGameplayViewState& View) const
{
    if (!View.bPersonalTown
        || View.bTownPaused
        || bEncounterPresentationTransition) return false;
    // A personal quest board shows the map while its owner can still act in town.
    // 개인 퀘스트 게시판은 소유자가 마을에서 행동할 수 있는 동안 지도 화면으로 표시합니다.
    return View.EquipmentEditableCharacterIds.Contains(GetInventoryCharacterId(View));
}

void AGameplayPlayerController::RequestPersonalTown(ETownRequest Request, FName EncounterId, FGameplayTag Choice)
{
    if (!IsLocalController() || IsShopPurchasePending() || bEncounterPresentationTransition) return;
    PersonalTownMessage = FText::GetEmpty();
    DispatchRunRequest([&]() { ExecutePersonalTown(Request, EncounterId, Choice); }, [&]() { ServerPersonalTown(static_cast<uint8>(Request), EncounterId, Choice); });
}

void AGameplayPlayerController::ServerPersonalTown_Implementation(uint8 Request, FName EncounterId, FGameplayTag Choice)
{
    if (Request <= static_cast<uint8>(ETownRequest::ReadyForPvp)) ExecutePersonalTown(static_cast<ETownRequest>(Request), EncounterId, Choice);
}

void AGameplayPlayerController::ExecutePersonalTown(ETownRequest Request, FName EncounterId, FGameplayTag Choice)
{
    if (!HasAuthority()) return;
    FText Error = FText::FromString(TEXT("협동 참가자의 연결 상태를 확인해 주세요."));
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    AEncounterManager* Manager = Mode ? Mode->GetEncounterManager() : nullptr;
    FRunAccountId Account;
    bool bSucceeded = false;
    if (!IsDevelopmentLobbyBlockingRunCommands() && Manager && Mode->ResolveRunParticipant(this, Account))
    {
        bSucceeded = Manager->RequestPersonalTown([&](URunStateSubsystem& Run, FText& OutError)
        {
            if (Request == ETownRequest::VoteQuest) return Run.VoteQuest(Account, Choice, OutError);
            if (Request == ETownRequest::ReadyForPvp) return Run.ReadyForTownPvp(Account, EncounterId, OutError);
            const FRunPartyMember* Member = Run.GetPartyMembers().FindByPredicate([&Account](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.OwnerAccountId == Account; });
            if (!Member) return false;
            const FGuid CharacterId = Member->CharacterId;
            if (Request == ETownRequest::Enter) return Run.EnterTownBuilding(Account, CharacterId, EncounterId, OutError);
            if (Request == ETownRequest::Exit) return Run.ExitTownBuilding(Account, CharacterId, OutError);
            return Run.ShowQuestBoard(Account, CharacterId, Request == ETownRequest::OpenQuestBoard, OutError);
        }, Error);
    }
    if (!bSucceeded) ClientReceivePersonalTownError(Error);
}

void AGameplayPlayerController::ClientReceivePersonalTownError_Implementation(const FText& Message)
{
    UProjectUIAudio::Play(this, EProjectUISound::Error);
    PersonalTownMessage = Message;
    RefreshGameplayFlow();
}

void AGameplayPlayerController::ReportShownTown(FGameplayTag TownTag)
{
    if (!IsLocalController() || ShownTown == TownTag) return;
    ShownTown = TownTag;
    if (!HasAuthority()) ServerReportShownTown(TownTag);
}

void AGameplayPlayerController::ServerReportShownTown_Implementation(FGameplayTag TownTag)
{
    ShownTown = TownTag;
}

void AGameplayPlayerController::RequestToggleInventory()
{
    if (IsLocalController() && GameplayRootWidget) GameplayRootWidget->ToggleInventory();
}

void AGameplayPlayerController::RefreshRunFlowPermissions()
{
    if (HasAuthority())
    {
        const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
        FRunAccountId AccountId;
        if (Mode) Mode->ResolveRunParticipant(this, AccountId);
        if (RunParticipantAccount != AccountId)
        {
            RunParticipantAccount = AccountId;
            const URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
            if (Run && !IsLocalController()) PublishPrivateInventory(FGameplayViewState::FromRun(Run, FText::GetEmpty()));
            ForceNetUpdate();
        }
    }
    RefreshGameplayFlow();
}

void AGameplayPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(AGameplayPlayerController, RunParticipantAccount, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(AGameplayPlayerController, PrivateInventory, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(AGameplayPlayerController, PrivatePortrait, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(AGameplayPlayerController, PrivateTown, COND_OwnerOnly);
}

void AGameplayPlayerController::OnRep_RunParticipantAccount()
{
    RefreshGameplayFlow();
}

FGuid AGameplayPlayerController::GetShopBuyerCharacterId(const FGameplayViewState& View) const
{
    if (!IsLocalController() || View.Phase != ERunPhase::Shop || RunParticipantAccount.IsEmpty()) return FGuid();
    const FRunPartyMember* Member = View.PartyMembers.FindByPredicate([this, &View](const FRunPartyMember& Candidate)
    {
        return Candidate.OwnerAccountId == RunParticipantAccount
            && View.ShopBuyerCharacterIds.Contains(Candidate.CharacterId);
    });
    return Member ? Member->CharacterId : FGuid();
}

FGuid AGameplayPlayerController::GetInventoryCharacterId(const FGameplayViewState& View) const
{
    if (!IsLocalController() || RunParticipantAccount.IsEmpty()) return FGuid();
    // Inventory remains readable after death; shop eligibility is intentionally separate.
    // 사망 후에도 인벤토리는 조회할 수 있으며 상점 구매 가능 여부와 분리합니다.
    const FRunPartyMember* Member = View.PartyMembers.FindByPredicate([this](const FRunPartyMember& Candidate)
    {
        return Candidate.bCreated
            && Candidate.OwnerAccountId == RunParticipantAccount
            && Candidate.bPlayerControlled;
    });
    if (!Member) Member = View.PartyMembers.FindByPredicate([this](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.OwnerAccountId == RunParticipantAccount; });
    return Member ? Member->CharacterId : FGuid();
}

FGuid AGameplayPlayerController::GetRewardCharacterId(const FGameplayViewState& View) const
{
    if (!IsLocalController() || View.Phase != ERunPhase::Result || RunParticipantAccount.IsEmpty()) return FGuid();
    FGuid FirstCharacterId;
    for (const FRunPartyMember& Member : View.PartyMembers)
    {
        if (!Member.bCreated || Member.OwnerAccountId != RunParticipantAccount || !View.GoldRewardRecipientIds.Contains(Member.CharacterId)) continue;
        if (!FirstCharacterId.IsValid()) FirstCharacterId = Member.CharacterId;
        // Offer each owned character its pending reward before returning to an already completed claim.
        // 이미 수령한 캐릭터로 돌아가기 전에 본인 소유 캐릭터의 미수령 보상을 차례로 표시합니다.
        if (!View.GoldRewardState.Claims.ContainsByPredicate([&Member](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == Member.CharacterId; })) return Member.CharacterId;
    }
    return FirstCharacterId;
}

bool AGameplayPlayerController::IsRoundInputEnabled() const
{
    return !bEncounterPresentationTransition && Super::IsRoundInputEnabled() && (!GameplayRootWidget || !GameplayRootWidget->IsUtilityMenuOpen());
}

void AGameplayPlayerController::DispatchRunRequest(TFunctionRef<void()> Execute, TFunctionRef<void()> Send)
{
    const bool bAuthority = HasAuthority();
    if (!bAuthority || GetNetMode() != NM_Standalone)
    {
        RefreshGameplayFlow();
        if (bAuthority) Execute();
        else Send();
        return;
    }

    // Standalone requests finish synchronously. Show the confirmed state once after all local notifications.
    // 싱글플레이 요청은 즉시 끝나므로 모든 로컬 알림이 지난 뒤 확정 상태를 한 번만 표시합니다.
    {
        TGuardValue<bool> Guard(bDeferringGameplayRefresh, true);
        Execute();
    }
    RefreshGameplayFlow();
}

void AGameplayPlayerController::RequestPurchaseShopOffer(FGuid CharacterId, FName OfferId, int32 ExpectedShopRevision, FGuid RecipientId)
{
    if (!IsLocalController()
        || IsShopPurchasePending()
        || bEncounterPresentationTransition
        || !CharacterId.IsValid()
        || OfferId.IsNone()) return;
    ShopPurchaseMessage = FText::GetEmpty();
    ItemSaleMessage = FText::GetEmpty();
    bShopPurchasePending = true;
    PendingPurchaseOffer = OfferId;
    const FRunEncounterProgress Progress = GetCurrentViewState().EncounterProgress;
    bPendingItemShop = Progress.IsItemShop();
    const FRunEncounterOffer* Selected = Progress.FindSelectedOffer();
    bPendingService = Selected && Selected->IsService();
    PendingShopRevision = INDEX_NONE;
    const FRunShopPurchaseCommand Command{CharacterId, OfferId, ExpectedShopRevision, RecipientId};
    DispatchRunRequest([&]() { ExecuteShopPurchase(Command); }, [&]() { ServerPurchaseShopOffer(Command); });
}

void AGameplayPlayerController::ServerPurchaseShopOffer_Implementation(const FRunShopPurchaseCommand& Command)
{
    ExecuteShopPurchase(Command);
}

// The server checks the live lobby before every development request.
// 개발용 요청마다 서버가 현재 로비 상태를 확인합니다.
bool AGameplayPlayerController::IsDevelopmentLobbyBlockingRunCommands() const
{
    const AGameplayGameState* State = GetWorld() ? GetWorld()->GetGameState<AGameplayGameState>() : nullptr;
    const ADevelopmentCoopLobby* Lobby = State ? State->GetDevelopmentLobby() : nullptr;
    return Lobby && !Lobby->IsRunPlayable();
}

void AGameplayPlayerController::ExecuteShopPurchase(const FRunShopPurchaseCommand& Command)
{
    if (!HasAuthority()) return;
    if (IsDevelopmentLobbyBlockingRunCommands())
    {
        ClientReceiveShopPurchaseResult(false, NSLOCTEXT("RunSkillShop", "DisconnectedBuyer", "협동 참가자의 연결 상태를 확인해 주세요."), INDEX_NONE);
        return;
    }
    const FGuid CharacterId = Command.CharacterId;
    const FName OfferId = Command.OfferId;
    TArray<FRunBagItemNotice> Notices;
    FText Error = NSLOCTEXT("RunSkillShop", "UnboundBuyer", "현재 연결에 배정된 직접 조작 캐릭터만 구매할 수 있습니다.");
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    FRunEncounterProgress Progress;
    if (CurrentRun) Progress = CurrentRun->GetEncounterProgress();
    if (const FRunPersonalState* Personal = CurrentRun ? CurrentRun->FindPersonalState(CharacterId) : nullptr) Progress.SelectedEncounterId = Personal->OpenEncounterId;
    const bool bItemShop = Progress.IsItemShop();
    const FRunEncounterOffer* Selected = Progress.FindSelectedOffer();
    const bool bService = Selected && Selected->IsService();
    const FGameplayTag ServiceTag = bService ? Selected->GetResolvedTag() : FGameplayTag();
    FRunAccountId BuyerAccountId;
    bool bSucceeded = false;
    if (Mode && Mode->ResolveRunParticipant(this, BuyerAccountId))
    {
        AEncounterManager* Manager = Mode->GetEncounterManager();
        if (Manager) bSucceeded = Manager->PurchaseShopOffer(BuyerAccountId, Command, Notices, Error);
    }
    if (bSucceeded)
    {
        if (bService)
        {
            if (ServiceTag.MatchesTag(FRunEncounterOffer::GetConsumableShopTag()))
            {
                Error = NSLOCTEXT("RunRecovery", "ConsumablePurchased", "회복 소모품 1개를 구매하고 진행을 저장했습니다.");
            }
            else if (ServiceTag.MatchesTag(FRunEncounterOffer::GetRevivalTag()))
            {
                Error = NSLOCTEXT("RunRecovery", "RevivalPurchased", "캐릭터를 부활시키고 진행을 저장했습니다.");
            }
            else
            {
                Error = NSLOCTEXT("RunRecovery", "Purchased", "회복 서비스를 구매하고 진행을 저장했습니다.");
            }
        }
        else if (Command.RecipientId.IsValid())
        {
            const bool bReturned = Notices.ContainsByPredicate([](const FRunBagItemNotice& Notice) { return Notice.bReturned; });
            Error = FText::FromString(bReturned ? TEXT("동료가 돌려준 장비를 내 가방에 넣었습니다.") : TEXT("구매한 장비를 동료에게 전달했습니다."));
        }
        else if (bItemShop)
        {
            Error = OfferId == FRunItemShopState::GetRerollOfferId()
                ? NSLOCTEXT("RunItemShop", "Rerolled", "아이템 상점의 상품을 다시 추첨했습니다.")
                : FText::FromString(TEXT("구매한 장비를 가방에 넣었습니다."));
        }
        else if (OfferId == FRunSkillShopState::GetRerollOfferId())
        {
            Error = FText::Format(
                NSLOCTEXT("RunSkillShop", "RerolledCount", "스킬 상품 {0}개를 다시 추첨했습니다. 다음 리롤 비용이 1G 증가했습니다."),
                FText::AsNumber(CurrentRun->GetSkillShopState().Offers.Num()));
        }
        else
        {
            Error = OfferId == FRunSkillShopState::GetRecoveryOfferId()
                ? NSLOCTEXT("RunSkillShop", "Recovered", "HP를 회복했습니다.")
                : NSLOCTEXT("RunSkillShop", "Purchased", "스킬을 구매했습니다. 다음 전투부터 사용할 수 있습니다.");
        }
    }
    const FRunPersonalState* Bought = CurrentRun ? CurrentRun->FindPersonalState(CharacterId) : nullptr;
    const int32 ConfirmedShopRevision = bSucceeded && Bought ? (bService ? Bought->ServiceRevision : Bought->ShopRevision) : bSucceeded && CurrentRun
        ? (bService ? CurrentRun->GetRecoveryState().Revision : bItemShop ? CurrentRun->GetItemShopState().Revision : CurrentRun->GetSkillShopState().Revision)
        : INDEX_NONE;
    ClientReceiveShopPurchaseResult(bSucceeded, Error, ConfirmedShopRevision);
    if (bSucceeded && CurrentRun) RouteBagNotices(Notices, *CurrentRun);
}

void AGameplayPlayerController::ClientReceiveShopPurchaseResult_Implementation(bool bSucceeded, const FText& Message, int32 ConfirmedShopRevision)
{
    if (!bShopPurchasePending) return;
    const bool bRefresh = PendingPurchaseOffer == FRunItemShopState::GetRerollOfferId() || PendingPurchaseOffer == FRunSkillShopState::GetRerollOfferId();
    const EProjectUISound Purchased = bRefresh ? EProjectUISound::Refresh : EProjectUISound::Buy;
    UProjectUIAudio::Play(this, bSucceeded ? Purchased : EProjectUISound::Error);
    PendingShopRevision = bSucceeded ? ConfirmedShopRevision : INDEX_NONE;
    bShopPurchasePending = PendingShopRevision != INDEX_NONE;
    ShopPurchaseMessage = Message;
    RefreshGameplayFlow();
}

bool AGameplayPlayerController::CanChangeEquipment(const FGameplayViewState& View, FGuid CharacterId) const
{
    if (!IsLocalController()
        || RunParticipantAccount.IsEmpty()
        || IsShopPurchasePending()
        || bEncounterPresentationTransition
        || !View.EquipmentEditableCharacterIds.Contains(CharacterId))
    {
        return false;
    }
    return View.PartyMembers.ContainsByPredicate([this, CharacterId](const FRunPartyMember& Member)
    {
        return Member.bCreated
            && Member.CharacterId == CharacterId
            && Member.OwnerAccountId == RunParticipantAccount;
    });
}

void AGameplayPlayerController::RequestLoadoutChange(FGuid CharacterId, TFunctionRef<void()> Execute, TFunctionRef<void()> Send, const FRunEquipmentCommand* Equipment)
{
    if (!IsLocalController()
        || IsShopPurchasePending()
        || bEncounterPresentationTransition
        || !CharacterId.IsValid()) return;
    EquipmentMessage = FText::GetEmpty();
    ItemSaleMessage = FText::GetEmpty();
    PendingEquipmentCharacterId = CharacterId;
    PendingEquipmentRevision = INDEX_NONE;
    bEquipmentChangePending = true;
    PendingLoadoutFeedback = ELoadoutFeedback::Select;
    if (Equipment) PendingLoadoutFeedback = Equipment->TargetSlot.IsValid() ? ELoadoutFeedback::Equip : ELoadoutFeedback::Unequip;
    DispatchRunRequest(Execute, Send);
}

void AGameplayPlayerController::RequestChangeEquipment(const FRunEquipmentCommand& Command)
{
    if (Command.ItemIndex < 0) return;
    RequestLoadoutChange(Command.CharacterId, [&]() { ExecuteEquipmentChange(Command); }, [&]() { ServerChangeEquipment(Command); }, &Command);
}

void AGameplayPlayerController::RequestSkillPriority(const FRunSkillCommand& Command)
{
    RequestLoadoutChange(Command.CharacterId, [&]() { ExecuteSkillPriority(Command); }, [&]() { ServerSkillPriority(Command); });
}

void AGameplayPlayerController::RequestTacticAlly(const FRunTacticAllyCommand& Command)
{
    const FRunTacticAllyCommand Request = Command;
    RequestLoadoutChange(Request.CharacterId, [&]() { ExecuteTacticAlly(Request); }, [&]() { ServerTacticAlly(Request); });
}

void AGameplayPlayerController::ServerTacticAlly_Implementation(const FRunTacticAllyCommand& Command)
{
    ExecuteTacticAlly(Command);
}

void AGameplayPlayerController::ExecuteTacticAlly(const FRunTacticAllyCommand& Command)
{
    const FText Success = FText::FromString(Command.AllyId.IsValid() ? TEXT("전술 대상을 지정했습니다.") : TEXT("전술 대상 지정을 해제했습니다."));
    ExecuteLoadoutChange(Command.CharacterId, Success, [&Command](AEncounterManager& Manager, const FRunAccountId& Account, FText& Error)
    {
        return Manager.ChangeTacticAlly(Account, Command, Error);
    });
}

void AGameplayPlayerController::ServerChangeEquipment_Implementation(const FRunEquipmentCommand& Command)
{
    ExecuteEquipmentChange(Command);
}

void AGameplayPlayerController::ServerSkillPriority_Implementation(const FRunSkillCommand& Command)
{
    ExecuteSkillPriority(Command);
}

void AGameplayPlayerController::ExecuteEquipmentChange(const FRunEquipmentCommand& Command)
{
    ExecuteLoadoutChange(Command.CharacterId, FText::FromString(TEXT("장비 구성을 저장했습니다.")), [&Command](AEncounterManager& Manager, const FRunAccountId& Account, FText& Error)
    {
        return Manager.ChangeEquipment(Account, Command, Error);
    });
}

void AGameplayPlayerController::ExecuteSkillPriority(const FRunSkillCommand& Command)
{
    ExecuteLoadoutChange(Command.CharacterId, FText::FromString(TEXT("스킬 우선순위를 저장했습니다.")), [&Command](AEncounterManager& Manager, const FRunAccountId& Account, FText& Error)
    {
        return Manager.ChangeSkillPriority(Account, Command, Error);
    });
}

void AGameplayPlayerController::ExecuteLoadoutChange(FGuid CharacterId, const FText& Success, TFunctionRef<bool(AEncounterManager&, const FRunAccountId&, FText&)> Apply)
{
    if (!HasAuthority()) return;
    if (IsDevelopmentLobbyBlockingRunCommands())
    {
        ClientReceiveEquipmentResult(CharacterId, false, NSLOCTEXT("RunEquipment", "Disconnected", "협동 참가자의 연결 상태를 확인해 주세요."), INDEX_NONE);
        return;
    }
    FText Error = NSLOCTEXT("RunEquipment", "UnboundOwner", "현재 연결에 배정된 캐릭터의 구성만 변경할 수 있습니다.");
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    FRunAccountId AccountId;
    bool bSucceeded = false;
    if (Mode && Mode->ResolveRunParticipant(this, AccountId))
    {
        if (AEncounterManager* Manager = Mode->GetEncounterManager()) bSucceeded = Apply(*Manager, AccountId, Error);
    }
    const URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const FRunPartyMember* Member = CurrentRun ? CurrentRun->GetPartyMembers().FindByPredicate([CharacterId](const FRunPartyMember& Entry) { return Entry.CharacterId == CharacterId; }) : nullptr;
    if (bSucceeded) Error = Success;
    ClientReceiveEquipmentResult(CharacterId, bSucceeded, Error, bSucceeded && Member ? Member->Equipment.Revision : INDEX_NONE);
}

void AGameplayPlayerController::ClientReceiveEquipmentResult_Implementation(FGuid CharacterId, bool bSucceeded, const FText& Message, int32 ConfirmedRevision)
{
    if (!bEquipmentChangePending || PendingEquipmentCharacterId != CharacterId) return;
    EProjectUISound Feedback = EProjectUISound::Select;
    if (PendingLoadoutFeedback == ELoadoutFeedback::Equip) Feedback = EProjectUISound::Equip;
    if (PendingLoadoutFeedback == ELoadoutFeedback::Unequip) Feedback = EProjectUISound::Drop;
    UProjectUIAudio::Play(this, bSucceeded ? Feedback : EProjectUISound::Error);
    PendingEquipmentRevision = bSucceeded ? ConfirmedRevision : INDEX_NONE;
    bEquipmentChangePending = PendingEquipmentRevision != INDEX_NONE;
    EquipmentMessage = Message;
    RefreshGameplayFlow();
}

FGameplayViewState AGameplayPlayerController::GetCurrentViewState() const
{
    if (HasAuthority() && RunState)
    {
        FGameplayViewState LocalView = FGameplayViewState::FromRun(RunState, FText::GetEmpty());
        ApplyPersonalTown(LocalView);
        return LocalView;
    }
    FGameplayViewState View = GameplayState ? GameplayState->GetViewState() : FGameplayViewState();
    if (HasAuthority() || RunParticipantAccount.IsEmpty()) return View;
    ApplyPersonalTown(View);
    FRunPartyMember* LocalMember = View.PartyMembers.FindByPredicate([this](const FRunPartyMember& Member) { return Member.bCreated && Member.OwnerAccountId == RunParticipantAccount; });
    if (!LocalMember) return View;
    if (PrivateInventory.CharacterId != LocalMember->CharacterId
        || PrivateInventory.OwnerAccountId != RunParticipantAccount
        || PrivateInventory.Equipment.Revision != LocalMember->Equipment.Revision)
    {
        View.EquipmentEditableCharacterIds.Remove(LocalMember->CharacterId);
        return View;
    }
    LocalMember->Equipment = PrivateInventory.Equipment;
    LocalMember->Items = PrivateInventory.Items;
    LocalMember->Skills = PrivateInventory.Skills;
    LocalMember->InnateSkills = PrivateInventory.InnateSkills;
    LocalMember->SkillPriority = PrivateInventory.SkillPriority;
    LocalMember->Consumables = PrivateInventory.Consumables;
    if (PrivatePortrait.CharacterId == LocalMember->CharacterId) View.SnapshotPartyPortraits.Add(PrivatePortrait);
    return View;
}

ERunPhase AGameplayPlayerController::GetViewedPhase() const
{
    if (HasAuthority() && RunState) return RunState->GetPhase();
    return GameplayState ? GameplayState->GetViewState().Phase : ERunPhase::None;
}

bool AGameplayPlayerController::CanSellInventoryItems(const FGameplayViewState& View, FGuid CharacterId) const
{
    return View.Phase == ERunPhase::Shop
        && View.EncounterProgress.IsItemShop()
        && View.ShopBuyerCharacterIds.Contains(CharacterId)
        && CanChangeEquipment(View, CharacterId);
}

void AGameplayPlayerController::RequestSellInventoryItem(const FRunItemSaleCommand& Command)
{
    const FGameplayViewState View = GetCurrentViewState();
    if (!CanSellInventoryItems(View, Command.CharacterId) || Command.ItemIndex < 0) return;
    ItemSaleMessage = FText::GetEmpty();
    PendingItemSaleRequestId = FGuid::NewGuid();
    EquipmentMessage = FText::GetEmpty();
    ShopPurchaseMessage = FText::GetEmpty();
    PendingItemSaleCharacterId = Command.CharacterId;
    PendingItemSaleEncounterId = Command.EncounterId;
    PendingItemSaleEquipmentRevision = INDEX_NONE;
    PendingItemSaleShopRevision = INDEX_NONE;
    bItemSalePending = true;
    const FGuid RequestId = PendingItemSaleRequestId;
    DispatchRunRequest([&]() { ExecuteItemSale(RequestId, Command); }, [&]() { ServerSellInventoryItem(RequestId, Command); });
}

void AGameplayPlayerController::ServerSellInventoryItem_Implementation(FGuid RequestId, const FRunItemSaleCommand& Command)
{
    ExecuteItemSale(RequestId, Command);
}

void AGameplayPlayerController::ExecuteItemSale(FGuid RequestId, const FRunItemSaleCommand& Command)
{
    if (!HasAuthority()) return;
    if (IsDevelopmentLobbyBlockingRunCommands())
    {
        ClientReceiveItemSaleResult(RequestId, false, NSLOCTEXT("RunItemSale", "Disconnected", "협동 참가자의 연결 상태를 확인해 주세요."), INDEX_NONE, INDEX_NONE);
        return;
    }
    FText Error = NSLOCTEXT("RunItemSale", "UnboundOwner", "현재 연결에 배정된 본인 캐릭터의 아이템만 판매할 수 있습니다.");
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    const URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const FRunPartyMember* BeforeMember = CurrentRun
        ? CurrentRun->GetPartyMembers().FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; })
        : nullptr;
    const int32 PreviousGold = BeforeMember ? BeforeMember->Gold : 0;
    FRunAccountId AccountId;
    bool bSucceeded = false;
    if (RequestId.IsValid() && Mode && Mode->ResolveRunParticipant(this, AccountId))
    {
        if (AEncounterManager* Manager = Mode->GetEncounterManager()) bSucceeded = Manager->SellItem(AccountId, Command, Error);
    }
    const FRunPartyMember* Member = CurrentRun ? CurrentRun->GetPartyMembers().FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; }) : nullptr;
    if (bSucceeded && Member) Error = FText::Format(NSLOCTEXT("RunItemSale", "Sold", "아이템을 판매하여 {0}G를 받았습니다."), FText::AsNumber(Member->Gold - PreviousGold));
    const FRunPersonalState* Personal = CurrentRun ? CurrentRun->FindPersonalState(Command.CharacterId) : nullptr;
    ClientReceiveItemSaleResult(
        RequestId,
        bSucceeded,
        Error,
        bSucceeded && Member ? Member->Equipment.Revision : INDEX_NONE,
        bSucceeded && Personal ? Personal->ShopRevision : bSucceeded && CurrentRun ? CurrentRun->GetItemShopState().Revision : INDEX_NONE);
}

void AGameplayPlayerController::ClientReceiveItemSaleResult_Implementation(FGuid RequestId, bool bSucceeded, const FText& Message, int32 ConfirmedEquipmentRevision, int32 ConfirmedShopRevision)
{
    if (!bItemSalePending || PendingItemSaleRequestId != RequestId) return;
    UProjectUIAudio::Play(this, bSucceeded ? EProjectUISound::Sell : EProjectUISound::Error);
    PendingItemSaleEquipmentRevision = bSucceeded ? ConfirmedEquipmentRevision : INDEX_NONE;
    PendingItemSaleShopRevision = bSucceeded ? ConfirmedShopRevision : INDEX_NONE;
    bItemSalePending = bSucceeded && ConfirmedEquipmentRevision != INDEX_NONE && ConfirmedShopRevision != INDEX_NONE;
    ItemSaleMessage = Message;
    RefreshGameplayFlow();
}

void AGameplayPlayerController::RequestSelectGoldReward(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex)
{
    if (!IsLocalController() || bRewardSelectionPending || !CharacterId.IsValid() || ExpectedNodeId.IsNone() || ChoiceIndex < 0 || ChoiceIndex >= 3) return;
    RewardSelectionMessage = FText::GetEmpty();
    PendingRewardCharacterId = CharacterId;
    PendingRewardNodeId = ExpectedNodeId;
    bRewardSelectionPending = true;
    bAwaitingRewardReplication = false;
    DispatchRunRequest([&]() { ExecuteGoldRewardSelection(CharacterId, ExpectedNodeId, ChoiceIndex); }, [&]() { ServerSelectGoldReward(CharacterId, ExpectedNodeId, ChoiceIndex); });
}

void AGameplayPlayerController::ServerSelectGoldReward_Implementation(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex)
{
    ExecuteGoldRewardSelection(CharacterId, ExpectedNodeId, ChoiceIndex);
}

void AGameplayPlayerController::ExecuteGoldRewardSelection(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex)
{
    if (!HasAuthority()) return;
    if (IsDevelopmentLobbyBlockingRunCommands())
    {
        ClientReceiveGoldRewardResult(CharacterId, ExpectedNodeId, false, NSLOCTEXT("RunGoldReward", "DisconnectedRecipient", "협동 참가자의 연결 상태를 확인해 주세요."));
        return;
    }
    FText Error = NSLOCTEXT("RunGoldReward", "UnboundRecipient", "현재 연결에 배정된 본인 캐릭터의 보상만 선택할 수 있습니다.");
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    FRunAccountId AccountId;
    bool bSucceeded = false;
    if (Mode && Mode->ResolveRunParticipant(this, AccountId))
    {
        AEncounterManager* Manager = Mode->GetEncounterManager();
        if (Manager) bSucceeded = Manager->SelectGoldReward(AccountId, CharacterId, ExpectedNodeId, ChoiceIndex, Error);
    }
    if (bSucceeded) Error = NSLOCTEXT("RunGoldReward", "RewardClaimed", "전투 보상을 받았습니다.");
    ClientReceiveGoldRewardResult(CharacterId, ExpectedNodeId, bSucceeded, Error);
}

void AGameplayPlayerController::ClientReceiveGoldRewardResult_Implementation(FGuid CharacterId, FName ExpectedNodeId, bool bSucceeded, const FText& Message)
{
    if (PendingRewardCharacterId != CharacterId || PendingRewardNodeId != ExpectedNodeId) return;
    UProjectUIAudio::Play(this, bSucceeded ? EProjectUISound::Reward : EProjectUISound::Error);
    RewardSelectionMessage = Message;
    bRewardSelectionPending = bSucceeded;
    bAwaitingRewardReplication = bSucceeded;
    RefreshGameplayFlow();
}

void AGameplayPlayerController::RequestRetryCombatCheckpoint()
{
    // The current local server retries its own storage; this is not a client progression command.
    // 현재 로컬 서버가 자신의 저장을 재시도하며 클라이언트 진행 명령으로 사용하지 않습니다.
    if (CanRetryGameplayRecovery())
    {
        FText Error;
        EncounterManager->RetryCombatCheckpoint(Error);
        RefreshGameplayFlow();
    }
}

bool AGameplayPlayerController::CanRetryGameplayRecovery() const
{
    if (!HasAuthority() || !IsLocalController() || !EncounterManager || !EncounterManager->CanRetryCombatCheckpoint())
    {
        return false;
    }
    const URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    return !CurrentRun || !CurrentRun->IsManagedRun() || (Mode && Mode->CanControlRunFlow(this, true));
}

bool AGameplayPlayerController::CanActivateRoundCamera() const
{
    const ERunPhase Phase = GetViewedPhase();
    return !bPresentationEnding && !bEncounterPresentationTransition && Phase == ERunPhase::Combat;
}

void AGameplayPlayerController::HideTownLoadingScreen() const
{
    // Remote controllers on a host share its game instance and must not close the host's screen.
    // 호스트의 원격 컨트롤러는 같은 게임 인스턴스를 쓰므로 호스트의 로딩 화면을 닫지 않습니다.
    if (IsLocalController()) GetGameInstance()->GetSubsystem<UTownLoadingScreenSubsystem>()->Hide();
}

void AGameplayPlayerController::ResetEncounterPresentation()
{
    HideTownLoadingScreen();
    GetWorldTimerManager().ClearTimer(EncounterPresentationTimer);
    ++PresentationGeneration;
    PresentationViewTarget.Reset();
    VisitedInn.Reset();
    bTownEventsOpen = false;
    bWorldEncounterPresentation = false;
    bEncounterPresentationTransition = false;
}

void AGameplayPlayerController::RefreshEncounterPresentation(const FGameplayViewState& View)
{
    // Focus lives only in the overview; entering a shop, leaving town or losing the quest drops it.
    // 포커스는 전경에서만 유지되며 상점 입장·마을 이탈·퀘스트 소멸 시 해제합니다.
    if (FocusedTownBuilding.IsValid() && !CanEnterTownBuilding(View, FocusedTownBuilding.Get())) SetFocusedTownBuilding(nullptr);
    if (!IsLocalController() || bPresentationEnding) return;
    if (View.EncounterProgress.IsTownVisit())
    {
        RefreshTownPresentation(View);
        return;
    }
    // Runs without towns use only the full-screen encounter widgets without a world presentation.
    // 마을이 없는 Run은 월드 연출 없이 전체 화면 인카운터 위젯만 사용합니다.
    HideTownLoadingScreen();
    if (bWorldEncounterPresentation || PresentationViewTarget.IsValid()) ResetEncounterPresentation();
    PresentationPhase = View.Phase;
}

ATownBuilding* AGameplayPlayerController::FindTownBuilding(FGameplayTag TownTag, int32 SlotIndex) const
{
    ATownBuilding* Found = nullptr;
    for (TActorIterator<ATownBuilding> It(GetWorld()); It; ++It)
    {
        if (It->IsShop() && It->GetSlotIndex() == SlotIndex
            && It->BelongsToTown(TownTag) && (!Found || It->GetPathName() < Found->GetPathName())) Found = *It;
    }
    return Found;
}

ATownBuilding* AGameplayPlayerController::FindTownDeparture(FGameplayTag TownTag) const
{
    ATownBuilding* Found = nullptr;
    for (TActorIterator<ATownBuilding> It(GetWorld()); It; ++It)
    {
        if (It->IsDeparture() && It->BelongsToTown(TownTag) && (!Found || It->GetPathName() < Found->GetPathName())) Found = *It;
    }
    return Found;
}

ATownBuilding* AGameplayPlayerController::FindTownQuestGiver(FGameplayTag TownTag) const
{
    ATownBuilding* Found = nullptr;
    for (TActorIterator<ATownBuilding> It(GetWorld()); It; ++It)
    {
        if (It->IsQuestGiver() && It->BelongsToTown(TownTag) && (!Found || It->GetPathName() < Found->GetPathName())) Found = *It;
    }
    return Found;
}

void AGameplayPlayerController::RefreshTownPresentation(const FGameplayViewState& View)
{
    const FRunEncounterProgress& Progress = View.EncounterProgress;
    UTownLevelSubsystem* TownLevels = GetWorld()->GetSubsystem<UTownLevelSubsystem>();
    // The inn is a local view within a single visit, including payment updates.
    // 여관은 결제 갱신을 포함해 한 번의 방문 동안만 유지하는 로컬 화면입니다.
    if (View.bTownPaused
        || View.Phase != ERunPhase::EncounterChoice || Progress.VisitIndex != PresentedVisitIndex
        || (VisitedInn.IsValid() && !VisitedInn->BelongsToTown(Progress.TownTag)))
    {
        VisitedInn.Reset();
        bTownEventsOpen = false;
    }
    if (bTownEventsOpen && (View.TownEncounters.IsEmpty() || !UsesTownEventMenu(Progress.TownTag))) bTownEventsOpen = false;
    if (View.Phase != ERunPhase::EncounterChoice && View.Phase != ERunPhase::Shop && View.Phase != ERunPhase::Map)
    {
        // Combat owns the camera through the arena; the town level hides and the next town visit blends in again.
        // Battles after a town visit are fought inside that town's combat level. Other phases show the default arena.
        // 전투는 전투장이 카메라를 맡으며 마을 레벨을 숨기고 다음 마을 방문에서 다시 블렌드합니다.
        // 마을 방문 뒤 전투는 그 마을의 전투 레벨에서 치르며 그 밖의 단계는 기본 전장을 표시합니다.
        if (bWorldEncounterPresentation) ResetEncounterPresentation();
        HideTownLoadingScreen();
        ReportShownTown(FGameplayTag());
        const bool bTownBattle = Progress.IsTownVisit() && View.PresentedTownTag.IsValid() && (View.Phase == ERunPhase::Preparing || View.Phase == ERunPhase::Combat || View.Phase == ERunPhase::Result);
        if (TownLevels && bTownBattle) TownLevels->ShowCombatArena(View.PresentedTownTag);
        else if (TownLevels)
        {
            TownLevels->HideTown();
            TownLevels->HideCombatArena();
        }
        PresentationPhase = View.Phase;
        return;
    }
    if (TownLevels && !TownLevelShownHandle.IsValid()) TownLevelShownHandle = TownLevels->OnTownPresentationChanged.AddUObject(this, &AGameplayPlayerController::RefreshGameplayFlow);
    if (TownLevels && !TownLevels->ShowTown(View.PresentedTownTag))
    {
        if (TownLevels->IsLoadingTown())
        {
            // A stale blend must not dismiss the destination artwork while the next level is pending.
            // 다음 레벨을 기다리는 동안 이전 카메라 전환이 목적지 그림을 닫지 않도록 합니다.
            GetWorldTimerManager().ClearTimer(EncounterPresentationTimer);
            ++PresentationGeneration;
            PresentationViewTarget.Reset();
            GetGameInstance()->GetSubsystem<UTownLoadingScreenSubsystem>()->Show(View.PresentedTownTag);
        }
        // Keep the world layout with picking locked while the level streams in, instead of flashing the full-screen fallback.
        // 레벨을 스트리밍하는 동안 전체 화면 대체 구성을 띄우지 않고 월드 구성을 유지하며 선택을 잠급니다.
        bWorldEncounterPresentation = true;
        bEncounterPresentationTransition = true;
        PresentationPhase = View.Phase;
        return;
    }
    // Shops, services and the quest board share the same blend to the authored camera of their NPC.
    // 상점·마을 시설·퀘스트 게시판은 레벨에 배치된 담당자 카메라로 같은 방식으로 이동합니다.
    AActor* Target = VisitedInn.Get();
    if (View.Phase == ERunPhase::Shop)
    {
        const int32 SlotIndex = Progress.Offers.IndexOfByPredicate([&Progress](const FRunEncounterOffer& Offer) { return Offer.EncounterId == Progress.SelectedEncounterId; });
        Target = FindTownBuilding(Progress.TownTag, SlotIndex);
    }
    else if (View.Phase == ERunPhase::Map && View.bPveQuestAvailable) Target = FindTownQuestGiver(Progress.TownTag);
    if (!Target && TownLevels) Target = TownLevels->FindTownOverview(View.PresentedTownTag);
    ReportShownTown(View.PresentedTownTag);
    PresentationPhase = View.Phase;
    PresentedEncounterId = Progress.SelectedEncounterId;
    PresentedCompletedCount = Progress.AfterCompletedNodeCount;
    PresentedVisitIndex = Progress.VisitIndex;
    if (!Target)
    {
        // Levels without a town keep the full-screen encounter layout.
        // 마을이 없는 레벨은 전체 화면 인카운터 구성을 유지합니다.
        if (bWorldEncounterPresentation) ResetEncounterPresentation();
        HideTownLoadingScreen();
        return;
    }
    if (PresentationViewTarget == Target) return;
    // Keep the last camera pose when an inn entry is cancelled mid-blend.
    // 여관으로 이동하다 취소하면 직전 시점부터 전경으로 복귀합니다.
    const bool bLockOutgoing = IsVisitingTownInn()
        || (bEncounterPresentationTransition && PresentationViewTarget.IsValid());
    GetWorldTimerManager().ClearTimer(EncounterPresentationTimer);
    ++PresentationGeneration;
    PresentationViewTarget = Target;
    bWorldEncounterPresentation = true;
    bEncounterPresentationTransition = GetViewTarget() != Target;
    if (!bEncounterPresentationTransition)
    {
        HideTownLoadingScreen();
        return;
    }
    SetViewTargetWithBlend(Target, 0.5f, VTBlend_Cubic, 0.f, bLockOutgoing);
    GetWorldTimerManager().SetTimer(EncounterPresentationTimer, FTimerDelegate::CreateUObject(this, &AGameplayPlayerController::FinishEncounterPresentation, PresentationGeneration), 0.5f, false);
}

bool AGameplayPlayerController::CanInteractInTown(const FGameplayViewState& View) const
{
    return View.EncounterProgress.IsTownVisit() && View.Phase == ERunPhase::EncounterChoice
        && !bEncounterPresentationTransition;
}

bool AGameplayPlayerController::UsesTownEventMenu(FGameplayTag TownTag) const
{
    // The overview already requires a server offer. Dedicated sites keep their own entrance.
    // 서버가 제시한 사건이 있는 마을만 전경에 메뉴를 띄우며 전용 장소는 자체 입구를 유지합니다.
    return TownTag.IsValid() && !FindTownEncounterSite(TownTag);
}

bool AGameplayPlayerController::OpenTownEvents()
{
    const FGameplayViewState View = GetCurrentViewState();
    if (!IsLocalController() || !GameplayRootWidget
        || GameplayRootWidget->IsUtilityMenuOpen() || IsVisitingTownInn()
        || !CanInteractInTown(View) || View.bTownPaused
        || View.TownEncounters.IsEmpty() || !UsesTownEventMenu(View.EncounterProgress.TownTag)
        || !CanChangeEquipment(View, GetInventoryCharacterId(View))) return false;
    SetFocusedTownBuilding(nullptr);
    bTownEventsOpen = true;
    RefreshGameplayFlow();
    return bTownEventsOpen;
}

bool AGameplayPlayerController::IsVisitingTownEncounter() const
{
    return bTownEventsOpen || (VisitedInn.IsValid() && !VisitedInn->IsInn());
}

bool AGameplayPlayerController::IsVisitingVillageChief() const
{
    return VisitedInn.IsValid() && VisitedInn->IsVillageChief();
}

bool AGameplayPlayerController::CanEnterTownBuilding(const FGameplayViewState& View, const ATownBuilding* Building) const
{
    if (!CanInteractInTown(View) || IsVisitingTownInn()
        || (GameplayRootWidget && GameplayRootWidget->IsUtilityMenuOpen())) return false;
    if (!Building || !Building->BelongsToTown(View.EncounterProgress.TownTag)) return false;
    // A site has nothing to enter while no encounter meets its conditions.
    // 조건에 맞는 인카운터가 없는 동안에는 장소에 들어갈 수 없습니다.
    if (Building->IsEncounterSite() && View.TownEncounters.IsEmpty()) return false;
    if (Building->IsInn() || Building->IsVillageChief()
        || Building->IsEncounterSite()) return CanChangeEquipment(View, GetInventoryCharacterId(View));
    // The gate sends a vote before the quest and the participant's own readiness on return.
    // 성문은 퀘스트 전에는 투표를, 복귀 후에는 본인의 준비 상태를 보냅니다.
    const bool bPersonal = CanActInPersonalTown(View);
    if (!bPersonal && !CanIssueRunCommands()) return false;
    if (Building->IsDeparture()) return !View.TownReadyCharacters.Contains(GetInventoryCharacterId(View));
    if (Building->IsQuestGiver()) return View.bPveQuestAvailable;
    return View.EncounterProgress.Offers.IsValidIndex(Building->GetSlotIndex()) && !RunTownEncounters::IsClosedSlot(View.EncounterProgress.Offers[Building->GetSlotIndex()]);
}

ATownBuilding* AGameplayPlayerController::FindTownBuildingAtScreen(const FVector2D& ScreenPosition) const
{
    const FGameplayViewState View = GetCurrentViewState();
    if (!CanInteractInTown(View) || IsVisitingTownInn()) return nullptr;
    FVector Origin;
    FVector Direction;
    if (!DeprojectScreenPositionToWorld(ScreenPosition.X, ScreenPosition.Y, Origin, Direction)) return nullptr;
    const FVector End = Origin + Direction * 200000.f;
    ATownBuilding* Nearest = nullptr;
    float NearestDistance = TNumericLimits<float>::Max();
    for (TActorIterator<ATownBuilding> It(GetWorld()); It; ++It)
    {
        float Distance = 0.f;
        if (It->BelongsToTown(View.EncounterProgress.TownTag) && It->TraceClick(Origin, End, Distance) && Distance < NearestDistance)
        {
            Nearest = *It;
            NearestDistance = Distance;
        }
    }
    // The nearest volume wins even when it cannot be entered, so a closed shop never lets a click fall through to the one behind.
    // 들어갈 수 없는 건물이라도 가장 가까운 범위가 우선해 닫힌 상점 뒤의 건물이 대신 선택되지 않습니다.
    return CanEnterTownBuilding(View, Nearest) ? Nearest : nullptr;
}

void AGameplayPlayerController::FocusTownBuildingAtScreen(const FVector2D& ScreenPosition)
{
    // The hit test already checks entry permissions. Activation checks again against the latest state.
    // 화면 위치 검사에서 입장 조건을 확인하고 실제 입장 시 최신 상태로 다시 검증합니다.
    ApplyTownBuildingFocus(IsLocalController() ? FindTownBuildingAtScreen(ScreenPosition) : nullptr);
}

void AGameplayPlayerController::SetFocusedTownBuilding(ATownBuilding* Building)
{
    if (Building
        && (!IsLocalController() || !CanEnterTownBuilding(GetCurrentViewState(), Building))) Building = nullptr;
    ApplyTownBuildingFocus(Building);
}

void AGameplayPlayerController::ApplyTownBuildingFocus(ATownBuilding* Building)
{
    if (FocusedTownBuilding.Get() == Building) return;
    if (ATownBuilding* Previous = FocusedTownBuilding.Get()) Previous->SetFocused(false);
    FocusedTownBuilding = Building;
    if (Building)
    {
        Building->SetFocused(true);
        UProjectUIAudio::Play(this, EProjectUISound::Hover);
    }
}

bool AGameplayPlayerController::ActivateFocusedTownBuilding()
{
    const FGameplayViewState View = GetCurrentViewState();
    ATownBuilding* Building = FocusedTownBuilding.Get();
    if (!CanEnterTownBuilding(View, Building)) return false;
    UProjectUIAudio::Play(this, EProjectUISound::Press);
    if (Building->IsInn() || Building->IsVillageChief()
        || Building->IsEncounterSite())
    {
        SetFocusedTownBuilding(nullptr);
        if (!GameplayRootWidget) return false;
        VisitedInn = Building;
        RefreshGameplayFlow();
        return true;
    }
    if (Building->IsDeparture())
    {
        RequestTownDeparture();
        return true;
    }
    if (Building->IsQuestGiver())
    {
        // Accepting the quest leaves for the quest board where one of three enemy groups is chosen.
        // 퀘스트를 받으면 세 편성 중 하나를 고르는 퀘스트 게시판으로 떠납니다.
        RequestLeaveRunEncounter();
        return true;
    }
    RequestSelectRunEncounter(View.EncounterProgress.Offers[Building->GetSlotIndex()].EncounterId);
    return true;
}

void AGameplayPlayerController::CloseTownInn()
{
    if (!IsVisitingTownInn()) return;
    VisitedInn.Reset();
    bTownEventsOpen = false;
    RefreshGameplayFlow();
}

bool AGameplayPlayerController::SelectTownBuildingAtScreen(const FVector2D& ScreenPosition)
{
    // A click focuses first so the building shows the same highlight as hover or pad focus while the request runs.
    // 클릭도 먼저 포커스를 옮겨 요청 처리 중에도 호버·패드 포커스와 같은 강조를 보입니다.
    if (!IsLocalController()) return false;
    ATownBuilding* Building = FindTownBuildingAtScreen(ScreenPosition);
    if (!Building) return false;
    ApplyTownBuildingFocus(Building);
    return ActivateFocusedTownBuilding();
}

void AGameplayPlayerController::FinishEncounterPresentation(uint32 Generation)
{
    if (!IsLocalController() || bPresentationEnding || Generation != PresentationGeneration) return;
    const FGameplayViewState View = GetCurrentViewState();
    const FRunEncounterProgress& Progress = View.EncounterProgress;
    if (View.Phase != PresentationPhase
        || Progress.SelectedEncounterId != PresentedEncounterId
        || Progress.AfterCompletedNodeCount != PresentedCompletedCount
        || Progress.VisitIndex != PresentedVisitIndex
        || !PresentationViewTarget.IsValid())
    {
        ResetEncounterPresentation();
        RefreshGameplayFlow();
        return;
    }
    // Complete the local blend before exposing buttons, independently of purchase and save revisions.
    // 구매 및 저장 revision과 별개로 로컬 카메라 이동을 끝낸 뒤 버튼을 표시합니다.
    SetViewTargetWithBlend(PresentationViewTarget.Get(), 0.f);
    HideTownLoadingScreen();
    bEncounterPresentationTransition = false;
    RefreshGameplayFlow();
}

void AGameplayPlayerController::ReconcilePendingRequests()
{
    if (IsBagItemPending()) ReconcileBagRequest();
    // A co-op request is confirmed against the participant's own building, stock and reward.
    // 협동 요청은 참가자 본인의 건물·진열·보상에 반영됐는지로 확인합니다.
    const bool bPersonal = IsLocalController() && (HasAuthority() && RunState ? RunState->UsesPersonalTown() : GameplayState && GameplayState->GetViewState().bPersonalTown);
    const FGameplayViewState PersonalView = bPersonal ? GetCurrentViewState() : FGameplayViewState();
    const bool bLocalRun = !bPersonal && HasAuthority() && RunState;
    const FGameplayViewState* Viewed = bPersonal ? &PersonalView : GameplayState ? &GameplayState->GetViewState() : nullptr;
    const ERunPhase CurrentPhase = bPersonal ? PersonalView.Phase : GetViewedPhase();
    const FRunEncounterProgress* SaleProgress = bLocalRun ? &RunState->GetEncounterProgress() : Viewed ? &Viewed->EncounterProgress : nullptr;
    if (CurrentPhase != ERunPhase::Shop || !SaleProgress || (!PendingItemSaleEncounterId.IsNone() && SaleProgress->SelectedEncounterId != PendingItemSaleEncounterId))
    {
        ItemSaleMessage = FText::GetEmpty();
        bItemSalePending = false;
        PendingItemSaleRequestId.Invalidate();
        PendingItemSaleCharacterId.Invalidate();
        PendingItemSaleEncounterId = NAME_None;
        PendingItemSaleEquipmentRevision = INDEX_NONE;
        PendingItemSaleShopRevision = INDEX_NONE;
    }
    else if (bItemSalePending && PendingItemSaleEquipmentRevision != INDEX_NONE && PendingItemSaleShopRevision != INDEX_NONE)
    {
        // Unlock only after both the compacted inventory and confirmed gold/shop projection arrive.
        // 축소된 인벤토리와 확정 골드·상점 표시 뷰가 모두 도착한 뒤 다음 거래를 허용합니다.
        const TArray<FRunPartyMember>* Members = bLocalRun ? &RunState->GetPartyMembers() : Viewed ? &Viewed->PartyMembers : nullptr;
        const FRunPartyMember* Member = Members ? Members->FindByPredicate([this](const FRunPartyMember& Entry) { return Entry.CharacterId == PendingItemSaleCharacterId; }) : nullptr;
        const int32 ShopRevision = bLocalRun ? RunState->GetItemShopState().Revision : Viewed ? Viewed->ItemShopState.Revision : INDEX_NONE;
        if (Member && Member->Equipment.Revision >= PendingItemSaleEquipmentRevision && ShopRevision >= PendingItemSaleShopRevision)
        {
            bItemSalePending = false;
            PendingItemSaleEquipmentRevision = INDEX_NONE;
            PendingItemSaleShopRevision = INDEX_NONE;
        }
    }
    if (CurrentPhase != ERunPhase::Shop && CurrentPhase != ERunPhase::EncounterChoice)
    {
        EquipmentMessage = FText::GetEmpty();
        bEquipmentChangePending = false;
        PendingEquipmentCharacterId.Invalidate();
        PendingEquipmentRevision = INDEX_NONE;
    }
    else if (PendingEquipmentRevision != INDEX_NONE)
    {
        // Wait for the committed equipment projection as well as the request result.
        // 요청 결과와 함께 저장된 장비의 표시 뷰가 도착할 때까지 기다립니다.
        const TArray<FRunPartyMember>* Members = bLocalRun ? &RunState->GetPartyMembers() : Viewed ? &Viewed->PartyMembers : nullptr;
        const FRunPartyMember* Member = Members ? Members->FindByPredicate([this](const FRunPartyMember& Entry) { return Entry.CharacterId == PendingEquipmentCharacterId; }) : nullptr;
        if (Member && Member->Equipment.Revision >= PendingEquipmentRevision)
        {
            bEquipmentChangePending = false;
            PendingEquipmentRevision = INDEX_NONE;
        }
    }
    if (CurrentPhase != ERunPhase::Shop)
    {
        ShopPurchaseMessage = FText::GetEmpty();
        bShopPurchasePending = false;
        bPendingItemShop = false;
        bPendingService = false;
        PendingShopRevision = INDEX_NONE;
    }
    else if (PendingShopRevision != INDEX_NONE)
    {
        // Wait for the saved stock and buyer values of the requested shop before allowing another action.
        // 요청한 상점의 저장된 재고와 구매자 정보가 표시 뷰에 도착한 뒤 다음 행동을 허용합니다.
        int32 DisplayedShopRevision = INDEX_NONE;
        const FRunEncounterProgress* Progress = bLocalRun ? &RunState->GetEncounterProgress() : Viewed ? &Viewed->EncounterProgress : nullptr;
        const FRunEncounterOffer* Selected = Progress ? Progress->FindSelectedOffer() : nullptr;
        if (Progress && Progress->IsItemShop() == bPendingItemShop && (Selected && Selected->IsService()) == bPendingService)
        {
            if (bLocalRun)
            {
                DisplayedShopRevision = bPendingService
                    ? RunState->GetRecoveryState().Revision
                    : bPendingItemShop
                        ? RunState->GetItemShopState().Revision
                        : RunState->GetSkillShopState().Revision;
            }
            else if (Viewed)
            {
                DisplayedShopRevision = bPendingService
                    ? Viewed->RecoveryState.Revision
                    : bPendingItemShop
                        ? Viewed->ItemShopState.Revision
                        : Viewed->SkillShopState.Revision;
            }
        }
        if (DisplayedShopRevision >= PendingShopRevision)
        {
            bShopPurchasePending = false;
            PendingShopRevision = INDEX_NONE;
        }
    }
    if (CurrentPhase != ERunPhase::Result)
    {
        RewardSelectionMessage = FText::GetEmpty();
        PendingRewardCharacterId.Invalidate();
        PendingRewardNodeId = NAME_None;
        bRewardSelectionPending = false;
        bAwaitingRewardReplication = false;
    }
    else if (bAwaitingRewardReplication)
    {
        // Keep choices locked until the saved claim reaches the same local or replicated view as the gold balance.
        // 저장된 수령 상태가 골드 잔액과 같은 로컬 또는 복제 뷰에 도착할 때까지 선택을 잠급니다.
        const FRunGoldRewardState* Rewards = bLocalRun ? &RunState->GetGoldRewardState() : Viewed ? &Viewed->GoldRewardState : nullptr;
        if (Rewards
            && Rewards->NodeId == PendingRewardNodeId
            && Rewards->Claims.ContainsByPredicate([this](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == PendingRewardCharacterId && Claim.ChoiceIndex != INDEX_NONE; }))
        {
            bRewardSelectionPending = false;
            bAwaitingRewardReplication = false;
        }
    }
}

void AGameplayPlayerController::RefreshGameplayFlow()
{
    if (bPresentationEnding || bDeferringGameplayRefresh) return;
    ReconcilePendingRequests();
    if (IsLocalController() && GameplayRootWidget && GameplayState)
    {
        GameplayRootWidget->RefreshDevelopmentLobby(GameplayState->GetDevelopmentLobby());
        if (GameplayState->GetDevelopmentLobby()) GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->Connected();
    }
    if (!HasAuthority())
    {
        if (GameplayState && GameplayRootWidget)
        {
            const FGameplayViewState View = GetCurrentViewState();
            RefreshEncounterPresentation(View);
            GameplayRootWidget->RefreshFlowView(View, CanActInPersonalTown(View), false, bWorldEncounterPresentation, bEncounterPresentationTransition);
            if (View.Phase == ERunPhase::Combat && GameplayState->GetArena())
            {
                EnsureRoundCamera(GameplayState->GetArena());
            }
        }
        return;
    }
    if (!RunState)
    {
        return;
    }

    const bool bManagedInputAllowed = !RunState->IsManagedRun()
        || (RunState->HasManagedLease() && !RunState->IsManagedResumePending() && RunState->GetLocalCaller() == RunState->GetRunIdentity().HostAccountId);
    ACombatManager* Manager = nullptr;
    FText FlowMessage;

    if (EncounterManager)
    {
        Manager = EncounterManager->GetCombatManager();
        FlowMessage = EncounterManager->GetFlowMessage();
    }

    FGameplayViewState View = FGameplayViewState::FromRun(RunState, FlowMessage);
    if (IsLocalController()) ApplyPersonalTown(View);
    RefreshEncounterPresentation(View);
    const bool bInCombat = RunState->GetPhase() == ERunPhase::Combat && bManagedInputAllowed && Manager && Manager->IsCombatActive() && !bEncounterPresentationTransition;
    SetCombatContext(Manager, bInCombat);
    if (GameplayRootWidget) GameplayRootWidget->RefreshFlowView(View, CanIssueRunCommands() || CanActInPersonalTown(View), CanRetryGameplayRecovery(), bWorldEncounterPresentation, bEncounterPresentationTransition);

    // Active CommonUI screens own the input config; the controller keeps combat authorization.
    // 활성 CommonUI 화면이 입력 설정을 소유하고 컨트롤러는 전투 조작 허용 상태를 유지합니다.
    bShowMouseCursor = true;
}

void AGameplayPlayerController::TryBindGameplayState()
{
    AGameplayGameState* State = GetWorld()->GetGameState<AGameplayGameState>();
    if (!State)
    {
        return;
    }
    if (GameplayState != State)
    {
        if (GameplayState)
        {
            GameplayState->OnGameplayViewChanged.RemoveAll(this);
        }
        GameplayState = State;
        GameplayState->OnGameplayViewChanged.AddUObject(this, &AGameplayPlayerController::RefreshGameplayFlow);
    }
    GetWorldTimerManager().ClearTimer(BindStateTimer);
    RefreshGameplayFlow();
}
