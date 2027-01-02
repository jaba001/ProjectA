#include "Game/GameModes/GameplayGameModeBase.h"
#include "ProjectA.h"
#include "Combat/CombatManager.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "Controller/GameplayPlayerController.h"
#include "DataAsset/EncounterDefinitionDataAsset.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/GameState/GameplayGameState.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Engine/GameInstance.h"
#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Game/Development/DevelopmentCoopLobby.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Game/Online/SteamDevelopmentSubsystem.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#if WITH_EDITOR
#include "Combat/Round/CombatRoundTypes.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunWeaponActives.h"
#include "NiagaraSystem.h"
#endif

#if WITH_EDITOR
namespace
{
    // Issue deferred Niagara compilation while travelling to the first town. The real encounter checks the final gear again.
    // 첫 마을 이동 중 지연된 나이아가라 컴파일을 시작합니다. 실제 전투 준비에서 최종 장비를 다시 확인합니다.
    TSharedPtr<FStreamableHandle> PrimeFirstBattleEffects(const URunStateSubsystem& Run)
    {
        if (!Run.GetCompletedNodes().IsEmpty()
            || !Run.IsPveQuestAvailable()
            || Run.GetTargetRunState().Groups.IsEmpty()) return nullptr;

        TArray<FSoftObjectPath> Skills;
        for (const FRunPartyMember& Member : Run.GetPartyMembers())
        {
            if (!Member.bCreated || Member.CurrentHP == 0.f) continue;
            for (const FSoftObjectPath& Skill : Member.Skills) Skills.AddUnique(Skill);
            for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
            {
                if (Member.Items.IsValidIndex(Slot.ItemIndex)) RunWeaponActives::CollectPresentationAssets(Member.Items[Slot.ItemIndex].Tags, Skills);
            }
        }
        const FRunTargetState& Target = Run.GetTargetRunState();
        const auto CollectMonsterSkills = [&Skills](const TArray<FRunMonsterDefinition>& Roster)
        {
            for (const FRunMonsterDefinition& Monster : Roster)
            {
                for (const FSoftObjectPath& Path : Monster.SkillPaths()) Skills.AddUnique(Path);
            }
        };
        if (Target.LevelDesign.QuestVersion != 0)
        {
            TArray<FRunPveDifficultyOffer> Offers;
            FText OfferError;
            if (!RunPveDifficulty::BuildOffers(Target, 0, Offers, OfferError)) return nullptr;
            for (const FRunPveDifficultyOffer& Offer : Offers) CollectMonsterSkills(Offer.EnemyRoster);
        }
        else CollectMonsterSkills(Target.Groups[0].EnemyRoster);
        TArray<FSoftObjectPath> Effects;
        for (const FSoftObjectPath& Path : Skills)
        {
            const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
            FCombatRoundSkill Resolved;
            FText Error;
            if (!Skill || !Skill->ResolveRoundSkill(Resolved, Error)) continue;
            if (!Resolved.Vfx.Niagara.IsNull()) Effects.AddUnique(Resolved.Vfx.Niagara.ToSoftObjectPath());
            if (!Resolved.ImpactVfx.Niagara.IsNull()) Effects.AddUnique(Resolved.ImpactVfx.Niagara.ToSoftObjectPath());
        }
        if (Effects.IsEmpty()) return nullptr;
        TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestSyncLoad(Effects);
        if (!Handle) return nullptr;
        TArray<UObject*> Loaded;
        Handle->GetLoadedAssets(Loaded);
        for (UObject* Asset : Loaded)
        {
            UNiagaraSystem* System = Cast<UNiagaraSystem>(Asset);
            if (IsValid(System) && System->HasOutstandingCompilationRequests(true)) System->PollForCompilationComplete();
        }
        return Handle;
    }
}
#endif

AGameplayGameModeBase::AGameplayGameModeBase()
{
    DefaultPawnClass = nullptr;
    HUDClass = nullptr;
    PlayerControllerClass = AGameplayPlayerController::StaticClass();
    GameStateClass = AGameplayGameState::StaticClass();
    CombatManagerClass = ACombatManager::StaticClass();
    EncounterManagerClass = AEncounterManager::StaticClass();
}

