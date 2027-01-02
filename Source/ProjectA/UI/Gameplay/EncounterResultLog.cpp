#include "UI/Gameplay/EncounterResultWidget.h"
#include "UI/Theme/ProjectUIAudio.h"
#include "UI/Theme/DemonicUITheme.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Overlay.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "ProjectA.h"
#include "UI/Combat/CombatAnalysisWidget.h"
#include "UI/Combat/CombatStatPresentation.h"

namespace
{
    const FColor LogGold(255, 214, 142);
    const FColor LogJade(124, 231, 207);
    const FColor LogCoral(255, 160, 140);
    const FColor LogBlue(150, 204, 248);
    const FColor LogIvory(244, 241, 222);
    const FColor LogMuted(150, 174, 171);

    struct FLogCell
    {
        FString Text;
        FColor Ink = LogIvory;
    };

    FLogCell Amount(float Value, FColor Ink, const TCHAR* Prefix = TEXT(""))
    {
        if (Value <= 0.f) return {TEXT("—"), LogMuted};
        FNumberFormattingOptions Format;
        Format.SetMaximumFractionalDigits(1);
        const FString Number = Value < 0.05f ? TEXT("<0.1") : FText::AsNumber(Value, &Format).ToString();
        return {Prefix + Number, Ink};
    }

    FLogCell Participant(const FCombatReport& Report, int32 Index)
    {
        if (!Report.Units.IsValidIndex(Index)) return {TEXT("상태 효과"), LogMuted};
        // The log, the meter and the analysis name every unit by the same rule.
        // 상세 기록·전투 미터·전투 분석이 같은 규칙으로 유닛 이름을 붙입니다.
        return {CombatStats::UnitName(Report.Units, Index), Report.Units[Index].bEnemy ? LogCoral : LogJade};
    }

    void FillReportRow(UUserWidget& Row, const TArray<FLogCell>& Cells, bool bHeader, int32 Index)
    {
        UBorder* Surface = Cast<UBorder>(Row.GetWidgetFromName(TEXT("RowSurface")));
        const FColor Color = bHeader ? FColor(24, 69, 68) : Index % 2 ? FColor(14, 48, 50) : FColor(8, 35, 39);
        if (Surface) Surface->SetBrushColor(FLinearColor::FromSRGBColor(Color));
        const UDemonicUITheme& Theme = UDemonicUITheme::Get();
        for (int32 Column = 0; Column < Cells.Num(); ++Column)
        {
            UTextBlock* Label = Cast<UTextBlock>(Row.GetWidgetFromName(FName(*FString::Printf(TEXT("Cell%d"), Column))));
            if (!ensure(Label)) continue;
            if (UScaleBox* Fit = Cast<UScaleBox>(Label->GetParent())) Fit->SetStretchDirection(EStretchDirection::DownOnly);
            Theme.StyleText(Label, bHeader);
            Label->SetText(FText::FromString(Cells[Column].Text));
            Label->SetColorAndOpacity(FLinearColor::FromSRGBColor(bHeader ? LogGold : Cells[Column].Ink));
        }
        Row.SetVisibility(ESlateVisibility::HitTestInvisible);
    }
}

void UEncounterResultWidget::InitializeCombatLog()
{
    if (!Button_ShowCombatLog || !Button_CloseCombatLog
        || !Button_LogUnits || !Button_LogActions || !Button_LogEvents
        || !CombatLogFit || !CombatLogHeader || !CombatLogRows
        || !Text_LogNote || !Text_LogCount || !ResultFrame
        || !LogFilterSize || !LogUnitFilter)
    {
        UE_LOG(LogProjectA, Warning, TEXT("결과창의 전투 상세 기록 위젯을 확인해 주세요."));
        return;
    }
    Button_ShowCombatLog->SetVisibility(ESlateVisibility::Collapsed);
    CombatLogFit->SetVisibility(ESlateVisibility::Collapsed);
    ReportRowClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatReportRow.WBP_CombatReportRow_C"));
    if (!ReportRowClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("전투 기록 행 위젯 WBP_CombatReportRow를 찾지 못했습니다."));
        return;
    }
    CombatLogFit->SetStretchDirection(EStretchDirection::DownOnly);
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StylePanel(Cast<UBorder>(GetWidgetFromName(TEXT("CombatLogPanel"))));
    Theme.StyleText(Cast<UTextBlock>(GetWidgetFromName(TEXT("Text_LogTitle"))), true);
    LogUnitFilter->OnSelectionChanged.AddUniqueDynamic(this, &UEncounterResultWidget::HandleLogFilter);
    Button_ShowCombatLog->OnClicked.AddUniqueDynamic(this, &UEncounterResultWidget::OpenCombatLog);
    Button_CloseCombatLog->OnClicked.AddUniqueDynamic(this, &UEncounterResultWidget::CloseCombatLog);
    Button_LogUnits->OnClicked.AddUniqueDynamic(this, &UEncounterResultWidget::ShowLogUnits);
    Button_LogActions->OnClicked.AddUniqueDynamic(this, &UEncounterResultWidget::ShowLogActions);
    Button_LogEvents->OnClicked.AddUniqueDynamic(this, &UEncounterResultWidget::ShowLogEvents);
}

