#include "UI/Gameplay/TownChoiceWidget.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Controller/GameplayPlayerController.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "ProjectA.h"

namespace
{
    constexpr int32 TownCardsPerPage = 3;
}

void UTownChoiceCard::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UProjectUIAudio::BindControls(WidgetTree);
    Button_ChooseTown->OnClicked.AddUniqueDynamic(this, &UTownChoiceCard::Pick);
}

void UTownChoiceCard::Show(const FRunTownChoiceView& Choice, bool bCoop, bool bCanChoose)
{
    ShowPreview(Choice);
    TownName->SetText(Choice.Name);
    Votes->SetText(bCoop ? FText::Format(FText::FromString(TEXT("{0}표")), Choice.Votes) : FText::GetEmpty());
    const TCHAR* Caption = !bCoop ? TEXT("이곳으로 이동")
        : Choice.bVoted ? TEXT("내가 투표한 마을")
        : bCanChoose ? TEXT("이곳에 투표") : TEXT("투표 대기 중");
    ChoiceCaption->SetText(FText::FromString(Caption));
    Button_ChooseTown->SetIsEnabled(bCanChoose && TownTag.IsValid());
}

void UTownChoicePreview::ShowPreview(const FRunTownChoiceView& Choice)
{
    const FSoftObjectPath Path = Choice.Preview.ToSoftObjectPath();
    if (Path == RequestedPreview && TownTag == Choice.TownTag
        && PreviewFocusX == Choice.PreviewFocusX) return;
    TownTag = Choice.TownTag;
    RequestedPreview = Path;
    PreviewFocusX = Choice.PreviewFocusX;
    TownPreview->SetVisibility(ESlateVisibility::Hidden);
    TownPreview->SetBrushFromTexture(nullptr);
    if (PreviewNote)
    {
        PreviewNote->SetVisibility(ESlateVisibility::HitTestInvisible);
        PreviewNote->SetText(FText::FromString(TEXT("전경을 불러오는 중")));
    }
    if (Path.IsNull() || Choice.Preview.IsValid()) PreviewReady(Path);
    else UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate::CreateUObject(this, &UTownChoicePreview::PreviewReady, Path));
}

void UTownChoicePreview::PreviewReady(FSoftObjectPath Path)
{
    // A reused card can already be displaying a different page when the texture arrives.
    // 전경이 로드되기 전에 다른 페이지에서 같은 카드를 재사용할 수 있습니다.
    if (RequestedPreview != Path) return;
    UTexture2D* Texture = Cast<UTexture2D>(Path.ResolveObject());
    if (!Texture)
    {
        if (PreviewNote) PreviewNote->SetText(FText::FromString(TEXT("전경 정보 없음")));
        UE_LOG(LogProjectA, Warning, TEXT("마을 선택 전경을 불러오지 못했습니다. %s %s"), *TownTag.ToString(), *Path.ToString());
        return;
    }
    if (PreviewNote) PreviewNote->SetVisibility(ESlateVisibility::Collapsed);
    TownPreview->SetBrushFromTexture(Texture, true);
    // The scale box clips the original image. Limit the shift to the overflow on either side.
    // 스케일 박스가 원본 그림을 자르므로 양옆으로 넘치는 범위 안에서만 중심을 옮깁니다.
    const UCanvasPanelSlot* Frame = Cast<UCanvasPanelSlot>(TownPreview->GetParent()->Slot);
    const FVector2D Size = Frame ? Frame->GetSize() : FVector2D::ZeroVector;
    const FVector2D Image = TownPreview->GetBrush().GetImageSize();
    const double Overflow = Size.Y > 0.0 ? FMath::Max(0.0, Image.X - Image.Y * Size.X / Size.Y) * 0.5 : 0.0;
    TownPreview->SetRenderTranslation(FVector2D(FMath::Clamp((0.5 - PreviewFocusX) * Image.X, -Overflow, Overflow), 0.0));
    TownPreview->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTownChoiceThumbnail::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UProjectUIAudio::BindControls(WidgetTree);
    Button_BrowseTown->OnClicked.AddUniqueDynamic(this, &UTownChoiceThumbnail::Browse);
}

void UTownChoiceThumbnail::Show(const FRunTownChoiceView& Choice, int32 Index, bool bCurrentPage)
{
    ShowPreview(Choice);
    ChoiceIndex = Index;
    Button_BrowseTown->SetToolTipText(Choice.Name);
    CurrentPageFrame->SetVisibility(bCurrentPage ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    TownPreview->SetRenderOpacity(bCurrentPage ? 1.f : 0.68f);
}

void UTownChoiceThumbnail::Browse()
{
    OnPreviewClicked.ExecuteIfBound(ChoiceIndex);
}

void UTownChoiceCard::Pick()
{
    if (Button_ChooseTown->GetIsEnabled()) OnPicked.ExecuteIfBound(TownTag);
}

void UTownChoiceCard::FocusChoice()
{
    if (!Button_ChooseTown->GetCachedWidget().IsValid()) return;
    if (Button_ChooseTown->GetIsEnabled() && GetOwningPlayer()) Button_ChooseTown->SetUserFocus(GetOwningPlayer());
}

void UTownChoiceWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UProjectUIAudio::BindControls(WidgetTree);
    Button_PreviousTowns->OnClicked.AddUniqueDynamic(this, &UTownChoiceWidget::PreviousPage);
    Button_NextTowns->OnClicked.AddUniqueDynamic(this, &UTownChoiceWidget::NextPage);
}