void AGameplayGameModeBase::InitializeHUDForPlayer_Implementation(APlayerController* NewPlayer)
{
    // CommonUI does not require an AHUD; retain engine initialization for explicitly configured HUD classes.
    // CommonUI는 AHUD가 필요하지 않으며 명시적으로 지정한 HUD 클래스는 엔진 기본 초기화를 유지합니다.
    if (NewPlayer && HUDClass)
    {
        Super::InitializeHUDForPlayer_Implementation(NewPlayer);
    }
}

void AGameplayGameModeBase::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    if (!UGameplayStatics::HasOption(Options, TEXT("ProjectADevCoop"))) return;
    DevelopmentCoopCapacity = UGameplayStatics::GetIntOption(Options, TEXT("ProjectADevCoop"), 0);
    if (!UDevelopmentCoopSubsystem::IsAvailable() || DevelopmentCoopCapacity < 2 || DevelopmentCoopCapacity > 4)
    {
        // InitGame errors are ignored by the engine; report the rejected room and continue as an ordinary listen level.
        // 엔진은 InitGame 오류를 무시하므로 거부된 방을 경고로 알리고 일반 listen 레벨로 진행합니다.
        UE_LOG(LogProjectA, Warning, TEXT("Development co-op requires a non-Shipping build and 2-4 participants; requested %d. / 개발 협동은 비Shipping 빌드와 2~4명이 필요합니다. 요청값 %d."), DevelopmentCoopCapacity, DevelopmentCoopCapacity);
        DevelopmentCoopCapacity = 0;
    }
    bSteamCoop = DevelopmentCoopCapacity > 0 && UGameplayStatics::HasOption(Options, TEXT("ProjectASteamCoop"));
}

void AGameplayGameModeBase::InitGameState()
{
    Super::InitGameState();
    if (DevelopmentCoopCapacity == 0) return;
    FRunAccountId SteamHost;
    if (bSteamCoop)
    {
        // Without a verified Steam host the room stays closed instead of becoming an unauthenticated one.
        // 확인된 Steam 방장이 없으면 미인증 방으로 바꾸지 않고 방을 닫아 둡니다.
        USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>();
        if (!Steam || !Steam->GetLocalAccount(SteamHost)) return;
        Steam->OnAuthenticationChanged.AddUObject(this, &AGameplayGameModeBase::QueueSteamRefresh);
    }
    DevelopmentLobby = GetWorld()->SpawnActor<ADevelopmentCoopLobby>();
    if (DevelopmentLobby)
    {
        DevelopmentLobby->InitializeLobby(DevelopmentCoopCapacity, SteamHost);
        if (AGameplayGameState* State = GetGameState<AGameplayGameState>()) State->SetDevelopmentLobby(DevelopmentLobby);
    }
}

void AGameplayGameModeBase::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (UGameplayStatics::HasOption(Options, TEXT("ProjectADevClient")) && DevelopmentCoopCapacity == 0) ErrorMessage = TEXT("The destination is not a development co-op room.");
    if (DevelopmentCoopCapacity > 0
        && (!DevelopmentLobby || !DevelopmentLobby->CanAdmit())) ErrorMessage = TEXT("참가 가능한 자리가 없습니다.");
    if (DevelopmentLobby && DevelopmentLobby->IsManagedRoom() != UGameplayStatics::HasOption(Options, TEXT("ProjectAManagedClient")))
    {
        ErrorMessage = TEXT("같은 종류의 개발용 협동 방에 참가해 주세요.");
    }
    if (!bSteamCoop || !ErrorMessage.IsEmpty()) return;
    USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>();
    const FUniqueNetIdPtr UserId = UniqueId.GetUniqueNetId();
    if (!Steam || !UserId || !Steam->CanAdmit(Address, *UserId)) ErrorMessage = TEXT("방장의 Steam 친구만 참가할 수 있습니다.");
    else if (!DevelopmentLobby->CanAdmitSteam(USteamDevelopmentSubsystem::MakeAccount(UserId->ToString()))) ErrorMessage = TEXT("이미 시작한 방에는 연결이 끊긴 원래 참가자만 돌아올 수 있습니다.");
    // A rejected connection never reaches Logout, so drop its verdict here.
    // 거절된 연결은 Logout에 도달하지 않으므로 여기서 인증 판정을 지웁니다.
    if (!ErrorMessage.IsEmpty() && Steam && UserId) Steam->ForgetAuthentication(*UserId);
}

