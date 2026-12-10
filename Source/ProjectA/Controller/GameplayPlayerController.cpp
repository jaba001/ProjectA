#include "Controller/GameplayPlayerController.h"

#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Game/Town/TownBuilding.h"
#include "Game/Run/RunTownLayout.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Encounter/EncounterPrototypeStage.h"
#include "Game/Encounter/EncounterDungeonRoute.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/GameState/GameplayGameState.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunDungeonPlan.h"
#include "UI/Gameplay/GameplayRootWidget.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Game/Development/DevelopmentCoopLobby.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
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
    ResetEncounterPresentation();
    if (DungeonRoute.IsValid()) DungeonRoute->Destroy();
    if (PreparedDungeonRoute.IsValid()) PreparedDungeonRoute->Destroy();
    DungeonRoute.Reset();
    PreparedDungeonRoute.Reset();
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
    if (CanIssueRunCommands() && EncounterManager) EncounterManager->SelectRunEncounter(EncounterId);
}

void AGameplayPlayerController::RequestLeaveRunEncounter()
{
    if (!IsShopPurchasePending() && CanIssueRunCommands() && EncounterManager) EncounterManager->LeaveRunEncounter();
}

void AGameplayPlayerController::RequestSwitchTownShopCategory(FGameplayTag Category)
{
    if (!IsShopPurchasePending() && CanIssueRunCommands() && EncounterManager) EncounterManager->SwitchTownShopCategory(Category);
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
            ForceNetUpdate();
        }
    }
    RefreshGameplayFlow();
}

void AGameplayPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(AGameplayPlayerController, RunParticipantAccount, COND_OwnerOnly);
}

void AGameplayPlayerController::OnRep_RunParticipantAccount()
{
    RefreshGameplayFlow();
}

FGuid AGameplayPlayerController::GetShopBuyerCharacterId(const FGameplayViewState& View) const
{
    if (!IsLocalController() || View.Phase != ERunPhase::Shop || RunParticipantAccount.IsEmpty()) return FGuid();
    const FRunPartyMember* Member = View.PartyMembers.FindByPredicate([this, &View](const FRunPartyMember& Candidate) { return Candidate.OwnerAccountId == RunParticipantAccount && View.ShopBuyerCharacterIds.Contains(Candidate.CharacterId); });
    return Member ? Member->CharacterId : FGuid();
}

