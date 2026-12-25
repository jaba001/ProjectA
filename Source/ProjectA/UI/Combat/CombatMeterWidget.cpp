#include "UI/Combat/CombatMeterWidget.h"

#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Misc/ConfigCacheIni.h"
#include "ProjectA.h"
#include "UI/Combat/CombatPortraitSubsystem.h"
#include "UI/Combat/CombatStatRowWidget.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    const TCHAR* const MeterSection = TEXT("ProjectA.CombatMeter");

    // The last view state, kept for the session even when an isolated save slot must not touch the player's settings.
    // 마지막 표시 상태이며 분리한 저장 슬롯이 사용자 설정을 건드릴 수 없을 때에도 실행 중에는 유지합니다.
    struct FMeterState
    {
        int32 Metric = 0;
        bool bEnemies = false;
        bool bFolded = false;
    };
    FMeterState Remembered;

    bool CanPersist(const UUserWidget& Widget)
    {
        const UGameInstance* Game = Widget.GetGameInstance();
        const URunStateSubsystem* Run = Game ? Game->GetSubsystem<URunStateSubsystem>() : nullptr;
        return Run && !Run->GetLocalRatingProfileSlot().IsEmpty();
    }

    bool SameTotals(const TArray<FCombatReportTotals>& A, const TArray<FCombatReportTotals>& B)
    {
        if (A.Num() != B.Num()) return false;
        for (int32 Index = 0; Index < A.Num(); ++Index)
        {
            const FCombatReportTotals& L = A[Index];
            const FCombatReportTotals& R = B[Index];
            if (L.Dealt != R.Dealt || L.Taken != R.Taken || L.Absorbed != R.Absorbed
                || L.Healing != R.Healing || L.Shield != R.Shield || L.Kills != R.Kills) return false;
        }
        return true;
    }
}

TSubclassOf<UCombatMeterWidget> UCombatMeterWidget::LoadWidgetClass()
{
    return LoadClass<UCombatMeterWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatMeterWidget.WBP_CombatMeterWidget_C"));
}

void UCombatMeterWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (CanPersist(*this))
    {
        GConfig->GetInt(MeterSection, TEXT("Metric"), Remembered.Metric, GGameUserSettingsIni);
        GConfig->GetBool(MeterSection, TEXT("Enemies"), Remembered.bEnemies, GGameUserSettingsIni);
        GConfig->GetBool(MeterSection, TEXT("Folded"), Remembered.bFolded, GGameUserSettingsIni);
    }
    Metric = static_cast<ECombatStatMetric>(FMath::Clamp(Remembered.Metric, 0, CombatStats::MetricCount - 1));
    bEnemies = Remembered.bEnemies;
    bFolded = Remembered.bFolded;
    RowClass = LoadClass<UCombatStatRowWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatMeterRow.WBP_CombatMeterRow_C"));
    if (!RowClass || !RowsHost) UE_LOG(LogProjectA, Warning, TEXT("전투 미터의 행 위젯 WBP_CombatMeterRow 또는 RowsHost를 찾지 못했습니다."));
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleHud(MeterPanel);
    Theme.StyleText(Text_Metric, true);
    Theme.StyleText(Text_TotalLabel);
    Theme.StyleText(Text_Total, true);
    Theme.StyleButton(Button_Team);
    Theme.StyleButton(Button_Fold);
    CombatStats::StyleFlatButton(Button_Previous);
    CombatStats::StyleFlatButton(Button_Next);
    if (Button_Previous) Button_Previous->OnClicked.AddUniqueDynamic(this, &UCombatMeterWidget::HandlePrevious);
    if (Button_Next) Button_Next->OnClicked.AddUniqueDynamic(this, &UCombatMeterWidget::HandleNext);
    if (Button_Team) Button_Team->OnClicked.AddUniqueDynamic(this, &UCombatMeterWidget::HandleTeam);
    if (Button_Fold) Button_Fold->OnClicked.AddUniqueDynamic(this, &UCombatMeterWidget::HandleFold);
    SetVisibility(ESlateVisibility::Collapsed);
    PresentHeader();
}

void UCombatMeterWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (!bMoving) return;
    bMoving = false;
    for (UCombatStatRowWidget* Row : Rows)
    {
        if (Row && Row->GetVisibility() != ESlateVisibility::Collapsed) bMoving |= Row->Advance(InDeltaTime);
    }
}

void UCombatMeterWidget::Refresh(const ACombatRoundCoordinator* Coordinator)
{
    if (!IsValid(Coordinator) || Coordinator->GetLiveUnits().IsEmpty())
    {
        SetVisibility(ESlateVisibility::Collapsed);
        return;
    }
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    const FCombatRoundView& View = Coordinator->GetView();
    const TArray<FCombatReportUnit>& LiveUnits = Coordinator->GetLiveUnits();
    UCombatPortraitSubsystem* Portraits = GetGameInstance()->GetSubsystem<UCombatPortraitSubsystem>();
    Portraits->Prepare(*Coordinator);
    TArray<bool> NowDead;
    NowDead.Reserve(LiveUnits.Num());
    for (int32 Index = 0; Index < LiveUnits.Num(); ++Index) NowDead.Add(View.Units.IsValidIndex(Index) && View.Units[Index].HP <= 0.f);
    const bool bNewCombat = View.CombatId != CombatId || LiveUnits.Num() != Units.Num();
    const bool bNewPortraits = Portraits->GetRevision() != PortraitRevision;
    if (!bNewCombat && !bNewPortraits && NowDead == Dead && SameTotals(Coordinator->GetLiveTotals(), Totals)) return;
    if (bNewCombat || bNewPortraits) PortraitShown.Reset();
    PortraitRevision = Portraits->GetRevision();
    CombatId = View.CombatId;
    Units = LiveUnits;
    Totals = Coordinator->GetLiveTotals();
    Dead = MoveTemp(NowDead);
    Present(bNewCombat);
}

UCombatStatRowWidget* UCombatMeterWidget::FindOrAddRow(int32 Unit)
{
    if (!RowClass || !RowsHost || Unit < 0) return nullptr;
    if (Rows.Num() <= Unit) Rows.SetNum(Unit + 1);
    if (Rows[Unit]) return Rows[Unit];
    UCombatStatRowWidget* Row = CreateWidget<UCombatStatRowWidget>(this, RowClass);
    if (!Row) return nullptr;
    UOverlaySlot* RowSlot = RowsHost->AddChildToOverlay(Row);
    RowSlot->SetHorizontalAlignment(HAlign_Fill);
    RowSlot->SetVerticalAlignment(VAlign_Top);
    Row->SetVisibility(ESlateVisibility::Collapsed);
    Rows[Unit] = Row;
    return Row;
}

