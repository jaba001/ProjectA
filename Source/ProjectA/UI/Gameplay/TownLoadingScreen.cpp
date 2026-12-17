#include "UI/Gameplay/TownLoadingScreen.h"

#include "AsyncLoadingScreen.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "LoadingScreenSettings.h"
#include "ProjectA.h"
#include "Widgets/SWidget.h"

namespace
{
    FALoadingScreenSettings MakeTownScreen(FGameplayTag Destination)
    {
        FALoadingScreenSettings Screen = GetDefault<ULoadingScreenSettings>()->DefaultLoadingScreen;
        const UTownThemeDataAsset* Theme = UTownLevelSubsystem::FindTheme(Destination);
        UTexture2D* Texture = Theme ? Theme->LoadingIllustration.LoadSynchronous() : nullptr;
        if (Texture)
        {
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
