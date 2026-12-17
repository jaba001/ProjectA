#include "PvpPortraitStageBake.h"

#include "AssetToolsModule.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SceneComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/Scene.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/TextureCube.h"
#include "Factories/BlueprintFactory.h"
#include "FileHelpers.h"
#include "GameFramework/Actor.h"
#include "IAssetTools.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

namespace
{
    void ConfigurePortraitLight(UDirectionalLightComponent* Light, FRotator Rotation, float Intensity, float Temperature, bool bShadows)
    {
        Light->Modify();
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocationAndRotation(FVector(0.0, 0.0, 500.0), Rotation);
        Light->SetIntensity(Intensity);
        Light->SetUseTemperature(true);
        Light->SetTemperature(Temperature);
        Light->SetCastShadows(bShadows);
    }

    void ConfigurePortraitCapture(USceneCaptureComponent2D* Capture)
    {
        // The stage origin marks the head joint. Allow space above the face for hair and helmets.
        // 무대 원점을 머리 관절에 맞추고 얼굴 위에 머리카락과 투구를 위한 공간을 둡니다.
        const FVector Center(0.0, 0.0, 5.0);
        const FVector Direction = FRotator(1.0, 17.0, 0.0).Vector();
        const double Distance = 37.5 / FMath::Tan(FMath::DegreesToRadians(15.0));
        Capture->Modify();
        Capture->SetMobility(EComponentMobility::Movable);
        Capture->SetRelativeLocationAndRotation(Center + Direction * Distance, (-Direction).Rotation());
        Capture->ProjectionType = ECameraProjectionMode::Perspective;
        Capture->FOVAngle = 30.0f;
        Capture->TextureTarget = nullptr;
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->bOverrideVirtualTextureThrottle = true;
        Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
        Capture->PostProcessBlendWeight = 1.0f;
        FPostProcessSettings& Settings = Capture->PostProcessSettings;
        Settings.bOverride_AutoExposureMethod = true;
        Settings.AutoExposureMethod = AEM_Manual;
        Settings.bOverride_AutoExposureBias = true;
        Settings.AutoExposureBias = 10.9f;
        Settings.bOverride_MotionBlurAmount = true;
        Settings.MotionBlurAmount = 0.0f;
        Settings.bOverride_DynamicGlobalIlluminationMethod = true;
        Settings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
        Settings.bOverride_ReflectionMethod = true;
        Settings.ReflectionMethod = EReflectionMethod::None;
        Settings.bOverride_AmbientCubemapIntensity = true;
        Settings.AmbientCubemap = LoadObject<UTextureCube>(nullptr, TEXT("/Engine/MapTemplates/Sky/DaylightAmbientCubemap.DaylightAmbientCubemap"));
        Settings.AmbientCubemapIntensity = 1.1f;
        Settings.bOverride_ColorOffset = true;
        Settings.ColorOffset = FVector4(0.053, 0.076, 0.094, 0.0);
        Settings.bOverride_VignetteIntensity = true;
        Settings.VignetteIntensity = 0.6f;
    }
}

