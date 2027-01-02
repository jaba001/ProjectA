#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownWalkers.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectA.h"
#include "Streaming/LevelStreamingDelegates.h"
#include "UnrealClient.h"

void UTownLevelSubsystem::Deinitialize()
{
    ReleaseOverview();
    FLevelStreamingDelegates::OnLevelStreamingStateChanged.RemoveAll(this);
    StopAudio();
    if (StreamingLevel) StreamingLevel->OnLevelShown.RemoveAll(this);
    if (ArenaStreamingLevel) ArenaStreamingLevel->OnLevelShown.RemoveAll(this);
    StreamingLevel = nullptr;
    ArenaStreamingLevel = nullptr;
    Super::Deinitialize();
}

UTownThemeDataAsset* UTownLevelSubsystem::FindTheme(FGameplayTag TownTag)
{
    if (!TownTag.IsValid()) return nullptr;
    for (const TSoftObjectPtr<UTownThemeDataAsset>& Entry : GetDefault<UProjectATownSettings>()->Themes)
    {
        UTownThemeDataAsset* Theme = Entry.Get();
        if (!Theme && !Entry.IsNull()) Theme = Entry.LoadSynchronous();
        if (Theme && Theme->TownTag == TownTag) return Theme;
    }
    return nullptr;
}

bool UTownLevelSubsystem::IsLoadingTown() const
{
    return StreamingLevel && !StreamingLevel->IsLevelLoaded();
}

AActor* UTownLevelSubsystem::FindTownOverview(FGameplayTag TownTag) const
{
    // An overview without a theme tag belongs to the basic town.
    // 테마 태그가 없는 전경 카메라는 기본 마을에 속합니다.
    AActor* Found = nullptr;
    for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("TownOverview"))) continue;
        const bool bThemed = It->Tags.ContainsByPredicate([](const FName& Tag) { return Tag.ToString().StartsWith(TEXT("Town.Theme.")); });
        const bool bMatches = bThemed ? It->ActorHasTag(TownTag.GetTagName()) : TownTag == RunTownLayout::GetBasicTownTag();
        if (bMatches && (!Found || It->GetPathName() < Found->GetPathName())) Found = *It;
    }
    return Found;
}

bool UTownLevelSubsystem::ShowTown(FGameplayTag TownTag, ETownView View)
{
    HideCombatArena();
    UTownThemeDataAsset* Theme = FindTheme(TownTag);
    if (!Theme || Theme->Level.IsNull())
    {
        // Towns without their own level keep using buildings placed in the persistent level.
        // 고유 레벨이 없는 마을은 퍼시스턴트 레벨에 배치된 건물을 계속 사용합니다.
        HideTown();
        return true;
    }
    if (LoadedTag != TownTag || !StreamingLevel
        || LoadedView != View)
    {
        HideTown();
        if (StreamingLevel)
        {
            StreamingLevel->OnLevelShown.RemoveAll(this);
            StreamingLevel->SetIsRequestingUnloadAndRemoval(true);
            StreamingLevel = nullptr;
        }
        bool bSuccess = false;
        // A stable instance name keeps the host and each client on the same package name for level visibility updates.
        // 고정 인스턴스 이름으로 호스트와 각 클라이언트의 레벨 표시 갱신 패키지 이름을 같게 둡니다.
        const FString InstanceName = View == ETownView::Visit ? TEXT("TownTheme_") + TownTag.GetTagName().ToString().Replace(TEXT("."), TEXT("_")) : FString();
        StreamingLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(GetWorld(), Theme->Level, GetDefault<UProjectATownSettings>()->TownLevelOffset, FRotator::ZeroRotator, bSuccess, InstanceName);
        LoadedTag = TownTag;
        LoadedView = View;
        ActiveTheme = Theme;
        if (!bSuccess || !StreamingLevel)
        {
            UE_LOG(LogProjectA, Warning, TEXT("Town level %s for %s could not be streamed."), *Theme->Level.ToString(), *TownTag.ToString());
            StreamingLevel = nullptr;
            return true;
        }
        StreamingLevel->OnLevelShown.AddDynamic(this, &UTownLevelSubsystem::HandleLevelShown);
        FLevelStreamingDelegates::OnLevelStreamingStateChanged.RemoveAll(this);
        FLevelStreamingDelegates::OnLevelStreamingStateChanged.AddWeakLambda(this, [this](UWorld*, const ULevelStreaming* Level, ULevel*, ELevelStreamingState, ELevelStreamingState State)
        {
            if (Level != StreamingLevel || State != ELevelStreamingState::FailedToLoad) return;
            UE_LOG(LogProjectA, Warning, TEXT("Town streaming failed for %s."), *LoadedTag.ToString());
            OnTownPresentationChanged.Broadcast();
        });
    }
    if (StreamingLevel->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad) return true;
    StreamingLevel->SetShouldBeVisible(true);
    if (!StreamingLevel->IsLevelVisible()) return false;
    if (ShownTag != TownTag) HandleLevelShown();
    return true;
}

