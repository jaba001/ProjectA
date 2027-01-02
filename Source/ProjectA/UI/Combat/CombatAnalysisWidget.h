#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Combat/Round/CombatReport.h"
#include "Types/CombatResult.h"
#include "UI/Combat/CombatStatPresentation.h"
#include "CombatAnalysisWidget.generated.h"

class UBorder;
class UButton;
class UCombatStatRowWidget;
class UImage;
class UPanelWidget;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class UWidgetSwitcher;

// Post-combat analysis: allies and enemies compared on one scale, and a per-unit breakdown. It reads the same report totals as the live meter; the layout is authored in WBP_CombatAnalysisWidget.
// 전투 후 분석표입니다. 아군과 적군을 같은 기준으로 비교하고 유닛별 상세를 보여 주며 실시간 미터와 같은 기록 합계를 읽습니다. 배치는 WBP_CombatAnalysisWidget에서 만듭니다.
UCLASS()
class PROJECTA_API UCombatAnalysisWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    FSimpleDelegate OnCloseRequested;

    static TSubclassOf<UCombatAnalysisWidget> LoadWidgetClass();

    void ShowReport(const FCombatReport& InReport, ECombatResult Result);

    // Returns from the unit breakdown to the comparison; false when the comparison is already shown.
    // 유닛 상세에서 진영 비교로 돌아가며 이미 진영 비교이면 false를 돌려줍니다.
    bool StepBack();
    void FocusClose();

    void SelectMetric(ECombatStatMetric InMetric);
    void OpenUnit(int32 Unit);
    void ToggleSpecies(FName MonsterId);
    ECombatStatMetric GetMetric() const { return Metric; }
    int32 GetDetailUnit() const { return DetailUnit; }
    int32 GetShownRowCount(bool bEnemy) const { return bEnemy ? ShownEnemyRows : ShownAllyRows; }
    int32 GetShownEffectCount() const { return ShownEffects; }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    using FRowPool = TArray<TObjectPtr<UCombatStatRowWidget>>;

    void PresentSummary();
    int32 PresentTeam(bool bEnemy, const TArray<CombatStats::FGroup>& Groups, float TeamTotal, float Scale);
    void PresentDetail();
    int32 PresentEffects(UWidget* Section, UPanelWidget* Host, FRowPool& Pool, const TArray<CombatStats::FEffect>& Effects, float Total, ECombatStatMetric Tone, bool bTargets);
    UCombatStatRowWidget* RowAt(UPanelWidget* Host, FRowPool& Pool, TSubclassOf<UCombatStatRowWidget> Class, int32 Index);
    void HandleMetric(FName Action);
    void HandleRow(int32 Key);

    UFUNCTION()
    void HandleClose();

    UFUNCTION()
    void HandleBack();

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> AnalysisPanel;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_SummaryMetric;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_SummaryMetric;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_AnalysisTitle;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Outcome;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Duration;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_CloseAnalysis;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidgetSwitcher> AnalysisPages;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> SummaryPage;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> DetailPage;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_AllyTotal;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_EnemyTotal;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UScrollBox> AllyRows;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UScrollBox> EnemyRows;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_AnalysisNote;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_BackToSummary;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_DetailPortrait;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_DetailName;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_DetailSummary;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_DetailEmpty;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> Section_Origins;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> Rows_Origins;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> Section_Damage;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> Rows_Damage;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> Section_Targets;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> Rows_Targets;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> Section_Healing;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> Rows_Healing;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> Section_Shields;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> Rows_Shields;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> Section_Links;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> Rows_Links;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> LinkPool;

    int32 PresentLinks();

    UPROPERTY(Transient)
    TSubclassOf<UCombatStatRowWidget> AllyRowClass;

    UPROPERTY(Transient)
    TSubclassOf<UCombatStatRowWidget> EnemyRowClass;

    UPROPERTY(Transient)
    TSubclassOf<UCombatStatRowWidget> DetailRowClass;

    // Rows are created once and reused by position, so switching tabs never rebuilds widgets.
    // 행은 한 번만 만들고 위치별로 재사용하므로 탭을 바꿔도 위젯을 다시 만들지 않습니다.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> AllyPool;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> EnemyPool;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> OriginPool;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> DamagePool;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> TargetPool;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> HealingPool;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> ShieldPool;

    FCombatReport Report;
    TArray<FCombatReportTotals> Totals;
    TArray<bool> Fallen;
    TArray<FName> SpeciesKeys;
    TSet<FName> Expanded;
    ECombatStatMetric Metric = ECombatStatMetric::Dealt;
    int32 DetailUnit = INDEX_NONE;
    int32 ShownAllyRows = 0;
    int32 ShownEnemyRows = 0;
    int32 ShownEffects = 0;
    bool bMoving = false;
};