bool BakePvpPortraitStage(bool bReplace)
{
    const FString Folder = TEXT("/Game/User_JeHoon/Blueprint/UI");
    const FString Name = TEXT("BP_PvpPortraitStage");
    const FString Path = Folder / Name;
    const TCHAR* Marker = TEXT("ProjectA.PvpPortraitStage");
    const TCHAR* Owner = TEXT("PvpPortraitStageBake");
    UPackage* Loaded = FindPackage(nullptr, *Path);
    const bool bExisting = Loaded || FPackageName::DoesPackageExist(Path);
    UBlueprint* BP = nullptr;
    if (bExisting)
    {
        BP = LoadObject<UBlueprint>(nullptr, *(Path + TEXT(".") + Name));
        if (!BP || BP->GetOutermost()->GetName() != Path ||
            BP->ParentClass != AActor::StaticClass())
        {
            UE_LOG(LogTemp, Error, TEXT("PvP 초상화 무대 경로에 다른 에셋이 있습니다. %s"), *Path);
            return false;
        }
        if (!bReplace)
        {
            return BP->GeneratedClass != nullptr && BP->Status != BS_Error;
        }
        UPackage* Package = BP->GetOutermost();
        if (Package->IsDirty() || Package->GetMetaData().GetValue(BP, Marker) != Owner)
        {
            UE_LOG(LogTemp, Error, TEXT("저장되지 않은 변경이 있거나 이 도구가 생성하지 않은 초상화 무대를 보존합니다. %s"), *Path);
            return false;
        }
    }
    else
    {
        UBlueprintFactory* Factory = NewObject<UBlueprintFactory>();
        Factory->ParentClass = AActor::StaticClass();
        Factory->BlueprintType = BPTYPE_Normal;
        IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
        BP = Cast<UBlueprint>(Tools.CreateAsset(Name, Folder, UBlueprint::StaticClass(), Factory));
    }

    USimpleConstructionScript* SCS = BP ? BP->SimpleConstructionScript.Get() : nullptr;
    if (!SCS)
    {
        return false;
    }
    USCS_Node* Root = bExisting ? SCS->FindSCSNode(TEXT("PortraitRoot")) : SCS->CreateNode(USceneComponent::StaticClass(), TEXT("PortraitRoot"));
    if (!Root || !Root->ComponentTemplate ||
        Root->ComponentTemplate->GetClass() != USceneComponent::StaticClass() ||
        (bExisting && !SCS->GetRootNodes().Contains(Root)))
    {
        UE_LOG(LogTemp, Error, TEXT("PvP 초상화 무대의 루트 구성을 확인하세요. %s"), *Path);
        return false;
    }
    if (!bExisting)
    {
        SCS->AddNode(Root);
    }

    // Update only original children in place. 기존 자식 구성 요소만 제자리에서 갱신한다.
    auto GetComponent = [SCS, Root, bExisting](UClass* Type, FName NodeName) -> UActorComponent*
    {
        USCS_Node* Node = bExisting ? SCS->FindSCSNode(NodeName) : SCS->CreateNode(Type, NodeName);
        if (!Node || !Node->ComponentTemplate ||
            Node->ComponentTemplate->GetClass() != Type ||
            (bExisting && !Root->GetChildNodes().Contains(Node)))
        {
            return nullptr;
        }
        if (!bExisting)
        {
            Root->AddChildNode(Node);
        }
        return Node->ComponentTemplate.Get();
    };
    USceneCaptureComponent2D* Capture = Cast<USceneCaptureComponent2D>(GetComponent(USceneCaptureComponent2D::StaticClass(), TEXT("PortraitCapture")));
    UDirectionalLightComponent* Key = Cast<UDirectionalLightComponent>(GetComponent(UDirectionalLightComponent::StaticClass(), TEXT("KeyLight")));
    UDirectionalLightComponent* Fill = Cast<UDirectionalLightComponent>(GetComponent(UDirectionalLightComponent::StaticClass(), TEXT("FillLight")));
    UDirectionalLightComponent* Rim = Cast<UDirectionalLightComponent>(GetComponent(UDirectionalLightComponent::StaticClass(), TEXT("RimLight")));
    if (!Capture || !Key ||
        !Fill || !Rim)
    {
        UE_LOG(LogTemp, Error, TEXT("PvP 초상화 무대의 카메라와 조명 구성을 확인하세요. %s"), *Path);
        return false;
    }
    BP->Modify();
    USceneComponent* SceneRoot = CastChecked<USceneComponent>(Root->ComponentTemplate);
    SceneRoot->Modify();
    SceneRoot->SetMobility(EComponentMobility::Movable);
    SceneRoot->SetRelativeTransform(FTransform::Identity);
    ConfigurePortraitCapture(Capture);
    ConfigurePortraitLight(Key, FRotator(-29.0, -143.0, 0.0), 13.0f, 5350.0f, true);
    ConfigurePortraitLight(Fill, FRotator(4.0, 144.0, 0.0), 7.5f, 7100.0f, false);
    ConfigurePortraitLight(Rim, FRotator(-22.0, 34.0, 0.0), 14.0f, 8400.0f, false);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error || !BP->GeneratedClass)
    {
        return false;
    }
    BP->GetOutermost()->GetMetaData().SetValue(BP, Marker, Owner);
    BP->MarkPackageDirty();
    return UEditorLoadingAndSavingUtils::SavePackages({BP->GetOutermost()}, false);
}
