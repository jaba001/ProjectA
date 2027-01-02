#include "UI/Combat/CombatRoundPlanningWidget.h"
#include "Game/Run/RunCompanions.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "InputCoreTypes.h"
#include "Combat/Round/CombatStatusRules.h"

#include "Blueprint/WidgetTree.h"
#include "AbilitySystemComponent.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Controller/CombatRoundPlayerController.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "ProjectA.h"
#include "UI/Combat/CombatFeedbackLayer.h"
#include "UI/Combat/CombatMeterWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/ProjectALocalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "UI/Debug/CombatUnitHealthDebugWidget.h"
#include "Unit/UnitBase.h"
#include "Unit/CharacterEquipmentComponent.h"

namespace
{
    FText GroundLabel(const AUnitBase* Caster, const FVector& Location)
    {
        if (!IsValid(Caster)) return FText::FromString(TEXT("지면"));
        const double Distance = FVector::Dist2D(Caster->GetActorLocation(), Location) / 100.0;
        return FText::FromString(FString::Printf(TEXT("지면 · 거리 %.1fm"), Distance));
    }

    FText RoundPhaseName(ECombatRoundPhase Phase)
    {
        switch (Phase)
        {
        case ECombatRoundPhase::WaitingForPlayers: return NSLOCTEXT("CombatPlanning", "PhaseWaiting", "참가자 대기");
        case ECombatRoundPhase::Planning: return NSLOCTEXT("CombatPlanning", "PhasePlanning", "행동 선택");
        case ECombatRoundPhase::Resolving: return NSLOCTEXT("CombatPlanning", "PhaseResolving", "전투 진행");
        case ECombatRoundPhase::Finished: return NSLOCTEXT("CombatPlanning", "PhaseFinished", "전투 종료");
        case ECombatRoundPhase::Suspended: return NSLOCTEXT("CombatPlanning", "PhaseSuspended", "세션 중단");
        default: return NSLOCTEXT("CombatPlanning", "PhasePreparing", "준비 중");
        }
    }

    FText UnitLabel(const FCombatRoundUnitView& Unit)
    {
        if (IsValid(Unit.Unit) && !Unit.Unit->RuntimeCharacterName.IsEmpty())
        {
            // Only authored enemy class names have matching content entries; player and Snapshot names stay unchanged.
            // 제작된 적 클래스 이름만 콘텐츠 항목과 일치하며 플레이어와 Snapshot 이름은 유지합니다.
            return Unit.bEnemy ? ProjectALocalization::AssetName(FSoftObjectPath(Unit.Unit->GetClass()), Unit.Unit->RuntimeCharacterName) : Unit.Unit->RuntimeCharacterName;
        }
        return FText::Format(NSLOCTEXT("CombatPlanning", "UnitFallback", "{0} #{1}"), Unit.bEnemy ? NSLOCTEXT("CombatPlanning", "Enemy", "적") : NSLOCTEXT("CombatPlanning", "Ally", "아군"), FText::AsNumber(Unit.UnitId));
    }

    // Preserve localized number formatting while displaying HP without fractional digits.
    // HP를 소수점 없이 표시하면서 언어별 숫자 형식을 유지합니다.
    FText HealthLabel(float HP)
    {
        FNumberFormattingOptions Options;
        Options.SetMinimumFractionalDigits(0);
        Options.SetMaximumFractionalDigits(0);
        return FText::AsNumber(HP, &Options);
    }

    // Append harmful statuses on a second line only when the unit has any.
    // 해로운 상태가 있을 때만 둘째 줄에 덧붙입니다.
    FText WithStatuses(const FText& Text, const FCombatRoundUnitView& Unit)
    {
        const FText Statuses = CombatStatusRules::Summary(Unit.Statuses);
        return Statuses.IsEmpty() ? Text : FText::Format(NSLOCTEXT("CombatPlanning", "WithStatuses", "{0}\n상태: {1}"), Text, Statuses);
    }

    FText SkillName(const FCombatRoundSkill& Skill)
    {
        return ProjectALocalization::SkillName(Skill.SkillId, Skill.Name);
    }

    FText SkillCostLabel(const FCombatRoundSkill& Skill)
    {
        const FText Cost = FText::Format(NSLOCTEXT("CombatPlanning", "SkillCostMP", "MP {0}"), FText::AsNumber(Skill.MPCost));
        if (Skill.AmmoCost == 0) return Cost;
        return FText::Format(NSLOCTEXT("CombatPlanning", "SkillAmmoCost", "{0} · 탄약 {1}"), Cost, FText::AsNumber(Skill.AmmoCost));
    }

    // Find the replicated view entry for a unit identifier, or null when the unit is not in the view.
    // 유닛 식별자에 해당하는 복제 뷰 항목을 찾고, 뷰에 없으면 null을 반환합니다.
    const FCombatRoundUnitView* FindUnitView(const FCombatRoundView& View, int32 UnitId)
    {
        return View.Units.FindByPredicate([UnitId](const FCombatRoundUnitView& Entry) { return Entry.UnitId == UnitId; });
    }
}

void UCombatRoundSkillButton::InitializeSkill(FName InSkillId)
{
    SkillId = InSkillId;
    OnClicked.AddUniqueDynamic(this, &UCombatRoundSkillButton::HandleClicked);
}

void UCombatRoundSkillButton::HandleClicked()
{
    OnSkillPicked.Broadcast(SkillId);
}

TOptional<FUIInputConfig> UCombatRoundPlanningWidget::GetDesiredInputConfig() const
{
    // Temporary capture forwards the first viewport mouse-down and releases on mouse-up.
    // 임시 캡처로 최초 뷰포트 마우스 누름을 전달하고 버튼을 놓으면 캡처를 해제합니다.
    return FUIInputConfig(ECommonInputMode::All, EMouseCaptureMode::CaptureDuringMouseDown, false);
}

UTextBlock* UCombatRoundPlanningWidget::AddText(UVerticalBox* Box, const FText& Text, int32 FontSize)
{
    UTextBlock* Label = WidgetTree->ConstructWidget<UProjectATextBlock>();
    Label->SetText(Text);
    Label->SetAutoWrapText(true);
    UDemonicUITheme::Get().StyleText(Label, FontSize >= 18, FontSize);
    Box->AddChildToVerticalBox(Label)->SetPadding(FMargin(0.f, 3.f));
    return Label;
}

UButton* UCombatRoundPlanningWidget::AddButton(UVerticalBox* Box, const FText& Text)
{
    UButton* Button = WidgetTree->ConstructWidget<UButton>();
    UTextBlock* Label = WidgetTree->ConstructWidget<UProjectATextBlock>();
    Label->SetText(Text);
    UDemonicUITheme::Get().StyleText(Label, false, 16);
    UDemonicUITheme::Get().StyleButton(Button);
    Button->SetContent(Label);
    Box->AddChildToVerticalBox(Button)->SetPadding(FMargin(0.f, 4.f));
    return Button;
}

void UCombatRoundPlanningWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
    WidgetTree->RootWidget = Root;
    Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

    if (const TSubclassOf<UCombatFeedbackLayer> LayerClass = UCombatFeedbackLayer::LoadWidgetClass())
    {
        UCombatFeedbackLayer* Layer = CreateWidget<UCombatFeedbackLayer>(GetOwningPlayer(), LayerClass);
        UOverlaySlot* LayerSlot = Root->AddChildToOverlay(Layer);
        LayerSlot->SetHorizontalAlignment(HAlign_Fill);
        LayerSlot->SetVerticalAlignment(VAlign_Fill);
    }
    else UE_LOG(LogProjectA, Warning, TEXT("전투 표시 위젯 WBP_CombatFeedbackLayer를 찾지 못했습니다. GenerateUiScaffold로 구워 주세요."));

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    UCombatUnitHealthDebugWidget* UnitHealth = WidgetTree->ConstructWidget<UCombatUnitHealthDebugWidget>();
    UnitHealth->SetOwningPlayer(GetOwningPlayer());
    UOverlaySlot* HealthSlot = Root->AddChildToOverlay(UnitHealth);
    HealthSlot->SetHorizontalAlignment(HAlign_Fill);
    HealthSlot->SetVerticalAlignment(VAlign_Fill);
#endif

    // Keep the battlefield open between separately bounded information and command panels.
    // 정보와 조작 패널의 크기를 각각 제한하여 패널 사이 전장 영역을 비워 둡니다.
    const auto MakePanel = [this](float Width, float MaxHeight, bool bInteractive, UVerticalBox*& Content, UVerticalBox** FixedFooter = nullptr)
    {
        USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
        if (Width > 0.f) Size->SetWidthOverride(Width);
        Size->SetMaxDesiredHeight(MaxHeight);
        Size->SetVisibility(bInteractive ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
        UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
        UDemonicUITheme::Get().StyleHud(Panel);
        Panel->SetPadding(FMargin(14.f, 10.f));
        Size->SetContent(Panel);
        Content = WidgetTree->ConstructWidget<UVerticalBox>();
        if (bInteractive)
        {
            UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
            Scroll->AddChild(Content);
            if (FixedFooter)
            {
                // Keep confirmation controls visible while long planning details scroll above them.
                // 긴 계획 설명을 위에서 스크롤하는 동안 확정 조작은 계속 보이게 유지합니다.
                UVerticalBox* Layout = WidgetTree->ConstructWidget<UVerticalBox>();
                Panel->SetContent(Layout);
                Layout->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
                *FixedFooter = WidgetTree->ConstructWidget<UVerticalBox>();
                Layout->AddChildToVerticalBox(*FixedFooter);
            }
            else Panel->SetContent(Scroll);
        }
        else Panel->SetContent(Content);
        return Size;
    };

    UVerticalBox* RosterBox = nullptr;
    USizeBox* RosterSize = MakePanel(620.f, 104.f, false, RosterBox);
    UOverlaySlot* RosterSlot = Root->AddChildToOverlay(RosterSize);
    RosterSlot->SetHorizontalAlignment(HAlign_Center);
    RosterSlot->SetVerticalAlignment(VAlign_Top);
    RosterSlot->SetPadding(FMargin(24.f, 16.f));
    Header = AddText(RosterBox, NSLOCTEXT("CombatPlanning", "BattleTitle", "라운드 전투"), 20);
    Roster = AddText(RosterBox, FText::GetEmpty(), 14);
    Header->SetJustification(ETextJustify::Center);
    Roster->SetJustification(ETextJustify::Center);

    UVerticalBox* EnemyBox = nullptr;
    USizeBox* EnemySize = MakePanel(400.f, 280.f, true, EnemyBox);
    UOverlaySlot* EnemySlot = Root->AddChildToOverlay(EnemySize);
    // The target panel sits on the left, below the run's gold panel in the upper-left corner and above the party panel.
    // 대상 패널은 왼쪽에서 왼쪽 위 모서리의 Run 골드 패널 아래, 파티 패널 위에 둡니다.
    EnemySlot->SetHorizontalAlignment(HAlign_Left);
    EnemySlot->SetVerticalAlignment(VAlign_Top);
    EnemySlot->SetPadding(FMargin(24.f, 152.f, 24.f, 0.f));
    AddText(EnemyBox, NSLOCTEXT("CombatPlanning", "TargetTitle", "대상 정보"), 18);
    TargetDetails = AddText(EnemyBox, NSLOCTEXT("CombatPlanning", "TargetInitialHint", "대상을 클릭하세요. 내 아군 대상 지정은 Shift+클릭입니다."), 16);
    EnemyRoster = AddText(EnemyBox, FText::GetEmpty(), 14);

    UHorizontalBox* BottomRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    BottomRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    UOverlaySlot* BottomSlot = Root->AddChildToOverlay(BottomRow);
    BottomSlot->SetHorizontalAlignment(HAlign_Fill);
    BottomSlot->SetVerticalAlignment(VAlign_Bottom);
    BottomSlot->SetPadding(FMargin(24.f, 0.f, 24.f, 24.f));

    UVerticalBox* PartyBox = nullptr;
    USizeBox* PartySize = MakePanel(620.f, 280.f, true, PartyBox);
    UHorizontalBoxSlot* PartySlot = BottomRow->AddChildToHorizontalBox(PartySize);
    PartySlot->SetVerticalAlignment(VAlign_Bottom);
    PartySlot->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
    AddText(PartyBox, NSLOCTEXT("CombatPlanning", "PartyTitle", "파티 현황"), 18);
    PartyList = WidgetTree->ConstructWidget<UHorizontalBox>();
    PartyBox->AddChildToVerticalBox(PartyList);

    UVerticalBox* SkillsBox = nullptr;
    SkillsSize = MakePanel(0.f, 300.f, true, SkillsBox);
    UHorizontalBoxSlot* SkillsSlot = BottomRow->AddChildToHorizontalBox(SkillsSize);
    SkillsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    SkillsSlot->SetVerticalAlignment(VAlign_Bottom);
    SkillsSlot->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
    UnitDetails = AddText(SkillsBox, NSLOCTEXT("CombatPlanning", "ControlledUnit", "조작할 아군"), 18);
    UnitChoice = WidgetTree->ConstructWidget<UDemonicComboBoxString>(UDemonicComboBoxString::StaticClass(), TEXT("ControlledUnitChoice"));
    SkillsBox->AddChildToVerticalBox(UnitChoice);
    UnitChoice->OnSelectionChanged.AddDynamic(this, &UCombatRoundPlanningWidget::HandleUnitChanged);
    SkillList = WidgetTree->ConstructWidget<UWrapBox>();
    SkillList->SetInnerSlotPadding(FVector2D(6.f, 6.f));
    SkillsBox->AddChildToVerticalBox(SkillList);
    SkillDescription = AddText(SkillsBox, FText::GetEmpty(), 14);
    CancelSkillPlanButton = AddButton(SkillsBox, NSLOCTEXT("CombatPlanning", "CancelSkill", "스킬 선택 취소"));
    CancelSkillPlanButton->OnClicked.AddDynamic(this, &UCombatRoundPlanningWidget::HandleCancelSkillPlan);
    Status = AddText(SkillsBox, FText::GetEmpty(), 14);

    UVerticalBox* ActionsBox = nullptr;
    UVerticalBox* ReadyActions = nullptr;
    ActionsSize = MakePanel(400.f, 340.f, true, ActionsBox, &ReadyActions);
    BottomRow->AddChildToHorizontalBox(ActionsSize)->SetVerticalAlignment(VAlign_Bottom);
    AddText(ActionsBox, NSLOCTEXT("CombatPlanning", "PlanTitle", "행동 계획"), 18);
    ReadyPlanDetails = AddText(ActionsBox, FText::GetEmpty(), 14);
    ReadyButton = AddButton(ReadyActions, NSLOCTEXT("CombatPlanning", "Ready", "준비 완료"));
    ReadyButton->OnClicked.AddDynamic(this, &UCombatRoundPlanningWidget::HandleReady);
    UnreadyButton = AddButton(ReadyActions, NSLOCTEXT("CombatPlanning", "Unready", "준비 취소"));
    UnreadyButton->OnClicked.AddDynamic(this, &UCombatRoundPlanningWidget::HandleUnready);
    Theme.ApplyControls(WidgetTree);
    Theme.StyleButton(ReadyButton, true);

    // The meter sits on the right, level with the target panel on the left, and grows downward as rows are added. The corner above it stays free for the cooperative session controls.
    // 미터는 오른쪽에서 왼쪽 대상 패널과 같은 높이에 두며 행이 늘면 아래로 자랍니다. 그 위 모서리는 협동 세션 조작을 위해 비워 둡니다.
    if (const TSubclassOf<UCombatMeterWidget> MeterClass = UCombatMeterWidget::LoadWidgetClass())
    {
        CombatMeter = CreateWidget<UCombatMeterWidget>(GetOwningPlayer(), MeterClass);
        UOverlaySlot* MeterSlot = Root->AddChildToOverlay(CombatMeter);
        MeterSlot->SetHorizontalAlignment(HAlign_Right);
        MeterSlot->SetVerticalAlignment(VAlign_Top);
        MeterSlot->SetPadding(FMargin(0.f, 152.f, 24.f, 0.f));
    }
    else UE_LOG(LogProjectA, Warning, TEXT("전투 미터 위젯 WBP_CombatMeterWidget을 찾지 못했습니다. GenerateUiScaffold로 구워 주세요."));
    RefreshView();
}

void UCombatRoundPlanningWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    UnbindWorldInput();
    BoundController = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    if (BoundController.IsValid())
    {
        BoundController->OnRoundWorldUnitClicked.AddUObject(this, &UCombatRoundPlanningWidget::HandleWorldUnitClicked);
        BoundController->OnRoundWorldLocationClicked.AddUObject(this, &UCombatRoundPlanningWidget::HandleWorldLocationClicked);
    }
    RefreshView();
}

void UCombatRoundPlanningWidget::UnbindWorldInput()
{
    if (BoundController.IsValid())
    {
        BoundController->OnRoundWorldUnitClicked.RemoveAll(this);
        BoundController->OnRoundWorldLocationClicked.RemoveAll(this);
    }
    BoundController.Reset();
    bHasObservedState = false;
    ObservedState = FCombatPlanningRefreshState();
}

void UCombatRoundPlanningWidget::NativeOnDeactivated()
{
    UnbindWorldInput();
    Super::NativeOnDeactivated();
}

void UCombatRoundPlanningWidget::NativeDestruct()
{
    UnbindWorldInput();
    Super::NativeDestruct();
}

void UCombatRoundPlanningWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (!IsActivated()) return;
    RefreshElapsed += InDeltaTime;
    if (RefreshElapsed < 0.1f) return;
    RefreshElapsed = 0.f;
    if (CombatMeter)
    {
        const ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
        CombatMeter->Refresh(Controller ? Controller->GetRoundCoordinator() : nullptr);
    }
    RefreshView(false);
}

bool UCombatRoundPlanningWidget::CanEdit() const
{
    const ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    const ACombatRoundCoordinator* Coordinator = Controller ? Controller->GetRoundCoordinator() : nullptr;
    return IsActivated() && IsValid(Coordinator) && !Coordinator->IsAutoBattle() && Coordinator->GetView().Phase == ECombatRoundPhase::Planning && Controller->GetRoundParticipantSlot() > 0 && Controller->IsRoundInputEnabled() && !Controller->IsRoundRequestPending();
}

int32 UCombatRoundPlanningWidget::GetSelectedUnitId() const
{
    const int32 Index = UnitChoice ? UnitChoice->GetSelectedIndex() : INDEX_NONE;
    return OwnUnitIds.IsValidIndex(Index) ? OwnUnitIds[Index] : INDEX_NONE;
}

bool UCombatRoundPlanningWidget::RefreshOptions(const ACombatRoundCoordinator* Coordinator, int32 OwnerSlot)
{
    TArray<int32> NewOwnIds;
    for (const FCombatRoundUnitView& Unit : Coordinator->GetView().Units)
    {
        if (Unit.HP > 0.f && IsValid(Unit.Unit) && Unit.Unit->IsUnitAlive() && OwnerSlot > 0 && !Unit.bEnemy && Unit.OwnerSlot == OwnerSlot) NewOwnIds.Add(Unit.UnitId);
    }
    const int32 PreviousId = GetSelectedUnitId();
    const int32 SelectedId = NewOwnIds.Contains(PreviousId) ? PreviousId : NewOwnIds.IsEmpty() ? INDEX_NONE : NewOwnIds[0];
    const FCombatRoundUnitView* Selected = FindUnitView(Coordinator->GetView(), SelectedId);
    TArray<FName> NewSkills;
    if (Selected)
    {
        // Replicated unit identifiers can arrive before the skill catalog; populate buttons when definitions arrive.
        // 복제된 유닛 식별자가 스킬 목록보다 먼저 도착할 수 있으므로 정의가 도착하면 버튼을 채웁니다.
        for (FName SkillId : Selected->SkillIds)
        {
            if (Coordinator->FindSkill(SkillId, SelectedId)) NewSkills.Add(SkillId);
        }
    }
    if (OwnUnitIds == NewOwnIds && SkillIds == NewSkills && ObservedTextRevision == FTextLocalizationManager::Get().GetTextRevision()) return false;
    const bool bReload = SelectedId != PreviousId || SkillIds != NewSkills;
    TGuardValue<bool> Updating(bUpdatingOptions, true);
    OwnUnitIds = MoveTemp(NewOwnIds);
    SkillIds = NewSkills;
    UnitChoice->ClearOptions();
    for (int32 UnitId : OwnUnitIds)
    {
        const FCombatRoundUnitView* Unit = FindUnitView(Coordinator->GetView(), UnitId);
        UnitChoice->AddOption(Unit ? FText::Format(NSLOCTEXT("CombatPlanning", "UnitOption", "{0} #{1}"), UnitLabel(*Unit), FText::AsNumber(UnitId)).ToString() : FText::AsNumber(UnitId).ToString());
    }
    if (!OwnUnitIds.IsEmpty()) UnitChoice->SetSelectedIndex(OwnUnitIds.IndexOfByKey(SelectedId));
    SkillList->ClearChildren();
    SkillButtons.Reset();
    for (FName SkillId : SkillIds)
    {
        const FCombatRoundSkill* Skill = Coordinator->FindSkill(SkillId, SelectedId);
        if (!Skill) continue;
        UCombatRoundSkillButton* Button = WidgetTree->ConstructWidget<UCombatRoundSkillButton>();
        Button->InitializeSkill(SkillId);
        Button->OnSkillPicked.AddUObject(this, &UCombatRoundPlanningWidget::HandleSkillPicked);
        UTextBlock* Label = WidgetTree->ConstructWidget<UProjectATextBlock>();
        Label->SetAutoWrapText(true);
        Label->SetWrapTextAt(300.f);
        Label->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
        UDemonicUITheme::Get().StyleText(Label, false, 16);
        Button->SetContent(Label);
        UDemonicUITheme::Get().StyleButton(Button);
        SkillList->AddChildToWrapBox(Button)->SetPadding(FMargin(3.f));
        SkillButtons.Add(Button);
    }
    return bReload;
}