void UEncounterResultWidget::NativeOnDeactivated()
{
    CloseTownChoices();
    RatingStartedAt = -1.0;
    DisplayedRating = INDEX_NONE;
    if (CombatLogFit && CombatLogFit->IsVisible()) CloseCombatLog();
    if (Analysis && AnalysisHost->IsVisible()) CloseAnalysis();
    Super::NativeOnDeactivated();
}

FReply UEncounterResultWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
    const bool bBack = InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::Gamepad_FaceButton_Right;
    if (bBack && CombatLogFit && CombatLogFit->IsVisible())
    {
        CloseCombatLog();
        return FReply::Handled();
    }
    if (bBack && Analysis && AnalysisHost->IsVisible())
    {
        // Back leaves the unit breakdown first and the analysis second.
        // 뒤로 가기는 먼저 유닛 상세를 닫고 그다음 전투 분석을 닫습니다.
        if (Analysis->StepBack()) Analysis->FocusClose();
        else CloseAnalysis();
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void UEncounterResultWidget::OpenCombatLog()
{
    if (!ReportRowClass || Report.Units.IsEmpty()) return;
    LogUnitFilter->ClearOptions();
    LogUnitFilter->AddOption(TEXT("전체 유닛"));
    for (int32 Index = 0; Index < Report.Units.Num(); ++Index)
    {
        const TCHAR* Team = Report.Units[Index].bEnemy ? TEXT("적군") : TEXT("아군");
        LogUnitFilter->AddOption(FString::Printf(TEXT("%s · %s"), Team, *Participant(Report, Index).Text));
    }
    LogUnitFilter->SetSelectedIndex(0);
    UProjectUIAudio::Play(this, EProjectUISound::Open);
    ResultFrame->SetVisibility(ESlateVisibility::Collapsed);
    CombatLogFit->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    ShowLogUnits();
    Button_CloseCombatLog->SetUserFocus(GetOwningPlayer());
}

void UEncounterResultWidget::CloseCombatLog()
{
    if (IsActivated() && CombatLogFit->IsVisible()) UProjectUIAudio::Play(this, EProjectUISound::Close);
    CombatLogFit->SetVisibility(ESlateVisibility::Collapsed);
    ResultFrame->SetVisibility(ESlateVisibility::Visible);
    CombatLogHeader->ClearChildren();
    CombatLogRows->ClearChildren();
    if (IsActivated()) Button_ShowCombatLog->SetUserFocus(GetOwningPlayer());
}

void UEncounterResultWidget::ShowLogUnits()
{
    PresentCombatLog(ELogPage::Units);
}

void UEncounterResultWidget::ShowLogActions()
{
    PresentCombatLog(ELogPage::Actions);
}

void UEncounterResultWidget::ShowLogEvents()
{
    PresentCombatLog(ELogPage::Events);
}

void UEncounterResultWidget::HandleLogFilter(FString Value, ESelectInfo::Type SelectionType)
{
    if (CombatLogFit->IsVisible() && ActiveLogPage != ELogPage::Units) PresentCombatLog(ActiveLogPage);
}

void UEncounterResultWidget::PresentCombatLog(ELogPage Page)
{
    ActiveLogPage = Page;
    const bool bUnits = Page == ELogPage::Units;
    const bool bEvents = Page == ELogPage::Events;
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    LogFilterSize->SetVisibility(bUnits ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    Theme.StyleButton(Button_LogUnits, bUnits);
    Theme.StyleButton(Button_LogActions, Page == ELogPage::Actions);
    Theme.StyleButton(Button_LogEvents, bEvents);
    CombatLogHeader->ClearChildren();
    CombatLogRows->ClearChildren();
    CombatLogRows->ScrollToStart();
    const auto AddRow = [this](const TArray<FLogCell>& Cells, bool bHeader = false)
    {
        UUserWidget* Row = CreateWidget<UUserWidget>(this, ReportRowClass);
        if (!ensure(Row)) return;
        FillReportRow(*Row, Cells, bHeader, CombatLogRows->GetChildrenCount());
        if (bHeader) CombatLogHeader->AddChildToVerticalBox(Row);
        else CombatLogRows->AddChild(Row);
    };
    int32 Enemies = 0;
    for (const FCombatReportUnit& Unit : Report.Units) if (Unit.bEnemy) ++Enemies;
    const FString Count = FString::Printf(TEXT("아군 %d명   ·   적군 %d명   ·   총 %d건"), Report.Units.Num() - Enemies, Enemies, Report.TotalEvents);
    Text_LogCount->SetText(FText::FromString(Count));
    if (bUnits)
    {
        AddRow({{TEXT("진영")}, {TEXT("유닛")}, {TEXT("가한 피해")}, {TEXT("받은 피해")}, {TEXT("흡수")}, {TEXT("회복 제공")}, {TEXT("보호막 제공")}, {TEXT("처치")}}, true);
        const TArray<FCombatReportTotals> Totals = Report.Totals();
        for (int32 Index = 0; Index < Report.Units.Num(); ++Index)
        {
            const bool bEnemy = Report.Units[Index].bEnemy;
            const FCombatReportTotals& Unit = Totals[Index];
            AddRow({{bEnemy ? TEXT("적군") : TEXT("아군"), bEnemy ? LogCoral : LogJade}, Participant(Report, Index), Amount(Unit.Dealt, LogGold), Amount(Unit.Taken, LogCoral),
                Amount(Unit.Absorbed, LogBlue), Amount(Unit.Healing, LogJade), Amount(Unit.Shield, LogBlue), Amount(Unit.Kills, LogIvory)});
        }
        Text_LogNote->SetText(FText::FromString(TEXT("피해는 실제로 줄어든 체력입니다. 보호막으로 막은 양은 흡수에, 자신과 아군에게 준 회복과 보호막은 제공량에 포함됩니다.")));
        return;
    }
    AddRow({{bEvents ? TEXT("시점") : TEXT("횟수")}, {TEXT("사용자")}, {TEXT("공격 · 효과")}, {TEXT("대상")}, {TEXT("피해")}, {TEXT("흡수")}, {TEXT("회복 · 보호막")}, {TEXT("처치")}}, true);
    const int32 Selected = LogUnitFilter->GetSelectedIndex() - 1;
    const auto AddImpact = [this, &AddRow, Selected](const FCombatReportLine& Line, const FString& First, float Value, float Absorbed, int32 Kills)
    {
        if (Selected >= 0 && Line.Source != Selected
            && Line.Target != Selected) return;
        const bool bHeal = Line.Kind == ECombatReportKind::Heal;
        const bool bDamage = Line.Kind == ECombatReportKind::Damage;
        const FLogCell Support = Amount(bDamage ? 0.f : Value, bHeal ? LogJade : LogBlue, bHeal ? TEXT("회복 +") : TEXT("보호막 +"));
        AddRow({{First, LogIvory}, Participant(Report, Line.Source), {Line.Action}, Participant(Report, Line.Target), Amount(bDamage ? Value : 0.f, LogGold), Amount(Absorbed, LogBlue),
            Support, Amount(Kills, LogCoral)});
    };
    FString Note;
    if (bEvents)
    {
        for (const FCombatReportEvent& Event : Report.Events)
        {
            if (!Report.Lines.IsValidIndex(Event.Line)) continue;
            const FString When = Report.bAutoBattle ? FString::Printf(TEXT("%.2f초"), Event.Seconds) : FString::Printf(TEXT("%dR %.2f초"), Event.Round, Event.Seconds);
            AddImpact(Report.Lines[Event.Line], When, Event.Amount, Event.Absorbed, Event.bKill ? 1 : 0);
        }
        if (Report.TotalEvents > Report.Events.Num()) Note = FString::Printf(TEXT("최근 %d건만 표시합니다. 합계는 전체 전투 기준입니다."), Report.Events.Num());
        else Note = TEXT("전투 중 체력과 보호막이 실제로 변한 순서입니다.");
    }
    else
    {
        for (const FCombatReportLine& Line : Report.Lines) AddImpact(Line, FString::Printf(TEXT("%d회"), Line.Count), Line.Amount, Line.Absorbed, Line.Kills);
        Note = TEXT("횟수는 대상별로 집계하며 연속 공격은 타격마다 셉니다.");
    }
    if (CombatLogRows->GetChildrenCount() == 0) Note += TEXT("   해당 기록이 없습니다.");
    else if (Selected >= 0) Note += TEXT("   선택한 유닛이 주거나 받은 효과만 표시합니다.");
    Text_LogNote->SetText(FText::FromString(Note));
}
