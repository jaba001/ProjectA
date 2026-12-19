#pragma once

#include "GameFramework/Actor.h"
#include "RenderUtils.h"
#include "SceneView.h"
#include "SceneViewExtension.h"

// Hair cards use temporal dithering. Accumulate only the preview camera without changing global AA or combat views.
// 헤어 카드의 디더링은 미리보기 카메라에서만 시간축으로 합성하고 전역 설정과 전투 화면은 유지합니다.
class FCharacterPreviewViewExtension final : public FWorldSceneViewExtension
{
public:
    FCharacterPreviewViewExtension(const FAutoRegister& AutoRegister, const AActor& Stage) : FWorldSceneViewExtension(AutoRegister, Stage.GetWorld()), StageId(Stage.GetUniqueID())
    {
    }

    virtual void SetupView(FSceneViewFamily& Family, FSceneView& View) override
    {
        if (View.ViewActor.ActorUniqueId != StageId || View.AntiAliasingMethod != AAM_None
            || View.bIsSceneCapture || !View.State || !Family.bRealtimeUpdate) return;
        if (!Family.EngineShowFlags.AntiAliasing || !Family.EngineShowFlags.TemporalAA
            || !Family.EngineShowFlags.PostProcessing || !SupportsGen4TAA(View.GetShaderPlatform())) return;
        View.AntiAliasingMethod = AAM_TemporalAA;
    }

private:
    const uint32 StageId;
};