FGuid AGameplayPlayerController::GetInventoryCharacterId(const FGameplayViewState& View) const
{
    if (!IsLocalController() || RunParticipantAccount.IsEmpty()) return FGuid();
    // Inventory remains readable after death; shop eligibility is intentionally separate.
    // 사망 후에도 인벤토리는 조회할 수 있으며 상점 구매 가능 여부와 분리합니다.
    const FRunPartyMember* Member = View.PartyMembers.FindByPredicate([this](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.OwnerAccountId == RunParticipantAccount && Candidate.bPlayerControlled; });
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

void AGameplayPlayerController::RequestPurchaseShopOffer(FGuid CharacterId, FName OfferId, int32 ExpectedShopRevision)
{
    if (!IsLocalController() || IsShopPurchasePending() || bEncounterPresentationTransition || !CharacterId.IsValid() || OfferId.IsNone()) return;
    ShopPurchaseMessage = FText::GetEmpty();
    ItemSaleMessage = FText::GetEmpty();
    bShopPurchasePending = true;
    bPendingItemShop = HasAuthority() && RunState ? RunState->GetEncounterProgress().IsItemShop() : GameplayState && GameplayState->GetViewState().EncounterProgress.IsItemShop();
    const FRunEncounterOffer* Selected = HasAuthority() && RunState ? RunState->GetEncounterProgress().FindSelectedOffer() : GameplayState ? GameplayState->GetViewState().EncounterProgress.FindSelectedOffer() : nullptr;
    bPendingService = Selected && Selected->IsService();
    PendingShopRevision = INDEX_NONE;
    RefreshGameplayFlow();
    if (HasAuthority()) ExecuteShopPurchase(CharacterId, OfferId, ExpectedShopRevision);
    else ServerPurchaseShopOffer(CharacterId, OfferId, ExpectedShopRevision);
}

void AGameplayPlayerController::ServerPurchaseShopOffer_Implementation(FGuid CharacterId, FName OfferId, int32 ExpectedShopRevision)
{
    ExecuteShopPurchase(CharacterId, OfferId, ExpectedShopRevision);
}

void AGameplayPlayerController::ExecuteShopPurchase(FGuid CharacterId, FName OfferId, int32 ExpectedShopRevision)
{
    if (!HasAuthority()) return;
    const AGameplayGameState* State = GetWorld() ? GetWorld()->GetGameState<AGameplayGameState>() : nullptr;
    const ADevelopmentCoopLobby* Lobby = State ? State->GetDevelopmentLobby() : nullptr;
    if (Lobby && (!Lobby->HasStarted() || Lobby->GetMembers().ContainsByPredicate([](const FDevelopmentCoopMember& Member) { return !Member.bConnected; })))
    {
        ClientReceiveShopPurchaseResult(false, NSLOCTEXT("RunSkillShop", "DisconnectedBuyer", "협동 참가자의 연결 상태를 확인해 주세요."), INDEX_NONE);
        return;
    }
    FText Error = NSLOCTEXT("RunSkillShop", "UnboundBuyer", "현재 연결에 배정된 직접 조작 캐릭터만 구매할 수 있습니다.");
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    const URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const bool bItemShop = CurrentRun && CurrentRun->GetEncounterProgress().IsItemShop();
    const FRunEncounterOffer* Selected = CurrentRun ? CurrentRun->GetEncounterProgress().FindSelectedOffer() : nullptr;
    const bool bService = Selected && Selected->IsService();
    const FGameplayTag ServiceTag = bService ? Selected->GetResolvedTag() : FGameplayTag();
    FRunAccountId BuyerAccountId;
    bool bSucceeded = false;
    if (Mode && Mode->ResolveRunParticipant(this, BuyerAccountId))
    {
        AEncounterManager* Manager = Mode->GetEncounterManager();
        if (Manager) bSucceeded = Manager->PurchaseShopOffer(BuyerAccountId, CharacterId, OfferId, Error, ExpectedShopRevision);
    }
    if (bSucceeded)
    {
        if (bService)
        {
            const bool bPotion = CurrentRun && RunRecoveryRules::FindPotion(CurrentRun->GetRecoveryState(), OfferId) != nullptr;
            Error = bPotion ? NSLOCTEXT("RunPotion", "Purchased", "물약을 구매해 가방에 보관했습니다. 전투 밖에서 인벤토리의 물약 탭으로 사용하세요.") : ServiceTag.MatchesTag(FRunEncounterOffer::GetConsumableShopTag()) ? NSLOCTEXT("RunRecovery", "ConsumablePurchased", "회복 소모품 1개를 구매하고 진행을 저장했습니다.") : ServiceTag.MatchesTag(FRunEncounterOffer::GetRevivalTag()) ? NSLOCTEXT("RunRecovery", "RevivalPurchased", "캐릭터를 부활시키고 진행을 저장했습니다.") : NSLOCTEXT("RunRecovery", "Purchased", "회복 서비스를 구매하고 진행을 저장했습니다.");
        }
        else if (bItemShop) Error = OfferId == FRunItemShopState::GetRerollOfferId() ? NSLOCTEXT("RunItemShop", "Rerolled", "아이템 상점의 상품을 다시 추첨했습니다.") : NSLOCTEXT("RunItemShop", "PurchasedInlineInventory", "아이템을 가방에 보관했습니다. 왼쪽 장비 슬롯으로 드래그하여 장착하세요.");
        else if (OfferId == FRunSkillShopState::GetRerollOfferId()) Error = FText::Format(NSLOCTEXT("RunSkillShop", "RerolledCount", "스킬 상품 {0}개를 다시 추첨했습니다. 다음 리롤 비용이 1G 증가했습니다."), FText::AsNumber(CurrentRun->GetSkillShopState().Offers.Num()));
        else Error = OfferId == FRunSkillShopState::GetRecoveryOfferId() ? NSLOCTEXT("RunSkillShop", "Recovered", "HP를 회복했습니다.") : NSLOCTEXT("RunSkillShop", "Purchased", "스킬을 구매했습니다. 다음 전투부터 사용할 수 있습니다.");
    }
    const int32 ConfirmedShopRevision = bSucceeded && CurrentRun ? (bService ? CurrentRun->GetRecoveryState().Revision : bItemShop ? CurrentRun->GetItemShopState().Revision : CurrentRun->GetSkillShopState().Revision) : INDEX_NONE;
    ClientReceiveShopPurchaseResult(bSucceeded, Error, ConfirmedShopRevision);
}

void AGameplayPlayerController::ClientReceiveShopPurchaseResult_Implementation(bool bSucceeded, const FText& Message, int32 ConfirmedShopRevision)
{
    if (!bShopPurchasePending) return;
    PendingShopRevision = bSucceeded ? ConfirmedShopRevision : INDEX_NONE;
    bShopPurchasePending = PendingShopRevision != INDEX_NONE;
    ShopPurchaseMessage = Message;
    RefreshGameplayFlow();
}

bool AGameplayPlayerController::CanChangeEquipment(const FGameplayViewState& View, FGuid CharacterId) const
{
    if (!IsLocalController() || View.Phase != ERunPhase::Shop || RunParticipantAccount.IsEmpty() || IsShopPurchasePending() || bEncounterPresentationTransition || !View.EquipmentEditableCharacterIds.Contains(CharacterId)) return false;
    return View.PartyMembers.ContainsByPredicate([this, CharacterId](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == CharacterId && Member.OwnerAccountId == RunParticipantAccount; });
}

void AGameplayPlayerController::RequestChangeEquipment(const FRunEquipmentCommand& Command)
{
    if (!IsLocalController() || IsShopPurchasePending() || bEncounterPresentationTransition || !Command.CharacterId.IsValid() || Command.ItemIndex < 0) return;
    EquipmentMessage = FText::GetEmpty();
    ItemSaleMessage = FText::GetEmpty();
    PendingEquipmentCharacterId = Command.CharacterId;
    PendingEquipmentRevision = INDEX_NONE;
    bEquipmentChangePending = true;
    RefreshGameplayFlow();
    if (HasAuthority()) ExecuteEquipmentChange(Command);
    else ServerChangeEquipment(Command);
}

void AGameplayPlayerController::ServerChangeEquipment_Implementation(const FRunEquipmentCommand& Command)
{
    ExecuteEquipmentChange(Command);
}

void AGameplayPlayerController::ExecuteEquipmentChange(const FRunEquipmentCommand& Command)
{
    if (!HasAuthority()) return;
    const AGameplayGameState* State = GetWorld() ? GetWorld()->GetGameState<AGameplayGameState>() : nullptr;
    const ADevelopmentCoopLobby* Lobby = State ? State->GetDevelopmentLobby() : nullptr;
    if (Lobby && (!Lobby->HasStarted() || Lobby->GetMembers().ContainsByPredicate([](const FDevelopmentCoopMember& Member) { return !Member.bConnected; })))
    {
        ClientReceiveEquipmentResult(Command.CharacterId, false, NSLOCTEXT("RunEquipment", "Disconnected", "협동 참가자의 연결 상태를 확인해 주세요."), INDEX_NONE);
        return;
    }
    FText Error = NSLOCTEXT("RunEquipment", "UnboundOwner", "현재 연결에 배정된 캐릭터의 장비만 변경할 수 있습니다.");
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    FRunAccountId AccountId;
    bool bSucceeded = false;
    if (Mode && Mode->ResolveRunParticipant(this, AccountId))
    {
        if (AEncounterManager* Manager = Mode->GetEncounterManager()) bSucceeded = Manager->ChangeEquipment(AccountId, Command, Error);
    }
    const URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const FRunPartyMember* Member = CurrentRun ? CurrentRun->GetPartyMembers().FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; }) : nullptr;
    if (bSucceeded) Error = NSLOCTEXT("RunEquipment", "Changed", "장비 구성을 저장했습니다.");
    ClientReceiveEquipmentResult(Command.CharacterId, bSucceeded, Error, bSucceeded && Member ? Member->Equipment.Revision : INDEX_NONE);
}

void AGameplayPlayerController::ClientReceiveEquipmentResult_Implementation(FGuid CharacterId, bool bSucceeded, const FText& Message, int32 ConfirmedRevision)
{
    if (!bEquipmentChangePending || PendingEquipmentCharacterId != CharacterId) return;
    PendingEquipmentRevision = bSucceeded ? ConfirmedRevision : INDEX_NONE;
    bEquipmentChangePending = PendingEquipmentRevision != INDEX_NONE;
    EquipmentMessage = Message;
    RefreshGameplayFlow();
}

int32 AGameplayPlayerController::GetViewedRecoveryRevision() const
{
    if (HasAuthority() && RunState) return RunState->GetRecoveryState().Revision;
    return GameplayState ? GameplayState->GetViewState().RecoveryState.Revision : INDEX_NONE;
}

