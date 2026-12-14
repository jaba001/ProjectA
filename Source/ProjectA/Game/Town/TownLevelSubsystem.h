#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "TownLevelSubsystem.generated.h"

class UAudioComponent;
class ULevelStreamingDynamic;
class UTownThemeDataAsset;
class USceneComponent;

// Streams the visited town's authored level on this machine only; buildings are local presentation, so nothing replicates.
// Combat hides the level (and restores the world lighting) without unloading it, so returning to the same town is instant.
// 방문한 마을의 제작 레벨을 이 기기에서만 스트리밍하며 건물은 로컬 연출이라 복제하지 않습니다.
// 전투 중에는 레벨을 내리지 않고 숨기며(월드 조명 복원) 같은 마을로 돌아오면 바로 보입니다.
UCLASS()
class PROJECTA_API UTownLevelSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Deinitialize() override;

    // Theme asset registered for the tag in ProjectA Towns settings, or null when the town has no own level.
    // ProjectA Towns 설정에 태그로 등록된 테마 에셋이며 고유 레벨이 없는 마을이면 null입니다.
    static UTownThemeDataAsset* FindTheme(FGameplayTag TownTag);

    // Start showing the town; returns true once its level is visible (or when the town has no own level).
    // 마을 표시를 시작하며 레벨이 보이면(또는 고유 레벨이 없는 마을이면) true를 반환합니다.
    bool ShowTown(FGameplayTag TownTag);
    void HideTown();
    FGameplayTag GetShownTownTag() const { return ShownTag; }

    // Fired when a requested town level becomes visible so presentation can bind its buildings and cameras.
    // 요청한 마을 레벨이 보이게 되면 연출이 건물과 카메라를 연결하도록 알립니다.
    FSimpleMulticastDelegate OnTownShown;

private:
    UFUNCTION()
    void HandleLevelShown();

    void SetWorldLightingHidden(bool bHidden);
    void StartAudio(const UTownThemeDataAsset& Theme);
    void StopAudio();

    struct FHiddenComponent
    {
        TWeakObjectPtr<USceneComponent> Component;
        bool bVisible = true;
    };

    UPROPERTY(Transient)
    TObjectPtr<ULevelStreamingDynamic> StreamingLevel;

    UPROPERTY(Transient)
    TObjectPtr<UTownThemeDataAsset> ActiveTheme;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UAudioComponent>> AudioComponents;

    TArray<FHiddenComponent> HiddenLighting;
    FGameplayTag LoadedTag;
    FGameplayTag ShownTag;
    bool bWorldLightingHidden = false;
    bool bReportedMissingLighting = false;
};
