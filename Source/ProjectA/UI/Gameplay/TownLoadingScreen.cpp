#include "UI/Gameplay/TownLoadingScreen.h"

#include "AssetCompilingManager.h"
#include "AsyncLoadingScreen.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "LoadingScreenSettings.h"
#include "Misc/App.h"
#include "ProjectA.h"
#include "Widgets/SWidget.h"
#include "Widgets/SWindow.h"

namespace
{
    FALoadingScreenSettings MakeTownScreen(FGameplayTag Destination)
    {
        FALoadingScreenSettings Screen = GetDefault<ULoadingScreenSettings>()->DefaultLoadingScreen;
        const UTownThemeDataAsset* Theme = UTownLevelSubsystem::FindTheme(Destination);
        UTexture2D* Texture = Theme ? Theme->LoadingIllustration.LoadSynchronous() : nullptr;
        if (Texture)
        {
#if WITH_EDITOR
            // The screen is drawn once before the game thread stops, so its artwork must finish building first.
            // 게임 스레드가 멈추기 전에 한 번만 그리므로 로딩 그림의 빌드가 먼저 끝나야 합니다.
            UObject* Assets[] = {Texture};
            FAssetCompilingManager::Get().FinishCompilationForObjects(Assets);
#endif
            Screen.Background.Images = {Texture};
            UE_LOG(LogProjectA, Verbose, TEXT("Town loading screen %s -> %s"), *Destination.ToString(), *Texture->GetPathName());
        }
        else UE_LOG(LogProjectA, Warning, TEXT("Missing loading illustration for %s. Using the default background."), *Destination.ToString());
        return Screen;
    }
}

void FTownLoadingScreen::PrepareTravel(FGameplayTag Destination)
{
    if (!Destination.IsValid() || IsRunningDedicatedServer()) return;
    FAsyncLoadingScreenModule::Get().PrepareTravelScreen(MakeTownScreen(Destination));
}

TSharedPtr<SWidget> FTownLoadingScreen::CreateWidget(FGameplayTag Destination)
{
    return FAsyncLoadingScreenModule::CreateScreenWidget(MakeTownScreen(Destination));
}

void FTownLoadingScreen::Show(UGameViewportClient* Viewport, FGameplayTag Destination)
{
    if (Widget && ActiveTag == Destination
        && Owner == Viewport) return;
    Hide();
    if (!Viewport || !Destination.IsValid()) return;
    Widget = CreateWidget(Destination);
    if (!Widget) return;
    Owner = Viewport;
    ActiveTag = Destination;
    Viewport->AddViewportWidgetContent(Widget.ToSharedRef(), 10000);
}

void FTownLoadingScreen::Hide()
{
    if (Widget && Owner.IsValid()) Owner->RemoveViewportWidgetContent(Widget.ToSharedRef());
    Widget.Reset();
    Owner.Reset();
    ActiveTag = FGameplayTag();
}

void UTownLoadingScreenSubsystem::Deinitialize()
{
    Hide();
    Super::Deinitialize();
}

void UTownLoadingScreenSubsystem::Show(FGameplayTag Destination)
{
    Screen.Show(GetGameInstance()->GetGameViewportClient(), Destination);
}

void UTownLoadingScreenSubsystem::ShowForTravel(FGameplayTag Destination)
{
    FTownLoadingScreen::PrepareTravel(Destination);
    Show(Destination);
    const UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
    const TSharedPtr<SWindow> Window = Viewport && IsShowing() ? Viewport->GetWindow() : nullptr;
    if (Window && FApp::CanEverRender()) FSlateApplication::Get().ForceRedrawWindow(Window.ToSharedRef());
}
