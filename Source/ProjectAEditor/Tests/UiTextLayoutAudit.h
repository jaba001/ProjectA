#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/ListView.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"

namespace UiTextLayoutAudit
{
    struct FIssue
    {
        FString Kind;
        FString Widget;
        FString Text;
        FVector2D Allotted = FVector2D::ZeroVector;
        FVector2D Desired = FVector2D::ZeroVector;
    };

    struct FWrapStats
    {
        int32 Paragraphs = 0;
        int32 Lines = 0;
        int32 Words = 0;
        float WidestWord = 0.f;
        bool bShortLastLine = false;
        bool bDanglingSeparator = false;
    };

    inline bool IsSeparator(const FString& Word)
    {
        return Word == TEXT("·") || Word == TEXT("/") || Word == TEXT("|") || Word == TEXT("-") || Word == TEXT(":") || Word.EndsWith(TEXT(":"));
    }

    // Greedy word wrap with the same whitespace boundaries as the project line-break policy.
    // 프로젝트 줄바꿈 정책과 같은 공백 경계로 단어를 채워 줄 상태를 계산합니다.
    inline FWrapStats MeasureWrap(const FString& Text, const FSlateFontInfo& Font, float Width)
    {
        const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const float Space = Measure->Measure(TEXT(" "), Font).X;
        FWrapStats Stats;
        TArray<FString> Paragraphs;
        Text.ParseIntoArrayLines(Paragraphs, false);
        for (const FString& Paragraph : Paragraphs)
        {
            ++Stats.Paragraphs;
            TArray<FString> Words;
            Paragraph.ParseIntoArrayWS(Words);
            float Line = -1.f;
            int32 Lines = 0;
            int32 LastLineWords = 0;
            FString Previous;
            for (const FString& Word : Words)
            {
                const float WordWidth = Measure->Measure(Word, Font).X;
                Stats.WidestWord = FMath::Max(Stats.WidestWord, WordWidth);
                ++Stats.Words;
                if (Line < 0.f || Line + Space + WordWidth > Width)
                {
                    // A wrapped line that ends on a separator splits a "name · value" pair across lines.
                    // 구분자로 끝난 줄은 "이름 · 값" 묶음을 두 줄로 갈라 놓습니다.
                    if (Line >= 0.f && IsSeparator(Previous)) Stats.bDanglingSeparator = true;
                    ++Lines;
                    Line = WordWidth;
                    LastLineWords = 1;
                }
                else
                {
                    Line += Space + WordWidth;
                    ++LastLineWords;
                }
                Previous = Word;
            }
            Stats.Lines += FMath::Max(1, Lines);
            Stats.bShortLastLine |= Lines > 1 && LastLineWords == 1 && Previous.Len() <= 2;
        }
        return Stats;
    }

    struct FScrollArea
    {
        FSlateRect Viewport;
        EOrientation Orientation;
    };

    struct FContext
    {
        FSlateRect Clip;
        bool bHasClip = false;

        // Expand just the scrollable edge for this child. Keep smaller ancestor clips and all child clips.
        // 이 항목이 스크롤되는 방향의 경계만 넓히며 더 작은 상위 영역과 항목 내부의 잘림은 유지합니다.
        void IncludeScrollChild(const FScrollArea& Area, const FSlateRect& Child)
        {
            if (!bHasClip) return;
            const FSlateRect& View = Area.Viewport;
            if (Area.Orientation == Orient_Vertical)
            {
                if (Clip.Top <= View.Top + 2.f) Clip.Top = FMath::Min(Clip.Top, Child.Top);
                if (Clip.Bottom >= View.Bottom - 2.f) Clip.Bottom = FMath::Max(Clip.Bottom, Child.Bottom);
            }
            else
            {
                if (Clip.Left <= View.Left + 2.f) Clip.Left = FMath::Min(Clip.Left, Child.Left);
                if (Clip.Right >= View.Right - 2.f) Clip.Right = FMath::Max(Clip.Right, Child.Right);
            }
        }

        bool ClipsText(const FSlateRect& Rect) const
        {
            if (!bHasClip) return false;
            return Rect.Right > Clip.Right + 2.f || Rect.Bottom > Clip.Bottom + 2.f
                || Rect.Left < Clip.Left - 2.f || Rect.Top < Clip.Top - 2.f;
        }
    };

    struct FWidgetIndex
    {
        TMap<const SWidget*, const UTextBlock*> Owners;
        TMap<const SWidget*, FScrollArea> ScrollChildren;

        void AddScrollChild(const UWidget* Child, const FScrollArea& Area)
        {
            if (!Child) return;
            const TSharedPtr<SWidget> Cached = Child->GetCachedWidget();
            if (Cached.IsValid()) ScrollChildren.Add(Cached.Get(), Area);
        }
    };

