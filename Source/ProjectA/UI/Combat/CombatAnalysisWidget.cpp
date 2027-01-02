#include "UI/Combat/CombatAnalysisWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/GameInstance.h"
#include "ProjectA.h"
#include "UI/Combat/CombatPortraitSubsystem.h"
#include "UI/Combat/CombatStatRowWidget.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    const FLinearColor AllyInk = FLinearColor::FromSRGBColor(FColor(124, 231, 207));
    const FLinearColor EnemyInk = FLinearColor::FromSRGBColor(FColor(255, 160, 140));
    const FLinearColor GoldInk = FLinearColor::FromSRGBColor(FColor(255, 214, 142));

    // Group rows are keyed below every unit index, so one click handler serves both.
    // 묶음 행의 키는 모든 유닛 번호보다 작은 음수로 두어 클릭 처리 하나로 함께 다룹니다.
    constexpr int32 GroupKeyBase = -2;

    FName MetricAction(int32 Index)
    {
        return FName(*FString::Printf(TEXT("Metric%d"), Index));
    }

    FString Times(int32 Count)
    {
        return FString::Printf(TEXT("%s회"), *FText::AsNumber(Count).ToString());
    }

}

TSubclassOf<UCombatAnalysisWidget> UCombatAnalysisWidget::LoadWidgetClass()
{
    return LoadClass<UCombatAnalysisWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatAnalysisWidget.WBP_CombatAnalysisWidget_C"));
}

void UCombatAnalysisWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    AllyRowClass = LoadClass<UCombatStatRowWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatAnalysisAllyRow.WBP_CombatAnalysisAllyRow_C"));
    EnemyRowClass = LoadClass<UCombatStatRowWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatAnalysisEnemyRow.WBP_CombatAnalysisEnemyRow_C"));
    DetailRowClass = LoadClass<UCombatStatRowWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatAnalysisDetailRow.WBP_CombatAnalysisDetailRow_C"));
    if (!AllyRowClass || !EnemyRowClass || !DetailRowClass
        || !AllyRows || !EnemyRows || !AnalysisPages)
    {
        UE_LOG(LogProjectA, Warning, TEXT("전투 분석표의 행 위젯(WBP_CombatAnalysisAllyRow·EnemyRow·DetailRow) 또는 목록 위젯을 찾지 못했습니다."));
    }
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StylePanel(AnalysisPanel);
    Theme.StyleText(Text_AnalysisTitle, true);
    Theme.StyleText(Text_DetailName, true);
    if (UTextBlock* Heading = Cast<UTextBlock>(GetWidgetFromName(TEXT("Text_SectionLinks")))) Theme.StyleText(Heading, true);
    if (!Section_Links || !Rows_Links) UE_LOG(LogProjectA, Warning, TEXT("전투 분석의 동료 연계 목록이 없습니다."));
    for (const TCHAR* Title : {TEXT("Text_AllyTitle"), TEXT("Text_EnemyTitle"), TEXT("Text_SectionOrigins"), TEXT("Text_SectionDamage"), TEXT("Text_SectionTargets"), TEXT("Text_SectionHealing"), TEXT("Text_SectionShields")})
    {
        Theme.StyleText(Cast<UTextBlock>(GetWidgetFromName(Title)), true);
    }
    if (UTextBlock* Allies = Cast<UTextBlock>(GetWidgetFromName(TEXT("Text_AllyTitle")))) Allies->SetColorAndOpacity(AllyInk);
    if (UTextBlock* Enemies = Cast<UTextBlock>(GetWidgetFromName(TEXT("Text_EnemyTitle")))) Enemies->SetColorAndOpacity(EnemyInk);
    Theme.StyleSlot(Cast<UBorder>(GetWidgetFromName(TEXT("DetailPortraitFrame"))));
    for (int32 Index = 0; Index < CombatStats::MetricCount; ++Index)
    {
        // The tabs carry the same labels and icons as the live meter.
        // 탭은 실시간 미터와 같은 이름과 아이콘을 씁니다.
        const ECombatStatMetric Tab = static_cast<ECombatStatMetric>(Index);
        if (UGameplayActionButton* Button = Cast<UGameplayActionButton>(GetWidgetFromName(FName(*FString::Printf(TEXT("Button_Metric%d"), Index)))))
        {
            Button->Configure(MetricAction(Index), CombatStats::MetricLabel(Tab));
            if (UTextBlock* Label = Cast<UTextBlock>(Button->GetContent()))
            {
                // Tab names stay on one line so every tab keeps the same height.
                // 탭 높이가 같도록 탭 이름은 한 줄로 유지합니다.
                Label->SetAutoWrapText(false);
                Label->SetColorAndOpacity(CombatStats::MetricColor(Tab));
            }
            Button->OnActionRequested.AddUObject(this, &UCombatAnalysisWidget::HandleMetric);
        }
    }
    if (Button_CloseAnalysis) Button_CloseAnalysis->OnClicked.AddUniqueDynamic(this, &UCombatAnalysisWidget::HandleClose);
    if (Button_BackToSummary) Button_BackToSummary->OnClicked.AddUniqueDynamic(this, &UCombatAnalysisWidget::HandleBack);
}

void UCombatAnalysisWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (!bMoving) return;
    bMoving = false;
    for (const FRowPool* Pool : {&AllyPool, &EnemyPool, &OriginPool, &DamagePool, &TargetPool, &HealingPool, &ShieldPool})
    {
        for (UCombatStatRowWidget* Row : *Pool)
        {
            if (Row && Row->GetVisibility() != ESlateVisibility::Collapsed) bMoving |= Row->Advance(InDeltaTime);
        }
    }
}

void UCombatAnalysisWidget::ShowReport(const FCombatReport& InReport, ECombatResult Result)
{
    Report = InReport;
    GetGameInstance()->GetSubsystem<UCombatPortraitSubsystem>()->PrepareResult(Report);
    Totals = Report.Totals();
    Fallen.Init(false, Report.Units.Num());
    for (const FCombatReportLine& Line : Report.Lines)
    {
        if (Line.Kills > 0 && Fallen.IsValidIndex(Line.Target)) Fallen[Line.Target] = true;
    }
    Expanded.Reset();
    DetailUnit = INDEX_NONE;
    const bool bVictory = Result == ECombatResult::Victory;
    if (Text_Outcome)
    {
        Text_Outcome->SetText(FText::FromString(bVictory ? TEXT("승리") : TEXT("패배")));
        Text_Outcome->SetColorAndOpacity(bVictory ? GoldInk : EnemyInk);
    }
    if (Text_Duration) Text_Duration->SetText(FText::Format(FText::FromString(TEXT("전투 시간 {0}")), CombatStats::Duration(Report.Duration)));
    if (AnalysisPages && SummaryPage) AnalysisPages->SetActiveWidget(SummaryPage);
    PresentSummary();
}

bool UCombatAnalysisWidget::StepBack()
{
    if (DetailUnit == INDEX_NONE) return false;
    DetailUnit = INDEX_NONE;
    if (AnalysisPages && SummaryPage) AnalysisPages->SetActiveWidget(SummaryPage);
    PresentSummary();
    return true;
}

void UCombatAnalysisWidget::FocusClose()
{
    UButton* Target = DetailUnit == INDEX_NONE ? Button_CloseAnalysis.Get() : Button_BackToSummary.Get();
    if (Target) Target->SetUserFocus(GetOwningPlayer());
}

void UCombatAnalysisWidget::SelectMetric(ECombatStatMetric InMetric)
{
    Metric = InMetric;
    PresentSummary();
}

void UCombatAnalysisWidget::OpenUnit(int32 Unit)
{
    if (!Report.Units.IsValidIndex(Unit)) return;
    DetailUnit = Unit;
    if (AnalysisPages && DetailPage) AnalysisPages->SetActiveWidget(DetailPage);
    PresentDetail();
    FocusClose();
}

void UCombatAnalysisWidget::ToggleSpecies(FName MonsterId)
{
    if (MonsterId.IsNone()) return;
    if (Expanded.Contains(MonsterId)) Expanded.Remove(MonsterId);
    else Expanded.Add(MonsterId);
    PresentSummary();
}

void UCombatAnalysisWidget::HandleMetric(FName Action)
{
    for (int32 Index = 0; Index < CombatStats::MetricCount; ++Index)
    {
        if (Action == MetricAction(Index)) SelectMetric(static_cast<ECombatStatMetric>(Index));
    }
}