void AGameplayGameModeBase::BeginPlay()
{
    Super::BeginPlay();
    if (bSteamCoop && !DevelopmentLobby)
    {
        UE_LOG(LogProjectA, Warning, TEXT("Steam co-op town opened without a ready Steam session; returning to the main menu. / 준비된 Steam 세션 없이 협동 마을이 열려 메인 메뉴로 돌아갑니다."));
        if (USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>()) Steam->Leave();
        return;
    }
#if WITH_EDITOR
    if (FApp::CanEverRender()
        && GetWorld()->WorldType == EWorldType::Game
        && GetNetMode() == NM_Standalone
        && GetGameInstance())
    {
        if (URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>())
        {
            FirstBattleEffects = PrimeFirstBattleEffects(*Run);
            if (FirstBattleEffects)
            {
                Run->OnRunStateChanged.AddWeakLambda(this, [this, Run]()
                {
                    if (Run->GetPhase() != ERunPhase::Combat && Run->GetCompletedNodes().IsEmpty()) return;
                    FirstBattleEffects.Reset();
                    Run->OnRunStateChanged.RemoveAll(this);
                });
            }
        }
    }
#endif
    if (HasAuthority())
    {
        // Wait for placed grids and the player controller to complete BeginPlay.
        // 배치된 그리드와 플레이어 컨트롤러의 BeginPlay 완료를 기다립니다.
        InitializeTimer = GetWorldTimerManager().SetTimerForNextTick(this, &AGameplayGameModeBase::InitializeGameplay);
    }
}