void UTownLevelSubsystem::HandleLevelShown()
{
    if (!StreamingLevel || !StreamingLevel->IsLevelVisible() || !StreamingLevel->ShouldBeVisible() || ShownTag == LoadedTag) return;
    ShownTag = LoadedTag;
    FLevelStreamingDelegates::OnLevelStreamingStateChanged.RemoveAll(this);
    if (ACameraActor* Overview = Cast<ACameraActor>(FindTownOverview(ShownTag)))
    {
        OverviewCamera = Overview->GetCameraComponent();
        OriginalAspectRatio = OverviewCamera->AspectRatio;
        FViewport::ViewportResizedEvent.AddUObject(this, &UTownLevelSubsystem::FitOverviewToViewport);
        if (UGameViewportClient* Client = GetWorld()->GetGameViewport()) FitOverviewToViewport(Client->Viewport, 0);
    }
    UpdatePersistentVisibility();
    if (ActiveTheme) StartAudio(*ActiveTheme);
    if (LoadedView == ETownView::Visit && StreamingLevel->GetLoadedLevel())
    {
        ATownWalker::Show(*StreamingLevel->GetLoadedLevel(), ShownTag, GetDefault<UProjectATownSettings>()->TownLevelOffset);
    }
    // Load the battle scenery while the player shops so the next combat does not wait for streaming.
    // 상점 이용 중에 전투 배경을 미리 읽어 다음 전투가 스트리밍을 기다리지 않게 합니다.
    if (LoadedView == ETownView::Visit) EnsureArenaLoaded(ShownTag, false);
    OnTownPresentationChanged.Broadcast();
}

void UTownLevelSubsystem::FitOverviewToViewport(FViewport* Viewport, uint32)
{
    const UGameViewportClient* Client = GetWorld()->GetGameViewport();
    if (!Client || !Viewport
        || Client->Viewport != Viewport) return;
    UCameraComponent* Camera = OverviewCamera.Get();
    if (!Camera || Camera->bConstrainAspectRatio) return;
    const FIntPoint Size = Viewport->GetSizeXY();
    if (Size.X <= 0 || Size.Y <= 0) return;
    // With vertical FOV preserved, fit the authored width in narrow windows and keep the original height in wide ones.
    // 세로 화각 유지 투영에서 좁은 창은 제작한 가로 범위를 담고 넓은 창은 원래 높이를 유지합니다.
    Camera->SetAspectRatio(FMath::Min(OriginalAspectRatio, static_cast<float>(Size.X) / Size.Y));
}

void UTownLevelSubsystem::ReleaseOverview()
{
    FViewport::ViewportResizedEvent.RemoveAll(this);
    if (UCameraComponent* Camera = OverviewCamera.Get()) Camera->SetAspectRatio(OriginalAspectRatio);
    OverviewCamera.Reset();
}