void UTownChoiceWidget::ResetChoices()
{
    Choices.Reset();
    TownCards->ClearChildren();
    OutgoingCards->ClearChildren();
    Thumbnails->ClearChildren();
    Thumbnails->SetVisibility(ESlateVisibility::Collapsed);
    SlideProgress = 1.f;
    UpdateSlide();
    Page = 0;
    FocusIndex = 0;
}

void UTownChoiceWidget::Show(const FGameplayViewState& View)
{
    if (View.TownChoices.IsEmpty()) return;
    const bool bNewList = Choices.Num() != View.TownChoices.Num() || Choices[0].TownTag != View.TownChoices[0].TownTag;
    if (bNewList) ResetChoices();
    Choices = View.TownChoices;
    bCoop = View.bPersonalTown;
    bPaused = View.bTownPaused;
    const int32 Mine = Choices.IndexOfByPredicate([](const FRunTownChoiceView& Choice) { return Choice.bVoted; });
    FText Summary;
    if (Mine != INDEX_NONE)
    {
        Summary = FText::Format(FText::FromString(TEXT("{0}에 투표했습니다. 다른 참가자의 투표를 기다리고 있습니다.")), Choices[Mine].Name);
    }
    else if (bCoop)
    {
        Summary = FText::Format(FText::FromString(TEXT("{0}곳 중 한 곳에 투표하세요. 최다 득표 마을이 여러 곳이면 그중 한 곳을 추첨합니다.")), Choices.Num());
    }
    else if (Choices.Num() > TownCardsPerPage) Summary = FText::Format(FText::FromString(TEXT("후보 {0}곳 중 한 곳을 선택하세요. 마우스 휠이나 아래 그림으로 페이지를 넘길 수 있습니다.")), Choices.Num());
    else Summary = FText::Format(FText::FromString(TEXT("후보 {0}곳 중 다음에 방문할 마을을 선택하세요.")), Choices.Num());
    ChoiceSummary->SetText(Summary);
    ChoiceMessage->SetText(View.FlowMessage);
    if (bNewList) FocusIndex = FMath::Max(0, Mine);
    ShowPage(bNewList ? FocusIndex / TownCardsPerPage : Page, false);
    if (bNewList) Browse(FocusIndex);
}

bool UTownChoiceWidget::CanPick() const
{
    return !bPaused && !Choices.ContainsByPredicate([](const FRunTownChoiceView& Choice) { return Choice.bVoted; });
}

void UTownChoiceWidget::ShowPage(int32 NewPage, bool bAnimate)
{
    if (Choices.IsEmpty()) return;
    const int32 Pages = FMath::DivideAndRoundUp(Choices.Num(), TownCardsPerPage);
    if (bAnimate && Page != NewPage
        && SlideDuration > 0.f && CardViewport->GetCachedGeometry().GetLocalSize().X > 0.f)
    {
        FillCards(OutgoingCards, Page);
        SlideDirection = NewPage > Page ? 1.f : -1.f;
        SlideProgress = 0.f;
        UpdateSlide();
    }
    const int32 TargetPage = FMath::Clamp(NewPage, 0, Pages - 1);
    if (bAnimate && Page != TargetPage) UProjectUIAudio::Play(this, EProjectUISound::Page);
    Page = TargetPage;
    PageNumber->SetText(Pages > 1 ? FText::Format(FText::FromString(TEXT("{0} / {1}")), Page + 1, Pages) : FText::GetEmpty());
    const ESlateVisibility Controls = Pages > 1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    Button_PreviousTowns->SetVisibility(Controls);
    Button_NextTowns->SetVisibility(Controls);
    Button_PreviousTowns->SetIsEnabled(Page > 0);
    Button_NextTowns->SetIsEnabled(Page + 1 < Pages);
    FillCards(TownCards, Page);
    UpdateThumbnails();
}

void UTownChoiceWidget::FillCards(UHorizontalBox* Row, int32 PageIndex)
{
    const int32 First = PageIndex * TownCardsPerPage;
    const int32 Count = FMath::Min(TownCardsPerPage, Choices.Num() - First);
    while (Row->GetChildrenCount() > Count) Row->RemoveChildAt(Row->GetChildrenCount() - 1);
    while (Row->GetChildrenCount() < Count)
    {
        UClass* Class = LoadClass<UTownChoiceCard>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownChoiceCard.WBP_TownChoiceCard_C"));
        UTownChoiceCard* Card = Class ? CreateWidget<UTownChoiceCard>(this, Class) : nullptr;
        if (!Card)
        {
            UE_LOG(LogProjectA, Warning, TEXT("WBP_TownChoiceCard를 불러오지 못했습니다."));
            ChoiceMessage->SetText(FText::FromString(TEXT("마을 선택 카드를 불러올 수 없습니다.")));
            return;
        }
        if (Row == TownCards) Card->OnPicked.BindUObject(this, &UTownChoiceWidget::Pick);
        Row->AddChildToHorizontalBox(Card);
    }
    const bool bCanChoose = CanPick();
    for (int32 Index = 0; Index < Count; ++Index)
    {
        UTownChoiceCard* Card = CastChecked<UTownChoiceCard>(Row->GetChildAt(Index));
        Card->Show(Choices[First + Index], bCoop, bCanChoose);
    }
}