void AGameplayGameModeBase::InitializeGameplay()
{
    if (DevelopmentLobby) GetGameInstance()->GetSubsystem<URunStateSubsystem>()->ResetDevelopmentRun();
    FName SnapshotSlot;
    const bool bUseSnapshot = UPartySnapshotLibrary::ParseOpponentSnapshotOverride(FCommandLine::Get(), SnapshotSlot);
    if (bUseSnapshot && UPartySnapshotLibrary::GetSaveSlotName(SnapshotSlot).IsEmpty())
    {
        UE_LOG(LogProjectA, Error, TEXT("[Gameplay] Invalid ProjectAOpponentSnapshot slot. Use 1-64 ASCII letters, digits or underscores. / 상대 Snapshot 슬롯에는 영문, 숫자, 밑줄로 이루어진 1~64자 식별자가 필요합니다."));
        return;
    }
    // Target Runs build their PvP opponent from the frozen catalog, so the developer override is not used there.
    // 목표 Run은 고정된 카탈로그로 PvP 상대를 만들므로 개발용 지정 슬롯이 적용되지 않습니다.
    if (bUseSnapshot && GetGameInstance()->GetSubsystem<URunStateSubsystem>()->IsTargetRun())
    {
        UE_LOG(LogProjectA, Warning, TEXT("[Gameplay] ProjectAOpponentSnapshot is ignored in target Runs; launch with -ProjectAPrototypeRun to use it. / 목표 Run에서는 ProjectAOpponentSnapshot이 무시됩니다. 사용하려면 -ProjectAPrototypeRun으로 실행하세요."));
    }
    ACombatArena* Arena = nullptr;
    for (TActorIterator<ACombatArena> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(ArenaTag))
        {
            Arena = *It;
            break;
        }
        if (!Arena)
        {
            Arena = *It;
        }
    }
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ACombatManager* Combat = GetWorld()->SpawnActor<ACombatManager>(CombatManagerClass, FVector::ZeroVector, FRotator::ZeroRotator, Params);
    EncounterManager = GetWorld()->SpawnActor<AEncounterManager>(EncounterManagerClass, FVector::ZeroVector, FRotator::ZeroRotator, Params);
    if (!EncounterManager)
    {
        UE_LOG(LogProjectA, Error, TEXT("[Gameplay] EncounterManagerClass is missing or could not spawn."));
        return;
    }
    TMap<FName, TObjectPtr<UEncounterDefinitionDataAsset>> RuntimeDefinitions = EncounterDefinitions;
    if (bUseSnapshot)
    {
        // Use a runtime definition so local experiments never mutate the authored PvE assets.
        // 로컬 검증이 작성된 PvE 에셋을 수정하지 않도록 런타임 정의를 사용합니다.
        UEncounterDefinitionDataAsset* SnapshotDefinition = NewObject<UEncounterDefinitionDataAsset>(this);
        SnapshotDefinition->OpponentSnapshotSlot = SnapshotSlot;
        SnapshotDefinition->SnapshotCatalog = LocalOpponentCatalog;
        for (TPair<FName, TObjectPtr<UEncounterDefinitionDataAsset>>& Entry : RuntimeDefinitions)
        {
            Entry.Value = SnapshotDefinition;
        }
    }
    EncounterManager->InitializeEncounter(Arena, Combat, PartyDefinition, RuntimeDefinitions);
    if (AGameplayGameState* State = GetGameState<AGameplayGameState>())
    {
        State->InitializeServerView(EncounterManager, Arena);
    }
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        if (AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(It->Get()))
        {
            Controller->InitializeGameplay(EncounterManager);
        }
    }
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (Run->IsManagedRun())
    {
        // The trusted development caller owns this local server; never claim an account from a UI field.
        // 신뢰된 개발 호출자가 이 로컬 서버를 소유하며 UI 입력으로 계정을 주장하지 않습니다.
        for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            APartyPlayerController* Controller = Cast<APartyPlayerController>(It->Get());
            if (Controller && Controller->IsLocalController())
            {
                AssignRunParticipant(Controller, Run->GetLocalCaller());
            }
        }
        FText Error;
        if (DevelopmentLobby && DevelopmentLobby->IsManagedRoom()) DevelopmentLobby->RefreshManagedWait();
        else if (!EncounterManager->ResumeManagedGameplay(Error))
        {
            UE_LOG(LogProjectA, Warning, TEXT("[Gameplay] Managed Run is waiting for resume: %s"), *Error.ToString());
        }
    }
    else if (GetNetMode() == NM_Standalone && Run->HasCombatCheckpoint())
    {
        FText Error;
        if (!EncounterManager->RestoreSavedCombat(Run->GetRunIdentity().HostAccountId, Error))
        {
            UE_LOG(LogProjectA, Error, TEXT("[Gameplay] Combat checkpoint restore failed: %s"), *Error.ToString());
        }
    }
}

void AGameplayGameModeBase::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    if (DevelopmentLobby && DevelopmentLobby->HasStarted() && !NewPlayer->IsLocalController())
    {
        // The new connection receives no character until it returns the original owner's private seat key.
        // 원래 소유자의 전용 키를 확인할 때까지 새 연결에는 캐릭터를 배정하지 않습니다.
        AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(NewPlayer);
        if (!Controller || !DevelopmentLobby->CanAdmit())
        {
            if (GameSession) GameSession->KickPlayer(NewPlayer, FText::FromString(TEXT("재접속할 수 있는 자리가 없습니다.")));
            return;
        }
        if (bSteamCoop)
        {
            AwaitSteamAccount(Controller);
            return;
        }
        Controller->ClientRequestTownReconnect(GetGameInstance()->GetSubsystem<URunStateSubsystem>()->GetRunIdentity().RunId);
        FTimerHandle Handshake;
        GetWorldTimerManager().SetTimer(Handshake, FTimerDelegate::CreateWeakLambda(this, [this, Pending = TWeakObjectPtr<AGameplayPlayerController>(Controller)]()
        {
            if (Pending.IsValid()
                && !FindParticipantAccount(Pending.Get())
                && GameSession) GameSession->KickPlayer(Pending.Get(), FText::FromString(TEXT("재접속 정보를 확인할 수 없습니다.")));
        }), 15.f, false);
        return;
    }
    if (DevelopmentCoopCapacity > 0 && (!DevelopmentLobby || !DevelopmentLobby->AddParticipant(Cast<AGameplayPlayerController>(NewPlayer))))
    {
        if (GameSession) GameSession->KickPlayer(NewPlayer, NSLOCTEXT("GameplayGameModeBaseText", "M_DB0C5DE6", "개발용 방이 가득 찼거나 이미 시작되었습니다."));
        return;
    }
    if (bSteamCoop && !NewPlayer->IsLocalController()) AwaitSteamAccount(Cast<AGameplayPlayerController>(NewPlayer));
    if (EncounterManager)
    {
        if (AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(NewPlayer))
        {
            Controller->InitializeGameplay(EncounterManager);
        }
    }
}

