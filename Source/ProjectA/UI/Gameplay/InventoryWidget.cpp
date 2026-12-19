#include "UI/Gameplay/InventoryWidget.h"

#include "CommonInputModeTypes.h"
#include "ProjectA.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Controller/GameplayPlayerController.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Misc/App.h"
#include "Profession/ProfessionBase.h"
#include "TimerManager.h"
#include "UI/Gameplay/CharacterEquipmentPanel.h"
#include "UI/Gameplay/CharacterInventoryPanel.h"
#include "UI/Gameplay/SnapshotPortraitSession.h"
#include "UI/Theme/DemonicUITheme.h"
#include "Unit/PlayerUnit.h"

UInventoryWidget::UInventoryWidget()
{
    bIsBackHandler = true;
    bIsModal = true;
}

TOptional<FUIInputConfig> UInventoryWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void UInventoryWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (!EquipmentPanel || !InventoryPanel
        || !InventoryFooter || !Button_CloseInventory)
    {
        UE_LOG(LogProjectA, Warning, TEXT("WBP_InventoryWidget의 장비, 가방 또는 하단 버튼 연결을 확인하세요."));
        return;
    }
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleHud(InventoryFooter);
    Theme.ApplyControls(WidgetTree);
    Theme.StyleButton(Button_CloseInventory, true);
    Button_CloseInventory->OnClicked.AddUniqueDynamic(this, &UInventoryWidget::HandleClose);
    if (!CharacterPanel || !CharacterHeader || !CharacterPortrait || !PortraitStatus
        || !CharacterName || !CharacterProfession || !CharacterStats
        || !CharacterHP || !CharacterMP || !CharacterStrength || !CharacterAgility || !CharacterIntelligence)
    {
        UE_LOG(LogProjectA, Warning, TEXT("WBP_InventoryWidget의 캐릭터 외형과 능력치 위젯 연결을 확인하세요."));
        return;
    }
    Theme.StylePanel(CharacterPanel);
    Theme.StyleSectionHeader(CharacterHeader);
    Theme.StyleText(CharacterName, true);
    Theme.StyleInset(CharacterStats);
    Theme.StyleText(CharacterStrength, true);
    Theme.StyleText(CharacterAgility, true);
    Theme.StyleText(CharacterIntelligence, true);
    CharacterPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
    bCharacterPanelReady = true;
}

void UInventoryWidget::RefreshInventory(const FGameplayViewState& View, FGuid CharacterId)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || CharacterId != Controller->GetInventoryCharacterId(View)) CharacterId.Invalidate();
    if (bCharacterPanelReady) RefreshCharacter(View, CharacterId);
    if (EquipmentPanel) EquipmentPanel->RefreshEquipment(View, CharacterId);
    if (InventoryPanel) InventoryPanel->RefreshInventory(View, CharacterId);
}

