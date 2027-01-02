#include "UI/Theme/ProjectATextBlock.h"
#include "UI/Theme/ProjectALineBreakIterator.h"
#include "Widgets/Text/STextBlock.h"
#include "UI/MainMenu/EncyclopediaCatalog.h"
#include "Engine/Texture2D.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Slate/DeferredCleanupSlateBrush.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/SRichTextBlock.h"

namespace
{
    // Each name identifies a tile in the three-column atlas.
    // 각 이름은 가로 세 칸인 아이콘 시트의 한 칸에 대응합니다.
    const TCHAR* const StatusNames[] = {TEXT("화상"), TEXT("중독"), TEXT("출혈"), TEXT("냉각"), TEXT("스턴"), TEXT("감전")};

    UTexture2D* LoadStatusSheet()
    {
        static const TSoftObjectPtr<UTexture2D> Atlas(FSoftObjectPath(TEXT("/Game/User_JeHoon/UI/Shared/StatusIcons/T_StatusIcons.T_StatusIcons")));
        UTexture2D* Texture = Atlas.LoadSynchronous();
        ensureMsgf(Texture, TEXT("상태이상 아이콘 시트를 불러올 수 없습니다."));
        return Texture;
    }

    const TCHAR* MatchStatus(const FString& Source, int32 Index)
    {
        if (Index && FChar::IsAlpha(Source[Index - 1])) return nullptr;
        for (const TCHAR* Name : StatusNames)
        {
            if (FStringView(Source).RightChop(Index).StartsWith(Name)) return Name;
        }
        return nullptr;
    }

    FText WithStatusIcons(const FText& Plain, bool bItemLabel)
    {
        const FString Source = Plain.ToString();
        FString Result;
        Result.Reserve(Source.Len());
        for (int32 Index = 0; Index < Source.Len(); ++Index)
        {
            const TCHAR Ch = Source[Index];
            if (Ch == TEXT('&')) Result += TEXT("&amp;");
            else if (Ch == TEXT('<')) Result += TEXT("&lt;");
            else if (Ch == TEXT('>')) Result += TEXT("&gt;");
            else
            {
                if (const TCHAR* Name = bItemLabel ? nullptr : MatchStatus(Source, Index))
                {
                    Result += FString::Printf(TEXT("<status name=\"%s\"/>"), Name);
                    Result += Name;
                    Index += FCString::Strlen(Name) - 1;
                }
                else Result.AppendChar(Ch);
            }
        }
        if (bItemLabel)
        {
            Result.ReplaceInline(TEXT("(화염 각인)"), TEXT("<mark name=\"화염 각인\"/>"));
            Result.ReplaceInline(TEXT("(냉기 각인)"), TEXT("<mark name=\"냉기 각인\"/>"));
        }
        return FText::FromString(MoveTemp(Result));
    }
}

bool UProjectATextBlock::MakeStatusBrush(const FString& Name, float Size, FSlateBrush& Brush)
{
    const int32 Tile = MakeArrayView(StatusNames).IndexOfByPredicate([&Name](const TCHAR* Candidate) { return Name == Candidate; });
    if (Tile == INDEX_NONE) return false;
    UTexture2D* Texture = LoadStatusSheet();
    if (!Texture) return false;
    const FVector2D Origin(Tile % 3, Tile / 3);
    const FVector2D Grid(3, 2);
    Brush.SetResourceObject(Texture);
    Brush.SetImageSize(FVector2D(Size));
    Brush.SetUVRegion(FBox2D((Origin + FVector2D(0.005)) / Grid, (Origin + FVector2D(0.995)) / Grid));
    return true;
}

bool UProjectATextBlock::ContainsStatus(const FText& Text)
{
    const FString Source = Text.ToString();
    for (int32 Index = 0; Index < Source.Len(); ++Index)
    {
        if (MatchStatus(Source, Index)) return true;
    }
    return false;
}

void UProjectATextBlock::EnableStatusIcons(UTextBlock* InHelp)
{
    Help = InHelp;
    // Keep the texture ready before Slate paints the first frame of a transient tooltip.
    // 임시 툴팁의 첫 프레임을 그리기 전에 텍스처를 준비해 유지합니다.
    StatusSheet = LoadStatusSheet();
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UProjectATextBlock::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    RichText.Reset();
}

void UProjectATextBlock::OnTextChanged()
{
    Super::OnTextChanged();
    if (RichText)
    {
        if (bItemLabel) OnFontChanged();
        RichText->SetText(WithStatusIcons(GetText(), bItemLabel));
    }
}

void UProjectATextBlock::OnFontChanged()
{
    Super::OnFontChanged();
    if (RichText)
    {
        FTextBlockStyle Style;
        Style.SetFont(GetFont()).SetColorAndOpacity(GetColorAndOpacity()).SetShadowOffset(GetShadowOffset()).SetShadowColorAndOpacity(GetShadowColorAndOpacity());
        RichText->SetTextStyle(Style);
    }
}