void UCombatRoundPlanningWidget::LoadSelectedCommand()
{
    SelectedSkillId = NAME_None;
    SelectedTargetId = INDEX_NONE;
    SelectedTargetLocation.Reset();
    LocalStatus = FText::GetEmpty();
    const ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    const ACombatRoundCoordinator* Coordinator = Controller ? Controller->GetRoundCoordinator() : nullptr;
    if (!Coordinator) return;
    const int32 UnitId = GetSelectedUnitId();
    const FCombatRoundUnitView* Unit = FindUnitView(Coordinator->GetView(), UnitId);
    if (!Unit || !SkillIds.Contains(Unit->Command.SkillId)) return;
    SelectedSkillId = Unit->Command.SkillId;
    SelectedTargetId = Unit->Command.TargetUnitId;
    if (Unit->Command.bHasTargetLocation) SelectedTargetLocation = Unit->Command.TargetLocation;
}

FCombatRoundCommand UCombatRoundPlanningWidget::BuildCommand(FName SkillId) const
{
    FCombatRoundCommand Command;
    Command.UnitId = GetSelectedUnitId();
    Command.SkillId = SkillId;
    const ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    const ACombatRoundCoordinator* Coordinator = Controller ? Controller->GetRoundCoordinator() : nullptr;
    const FCombatRoundSkill* Skill = Coordinator ? Coordinator->FindSkill(SkillId, Command.UnitId) : nullptr;
    if (!Skill || Skill->Kind == ECombatRoundSkillKind::Wait) return Command;
    if (RunRecoveryRules::IsConsumable(*Skill)) Command.TargetUnitId = Command.UnitId;
    else if (SelectedTargetLocation.IsSet())
    {
        Command.bHasTargetLocation = true;
        Command.TargetLocation = SelectedTargetLocation.GetValue();
    }
    else Command.TargetUnitId = SelectedTargetId;
    return Command;
}

void UCombatRoundPlanningWidget::HandleUnitChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    if (bUpdatingOptions) return;
    const ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    if (Controller && Controller->GetRoundCoordinator()) RefreshOptions(Controller->GetRoundCoordinator(), Controller->GetRoundParticipantSlot());
    LoadSelectedCommand();
    RefreshView();
}

void UCombatRoundPlanningWidget::HandleWorldUnitClicked(int32 UnitId)
{
    if (!CanEdit()) return;
    const APlayerController* PlayerController = GetOwningPlayer();
    const bool bSelectFriendlyTarget = PlayerController && (PlayerController->IsInputKeyDown(EKeys::LeftShift) || PlayerController->IsInputKeyDown(EKeys::RightShift));
    if (OwnUnitIds.Contains(UnitId) && UnitId != GetSelectedUnitId() && !bSelectFriendlyTarget)
    {
        UnitChoice->SetSelectedIndex(OwnUnitIds.IndexOfByKey(UnitId));
        return;
    }
    const ACombatRoundCoordinator* Coordinator = BoundController.IsValid() ? BoundController->GetRoundCoordinator() : nullptr;
    const FCombatRoundUnitView* Unit = Coordinator ? FindUnitView(Coordinator->GetView(), UnitId) : nullptr;
    if (!Unit || !(Unit->HP > 0.f) || !IsValid(Unit->Unit) || !Unit->Unit->IsUnitAlive()) return;
    SelectedTargetId = UnitId;
    SelectedTargetLocation.Reset();
    LocalStatus = NSLOCTEXT("CombatPlanning", "ChooseSkillHint", "사용할 스킬을 누르세요. 선택한 행동을 확인한 뒤 준비 완료를 누릅니다.");
    RefreshView();
}

void UCombatRoundPlanningWidget::HandleWorldLocationClicked(FVector Location)
{
    if (!CanEdit() || !BoundController.IsValid()) return;
    const ACombatRoundCoordinator* Coordinator = BoundController->GetRoundCoordinator();
    const FCombatRoundUnitView* Caster = FindUnitView(Coordinator->GetView(), GetSelectedUnitId());
    if (!Caster || !IsValid(Caster->Unit)) return;
    // Use the clicked ground coordinates at the selected caster's combat height.
    // 클릭한 지면의 수평 위치를 선택한 시전자의 전투 높이에 맞춥니다.
    Location.Z = Caster->Unit->GetActorLocation().Z;
    SelectedTargetId = INDEX_NONE;
    SelectedTargetLocation = Location;
    LocalStatus = FText::FromString(TEXT("지면을 지정했습니다. 사용할 스킬을 선택하세요."));
    RefreshView();
}

void UCombatRoundPlanningWidget::HandleSkillPicked(FName SkillId)
{
    if (!CanEdit() || !SkillIds.Contains(SkillId) || !BoundController.IsValid()) return;
    FText Error;
    const FCombatRoundCommand Command = BuildCommand(SkillId);
    if (!BoundController->GetRoundCoordinator()->CanPlanCommand(Command, Error))
    {
        LocalStatus = Error;
        RefreshView();
        return;
    }
    SelectedSkillId = SkillId;
    LocalStatus = FText::GetEmpty();
    BoundController->SubmitRoundPlan(Command);
    RefreshView();
}


void UCombatRoundPlanningWidget::HandleCancelSkillPlan()
{
    if (!CanEdit() || GetSelectedUnitId() == INDEX_NONE || !BoundController.IsValid()) return;
    const int32 UnitId = GetSelectedUnitId();
    const FCombatRoundUnitView* Unit = FindUnitView(BoundController->GetRoundCoordinator()->GetView(), UnitId);
    if (!Unit) return;
    FCombatRoundCommand Command;
    Command.UnitId = UnitId;
    LocalStatus = FText::GetEmpty();
    BoundController->SubmitRoundPlan(Command);
    RefreshView();
}

bool UCombatRoundPlanningWidget::CanReadyPlans(FText& OutError) const
{
    OutError = FText::GetEmpty();
    const ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    const ACombatRoundCoordinator* Coordinator = Controller ? Controller->GetRoundCoordinator() : nullptr;
    if (!Coordinator)
    {
        OutError = NSLOCTEXT("CombatPlanning", "ReadyWaitingForConnection", "전투 연결을 기다리고 있습니다.");
        return false;
    }
    if (OwnUnitIds.IsEmpty())
    {
        OutError = NSLOCTEXT("CombatPlanning", "ReadyNoOwnedUnits", "준비를 변경할 생존 직접 조작 캐릭터가 없습니다.");
        return false;
    }

    for (const FCombatRoundUnitView& Unit : Coordinator->GetView().Units)
    {
        if (!OwnUnitIds.Contains(Unit.UnitId)) continue;
        if (!Coordinator->CanPlanCommand(Unit.Command, OutError)) return false;
    }
    return true;
}

void UCombatRoundPlanningWidget::HandleReady()
{
    FText Error;
    if (CanEdit() && CanReadyPlans(Error) && BoundController.IsValid())
    {
        BoundController->SetRoundCameraUnit(GetSelectedUnitId());
        BoundController->SetRoundReady(true);
    }
    RefreshView();
}

