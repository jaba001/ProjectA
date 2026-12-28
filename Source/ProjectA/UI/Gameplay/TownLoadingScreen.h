#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TownLoadingScreen.generated.h"

class UGameViewportClient;
class SWidget;

// OpenLevel uses the movie player. Streamed visits share its layout in the local viewport until the camera is ready.
// 맵 전환에는 무비 플레이어를 사용하고 스트리밍 방문에는 카메라 준비까지 같은 레이아웃을 로컬 뷰포트에 표시합니다.
class PROJECTA_API FTownLoadingScreen
{
public:
    static void PrepareTravel(FGameplayTag Destination);
    static TSharedPtr<SWidget> CreateWidget(FGameplayTag Destination);
    void Show(UGameViewportClient* Viewport, FGameplayTag Destination);
    void Hide();
    bool IsShowing() const { return Widget.IsValid(); }

private:
    TWeakObjectPtr<UGameViewportClient> Owner;
    TSharedPtr<SWidget> Widget;
    FGameplayTag ActiveTag;
};

// Keeps one loading screen across the menu, the map change and level streaming until the town camera is ready.
// 메뉴부터 맵 전환과 레벨 스트리밍을 거쳐 마을 카메라가 준비될 때까지 하나의 로딩 화면을 유지합니다.
UCLASS()
class PROJECTA_API UTownLoadingScreenSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Deinitialize() override;
    void Show(FGameplayTag Destination);

    // The map change blocks the game thread before the next frame, so present the screen immediately.
    // 맵 전환은 다음 프레임 전에 게임 스레드를 멈추므로 로딩 화면을 즉시 화면에 그립니다.
    void ShowForTravel(FGameplayTag Destination);
    void Hide() { Screen.Hide(); }
    bool IsShowing() const { return Screen.IsShowing(); }

private:
    FTownLoadingScreen Screen;
};
