#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Game/Development/ManagedCoopProfile.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/Online/SteamDevelopmentSubsystem.h"
#include "Game/Run/RunStateSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Controller/MainMenuPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"

namespace
{
    // Returns true when the text is non-empty and contains only ASCII digits '0'-'9'.
    // 텍스트가 비어 있지 않고 ASCII 숫자 '0'-'9'로만 이루어졌으면 true를 반환한다.
    bool IsDevCoopAsciiDigits(const FString& Text)
    {
        if (Text.IsEmpty()) return false;
        for (TCHAR Character : Text) if (Character < '0' || Character > '9') return false;
        return true;
    }
}

bool UDevelopmentCoopSubsystem::IsAvailable()
{
#if UE_BUILD_SHIPPING
    return false;
#else
    return true;
#endif
}

bool UDevelopmentCoopSubsystem::WantsManagedRooms()
{
    return IsAvailable() && FConfigCacheIni::GetCustomConfigString() != TEXT("SteamDev")
        && FParse::Param(FCommandLine::Get(), TEXT("ProjectAManagedCoop"));
}

void UDevelopmentCoopSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (GEngine && IsAvailable())
    {
        NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &UDevelopmentCoopSubsystem::HandleNetworkFailure);
        TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &UDevelopmentCoopSubsystem::HandleTravelFailure);
    }
}

void UDevelopmentCoopSubsystem::Deinitialize()
{
    OnManagedJoinFailed.Clear();
    ManagedCoopProfile::Discard(PendingTicket);
    if (GEngine)
    {
        GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
        GEngine->OnTravelFailure().Remove(TravelFailureHandle);
    }
    Super::Deinitialize();
}

bool UDevelopmentCoopSubsystem::NormalizeAddress(const FString& Input, FString& Output)
{
    Output.Empty();
    FString Address = Input.TrimStartAndEnd();
    if (Address.IsEmpty() || Address.Len() > 64) return false;
    FString HostName;
    FString PortText;
    if (!Address.Split(TEXT(":"), &HostName, &PortText)) HostName = Address;
    else if (PortText.Len() > 5 || !IsDevCoopAsciiDigits(PortText)) return false;
    const int32 Port = PortText.IsEmpty() ? 7777 : FCString::Atoi(*PortText);
    if (Port < 1 || Port > 65535) return false;
    if (HostName.Equals(TEXT("localhost"), ESearchCase::IgnoreCase)) HostName = TEXT("127.0.0.1");
    TArray<FString> Octets;
    HostName.ParseIntoArray(Octets, TEXT("."), false);
    if (Octets.Num() != 4) return false;
    TArray<FString> Normalized;
    for (const FString& Octet : Octets)
    {
        if (Octet.Len() > 3 || !IsDevCoopAsciiDigits(Octet)) return false;
        const int32 Number = FCString::Atoi(*Octet);
        if (Number > 255) return false;
        Normalized.Add(FString::FromInt(Number));
    }
    Output = FString::Join(Normalized, TEXT(".")) + FString::Printf(TEXT(":%d"), Port);
    return true;
}

bool UDevelopmentCoopSubsystem::CanTravel(APlayerController* Controller, FText& Error) const
{
    if (WantsManagedRooms() && !Profile.IsValid())
    {
        Error = FText::FromString(TEXT("이 창의 개발용 프로필을 불러올 수 없습니다. 설정 파일을 확인해 주세요."));
        return false;
    }
    Error = NSLOCTEXT("DevelopmentCoopSubsystemText", "M_1111F90B", "독립 실행된 메인메뉴에서 접속을 시작해 주세요.");
    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    return IsAvailable() && FConfigCacheIni::GetCustomConfigString() != TEXT("SteamDev") && Cast<AMainMenuPlayerController>(Controller) && Controller->GetGameInstance() == GetGameInstance() && Controller->IsLocalController() && Controller->GetNetMode() == NM_Standalone && !bPending && !bActive && Run && !Run->IsManagedRun() && !Run->HasManagedLease();
}

bool UDevelopmentCoopSubsystem::Host(APlayerController* Controller, int32 Capacity, FText& Error)
{
    if (!CanTravel(Controller, Error)) return false;
    if (Capacity < 2 || Capacity > 4)
    {
        Error = NSLOCTEXT("DevelopmentCoopSubsystemText", "M_29D54F50", "협동 인원은 2~4명입니다.");
        return false;
    }
    GetGameInstance()->GetSubsystem<URunStateSubsystem>()->ResetDevelopmentRun();
    bPending = bActive = bResetAtMenu = true;
    Status = NSLOCTEXT("DevelopmentCoopSubsystemText", "M_7A579509", "개발용 방을 여는 중입니다.");
    UGameplayStatics::OpenLevel(Controller, TEXT("/Game/User_JeHoon/LEVEL/Core/Town"), true, FString::Printf(TEXT("listen?ProjectADevCoop=%d"), Capacity));
    Error = FText::GetEmpty();
    return true;
}