// The Steam verdict can arrive before or after login, so check both moments and drop a connection that never gets one.
// Steam 판정은 로그인 전후 어느 때나 올 수 있어 두 시점 모두 확인하고, 끝내 판정이 없는 연결은 내보냅니다.
void AGameplayGameModeBase::AwaitSteamAccount(AGameplayPlayerController* Controller)
{
    QueueSteamRefresh();
    FTimerHandle Deadline;
    GetWorldTimerManager().SetTimer(Deadline, FTimerDelegate::CreateWeakLambda(this, [this, Pending = TWeakObjectPtr<AGameplayPlayerController>(Controller)]()
    {
        if (Pending.IsValid()
            && DevelopmentLobby
            && !DevelopmentLobby->HasSteamAccount(Pending.Get())
            && GameSession) GameSession->KickPlayer(Pending.Get(), FText::FromString(TEXT("Steam 계정을 확인하지 못했습니다.")));
    }), 15.f, false);
}

void AGameplayGameModeBase::QueueSteamRefresh()
{
    GetWorldTimerManager().SetTimerForNextTick(this, &AGameplayGameModeBase::RefreshSteamAccounts);
}

void AGameplayGameModeBase::RefreshSteamAccounts()
{
    const USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>();
    if (!Steam || !DevelopmentLobby) return;
    TArray<AGameplayPlayerController*> Waiting;
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(It->Get());
        if (Controller && !Controller->IsLocalController() && !DevelopmentLobby->HasSteamAccount(Controller)) Waiting.Add(Controller);
    }
    for (AGameplayPlayerController* Controller : Waiting)
    {
        FRunAccountId Account;
        if (!Steam->ResolveAuthenticatedAccount(Controller, Account)) continue;
        if (!DevelopmentLobby->AcceptSteamAccount(Controller, Account))
        {
            if (GameSession) GameSession->KickPlayer(Controller, FText::FromString(TEXT("이 방의 자리와 Steam 계정이 일치하지 않습니다.")));
        }
        else if (DevelopmentLobby->HasStarted() && EncounterManager) Controller->InitializeGameplay(EncounterManager);
    }
}

void AGameplayGameModeBase::CompleteTownReconnect(AGameplayPlayerController* Controller, FGuid Key)
{
    if (!DevelopmentLobby
        || !IsValid(Controller)
        || Controller->IsLocalController()
        || FindParticipantAccount(Controller)) return;
    if (DevelopmentLobby->RejoinTown(Controller, Key))
    {
        if (DevelopmentLobby->HasStarted())
        {
            if (EncounterManager) Controller->InitializeGameplay(EncounterManager);
            DevelopmentLobby->RefreshManagedWait();
        }
        return;
    }
    const TCHAR* Reason = DevelopmentLobby->IsManagedRoom() ? TEXT("기존 참가자의 개발 프로필과 선택한 파티 저장을 확인해 주세요.") : TEXT("같은 실행 창의 원래 참가자만 재접속할 수 있습니다.");
    if (GameSession) GameSession->KickPlayer(Controller, FText::FromString(Reason));
}