void UCombatRoundPlanningWidget::HandleUnready()
{
    if (CanEdit() && BoundController.IsValid()) BoundController->SetRoundReady(false);
    RefreshView();
}

void UCombatRoundPlanningWidget::RefreshPartyCards(const ACombatRoundCoordinator* Coordinator, int32 OwnerSlot)
{
    TArray<int32> NewPartyIds;
    for (const FCombatRoundUnitView& Unit : Coordinator->GetView().Units)
    {
        if (!Unit.bEnemy) NewPartyIds.Add(Unit.UnitId);
    }
    if (PartyUnitIds != NewPartyIds)
    {
        PartyUnitIds = MoveTemp(NewPartyIds);
        PartyList->ClearChildren();
        PartyCards.Reset();
        PartyNames.Reset();
        PartyDetails.Reset();
        for (int32 Index = 0; Index < PartyUnitIds.Num(); ++Index)
        {
            UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
            Card->SetPadding(FMargin(8.f));
            UHorizontalBoxSlot* CardSlot = PartyList->AddChildToHorizontalBox(Card);
            CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            CardSlot->SetPadding(FMargin(3.f, 4.f));
            UVerticalBox* Details = WidgetTree->ConstructWidget<UVerticalBox>();
            Card->SetContent(Details);
            UTextBlock* Name = AddText(Details, FText::GetEmpty(), 16);
            Name->SetAutoWrapText(false);
            Name->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
            PartyCards.Add(Card);
            PartyNames.Add(Name);
            PartyDetails.Add(AddText(Details, FText::GetEmpty(), 13));
        }
    }
    for (int32 Index = 0; Index < PartyUnitIds.Num(); ++Index)
    {
        const int32 UnitId = PartyUnitIds[Index];
        const FCombatRoundUnitView* Unit = FindUnitView(Coordinator->GetView(), UnitId);
        if (!Unit) continue;
        const bool bSelected = UnitId == GetSelectedUnitId();
        const FLinearColor Accent = Unit->HP <= 0.f ? FLinearColor(0.5f, 0.18f, 0.16f) : bSelected ? FLinearColor(0.95f, 0.72f, 0.3f) : FLinearColor(0.16f, 0.5f, 0.42f);
        PartyCards[Index]->SetBrush(FSlateRoundedBoxBrush(FLinearColor::FromSRGBColor(FColor(15, 50, 52, 245)), 4.f, Accent, bSelected ? 2.f : 1.f));
        const FText Name = UnitLabel(*Unit);
        PartyNames[Index]->SetText(Name);
        PartyNames[Index]->SetToolTipText(Name);
        const FText Control = Unit->OwnerSlot == 0 ? NSLOCTEXT("CombatPlanning", "AI", "AI") : Unit->OwnerSlot == OwnerSlot ? NSLOCTEXT("CombatPlanning", "OwnerSelf", "나") : NSLOCTEXT("CombatPlanning", "OwnerTeammate", "팀원");
        FText Detail = FText::Format(NSLOCTEXT("CombatPlanning", "ControlHealth", "{0} · HP {1}"), Control, HealthLabel(Unit->HP));
        if (IsValid(Unit->Unit)) Detail = FText::Format(NSLOCTEXT("CombatPlanning", "DetailMP", "{0}\nMP {1}/{2}"), Detail, FText::AsNumber(Unit->Unit->GetCurrentMP()), FText::AsNumber(Unit->Unit->GetMaxMP()));
        const FText Companion = RunCompanions::Status(Coordinator->GetView(), Unit->UnitId);
        if (!Companion.IsEmpty()) Detail = FText::Join(FText::FromString(TEXT("\n")), Detail, Companion);
        if (Unit->ShadowSeconds > 0 && Unit->HP > 0.f) Detail = FText::Format(FText::FromString(TEXT("{0}\n그림자 {1}초")), Detail, FText::AsNumber(Unit->ShadowSeconds));
        if (Unit->SealSeconds > 0 && Unit->HP > 0.f) Detail = FText::Format(FText::FromString(TEXT("{0}\n고치 {1}초")), Detail, FText::AsNumber(Unit->SealSeconds));
        // Auto battle has no per-round plan, so only the death state replaces the cooldown list.
        // 자동 전투에는 라운드 계획이 없으므로 사망 상태만 쿨타임 목록 대신 표시합니다.
        if (!Coordinator->IsAutoBattle() || Unit->HP <= 0.f)
        {
            const FCombatRoundSkill* Planned = Coordinator->FindSkill(Unit->Command.SkillId, Unit->UnitId);
            const FText Plan = Unit->HP <= 0.f ? NSLOCTEXT("CombatPlanning", "Dead", "사망") : Planned ? SkillName(*Planned) : Unit->Command.SkillId.IsNone() ? NSLOCTEXT("CombatPlanning", "SkipTurn", "턴 넘기기") : NSLOCTEXT("CombatPlanning", "UnknownSkill", "스킬 확인 필요");
            Detail = FText::Format(NSLOCTEXT("CombatPlanning", "DetailPlan", "{0}\n{1}"), Detail, Plan);
        }

        if (Coordinator->IsAutoBattle())
        {
            // Auto battle lists each skill's remaining cooldown instead of readiness.
            // 자동 전투는 준비 상태 대신 스킬별 남은 쿨타임을 표시합니다.
            FNumberFormattingOptions Seconds;
            Seconds.SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1);
            for (int32 SkillIndex = 0; SkillIndex < Unit->SkillIds.Num() && Unit->HP > 0.f; ++SkillIndex)
            {
                const FCombatRoundSkill* Skill = Coordinator->FindSkill(Unit->SkillIds[SkillIndex], Unit->UnitId);
                if (!Skill || RunRecoveryRules::IsConsumable(*Skill)) continue;
                const float Remaining = Unit->SkillCooldowns.IsValidIndex(SkillIndex) ? Unit->SkillCooldowns[SkillIndex] : 0.f;
                const FText State = Remaining > 0.f ? FText::Format(NSLOCTEXT("CombatPlanning", "CooldownRemaining", "{0}초"), FText::AsNumber(Remaining, &Seconds)) : NSLOCTEXT("CombatPlanning", "CooldownReady", "준비");
                // A no-break space keeps the charge state on the skill's line in the narrow party card.
                // 좁은 파티 카드에서 충전 상태가 스킬 이름 줄에 붙어 있도록 줄바꿈 없는 공백을 씁니다.
                Detail = FText::Format(NSLOCTEXT("CombatPlanning", "DetailCooldown", "{0}\n{1} {2}"), Detail, SkillName(*Skill), State);
            }
        }
        else if (Unit->HP > 0.f && Unit->bReady) Detail = FText::Format(NSLOCTEXT("CombatPlanning", "DetailReady", "{0}\n준비 완료"), Detail);
        PartyDetails[Index]->SetText(Detail);
    }
}

