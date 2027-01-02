#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TodoReviewWindowPlacement.h"
#include "Combat/CombatManager.h"
#include "Controller/GameplayPlayerController.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Game/Development/DevelopmentCoopLobby.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/Online/SteamDevelopmentSubsystem.h"
#include "Game/Run/RunStateSubsystem.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    // Steam itself is not running here, so the test hands the lobby the account a verified connection would receive.
    // 이 테스트는 Steam을 쓰지 않으므로 인증된 연결이 받을 계정을 로비에 직접 전달합니다.
    bool CheckSteamLobby(FAutomationTestBase* Test, AGameplayPlayerController* Host, AGameplayPlayerController* Guest)
    {
        UWorld* World = Host->GetWorld();
        AGameplayGameModeBase* Mode = World->GetAuthGameMode<AGameplayGameModeBase>();
        URunStateSubsystem* Run = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
        const FRunAccountId HostAccount = USteamDevelopmentSubsystem::MakeAccount(TEXT("76561197960265729"));
        const FRunAccountId GuestAccount = USteamDevelopmentSubsystem::MakeAccount(TEXT("76561197960265730"));
        const FRunAccountId Stranger = USteamDevelopmentSubsystem::MakeAccount(TEXT("76561197960265731"));
        ADevelopmentCoopLobby* Lobby = World->SpawnActor<ADevelopmentCoopLobby>();
        Lobby->InitializeLobby(2, HostAccount);
        Test->TestTrue(TEXT("개발 프로필 방이 아닌 Steam 방"), Lobby->IsSteamRoom() && !Lobby->IsManagedRoom());
        if (!Test->TestTrue(TEXT("방장과 친구가 자리를 받음"), Lobby->AddParticipant(Host) && Lobby->AddParticipant(Guest))) return false;
        Lobby->SetReady(Host, true);
        Lobby->SetReady(Guest, true);
        Test->TestTrue(TEXT("방장은 확인됨, 친구는 확인 대기"), Lobby->GetMembers()[0].bVerified && !Lobby->GetMembers()[1].bVerified);
        Test->TestFalse(TEXT("모두 준비해도 미확인 계정이 있으면 시작 불가"), Lobby->CanStart() || Lobby->Start(Host));
        Test->TestFalse(TEXT("빈 계정 거절"), Lobby->AcceptSteamAccount(Guest, FRunAccountId()));
        Test->TestFalse(TEXT("방장과 같은 계정 거절"), Lobby->AcceptSteamAccount(Guest, HostAccount));
        Test->TestTrue(TEXT("확인된 계정 배정"), Lobby->AcceptSteamAccount(Guest, GuestAccount) && Lobby->GetMembers()[1].bVerified);
        Test->TestFalse(TEXT("배정된 계정 교체 거절"), Lobby->AcceptSteamAccount(Guest, Stranger));

        Lobby->RemoveParticipant(Guest);
        Test->TestTrue(TEXT("시작 전 이탈은 방을 닫지 않고 자리를 비움"), !Lobby->IsClosed() && Lobby->CanAdmitSteam(Stranger) && !Lobby->GetMembers()[1].bAssigned);
        if (!Test->TestTrue(TEXT("빈자리로 다시 참가"), Lobby->AddParticipant(Guest) && Lobby->AcceptSteamAccount(Guest, GuestAccount))) return false;
        Test->TestFalse(TEXT("다시 온 참가자는 준비부터"), Lobby->CanStart());
        Lobby->SetReady(Guest, true);
        if (!Test->TestTrue(TEXT("Steam 계정으로 협동 마을 시작"), Lobby->Start(Host)))
        {
            Test->AddError(Lobby->GetMessage().ToString());
            return false;
        }
        const FRunIdentityData& Identity = Run->GetRunIdentity();
        Test->TestTrue(TEXT("계정 제공자 신원과 합류 순서 저장"), Identity.Origin == ERunIdentityOrigin::AccountProvider
            && Identity.HostAccountId == HostAccount
            && Identity.OriginalParticipants.Num() == 2
            && Identity.OriginalParticipants[1].AccountId == GuestAccount);
        FRunAccountId Resolved;
        Test->TestTrue(TEXT("연결이 자기 계정으로 배정됨"), Mode->ResolveRunParticipant(Guest, Resolved) && Resolved == GuestAccount);
        Test->TestFalse(TEXT("시작한 방은 새 사람을 받지 않음"), Lobby->CanAdmitSteam(Stranger) || Lobby->CanAdmitSteam(GuestAccount));

        Test->TestTrue(TEXT("마을에서 연결이 끊기면 대기"), Run->SuspendTownFor(GuestAccount));
        Lobby->RemoveParticipant(Guest);
        Test->TestTrue(TEXT("원래 계정만 돌아올 수 있음"), Lobby->CanAdmitSteam(GuestAccount) && !Lobby->CanAdmitSteam(Stranger));
        Test->TestFalse(TEXT("재접속 키로는 돌아올 수 없음"), Lobby->RejoinTown(Guest, FGuid::NewGuid()));
        Test->TestFalse(TEXT("다른 계정의 자리 차지 거절"), Lobby->AcceptSteamAccount(Guest, Stranger));
        Test->TestTrue(TEXT("원래 자리로 복귀"), Lobby->AcceptSteamAccount(Guest, GuestAccount) && Lobby->GetMembers()[1].bConnected);

        Run->SuspendTownFor(GuestAccount);
        Lobby->RemoveParticipant(Guest);
        FText Error;
        Test->TestTrue(TEXT("방장이 AI 전환을 확정"), Run->ConvertMissingToAI(HostAccount, GuestAccount, Error));
        Test->TestFalse(TEXT("AI가 된 뒤에는 돌아올 수 없음"), Lobby->CanAdmitSteam(GuestAccount) || Lobby->AcceptSteamAccount(Guest, GuestAccount));
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSteamCoopLobbyPIETest, "ProjectA.SteamCoopLobbyPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSteamCoopLobbyPIETest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]()
    {
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings(DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
        Settings->SetPlayNetMode(PIE_ListenServer);
        Settings->SetPlayNumberOfClients(2);
        Settings->SetRunUnderOneProcess(true);
        Settings->bLaunchSeparateServer = false;
        if (!TodoReviewWindowPlacement::Configure(this, Settings.Get())) return true;
        FRequestPlaySessionParams Params;
        Params.EditorPlaySettings = Settings.Get();
        Params.SessionDestination = EPlaySessionDestinationType::InProcess;
        Params.WorldType = EPlaySessionWorldType::PlayInEditor;
        Params.bAllowOnlineSubsystem = false;
        Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Core/Town");
        GEditor->RequestPlaySession(Params);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([this]()
    {
        AGameplayPlayerController* Host = nullptr;
        AGameplayPlayerController* Guest = nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (Context.WorldType != EWorldType::PIE || !World || World->GetNetMode() != NM_ListenServer) continue;
            for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
            {
                AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(It->Get());
                if (Controller && Controller->PlayerState) (Controller->IsLocalController() ? Host : Guest) = Controller;
            }
        }
        const AGameplayGameModeBase* Mode = Host ? Host->GetWorld()->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
        if (!Guest || !Mode || !Mode->GetEncounterManager() || !Mode->GetEncounterManager()->GetCombatManager()) return false;
        CheckSteamLobby(this, Host, Guest);
        const FGuid RunId = Host->GetGameInstance()->GetSubsystem<URunStateSubsystem>()->GetRunIdentity().RunId;
        const FString Slot = TEXT("ProjectA_SteamCoop_") + RunId.ToString(EGuidFormats::Digits);
        if (TestTrue(TEXT("Steam 협동 전용 슬롯에 저장"), UGameplayStatics::DoesSaveGameExist(Slot, 0))) UGameplayStatics::DeleteGameInSlot(Slot, 0);
        return true;
    }, [this]() { AddError(TEXT("Steam 협동 로비 PIE 시간 초과")); return true; }, 60.f));
    // Starting the Run streams the town in, so let both screens settle before closing PIE in the middle of a load.
    // Run을 시작하면 마을을 비동기로 불러오므로 로딩 중에 PIE를 닫지 않고 두 화면이 안정된 뒤 종료합니다.
    ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([this, IdleSince = 0.0]() mutable
    {
        const double Now = FPlatformTime::Seconds();
        if (IsAsyncLoading() || IdleSince == 0.0) IdleSince = Now;
        return Now - IdleSince > 2.0;
    }, [this]() { AddError(TEXT("Steam 협동 마을 로딩 시간 초과")); return true; }, 60.f));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