void UCombatMeterWidget::PresentHeader()
{
    if (Text_Metric) Text_Metric->SetText(CombatStats::MetricLabel(Metric));
    if (Text_Metric) Text_Metric->SetColorAndOpacity(CombatStats::MetricColor(Metric));
    if (Image_Metric) CombatStats::SetMetricIcon(Image_Metric, Metric, Image_Metric->GetBrush().GetImageSize().X);
    if (Text_Team) Text_Team->SetText(FText::FromString(bEnemies ? TEXT("적군") : TEXT("아군")));
    if (Text_Fold) Text_Fold->SetText(FText::FromString(bFolded ? TEXT("펼치기") : TEXT("접기")));
    if (MeterBody) MeterBody->SetVisibility(bFolded ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
}

void UCombatMeterWidget::Present(bool bSnap)
{
    PresentHeader();
    TArray<CombatStats::FEntry> Entries;
    const float Total = CombatStats::RankTeam(Units, Totals, bEnemies, Metric, Entries);
    const float Top = Entries.IsEmpty() ? 0.f : Entries[0].Value;
    const FLinearColor Color = CombatStats::MetricColor(Metric);
    // Names and numbers sit on the meter's bars, so the bars use a deeper shade of the metric colour to keep them readable.
    // 미터는 막대 위에 이름과 수치를 올리므로 글자가 읽히도록 항목 색의 짙은 색조로 막대를 그립니다.
    const FLinearColor BarColor(Color.R * 0.38f, Color.G * 0.38f, Color.B * 0.38f, 0.92f);
    const UCombatPortraitSubsystem* Portraits = GetGameInstance()->GetSubsystem<UCombatPortraitSubsystem>();
    PortraitShown.SetNumZeroed(Units.Num());
    TArray<bool> Shown;
    Shown.SetNumZeroed(Units.Num());
    float RowHeight = 0.f;
    VisibleRows = 0;
    for (int32 Rank = 0; Rank < Entries.Num() && Rank < MaxRows; ++Rank)
    {
        const CombatStats::FEntry& Entry = Entries[Rank];
        UCombatStatRowWidget* Row = FindOrAddRow(Entry.Unit);
        if (!Row) continue;
        Shown[Entry.Unit] = true;
        RowHeight = Row->GetRowHeight();
        const bool bAppearing = Row->GetVisibility() == ESlateVisibility::Collapsed;
        Row->SetVisibility(ESlateVisibility::HitTestInvisible);
        Row->SetTexts(FText::FromString(CombatStats::UnitName(Units, Entry.Unit)), CombatStats::Number(Entry.Value), CombatStats::Percent(CombatStats::Share(Entry.Value, Total)));
        // The leader fills the track and every other bar is drawn in proportion to it.
        // 1위가 막대 자리를 가득 채우고 나머지는 1위에 비례해 그립니다.
        Row->SetBar(Top > 0.f ? Entry.Value / Top : 0.f, BarColor, bSnap);
        Row->SetOffset(VisibleRows * RowHeight, bSnap || bAppearing);
        if (!PortraitShown[Entry.Unit] && Row->GetPortrait())
        {
            Portraits->Apply(Row->GetPortrait(), Units[Entry.Unit], Entry.Unit, Row->GetPortrait()->GetBrush().GetImageSize().X);
            PortraitShown[Entry.Unit] = true;
        }
        // A fallen unit keeps its record and rank; only its portrait and name are greyed.
        // 쓰러진 유닛의 기록과 순위는 유지하고 초상화와 이름만 회색으로 표시합니다.
        Row->SetDead(Dead.IsValidIndex(Entry.Unit) && Dead[Entry.Unit]);
        ++VisibleRows;
    }
    for (int32 Unit = 0; Unit < Rows.Num(); ++Unit)
    {
        if (Rows[Unit] && !(Shown.IsValidIndex(Unit) && Shown[Unit])) Rows[Unit]->SetVisibility(ESlateVisibility::Collapsed);
    }
    if (RowsSize) RowsSize->SetHeightOverride(VisibleRows * RowHeight);
    if (Text_TotalLabel) Text_TotalLabel->SetText(FText::FromString(bEnemies ? TEXT("적군 합계") : TEXT("파티 합계")));
    if (Text_Total) Text_Total->SetText(CombatStats::Number(Total));
    if (Text_Total) Text_Total->SetColorAndOpacity(Color);
    bMoving = true;
}

void UCombatMeterWidget::StoreState() const
{
    Remembered.Metric = static_cast<int32>(Metric);
    Remembered.bEnemies = bEnemies;
    Remembered.bFolded = bFolded;
    if (!CanPersist(*this)) return;
    GConfig->SetInt(MeterSection, TEXT("Metric"), Remembered.Metric, GGameUserSettingsIni);
    GConfig->SetBool(MeterSection, TEXT("Enemies"), Remembered.bEnemies, GGameUserSettingsIni);
    GConfig->SetBool(MeterSection, TEXT("Folded"), Remembered.bFolded, GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

void UCombatMeterWidget::HandlePrevious()
{
    Metric = static_cast<ECombatStatMetric>((static_cast<int32>(Metric) + CombatStats::MetricCount - 1) % CombatStats::MetricCount);
    StoreState();
    Present(false);
}

void UCombatMeterWidget::HandleNext()
{
    Metric = static_cast<ECombatStatMetric>((static_cast<int32>(Metric) + 1) % CombatStats::MetricCount);
    StoreState();
    Present(false);
}

void UCombatMeterWidget::HandleTeam()
{
    bEnemies = !bEnemies;
    StoreState();
    Present(true);
}

void UCombatMeterWidget::HandleFold()
{
    bFolded = !bFolded;
    StoreState();
    PresentHeader();
}