FCombatPlanningRefreshState UCombatRoundPlanningWidget::CaptureRefreshState() const
{
    FCombatPlanningRefreshState State;
    ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    ACombatRoundCoordinator* Coordinator = Controller ? Controller->GetRoundCoordinator() : nullptr;
    State.Controller = Controller;
    State.Coordinator = Coordinator;
    State.bActivated = IsActivated();
    State.SelectedUnit = GetSelectedUnitId();
    State.SelectedTarget = SelectedTargetId;
    State.TargetLocation = SelectedTargetLocation;
    State.LocalStatus = LocalStatus.ToString();
    if (Controller)
    {
        State.OwnerSlot = Controller->GetRoundParticipantSlot();
        State.RequestStatus = Controller->GetRoundRequestStatus().ToString();
        State.bInputEnabled = Controller->IsRoundInputEnabled();
        State.bRequestPending = Controller->IsRoundRequestPending();
    }
    if (!IsValid(Coordinator)) return State;
    State.CaptureView(Coordinator->GetView(), Coordinator->IsAutoBattle());
    State.Skills = Coordinator->GetSkills();
    State.Units.Reserve(State.View.Units.Num());
    for (const FCombatRoundUnitView& Unit : State.View.Units)
    {
        FCombatPlanningUnitObservation& Observation = State.Units.AddDefaulted_GetRef();
        Observation.Unit = Unit.Unit.Get();
        Observation.Name = UnitLabel(Unit).ToString();
        if (!IsValid(Unit.Unit)) continue;
        Observation.bAlive = Unit.Unit->IsUnitAlive();
        Observation.MP = Unit.Unit->GetCurrentMP();
        Observation.MaxMP = Unit.Unit->GetMaxMP();

        if (!State.bAutoBattle && State.View.Phase == ECombatRoundPhase::Planning) Observation.Location = Unit.Unit->GetActorLocation();
        if (const UCharacterEquipmentComponent* Equipment = Unit.Unit->CharacterEquipment)
        {
            Observation.bHasEquipment = Equipment->HasEquipmentLoadout();
            Observation.Equipment = Equipment->GetEquipment();
        }
        for (const FRunConsumableStack& Stack : Unit.Unit->Consumables) Observation.ConsumableQuantities.Add(Stack.Quantity);
        if (UAbilitySystemComponent* ASC = Unit.Unit->GetAbilitySystemComponent())
        {
            Observation.AbilitySystem = ASC;
            ASC->GetOwnedGameplayTags(Observation.Tags);
            ASC->GetBlockedAbilityTags(Observation.BlockedAbilityTags);
        }
    }
    return State;
}