bool AGameplayPlayerController::IsPotionUsePending() const
{
    // A confirmed use stays pending until the replicated recovery revision reaches it.
    // 확정된 사용은 복제된 회복 revision이 따라올 때까지 대기 상태를 유지합니다.
    return bPotionPending && (PendingPotionRevision == INDEX_NONE || GetViewedRecoveryRevision() < PendingPotionRevision);
}

bool AGameplayPlayerController::CanUsePotions(const FGameplayViewState& View, FGuid CharacterId) const
{
    const bool bPhase = View.Phase == ERunPhase::Map || View.Phase == ERunPhase::EncounterChoice || View.Phase == ERunPhase::Shop;
    if (!IsLocalController() || !bPhase || !View.bTargetRun || View.RecoveryState.SchemaVersion != RunRecoveryRules::PotionSchemaVersion || RunParticipantAccount.IsEmpty() || IsShopPurchasePending() || bEncounterPresentationTransition) return false;
    return View.PartyMembers.ContainsByPredicate([this, CharacterId](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == CharacterId && Member.OwnerAccountId == RunParticipantAccount && Member.CurrentHP > 0.f; });
}

void AGameplayPlayerController::RequestUsePotion(FGuid CharacterId, FName PotionId)
{
    const FGameplayViewState View = HasAuthority() && RunState ? FGameplayViewState::FromRun(RunState, FText::GetEmpty()) : GameplayState ? GameplayState->GetViewState() : FGameplayViewState();
    if (!CanUsePotions(View, CharacterId) || PotionId.IsNone()) return;
    PotionMessage = FText::GetEmpty();
    bPotionPending = true;
    PendingPotionRevision = INDEX_NONE;
    const int32 ExpectedRevision = View.RecoveryState.Revision;
    RefreshGameplayFlow();
    if (HasAuthority()) ExecutePotionUse(CharacterId, PotionId, ExpectedRevision);
    else ServerUsePotion(CharacterId, PotionId, ExpectedRevision);
}

void AGameplayPlayerController::ServerUsePotion_Implementation(FGuid CharacterId, FName PotionId, int32 ExpectedRevision)
{
    ExecutePotionUse(CharacterId, PotionId, ExpectedRevision);
}

void AGameplayPlayerController::ExecutePotionUse(FGuid CharacterId, FName PotionId, int32 ExpectedRevision)
{
    if (!HasAuthority()) return;
    const AGameplayGameState* State = GetWorld() ? GetWorld()->GetGameState<AGameplayGameState>() : nullptr;
    const ADevelopmentCoopLobby* Lobby = State ? State->GetDevelopmentLobby() : nullptr;
    if (Lobby && (!Lobby->HasStarted() || Lobby->GetMembers().ContainsByPredicate([](const FDevelopmentCoopMember& Member) { return !Member.bConnected; })))
    {
        ClientReceivePotionResult(false, NSLOCTEXT("RunPotion", "Disconnected", "협동 참가자의 연결 상태를 확인해 주세요."), INDEX_NONE);
        return;
    }
    FText Error = NSLOCTEXT("RunPotion", "UnboundOwner", "현재 연결에 배정된 본인 캐릭터만 물약을 사용할 수 있습니다.");
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    FRunAccountId AccountId;
    bool bSucceeded = false;
    if (Mode && Mode->ResolveRunParticipant(this, AccountId))
    {
        if (AEncounterManager* Manager = Mode->GetEncounterManager()) bSucceeded = Manager->UsePotion(AccountId, CharacterId, PotionId, Error, ExpectedRevision);
    }
    const URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const FRunPotionDefinition* Potion = CurrentRun ? RunRecoveryRules::FindPotion(CurrentRun->GetRecoveryState(), PotionId) : nullptr;
    if (bSucceeded) Error = FText::Format(NSLOCTEXT("RunPotion", "Used", "{0}을(를) 사용했습니다."), Potion ? Potion->DisplayName : FText::FromName(PotionId));
    ClientReceivePotionResult(bSucceeded, Error, bSucceeded && CurrentRun ? CurrentRun->GetRecoveryState().Revision : INDEX_NONE);
}

void AGameplayPlayerController::ClientReceivePotionResult_Implementation(bool bSucceeded, const FText& Message, int32 ConfirmedRevision)
{
    if (!bPotionPending) return;
    PendingPotionRevision = bSucceeded ? ConfirmedRevision : INDEX_NONE;
    bPotionPending = bSucceeded && ConfirmedRevision != INDEX_NONE;
    PotionMessage = Message;
    RefreshGameplayFlow();
}

bool AGameplayPlayerController::CanSellInventoryItems(const FGameplayViewState& View, FGuid CharacterId) const
{
    return View.EncounterProgress.IsItemShop() && View.ShopBuyerCharacterIds.Contains(CharacterId) && CanChangeEquipment(View, CharacterId);
}

void AGameplayPlayerController::RequestSellInventoryItem(const FRunItemSaleCommand& Command)
{
    const FGameplayViewState View = HasAuthority() && RunState ? FGameplayViewState::FromRun(RunState, FText::GetEmpty()) : GameplayState ? GameplayState->GetViewState() : FGameplayViewState();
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
    RefreshGameplayFlow();
    if (HasAuthority()) ExecuteItemSale(RequestId, Command);
    else ServerSellInventoryItem(RequestId, Command);
}

void AGameplayPlayerController::ServerSellInventoryItem_Implementation(FGuid RequestId, const FRunItemSaleCommand& Command)
{
    ExecuteItemSale(RequestId, Command);
}

