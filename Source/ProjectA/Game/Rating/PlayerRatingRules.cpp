#include "Game/Rating/PlayerRatingRules.h"

namespace
{
    FPlayerRankTier MakeRankTier(const FText& Name, int32 MinRating)
    {
        FPlayerRankTier Tier;
        Tier.Name = Name;
        Tier.MinRating = MinRating;
        return Tier;
    }
}

bool FPlayerRatingRules::IsValid() const
{
    const bool bValidFactor = FMath::IsFinite(MatchFactor) && MatchFactor >= 0.0f;
    const bool bValidScale = FMath::IsFinite(RatingScale) && RatingScale >= 1.0f;
    if (!bValidFactor || !bValidScale || DivisionCount < 1 || Tiers.IsEmpty()) return false;
    for (int32 Index = 0; Index < Tiers.Num(); ++Index)
    {
        const FPlayerRankTier& Tier = Tiers[Index];
        if (Tier.Name.IsEmpty() || Tier.MinRating < 0 || Tier.MinRating > MaxRating) return false;
        // Every tier below another needs at least one rating point per division.
        // 위에 다른 단계가 있는 단계는 등급마다 평점 1점 이상이 필요합니다.
        if (Index > 0 && Tier.MinRating - Tiers[Index - 1].MinRating < DivisionCount) return false;
    }
    return InitialRating >= Tiers[0].MinRating && InitialRating <= MaxRating;
}

int32 FPlayerRatingRules::ClampRating(int64 Rating) const
{
    const int64 Floor = Tiers.IsEmpty() ? 0 : Tiers[0].MinRating;
    return static_cast<int32>(FMath::Clamp<int64>(Rating, Floor, MaxRating));
}

double FPlayerRatingRules::GetMatchDelta(int32 Rating, int32 OpponentRating, bool bWon) const
{
    const double Gap = static_cast<double>(OpponentRating) - static_cast<double>(Rating);
    const double Expected = 1.0 / (1.0 + FMath::Pow(10.0, Gap / FMath::Max(1.0, static_cast<double>(RatingScale))));
    return MatchFactor * ((bWon ? 1.0 : 0.0) - Expected);
}

int32 FPlayerRatingRules::GetRunDelta(int32 Rating, const TArray<FPlayerRatedMatch>& Matches) const
{
    double Sum = 0.0;
    for (const FPlayerRatedMatch& Match : Matches) Sum += GetMatchDelta(Rating, Match.OpponentRating, Match.bWon);
    return FMath::RoundToInt32(Sum);
}

FPlayerRank FPlayerRatingRules::GetRank(int32 Rating) const
{
    FPlayerRank Rank;
    if (Tiers.IsEmpty()) return Rank;
    Rank.TierIndex = 0;
    for (int32 Index = 1; Index < Tiers.Num(); ++Index)
    {
        if (Rating >= Tiers[Index].MinRating) Rank.TierIndex = Index;
    }
    Rank.MinRating = Tiers[Rank.TierIndex].MinRating;
    if (!Tiers.IsValidIndex(Rank.TierIndex + 1) || DivisionCount < 1) return Rank;
    const int64 Floor = Rank.MinRating;
    const int64 Span = FMath::Max<int64>(1, Tiers[Rank.TierIndex + 1].MinRating - Floor);
    const int64 Step = FMath::Clamp<int64>((Rating - Floor) * DivisionCount / Span, 0, DivisionCount - 1);
    Rank.Division = DivisionCount - static_cast<int32>(Step);
    // Invert the floored step with a ceiling so uneven divisions meet at the exact promotion score.
    // 등급 계산의 내림을 올림으로 역산해 구간이 균등하지 않아도 승급 점수와 일치시킵니다.
    Rank.MinRating = static_cast<int32>(Floor + FMath::DivideAndRoundUp<int64>(Step * Span, DivisionCount));
    Rank.NextRating = static_cast<int32>(Floor + FMath::DivideAndRoundUp<int64>((Step + 1) * Span, DivisionCount));
    return Rank;
}

FText FPlayerRatingRules::GetRankText(int32 Rating) const
{
    const FPlayerRank Rank = GetRank(Rating);
    if (!Tiers.IsValidIndex(Rank.TierIndex)) return FText::GetEmpty();
    if (Rank.Division < 1) return Tiers[Rank.TierIndex].Name;
    static const TCHAR* Numerals[] = {TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V")};
    const FText Division = Rank.Division <= UE_ARRAY_COUNT(Numerals) ? FText::FromString(Numerals[Rank.Division - 1]) : FText::AsNumber(Rank.Division);
    return FText::Format(NSLOCTEXT("PlayerRating", "TierDivision", "{0} {1}"), Tiers[Rank.TierIndex].Name, Division);
}

UProjectAPlayerRatingSettings::UProjectAPlayerRatingSettings()
{
    Rules.InitialRating = 1000;
    Rules.MatchFactor = 32.0f;
    Rules.RatingScale = 400.0f;
    Rules.DivisionCount = 5;
    // Everyone starts at the bottom and climbs: the initial rating is the floor of the lowest tier.
    // 모두 가장 낮은 단계에서 시작해 올라가며 시작 평점은 가장 낮은 단계의 하한입니다.
    Rules.Tiers.Add(MakeRankTier(NSLOCTEXT("PlayerRating", "Iron", "아이언"), 1000));
    Rules.Tiers.Add(MakeRankTier(NSLOCTEXT("PlayerRating", "Bronze", "브론즈"), 1500));
    Rules.Tiers.Add(MakeRankTier(NSLOCTEXT("PlayerRating", "Silver", "실버"), 2000));
    Rules.Tiers.Add(MakeRankTier(NSLOCTEXT("PlayerRating", "Gold", "골드"), 2500));
    Rules.Tiers.Add(MakeRankTier(NSLOCTEXT("PlayerRating", "Platinum", "플래티넘"), 3000));
    Rules.Tiers.Add(MakeRankTier(NSLOCTEXT("PlayerRating", "Diamond", "다이아"), 3500));
    Rules.Tiers.Add(MakeRankTier(NSLOCTEXT("PlayerRating", "Legend", "전설"), 4000));
}
