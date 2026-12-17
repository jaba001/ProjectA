#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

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

private:
    TWeakObjectPtr<UGameViewportClient> Owner;
    TSharedPtr<SWidget> Widget;
    FGameplayTag ActiveTag;
};