TSharedRef<SWidget> UProjectATextBlock::RebuildWidget()
{
    if (StatusSheet || bItemLabel)
    {
        const auto Mark = FWidgetDecorator::FCreateWidget::CreateWeakLambda(this, [this](const FTextRunInfo& Info, const ISlateStyle*)
        {
            const FString Name = Info.MetaData.FindRef(TEXT("name"));
            const FColor Color = Name == TEXT("화염 각인") ? FColor(255, 92, 48) : FColor(104, 210, 255);
            const auto Label = SNew(STextBlock)
                .Text(FText::FromString(TEXT("(") + Name + TEXT(")")))
                .Font(GetFont())
                .ColorAndOpacity(FLinearColor::FromSRGBColor(Color))
                .Visibility(EVisibility::HitTestInvisible);
            return FSlateWidgetRun::FWidgetRunInfo(Label, static_cast<int16>(-GetFont().Size * 0.28f));
        });
        const auto Factory = FWidgetDecorator::FCreateWidget::CreateWeakLambda(this, [this](const FTextRunInfo& Info, const ISlateStyle*)
        {
            const FString Name = Info.MetaData.FindRef(TEXT("name"));
            const float Size = FMath::RoundToFloat(GetFont().Size * 1.35f);
            FSlateBrush Brush;
            if (!MakeStatusBrush(Name, Size, Brush)) return FSlateWidgetRun::FWidgetRunInfo(SNullWidget::NullWidget, 0);
            const auto Image = SNew(SImage)
                .Image_Lambda([Resource = FDeferredCleanupSlateBrush::CreateBrush(Brush)]() { return Resource->GetSlateBrush(); })
                .Visibility(EVisibility::Visible)
                .ToolTipText_Lambda([Name]() { return EncyclopediaCatalog::StatusDescription(Name); });
            if (Help.IsValid())
            {
                // Slate skips nested tooltips. Show the rule in the item panel instead.
                // Slate는 중첩 툴팁을 생략하므로 아이템 패널 안에서 규칙을 표시합니다.
                Image->SetOnMouseEnter(FNoReplyPointerEventHandler::CreateWeakLambda(this, [this, Name](const FGeometry&, const FPointerEvent&)
                {
                    if (Help.IsValid()) Help->SetText(EncyclopediaCatalog::StatusDescription(Name));
                }));
                Image->SetOnMouseLeave(FSimpleNoReplyPointerEventHandler::CreateWeakLambda(this, [this](const FPointerEvent&)
                {
                    if (Help.IsValid()) Help->SetText(FText::GetEmpty());
                }));
            }
            return FSlateWidgetRun::FWidgetRunInfo(Image, static_cast<int16>(-Size * 0.15f));
        });
        // The block initializes its break iterator after the layout factory returns.
        // 텍스트 블록이 레이아웃 생성 후 줄바꿈 정책을 초기화하므로 생성 완료 뒤에 적용합니다.
        TSharedPtr<FSlateTextLayout> Layout;
        RichText = SNew(SRichTextBlock)
            .CreateSlateTextLayout_Lambda([&Layout](SWidget* Owner, const FTextBlockStyle& Style)
            {
                Layout = FSlateTextLayout::Create(Owner, Style);
                return Layout.ToSharedRef();
            })
            + SRichTextBlock::WidgetDecorator(TEXT("status"), Factory)
            + SRichTextBlock::WidgetDecorator(TEXT("mark"), Mark);
        Layout->SetLineBreakIterator(MakeShared<FProjectALineBreakIterator>());
        return RichText.ToSharedRef();
    }
    // The line-break policy is a construction argument, so the Slate widget is created here; SynchronizeProperties applies the rest.
    // 줄바꿈 정책은 생성 인자이므로 여기서 Slate 위젯을 만들고 나머지 속성은 SynchronizeProperties가 적용합니다.
    MyTextBlock = SNew(STextBlock).SimpleTextMode(bSimpleTextMode).LineBreakPolicy(MakeShared<FProjectALineBreakIterator>());
    return MyTextBlock.ToSharedRef();
}

void UProjectATextBlock::SynchronizeProperties()
{
    Super::SynchronizeProperties();
    if (RichText)
    {
        SynchronizeTextLayoutProperties(*RichText);
        OnFontChanged();
        OnTextChanged();
    }
    // Never split inside a word: at small UI scales rounded glyphs make a tight word slightly wider than its box, and per-character wrapping turned that into broken words.
    // 단어 안에서는 절대 자르지 않습니다. 작은 UI 배율에서 반올림된 글자가 좁은 칸보다 조금 넓어지면 글자 단위 줄바꿈이 단어를 깨뜨렸습니다.
    if (MyTextBlock.IsValid())
    {
        MyTextBlock->SetWrappingPolicy(ETextWrappingPolicy::DefaultWrapping);
    }
}
