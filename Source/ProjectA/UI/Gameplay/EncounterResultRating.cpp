#include "UI/Gameplay/EncounterResultWidget.h"

#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/World.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "ProjectA.h"
#include "UI/Theme/DemonicUITheme.h"

FRunRatingSummary UEncounterResultWidget::MakeRatingSummary(const FGameplayViewState& View)
{
    const FRunRatingView& Rating = View.Rating;
    if (!Rating.bRated || !Rating.bSettled
        || View.bRevived) return {};

    const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
    FNumberFormattingOptions Signed;
    Signed.AlwaysSign = true;
    FRunRatingSummary Summary;
    Summary.Record = FText::Format(FText::FromString(TEXT("PvP {0}승 {1}패")), FText::AsNumber(View.PvpWins), FText::AsNumber(Rating.PvpLosses));
    Summary.Previous = FText::Format(FText::FromString(TEXT("이전  {0}  ·  {1}")), Rules.GetRankText(Rating.Before), FText::AsNumber(Rating.Before));
    Summary.Change = Rating.Delta == 0 ? FText::FromString(TEXT("±0")) : FText::AsNumber(Rating.Delta, &Signed);
    return Summary;
}

bool UEncounterResultWidget::RefreshRating(const FGameplayViewState& View)
{
    const FRunRatingSummary Summary = MakeRatingSummary(View);
    if (Summary.Record.IsEmpty())
    {
        if (RatingPanel) RatingPanel->SetVisibility(ESlateVisibility::Collapsed);
        RatingStartedAt = -1.0;
        DisplayedRating = INDEX_NONE;
        return false;
    }

    if (!RatingPanel || !RatingRecord || !RatingPrevious || !RatingChange
        || !RatingEmblem || !RatingStars || !RatingGlimmer
        || !RatingScore || !RatingRank || !RatingPromotion
        || !RatingInk || !RatingMarker || !RatingGoal
        || !RatingFill || !Cast<UHorizontalBoxSlot>(RatingFill->Slot)
        || !RatingRemaining || !Cast<UHorizontalBoxSlot>(RatingRemaining->Slot))
    {
        UE_LOG(LogProjectA, Warning, TEXT("WBP_EncounterResultWidget의 평점 정산 영역과 진행 막대 슬롯을 확인해 주세요."));
        return false;
    }

    RatingPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
    RatingRecord->SetText(Summary.Record);
    // Repeated view updates and visits to the combat log must not restart a settlement.
    // 상태 갱신이나 전투 기록 열람으로 같은 정산 연출을 다시 시작하지 않습니다.
    if (DisplayedRating != INDEX_NONE && RatingStart == View.Rating.Before
        && RatingDelta == View.Rating.Delta) return true;

    RatingStart = View.Rating.Before;
    RatingDelta = View.Rating.Delta;
    RatingStartedAt = GetWorld()->GetRealTimeSeconds();
    DisplayedRating = INDEX_NONE;
    RatingPrevious->SetText(Summary.Previous);
    RatingChange->SetText(Summary.Change);
    const FLinearColor Accent = FLinearColor::FromSRGBColor(RatingDelta > 0 ? FColor(113, 239, 201) : RatingDelta < 0 ? FColor(255, 147, 126) : FColor(205, 216, 204));
    RatingChange->SetColorAndOpacity(Accent);
    RatingPromotion->SetColorAndOpacity(Accent);
    RatingInk->SetColorAndOpacity(Accent);
    UDemonicUITheme::Get().StyleText(RatingRank, true);
    UpdateRatingAnimation(0.f);
    return true;
}

void UEncounterResultWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (RatingStartedAt < 0.0) return;
    // Multiple Slate draws in one frame must sample the same score, independent of combat time dilation.
    // 같은 프레임의 여러 Slate 그리기에서 전투 배속과 무관하게 같은 평점을 표시합니다.
    UpdateRatingAnimation(static_cast<float>(GetWorld()->GetRealTimeSeconds() - RatingStartedAt));
}