bool AGameplayGameModeBase::HandleTownInterruption(APartyPlayerController* Controller, int32 ConvertOrdinal, FText& OutError)
{
    FRunAccountId Host;
    if (!IsValid(Controller)
        || !Controller->IsLocalController()
        || !ResolveRunParticipant(Controller, Host)) return false;
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (Host != Run->GetRunIdentity().HostAccountId) return false;
    if (ConvertOrdinal == 0) return Run->ResumeTown(Host);
    const FRunParticipantData* Target = Run->GetRunIdentity().OriginalParticipants.FindByPredicate([ConvertOrdinal](const FRunParticipantData& Entry) { return Entry.JoinOrdinal == ConvertOrdinal; });
    OutError = FText::FromString(TEXT("연결이 끊긴 참가자만 AI로 전환할 수 있습니다."));
    if (!Target || FindParticipantController(Target->AccountId)) return false;
    return Run->ConvertMissingToAI(Host, Target->AccountId, OutError);
}

APartyPlayerController* AGameplayGameModeBase::FindParticipantController(const FRunAccountId& AccountId) const
{
    for (const TPair<TWeakObjectPtr<APartyPlayerController>, FRunAccountId>& Entry : RunParticipants)
    {
        if (Entry.Key.IsValid() && Entry.Value == AccountId)
        {
            return Entry.Key.Get();
        }
    }
    return nullptr;
}

const FRunAccountId* AGameplayGameModeBase::FindParticipantAccount(const APartyPlayerController* Controller) const
{
    return RunParticipants.Find(TWeakObjectPtr<APartyPlayerController>(const_cast<APartyPlayerController*>(Controller)));
}

bool AGameplayGameModeBase::HasHostManagedLease(const URunStateSubsystem& Run)
{
    return Run.HasManagedLease() && Run.GetLocalCaller() == Run.GetRunIdentity().HostAccountId;
}

bool AGameplayGameModeBase::AssignRunParticipant(APartyPlayerController* Controller, const FRunAccountId& AccountId)
{
    if (!HasAuthority() || !IsValid(Controller) || Controller->GetWorld() != GetWorld() || !GetGameInstance())
    {
        return false;
    }
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (!URunIdentityLibrary::IsOriginalParticipant(Run->GetRunIdentity(), AccountId))
    {
        return false;
    }
    if (Run->HasParticipationRoster() && !Run->GetParticipation().HumanParticipants.Contains(AccountId)) return false;
    if (Run->IsManagedRun())
    {
        // Managed runs accept only current human participants assigned by the leased host; the local controller must be that host and remote controllers cannot claim the host account.
        // 관리 Run은 lease를 가진 Host가 배정한 현재 인간 참가자만 받으며, 로컬 컨트롤러는 그 Host여야 하고 원격 컨트롤러는 Host 계정을 주장할 수 없습니다.
        const bool bControllerMatchesRole = Controller->IsLocalController() ? AccountId == Run->GetLocalCaller() : AccountId != Run->GetRunIdentity().HostAccountId;
        if (!HasHostManagedLease(*Run)
            || !Run->GetParticipation().HumanParticipants.Contains(AccountId)
            || !bControllerMatchesRole)
        {
            return false;
        }
    }
    const TWeakObjectPtr<APartyPlayerController> Key(Controller);
    if (const FRunAccountId* Existing = RunParticipants.Find(Key))
    {
        return *Existing == AccountId;
    }
    for (auto It = RunParticipants.CreateIterator(); It; ++It)
    {
        if (!It.Key().IsValid())
        {
            It.RemoveCurrent();
        }
        else if (It.Value() == AccountId)
        {
            return false;
        }
    }
    RunParticipants.Add(Key, AccountId);
    // Results have no streamed town to acknowledge. Wait only for the original participant's validated assignment.
    // 결과 화면은 마을 로딩 확인이 필요 없으므로 원래 참가자 배정을 검증하면 즉시 복귀시킵니다.
    if (Run->GetPhase() == ERunPhase::Result) Run->ConfirmTownReturn(AccountId);
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        if (AGameplayPlayerController* GameplayController = Cast<AGameplayPlayerController>(It->Get()))
        {
            GameplayController->RefreshRunFlowPermissions();
        }
    }
    return true;
}

