#include "Game/Town/TownLevelSubsystem.h"

#include "Components/AudioComponent.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectA.h"

void UTownLevelSubsystem::Deinitialize()
{
    StopAudio();
    if (StreamingLevel) StreamingLevel->OnLevelShown.RemoveAll(this);
    StreamingLevel = nullptr;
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

bool UTownLevelSubsystem::ShowTown(FGameplayTag TownTag)
{
    UTownThemeDataAsset* Theme = FindTheme(TownTag);
    if (!Theme || Theme->Level.IsNull())
    {
        // Towns without their own level keep using buildings placed in the persistent level.
        // 고유 레벨이 없는 마을은 퍼시스턴트 레벨에 배치된 건물을 계속 사용합니다.
        HideTown();
        return true;
    }
    if (LoadedTag != TownTag || !StreamingLevel)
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
        const FString InstanceName = TEXT("TownTheme_") + TownTag.GetTagName().ToString().Replace(TEXT("."), TEXT("_"));
        StreamingLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(GetWorld(), Theme->Level, GetDefault<UProjectATownSettings>()->TownLevelOffset, FRotator::ZeroRotator, bSuccess, InstanceName);
        LoadedTag = TownTag;
        ActiveTheme = Theme;
        if (!bSuccess || !StreamingLevel)
        {
            UE_LOG(LogProjectA, Warning, TEXT("Town level %s for %s could not be streamed."), *Theme->Level.ToString(), *TownTag.ToString());
            StreamingLevel = nullptr;
            return true;
        }
        StreamingLevel->OnLevelShown.AddDynamic(this, &UTownLevelSubsystem::HandleLevelShown);
    }
    StreamingLevel->SetShouldBeVisible(true);
    if (!StreamingLevel->IsLevelVisible()) return false;
    if (ShownTag != TownTag) HandleLevelShown();
    return true;
}

void UTownLevelSubsystem::HandleLevelShown()
{
    if (!StreamingLevel || !StreamingLevel->IsLevelVisible() || !StreamingLevel->ShouldBeVisible() || ShownTag == LoadedTag) return;
    ShownTag = LoadedTag;
    if (ActiveTheme)
    {
        SetWorldLightingHidden(ActiveTheme->bReplacesWorldLighting);
        StartAudio(*ActiveTheme);
    }
    OnTownShown.Broadcast();
}

void UTownLevelSubsystem::HideTown()
{
    if (StreamingLevel) StreamingLevel->SetShouldBeVisible(false);
    SetWorldLightingHidden(false);
    StopAudio();
    ShownTag = FGameplayTag();
}

void UTownLevelSubsystem::SetWorldLightingHidden(bool bHidden)
{
    if (bWorldLightingHidden == bHidden) return;
    bWorldLightingHidden = bHidden;
    if (!bHidden)
    {
        for (const FHiddenComponent& Saved : HiddenLighting)
        {
            if (USceneComponent* Component = Saved.Component.Get()) Component->SetVisibility(Saved.bVisible);
        }
        HiddenLighting.Reset();
        return;
    }
    const FName Tag = GetDefault<UProjectATownSettings>()->WorldLightingTag;
    ULevel* Persistent = GetWorld()->PersistentLevel;
    for (AActor* Actor : Persistent ? Persistent->Actors : TArray<TObjectPtr<AActor>>())
    {
        if (!Actor || !Actor->ActorHasTag(Tag)) continue;
        Actor->ForEachComponent<USceneComponent>(false, [this](USceneComponent* Component)
        {
            HiddenLighting.Add({Component, Component->GetVisibleFlag()});
            Component->SetVisibility(false);
        });
    }
    // Without tagged world lighting the town is lit twice; report it once instead of guessing which actors to hide.
    // 태그된 월드 조명이 없으면 마을이 이중으로 비춰지므로 숨길 액터를 추측하지 않고 한 번 경고합니다.
    if (HiddenLighting.IsEmpty() && !bReportedMissingLighting)
    {
        bReportedMissingLighting = true;
        UE_LOG(LogProjectA, Warning, TEXT("No persistent actor carries the %s tag; town lighting overlaps the world lighting."), *Tag.ToString());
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
