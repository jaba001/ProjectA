#include "UI/Gameplay/TownChoiceWidget.h"

#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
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
    Button_ChooseTown->OnClicked.AddUniqueDynamic(this, &UTownChoiceCard::Pick);
}

void UTownChoiceCard::Show(const FRunTownChoiceView& Choice, bool bCoop, bool bCanChoose)
{
    const bool bNewTown = TownTag != Choice.TownTag;
    TownTag = Choice.TownTag;
    TownName->SetText(Choice.Name);
    Votes->SetText(bCoop ? FText::Format(FText::FromString(TEXT("{0}표")), Choice.Votes) : FText::GetEmpty());
    const TCHAR* Caption = !bCoop ? TEXT("이곳으로 이동")
        : Choice.bVoted ? TEXT("내가 투표한 마을")
        : bCanChoose ? TEXT("이곳에 투표") : TEXT("투표 대기 중");
    ChoiceCaption->SetText(FText::FromString(Caption));
    Button_ChooseTown->SetIsEnabled(bCanChoose && TownTag.IsValid());

    const FSoftObjectPath Path = Choice.Preview.ToSoftObjectPath();
    if (Path == RequestedPreview && !bNewTown
        && PreviewFocusX == Choice.PreviewFocusX) return;
    RequestedPreview = Path;
    PreviewFocusX = Choice.PreviewFocusX;
    TownPreview->SetVisibility(ESlateVisibility::Hidden);
    TownPreview->SetBrushFromTexture(nullptr);
    PreviewNote->SetVisibility(ESlateVisibility::HitTestInvisible);
    PreviewNote->SetText(FText::FromString(TEXT("전경을 불러오는 중")));
    if (Path.IsNull() || Choice.Preview.IsValid()) PreviewReady(Path);
    else UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate::CreateUObject(this, &UTownChoiceCard::PreviewReady, Path));
}

void UTownChoiceCard::PreviewReady(FSoftObjectPath Path)
{
    // A reused card can already be displaying a different page when the texture arrives.
    // 전경이 로드되기 전에 다른 페이지에서 같은 카드를 재사용할 수 있습니다.
    if (RequestedPreview != Path) return;
    UTexture2D* Texture = Cast<UTexture2D>(Path.ResolveObject());
    if (!Texture)
    {
        PreviewNote->SetText(FText::FromString(TEXT("전경 정보 없음")));
        UE_LOG(LogProjectA, Warning, TEXT("마을 선택 전경을 불러오지 못했습니다. %s %s"), *TownTag.ToString(), *Path.ToString());
        return;
    }
    PreviewNote->SetVisibility(ESlateVisibility::Collapsed);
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
    Button_PreviousTowns->OnClicked.AddUniqueDynamic(this, &UTownChoiceWidget::PreviousPage);
    Button_NextTowns->OnClicked.AddUniqueDynamic(this, &UTownChoiceWidget::NextPage);
}

void UTownChoiceWidget::ResetChoices()
{
    Choices.Reset();
    TownCards->ClearChildren();
    Page = 0;
}

void UTownChoiceWidget::Show(const FGameplayViewState& View)
{
    if (View.TownChoices.IsEmpty()) return;
    const bool bNewList = Choices.IsEmpty() || Choices[0].TownTag != View.TownChoices[0].TownTag;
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
    else Summary = FText::Format(FText::FromString(TEXT("후보 {0}곳 중 다음에 방문할 마을을 선택하세요.")), Choices.Num());
    ChoiceSummary->SetText(Summary);
    ChoiceMessage->SetText(View.FlowMessage);
    const int32 InitialPage = Mine == INDEX_NONE ? 0 : Mine / TownCardsPerPage;
    ShowPage(bNewList ? InitialPage : Page, bNewList);
}

bool UTownChoiceWidget::CanPick() const
{
    return !bPaused && !Choices.ContainsByPredicate([](const FRunTownChoiceView& Choice) { return Choice.bVoted; });
}

void UTownChoiceWidget::ShowPage(int32 NewPage, bool bFocus)
{
    if (Choices.IsEmpty()) return;
    const int32 Pages = FMath::DivideAndRoundUp(Choices.Num(), TownCardsPerPage);
    Page = FMath::Clamp(NewPage, 0, Pages - 1);
    PageNumber->SetText(Pages > 1 ? FText::Format(FText::FromString(TEXT("{0} / {1}")), Page + 1, Pages) : FText::GetEmpty());
    const ESlateVisibility Controls = Pages > 1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    Button_PreviousTowns->SetVisibility(Controls);
    Button_NextTowns->SetVisibility(Controls);
    Button_PreviousTowns->SetIsEnabled(Page > 0);
    Button_NextTowns->SetIsEnabled(Page + 1 < Pages);
    const int32 First = Page * TownCardsPerPage;
    const int32 Count = FMath::Min(TownCardsPerPage, Choices.Num() - First);
    while (TownCards->GetChildrenCount() > Count) TownCards->RemoveChildAt(TownCards->GetChildrenCount() - 1);
    while (TownCards->GetChildrenCount() < Count)
    {
        UClass* Class = LoadClass<UTownChoiceCard>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownChoiceCard.WBP_TownChoiceCard_C"));
        UTownChoiceCard* Card = Class ? CreateWidget<UTownChoiceCard>(this, Class) : nullptr;
        if (!Card)
        {
            UE_LOG(LogProjectA, Warning, TEXT("WBP_TownChoiceCard를 불러오지 못했습니다."));
            ChoiceMessage->SetText(FText::FromString(TEXT("마을 선택 카드를 불러올 수 없습니다.")));
            return;
        }
        Card->OnPicked.BindUObject(this, &UTownChoiceWidget::Pick);
        TownCards->AddChildToHorizontalBox(Card);
    }
    const bool bCanChoose = CanPick();
    for (int32 Index = 0; Index < Count; ++Index)
    {
        UTownChoiceCard* Card = CastChecked<UTownChoiceCard>(TownCards->GetChildAt(Index));
        Card->Show(Choices[First + Index], bCoop, bCanChoose);
        if (bFocus && Index == 0) Card->FocusChoice();
    }
}

void UTownChoiceWidget::PreviousPage()
{
    ShowPage(Page - 1, true);
}

void UTownChoiceWidget::NextPage()
{
    ShowPage(Page + 1, true);
}

void UTownChoiceWidget::Pick(FGameplayTag TownTag)
{
    if (!CanPick() || !Choices.ContainsByPredicate([TownTag](const FRunTownChoiceView& Choice) { return Choice.TownTag == TownTag; })) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownChoice(TownTag);
}
