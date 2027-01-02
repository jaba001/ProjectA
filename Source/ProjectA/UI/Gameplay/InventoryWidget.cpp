#include "UI/Gameplay/InventoryWidget.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "CommonInputModeTypes.h"
#include "ProjectA.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "Components/TextBlock.h"
#include "Controller/GameplayPlayerController.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentRules.h"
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
        || !Button_BasicTab || !Button_DetailsTab || !Button_SkillsTab
        || !BasicPage || !DetailsPage || !SkillsPage
        || !SkillsScroll || !InventorySkills || !SkillStatusText
        || !Button_SkillAuto || !Button_SkillPriority || !Button_SkillCycle
        || !DetailMainDamage || !DetailOffDamage || !DetailMagicDamage || !DetailMeleeBonus || !DetailMagicBonus || !DetailAmmo
        || !DetailReduction || !DetailMoveSpeed
        || !DetailHealthBonus || !DetailManaBonus || !DetailStrengthBonus || !DetailAgilityBonus || !DetailIntelligenceBonus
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
    SkillStatusText->SetJustification(ETextJustify::Center);
    Button_SkillAuto->OnClicked.AddUniqueDynamic(this, &UInventoryWidget::SelectAutomatic);
    Button_SkillPriority->OnClicked.AddUniqueDynamic(this, &UInventoryWidget::SelectPriority);
    Button_SkillCycle->OnClicked.AddUniqueDynamic(this, &UInventoryWidget::SelectCycle);
    Button_SkillAuto->SetToolTipText(FText::FromString(TEXT("투구 전술과 기본 AI가 선택합니다. 지정한 순서는 기억합니다.")));
    Button_SkillPriority->SetToolTipText(FText::FromString(TEXT("매번 맨 위부터 조건을 만족한 첫 스킬을 기다려 사용합니다.")));
    Button_SkillCycle->SetToolTipText(FText::FromString(TEXT("직전 공격 다음 순서부터 한 바퀴 안에서 사용할 스킬을 찾습니다.")));
    CharacterPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Button_BasicTab->OnClicked.AddUniqueDynamic(this, &UInventoryWidget::ShowBasic);
    Button_DetailsTab->OnClicked.AddUniqueDynamic(this, &UInventoryWidget::ShowDetails);
    Button_SkillsTab->OnClicked.AddUniqueDynamic(this, &UInventoryWidget::ShowSkills);
    DisplayTab(ECharacterTab::Basic);
    bCharacterPanelReady = true;
}

void UInventoryWidget::RefreshInventory(const FGameplayViewState& View, FGuid CharacterId)
{
#if WITH_DEV_AUTOMATION_TESTS
    ++RefreshCount;
#endif
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || CharacterId != Controller->GetInventoryCharacterId(View)) CharacterId.Invalidate();
    if (bCharacterPanelReady)
    {
        const FRunPartyMember* Member = View.FindCreatedMember(CharacterId);
        const FRunPartyPortraitView* Profile = Member ? View.FindPartyPortrait(CharacterId) : nullptr;
        RefreshCharacter(View, Member, Profile);
        RefreshTab(View, Member, Profile);
    }
    if (EquipmentPanel) EquipmentPanel->RefreshEquipment(View, CharacterId);
    if (InventoryPanel) InventoryPanel->RefreshInventory(View, CharacterId);
}

void UInventoryWidget::ShowBasic()
{
    SelectTab(ECharacterTab::Basic);
}

void UInventoryWidget::ShowDetails()
{
    SelectTab(ECharacterTab::Details);
}

void UInventoryWidget::ShowSkills()
{
    SelectTab(ECharacterTab::Skills);
}

void UInventoryWidget::SelectAutomatic()
{
    SetSkillMode(ERunSkillMode::Auto);
}

void UInventoryWidget::SelectPriority()
{
    SetSkillMode(ERunSkillMode::Priority);
}

void UInventoryWidget::SelectCycle()
{
    SetSkillMode(ERunSkillMode::Cycle);
}

void UInventoryWidget::SetSkillMode(ERunSkillMode Mode)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || Mode == SkillCommand.Mode) return;
    FRunSkillCommand Request = SkillCommand;
    Request.Mode = Mode;
    Controller->RequestSkillPriority(Request);
}

