#include "UI/Combat/CombatStatPresentation.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Brushes/SlateColorBrush.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/Texture2D.h"
#include "GameplayTagContainer.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "UI/Theme/SkillIconSet.h"

namespace
{
    struct FMetricStyle
    {
        const TCHAR* Label;
        FColor Color;
        const TCHAR* Icon;
    };

    // Icons come straight from the DemonicUI pack; the colours follow the agreed palette (orange, red, green, blue).
    // 아이콘은 DemonicUI 팩 원본을 그대로 참조하며 색은 정해 둔 계열(주황·붉은·초록·푸른)을 따릅니다.
    const FMetricStyle MetricStyles[CombatStats::MetricCount] =
    {
        {TEXT("가한 피해"), FColor(255, 152, 62), TEXT("/Game/DemonicUI/UI_icons_nobg/Fight_eq_icon_nb.Fight_eq_icon_nb")},
        {TEXT("받은 피해"), FColor(235, 88, 82), TEXT("/Game/DemonicUI/UI_icons_nobg/Broke_eq_icon_nb.Broke_eq_icon_nb")},
        {TEXT("회복량"), FColor(108, 214, 124), TEXT("/Game/DemonicUI/UI_icons_nobg/HP_eq_icon_nb.HP_eq_icon_nb")},
        {TEXT("보호막 제공량"), FColor(92, 166, 255), TEXT("/Game/DemonicUI/UI_icons_nobg/Shield_eq_icon_nb.Shield_eq_icon_nb")},
        {TEXT("보호막 흡수량"), FColor(118, 214, 238), TEXT("/Game/DemonicUI/UI_icons_nobg/Armor_eq_icon_nb.Armor_eq_icon_nb")},
        {TEXT("처치 수"), FColor(238, 224, 184), TEXT("/Game/DemonicUI/UI_icons_nobg/Scull_eq_icon_nb.Scull_eq_icon_nb")}
    };

    const FMetricStyle& StyleOf(ECombatStatMetric Metric)
    {
        return MetricStyles[FMath::Clamp(static_cast<int32>(Metric), 0, CombatStats::MetricCount - 1)];
    }

    void SetTexture(UImage& Image, UTexture2D* Texture, float Size, const FLinearColor& Tint = FLinearColor::White)
    {
        FSlateBrush Brush;
        Brush.SetResourceObject(Texture);
        Brush.SetImageSize(FVector2D(Size));
        Image.SetBrush(Brush);
        Image.SetColorAndOpacity(Tint);
        Image.SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    }

    void Resize(UImage& Image, float Size)
    {
        FSlateBrush Brush = Image.GetBrush();
        Brush.SetImageSize(FVector2D(Size));
        Image.SetBrush(Brush);
    }

    // Effects are grouped by what the player sees: the same origin, id and name.
    // 플레이어가 보는 기준인 출처·ID·이름이 같은 효과끼리 묶습니다.
    CombatStats::FEffect& FindEffect(TArray<CombatStats::FEffect>& Effects, const FCombatReportLine& Line)
    {
        for (CombatStats::FEffect& Effect : Effects)
        {
            if (Effect.Origin == Line.Origin && Effect.OriginId == Line.OriginId && Effect.Name == Line.Action) return Effect;
        }
        CombatStats::FEffect& Added = Effects.AddDefaulted_GetRef();
        Added.Name = Line.Action;
        Added.Origin = Line.Origin;
        Added.OriginId = Line.OriginId;
        return Added;
    }

    void AddLine(CombatStats::FEffect& Effect, const FCombatReportLine& Line)
    {
        Effect.Amount += Line.Amount;
        Effect.Hits += Line.Count;
        Effect.MaxHit = FMath::Max(Effect.MaxHit, Line.MaxHit);
    }

    void SortByAmount(TArray<CombatStats::FEffect>& Effects)
    {
        Effects.StableSort([](const CombatStats::FEffect& A, const CombatStats::FEffect& B) { return A.Amount > B.Amount; });
    }
}

FText CombatStats::MetricLabel(ECombatStatMetric Metric)
{
    return FText::FromString(StyleOf(Metric).Label);
}

FLinearColor CombatStats::MetricColor(ECombatStatMetric Metric)
{
    return FLinearColor::FromSRGBColor(StyleOf(Metric).Color);
}

