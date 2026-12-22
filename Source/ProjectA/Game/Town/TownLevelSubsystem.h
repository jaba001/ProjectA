#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "TownLevelSubsystem.generated.h"

class UAudioComponent;
class UCameraComponent;
class FViewport;
class ULevelStreamingDynamic;
class UTownThemeDataAsset;
class USceneComponent;

enum class ETownView
{
    Visit,
    Preview
};

// Streams the visited town's authored level on this machine only; buildings are local presentation, so nothing replicates.
// Combat hides the level (and restores the world lighting) without unloading it, so returning to the same town is instant.
// Battles after a visit show the town's baked combat level around the arena origin, also locally.
// 방문한 마을의 제작 레벨을 이 기기에서만 스트리밍하며 건물은 로컬 연출이라 복제하지 않습니다.
// 전투 중에는 레벨을 내리지 않고 숨기며(월드 조명 복원) 같은 마을로 돌아오면 바로 보입니다.
// 방문 뒤 전투는 전장 원점 주변에 그 마을의 구운 전투 레벨을 역시 로컬로 표시합니다.
UCLASS()
class PROJECTA_API UTownLevelSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Deinitialize() override;

    // Theme asset registered for the tag in ProjectA Towns settings, or null when the town has no own level.
    // ProjectA Towns 설정에 태그로 등록된 테마 에셋이며 고유 레벨이 없는 마을이면 null입니다.
    static UTownThemeDataAsset* FindTheme(FGameplayTag TownTag);

    // Start showing the town. Return true once its level is visible (or when the town has no own level).
    // 마을 표시를 시작하며 레벨이 보이면(또는 고유 레벨이 없는 마을이면) true를 반환합니다.
    bool ShowTown(FGameplayTag TownTag, ETownView View = ETownView::Visit);
    AActor* FindTownOverview(FGameplayTag TownTag) const;
    bool IsLoadingTown() const;
    void HideTown();
    FGameplayTag GetShownTownTag() const { return ShownTag; }

    // Show the town's combat level instead of the town. Return true once visible or when the town has none (default arena).
    // 마을 대신 마을 전투 레벨을 표시하며 보이거나 전투 레벨이 없으면(기본 전장) true를 반환합니다.
    bool ShowCombatArena(FGameplayTag TownTag);
    void HideCombatArena();
    bool IsCombatArenaShown() const { return bArenaShown; }

    // Refresh presentation on visibility or failure so a failed stream cannot keep input locked.
    // 레벨 표시 또는 실패 시 연출을 갱신해 스트리밍이 실패해도 입력 잠금을 해제합니다.
    FSimpleMulticastDelegate OnTownPresentationChanged;

private:
    UFUNCTION()
    void HandleLevelShown();

    UFUNCTION()
    void HandleArenaShown();

    // Load the combat level of the tag (hidden unless requested) and return it; null when the town has none.
    // 태그의 전투 레벨을 읽어(요청 전에는 숨김) 반환하며 전투 레벨이 없는 마을이면 null입니다.
    ULevelStreamingDynamic* EnsureArenaLoaded(FGameplayTag TownTag, bool bVisible);

    // Hide persistent lighting while a town or combat level lights the scene, and the plain floor while a combat level covers it.
    // 마을·전투 레벨이 장면을 비추는 동안 퍼시스턴트 조명을, 전투 레벨이 덮는 동안 기본 바닥을 숨깁니다.
    void UpdatePersistentVisibility();
    void FitOverviewToViewport(FViewport* Viewport, uint32);
    void ReleaseOverview();
    void StartAudio(const UTownThemeDataAsset& Theme);
    void StopAudio();

    struct FHiddenComponent
    {
        TWeakObjectPtr<USceneComponent> Component;
        bool bVisible = true;
    };

    struct FHiddenGroup
    {
        TArray<FHiddenComponent> Components;
        bool bHidden = false;
        bool bReportedMissing = false;
    };

    void SetTaggedHidden(FHiddenGroup& Group, FName Tag, bool bHidden);

    UPROPERTY(Transient)
    TObjectPtr<ULevelStreamingDynamic> StreamingLevel;

    UPROPERTY(Transient)
    TObjectPtr<ULevelStreamingDynamic> ArenaStreamingLevel;

    UPROPERTY(Transient)
    TObjectPtr<UTownThemeDataAsset> ActiveTheme;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UAudioComponent>> AudioComponents;

    FHiddenGroup HiddenLighting;
    FHiddenGroup HiddenFloor;
    TWeakObjectPtr<UCameraComponent> OverviewCamera;
    float OriginalAspectRatio = 0.f;
    FGameplayTag LoadedTag;
    ETownView LoadedView = ETownView::Visit;
    FGameplayTag ShownTag;
    FGameplayTag ArenaLoadedTag;
    TSet<FGameplayTag> ReportedMissingArenas;
    bool bArenaRequested = false;
    bool bArenaShown = false;
};
