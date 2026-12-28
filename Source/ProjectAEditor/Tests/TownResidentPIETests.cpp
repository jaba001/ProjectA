#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimationAsset.h"
#include "Animation/SkeletalMeshActor.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Town/TownBuilding.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownResidentPartComponent.h"
#include "GameFramework/PlayerController.h"
#include "Slate/SceneViewport.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"

namespace
{
    class FTownResidentReview final : public IAutomationLatentCommand
    {
    public:
        explicit FTownResidentReview(FAutomationTestBase* InTest) : Test(InTest) {}

        virtual bool Update() override
        {
            const double Now = FPlatformTime::Seconds();
            if (Now - Started > 120.0)
            {
                Test->AddError(TEXT("황금밀밭 주민 검사 시간 초과"));
                return true;
            }
            UWorld* World = GEditor->PlayWorld;
            APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
            auto* Towns = World ? World->GetSubsystem<UTownLevelSubsystem>() : nullptr;
            if (!Controller || !Towns) return false;
            if (Views.IsEmpty())
            {
                if (!Towns->ShowTown(RunTownLayout::GetBasicTownTag())) return false;
                // The offscreen editor dock changes aspect ratio with its layout. Capture a fixed game frame.
                // 오프스크린 에디터의 도킹 배치에 관계없이 일정한 화면비로 게임을 촬영한다.
                if (FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")) && World->GetGameViewport())
                {
                    if (FSceneViewport* View = World->GetGameViewport()->GetGameViewport()) View->SetFixedViewportSize(2560, 1440);
                }
                CheckResidents(World);
                for (TActorIterator<ATownBuilding> It(World); It; ++It)
                {
                    if (It->IsDeparture()) continue;
                    const int32 Index = It->IsShop() ? It->GetSlotIndex() : It->IsInn() ? 7 : It->IsQuestGiver() ? 8 : 9;
                    Views.Add(Index, *It);
                }
                if (!Test->TestEqual(TEXT("마을 주민 카메라 수"), Views.Num(), 9)) return true;
            }
            if (FScreenshotRequest::IsScreenshotRequested()) return false;
            // Skip the closed shop slot, which has no resident.
            // 주민이 없는 닫힌 상점 슬롯은 건너뛴다.
            while (IndexToShow < 10 && !Views.Contains(IndexToShow)) ++IndexToShow;
            if (IndexToShow == 10) return true;
            ATownBuilding* Building = Views.FindRef(IndexToShow).Get();
            if (!Test->TestNotNull(TEXT("주민 카메라"), Building)) return true;
            if (!Shown)
            {
                Controller->SetViewTarget(Building);
                Shown = Now;
                ViewFrames = 0;
                return false;
            }
            // Wait for streaming and temporal hair coverage before capturing the actual game camera.
            // 게임 카메라에서 텍스처 스트리밍과 머리카락의 시간축 합성이 안정된 뒤 캡처한다.
            ++ViewFrames;
            if (ViewFrames < 12 || Now - Shown < 1.5) return false;
            Test->TestTrue(TEXT("주민 카메라 활성화"), Controller->GetViewTarget() == Building);
            const FString Name = FString::Printf(TEXT("Automation/TownResidents/WheatField_%d.png"), IndexToShow);
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / Name), false, false);
            ++IndexToShow;
            Shown = 0.0;
            return false;
        }

    private:
        void CheckResidents(UWorld* World)
        {
            TSet<USkeletalMesh*> Faces;
            int32 Count = 0;
            int32 Smiths = 0;
            for (TActorIterator<ASkeletalMeshActor> It(World); It; ++It)
            {
                TInlineComponentArray<UTownResidentPartComponent*> Parts(*It);
                auto* Body = It->GetSkeletalMeshComponent();
                if (It->GetActorLabel() == TEXT("WheatField_Slot0_Keeper"))
                {
                    ++Smiths;
                    ++Count;
                    USkeletalMesh* Smith = Body->GetSkeletalMeshAsset();
                    Test->TestTrue(TEXT("무기 상인 단일 전신 표시"), Body->IsVisible() && Parts.IsEmpty());
                    Test->TestEqual(TEXT("대장장이 전신 메시"), GetPathNameSafe(Smith), FString(TEXT("/Game/User_JeHoon/Town/Residents/WheatField/SK_WheatSmith.SK_WheatSmith")));
                    UAnimationAsset* Idle = Body->AnimationData.AnimToPlay.Get();
                    Test->TestEqual(TEXT("검을 살피는 동작"), GetPathNameSafe(Idle), FString(TEXT("/Game/User_JeHoon/Town/Residents/WheatField/AS_Smith_Inspect.AS_Smith_Inspect")));
                    if (Smith) Faces.Add(Smith);
                    continue;
                }
                if (Parts.IsEmpty()) continue;
                ++Count;
                Test->TestFalse(TEXT("포즈 전용 몸체 숨김"), Body->IsVisible());
                Test->TestTrue(TEXT("ROG 인체 사용"), GetPathNameSafe(Body->GetSkeletalMeshAsset()).StartsWith(TEXT("/Game/ROG_Modular_Armor/")));
                Test->TestTrue(TEXT("얼굴과 상하의, 신발, 장갑을 갖춘 주민"), Parts.Num() >= 5);
                bool bShortSleeves = false;
                bool bBareArms = false;
                for (UTownResidentPartComponent* Part : Parts)
                {
                    const FString MeshName = GetNameSafe(Part->GetSkeletalMeshAsset());
                    bShortSleeves |= MeshName.StartsWith(TEXT("SK_Chest2_"));
                    if (MeshName == TEXT("SK_Manny_Arms") || MeshName == TEXT("SK_Quinn_Arms"))
                    {
                        bBareArms = true;
                        Test->TestTrue(TEXT("맨팔에 주민의 피부색 적용"), Part->Palette && !Part->SkinToneId.IsNone());
                        Test->TestTrue(TEXT("맨팔 표시와 포즈 연결"), Part->IsVisible() && Part->LeaderPoseComponent.Get() == Body);
                        continue;
                    }
                    Test->TestTrue(TEXT("플레이 시 복장 표시와 포즈 연결"), Part->IsVisible() && Part->LeaderPoseComponent.Get() == Body);
                    if (Part->Palette && Part->GetSkeletalMeshAsset()) Faces.Add(Part->GetSkeletalMeshAsset());
                }
                Test->TestEqual(*FString::Printf(TEXT("%s 반소매 옷과 맨팔"), *It->GetActorLabel()), bBareArms, bShortSleeves);
            }
            Test->TestEqual(TEXT("황금밀밭 무기 상인 수"), Smiths, 1);
            Test->TestEqual(TEXT("황금밀밭 인간 주민 수"), Count, 9);
            Test->TestEqual(TEXT("황금밀밭 주민의 서로 다른 얼굴 수"), Faces.Num(), 9);
        }

        FAutomationTestBase* Test;
        TMap<int32, TWeakObjectPtr<ATownBuilding>> Views;
        int32 IndexToShow = 0;
        int32 ViewFrames = 0;
        double Started = FPlatformTime::Seconds();
        double Shown = 0.0;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownResidentPIETest, "ProjectA.Town.ResidentPortraits", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownResidentPIETest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FTownResidentReview(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