void UCombatAnalysisWidget::HandleRow(int32 Key)
{
    if (Key >= 0) OpenUnit(Key);
    else if (SpeciesKeys.IsValidIndex(GroupKeyBase - Key)) ToggleSpecies(SpeciesKeys[GroupKeyBase - Key]);
}

void UCombatAnalysisWidget::HandleClose()
{
    OnCloseRequested.ExecuteIfBound();
}

void UCombatAnalysisWidget::HandleBack()
{
    StepBack();
    FocusClose();
}

UCombatStatRowWidget* UCombatAnalysisWidget::RowAt(UPanelWidget* Host, FRowPool& Pool, TSubclassOf<UCombatStatRowWidget> Class, int32 Index)
{
    if (!Host || !Class) return nullptr;
    while (Pool.Num() <= Index)
    {
        UCombatStatRowWidget* Row = CreateWidget<UCombatStatRowWidget>(this, Class);
        if (!Row) return nullptr;
        Host->AddChild(Row);
        Row->OnRowClicked.BindUObject(this, &UCombatAnalysisWidget::HandleRow);
        Pool.Add(Row);
    }
    return Pool[Index];
}

void UCombatAnalysisWidget::PresentSummary()
{
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    for (int32 Index = 0; Index < CombatStats::MetricCount; ++Index)
    {
        Theme.StyleButton(Cast<UButton>(GetWidgetFromName(FName(*FString::Printf(TEXT("Button_Metric%d"), Index)))), Index == static_cast<int32>(Metric));
    }
    TArray<CombatStats::FEntry> Allies;
    TArray<CombatStats::FEntry> Enemies;
    const float AllyTotal = CombatStats::RankTeam(Report.Units, Totals, false, Metric, Allies);
    const float EnemyTotal = CombatStats::RankTeam(Report.Units, Totals, true, Metric, Enemies);
    TArray<CombatStats::FGroup> AllyGroups;
    TArray<CombatStats::FGroup> EnemyGroups;
    CombatStats::GroupSpecies(Report.Units, Allies, AllyGroups);
    CombatStats::GroupSpecies(Report.Units, Enemies, EnemyGroups);
    // Both sides share one scale: the largest bar on either side is the full track.
    // 양쪽 진영이 같은 기준을 쓰며 어느 쪽이든 가장 큰 막대가 막대 자리 전체입니다.
    float Scale = 0.f;
    for (const TArray<CombatStats::FGroup>* Groups : {&AllyGroups, &EnemyGroups})
    {
        for (const CombatStats::FGroup& Group : *Groups) Scale = FMath::Max(Scale, Group.Value);
    }
    SpeciesKeys.Reset();
    ShownAllyRows = PresentTeam(false, AllyGroups, AllyTotal, Scale);
    ShownEnemyRows = PresentTeam(true, EnemyGroups, EnemyTotal, Scale);
    const FLinearColor Color = CombatStats::MetricColor(Metric);
    for (UTextBlock* Text : {Text_AllyTotal.Get(), Text_EnemyTotal.Get(), Text_SummaryMetric.Get()})
    {
        if (!Text) continue;
        Theme.StyleText(Text, true);
        Text->SetColorAndOpacity(Color);
    }
    // The heading between the two sides repeats the live meter's icon, label and colour.
    // 양쪽 진영 사이의 제목은 실시간 미터와 같은 아이콘·이름·색을 씁니다.
    if (Image_SummaryMetric) CombatStats::SetMetricIcon(Image_SummaryMetric, Metric, Image_SummaryMetric->GetBrush().GetImageSize().X);
    if (Text_SummaryMetric) Text_SummaryMetric->SetText(CombatStats::MetricLabel(Metric));
    if (Text_AllyTotal) Text_AllyTotal->SetText(FText::Format(FText::FromString(TEXT("합계 {0}")), CombatStats::Number(AllyTotal)));
    if (Text_EnemyTotal) Text_EnemyTotal->SetText(FText::Format(FText::FromString(TEXT("합계 {0}")), CombatStats::Number(EnemyTotal)));
    if (Text_AnalysisNote)
    {
        FString Note = TEXT("캐릭터를 누르면 상세 분석을, 여러 마리인 몬스터를 누르면 개체별 기록을 볼 수 있습니다. 막대 길이는 양쪽 진영이 같은 기준입니다.");
        float Environment = 0.f;
        float Status = 0.f;
        CombatStats::Unattributed(Report, Environment, Status);
        if (Environment > 0.f) Note += FString::Printf(TEXT("\n환경 피해(서든데스 탈진 등) %s — 누구의 가한 피해에도 넣지 않습니다."), *CombatStats::Number(Environment).ToString());
        if (Status > 0.f) Note += FString::Printf(TEXT("\n부여자를 한 명으로 정할 수 없는 지속 피해 %s — 받은 피해에만 넣습니다."), *CombatStats::Number(Status).ToString());
        Text_AnalysisNote->SetText(FText::FromString(Note));
    }
    bMoving = true;
}