void UInventoryWidget::SelectTab(ECharacterTab Tab)
{
    if (SelectedTab == Tab || !bCharacterPanelReady) return;
    if (IsActivated()) UProjectUIAudio::Play(this, EProjectUISound::Page);
    SelectedTab = Tab;
    if (Tab == ECharacterTab::Basic)
    {
        InventorySkills->ClearChildren();
        DisplayTab(Tab);
        return;
    }
    if (Tab == ECharacterTab::Skills) SkillsScroll->ScrollToStart();
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FGameplayViewState View = Controller ? Controller->GetCurrentViewState() : FGameplayViewState();
    const FGuid CharacterId = Controller ? Controller->GetInventoryCharacterId(View) : FGuid();
    const FRunPartyMember* Member = View.FindCreatedMember(CharacterId);
    RefreshTab(View, Member, Member ? View.FindPartyPortrait(CharacterId) : nullptr);
}

void UInventoryWidget::DisplayTab(ECharacterTab Tab)
{
    if (DisplayedTab.IsSet() && DisplayedTab.GetValue() == Tab) return;
    DisplayedTab = Tab;
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleButton(Button_BasicTab, Tab == ECharacterTab::Basic);
    Theme.StyleButton(Button_DetailsTab, Tab == ECharacterTab::Details);
    Theme.StyleButton(Button_SkillsTab, Tab == ECharacterTab::Skills);
    BasicPage->SetVisibility(Tab == ECharacterTab::Basic ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    DetailsPage->SetVisibility(Tab == ECharacterTab::Details ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    SkillsPage->SetVisibility(Tab == ECharacterTab::Skills ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UInventoryWidget::RefreshTab(const FGameplayViewState& View, const FRunPartyMember* Member, const FRunPartyPortraitView* Profile)
{
    const bool bReady = Member && Profile;
    Button_DetailsTab->SetIsEnabled(bReady);
    Button_SkillsTab->SetIsEnabled(bReady);
    InventorySkills->ClearChildren();
    if (!bReady || SelectedTab == ECharacterTab::Basic)
    {
        DisplayTab(ECharacterTab::Basic);
        return;
    }
    TArray<FRunEquipmentVisual> Equipment;
    FText Error;
    if (Member->Equipment.bHasLoadout && !RunEquipmentRules::BuildVisuals(*Member, Equipment, Error, false))
    {
        UE_LOG(LogProjectA, Warning, TEXT("인벤토리 장비 정보 확인 실패 %s"), *Error.ToString());
        DisplayTab(ECharacterTab::Skills);
        SkillStatusText->SetText(Error);
        return;
    }
    DisplayTab(SelectedTab);
    if (SelectedTab == ECharacterTab::Details) RefreshDetails(*Member, *Profile, Equipment);
    else RefreshSkills(View, *Member, Equipment);
}

void UInventoryWidget::RefreshCharacter(const FGameplayViewState& View, const FRunPartyMember* Member, const FRunPartyPortraitView* Profile)
{
    const FRunShopBuyerView* Resources = Member ? View.ResourceViews.FindByPredicate([Member](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Member->CharacterId; }) : nullptr;
    const UProfessionBase* Profession = Member ? UProfessionBase::FindProfession(Member->ClassId) : nullptr;
    const FText ClassName = Profession ? Profession->DisplayName : FText::FromName(Member ? Member->ClassId : NAME_None);
    const bool bHasName = Member && !Member->CharacterName.IsEmpty()
        && !Member->CharacterName.EqualTo(ClassName);
    CharacterName->SetText(!Member ? FText::FromString(TEXT("캐릭터")) : bHasName ? Member->CharacterName : ClassName);
    const FText Transformations = Member ? RunTownEffects::DescribeTransformations(Member->TownGrowth.Effects) : FText::GetEmpty();
    const FText Subtitle = bHasName ? ClassName : FText::GetEmpty();
    CharacterProfession->SetText(Transformations.IsEmpty() ? Subtitle : Subtitle.IsEmpty() ? Transformations : FText::Format(FText::FromString(TEXT("{0}  |  {1}")), Subtitle, Transformations));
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
    const FPortraitKey Key{Member.CharacterId, Profile.CombatClass.Get(), Member.Appearance, Member.Equipment.Revision, Member.TownGrowth.Effects};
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
    SelectTab(ECharacterTab::Basic);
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