void AGameplayPlayerController::ExecuteItemSale(FGuid RequestId, const FRunItemSaleCommand& Command)
{
    if (!HasAuthority()) return;
    const AGameplayGameState* State = GetWorld() ? GetWorld()->GetGameState<AGameplayGameState>() : nullptr;
    const ADevelopmentCoopLobby* Lobby = State ? State->GetDevelopmentLobby() : nullptr;
    if (Lobby && (!Lobby->HasStarted() || Lobby->GetMembers().ContainsByPredicate([](const FDevelopmentCoopMember& Member) { return !Member.bConnected; })))
    {
        ClientReceiveItemSaleResult(RequestId, false, NSLOCTEXT("RunItemSale", "Disconnected", "협동 참가자의 연결 상태를 확인해 주세요."), INDEX_NONE, INDEX_NONE);
        return;
    }
    FText Error = NSLOCTEXT("RunItemSale", "UnboundOwner", "현재 연결에 배정된 본인 캐릭터의 아이템만 판매할 수 있습니다.");
    const AGameplayGameModeBase* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
    const URunStateSubsystem* CurrentRun = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const FRunPartyMember* BeforeMember = CurrentRun ? CurrentRun->GetPartyMembers().FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; }) : nullptr;
    const int32 PreviousGold = BeforeMember ? BeforeMember->Gold : 0;
    FRunAccountId AccountId;
    bool bSucceeded = false;
    if (RequestId.IsValid() && Mode && Mode->ResolveRunParticipant(this, AccountId))
    {
        if (AEncounterManager* Manager = Mode->GetEncounterManager()) bSucceeded = Manager->SellItem(AccountId, Command, Error);
    }
    const FRunPartyMember* Member = CurrentRun ? CurrentRun->GetPartyMembers().FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; }) : nullptr;
    if (bSucceeded && Member) Error = FText::Format(NSLOCTEXT("RunItemSale", "Sold", "아이템을 판매하여 {0}G를 받았습니다."), FText::AsNumber(Member->Gold - PreviousGold));
    ClientReceiveItemSaleResult(RequestId, bSucceeded, Error, bSucceeded && Member ? Member->Equipment.Revision : INDEX_NONE, bSucceeded && CurrentRun ? CurrentRun->GetItemShopState().Revision : INDEX_NONE);
}

void AGameplayPlayerController::ClientReceiveItemSaleResult_Implementation(FGuid RequestId, bool bSucceeded, const FText& Message, int32 ConfirmedEquipmentRevision, int32 ConfirmedShopRevision)
{
    if (!bItemSalePending || PendingItemSaleRequestId != RequestId) return;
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
    RefreshGameplayFlow();
    if (HasAuthority()) ExecuteGoldRewardSelection(CharacterId, ExpectedNodeId, ChoiceIndex);
    else ServerSelectGoldReward(CharacterId, ExpectedNodeId, ChoiceIndex);
}

void AGameplayPlayerController::ServerSelectGoldReward_Implementation(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex)
{
    ExecuteGoldRewardSelection(CharacterId, ExpectedNodeId, ChoiceIndex);
}

void AGameplayPlayerController::ExecuteGoldRewardSelection(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex)
{
    if (!HasAuthority()) return;
    const AGameplayGameState* State = GetWorld() ? GetWorld()->GetGameState<AGameplayGameState>() : nullptr;
    const ADevelopmentCoopLobby* Lobby = State ? State->GetDevelopmentLobby() : nullptr;
    if (Lobby && (!Lobby->HasStarted() || Lobby->GetMembers().ContainsByPredicate([](const FDevelopmentCoopMember& Member) { return !Member.bConnected; })))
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
    const ERunPhase Phase = HasAuthority() && RunState ? RunState->GetPhase() : GameplayState ? GameplayState->GetViewState().Phase : ERunPhase::None;
    return !bPresentationEnding && !bEncounterPresentationTransition && Phase == ERunPhase::Combat;
}

void AGameplayPlayerController::ResetEncounterPresentation()
{
    GetWorldTimerManager().ClearTimer(EncounterPresentationTimer);
    if ((bEncounterExitTransition || bCombatEntryTransition) && PlayerCameraManager) PlayerCameraManager->StopCameraFade();
    ++PresentationGeneration;
    if (PresentedStage.IsValid()) PresentedStage->StopPresentation();
    if (DungeonRoute.IsValid())
    {
        DungeonRoute->OnTravelFinished.RemoveAll(this);
        DungeonRoute->ResetAtJunction();
    }
    PresentedStage.Reset();
    PresentationViewTarget.Reset();
    bWorldEncounterPresentation = false;
    bEncounterPresentationTransition = false;
    bEncounterExitTransition = false;
    bNeedsLoopEntrance = false;
    bCombatEntryTransition = false;
    bCombatTravelFinished = false;
    bCombatEntryFading = false;
}

bool AGameplayPlayerController::PrepareDungeonRoutes(const FGameplayViewState& View)
{
    const FRunDungeonState& Plan = View.DungeonState;
    const int32 Index = RunDungeonPlan::FindVisit(Plan, View.EncounterProgress);
    if (Plan.SchemaVersion != 0 && (Plan.SchemaVersion != 1 || !Plan.Visits.IsValidIndex(Index))) return false;
    if (CachedDungeonSeed != Plan.Seed || CachedDungeonVersion != Plan.SchemaVersion)
    {
        PreparedDungeonVisitIndex = INDEX_NONE;
        CachedDungeonSeed = Plan.Seed;
        CachedDungeonVersion = Plan.SchemaVersion;
    }

    // Keep only the current and next physical sections; the complete route remains serialized values.
    // 전체 경로는 직렬화된 값으로 유지하고 현재 구간과 다음 구간만 실제 공간으로 보관합니다.
    if (Index != INDEX_NONE && PreparedDungeonVisitIndex == Index && PreparedDungeonRoute.IsValid())
    {
        Swap(DungeonRoute, PreparedDungeonRoute);
        PreparedDungeonVisitIndex = INDEX_NONE;
    }
    const auto SpawnRoute = [this](float X)
    {
        FActorSpawnParameters Parameters;
        Parameters.Owner = this;
        Parameters.ObjectFlags |= RF_Transient;
        AEncounterDungeonRoute* Route = GetWorld()->SpawnActor<AEncounterDungeonRoute>(AEncounterDungeonRoute::StaticClass(), FVector(X, 0.f, -6000.f), FRotator::ZeroRotator, Parameters);
        if (Route) Route->SetPresentationVisible(false);
        return Route;
    };
    if (!DungeonRoute.IsValid()) DungeonRoute = SpawnRoute(PreparedDungeonRoute.IsValid() && FMath::IsNearlyZero(PreparedDungeonRoute->GetActorLocation().X) ? 16000.f : 0.f);
    const int32 Variant = Plan.Visits.IsValidIndex(Index) ? Plan.Visits[Index].LayoutVariant : 0;
    if (!DungeonRoute.IsValid() || !DungeonRoute->ConfigureLayout(Variant)) return false;
    DungeonRoute->SetPresentationVisible(true);

    const int32 NextIndex = Index == INDEX_NONE ? INDEX_NONE : Index + 1;
    if (Plan.Visits.IsValidIndex(NextIndex))
    {
        if (!PreparedDungeonRoute.IsValid()) PreparedDungeonRoute = SpawnRoute(FMath::IsNearlyZero(DungeonRoute->GetActorLocation().X) ? 16000.f : 0.f);
        if (PreparedDungeonRoute.IsValid())
        {
            PreparedDungeonRoute->SetPresentationVisible(false);
            if (PreparedDungeonVisitIndex != NextIndex)
            {
                PreparedDungeonRoute->ResetAtJunction();
                PreparedDungeonVisitIndex = PreparedDungeonRoute->ConfigureLayout(Plan.Visits[NextIndex].LayoutVariant) ? NextIndex : INDEX_NONE;
            }
        }
    }
    else
    {
        if (PreparedDungeonRoute.IsValid()) PreparedDungeonRoute->Destroy();
        PreparedDungeonRoute.Reset();
        PreparedDungeonVisitIndex = INDEX_NONE;
    }
    return true;
}

