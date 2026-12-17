#include "Game/GameModes/TownDebugGameMode.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/PackageName.h"
#include "ProjectA.h"

#if !UE_BUILD_SHIPPING
namespace
{
    constexpr const TCHAR* DebugTownMap = TEXT("/Game/User_JeHoon/LEVEL/Development/DebugTown");
    FAutoConsoleCommandWithWorldArgsAndOutputDevice DebugTownCommand(TEXT("DebugTown"),
        TEXT("DebugTown [번호 | 마을 이름 | ID | 태그 | 레벨명]으로 전경을 봅니다. 기본은 황금밀밭 마을입니다. DebugTown list로 목록을 봅니다."),
        FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ATownDebugGameMode::ExecuteCommand), ECVF_Cheat);

    bool CanPreviewTown(UWorld* World)
    {
        if (!World || !World->IsGameWorld()
            || World->GetNetMode() != NM_Standalone) return false;
        const APlayerController* Controller = World->GetFirstPlayerController();
        if (!Controller || !Controller->IsLocalController()) return false;
        const UGameInstance* Instance = World->GetGameInstance();
        if (!Instance) return false;
        const URunStateSubsystem* Run = Instance->GetSubsystem<URunStateSubsystem>();
        const UDevelopmentCoopSubsystem* Coop = Instance->GetSubsystem<UDevelopmentCoopSubsystem>();
        if (Coop && Coop->IsPending()) return false;
        return Run && !Run->IsManagedRun()
            && !Run->HasManagedLease();
    }

    FGameplayTag ResolveTown(const FString& Key, FOutputDevice& Output)
    {
        TArray<FRunTownDefinition> Towns;
        FText Error;
        if (!RunTownLayout::LoadDefinitions(Towns, Error))
        {
            Output.Log(Error.ToString());
            return {};
        }
        const bool bList = Key.Equals(TEXT("list"), ESearchCase::IgnoreCase);
        if (bList) Output.Logf(TEXT("활성 마을 %d곳 · DebugTown 번호 또는 이름 (예: DebugTown Lava)"), Towns.Num());
        for (int32 Index = 0; Index < Towns.Num(); ++Index)
        {
            const FRunTownDefinition& Town = Towns[Index];
            const UTownThemeDataAsset* Theme = UTownLevelSubsystem::FindTheme(Town.TownTag);
            const FString Level = Theme ? Theme->Level.GetAssetName() : FString();
            const FString Name = Town.TownName.ToString();
            const FString Id = Town.TownId.ToString();
            const FString Tag = Town.TownTag.ToString();
            if (bList)
            {
                Output.Logf(TEXT("%d  %s  %s  %s  %s"), Index + 1, *Name, *Id, *Tag, Level.IsEmpty() ? TEXT("레벨 없음") : *Level);
                continue;
            }
            FString ShortLevel = Level;
            ShortLevel.RemoveFromStart(TEXT("Town_"));
            FString ShortName = Name;
            ShortName.RemoveFromEnd(TEXT(" 마을"));
            const bool bMatches = Key.IsEmpty() ? Town.TownTag == RunTownLayout::GetBasicTownTag() :
                Key == FString::FromInt(Index + 1) || Key == Name || Key == ShortName
                || Key.Equals(Id, ESearchCase::IgnoreCase) || Key.Equals(Tag, ESearchCase::IgnoreCase)
                || Key.Equals(Town.TownTag.GetTagLeafName().ToString(), ESearchCase::IgnoreCase)
                || Key.Equals(Level, ESearchCase::IgnoreCase) || Key.Equals(ShortLevel, ESearchCase::IgnoreCase);
            if (!bMatches) continue;
            if (!Theme || Level.IsEmpty()
                || !FPackageName::DoesPackageExist(Theme->Level.GetLongPackageName()))
            {
                Output.Logf(TEXT("%s의 마을 레벨을 찾을 수 없습니다. (%s)"), *Name, *Tag);
                return {};
            }
            Output.Logf(TEXT("디버그 마을 · %s (%s)"), *Name, *Level);
            return Town.TownTag;
        }
        if (!bList) Output.Logf(TEXT("'%s'에 해당하는 활성 마을이 없습니다. DebugTown list로 목록을 확인하세요."), *Key);
        return {};
    }
}
#endif