void UTownChoiceWidget::UpdateThumbnails()
{
    const bool bPaged = Choices.Num() > TownCardsPerPage;
    Thumbnails->SetVisibility(bPaged ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    if (!bPaged) return;
    if (Thumbnails->GetChildrenCount() < Choices.Num())
    {
        UClass* Class = LoadClass<UTownChoiceThumbnail>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownChoiceThumbnail.WBP_TownChoiceThumbnail_C"));
        while (Thumbnails->GetChildrenCount() < Choices.Num())
        {
            UTownChoiceThumbnail* Item = Class ? CreateWidget<UTownChoiceThumbnail>(this, Class) : nullptr;
            if (!Item)
            {
                UE_LOG(LogProjectA, Warning, TEXT("WBP_TownChoiceThumbnail을 불러오지 못했습니다."));
                return;
            }
            Item->OnPreviewClicked.BindUObject(this, &UTownChoiceWidget::Browse);
            Thumbnails->AddChildToHorizontalBox(Item);
        }
    }
    for (int32 Index = 0; Index < Choices.Num(); ++Index)
    {
        CastChecked<UTownChoiceThumbnail>(Thumbnails->GetChildAt(Index))->Show(Choices[Index], Index, Index / TownCardsPerPage == Page);
    }
}

void UTownChoiceWidget::Browse(int32 Index)
{
    if (!Choices.IsValidIndex(Index)) return;
    FocusIndex = Index;
    // Retain the latest request during a slide without interrupting either moving row.
    // 두 줄이 움직이는 동안에는 전환을 끊지 않고 마지막 이동 요청을 기억합니다.
    if (SlideProgress < 1.f) return;
    const int32 TargetPage = Index / TownCardsPerPage;
    if (TargetPage != Page) ShowPage(TargetPage, true);
    if (SlideProgress < 1.f) return;
    if (UTownChoiceCard* Card = Cast<UTownChoiceCard>(TownCards->GetChildAt(Index % TownCardsPerPage))) Card->FocusChoice();
}

void UTownChoiceWidget::UpdateSlide()
{
    const bool bMoving = SlideProgress < 1.f;
    const float Width = CardViewport->GetWidthOverride() * SlideDirection;
    const float Alpha = FMath::InterpEaseInOut(0.f, 1.f, SlideProgress, 2.f);
    OutgoingCards->SetVisibility(bMoving ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    OutgoingCards->SetRenderTranslation(FVector2D(-Width * Alpha, 0.f));
    TownCards->SetVisibility(bMoving ? ESlateVisibility::HitTestInvisible : ESlateVisibility::SelfHitTestInvisible);
    TownCards->SetRenderTranslation(FVector2D(Width * (1.f - Alpha), 0.f));
}

void UTownChoiceWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (SlideProgress >= 1.f) return;
    SlideProgress = FMath::Min(1.f, SlideProgress + InDeltaTime / SlideDuration);
    UpdateSlide();
    if (SlideProgress >= 1.f) Browse(FocusIndex);
}

FReply UTownChoiceWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    const float Delta = InMouseEvent.GetWheelDelta();
    if (Choices.Num() <= TownCardsPerPage || FMath::IsNearlyZero(Delta)) return Super::NativeOnMouseWheel(InGeometry, InMouseEvent);
    // Cancel the press before a reused button can select another town on release.
    // 버튼을 뗄 때 같은 자리에 들어온 다른 마을이 선택되지 않도록 누르기를 취소합니다.
    if (InMouseEvent.IsMouseButtonDown(EKeys::LeftMouseButton)) return FReply::Handled().ReleaseMouseCapture();
    if (Delta < 0.f) NextPage();
    else PreviousPage();
    return FReply::Handled();
}

void UTownChoiceWidget::PreviousPage()
{
    Browse((FocusIndex / TownCardsPerPage - 1) * TownCardsPerPage);
}

void UTownChoiceWidget::NextPage()
{
    Browse((FocusIndex / TownCardsPerPage + 1) * TownCardsPerPage);
}

void UTownChoiceWidget::Pick(FGameplayTag TownTag)
{
    if (SlideProgress < 1.f || !CanPick()
        || !Choices.ContainsByPredicate([TownTag](const FRunTownChoiceView& Choice) { return Choice.TownTag == TownTag; })) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownChoice(TownTag);
}