int32 UCombatAnalysisWidget::PresentTeam(bool bEnemy, const TArray<CombatStats::FGroup>& Groups, float TeamTotal, float Scale)
{
    UScrollBox* Host = bEnemy ? EnemyRows.Get() : AllyRows.Get();
    FRowPool& Pool = bEnemy ? EnemyPool : AllyPool;
    const TSubclassOf<UCombatStatRowWidget> Class = bEnemy ? EnemyRowClass : AllyRowClass;
    const UCombatPortraitSubsystem* Portraits = GetGameInstance()->GetSubsystem<UCombatPortraitSubsystem>();
    const FLinearColor Color = CombatStats::MetricColor(Metric);
    int32 Count = 0;
    const auto Fill = [&](int32 Unit, int32 Key, const FString& Name, float Value, const FText& Detail, float Indent, bool bFallen)
    {
        UCombatStatRowWidget* Row = RowAt(Host, Pool, Class, Count);
        if (!Row) return;
        ++Count;
        Row->Key = Key;
        Row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        Row->SetClickable(true);
        Row->SetIndent(Indent);
        Row->SetTexts(FText::FromString(Name), CombatStats::Number(Value), CombatStats::Percent(CombatStats::Share(Value, TeamTotal)), Detail);
        // Start every bar from zero so a tab change always reads as growth toward the new value.
        // 탭을 바꿀 때마다 막대가 0에서 새 값으로 자라도록 항상 0에서 시작합니다.
        Row->SetBar(0.f, Color, true);
        Row->SetBar(Scale > 0.f ? Value / Scale : 0.f, Color, false);
        if (Row->GetPortrait()) Portraits->Apply(Row->GetPortrait(), Report.Units[Unit], Unit, Row->GetPortrait()->GetBrush().GetImageSize().X);
        Row->SetNameColor(bEnemy ? EnemyInk : AllyInk);
        Row->SetDead(bFallen);
    };
    for (const CombatStats::FGroup& Group : Groups)
    {
        if (Group.Members.Num() == 1)
        {
            const int32 Unit = Group.Members[0].Unit;
            Fill(Unit, Unit, Group.Name, Group.Value, FText::GetEmpty(), 0.f, Fallen.IsValidIndex(Unit) && Fallen[Unit]);
            continue;
        }
        const bool bOpen = Expanded.Contains(Group.MonsterId);
        bool bAllFallen = true;
        for (const CombatStats::FEntry& Member : Group.Members) bAllFallen &= Fallen.IsValidIndex(Member.Unit) && Fallen[Member.Unit];
        const FString Name = FString::Printf(TEXT("%s ×%d"), *Group.Name, Group.Members.Num());
        const FText Detail = FText::FromString(bOpen ? TEXT("종 합계 · 눌러서 개체별 기록 접기") : TEXT("종 합계 · 눌러서 개체별 기록 펼치기"));
        Fill(Group.Members[0].Unit, GroupKeyBase - SpeciesKeys.Add(Group.MonsterId), Name, Group.Value, Detail, 0.f, bAllFallen);
        if (!bOpen) continue;
        for (const CombatStats::FEntry& Member : Group.Members)
        {
            Fill(Member.Unit, Member.Unit, CombatStats::UnitName(Report.Units, Member.Unit), Member.Value, FText::GetEmpty(), 36.f, Fallen.IsValidIndex(Member.Unit) && Fallen[Member.Unit]);
        }
    }
    for (int32 Index = Count; Index < Pool.Num(); ++Index) Pool[Index]->SetVisibility(ESlateVisibility::Collapsed);
    return Count;
}