void UInventoryWidget::RefreshCharacter(const FGameplayViewState& View, FGuid CharacterId)
{
    const FRunPartyMember* Member = View.FindCreatedMember(CharacterId);
    const FRunPartyPortraitView* Profile = View.SnapshotPartyPortraits.FindByPredicate([CharacterId](const FRunPartyPortraitView& Entry) { return Entry.CharacterId == CharacterId; });
    const FRunShopBuyerView* Resources = View.ResourceViews.FindByPredicate([CharacterId](const FRunShopBuyerView& Entry) { return Entry.CharacterId == CharacterId; });
    const UProfessionBase* Profession = Member ? UProfessionBase::FindProfession(Member->ClassId) : nullptr;
    const FText ClassName = Profession ? Profession->DisplayName : FText::FromName(Member ? Member->ClassId : NAME_None);
    const bool bHasName = Member && !Member->CharacterName.IsEmpty()
        && !Member->CharacterName.EqualTo(ClassName);
    CharacterName->SetText(!Member ? FText::FromString(TEXT("캐릭터")) : bHasName ? Member->CharacterName : ClassName);
    CharacterProfession->SetText(bHasName ? ClassName : FText::GetEmpty());
    const FText Unknown = FText::FromString(TEXT("—"));
    auto ResourceValue = [](float Current, float Maximum)
    {
        return FText::Format(FText::FromString(TEXT("{0} / {1}")), FText::AsNumber(Current < 0.f ? Maximum : Current), FText::AsNumber(Maximum));
    };
    CharacterHP->SetText(Member && Resources ? ResourceValue(Member->CurrentHP, Resources->MaxHP) : Unknown);
    CharacterMP->SetText(Member && Resources ? ResourceValue(Member->CurrentMP, Resources->MaxMP) : Unknown);
    CharacterStrength->SetText(Profile ? FText::AsNumber(Profile->Strength) : Unknown);
    CharacterAgility->SetText(Profile ? FText::AsNumber(Profile->Agility) : Unknown);
    CharacterIntelligence->SetText(Profile ? FText::AsNumber(Profile->Intelligence) : Unknown);
    if (!Member || !Profile)
    {
        ClearPortrait();
        PortraitStatus->SetText(FText::FromString(TEXT("캐릭터 정보 없음")));
        return;
    }
    RefreshPortrait(*Member, *Profile);
}

void UInventoryWidget::RefreshPortrait(const FRunPartyMember& Member, const FRunPartyPortraitView& Profile)
{
    const FPortraitKey Key{Member.CharacterId, Profile.CombatClass.Get(), Member.Appearance, Member.Equipment.Revision};
    if (Key == DisplayedPortrait) return;
    ClearPortrait();
    DisplayedPortrait = Key;
    Session = FSnapshotPortraitSession::Create(1);
    FText Error;
    AUnitBase* Model = Session ? Session->PoseMember(Profile.CombatClass, Member, Error) : nullptr;
    if (!Model)
    {
        if (FApp::CanEverRender()) UE_LOG(LogProjectA, Warning, TEXT("인벤토리 캐릭터 촬영 실패 %s %s"), *Member.ClassId.ToString(), *Error.ToString());
        PortraitStatus->SetText(FText::FromString(TEXT("외형을 표시할 수 없습니다")));
        Session.Reset();
        return;
    }
    PortraitTexture = Session->AddModel(0, *Model, FIntPoint(576, 768), true);
    CharacterPortrait->SetBrushResourceObject(PortraitTexture);
    CharacterPortrait->SetVisibility(ESlateVisibility::HitTestInvisible);
    PortraitStatus->SetText(FText::GetEmpty());
    Session->BeginStreaming();
    GetWorld()->GetTimerManager().SetTimer(DetailTimer, this, &UInventoryWidget::FinishPortrait, 0.55f, false);
}

void UInventoryWidget::FinishPortrait()
{
    if (!Session) return;
    if (Session->IsStreaming())
    {
        GetWorld()->GetTimerManager().SetTimer(DetailTimer, this, &UInventoryWidget::FinishPortrait, 0.12f, false);
        return;
    }
    Session->Photograph(0, PortraitTexture);
    Session.Reset();
}

void UInventoryWidget::ClearPortrait()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(DetailTimer);
    Session.Reset();
    if (CharacterPortrait)
    {
        CharacterPortrait->SetBrushResourceObject(nullptr);
        CharacterPortrait->SetVisibility(ESlateVisibility::Hidden);
    }
    PortraitTexture = nullptr;
    DisplayedPortrait = FPortraitKey();
}

void UInventoryWidget::NativeOnDeactivated()
{
    ClearPortrait();
    Super::NativeOnDeactivated();
}

void UInventoryWidget::NativeDestruct()
{
    ClearPortrait();
    Super::NativeDestruct();
}

void UInventoryWidget::HandleClose()
{
    DeactivateWidget();
}

UWidget* UInventoryWidget::NativeGetDesiredFocusTarget() const
{
    return Button_CloseInventory;
}

FReply UInventoryWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
    return FReply::Handled();
}

FReply UInventoryWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
    return FReply::Handled();
}