void AGameplayPlayerController::RefreshEncounterPresentation(const FGameplayViewState& View)
{
    if (!IsLocalController() || bPresentationEnding) return;
    const FRunEncounterProgress& Progress = View.EncounterProgress;
    if (bCombatEntryTransition)
    {
        if ((View.Phase == ERunPhase::Preparing || View.Phase == ERunPhase::Combat) && View.FlowMessage.IsEmpty() && DungeonRoute.IsValid() && PresentedCompletedCount == Progress.AfterCompletedNodeCount)
        {
            PresentationPhase = View.Phase;
            if (bCombatTravelFinished) TryRevealCombat(PresentationGeneration);
            return;
        }
        ResetEncounterPresentation();
    }
    if (Progress.IsTownVisit())
    {
        RefreshTownPresentation(View);
        return;
    }
    const bool bWalkToCombat = (View.Phase == ERunPhase::Preparing || View.Phase == ERunPhase::Combat) && PresentationPhase == ERunPhase::Map && View.FlowMessage.IsEmpty() && View.CombatEntranceDirection >= 0 && View.CombatEntranceDirection < 3 && bWorldEncounterPresentation && DungeonRoute.IsValid() && PresentationViewTarget == DungeonRoute && PresentedDungeonSeed == View.DungeonState.Seed && PresentedDungeonVersion == View.DungeonState.SchemaVersion;
    if (bWalkToCombat)
    {
        ResetEncounterPresentation();
        DungeonRoute->SetPresentationVisible(true);
        if (DungeonRoute->StartCombatTravel(View.CombatEntranceDirection))
        {
            PresentationPhase = View.Phase;
            bCombatEntryTransition = true;
            bEncounterPresentationTransition = true;
            bWorldEncounterPresentation = true;
            PresentationViewTarget = DungeonRoute.Get();
            DungeonRoute->OnTravelFinished.AddUObject(this, &AGameplayPlayerController::FinishCombatTravel, PresentationGeneration);
            SetViewTargetWithBlend(DungeonRoute.Get(), 0.f);
            return;
        }
    }
    TArray<FName> OfferIds;
    for (const FRunEncounterOffer& Offer : Progress.Offers) OfferIds.Add(Offer.EncounterId);
    const bool bWalkFromJunction = View.Phase == ERunPhase::Shop && PresentationPhase == ERunPhase::EncounterChoice && PresentationViewTarget == DungeonRoute && DungeonRoute.IsValid() && PresentedCompletedCount == Progress.AfterCompletedNodeCount && PresentedVisitIndex == Progress.VisitIndex && PresentedOfferIds == OfferIds && PresentedDungeonSeed == View.DungeonState.Seed && PresentedDungeonVersion == View.DungeonState.SchemaVersion;
    const bool bSameVisit = PresentationPhase == View.Phase && PresentedEncounterId == Progress.SelectedEncounterId && PresentedCompletedCount == Progress.AfterCompletedNodeCount && PresentedVisitIndex == Progress.VisitIndex && PresentedOfferIds == OfferIds && PresentedDungeonSeed == View.DungeonState.Seed && PresentedDungeonVersion == View.DungeonState.SchemaVersion;
    if (bEncounterExitTransition)
    {
        if (bSameVisit && DungeonRoute.IsValid() && PresentedStage.IsValid()) return;
        ResetEncounterPresentation();
    }
    if (!bSameVisit)
    {
        // Animate departure only after authoritative state leaves this shop; never delay the durable command.
        // 권위 상태가 상점을 떠난 뒤에만 퇴장을 연출하며 저장 명령을 지연하지 않습니다.
        const bool bLeaveRoom = PresentationPhase == ERunPhase::Shop && (View.Phase == ERunPhase::Map || View.Phase == ERunPhase::EncounterChoice) && bWorldEncounterPresentation && PresentedStage.IsValid() && DungeonRoute.IsValid() && DungeonRoute->GetPresentedStage() == PresentedStage.Get() && PresentedDungeonSeed == View.DungeonState.Seed && PresentedDungeonVersion == View.DungeonState.SchemaVersion;
        if (bLeaveRoom && DungeonRoute->StartExitTravel())
        {
            GetWorldTimerManager().ClearTimer(EncounterPresentationTimer);
            ++PresentationGeneration;
            DungeonRoute->OnTravelFinished.RemoveAll(this);
            DungeonRoute->OnTravelFinished.AddUObject(this, &AGameplayPlayerController::FadeEncounterExit, PresentationGeneration);
            PresentedStage->StopPresentation();
            PresentationViewTarget = DungeonRoute.Get();
            bEncounterExitTransition = true;
            bEncounterPresentationTransition = true;
            SetViewTargetWithBlend(DungeonRoute.Get(), 0.f);
        }
        else ResetEncounterPresentation();
        PresentationPhase = View.Phase;
        PresentedEncounterId = Progress.SelectedEncounterId;
        PresentedCompletedCount = Progress.AfterCompletedNodeCount;
        PresentedVisitIndex = Progress.VisitIndex;
        PresentedOfferIds = MoveTemp(OfferIds);
        PresentedDungeonSeed = View.DungeonState.Seed;
        PresentedDungeonVersion = View.DungeonState.SchemaVersion;
        if (bEncounterExitTransition) return;
    }
    if (View.Phase != ERunPhase::Shop && View.Phase != ERunPhase::Map && View.Phase != ERunPhase::EncounterChoice)
    {
        if (DungeonRoute.IsValid()) DungeonRoute->SetPresentationVisible(false);
        if (PreparedDungeonRoute.IsValid()) PreparedDungeonRoute->SetPresentationVisible(false);
        return;
    }
    if (PresentationViewTarget.IsValid()) return;
    if (bWorldEncounterPresentation) ResetEncounterPresentation();
    // The authored marker identifies the unified map; its aerial camera is replaced locally.
    // 제작된 마커로 통합 맵을 식별하고 공중 카메라를 로컬 던전 연출로 대체합니다.
    AActor* OverviewMarker = nullptr;
    for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TEXT("GameplayEncounterOverview")) && (!OverviewMarker || It->GetPathName() < OverviewMarker->GetPathName())) OverviewMarker = *It;
    }
    const bool bDungeonReady = OverviewMarker && PrepareDungeonRoutes(View);
    AActor* ViewTarget = nullptr;
    if (View.Phase == ERunPhase::Shop)
    {
        const FRunEncounterOffer* Offer = Progress.FindSelectedOffer();
        AEncounterPrototypeStage* SelectedStage = nullptr;
        if (Offer)
        {
            for (TActorIterator<AEncounterPrototypeStage> It(GetWorld()); It; ++It)
            {
                AEncounterPrototypeStage* Candidate = *It;
                if (Candidate->GetOwner() && Candidate->GetOwner()->IsA<AEncounterDungeonRoute>()) continue;
                if (!Candidate->MatchesOffer(*Offer)) continue;
                if (!SelectedStage || Candidate->Priority > SelectedStage->Priority || (Candidate->Priority == SelectedStage->Priority && Candidate->GetPathName() < SelectedStage->GetPathName())) SelectedStage = Candidate;
            }
        }
        if (SelectedStage && Offer)
        {
            const int32 Direction = Progress.Offers.IndexOfByPredicate([&Progress](const FRunEncounterOffer& Entry) { return Entry.EncounterId == Progress.SelectedEncounterId; });
            if (bDungeonReady && Direction >= 0 && Direction < 3)
            {
                if (AEncounterPrototypeStage* DungeonStage = DungeonRoute->ConfigureStage(SelectedStage, Direction, *Offer))
                {
                    PresentedStage = DungeonStage;
                    PresentationViewTarget = DungeonStage;
                    bWorldEncounterPresentation = true;
                    if (bWalkFromJunction)
                    {
                        // Move only after the server commits the selected offer, never on the button request.
                        // 버튼 요청 시점이 아니라 서버가 후보 선택을 확정한 뒤에만 이동합니다.
                        bEncounterPresentationTransition = true;
                        SetViewTargetWithBlend(DungeonRoute.Get(), 0.f);
                        DungeonRoute->OnTravelFinished.AddUObject(this, &AGameplayPlayerController::FinishEncounterPresentation, PresentationGeneration);
                        if (DungeonRoute->StartTravel(Direction)) return;
                        DungeonRoute->OnTravelFinished.RemoveAll(this);
                    }
                    // Continue and late replication open directly at the saved encounter's arrival point.
                    // 이어하기와 늦게 수신한 복제 상태는 저장된 인카운터 도착점에서 시작합니다.
                    DungeonRoute->FinishAtStage();
                    FinishEncounterPresentation(PresentationGeneration);
                    if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.3f, FLinearColor::Black, false, false);
                    return;
                }
            }
            SelectedStage->SetEncounterOffer(*Offer);
            PresentedStage = SelectedStage;
            ViewTarget = SelectedStage;
        }
    }
    else
    {
        const bool bLoopEntrance = bNeedsLoopEntrance;
        bNeedsLoopEntrance = false;
        if (bDungeonReady)
        {
            DungeonRoute->ResetAtJunction();
            PresentationViewTarget = DungeonRoute.Get();
            bWorldEncounterPresentation = true;
            SetViewTargetWithBlend(DungeonRoute.Get(), 0.f);
            if (bLoopEntrance)
            {
                bEncounterPresentationTransition = true;
                DungeonRoute->OnTravelFinished.AddUObject(this, &AGameplayPlayerController::FinishEncounterPresentation, PresentationGeneration);
                if (DungeonRoute->StartLoopEntrance())
                {
                    if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.18f, FLinearColor::Black, false, false);
                    return;
                }
                DungeonRoute->OnTravelFinished.RemoveAll(this);
                bEncounterPresentationTransition = false;
            }
            if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.3f, FLinearColor::Black, false, false);
            return;
        }
        ViewTarget = OverviewMarker;
    }
    // Missing stages keep legacy maps and their existing full-screen encounter layout usable.
    // 무대가 없는 기존 맵에서는 원래 전체 화면 인카운터 구성을 그대로 사용합니다.
    if (!ViewTarget) return;
    PresentationViewTarget = ViewTarget;
    bWorldEncounterPresentation = true;
    bEncounterPresentationTransition = GetViewTarget() != ViewTarget;
    if (!bEncounterPresentationTransition)
    {
        if (PresentedStage.IsValid()) PresentedStage->StartPresentation();
        return;
    }
    SetViewTargetWithBlend(ViewTarget, 0.65f, VTBlend_Cubic);
    GetWorldTimerManager().SetTimer(EncounterPresentationTimer, FTimerDelegate::CreateUObject(this, &AGameplayPlayerController::FinishEncounterPresentation, PresentationGeneration), 0.65f, false);
}