void CombatStats::SetMetricIcon(UImage* Image, ECombatStatMetric Metric, float Size)
{
    if (!Image) return;
    SetTexture(*Image, TSoftObjectPtr<UTexture2D>(FSoftObjectPath(StyleOf(Metric).Icon)).LoadSynchronous(), Size, MetricColor(Metric));
}

FText CombatStats::OriginLabel(ECombatReportOrigin Origin)
{
    switch (Origin)
    {
    case ECombatReportOrigin::BasicAttack: return FText::FromString(TEXT("기본 공격"));
    case ECombatReportOrigin::Passive: return FText::FromString(TEXT("장비·패시브 효과"));
    case ECombatReportOrigin::Status: return FText::FromString(TEXT("상태이상"));
    case ECombatReportOrigin::Reflect: return FText::FromString(TEXT("반사"));
    case ECombatReportOrigin::Environment: return FText::FromString(TEXT("환경"));
    default: return FText::FromString(TEXT("스킬"));
    }
}

float CombatStats::MetricValue(const FCombatReportTotals& Totals, ECombatStatMetric Metric)
{
    switch (Metric)
    {
    case ECombatStatMetric::Taken: return Totals.Taken;
    case ECombatStatMetric::Healing: return Totals.Healing;
    case ECombatStatMetric::Shield: return Totals.Shield;
    case ECombatStatMetric::Absorbed: return Totals.Absorbed;
    case ECombatStatMetric::Kills: return Totals.Kills;
    default: return Totals.Dealt;
    }
}

FText CombatStats::Number(float Value)
{
    FNumberFormattingOptions Format;
    Format.SetUseGrouping(true);
    Format.SetMaximumFractionalDigits(FMath::Abs(Value) < 100.f ? 1 : 0);
    return FText::AsNumber(Value, &Format);
}

float CombatStats::Share(float Value, float Total)
{
    return Total > 0.f ? FMath::Clamp(Value / Total, 0.f, 1.f) : 0.f;
}

FText CombatStats::Percent(float Ratio)
{
    FNumberFormattingOptions Format;
    Format.SetMaximumFractionalDigits(1);
    return FText::AsPercent(Ratio, &Format);
}

FText CombatStats::Duration(double Seconds)
{
    const int32 Whole = FMath::Max(0, FMath::FloorToInt32(Seconds));
    if (Whole < 60) return FText::FromString(FString::Printf(TEXT("%.1f초"), FMath::Max(0.0, Seconds)));
    return FText::FromString(FString::Printf(TEXT("%d분 %02d초"), Whole / 60, Whole % 60));
}

FString CombatStats::UnitName(const TArray<FCombatReportUnit>& Units, int32 Index)
{
    if (!Units.IsValidIndex(Index)) return TEXT("상태 효과");
    // Same-named units are numbered within their own side only; the side already tells allies from enemies.
    // 같은 이름의 번호는 같은 진영 안에서만 붙입니다. 아군과 적군은 진영으로 이미 구분됩니다.
    const FString& Name = Units[Index].Name;
    int32 Ordinal = 0;
    int32 Matches = 0;
    for (int32 Other = 0; Other < Units.Num(); ++Other)
    {
        if (Units[Other].bEnemy != Units[Index].bEnemy || Units[Other].Name != Name) continue;
        ++Matches;
        if (Other == Index) Ordinal = Matches;
    }
    if (Matches <= 1) return Name;
    // A name that already ends in a number takes its ordinal in brackets so the two numbers do not run together.
    // 이름이 이미 숫자로 끝나면 두 숫자가 이어 보이지 않도록 번호를 괄호에 넣습니다.
    if (!Name.IsEmpty() && FChar::IsDigit(Name[Name.Len() - 1])) return FString::Printf(TEXT("%s (%d)"), *Name, Ordinal);
    return FString::Printf(TEXT("%s %d"), *Name, Ordinal);
}

float CombatStats::RankTeam(const TArray<FCombatReportUnit>& Units, const TArray<FCombatReportTotals>& Totals, bool bEnemy, ECombatStatMetric Metric, TArray<FEntry>& OutEntries)
{
    OutEntries.Reset();
    float Total = 0.f;
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        if (Units[Index].bEnemy != bEnemy) continue;
        const float Value = Totals.IsValidIndex(Index) ? MetricValue(Totals[Index], Metric) : 0.f;
        OutEntries.Add({Index, Value});
        Total += Value;
    }
    OutEntries.StableSort([](const FEntry& A, const FEntry& B) { return A.Value > B.Value; });
    return Total;
}

