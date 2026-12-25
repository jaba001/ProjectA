#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Combat/Round/CombatReport.h"
#include "UI/Combat/CombatStatPresentation.h"
#include "CombatMeterWidget.generated.h"

class ACombatRoundCoordinator;
class UBorder;
class UButton;
class UCombatStatRowWidget;
class UImage;
class UOverlay;
class USizeBox;
class UTextBlock;

// Live combat meter. It only mirrors the totals the server replicates; the layout is authored in WBP_CombatMeterWidget.
// 실시간 전투 미터입니다. 서버가 복제한 합계를 그대로 표시하며 배치는 WBP_CombatMeterWidget에서 만듭니다.
UCLASS()
class PROJECTA_API UCombatMeterWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // Rows shown at once; a team with more units shows its highest entries and still totals every unit.
    // 한 번에 표시하는 행 수이며 유닛이 더 많은 진영은 상위 항목만 표시하고 합계에는 전원을 포함합니다.
    static constexpr int32 MaxRows = 8;

    static TSubclassOf<UCombatMeterWidget> LoadWidgetClass();

    // Called by the combat HUD on its refresh cadence; rebuilds the rows only when the replicated totals changed.
    // 전투 HUD가 갱신 주기마다 호출하며 복제된 합계가 바뀐 때에만 행을 다시 계산합니다.
    void Refresh(const ACombatRoundCoordinator* Coordinator);

    ECombatStatMetric GetMetric() const { return Metric; }
    bool ShowsEnemies() const { return bEnemies; }
    bool IsFolded() const { return bFolded; }
    int32 GetVisibleRowCount() const { return VisibleRows; }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    void Present(bool bSnap);
    void PresentHeader();
    void StoreState() const;
    UCombatStatRowWidget* FindOrAddRow(int32 Unit);

    UFUNCTION()
    void HandlePrevious();

    UFUNCTION()
    void HandleNext();

    UFUNCTION()
    void HandleTeam();

    UFUNCTION()
    void HandleFold();

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> MeterPanel;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Fold;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Fold;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Previous;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Next;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Team;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Team;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_Metric;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Metric;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> MeterBody;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<USizeBox> RowsSize;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UOverlay> RowsHost;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_TotalLabel;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Total;

    UPROPERTY(Transient)
    TSubclassOf<UCombatStatRowWidget> RowClass;

    // One pooled row per report unit, created the first time that unit is shown and never rebuilt.
    // 기록 유닛마다 하나씩 두는 행이며 그 유닛을 처음 표시할 때 만들고 다시 만들지 않습니다.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatStatRowWidget>> Rows;

    TArray<FCombatReportUnit> Units;
    TArray<FCombatReportTotals> Totals;
    TArray<bool> Dead;
    TArray<bool> PortraitShown;
    FGuid CombatId;
    int32 PortraitRevision = INDEX_NONE;
    int32 VisibleRows = 0;
    ECombatStatMetric Metric = ECombatStatMetric::Dealt;
    bool bEnemies = false;
    bool bFolded = false;
    bool bMoving = false;
};
