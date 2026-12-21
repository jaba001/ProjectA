#include "UI/Gameplay/TownInnWidget.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"

#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Controller/GameplayPlayerController.h"
#include "Engine/EngineBaseTypes.h"
#include "Game/Run/RunTownServices.h"
#include "UI/Theme/DemonicUITheme.h"

UTownInnWidget::UTownInnWidget()
{
    bIsBackHandler = true;
    bIsModal = true;
}

TOptional<FUIInputConfig> UTownInnWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void UTownInnWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StylePanel(InnPanel);
    Theme.StyleInset(GuestPanel);
    Theme.StyleButton(Button_Leave, true);
    Button_Rest->OnClicked.AddUniqueDynamic(this, &UTownInnWidget::Rest);
    Button_Meditation->OnClicked.AddUniqueDynamic(this, &UTownInnWidget::Meditation);
    Button_Treatment->OnClicked.AddUniqueDynamic(this, &UTownInnWidget::Treatment);
    Button_Leave->OnClicked.AddUniqueDynamic(this, &UTownInnWidget::Leave);
}

void UTownInnWidget::NativeOnDeactivated()
{
    Super::NativeOnDeactivated();
    if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->CloseTownInn();
}

UWidget* UTownInnWidget::NativeGetDesiredFocusTarget() const
{
    return Button_Leave;
}

void UTownInnWidget::RefreshInn(const FGameplayViewState& View)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FGuid Id = Controller ? Controller->GetInventoryCharacterId(View) : FGuid();
    const FRunPartyMember* Guest = View.FindCreatedMember(Id);
    const auto* Resources = View.ResourceViews.FindByPredicate([Id](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Id; });
    if (!Guest || !Resources)
    {
        DeactivateWidget();
        return;
    }

    const int32 Visit = RunTownServices::VisitNumber(View.CompletedNodes.Num());
    TownTitle->SetText(FText::Format(FText::FromString(TEXT("{0}  ·  {1}구간")), View.EncounterProgress.TownName, FText::AsNumber(Visit)));
    Balance->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), FText::AsNumber(Guest->Gold)));
    UGoldInterestTooltipWidget::Refresh(Balance, View, Guest);
    GuestName->SetText(Guest->CharacterName);
    Health->SetText(FText::Format(FText::FromString(TEXT("HP  {0} / {1}")), FText::AsNumber(Guest->CurrentHP), FText::AsNumber(Resources->MaxHP)));
    Mana->SetText(FText::Format(FText::FromString(TEXT("MP  {0} / {1}")), FText::AsNumber(Guest->CurrentMP), FText::AsNumber(Resources->MaxMP)));
    const bool bWaiting = Controller->IsTownServicePending();
    const bool bAvailable = !bWaiting && !Resources->bInnUsed
        && Controller->CanChangeEquipment(View, Id);
    bool bNeedsRecovery = false;
    bool bCanPay = false;
    auto ShowPrice = [&](ETownService Service, UButton* Button, UTextBlock* Label)
    {
        const int32 Price = RunTownServices::Price(Service, Visit);
        const auto Amount = RunTownServices::Recovery(Service, *Guest, Resources->MaxHP, Resources->MaxMP);
        bNeedsRecovery |= Amount.HasEffect();
        bCanPay |= Amount.HasEffect() && Guest->Gold >= Price;
        Button->SetIsEnabled(bAvailable && Amount.HasEffect()
            && Guest->Gold >= Price);
        Label->SetText(FText::Format(FText::FromString(TEXT("{0}G")), FText::AsNumber(Price)));
    };
    ShowPrice(ETownService::Rest, Button_Rest, RestPrice);
    ShowPrice(ETownService::Meditation, Button_Meditation, MeditationPrice);
    ShowPrice(ETownService::Treatment, Button_Treatment, TreatmentPrice);
    const TCHAR* Status = TEXT("원하는 회복 방법을 선택하세요.");
    if (Resources->bInnUsed) Status = TEXT("이 마을에서는 이미 여관을 이용했습니다.");
    else if (bWaiting) Status = TEXT("회복 중입니다.");
    else if (!bAvailable) Status = TEXT("지금은 여관을 이용할 수 없습니다.");
    else if (!bNeedsRecovery) Status = TEXT("생명력과 마나가 모두 가득 찼습니다.");
    else if (!bCanPay) Status = TEXT("골드가 부족합니다.");
    InnStatus->SetText(FText::FromString(Status));
}

void UTownInnWidget::Rest()
{
    if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownService(ETownService::Rest);
}

void UTownInnWidget::Meditation()
{
    if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownService(ETownService::Meditation);
}

void UTownInnWidget::Treatment()
{
    if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownService(ETownService::Treatment);
}

void UTownInnWidget::Leave()
{
    DeactivateWidget();
}