void UTownLevelSubsystem::HideTown()
{
    ReleaseOverview();
    if (StreamingLevel) StreamingLevel->SetShouldBeVisible(false);
    StopAudio();
    ShownTag = FGameplayTag();
    UpdatePersistentVisibility();
}

bool UTownLevelSubsystem::ShowCombatArena(FGameplayTag TownTag)
{
    HideTown();
    if (bArenaRequested && ArenaLoadedTag != TownTag) HideCombatArena();
    ULevelStreamingDynamic* Arena = EnsureArenaLoaded(TownTag, true);
    if (!Arena)
    {
        // EnsureArenaLoaded already reported the missing level. Keep the default arena.
        // 구운 전투 레벨이 없으면 기본 전장을 유지하며 경고는 EnsureArenaLoaded가 남겼습니다.
        HideCombatArena();
        return true;
    }
    bArenaRequested = true;
    if (!Arena->IsLevelVisible()) return false;
    HandleArenaShown();
    return true;
}

void UTownLevelSubsystem::HandleArenaShown()
{
    if (!bArenaRequested || bArenaShown || !ArenaStreamingLevel || !ArenaStreamingLevel->IsLevelVisible()) return;
    bArenaShown = true;
    UpdatePersistentVisibility();
}

void UTownLevelSubsystem::HideCombatArena()
{
    if (ArenaStreamingLevel) ArenaStreamingLevel->SetShouldBeVisible(false);
    bArenaRequested = false;
    bArenaShown = false;
    UpdatePersistentVisibility();
}

ULevelStreamingDynamic* UTownLevelSubsystem::EnsureArenaLoaded(FGameplayTag TownTag, bool bVisible)
{
    UTownThemeDataAsset* Theme = FindTheme(TownTag);
    if (!Theme || Theme->CombatLevel.IsNull())
    {
        // A themed town without a baked combat level is a content gap, so report it once instead of building scenery at runtime.
        // 전투 레벨이 구워지지 않은 테마 마을은 콘텐츠 누락이므로 런타임에 배경을 만들지 않고 한 번 경고합니다.
        if (Theme && !ReportedMissingArenas.Contains(TownTag))
        {
            ReportedMissingArenas.Add(TownTag);
            UE_LOG(LogProjectA, Warning, TEXT("%s 마을의 전투 레벨이 없어 기본 전장을 사용합니다. BakeTownCombatArenas.py로 전투 레벨을 생성하세요."), *TownTag.ToString());
        }
        return nullptr;
    }
    if (ArenaLoadedTag != TownTag)
    {
        if (ArenaStreamingLevel)
        {
            ArenaStreamingLevel->OnLevelShown.RemoveAll(this);
            ArenaStreamingLevel->SetIsRequestingUnloadAndRemoval(true);
            ArenaStreamingLevel = nullptr;
        }
        ArenaLoadedTag = TownTag;
        // Combat levels are baked in persistent world coordinates, so they stream at the origin.
        // 전투 레벨은 퍼시스턴트 레벨의 월드 좌표로 구워 원점에 스트리밍합니다.
        const FString InstanceName = TEXT("TownArena_") + TownTag.GetTagName().ToString().Replace(TEXT("."), TEXT("_"));
        ULevelStreamingDynamic::FLoadLevelInstanceParams Params(GetWorld(), Theme->CombatLevel.ToSoftObjectPath().ToString(), FTransform::Identity);
        Params.OptionalLevelNameOverride = &InstanceName;
        Params.bInitiallyVisible = bVisible;
        bool bSuccess = false;
        ArenaStreamingLevel = ULevelStreamingDynamic::LoadLevelInstance(Params, bSuccess);
        if (!bSuccess || !ArenaStreamingLevel)
        {
            UE_LOG(LogProjectA, Warning, TEXT("Combat level %s for %s could not be streamed."), *Theme->CombatLevel.ToString(), *TownTag.ToString());
            ArenaStreamingLevel = nullptr;
            return nullptr;
        }
        ArenaStreamingLevel->OnLevelShown.AddDynamic(this, &UTownLevelSubsystem::HandleArenaShown);
    }
    if (ArenaStreamingLevel) ArenaStreamingLevel->SetShouldBeVisible(bVisible);
    return ArenaStreamingLevel;
}