bool AGameplayGameModeBase::ResolveRunParticipant(const APartyPlayerController* Controller, FRunAccountId& OutAccountId) const
{
    OutAccountId = FRunAccountId();
    if (!HasAuthority()
        || !IsValid(Controller)
        || !Controller->HasAuthority()
        || Controller->GetWorld() != GetWorld()
        || !GetGameInstance())
    {
        return false;
    }
    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (!Run) return false;
    const FRunIdentityData& Identity = Run->GetRunIdentity();
    if (GetNetMode() == NM_Standalone
        && !Run->IsManagedRun()
        && Controller->IsLocalController()
        && Identity.Origin == ERunIdentityOrigin::LocalDevelopment
        && Identity.OriginalParticipants.Num() == 1)
    {
        OutAccountId = Identity.OriginalParticipants[0].AccountId;
        return URunIdentityLibrary::IsOriginalParticipant(Identity, OutAccountId);
    }
    const FRunAccountId* AccountId = FindParticipantAccount(Controller);
    if (!AccountId
        || !URunIdentityLibrary::IsOriginalParticipant(Identity, *AccountId)
        || (Run->HasParticipationRoster() && !Run->GetParticipation().HumanParticipants.Contains(*AccountId)))
    {
        return false;
    }
    OutAccountId = *AccountId;
    return true;
}

bool AGameplayGameModeBase::CanControlRunFlow(const APartyPlayerController* Controller, bool bAllowResumePending) const
{
    if (DevelopmentCoopCapacity > 0
        && (!DevelopmentLobby || !DevelopmentLobby->IsRunPlayable()))
    {
        return false;
    }
    if (!HasAuthority()
        || !IsValid(Controller)
        || Controller->GetWorld() != GetWorld()
        || !Controller->HasAuthority()
        || !Controller->IsLocalController()
        || !GetGameInstance())
    {
        return false;
    }
    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (!Run
        || Run->IsTownPaused()
        || !Run->GetRunIdentity().RunId.IsValid()
        || !URunIdentityLibrary::IsOriginalParticipant(Run->GetRunIdentity(), Run->GetRunIdentity().HostAccountId))
    {
        return false;
    }
    if (Run->IsManagedRun())
    {
        FText Error;
        if ((!bAllowResumePending && Run->IsManagedResumePending()) || !ValidateManagedRunConnections(Error))
        {
            return false;
        }
    }
    else if (GetNetMode() != NM_ListenServer)
    {
        return false;
    }
    const FRunAccountId* AccountId = FindParticipantAccount(Controller);
    return AccountId && *AccountId == Run->GetRunIdentity().HostAccountId;
}

bool AGameplayGameModeBase::ApplyCombatParticipantBindings(UCombatActionAuthority* Authority)
{
    if (!HasAuthority() || !Authority)
    {
        return false;
    }
    const FRunIdentityData& Identity = Authority->GetRunIdentity();
    const URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    if (Run && Run->IsManagedRun())
    {
        FText Error;
        if (!ValidateManagedRunConnections(Error) || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&Identity, &Run->GetRunIdentity(), 0))
        {
            return false;
        }
        for (const FRunAccountId& Human : Run->GetParticipation().HumanParticipants)
        {
            for (const TPair<TWeakObjectPtr<APartyPlayerController>, FRunAccountId>& Entry : RunParticipants)
            {
                if (Entry.Key.IsValid() && Entry.Value == Human && !Authority->BindParticipant(Entry.Key.Get(), Human))
                {
                    return false;
                }
            }
        }
        return true;
    }
    if (Identity.Origin == ERunIdentityOrigin::LegacyOffline || Identity.OriginalParticipants.Num() < 2 || Identity.OriginalParticipants.Num() > 4)
    {
        return false;
    }
    for (const FRunParticipantData& Participant : Identity.OriginalParticipants)
    {
        if (Run
            && Run->HasParticipationRoster()
            && !Run->GetParticipation().HumanParticipants.Contains(Participant.AccountId)) continue;
        APartyPlayerController* Match = FindParticipantController(Participant.AccountId);
        if (!Match || !Authority->BindParticipant(Match, Participant.AccountId))
        {
            return false;
        }
    }
    return true;
}