bool UDevelopmentCoopSubsystem::Join(APlayerController* Controller, const FString& Address, FText& Error)
{
    if (!CanTravel(Controller, Error)) return false;
    FString URL;
    if (!NormalizeAddress(Address, URL))
    {
        Error = NSLOCTEXT("DevelopmentCoopSubsystemText", "M_63D1EC9D", "IPv4 주소와 포트를 입력해 주세요. 예: 127.0.0.1:7777");
        return false;
    }
    if (Profile.IsValid() && !URL.StartsWith(TEXT("127.0.0.1:")))
    {
        Error = FText::FromString(TEXT("개발용 파티 저장은 같은 PC의 방에서만 이용할 수 있습니다."));
        return false;
    }
    bPending = bActive = bResetAtMenu = true;
    RequestedRun.Invalidate();
    ServerAddress = URL;
    Status = NSLOCTEXT("DevelopmentCoopSubsystemText", "M_9C7D7BF3", "Host에 접속 중입니다. 응답이 없으면 취소 후 주소를 확인해 주세요.");
    Controller->ClientTravel(URL + (Profile.IsValid() ? TEXT("?ProjectADevClient=1?ProjectAManagedClient=1") : TEXT("?ProjectADevClient=1")), TRAVEL_Absolute);
    Error = FText::GetEmpty();
    return true;
}

bool UDevelopmentCoopSubsystem::JoinManaged(APlayerController* Controller, FGuid RunId, FText& Error)
{
    if (!Profile.IsValid() || !RunId.IsValid()) return false;
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    FManagedRunPreview Preview;
    if (!Run->ReadManagedRun(RunId, Preview, Error)) return false;
    Error = FText::FromString(TEXT("이 파티에 현재 참여 중인 원래 참가자만 입장할 수 있습니다."));
    if (!Preview.bTownRun || !Preview.Participation.HumanParticipants.Contains(Run->GetLocalCaller())
        || Preview.Phase == ERunPhase::Complete || Preview.Phase == ERunPhase::Defeat) return false;
    if (!Join(Controller, TEXT("127.0.0.1"), Error)) return false;
    RequestedRun = RunId;
    return true;
}

void UDevelopmentCoopSubsystem::Leave(APlayerController* Controller)
{
    if (!IsAvailable() || !Controller || !Controller->IsLocalController() || Controller->GetGameInstance() != GetGameInstance()) return;
    bPending = bActive = false;
    USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>();
    if (Steam && (Steam->HasSession() || Steam->IsBusy()))
    {
        // Close the Steam room first; it returns to the menu when the session ends.
        // Steam 방을 먼저 정리하며 세션이 끝나면 메뉴로 돌아갑니다.
        Steam->Leave();
        return;
    }
    Status = FText::FromString(TownKey.IsValid() ? TEXT("마을에서 나왔다면 같은 주소로 다시 참가할 수 있습니다.") : TEXT("개발용 협동에서 나왔습니다."));
    UGameplayStatics::OpenLevel(Controller, TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu"), true);
}

void UDevelopmentCoopSubsystem::ArriveAtMenu()
{
    if (WantsManagedRooms() && !Profile.IsValid())
    {
        FLocalDevelopmentCallerContext Caller;
        FText Error;
        FGuid Id;
        if (ManagedCoopProfile::LoadOrCreate(GGameUserSettingsIni, Id, Caller.AccountId)
            && GetGameInstance()->GetSubsystem<URunStateSubsystem>()->ConfigureLocalDevelopmentCaller(Caller, Error)) Profile = Id;
        else Status = FText::FromString(TEXT("개발용 협동 프로필을 불러올 수 없습니다."));
    }
    if (bResetAtMenu)
    {
        GetGameInstance()->GetSubsystem<URunStateSubsystem>()->ResetDevelopmentRun();
        bResetAtMenu = false;
        bPending = bActive = false;
    }
    // A kick, a lost host or a direct trip to the menu leaves the Steam room open, so close it here.
    // 추방·방장 종료·직접 메뉴 이동으로 돌아오면 Steam 방이 남으므로 여기서 정리합니다.
    USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>();
    if (Steam && Steam->HasSession() && !Steam->IsBusy()) Steam->Leave();
}

void UDevelopmentCoopSubsystem::Connected()
{
    if (!IsAvailable() || (bResetAtMenu && !bPending)) return;
    bPending = false;
    bActive = bResetAtMenu = true;
    Status = FText::GetEmpty();
}

// A local development client retains its private seat only in memory, never in the travel URL or a shared save.
// 개발 클라이언트의 재접속 키는 메모리에만 보관하고 이동 주소나 공용 저장에 싣지 않습니다.
void UDevelopmentCoopSubsystem::RememberTownConnection(FGuid RunId, FGuid Key)
{
    SavedServerAddress = ServerAddress;
    TownRunId = RunId;
    TownKey = Key;
}

FGuid UDevelopmentCoopSubsystem::TownConnectionKey(FGuid RunId)
{
    if (Profile.IsValid())
    {
        if (RequestedRun != RunId || !ServerAddress.StartsWith(TEXT("127.0.0.1:"))) return {};
        ManagedCoopProfile::Discard(PendingTicket);
        PendingTicket = ManagedCoopProfile::Issue(Profile, RunId);
        return PendingTicket;
    }
    if (ServerAddress.IsEmpty()
        || ServerAddress != SavedServerAddress
        || RunId != TownRunId) return FGuid();
    return TownKey;
}

void UDevelopmentCoopSubsystem::RecordFailure(UWorld* World, const FString& Message)
{
    if (!bActive || !World || World->GetGameInstance() != GetGameInstance()) return;
    bPending = bActive = false;
    Status = FText::FromString(TEXT("연결 실패 또는 종료: ") + Message.Left(300));
    if (RequestedRun.IsValid()) OnManagedJoinFailed.Broadcast();
}

void UDevelopmentCoopSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver*, ENetworkFailure::Type, const FString& Message)
{
    RecordFailure(World, Message);
}

void UDevelopmentCoopSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type, const FString& Message)
{
    RecordFailure(World, Message);
}