ATownBuilding* AGameplayPlayerController::FindTownBuilding(FGameplayTag TownTag, int32 SlotIndex) const
{
    ATownBuilding* Found = nullptr;
    for (TActorIterator<ATownBuilding> It(GetWorld()); It; ++It)
    {
        if (It->GetSlotIndex() == SlotIndex && It->BelongsToTown(TownTag) && (!Found || It->GetPathName() < Found->GetPathName())) Found = *It;
    }
    return Found;
}

AActor* AGameplayPlayerController::FindTownOverview(FGameplayTag TownTag) const
{
    // Overview cameras carry "TownOverview" plus their theme tag name; an untagged one is the basic town's.
    // 전경 카메라는 "TownOverview"와 테마 태그 이름을 가지며 테마가 없으면 기본 마을 카메라입니다.
    AActor* Found = nullptr;
    for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("TownOverview"))) continue;
        const bool bThemed = It->Tags.ContainsByPredicate([](const FName& Tag) { return Tag.ToString().StartsWith(TEXT("Town.Theme.")); });
        const bool bMatches = bThemed ? It->ActorHasTag(TownTag.GetTagName()) : TownTag == RunTownLayout::GetBasicTownTag();
        if (bMatches && (!Found || It->GetPathName() < Found->GetPathName())) Found = *It;
    }
    return Found;
}

