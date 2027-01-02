#include "UI/Gameplay/EncounterResultWidget.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "ProjectA.h"
#include "UI/Combat/CombatAnalysisWidget.h"

void UEncounterResultWidget::InitializeAnalysis()
{
    if (!Button_ShowAnalysis || !AnalysisHost || !ResultFrame)
    {
        UE_LOG(LogProjectA, Warning, TEXT("결과창의 전투 분석 위젯(Button_ShowAnalysis·AnalysisHost)을 확인해 주세요."));
        return;
    }
    Button_ShowAnalysis->SetVisibility(ESlateVisibility::Collapsed);
    AnalysisHost->SetVisibility(ESlateVisibility::Collapsed);
    AnalysisClass = UCombatAnalysisWidget::LoadWidgetClass();
    if (!AnalysisClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("전투 분석 위젯 WBP_CombatAnalysisWidget을 찾지 못했습니다. GenerateUiScaffold로 구워 주세요."));
        return;
    }
    Button_ShowAnalysis->OnClicked.AddUniqueDynamic(this, &UEncounterResultWidget::OpenAnalysis);
}

void UEncounterResultWidget::OpenAnalysis()
{
    if (!AnalysisClass || Report.Units.IsEmpty()) return;
    if (!Analysis)
    {
        Analysis = CreateWidget<UCombatAnalysisWidget>(GetOwningPlayer(), AnalysisClass);
        if (!Analysis) return;
        UOverlaySlot* AnalysisSlot = AnalysisHost->AddChildToOverlay(Analysis);
        AnalysisSlot->SetHorizontalAlignment(HAlign_Fill);
        AnalysisSlot->SetVerticalAlignment(VAlign_Fill);
        Analysis->OnCloseRequested.BindUObject(this, &UEncounterResultWidget::CloseAnalysis);
    }
    UProjectUIAudio::Play(this, EProjectUISound::Open);
    ResultFrame->SetVisibility(ESlateVisibility::Collapsed);
    AnalysisHost->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Analysis->ShowReport(Report, CombatOutcome);
    Analysis->FocusClose();
}

void UEncounterResultWidget::CloseAnalysis()
{
    if (IsActivated() && AnalysisHost->IsVisible()) UProjectUIAudio::Play(this, EProjectUISound::Close);
    AnalysisHost->SetVisibility(ESlateVisibility::Collapsed);
    ResultFrame->SetVisibility(ESlateVisibility::Visible);
    if (IsActivated()) Button_ShowAnalysis->SetUserFocus(GetOwningPlayer());
}