int32 UCombatAnalysisWidget::PresentEffects(UWidget* Section, UPanelWidget* Host, FRowPool& Pool, const TArray<CombatStats::FEffect>& Effects, float Total, ECombatStatMetric Tone, bool bTargets)
{
    const UCombatPortraitSubsystem* Portraits = GetGameInstance()->GetSubsystem<UCombatPortraitSubsystem>();
    const FLinearColor Color = CombatStats::MetricColor(Tone);
    const float Top = Effects.IsEmpty() ? 0.f : Effects[0].Amount;
    int32 Count = 0;
    for (const CombatStats::FEffect& Effect : Effects)
    {
        UCombatStatRowWidget* Row = RowAt(Host, Pool, DetailRowClass, Count);
        if (!Row) break;
        ++Count;
        Row->Key = INDEX_NONE;
        Row->SetVisibility(ESlateVisibility::HitTestInvisible);
        TArray<FString> Parts;
        if (!bTargets && Host != Rows_Origins) Parts.Add(CombatStats::OriginLabel(Effect.Origin).ToString());
        if (Effect.Uses > 0) Parts.Add(TEXT("사용 ") + Times(Effect.Uses));
        if (Effect.Hits > 0)
        {
            Parts.Add(TEXT("적중 ") + Times(Effect.Hits));
            Parts.Add(TEXT("평균 ") + CombatStats::Number(Effect.Amount / Effect.Hits).ToString());
            Parts.Add(TEXT("최대 ") + CombatStats::Number(Effect.MaxHit).ToString());
        }
        else Parts.Add(TEXT("적중 없음"));
        Row->SetTexts(FText::FromString(Effect.Name), CombatStats::Number(Effect.Amount), CombatStats::Percent(CombatStats::Share(Effect.Amount, Total)), FText::FromString(FString::Join(Parts, TEXT(" · "))));
        Row->SetBar(0.f, Color, true);
        Row->SetBar(Top > 0.f ? Effect.Amount / Top : 0.f, Color, false);
        UImage* Icon = Row->GetIcon();
        if (!Icon) continue;
        const float Size = Icon->GetBrush().GetImageSize().X;
        if (bTargets && Report.Units.IsValidIndex(Effect.Unit)) Portraits->Apply(Icon, Report.Units[Effect.Unit], Effect.Unit, Size);
        else if (Host == Rows_Origins) CombatStats::SetMetricIcon(Icon, Tone, Size);
        else CombatStats::SetEffectIcon(Icon, Effect, Size);
    }
    for (int32 Index = Count; Index < Pool.Num(); ++Index) Pool[Index]->SetVisibility(ESlateVisibility::Collapsed);
    if (Section) Section->SetVisibility(Count > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    return Count;
}

int32 UCombatAnalysisWidget::PresentLinks()
{
    if (!Section_Links || !Rows_Links) return 0;
    const UCombatPortraitSubsystem* Portraits = GetGameInstance()->GetSubsystem<UCombatPortraitSubsystem>();
    int32 Count = 0;
    for (const FCombatPartyLink& Link : Report.PartyLinks)
    {
        if ((Link.Source != DetailUnit && Link.Target != DetailUnit)
            || !Report.Units.IsValidIndex(Link.Source) || !Report.Units.IsValidIndex(Link.Target)) continue;
        const TCHAR* Label;
        switch (Link.Kind)
        {
        case ECombatLinkKind::Absorbed: Label = TEXT("보호막 흡수"); break;
        case ECombatLinkKind::SharedDamage: Label = TEXT("피해 분담"); break;
        case ECombatLinkKind::BonusDamage: Label = TEXT("협공 추가 피해"); break;
        case ECombatLinkKind::TwinBoost: Label = TEXT("축복받은 단검 발동"); break;
        case ECombatLinkKind::GuardianBoost: Label = TEXT("수호자의 장갑 발동"); break;
        default: continue;
        }
        UCombatStatRowWidget* Row = RowAt(Rows_Links, LinkPool, DetailRowClass, Count);
        if (!Row) break;
        ++Count;
        Row->Key = INDEX_NONE;
        Row->SetVisibility(ESlateVisibility::HitTestInvisible);
        const int32 Ally = Link.Source == DetailUnit ? Link.Target : Link.Source;
        const FString Pair = CombatStats::UnitName(Report.Units, Link.Source) + TEXT(" → ") + CombatStats::UnitName(Report.Units, Link.Target);
        const bool bCount = Link.Kind == ECombatLinkKind::TwinBoost || Link.Kind == ECombatLinkKind::GuardianBoost;
        const FText Value = bCount ? FText::FromString(Times(FMath::RoundToInt(Link.Amount))) : CombatStats::Number(Link.Amount);
        Row->SetTexts(FText::FromString(Label), Value, FText::GetEmpty(), FText::FromString(Pair));
        Row->SetBar(0.f, GoldInk, true);
        if (UImage* Icon = Row->GetIcon()) Portraits->Apply(Icon, Report.Units[Ally], Ally, Icon->GetBrush().GetImageSize().X);
    }
    for (int32 Index = Count; Index < LinkPool.Num(); ++Index) LinkPool[Index]->SetVisibility(ESlateVisibility::Collapsed);
    Section_Links->SetVisibility(Count > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    return Count;
}

void UCombatAnalysisWidget::PresentDetail()
{
    if (!Report.Units.IsValidIndex(DetailUnit)) return;
    const FCombatReportUnit& Unit = Report.Units[DetailUnit];
    const UCombatPortraitSubsystem* Portraits = GetGameInstance()->GetSubsystem<UCombatPortraitSubsystem>();
    if (Image_DetailPortrait) Portraits->Apply(Image_DetailPortrait, Unit, DetailUnit, Image_DetailPortrait->GetBrush().GetImageSize().X);
    if (Text_DetailName)
    {
        Text_DetailName->SetText(FText::FromString(FString::Printf(TEXT("%s · %s"), Unit.bEnemy ? TEXT("적군") : TEXT("아군"), *CombatStats::UnitName(Report.Units, DetailUnit))));
        Text_DetailName->SetColorAndOpacity(Unit.bEnemy ? EnemyInk : AllyInk);
    }
    if (Text_DetailSummary && Totals.IsValidIndex(DetailUnit))
    {
        TArray<FString> Parts;
        for (int32 Index = 0; Index < CombatStats::MetricCount; ++Index)
        {
            const ECombatStatMetric Each = static_cast<ECombatStatMetric>(Index);
            Parts.Add(FString::Printf(TEXT("%s %s"), *CombatStats::MetricLabel(Each).ToString(), *CombatStats::Number(CombatStats::MetricValue(Totals[DetailUnit], Each)).ToString()));
        }
        Text_DetailSummary->SetText(FText::FromString(FString::Join(Parts, TEXT("   ·   "))));
    }
    const CombatStats::FBreakdown Breakdown = CombatStats::Describe(Report, DetailUnit);
    ShownEffects = PresentEffects(Section_Origins, Rows_Origins, OriginPool, Breakdown.Origins, Breakdown.Dealt, ECombatStatMetric::Dealt, false);
    ShownEffects += PresentEffects(Section_Damage, Rows_Damage, DamagePool, Breakdown.Damage, Breakdown.Dealt, ECombatStatMetric::Dealt, false);
    ShownEffects += PresentEffects(Section_Targets, Rows_Targets, TargetPool, Breakdown.Targets, Breakdown.Dealt, ECombatStatMetric::Dealt, true);
    ShownEffects += PresentEffects(Section_Healing, Rows_Healing, HealingPool, Breakdown.Healing, Breakdown.Healed, ECombatStatMetric::Healing, false);
    ShownEffects += PresentEffects(Section_Shields, Rows_Shields, ShieldPool, Breakdown.Shields, Breakdown.Shielded, ECombatStatMetric::Shield, false);
    ShownEffects += PresentLinks();
    if (Text_DetailEmpty) Text_DetailEmpty->SetVisibility(ShownEffects > 0 ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    bMoving = true;
}