void AGameplayPlayerController::RefreshTownPresentation(const FGameplayViewState& View)
{
    const FRunEncounterProgress& Progress = View.EncounterProgress;
    if (PresentedStage.IsValid() || DungeonRoute.IsValid()) ResetEncounterPresentation();
    if (View.Phase != ERunPhase::EncounterChoice && View.Phase != ERunPhase::Shop && View.Phase != ERunPhase::Map)
    {
        // Combat owns the camera through the arena; the next town visit blends in again.
        // 전투는 전투장이 카메라를 맡고 다음 마을 방문에서 다시 블렌드합니다.
        if (bWorldEncounterPresentation) ResetEncounterPresentation();
        PresentationPhase = View.Phase;
        return;
    }
    // A selected building frames its entrance; the overview and departure use the authored town camera.
    // 선택한 건물은 입구를 비추고 전경과 출발은 제작된 마을 카메라를 사용합니다.
    AActor* Target = nullptr;
    if (View.Phase == ERunPhase::Shop)
    {
        const int32 SlotIndex = Progress.Offers.IndexOfByPredicate([&Progress](const FRunEncounterOffer& Offer) { return Offer.EncounterId == Progress.SelectedEncounterId; });
        Target = FindTownBuilding(Progress.TownTag, SlotIndex);
    }
    if (!Target) Target = FindTownOverview(Progress.TownTag);
    PresentationPhase = View.Phase;
    PresentedEncounterId = Progress.SelectedEncounterId;
    PresentedCompletedCount = Progress.AfterCompletedNodeCount;
    PresentedVisitIndex = Progress.VisitIndex;
    if (!Target)
    {
        // Levels without a town keep the full-screen encounter layout.
        // 마을이 없는 레벨은 전체 화면 인카운터 구성을 유지합니다.
        if (bWorldEncounterPresentation) ResetEncounterPresentation();
        return;
    }
    if (PresentationViewTarget == Target) return;
    GetWorldTimerManager().ClearTimer(EncounterPresentationTimer);
    ++PresentationGeneration;
    PresentationViewTarget = Target;
    bWorldEncounterPresentation = true;
    bEncounterPresentationTransition = GetViewTarget() != Target;
    if (!bEncounterPresentationTransition) return;
    SetViewTargetWithBlend(Target, 0.5f, VTBlend_Cubic);
    GetWorldTimerManager().SetTimer(EncounterPresentationTimer, FTimerDelegate::CreateUObject(this, &AGameplayPlayerController::FinishEncounterPresentation, PresentationGeneration), 0.5f, false);
}

bool AGameplayPlayerController::SelectTownBuildingAtScreen(const FVector2D& ScreenPosition)
{
    const FGameplayViewState View = HasAuthority() && RunState ? FGameplayViewState::FromRun(RunState, FText::GetEmpty()) : GameplayState ? GameplayState->GetViewState() : FGameplayViewState();
    if (!View.EncounterProgress.IsTownVisit() || View.Phase != ERunPhase::EncounterChoice || bEncounterPresentationTransition) return false;
    FVector Origin;
    FVector Direction;
    if (!DeprojectScreenPositionToWorld(ScreenPosition.X, ScreenPosition.Y, Origin, Direction)) return false;
    const FVector End = Origin + Direction * 200000.f;
    const ATownBuilding* Nearest = nullptr;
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
    if (!Nearest || !View.EncounterProgress.Offers.IsValidIndex(Nearest->GetSlotIndex())) return false;
    RequestSelectRunEncounter(View.EncounterProgress.Offers[Nearest->GetSlotIndex()].EncounterId);
    return true;
}

void AGameplayPlayerController::FadeEncounterExit(uint32 Generation)
{
    if (!IsLocalController() || bPresentationEnding || !bEncounterExitTransition || Generation != PresentationGeneration) return;
    if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(0.f, 1.f, 0.18f, FLinearColor::Black, false, true);
    GetWorldTimerManager().SetTimer(EncounterPresentationTimer, FTimerDelegate::CreateUObject(this, &AGameplayPlayerController::FinishEncounterExit, Generation), 0.18f, false);
}

void AGameplayPlayerController::FinishEncounterExit(uint32 Generation)
{
    if (!IsLocalController() || bPresentationEnding || !bEncounterExitTransition || Generation != PresentationGeneration) return;
    // Swap cached sections behind the closed fade and resume from the latest authoritative view.
    // 페이드가 닫힌 상태에서 캐시 구간을 교환하고 최신 권위 뷰에서 표시를 재개합니다.
    ResetEncounterPresentation();
    bNeedsLoopEntrance = true;
    RefreshGameplayFlow();
}

void AGameplayPlayerController::FinishEncounterPresentation(uint32 Generation)
{
    if (!IsLocalController() || bPresentationEnding || Generation != PresentationGeneration) return;
    const FGameplayViewState View = HasAuthority() && RunState ? FGameplayViewState::FromRun(RunState, FText::GetEmpty()) : GameplayState ? GameplayState->GetViewState() : FGameplayViewState();
    const FRunEncounterProgress& Progress = View.EncounterProgress;
    if (View.Phase != PresentationPhase || Progress.SelectedEncounterId != PresentedEncounterId || Progress.AfterCompletedNodeCount != PresentedCompletedCount || Progress.VisitIndex != PresentedVisitIndex || !PresentationViewTarget.IsValid())
    {
        ResetEncounterPresentation();
        RefreshGameplayFlow();
        return;
    }
    // Complete the local blend before exposing buttons, independently of purchase and save revisions.
    // 구매 및 저장 revision과 별개로 로컬 카메라 이동을 끝낸 뒤 버튼을 표시합니다.
    SetViewTargetWithBlend(PresentationViewTarget.Get(), 0.f);
    if (PresentedStage.IsValid()) PresentedStage->StartPresentation();
    bEncounterPresentationTransition = false;
    RefreshGameplayFlow();
}

void AGameplayPlayerController::FinishCombatTravel(uint32 Generation)
{
    if (bPresentationEnding || !bCombatEntryTransition || Generation != PresentationGeneration) return;
    bCombatTravelFinished = true;
    TryRevealCombat(Generation);
}

