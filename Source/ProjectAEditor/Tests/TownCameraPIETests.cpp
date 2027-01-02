#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TodoReviewWindowPlacement.h"
#include "Camera/PlayerCameraManager.h"
#include "Controller/GameplayPlayerController.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Game/Town/TownBuilding.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    // A listen server reassigns the blend target from a timer, even when the target's level left the world during the blend.
    // 리슨 서버는 전환 도중 대상의 레벨이 월드에서 빠졌어도 타이머로 카메라 대상을 다시 지정합니다.
    struct FTownCameraCheck
    {
        explicit FTownCameraCheck(FAutomationTestBase* InTest) : Test(InTest)
        {
        }

        bool Update()
        {
            AGameplayPlayerController* Host = nullptr;
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                UWorld* World = Context.World();
                if (Context.WorldType == EWorldType::PIE && World && World->GetNetMode() == NM_ListenServer) Host = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
            }
            if (!Host || !Host->PlayerCameraManager) return false;
            if (bBlending)
            {
                bLeftWorld |= Building.IsValid() && !Building->GetWorld() && Host->PlayerCameraManager->PendingViewTarget.Target == Building.Get();
                if (Host->PlayerCameraManager->PendingViewTarget.Target) return false;
                Test->TestTrue(TEXT("카메라 전환 중 건물의 레벨이 월드에서 빠짐"), bLeftWorld);
                Test->TestTrue(TEXT("빠진 건물로도 전환이 안전하게 끝남"), Host->PlayerCameraManager->ViewTarget.Target == Building.Get());
                return true;
            }
            UTownLevelSubsystem* Towns = Host->GetWorld()->GetSubsystem<UTownLevelSubsystem>();
            if (!Theme.IsValid())
            {
                for (const TSoftObjectPtr<UTownThemeDataAsset>& Entry : GetDefault<UProjectATownSettings>()->Themes)
                {
                    UTownThemeDataAsset* Candidate = Entry.LoadSynchronous();
                    if (!Candidate || Candidate->Level.IsNull()) continue;
                    Theme.Reset(Candidate);
                    break;
                }
                if (!Test->TestTrue(TEXT("고유 레벨이 있는 마을"), Theme.IsValid())) return true;
            }
            if (!Towns->ShowTown(Theme->TownTag)) return false;
            for (TActorIterator<ATownBuilding> It(Host->GetWorld()); It; ++It)
            {
                if (!It->IsDeparture() && It->GetLevel() != Host->GetWorld()->PersistentLevel) Building = *It;
            }
            if (!Test->TestTrue(TEXT("마을 레벨의 건물"), Building.IsValid())) return true;
            Host->SetViewTargetWithBlend(Building.Get(), 3.f);
            Towns->HideTown();
            bBlending = true;
            return false;
        }

        FAutomationTestBase* Test;
        TStrongObjectPtr<UTownThemeDataAsset> Theme;
        TWeakObjectPtr<ATownBuilding> Building;
        bool bBlending = false;
        bool bLeftWorld = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownCameraPIETest, "ProjectA.TownCameraPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownCameraPIETest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]()
    {
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings(DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
        Settings->SetPlayNetMode(PIE_ListenServer);
        Settings->SetPlayNumberOfClients(1);
        Settings->SetRunUnderOneProcess(true);
        Settings->bLaunchSeparateServer = false;
        if (!TodoReviewWindowPlacement::Configure(this, Settings.Get())) return true;
        FRequestPlaySessionParams Params;
        Params.EditorPlaySettings = Settings.Get();
        Params.SessionDestination = EPlaySessionDestinationType::InProcess;
        Params.WorldType = EPlaySessionWorldType::PlayInEditor;
        Params.bAllowOnlineSubsystem = false;
        Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Core/Town");
        GEditor->RequestPlaySession(Params);
        return true;
    }));
    const TSharedRef<FTownCameraCheck> Check = MakeShared<FTownCameraCheck>(this);
    ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Check]() { return Check->Update(); }, [this]() { AddError(TEXT("마을 카메라 PIE 시간 초과")); return true; }, 60.f));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