void UCombatRoundPlanningWidget::RefreshView(bool bForce)
{
    ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    ACombatRoundCoordinator* Coordinator = Controller ? Controller->GetRoundCoordinator() : nullptr;
    const bool bConnected = IsValid(Coordinator);
    const bool bAuto = bConnected && Coordinator->IsAutoBattle();
    const bool bCompare = !bForce && bHasObservedState
        && ObservedTextRevision == FTextLocalizationManager::Get().GetTextRevision();
    FCombatPlanningRefreshState Incoming;
    if (bAuto || bCompare) Incoming = CaptureRefreshState();
    if (bCompare && ObservedState == Incoming) return;
    const ESlateVisibility PlanningVisibility = bConnected && !bAuto ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
    SkillsSize->SetVisibility(PlanningVisibility);
    ActionsSize->SetVisibility(PlanningVisibility);
    const auto RecordView = [this, bAuto, &Incoming]()
    {
        // Manual selectors can change while refreshing. Auto battle keeps the observed inputs intact.
        // 수동 계획은 갱신 중 선택이 바뀔 수 있고 자동 전투는 처음 관찰한 입력을 그대로 사용합니다.
        ObservedState = bAuto ? MoveTemp(Incoming) : CaptureRefreshState();
        ObservedTextRevision = FTextLocalizationManager::Get().GetTextRevision();
        bHasObservedState = true;
    };
    const bool bEditable = CanEdit();
    bool bReadyPlans = false;
    bool bAnyReady = false;
    bool bHasSkillPlan = false;
    int32 PlannedSkillCount = 0;
    int32 WaitingUnitCount = 0;
    FText ReadyLabel = NSLOCTEXT("CombatPlanning", "Ready", "준비 완료");
    FText InputHint = NSLOCTEXT("CombatPlanning", "WaitingForConnection", "전투 연결을 기다리고 있습니다.");
    TOptional<FLinearColor> InputColor = FLinearColor(0.95f, 0.72f, 0.3f);
    FText ReadyError;
    if (bConnected)
    {
        const FCombatRoundView& View = Coordinator->GetView();
        if (!bAuto)
        {
            const bool bReloadCommand = RefreshOptions(Coordinator, Controller->GetRoundParticipantSlot());
            if (bReloadCommand || ObservedState.bAutoBattle
                || ObservedCombatId != View.CombatId || ObservedRound != View.RoundNumber)
            {
                ObservedCombatId = View.CombatId;
                ObservedRound = View.RoundNumber;
                LoadSelectedCommand();
            }
            const FText Phase = View.Phase == ECombatRoundPhase::Resolving ? NSLOCTEXT("CombatPlanning", "ExecutingSkills", "스킬 실행") : RoundPhaseName(View.Phase);
            Header->SetText(FText::Format(NSLOCTEXT("CombatPlanning", "RoundHeader", "라운드 {0} · {1}"), FText::AsNumber(View.RoundNumber), Phase));
        }
        TArray<FText> Enemies;
        int32 LivingAllies = 0;
        int32 LivingEnemies = 0;
        int32 ReadyUnits = 0;
        int32 PlanningUnits = 0;
        const FCombatRoundUnitView* SelectedUnit = nullptr;
        const FCombatRoundUnitView* Target = nullptr;
        for (const FCombatRoundUnitView& Unit : View.Units)
        {
            if (Unit.HP > 0.f)
            {
                if (Unit.bEnemy) ++LivingEnemies;
                else ++LivingAllies;
                if (!bAuto && !Unit.bEnemy
                    && Unit.OwnerSlot > 0)
                {
                    ++PlanningUnits;
                    if (Unit.bReady) ++ReadyUnits;
                }
            }
            if (Unit.bEnemy)
            {
                FText Enemy;
                if (bAuto && Unit.HP > 0.f) Enemy = FText::Format(FText::FromString(TEXT("{0} · HP {1}")), UnitLabel(Unit), HealthLabel(Unit.HP));
                else
                {
                    const FCombatRoundSkill* Planned = Unit.HP > 0.f ? Coordinator->FindSkill(Unit.Command.SkillId, Unit.UnitId) : nullptr;
                    const FText Plan = Unit.HP <= 0.f ? FText::FromString(TEXT("사망")) : Planned ? SkillName(*Planned) : FText::FromString(TEXT("대기"));
                    Enemy = FText::Format(FText::FromString(TEXT("{0} · HP {1}\n{2}")), UnitLabel(Unit), HealthLabel(Unit.HP), Plan);
                }
                if (!bAuto && Unit.bReady) Enemy = FText::Format(NSLOCTEXT("CombatPlanning", "EnemyReady", "{0} · 준비 완료"), Enemy);
                const FText Companion = RunCompanions::Status(View, Unit.UnitId);
                if (!Companion.IsEmpty()) Enemy = FText::Join(FText::FromString(TEXT(" · ")), Enemy, Companion);
                if (Unit.ShadowSeconds > 0 && Unit.HP > 0.f) Enemy = FText::Format(FText::FromString(TEXT("{0} · 그림자 {1}초")), Enemy, FText::AsNumber(Unit.ShadowSeconds));
                if (Unit.SealSeconds > 0 && Unit.HP > 0.f) Enemy = FText::Format(FText::FromString(TEXT("{0} · 고치 {1}초")), Enemy, FText::AsNumber(Unit.SealSeconds));

                Enemies.Add(WithStatuses(Enemy, Unit));
            }
            if (bAuto) continue;
            if (Unit.UnitId == GetSelectedUnitId()) SelectedUnit = &Unit;
            if (Unit.UnitId == SelectedTargetId && Unit.HP > 0.f) Target = &Unit;
            if (OwnUnitIds.Contains(Unit.UnitId))
            {
                bAnyReady |= Unit.bReady;
                if (!Unit.Command.SkillId.IsNone()) ++PlannedSkillCount;
                if (Unit.Command.SkillId.IsNone()) ++WaitingUnitCount;
            }
        }
        EnemyRoster->SetText(FText::Join(FText::FromString(TEXT("\n\n")), Enemies));
        RefreshPartyCards(Coordinator, Controller->GetRoundParticipantSlot());
        if (bAuto)
        {
            // Keep server messages and cooldowns visible without building manual commands.
            // 수동 명령을 구성하지 않고 서버 안내와 쿨타임만 계속 표시합니다.
            Header->SetText(FText::Format(FText::FromString(TEXT("아군 {0} · 적 {1}    |    V 시점 전환")), FText::AsNumber(LivingAllies), FText::AsNumber(LivingEnemies)));
            Roster->SetText(View.Message);
            TargetDetails->SetText(FText::GetEmpty());
            RecordView();
            return;
        }
        Roster->SetText(FText::Format(NSLOCTEXT("CombatPlanning", "RosterSummary", "아군 {0} · 적 {1}  |  준비 유닛 {2} / {3}"),
            FText::AsNumber(LivingAllies), FText::AsNumber(LivingEnemies), FText::AsNumber(ReadyUnits), FText::AsNumber(PlanningUnits)));
        if (SelectedUnit && IsValid(SelectedUnit->Unit))
        {
            UnitDetails->SetText(FText::Format(NSLOCTEXT("CombatPlanning", "SelectedUnitStatsMP", "{0}\nHP {1} · MP {2}/{3} · 속도 {4}"), UnitLabel(*SelectedUnit), HealthLabel(SelectedUnit->HP), FText::AsNumber(SelectedUnit->Unit->GetCurrentMP()), FText::AsNumber(SelectedUnit->Unit->GetMaxMP()), FText::AsNumber(SelectedUnit->Speed)));
            if (!SelectedUnit->Unit->Consumables.IsEmpty())
            {
                int32 Quantity = 0;
                for (const FRunConsumableStack& Stack : SelectedUnit->Unit->Consumables) Quantity += Stack.Quantity;
                UnitDetails->SetText(FText::Format(NSLOCTEXT("CombatPlanning", "ConsumableQuantity", "{0} · 소모품 {1}개"), UnitDetails->GetText(), FText::AsNumber(Quantity)));
            }
            UnitDetails->SetText(WithStatuses(UnitDetails->GetText(), *SelectedUnit));
            const FCombatRoundSkill* Applied = Coordinator->FindSkill(SelectedUnit->Command.SkillId, SelectedUnit->UnitId);
            bHasSkillPlan = !SelectedUnit->Command.SkillId.IsNone();
            SelectedSkillId = SelectedUnit->Command.SkillId;
            const FCombatRoundUnitView* AppliedTarget = FindUnitView(View, SelectedUnit->Command.TargetUnitId);
            if (Applied)
            {
                // Describe the accepted command separately from the target currently being considered.
                // 현재 지정 중인 대상과 구분하여 서버에 반영된 예약 명령을 설명합니다.
                FText TargetLabel = FText::FromString(TEXT("대상 없음"));
                if (AppliedTarget) TargetLabel = UnitLabel(*AppliedTarget);
                else if (SelectedUnit->Command.bHasTargetLocation) TargetLabel = GroundLabel(SelectedUnit->Unit, SelectedUnit->Command.TargetLocation);
                const FText Plan = FText::Format(NSLOCTEXT("CombatPlanning", "AcceptedSkillPlan", "예약된 스킬: {0} → {1}\n스킬 비용 {2}"),
                    SkillName(*Applied), TargetLabel, SkillCostLabel(*Applied));
                SkillDescription->SetText(FText::Join(FText::AsCultureInvariant(TEXT("\n")), TArray<FText>{CombatRoundRules::TargetCoverageText(*Applied), Plan}));
            }
            else SkillDescription->SetText(bHasSkillPlan
                ? NSLOCTEXT("CombatPlanning", "UnknownSelectedSkill", "선택한 스킬을 확인할 수 없습니다. 스킬을 다시 선택하거나 취소하세요.")
                : NSLOCTEXT("CombatPlanning", "NoActionPlanMP", "스킬 미선택 · 준비 완료 시 행동 없이 턴을 넘깁니다.\nMP 비용 없음"));
        }
        else
        {
            UnitDetails->SetText(NSLOCTEXT("CombatPlanning", "SpectateTitle", "전투 관전"));
            SkillDescription->SetText(NSLOCTEXT("CombatPlanning", "SpectateHint", "생존한 아군 AI가 자동으로 행동합니다."));
        }
        if (Target)
        {
            const FText Team = Target->bEnemy ? NSLOCTEXT("CombatPlanning", "Enemy", "적") : NSLOCTEXT("CombatPlanning", "Ally", "아군");
            TargetDetails->SetText(WithStatuses(FText::Format(NSLOCTEXT("CombatPlanning", "SelectedTarget", "지정 대상: {0} · {1} · HP {2}\n스킬 버튼을 눌러 이 대상에게 행동을 예약합니다."),
                UnitLabel(*Target), Team, HealthLabel(Target->HP)), *Target));
        }
        else
        {
            SelectedTargetId = INDEX_NONE;
            FText Hint;
            if (SelectedTargetLocation.IsSet())
            {
                const FText Label = GroundLabel(SelectedUnit ? SelectedUnit->Unit.Get() : nullptr, SelectedTargetLocation.GetValue());
                Hint = FText::Format(FText::FromString(TEXT("지정 대상: {0}\n이 지점에 사용할 스킬을 선택하세요.")), Label);
            }
            else Hint = FText::FromString(TEXT("유닛이나 지면을 클릭하세요.\n내 다른 아군을 지정하려면 Shift+클릭하세요."));
            TargetDetails->SetText(Hint);
        }
        bReadyPlans = CanReadyPlans(ReadyError);
        if (View.Phase != ECombatRoundPhase::Planning)
        {
            ReadyLabel = View.Phase == ECombatRoundPhase::Resolving ? NSLOCTEXT("CombatPlanning", "ExecutingBattle", "전투 실행 중") : RoundPhaseName(View.Phase);
            InputHint = View.Phase == ECombatRoundPhase::Resolving ? NSLOCTEXT("CombatPlanning", "PlansLocked", "계획이 확정되었습니다. 다음 계획 단계에서 변경할 수 있습니다.") : RoundPhaseName(View.Phase);
        }
        else if (Controller->IsRoundRequestPending())
        {
            ReadyLabel = NSLOCTEXT("CombatPlanning", "ServerPending", "서버 확인 중");
            InputHint = NSLOCTEXT("CombatPlanning", "RequestPending", "요청 결과를 기다리고 있습니다. 확인 후 다시 선택할 수 있습니다.");
        }
        else if (OwnUnitIds.IsEmpty())
        {
            ReadyLabel = NSLOCTEXT("CombatPlanning", "Spectating", "관전 중");
            InputHint = ReadyError;
        }
        else if (!Controller->IsRoundInputEnabled())
        {
            InputHint = NSLOCTEXT("CombatPlanning", "MenuBlocksPlanning", "열린 메뉴를 닫으면 전투 계획을 변경할 수 있습니다.");
        }

        else if (bAnyReady)
        {
            ReadyLabel = NSLOCTEXT("CombatPlanning", "AlreadyReady", "준비 완료됨");
            InputHint = NSLOCTEXT("CombatPlanning", "ReadyAwaitingOthers", "다른 참가자의 준비를 기다립니다. 계획을 바꾸면 내 준비가 해제됩니다.");
            InputColor = FLinearColor(0.35f, 0.85f, 0.6f);
        }
        else if (!ReadyError.IsEmpty())
        {
            InputHint = ReadyError;
        }
        else
        {
            ReadyLabel = PlannedSkillCount == 0 ? NSLOCTEXT("CombatPlanning", "ReadyNoAction", "행동 없이 준비 완료") : NSLOCTEXT("CombatPlanning", "Ready", "준비 완료");
            InputHint = NSLOCTEXT("CombatPlanning", "ReviewBeforeReady", "내 캐릭터의 예약을 확인한 뒤 준비하세요. 모두 준비하면 실행됩니다.");
            InputColor.Reset();
        }
        ReadyPlanDetails->SetText(FText::Format(NSLOCTEXT("CombatPlanning", "OwnPlanSummary", "내 계획 · 스킬 {0}명 · 무행동 {1}명\n{2}"),
            FText::AsNumber(PlannedSkillCount), FText::AsNumber(WaitingUnitCount), InputHint));
        FText Message = View.Phase != ECombatRoundPhase::Planning ? FText::GetEmpty() : Controller->IsRoundRequestPending() || LocalStatus.IsEmpty() ? Controller->GetRoundRequestStatus() : LocalStatus;
        if (!View.Message.IsEmpty()) Message = Message.IsEmpty() ? View.Message : FText::Format(NSLOCTEXT("CombatPlanning", "CombinedStatus", "{0}\n{1}"), View.Message, Message);
        Status->SetText(Message);
    }
    else
    {
        Header->SetText(NSLOCTEXT("CombatPlanning", "ConnectionHeader", "전투 연결 대기"));
        Roster->SetText(FText::GetEmpty());
        EnemyRoster->SetText(FText::GetEmpty());
        UnitDetails->SetText(FText::GetEmpty());
        SkillDescription->SetText(FText::GetEmpty());
        TargetDetails->SetText(FText::GetEmpty());
        ReadyPlanDetails->SetText(InputHint);
        Status->SetText(FText::GetEmpty());
    }
    UDemonicUITheme::Get().StyleText(ReadyPlanDetails, false, 14);
    if (InputColor.IsSet()) ReadyPlanDetails->SetColorAndOpacity(InputColor.GetValue());
    Status->SetVisibility(Status->GetText().IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    UnitChoice->SetVisibility(OwnUnitIds.Num() > 1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    UnitChoice->SetIsEnabled(bEditable);
    const bool bShowSkills = bConnected
        && !Coordinator->IsAutoBattle()
        && Coordinator->GetView().Phase == ECombatRoundPhase::Planning
        && (SelectedTargetId != INDEX_NONE || SelectedTargetLocation.IsSet());
    SkillList->SetVisibility(bShowSkills ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    for (UCombatRoundSkillButton* Button : SkillButtons)
    {
        FText Error;
        const bool bValid = bConnected && Coordinator->CanPlanCommand(BuildCommand(Button->GetSkillId()), Error);
        const FCombatRoundSkill* Skill = bConnected ? Coordinator->FindSkill(Button->GetSkillId(), GetSelectedUnitId()) : nullptr;
        const int32 SelectedId = GetSelectedUnitId();
        const auto* SelectedUnit = bConnected ? FindUnitView(Coordinator->GetView(), SelectedId) : nullptr;
        const UCharacterEquipmentComponent* Equipment = SelectedUnit && IsValid(SelectedUnit->Unit) ? SelectedUnit->Unit->CharacterEquipment.Get() : nullptr;
        const bool bEquipmentReady = !Skill
            || Skill->RequiredEquipment.IsEmpty()
            || (Equipment
                && Equipment->HasEquipmentLoadout()
                && EquipmentCombatRules::Matches(Equipment->GetEquipment(), Skill->RequiredEquipment));
        const bool bButtonEnabled = bEditable
            && bValid
            && bEquipmentReady;
        Button->SetIsEnabled(bButtonEnabled);
        if (Skill)
        {
            FText Label = FText::Format(NSLOCTEXT("CombatPlanning", "SkillCard", "{0}\n{1}"), SkillName(*Skill), SkillCostLabel(*Skill));
            Label = FText::Format(NSLOCTEXT("CombatPlanning", "SkillAvailability", "{0}\n{1}"), Label, CombatRoundRules::TargetCoverageText(*Skill));
            // Flag unaffordable skills on the card itself so the shortfall is visible without hovering.
            // MP가 부족한 스킬은 마우스를 올리지 않아도 보이도록 카드에 표시합니다.
            if (Skill->MPCost > 0 && SelectedUnit && IsValid(SelectedUnit->Unit) && !SelectedUnit->Unit->HasEnoughMP(Skill->MPCost)) Label = FText::Format(NSLOCTEXT("CombatPlanning", "SkillMPShort", "{0}\nMP 부족 ({1}/{2})"), Label, FText::AsNumber(SelectedUnit->Unit->GetCurrentMP()), FText::AsNumber(Skill->MPCost));
            if (Skill->AmmoCost > 0 && SelectedUnit) Label =FText::Format(NSLOCTEXT("CombatPlanning", "SkillAmmoRemaining", "{0}\n남은 탄약 {1}발"), Label, FText::AsNumber(SelectedUnit->Ammo));
            if (!Skill->EquipmentRequirementText.IsEmpty()) Label = FText::Format(NSLOCTEXT("CombatPlanning", "SkillAvailability", "{0}\n{1}"), Label, Skill->EquipmentRequirementText);
            if (UTextBlock* Text = Cast<UTextBlock>(Button->GetContent())) Text->SetText(Label);
            const FText Reason = !bEquipmentReady && !Skill->EquipmentRequirementText.IsEmpty() ? Skill->EquipmentRequirementText
                : !bEditable ? InputHint : Error;
            Button->SetToolTipText(Reason.IsEmpty() ? Label : FText::Format(NSLOCTEXT("CombatPlanning", "SkillAvailability", "{0}\n{1}"), Label, Reason));
        }
        else Button->SetToolTipText(Error);
        UDemonicUITheme::Get().StyleButton(Button, Button->GetSkillId() == SelectedSkillId);
    }

    CancelSkillPlanButton->SetVisibility(bHasSkillPlan ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    CancelSkillPlanButton->SetIsEnabled(bEditable && bHasSkillPlan);
    ReadyButton->SetIsEnabled(bEditable && bReadyPlans && !bAnyReady);
    if (UTextBlock* Label = Cast<UTextBlock>(ReadyButton->GetContent())) Label->SetText(ReadyLabel);
    ReadyButton->SetToolTipText(!bEditable || bAnyReady || ReadyError.IsEmpty() ? InputHint : ReadyError);
    UnreadyButton->SetVisibility(bAnyReady ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    UnreadyButton->SetIsEnabled(bEditable && bAnyReady);
    RecordView();
}
