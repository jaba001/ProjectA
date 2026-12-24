#pragma once

#include "CoreMinimal.h"
#include "PreviewScene.h"

class AUnitBase;
class USceneCaptureComponent2D;
class UTexture2D;
class UTextureRenderTarget2D;
struct FCharacterAppearanceSelection;
struct FRunEquipmentVisual;
struct FGameplayTagContainer;
struct FRunPartyMember;

// Share the authored stage between the party inventory and the PvP lineup, without borrowing live combat actors.
// 인벤토리와 PvP 대진표는 같은 촬영 무대를 사용하며 실제 전투 캐릭터를 건드리지 않습니다.
struct FSnapshotPortraitSession
{
    static TSharedPtr<FSnapshotPortraitSession> Create(int32 Count);
    AUnitBase* Pose(TSubclassOf<AUnitBase> Class, const FCharacterAppearanceSelection& Appearance, bool bHasLoadout, const TArray<FRunEquipmentVisual>& Visuals, const FGameplayTagContainer& TownEffects) const;
    AUnitBase* PoseMember(TSubclassOf<AUnitBase> Class, const FRunPartyMember& Member, FText& Error) const;
    UTextureRenderTarget2D* AddModel(int32 Index, AUnitBase& Model, FIntPoint Size, bool bFullBody = false);
    bool Photograph(int32 Index, UTextureRenderTarget2D* Target) const;
    void BeginStreaming();
    bool IsStreaming();

private:
    bool RequestDetails();
    FPreviewScene Studio{FPreviewScene::ConstructionValues().SetEditor(false).SetTransactional(false).SetCreateDefaultLighting(false)};
    TSet<TWeakObjectPtr<UTexture2D>> Textures;
    TSet<TWeakObjectPtr<UMaterialInterface>> Materials;
    double Started = 0.0;
    TWeakObjectPtr<USceneCaptureComponent2D> Camera;
    TArray<TWeakObjectPtr<AUnitBase>> Models;
};
