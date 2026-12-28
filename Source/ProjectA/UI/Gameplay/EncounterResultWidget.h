#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Types/CombatResult.h"
#include "Combat/Round/CombatReport.h"
#include "EncounterResultWidget.generated.h"

class UButton;
class UBorder;
class UCombatAnalysisWidget;
class UDemonicComboBoxString;
class UHorizontalBox;
class UOverlay;
class USpacer;
class UScaleBox;
class UScrollBox;
class UImage;
class USizeBox;
class UTextBlock;
class UVerticalBox;
class UWidgetSwitcher;
class UGameplayActionButton;
class UShopItemTooltipWidget;
class UTownChoiceWidget;
struct FGameplayViewState;

struct FRunRatingSummary
{
    FText Record;
    FText Previous;
    FText Change;
};

// Reward content can be added here without changing encounter cleanup or map progression.
// 인카운터 정리와 지도 진행을 변경하지 않고 이 화면에 보상 콘텐츠를 추가할 수 있습니다.
UCLASS()
class PROJECTA_API UEncounterResultWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    // Results restore menu input so completed combat cannot receive player actions.
    // 결과 화면에서 메뉴 입력을 복원하여 종료한 전투에 플레이어 행동을 전달하지 않습니다.
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

    void RefreshResult(const FGameplayViewState& View);
    // Show the PvP record and rating only after settlement.
    // 정산이 끝난 뒤에만 PvP 전적과 평점을 표시합니다.
    static FRunRatingSummary MakeRatingSummary(const FGameplayViewState& View);
    void SetContinueEnabled(bool bEnabled);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual void NativeOnDeactivated() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> BackdropImage;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Result;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Continue;

    // Shown only for a lost Run, which has nothing to continue to.
    // 이어갈 단계가 없는 패배한 Run에서만 표시합니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_MainMenu;

private:
    void ShowResult(const FGameplayViewState& View, bool bSettled);
    bool RefreshRating(const FGameplayViewState& View);
    void UpdateRatingAnimation(float RatingElapsed);

    int32 RatingStart = 0;
    int32 RatingDelta = 0;
    int32 DisplayedRating = INDEX_NONE;
    int32 DisplayedRankFloor = INDEX_NONE;
    double RatingStartedAt = -1.0;
    float RankPulseTime = 0.f;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> RatingPanel;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> RatingRecord;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidgetSwitcher> RatingEmblem;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UHorizontalBox> RatingStars;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UOverlay> RatingGlimmer;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> RatingRank;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> RatingPromotion;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> RatingScore;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> RatingChange;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UOverlay> RatingFill;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> RatingInk;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> RatingMarker;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<USpacer> RatingRemaining;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> RatingPrevious;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> RatingGoal;

    enum class ELogPage : uint8
    {
        Units,
        Actions,
        Events
    };

    void InitializeCombatLog();
    void PresentCombatLog(ELogPage Page);
    FCombatReport Report;
    ELogPage ActiveLogPage = ELogPage::Units;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<USizeBox> LogFilterSize;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UDemonicComboBoxString> LogUnitFilter;

    UFUNCTION()
    void HandleLogFilter(FString Value, ESelectInfo::Type SelectionType);

    UPROPERTY(Transient)
    TObjectPtr<UBorder> ResultFrame;

    UPROPERTY(Transient)
    TSubclassOf<UUserWidget> ReportRowClass;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_ShowCombatLog;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_CloseCombatLog;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_LogUnits;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_LogActions;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_LogEvents;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UScaleBox> CombatLogFit;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> CombatLogHeader;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UScrollBox> CombatLogRows;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_LogNote;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_LogCount;

    UFUNCTION()
    void OpenCombatLog();

    UFUNCTION()
    void CloseCombatLog();

    UFUNCTION()
    void ShowLogUnits();

    UFUNCTION()
    void ShowLogActions();

    UFUNCTION()
    void ShowLogEvents();

    // The analysis layout is authored in WBP_CombatAnalysisWidget and created the first time it is opened.
    // 전투 분석 배치는 WBP_CombatAnalysisWidget에서 만들며 처음 열 때 생성합니다.
    void InitializeAnalysis();
    void CloseAnalysis();

    UFUNCTION()
    void OpenAnalysis();

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_ShowAnalysis;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UOverlay> AnalysisHost;

    UPROPERTY(Transient)
    TSubclassOf<UCombatAnalysisWidget> AnalysisClass;

    UPROPERTY(Transient)
    TObjectPtr<UCombatAnalysisWidget> Analysis;

    void ShowTownChoices(const FGameplayViewState& View);
    void CloseTownChoices();

    UPROPERTY(Transient)
    TObjectPtr<UTownChoiceWidget> TownChoiceScreen;

    bool bChoosingTown = false;
    bool bContinueAllowed = true;
    bool bRewardsComplete = true;
    bool bRewardSelectionAllowed = false;
    ECombatResult DisplayedResult = ECombatResult::None;
    ECombatResult CombatOutcome = ECombatResult::None;
    FGuid RewardCharacterId;
    FName RewardNodeId;
    TArray<FName> RewardChoiceIds;
    int32 PendingChoiceIndex = INDEX_NONE;

    UPROPERTY(Transient)
    TObjectPtr<USizeBox> ResultContentSize;

    UPROPERTY(Transient)
    TObjectPtr<UWidget> RewardsContainer;

    UPROPERTY(Transient)
    TObjectPtr<UVerticalBox> RewardsContent;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> RewardInstruction;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> RewardBonusGold;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> RewardBalance;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> RewardMessage;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UGameplayActionButton>> RewardButtons;

    UPROPERTY(Transient)
    TArray<TObjectPtr<USizeBox>> RewardCardSizes;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UShopItemTooltipWidget>> RewardTooltips;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> RewardAmounts;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> RewardCaptions;

    UPROPERTY(Transient)
    TArray<TObjectPtr<USizeBox>> RewardIconSizes;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UImage>> RewardIcons;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> RewardItemDetails;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> RewardStatuses;

    void HandleRewardSelection(FName ChoiceId);

    UFUNCTION()
    void HandleContinueClicked();

    UFUNCTION()
    void HandleMainMenuClicked();
};