    inline void Visit(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry, FContext Context, const FWidgetIndex& Widgets, TArray<FIssue>& OutIssues)
    {
        if (!Widget->GetVisibility().IsVisible()) return;
        if (const FScrollArea* Area = Widgets.ScrollChildren.Find(&Widget.Get())) Context.IncludeScrollChild(*Area, Geometry.GetLayoutBoundingRect());
        const FName Type = Widget->GetType();
        if (Type == TEXT("STextBlock"))
        {
            const STextBlock& Block = static_cast<const STextBlock&>(Widget.Get());
            const FString Text = Block.GetText().ToString().TrimStartAndEnd();
            const FVector2D Allotted = Geometry.GetLocalSize();
            const FVector2D Desired = Block.GetDesiredSize();
            if (!Text.IsEmpty() && Allotted.X > 1.f && Allotted.Y > 1.f)
            {
                const UTextBlock* const* Owner = Widgets.Owners.Find(&Block);
                const FString Name = Owner ? (*Owner)->GetPathName() : TEXT("(Slate)");
                auto Add = [&](const TCHAR* Kind)
                {
                    OutIssues.Add({Kind, Name, Text, Allotted, Desired});
                };
                // Desired beyond the allotted box means the text is clipped or spills outside its control.
                // 원하는 크기가 할당 영역보다 크면 텍스트가 잘리거나 컨트롤 밖으로 넘칩니다.
                if (Desired.X > Allotted.X + 1.5f) Add(TEXT("가로 넘침"));
                if (Desired.Y > Allotted.Y + 1.5f) Add(TEXT("세로 잘림"));
                if (Context.ClipsText(Geometry.GetLayoutBoundingRect())) Add(TEXT("상위 영역 밖 잘림"));
                float Width = Block.GetAutoWrapText() ? Allotted.X - Block.GetMargin().GetTotalSpaceAlong<Orient_Horizontal>() : FLT_MAX;
                if (Owner && (*Owner)->GetWrapTextAt() > 0.f) Width = FMath::Min(Width, (*Owner)->GetWrapTextAt());
                FWrapStats Stats = MeasureWrap(Text, Block.GetFont(), Width);
                // Outline and shaping make rendered lines slightly wider than the raw measure, so match the rendered line count first.
                // 외곽선과 글자 조합 때문에 실제 줄이 측정보다 약간 넓으므로 먼저 실제 렌더링 줄 수에 맞춥니다.
                const float LineHeight = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(TEXT("가"), Block.GetFont()).Y;
                const int32 RenderedLines = LineHeight > 0.f ? FMath::RoundToInt((Desired.Y - Block.GetMargin().GetTotalSpaceAlong<Orient_Vertical>()) / LineHeight) : Stats.Lines;
                for (float Shrink = 0.98f; Width < FLT_MAX && Stats.Lines < RenderedLines && Shrink >= 0.84f; Shrink -= 0.02f) Stats = MeasureWrap(Text, Block.GetFont(), Width * Shrink);
                // Only text whose rendered height shows more lines than its authored paragraphs is judged; the scale-1 simulation alone misreads tight labels at small UI scales.
                // 렌더링 높이상 작성된 문단보다 줄이 많은 텍스트만 판정합니다. 배율 1 시뮬레이션만으로는 작은 UI 배율의 꽉 찬 라벨을 줄바꿈으로 오판합니다.
                if (RenderedLines <= Stats.Paragraphs) {}
                else if (Width < FLT_MAX && Stats.WidestWord > Width + 2.f) Add(TEXT("단어 중간 분할"));
                else if (Width < FLT_MAX && Stats.Lines > Stats.Paragraphs)
                {
                    if (Stats.Lines >= 3 && Stats.Lines >= Stats.Words) Add(TEXT("단어마다 줄바꿈"));
                    else if (Stats.bDanglingSeparator) Add(TEXT("구분자에서 분할"));
                    else if (Stats.bShortLastLine) Add(TEXT("짧은 단어 홀로 남음"));
                }
            }
        }
        if (Widget->GetClipping() != EWidgetClipping::Inherit && Widget->GetClipping() != EWidgetClipping::OnDemand)
        {
            const FSlateRect Rect = Geometry.GetLayoutBoundingRect();
            Context.Clip = Context.bHasClip ? Context.Clip.IntersectionWith(Rect) : Rect;
            Context.bHasClip = true;
        }
        // Unpainted links below the scroll edge can retain geometry from the previously selected entry.
        // 스크롤 아래에서 그려지지 않은 링크는 이전 선택 항목의 좌표가 남을 수 있어 현재 배치로 검사합니다.
        FArrangedChildren Children(EVisibility::Visible);
        Widget->ArrangeChildren(Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index) Visit(Children[Index].Widget, Children[Index].Geometry, Context, Widgets, OutIssues);
    }

    // Audit every visible text block in the PIE viewport at its actual laid-out size.
    // PIE 뷰포트에 보이는 모든 텍스트 블록을 실제 배치 크기로 검사합니다.
    inline TArray<FIssue> Run(UWorld* World)
    {
        TArray<FIssue> Issues;
        UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
        const TSharedPtr<SViewport> Root = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
        if (!Root.IsValid()) return Issues;
        FWidgetIndex Widgets;
        for (TObjectIterator<UTextBlock> It; It; ++It)
        {
            if (It->GetWorld() != World) continue;
            const TSharedPtr<SWidget> Cached = It->GetCachedWidget();
            if (Cached.IsValid()) Widgets.Owners.Add(Cached.Get(), *It);
        }
        for (TObjectIterator<UListView> It; It; ++It)
        {
            if (It->GetWorld() != World || !It->GetCachedWidget().IsValid()) continue;
            const TArray<UUserWidget*>& Rows = It->GetDisplayedEntryWidgets();
            if (It->GetNumItems() <= Rows.Num() && It->GetScrollOffset() <= 0.f) continue;
            const FScrollArea Area{It->GetCachedGeometry().GetLayoutBoundingRect(), It->GetOrientation()};
            for (const UUserWidget* Row : Rows) Widgets.AddScrollChild(Row, Area);
        }
        for (TObjectIterator<UScrollBox> It; It; ++It)
        {
            if (It->GetWorld() != World || It->GetScrollOffsetOfEnd() <= 0.f) continue;
            const FScrollArea Area{It->GetCachedGeometry().GetLayoutBoundingRect(), It->GetOrientation()};
            for (const UWidget* Child : It->GetAllChildren()) Widgets.AddScrollChild(Child, Area);
        }
        Visit(Root.ToSharedRef(), Root->GetTickSpaceGeometry(), FContext(), Widgets, Issues);
        return Issues;
    }
}