void UTownLevelSubsystem::UpdatePersistentVisibility()
{
    const UProjectATownSettings* Settings = GetDefault<UProjectATownSettings>();
    // The preview map has no persistent lighting or arena.
    // 미리보기 맵에는 퍼시스턴트 조명과 전장이 없습니다.
    const bool bTownLighting = LoadedView == ETownView::Visit && ShownTag.IsValid()
        && ActiveTheme && ActiveTheme->bReplacesWorldLighting;
    SetTaggedHidden(HiddenLighting, Settings->WorldLightingTag, bTownLighting || bArenaShown);
    SetTaggedHidden(HiddenFloor, Settings->CombatFloorTag, bArenaShown);
}

void UTownLevelSubsystem::SetTaggedHidden(FHiddenGroup& Group, FName Tag, bool bHidden)
{
    if (Group.bHidden == bHidden) return;
    Group.bHidden = bHidden;
    if (!bHidden)
    {
        for (const FHiddenComponent& Saved : Group.Components)
        {
            if (USceneComponent* Component = Saved.Component.Get()) Component->SetVisibility(Saved.bVisible);
        }
        Group.Components.Reset();
        return;
    }
    ULevel* Persistent = GetWorld()->PersistentLevel;
    for (AActor* Actor : Persistent ? Persistent->Actors : TArray<TObjectPtr<AActor>>())
    {
        if (!Actor || !Actor->ActorHasTag(Tag)) continue;
        Actor->ForEachComponent<USceneComponent>(false, [&Group](USceneComponent* Component)
        {
            Group.Components.Add({Component, Component->GetVisibleFlag()});
            Component->SetVisibility(false);
        });
    }
    // Without tagged actors the scene is lit twice or the floor z-fights; report it once instead of guessing which actors to hide.
    // 태그된 액터가 없으면 조명이 겹치거나 바닥이 겹쳐 보이므로 숨길 액터를 추측하지 않고 한 번 경고합니다.
    if (Group.Components.IsEmpty() && !Group.bReportedMissing)
    {
        Group.bReportedMissing = true;
        UE_LOG(LogProjectA, Warning, TEXT("No persistent actor carries the %s tag; the town or combat level overlaps it."), *Tag.ToString());
    }
}

void UTownLevelSubsystem::StartAudio(const UTownThemeDataAsset& Theme)
{
    StopAudio();
    const TPair<const TSoftObjectPtr<USoundBase>*, float> Entries[] = {{&Theme.AmbientSound, Theme.AmbientVolume}, {&Theme.Music, Theme.MusicVolume}};
    for (const TPair<const TSoftObjectPtr<USoundBase>*, float>& Entry : Entries)
    {
        if (Entry.Key->IsNull()) continue;
        USoundBase* Sound = Entry.Key->LoadSynchronous();
        if (!Sound)
        {
            UE_LOG(LogProjectA, Warning, TEXT("Town sound %s could not be loaded."), *Entry.Key->ToString());
            continue;
        }
        if (UAudioComponent* Audio = UGameplayStatics::SpawnSound2D(GetWorld(), Sound, Entry.Value, 1.f, 0.f, nullptr, false, false)) AudioComponents.Add(Audio);
    }
}

void UTownLevelSubsystem::StopAudio()
{
    for (UAudioComponent* Audio : AudioComponents)
    {
        if (!Audio) continue;
        Audio->Stop();
        Audio->DestroyComponent();
    }
    AudioComponents.Reset();
}