void CombatStats::GroupSpecies(const TArray<FCombatReportUnit>& Units, const TArray<FEntry>& Entries, TArray<FGroup>& OutGroups)
{
    OutGroups.Reset();
    for (const FEntry& Entry : Entries)
    {
        if (!Units.IsValidIndex(Entry.Unit)) continue;
        const FName MonsterId = Units[Entry.Unit].MonsterId;
        FGroup* Group = MonsterId.IsNone() ? nullptr : OutGroups.FindByPredicate([MonsterId](const FGroup& Candidate) { return Candidate.MonsterId == MonsterId; });
        if (!Group)
        {
            Group = &OutGroups.AddDefaulted_GetRef();
            Group->MonsterId = MonsterId;
            Group->Name = Units[Entry.Unit].Name;
        }
        Group->Value += Entry.Value;
        Group->Members.Add(Entry);
    }
    for (FGroup& Group : OutGroups)
    {
        if (Group.Members.Num() == 1) Group.Name = UnitName(Units, Group.Members[0].Unit);
    }
    OutGroups.StableSort([](const FGroup& A, const FGroup& B) { return A.Value > B.Value; });
}

CombatStats::FBreakdown CombatStats::Describe(const FCombatReport& Report, int32 Unit)
{
    FBreakdown Result;
    for (const FCombatReportLine& Line : Report.Lines)
    {
        if (Line.Source != Unit) continue;
        if (Line.Kind == ECombatReportKind::Heal)
        {
            AddLine(FindEffect(Result.Healing, Line), Line);
            Result.Healed += Line.Amount;
            continue;
        }
        if (Line.Kind == ECombatReportKind::Shield)
        {
            AddLine(FindEffect(Result.Shields, Line), Line);
            Result.Shielded += Line.Amount;
            continue;
        }
        AddLine(FindEffect(Result.Damage, Line), Line);
        Result.Dealt += Line.Amount;
        FEffect* Origin = Result.Origins.FindByPredicate([&Line](const FEffect& Candidate) { return Candidate.Origin == Line.Origin; });
        if (!Origin)
        {
            Origin = &Result.Origins.AddDefaulted_GetRef();
            Origin->Origin = Line.Origin;
            Origin->Name = OriginLabel(Line.Origin).ToString();
        }
        AddLine(*Origin, Line);
        FEffect* Target = Result.Targets.FindByPredicate([&Line](const FEffect& Candidate) { return Candidate.Unit == Line.Target; });
        if (!Target)
        {
            Target = &Result.Targets.AddDefaulted_GetRef();
            Target->Unit = Line.Target;
            Target->Name = UnitName(Report.Units, Line.Target);
        }
        AddLine(*Target, Line);
    }
    for (const FCombatReportUse& Use : Report.Uses)
    {
        if (Use.Unit != Unit) continue;
        // Count the use once, on the list where the skill left a record; a skill that never landed still shows its uses.
        // 사용 횟수는 스킬이 기록을 남긴 목록 한 곳에만 더하며 한 번도 적중하지 않은 스킬도 사용 횟수를 표시합니다.
        FEffect* Effect = nullptr;
        for (TArray<FEffect>* Effects : {&Result.Damage, &Result.Healing, &Result.Shields})
        {
            FEffect* Named = nullptr;
            FEffect* Any = nullptr;
            for (FEffect& Candidate : *Effects)
            {
                if (Candidate.OriginId != Use.SkillId || (Candidate.Origin != ECombatReportOrigin::Skill && Candidate.Origin != ECombatReportOrigin::BasicAttack)) continue;
                if (!Any) Any = &Candidate;
                if (!Named && Candidate.Name == Use.Action) Named = &Candidate;
            }
            Effect = Named ? Named : Any;
            if (Effect) break;
        }
        if (!Effect)
        {
            Effect = &Result.Damage.AddDefaulted_GetRef();
            Effect->Name = Use.Action;
            Effect->OriginId = Use.SkillId;
        }
        Effect->Uses += Use.Count;
    }
    SortByAmount(Result.Origins);
    SortByAmount(Result.Damage);
    SortByAmount(Result.Targets);
    SortByAmount(Result.Healing);
    SortByAmount(Result.Shields);
    return Result;
}

