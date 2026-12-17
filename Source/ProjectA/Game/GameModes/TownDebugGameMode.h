#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameplayTagContainer.h"
#include "UI/Gameplay/TownLoadingScreen.h"
#include "TownDebugGameMode.generated.h"

// Preview authored town levels without creating a party or starting an encounter.
// 파티 생성이나 인카운터 시작 없이 제작된 마을 레벨을 미리 봅니다.
UCLASS()
class PROJECTA_API ATownDebugGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ATownDebugGameMode();
    static void ExecuteCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Output);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    void PreviewTown(FGameplayTag TownTag);
    void FinishPreview();

    FGameplayTag PendingTown;
    FTownLoadingScreen LoadingScreen;
};