void UEncounterResultWidget::UpdateRatingAnimation(float RatingElapsed)
{
    constexpr float Lead = 0.24f;
    constexpr float Settle = 0.46f;
    const float Duration = RatingDelta == 0 ? 0.f : FMath::Clamp(0.85f + FMath::Abs(RatingDelta) * 0.004f, 0.9f, 1.75f);
    const float Time = Duration > 0.f ? FMath::Clamp((RatingElapsed - Lead) / Duration, 0.f, 1.f) : 1.f;
    const float Progress = FMath::InterpEaseInOut(0.f, 1.f, Time, 1.8f);
    const int32 Score = RatingStart + FMath::RoundToInt(RatingDelta * Progress);
    if (Score != DisplayedRating)
    {
        const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
        const FPlayerRank Rank = Rules.GetRank(Score);
        const bool bTop = Rank.NextRating <= Rank.MinRating;
        if (DisplayedRating == INDEX_NONE || Rank.MinRating != DisplayedRankFloor)
        {
            RankPulseTime = RatingElapsed;
            DisplayedRankFloor = Rank.MinRating;
            // The switcher follows the tier order in the rating settings. Division V earns the first star.
            // 문장은 평점 설정의 계급 순서를 따르며 V등급부터 별 하나로 시작합니다.
            const bool bHasEmblem = RatingEmblem->GetChildAt(Rank.TierIndex) != nullptr;
            RatingEmblem->SetVisibility(bHasEmblem ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
            if (bHasEmblem) RatingEmblem->SetActiveWidgetIndex(Rank.TierIndex);
            else UE_LOG(LogProjectA, Warning, TEXT("평점 계급 %d에 해당하는 문장이 없습니다."), Rank.TierIndex);
            const int32 StarCount = RatingStars->GetChildrenCount();
            const bool bHasStars = !bTop && StarCount == Rules.DivisionCount;
            RatingStars->SetVisibility(bHasStars ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
            if (!bTop && !bHasStars) UE_LOG(LogProjectA, Warning, TEXT("평점 등급 수와 결과창의 별 개수가 다릅니다."));
            for (int32 Index = 0; Index < StarCount; ++Index)
            {
                RatingStars->GetChildAt(Index)->SetRenderOpacity(Index <= StarCount - Rank.Division ? 1.f : 0.18f);
            }
            RatingRank->SetText(Rules.GetRankText(Score));
            RatingPromotion->SetText(FText::FromString(RatingDelta > 0 ? TEXT("승급") : TEXT("강등")));
            RatingPromotion->SetVisibility(DisplayedRating == INDEX_NONE ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
        }
        RatingScore->SetText(FText::AsNumber(Score));
        DisplayedRating = Score;

        // Both slots share the available width, keeping the spark on the fill edge at any UI scale.
        // 두 슬롯이 가로폭을 나누므로 UI 배율과 무관하게 빛이 진행 막대 끝을 따라갑니다.
        const float Fraction = bTop ? 1.f : FMath::Clamp(static_cast<float>(Score - Rank.MinRating) / (Rank.NextRating - Rank.MinRating), 0.f, 1.f);
        FSlateChildSize Width(ESlateSizeRule::Fill);
        Width.Value = Fraction;
        CastChecked<UHorizontalBoxSlot>(RatingFill->Slot)->SetSize(Width);
        Width.Value = 1.f - Fraction;
        CastChecked<UHorizontalBoxSlot>(RatingRemaining->Slot)->SetSize(Width);
        if (bTop) RatingGoal->SetText(FText::FromString(TEXT("최고 계급")));
        else RatingGoal->SetText(FText::Format(FText::FromString(TEXT("{0}까지 {1}점")), Rules.GetRankText(Rank.NextRating), FText::AsNumber(Rank.NextRating - Score)));
    }

    const float Arrival = FMath::Clamp(RatingElapsed / Lead, 0.f, 1.f);
    const float Finish = FMath::Clamp((RatingElapsed - Lead - Duration) / Settle, 0.f, 1.f);
    const float RankTime = FMath::Clamp((RatingElapsed - RankPulseTime) / Settle, 0.f, 1.f);
    const float Pulse = Finish >= 1.f ? 0.f : FMath::Sin(PI * RankTime);
    const float Impact = FMath::Sin(PI * Finish);
    RatingPanel->SetRenderOpacity(Arrival);
    RatingEmblem->SetRenderScale(FVector2D(0.84f + 0.16f * Arrival + 0.12f * Pulse));
    RatingStars->SetRenderScale(FVector2D(1.f + 0.12f * Pulse));
    RatingGlimmer->SetRenderScale(FVector2D(0.52f + 0.24f * Arrival + 0.24f * Pulse));
    RatingGlimmer->SetRenderOpacity(0.45f + 0.55f * FMath::Max(Pulse, Impact));
    RatingRank->SetRenderScale(FVector2D(1.f + 0.08f * Pulse));
    RatingScore->SetRenderScale(FVector2D(1.f + 0.08f * Impact));
    RatingMarker->SetRenderScale(FVector2D(1.f + 0.45f * FMath::Max(Pulse, Impact)));
    RatingChange->SetRenderTranslation(FVector2D(0.f, FMath::Sign(RatingDelta) * (12.f * (1.f - Arrival) - 6.f * Impact)));
    if (Finish >= 1.f) RatingStartedAt = -1.0;
}