ATownDebugGameMode::ATownDebugGameMode()
{
    DefaultPawnClass = nullptr;
}

void ATownDebugGameMode::ExecuteCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Output)
{
#if !UE_BUILD_SHIPPING
    if (!CanPreviewTown(World))
    {
        Output.Log(TEXT("마을 미리보기는 협동 세션이나 관리 런이 없는 로컬 개발 플레이에서만 사용할 수 있습니다."));
        return;
    }
    const FGameplayTag TownTag = ResolveTown(FString::Join(Args, TEXT(" ")).TrimStartAndEnd(), Output);
    if (!TownTag.IsValid()) return;
    if (ATownDebugGameMode* Mode = World->GetAuthGameMode<ATownDebugGameMode>())
    {
        Mode->PreviewTown(TownTag);
        return;
    }
    if (!FPackageName::DoesPackageExist(DebugTownMap))
    {
        Output.Logf(TEXT("디버그 레벨을 찾을 수 없습니다. %s"), DebugTownMap);
        return;
    }
    FTownLoadingScreen::PrepareTravel(TownTag);
    UGameplayStatics::OpenLevel(World, FName(DebugTownMap), true, TEXT("Town=") + TownTag.ToString());
#endif
}

void ATownDebugGameMode::BeginPlay()
{
    Super::BeginPlay();
#if !UE_BUILD_SHIPPING
    if (!CanPreviewTown(GetWorld())) return;
    GetWorld()->GetFirstPlayerController()->SetInputMode(FInputModeGameOnly());
    GetWorld()->GetSubsystem<UTownLevelSubsystem>()->OnTownPresentationChanged.AddUObject(this, &ATownDebugGameMode::FinishPreview);
    const FGameplayTag TownTag = ResolveTown(UGameplayStatics::ParseOption(OptionsString, TEXT("Town")), *GLog);
    if (TownTag.IsValid()) PreviewTown(TownTag);
#endif
}

void ATownDebugGameMode::PreviewTown(FGameplayTag TownTag)
{
    UTownLevelSubsystem* Towns = GetWorld()->GetSubsystem<UTownLevelSubsystem>();
    PendingTown = TownTag;
    if (Towns->ShowTown(TownTag, ETownView::Preview)) FinishPreview();
    else LoadingScreen.Show(GetWorld()->GetGameViewport(), TownTag);
}

void ATownDebugGameMode::FinishPreview()
{
    if (!PendingTown.IsValid()) return;
    LoadingScreen.Hide();
    const UTownLevelSubsystem* Towns = GetWorld()->GetSubsystem<UTownLevelSubsystem>();
    AActor* Overview = Towns->GetShownTownTag() == PendingTown ? Towns->FindTownOverview(PendingTown) : nullptr;
    if (Overview)
    {
        GetWorld()->GetFirstPlayerController()->SetViewTarget(Overview);
        UE_LOG(LogProjectA, Display, TEXT("디버그 마을 전경 표시 · %s"), *PendingTown.ToString());
    }
    else UE_LOG(LogProjectA, Warning, TEXT("마을 레벨 또는 전경 카메라를 불러오지 못했습니다. %s"), *PendingTown.ToString());
    PendingTown = {};
}

void ATownDebugGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UTownLevelSubsystem* Towns = GetWorld()->GetSubsystem<UTownLevelSubsystem>()) Towns->OnTownPresentationChanged.RemoveAll(this);
    LoadingScreen.Hide();
    Super::EndPlay(EndPlayReason);
}