void AGameplayPlayerController::TryRevealCombat(uint32 Generation)
{
    if (bPresentationEnding || !bCombatEntryTransition || bCombatEntryFading || !bCombatTravelFinished || Generation != PresentationGeneration) return;
    const ERunPhase Phase = HasAuthority() && RunState ? RunState->GetPhase() : GameplayState ? GameplayState->GetViewState().Phase : ERunPhase::None;
    if (Phase != ERunPhase::Preparing && Phase != ERunPhase::Combat)
    {
        ResetEncounterPresentation();
        RefreshGameplayFlow();
        return;
    }
    const ACombatRoundCoordinator* EntryRound = GetRoundCoordinator();
    const bool bReady = Phase == ERunPhase::Combat && IsValid(EntryRound) && IsValid(EntryRound->GetArena()) && !EntryRound->GetView().Units.IsEmpty() && !EntryRound->GetView().Units.ContainsByPredicate([](const FCombatRoundUnitView& Unit) { return !IsValid(Unit.Unit) || !Unit.Unit->HasActorBegunPlay(); });
    if (!bReady)
    {
        GetWorldTimerManager().SetTimer(EncounterPresentationTimer, FTimerDelegate::CreateUObject(this, &AGameplayPlayerController::TryRevealCombat, Generation), 0.05f, false);
        return;
    }
    // Hold the final door until both travel and the local replicated combat actors are ready.
    // 이동과 로컬 복제 전투 액터가 모두 준비될 때까지 마지막 문 앞을 유지합니다.
    bCombatEntryFading = true;
    if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(0.f, 1.f, 0.18f, FLinearColor::Black, false, true);
    GetWorldTimerManager().SetTimer(EncounterPresentationTimer, FTimerDelegate::CreateUObject(this, &AGameplayPlayerController::RevealCombat, Generation), 0.18f, false);
}

void AGameplayPlayerController::RevealCombat(uint32 Generation)
{
    if (bPresentationEnding || !bCombatEntryTransition || Generation != PresentationGeneration) return;
    const ACombatRoundCoordinator* EntryRound = GetRoundCoordinator();
    ACombatArena* Arena = IsValid(EntryRound) ? EntryRound->GetArena() : nullptr;
    ResetEncounterPresentation();
    RefreshGameplayFlow();
    if (IsValid(Arena) && CanActivateRoundCamera()) EnsureRoundCamera(Arena);
    if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.3f, FLinearColor::Black, false, false);
}

void AGameplayPlayerController::RefreshGameplayFlow()
{
    if (bPresentationEnding) return;
    const ERunPhase CurrentPhase = HasAuthority() && RunState ? RunState->GetPhase() : GameplayState ? GameplayState->GetViewState().Phase : ERunPhase::None;
    const FRunEncounterProgress* SaleProgress = HasAuthority() && RunState ? &RunState->GetEncounterProgress() : GameplayState ? &GameplayState->GetViewState().EncounterProgress : nullptr;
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
        const TArray<FRunPartyMember>* Members = HasAuthority() && RunState ? &RunState->GetPartyMembers() : GameplayState ? &GameplayState->GetViewState().PartyMembers : nullptr;
        const FRunPartyMember* Member = Members ? Members->FindByPredicate([this](const FRunPartyMember& Entry) { return Entry.CharacterId == PendingItemSaleCharacterId; }) : nullptr;
        const int32 ShopRevision = HasAuthority() && RunState ? RunState->GetItemShopState().Revision : GameplayState ? GameplayState->GetViewState().ItemShopState.Revision : INDEX_NONE;
        if (Member && Member->Equipment.Revision >= PendingItemSaleEquipmentRevision && ShopRevision >= PendingItemSaleShopRevision)
        {
            bItemSalePending = false;
            PendingItemSaleEquipmentRevision = INDEX_NONE;
            PendingItemSaleShopRevision = INDEX_NONE;
        }
    }
    if (CurrentPhase != ERunPhase::Shop)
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
        const TArray<FRunPartyMember>* Members = HasAuthority() && RunState ? &RunState->GetPartyMembers() : GameplayState ? &GameplayState->GetViewState().PartyMembers : nullptr;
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
        const FRunEncounterProgress* Progress = HasAuthority() && RunState ? &RunState->GetEncounterProgress() : GameplayState ? &GameplayState->GetViewState().EncounterProgress : nullptr;
        const FRunEncounterOffer* Selected = Progress ? Progress->FindSelectedOffer() : nullptr;
        if (Progress && Progress->IsItemShop() == bPendingItemShop && (Selected && Selected->IsService()) == bPendingService)
        {
            if (HasAuthority() && RunState) DisplayedShopRevision = bPendingService ? RunState->GetRecoveryState().Revision : bPendingItemShop ? RunState->GetItemShopState().Revision : RunState->GetSkillShopState().Revision;
            else if (GameplayState) DisplayedShopRevision = bPendingService ? GameplayState->GetViewState().RecoveryState.Revision : bPendingItemShop ? GameplayState->GetViewState().ItemShopState.Revision : GameplayState->GetViewState().SkillShopState.Revision;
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
        const FRunGoldRewardState* Rewards = HasAuthority() && RunState ? &RunState->GetGoldRewardState() : GameplayState ? &GameplayState->GetViewState().GoldRewardState : nullptr;
        if (Rewards && Rewards->NodeId == PendingRewardNodeId && Rewards->Claims.ContainsByPredicate([this](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == PendingRewardCharacterId && Claim.ChoiceIndex != INDEX_NONE; }))
        {
            bRewardSelectionPending = false;
            bAwaitingRewardReplication = false;
        }
    }
    if (IsLocalController() && GameplayRootWidget && GameplayState)
    {
        GameplayRootWidget->RefreshDevelopmentLobby(GameplayState->GetDevelopmentLobby());
        if (GameplayState->GetDevelopmentLobby()) GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->Connected();
    }
    if (!HasAuthority())
    {
        if (GameplayState && GameplayRootWidget)
        {
            const FGameplayViewState& View = GameplayState->GetViewState();
            RefreshEncounterPresentation(View);
            GameplayRootWidget->RefreshFlowView(View, false, false, bWorldEncounterPresentation, bEncounterPresentationTransition);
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

    const bool bManagedInputAllowed = !RunState->IsManagedRun() || (RunState->HasManagedLease() && !RunState->IsManagedResumePending() && RunState->GetLocalCaller() == RunState->GetRunIdentity().HostAccountId);
    ACombatManager* Manager = nullptr;
    FText FlowMessage;

    if (EncounterManager)
    {
        Manager = EncounterManager->GetCombatManager();
        FlowMessage = EncounterManager->GetFlowMessage();
    }

    const FGameplayViewState View = FGameplayViewState::FromRun(RunState, FlowMessage);
    RefreshEncounterPresentation(View);
    const bool bInCombat = RunState->GetPhase() == ERunPhase::Combat && bManagedInputAllowed && Manager && Manager->IsCombatActive() && !bEncounterPresentationTransition;
    SetCombatContext(Manager, bInCombat);
    if (GameplayRootWidget) GameplayRootWidget->RefreshFlowView(View, CanIssueRunCommands(), CanRetryGameplayRecovery(), bWorldEncounterPresentation, bEncounterPresentationTransition);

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