void CombatStats::Unattributed(const FCombatReport& Report, float& OutEnvironment, float& OutStatus)
{
    OutEnvironment = 0.f;
    OutStatus = 0.f;
    for (const FCombatReportLine& Line : Report.Lines)
    {
        if (Line.Kind != ECombatReportKind::Damage || Report.Units.IsValidIndex(Line.Source)) continue;
        (Line.Origin == ECombatReportOrigin::Environment ? OutEnvironment : OutStatus) += Line.Amount;
    }
}

void CombatStats::SetEffectIcon(UImage* Image, const FEffect& Effect, float Size)
{
    if (!Image) return;
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    FSlateBrush Brush;
    if (Effect.Origin == ECombatReportOrigin::Status && UProjectATextBlock::MakeStatusBrush(Effect.Name, Size, Brush))
    {
        Image->SetBrush(Brush);
        Image->SetColorAndOpacity(FLinearColor::White);
        Image->SetVisibility(ESlateVisibility::HitTestInvisible);
        return;
    }
    if (Effect.Origin == ECombatReportOrigin::Skill || Effect.Origin == ECombatReportOrigin::BasicAttack)
    {
        // Weapon actives are identified by their tag and authored skills by their primary asset id.
        // 무기 액티브는 태그로, 제작한 스킬은 주 에셋 ID로 구분합니다.
        const FGameplayTag ActiveTag = FGameplayTag::RequestGameplayTag(Effect.OriginId, false);
        FSoftObjectPath Definition;
        if (!ActiveTag.IsValid() && !Effect.OriginId.IsNone())
        {
            if (const UAssetManager* Assets = UAssetManager::GetIfInitialized()) Definition = Assets->GetPrimaryAssetPath(FPrimaryAssetId::FromString(Effect.OriginId.ToString()));
        }
        const USkillIconSet* Icons = Cast<USkillIconSet>(USkillIconSet::DefaultPath().TryLoad());
        const FSkillIconTile* Tile = Icons ? Icons->Find(ActiveTag, Definition) : nullptr;
        if (Tile && Tile->Texture)
        {
            Brush.SetResourceObject(Tile->Texture);
            Brush.SetUVRegion(FBox2D(Tile->UVMin, Tile->UVMax));
            Brush.SetImageSize(FVector2D(Size));
            Image->SetBrush(Brush);
            Image->SetColorAndOpacity(FLinearColor::White);
            Image->SetVisibility(ESlateVisibility::HitTestInvisible);
            return;
        }
        const USkillDefinitionDataAsset* Skill = Definition.IsValid() ? Cast<USkillDefinitionDataAsset>(Definition.TryLoad()) : nullptr;
        if (Skill && Skill->SkillIcon)
        {
            SetTexture(*Image, Skill->SkillIcon, Size);
            return;
        }
        Theme.SetEquipmentIcon(Image, TEXT("Weapon"));
        Resize(*Image, Size);
        return;
    }
    if (Effect.Origin == ECombatReportOrigin::Environment)
    {
        SetMetricIcon(Image, ECombatStatMetric::Kills, Size);
        return;
    }
    Theme.SetEquipmentIcon(Image, Effect.Origin == ECombatReportOrigin::Reflect ? TEXT("Body") : TEXT("Accessory"));
    Resize(*Image, Size);
}

void CombatStats::StyleFlatButton(UButton* Button)
{
    if (!Button) return;
    FButtonStyle Style;
    Style.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
    Style.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;
    Style.Hovered = FSlateColorBrush(FLinearColor(1.f, 1.f, 1.f, 0.09f));
    Style.Pressed = FSlateColorBrush(FLinearColor(1.f, 1.f, 1.f, 0.18f));
    Style.NormalPadding = FMargin(0.f);
    Style.PressedPadding = FMargin(0.f);
    UProjectUIAudio::BindControl(Button);
    Button->SetStyle(Style);
    Button->SetBackgroundColor(FLinearColor::White);
    Button->SetCursor(EMouseCursor::Hand);
}