bool AGameplayGameModeBase::ValidateManagedRunConnections(FText& OutError) const
{
    const URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    OutError = NSLOCTEXT("GameplayGameModeBaseText", "M_7BC4E208", "관리 Run을 실행할 현재 Host의 유효한 로컬 권한이 필요합니다.");
    if (!HasAuthority()
        || !Run
        || !Run->IsManagedRun()
        || !HasHostManagedLease(*Run)
        || Run->GetRunIdentity().Origin != ERunIdentityOrigin::LocalDevelopment
        || (GetNetMode() != NM_Standalone && GetNetMode() != NM_ListenServer))
    {
        return false;
    }
    if (!URunParticipationLibrary::Validate(Run->GetParticipation(), Run->GetRunIdentity(), Run->GetPartyMembers(), OutError))
    {
        return false;
    }
    if (GetNetMode() == NM_Standalone && (Run->GetParticipation().HumanParticipants.Num() != 1 || Run->GetParticipation().HumanParticipants[0] != Run->GetLocalCaller()))
    {
        OutError = NSLOCTEXT("GameplayGameModeBaseText", "M_79884691", "싱글 재개에는 현재 Host 한 명만 인간 참가자로 남아 있어야 합니다.");
        return false;
    }
    for (const FRunAccountId& Human : Run->GetParticipation().HumanParticipants)
    {
        APartyPlayerController* Match = FindParticipantController(Human);
        if (!Match
            && !Run->IsTownPaused()
            && Run->IsTownStayOpen()
            && Run->GetMissingTownAccounts().Contains(Human)) continue;
        if (!Match || Match->GetWorld() != GetWorld() || Match->IsLocalController() != (Human == Run->GetRunIdentity().HostAccountId))
        {
            OutError = NSLOCTEXT("GameplayGameModeBaseText", "M_90647623", "현재 인간 참가자 모두의 서버 연결 배정이 필요합니다. 불참자는 자동으로 AI 전환되지 않습니다.");
            return false;
        }
    }
    OutError = FText::GetEmpty();
    return true;
}

void AGameplayGameModeBase::Logout(AController* Exiting)
{
    APartyPlayerController* Participant = Cast<APartyPlayerController>(Exiting);
    if (Participant && RunParticipants.Contains(Participant))
    {
        URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
        const FRunAccountId Account = RunParticipants.FindChecked(Participant);
        RunParticipants.Remove(Participant);
        if (Run && Run->SuspendTownFor(Account))
        {
            if (AGameplayGameState* State = GetGameState<AGameplayGameState>()) State->SetTownClock(Run->IsTownStayOpen(), false, Run->GetTownSecondsLeft());
        }
        // A lost original participant pauses combat without changing the host or assigning AI.
        // 원래 참가자의 연결이 끊기면 Host 변경이나 AI 배정 없이 전투를 멈춥니다.
        else if (IsValid(EncounterManager))
        {
            EncounterManager->SuspendForDisconnectedParticipant();
        }
    }
    if (DevelopmentLobby) DevelopmentLobby->RemoveParticipant(Cast<AGameplayPlayerController>(Exiting));
    if (bSteamCoop && Exiting && Exiting->PlayerState)
    {
        // The next connection of this account must earn a fresh verdict.
        // 같은 계정의 다음 연결은 새 인증 판정을 받아야 합니다.
        USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>();
        const FUniqueNetIdPtr UserId = Exiting->PlayerState->GetUniqueId().GetUniqueNetId();
        if (Steam && UserId) Steam->ForgetAuthentication(*UserId);
    }
    Super::Logout(Exiting);
}

void AGameplayGameModeBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(InitializeTimer);
    if (USteamDevelopmentSubsystem* Steam = bSteamCoop && GetGameInstance() ? GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>() : nullptr) Steam->OnAuthenticationChanged.RemoveAll(this);
    URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
#if WITH_EDITOR
    if (Run) Run->OnRunStateChanged.RemoveAll(this);
    FirstBattleEffects.Reset();
#endif
    if (Run && Run->IsManagedRun())
    {
        // Stop actors and callbacks before releasing the execution lease retained by the GameInstance.
        // GameInstance가 보유한 실행 lease를 반환하기 전에 액터와 콜백을 중단합니다.
        if (IsValid(EncounterManager))
        {
            EncounterManager->ShutdownGameplay();
        }
        Run->CloseManagedRun();
    }
    Super::EndPlay(EndPlayReason);
}
