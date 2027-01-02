#include "UI/Gameplay/EncounterResultWidget.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"
#include "UI/Theme/ProjectATextBlock.h"

#include "Blueprint/WidgetTree.h"
#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "Engine/EngineBaseTypes.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "ProjectA.h"
#include "UI/Combat/CombatAnalysisWidget.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/ShopItemTooltipWidget.h"
#include "UI/Gameplay/TownChoiceWidget.h"
#include "UI/Theme/DemonicUITheme.h"

TOptional<FUIInputConfig> UEncounterResultWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void UEncounterResultWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UOverlay* Root = Cast<UOverlay>(WidgetTree->FindWidget(TEXT("RootOverlay")));
    UBorder* Background = Cast<UBorder>(WidgetTree->FindWidget(TEXT("Background")));
    UVerticalBox* Content = Cast<UVerticalBox>(WidgetTree->FindWidget(TEXT("ContentBox")));

    if (!Text_Result || !Button_Continue)
    {
        // The authored layout lives in WBP_EncounterResultWidget; building it here must stay visible in the log.
        // 제작된 배치는 WBP_EncounterResultWidget에 있으므로 여기서 대신 만들 때는 로그에 드러냅니다.
        UE_LOG(LogProjectA, Warning, TEXT("[EncounterResultWidget] %s has no authored bindings; building the fallback layout in code."), *GetClass()->GetName());
        Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RootOverlay"));
        WidgetTree->RootWidget = Root;
        Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
        Root->AddChildToOverlay(Background);
        Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ContentBox"));
        Root->AddChildToOverlay(Content);
        Text_Result = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_Result"));
        Button_Continue = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_Continue"));
        UTextBlock* ContinueText = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_Continue"));
        ContinueText->SetText(FText::FromString(TEXT("계속")));
        UButtonSlot* ButtonSlot = Cast<UButtonSlot>(Button_Continue->AddChild(ContinueText));
        ButtonSlot->SetPadding(FMargin(24.0f, 12.0f));
        Content->AddChildToVerticalBox(Text_Result);
        Theme.AddDivider(WidgetTree, Content);
        Content->AddChildToVerticalBox(Button_Continue)->SetPadding(FMargin(48.0f, 12.0f, 48.0f, 0.0f));
        Button_MainMenu = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_MainMenu"));
        UTextBlock* MainMenuText = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_MainMenu"));
        MainMenuText->SetText(FText::FromString(TEXT("메인 메뉴로 돌아가기")));
        CastChecked<UButtonSlot>(Button_MainMenu->AddChild(MainMenuText))->SetPadding(FMargin(24.0f, 12.0f));
        Content->AddChildToVerticalBox(Button_MainMenu)->SetPadding(FMargin(48.0f, 12.0f, 48.0f, 0.0f));
    }

    if (Root && Background && Background->GetParent() == Root)
    {
        Theme.StyleBackdrop(Background, BackdropImage);
        UOverlaySlot* BackgroundSlot = CastChecked<UOverlaySlot>(Background->Slot);
        BackgroundSlot->SetHorizontalAlignment(HAlign_Fill);
        BackgroundSlot->SetVerticalAlignment(VAlign_Fill);
    }

    // Frame the known scaffold while retaining its bound widgets and any custom layouts.
    // 바인딩된 위젯과 별도 사용자 레이아웃을 유지하며 알려진 생성 구조만 프레임으로 감쌉니다.
    if (Root && Content && Content->GetParent() == Root)
    {
        Content->RemoveFromParent();
        UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ResultPanel"));
        ResultFrame = Panel;
        Theme.StylePanel(Panel);
        Panel->SetPadding(FMargin(40.0f));
        UOverlaySlot* ContentSlot = Root->AddChildToOverlay(Panel);
        ContentSlot->SetHorizontalAlignment(HAlign_Center);
        ContentSlot->SetVerticalAlignment(VAlign_Center);
        ContentSlot->SetPadding(FMargin(24.0f));
        ResultContentSize = WidgetTree->ConstructWidget<USizeBox>();
        ResultContentSize->SetMinDesiredWidth(540.0f);
        ResultContentSize->SetMaxDesiredWidth(640.0f);
        Panel->SetContent(ResultContentSize);
        ResultContentSize->SetContent(Content);
        Text_Result->SetJustification(ETextJustify::Center);
        // Use the panel width instead of wrapping to the previous centered title.
        // 이전 중앙 제목의 폭에 맞추지 않고 패널 너비를 기준으로 줄바꿈합니다.
        Text_Result->SetAutoWrapText(false);
        Text_Result->SetWrapTextAt(540.0f);
    }

    RewardsContent = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("GoldRewardsContent"));
    RewardsContainer = RewardsContent;
    if (Content)
    {
        const int32 ContinueIndex = Content->GetChildIndex(Button_Continue);
        Content->InsertChildAt(ContinueIndex == INDEX_NONE ? Content->GetChildrenCount() : ContinueIndex, RewardsContent);
    }
    else
    {
        // Keep custom Blueprint bindings intact and attach rewards without rebuilding their widget tree.
        // 사용자 Blueprint 바인딩을 유지하며 위젯 트리를 재작성하지 않고 보상 영역을 추가합니다.
        if (!Root)
        {
            UWidget* ExistingRoot = WidgetTree->RootWidget;
            Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RewardRootOverlay"));
            WidgetTree->RootWidget = Root;
            UOverlaySlot* ExistingSlot = Root->AddChildToOverlay(ExistingRoot);
            ExistingSlot->SetHorizontalAlignment(HAlign_Fill);
            ExistingSlot->SetVerticalAlignment(VAlign_Fill);
        }
        UBorder* RewardsPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GoldRewardsPanel"));
        Theme.StylePanel(RewardsPanel);
        RewardsPanel->SetPadding(FMargin(24.f));
        RewardsPanel->SetContent(RewardsContent);
        RewardsContainer = RewardsPanel;
        UOverlaySlot* RewardsSlot = Root->AddChildToOverlay(RewardsPanel);
        RewardsSlot->SetHorizontalAlignment(HAlign_Center);
        RewardsSlot->SetVerticalAlignment(VAlign_Bottom);
        RewardsSlot->SetPadding(FMargin(24.f));
    }
    RewardsContainer->SetVisibility(ESlateVisibility::Collapsed);
    RewardInstruction = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_RewardInstruction"));
    RewardInstruction->SetText(NSLOCTEXT("CombatGoldReward", "ChooseOne", "전투 보상 · 3개 중 1개 선택"));
    RewardInstruction->SetJustification(ETextJustify::Center);
    RewardsContent->AddChildToVerticalBox(RewardInstruction)->SetPadding(FMargin(0.f, 16.f, 0.f, 12.f));
    RewardBonusGold = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_RewardBonusGold"));
    RewardBonusGold->SetJustification(ETextJustify::Center);
    RewardBonusGold->SetAutoWrapText(true);
    RewardBonusGold->SetWrapTextAt(780.f);
    RewardBonusGold->SetVisibility(ESlateVisibility::Collapsed);
    RewardsContent->AddChildToVerticalBox(RewardBonusGold)->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
    UHorizontalBox* RewardCards = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("GoldRewardCards"));
    RewardsContent->AddChildToVerticalBox(RewardCards);
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const FName ChoiceId(*FString::Printf(TEXT("GoldReward%d"), Index + 1));
        RewardChoiceIds.Add(ChoiceId);
        USizeBox* CardSize = WidgetTree->ConstructWidget<USizeBox>();
        CardSize->SetMinDesiredWidth(160.f);
        CardSize->SetMinDesiredHeight(160.f);
        CardSize->SetVisibility(ESlateVisibility::Visible);
        RewardCardSizes.Add(CardSize);
        RewardTooltips.Add(CreateWidget<UShopItemTooltipWidget>(GetOwningPlayer()));
        UHorizontalBoxSlot* CardSlot = RewardCards->AddChildToHorizontalBox(CardSize);
        CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        CardSlot->SetPadding(FMargin(Index == 0 ? 0.f : 6.f, 0.f, Index == 2 ? 0.f : 6.f, 0.f));
        UGameplayActionButton* Button = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), ChoiceId);
        Button->Configure(ChoiceId, FText::GetEmpty());
        Button->OnActionRequested.AddUObject(this, &UEncounterResultWidget::HandleRewardSelection);
        CardSize->SetContent(Button);
        UVerticalBox* CardContent = WidgetTree->ConstructWidget<UVerticalBox>();
        Button->SetContent(CardContent);
        UButtonSlot* ButtonSlot = CastChecked<UButtonSlot>(CardContent->Slot);
        ButtonSlot->SetPadding(FMargin(16.f));
        ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
        ButtonSlot->SetVerticalAlignment(VAlign_Center);
        UTextBlock* Caption = WidgetTree->ConstructWidget<UProjectATextBlock>();
        Caption->SetJustification(ETextJustify::Center);
        CardContent->AddChildToVerticalBox(Caption);
        USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
        IconSize->SetWidthOverride(48.f);
        IconSize->SetHeightOverride(48.f);
        IconSize->SetVisibility(ESlateVisibility::Collapsed);
        UVerticalBoxSlot* IconSlot = CardContent->AddChildToVerticalBox(IconSize);
        IconSlot->SetHorizontalAlignment(HAlign_Center);
        IconSlot->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
        UImage* Icon = WidgetTree->ConstructWidget<UImage>();
        Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
        IconSize->SetContent(Icon);
        UTextBlock* Amount = WidgetTree->ConstructWidget<UProjectATextBlock>();
        Amount->SetJustification(ETextJustify::Center);
        Amount->SetAutoWrapText(true);
        Amount->SetWrapTextAt(220.f);
        Amount->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
        CardContent->AddChildToVerticalBox(Amount)->SetPadding(FMargin(0.f, 12.f));
        UTextBlock* Details = WidgetTree->ConstructWidget<UProjectATextBlock>();
        Details->SetJustification(ETextJustify::Center);
        Details->SetAutoWrapText(true);
        Details->SetWrapTextAt(220.f);
        Details->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
        Details->SetVisibility(ESlateVisibility::Collapsed);
        CardContent->AddChildToVerticalBox(Details)->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
        UTextBlock* Status = WidgetTree->ConstructWidget<UProjectATextBlock>();
        Status->SetJustification(ETextJustify::Center);
        Status->SetAutoWrapText(true);
        Status->SetWrapTextAt(220.f);
        CardContent->AddChildToVerticalBox(Status);
        RewardButtons.Add(Button);
        RewardCaptions.Add(Caption);
        RewardAmounts.Add(Amount);
        RewardIconSizes.Add(IconSize);
        RewardIcons.Add(Icon);
        RewardItemDetails.Add(Details);
        RewardStatuses.Add(Status);
    }
    RewardBalance = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_RewardBalance"));
    RewardBalance->SetJustification(ETextJustify::Center);
    RewardBalance->SetAutoWrapText(true);
    RewardBalance->SetWrapTextAt(540.f);
    RewardsContent->AddChildToVerticalBox(RewardBalance)->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));
    RewardMessage = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_RewardMessage"));
    RewardMessage->SetJustification(ETextJustify::Center);
    RewardMessage->SetAutoWrapText(true);
    RewardMessage->SetWrapTextAt(540.f);
    RewardsContent->AddChildToVerticalBox(RewardMessage)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
    Theme.ApplyControls(WidgetTree);
    Theme.StyleText(Text_Result, true, 26);
    Theme.StyleText(RewardInstruction, true, 20);
    Theme.StyleText(RewardBonusGold, true, 18);
    RewardBonusGold->SetColorAndOpacity(FLinearColor(0.95f, 0.76f, 0.34f));
    Theme.StyleText(RewardBalance, false, 18);
    Theme.StyleText(RewardMessage, false, 16);
    for (UTextBlock* Amount : RewardAmounts)
    {
        Theme.StyleText(Amount, true, 30);
        Amount->SetColorAndOpacity(FLinearColor(0.95f, 0.76f, 0.34f));
    }
    for (UTextBlock* Status : RewardStatuses) Theme.StyleText(Status, false, 16);
    for (UTextBlock* Details : RewardItemDetails) Theme.StyleText(Details, false, 14);
    InitializeCombatLog();
    InitializeAnalysis();
    Theme.StyleButton(Button_Continue, true);
    Button_Continue->OnClicked.AddUniqueDynamic(this, &UEncounterResultWidget::HandleContinueClicked);
    if (!Button_MainMenu)
    {
        UE_LOG(LogProjectA, Warning, TEXT("결과 화면에 Button_MainMenu가 없어 패배 후 메인 메뉴로 나갈 수 없습니다. WBP_EncounterResultWidget을 확인해 주세요."));
        return;
    }
    Theme.StyleButton(Button_MainMenu, true);
    Button_MainMenu->SetVisibility(ESlateVisibility::Collapsed);
    Button_MainMenu->OnClicked.AddUniqueDynamic(this, &UEncounterResultWidget::HandleMainMenuClicked);
}

void UEncounterResultWidget::ShowResult(const FGameplayViewState& View, bool bSettled)
{
    DisplayedResult = View.LastResult;
    // A revived Run continues like a victory, but the combat itself was lost and the analysis says so.
    // 부활한 Run은 승리처럼 이어지지만 전투 자체는 패배했으므로 전투 분석에는 패배로 표시합니다.
    CombatOutcome = View.bRevived ? ECombatResult::Defeat : View.LastResult;
    bRewardsComplete = true;
    bRewardSelectionAllowed = false;
    RewardsContainer->SetVisibility(ESlateVisibility::Collapsed);
    if (ResultContentSize)
    {
        ResultContentSize->SetMinDesiredWidth(540.f);
        ResultContentSize->SetMaxDesiredWidth(640.f);
    }
    const bool bVictory = DisplayedResult == ECombatResult::Victory;
    Button_Continue->SetIsEnabled(bVictory && bContinueAllowed);
    Button_Continue->SetVisibility(bVictory ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (Button_MainMenu) Button_MainMenu->SetVisibility(DisplayedResult == ECombatResult::Defeat ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    const TCHAR* Victory = bSettled ? TEXT("여정 완주") : TEXT("전투 승리");
    const TCHAR* Defeat = bSettled ? TEXT("파티 전멸") : TEXT("전투 패배\n여정이 끝났습니다.");
    FString Summary = bVictory ? Victory : Defeat;
    if (View.bRevived)
    {
        const TCHAR* Outcome = View.CompletedNodes.Num() % 2 == 0 ? TEXT("PvP 승수 유지 · 추가 구간 발생") : TEXT("이 전투의 보상은 없습니다.");
        Summary = FString::Printf(TEXT("전멸 후 전원 부활\n목숨 1개 사용 · 남은 목숨 %d개\n%s"), View.LivesRemaining, Outcome);
    }
    if (View.VictoryRestHP > 0.f) Summary += TEXT("\n휴식 완료 · 생존 파티 HP 최대 +") + FText::AsNumber(View.VictoryRestHP).ToString();
    if (!View.FlowMessage.IsEmpty()) Summary += TEXT("\n") + View.FlowMessage.ToString();
    Text_Result->SetText(FText::FromString(MoveTemp(Summary)));
}

void UEncounterResultWidget::ShowTownChoices(const FGameplayViewState& View)
{
    if (!bChoosingTown)
    {
        // The host may have continued while another player was inspecting the combat report.
        // 다른 참가자가 전투 기록을 보는 동안 호스트가 계속하기를 누를 수 있습니다.
        if (CombatLogFit && CombatLogFit->IsVisible()) CloseCombatLog();
        if (Analysis && AnalysisHost->IsVisible()) CloseAnalysis();
        bChoosingTown = true;
        bRewardSelectionAllowed = false;
        bRewardsComplete = false;
        RatingStartedAt = -1.0;
        Button_Continue->SetIsEnabled(false);
        Button_Continue->SetVisibility(ESlateVisibility::Collapsed);
        if (Button_MainMenu) Button_MainMenu->SetVisibility(ESlateVisibility::Collapsed);
        RewardsContainer->SetVisibility(ESlateVisibility::Collapsed);
        if (!TownChoiceScreen)
        {
            UOverlay* Root = Cast<UOverlay>(WidgetTree->FindWidget(TEXT("RootOverlay")));
            UClass* ScreenClass = LoadClass<UTownChoiceWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownChoiceWidget.WBP_TownChoiceWidget_C"));
            if (ScreenClass
                && Root
                && ResultFrame) TownChoiceScreen = CreateWidget<UTownChoiceWidget>(this, ScreenClass, TEXT("TownChoiceScreen"));
            if (!TownChoiceScreen)
            {
                UE_LOG(LogProjectA, Warning, TEXT("마을 선택을 위한 결과창 배치와 WBP_TownChoiceWidget을 확인해 주세요."));
                Text_Result->SetText(FText::FromString(TEXT("다음 마을 선택 화면을 불러올 수 없습니다.")));
                return;
            }
            UOverlaySlot* ScreenSlot = Root->AddChildToOverlay(TownChoiceScreen);
            ScreenSlot->SetHorizontalAlignment(HAlign_Fill);
            ScreenSlot->SetVerticalAlignment(VAlign_Fill);
        }
        ResultFrame->SetVisibility(ESlateVisibility::Collapsed);
        TownChoiceScreen->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
    if (TownChoiceScreen) TownChoiceScreen->Show(View);
}

void UEncounterResultWidget::CloseTownChoices()
{
    if (!bChoosingTown) return;
    bChoosingTown = false;
    if (TownChoiceScreen)
    {
        TownChoiceScreen->SetVisibility(ESlateVisibility::Collapsed);
        TownChoiceScreen->ResetChoices();
    }
    if (ResultFrame) ResultFrame->SetVisibility(ESlateVisibility::Visible);
}

void UEncounterResultWidget::RefreshResult(const FGameplayViewState& View)
{
    if (!View.TownChoices.IsEmpty())
    {
        ShowTownChoices(View);
        return;
    }
    CloseTownChoices();
    const bool bShowRating = RefreshRating(View);
    ShowResult(View, bShowRating);
    // The detail log and the analysis read the same report, for a victory and a defeat alike.
    // 상세 기록과 전투 분석은 승리와 패배 모두 같은 전투 기록을 읽습니다.
    if ((Button_ShowCombatLog && ReportRowClass) || AnalysisClass) Report = View.CombatReport;
    const ESlateVisibility ReportVisibility = Report.Units.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
    if (Button_ShowCombatLog && ReportRowClass) Button_ShowCombatLog->SetVisibility(ReportVisibility);
    if (Button_ShowAnalysis && AnalysisClass) Button_ShowAnalysis->SetVisibility(ReportVisibility);
    const FRunGoldRewardState& Rewards = View.GoldRewardState;
    const bool bItemRewards = Rewards.HasItemChoices();
    const bool bLoot = Rewards.IsLoot();
    const bool bPlunder = Rewards.IsPlunder();
    const bool bHasRewards = View.LastResult == ECombatResult::Victory && (Rewards.SchemaVersion == 1 || bItemRewards);
    bRewardsComplete = View.GoldRewardState.SchemaVersion == 0 || View.bCanContinueAfterRewards;
    SetContinueEnabled(bContinueAllowed);
    RewardsContainer->SetVisibility(bHasRewards ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (!bHasRewards) return;
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    if (ResultContentSize && bItemRewards)
    {
        ResultContentSize->SetMinDesiredWidth(840.f);
        ResultContentSize->SetMaxDesiredWidth(900.f);
    }
    RewardBonusGold->SetVisibility(bItemRewards && !bPlunder ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FGuid CharacterId = Controller ? Controller->GetRewardCharacterId(View) : FGuid();
    const bool bPending = Controller && Controller->IsRewardSelectionPending();
    if (!bPending || RewardCharacterId != CharacterId || RewardNodeId != Rewards.NodeId) PendingChoiceIndex = INDEX_NONE;
    RewardCharacterId = CharacterId;
    RewardNodeId = Rewards.NodeId;
    const FRunPartyMember* Member = View.PartyMembers.FindByPredicate([this](const FRunPartyMember& Candidate) { return Candidate.CharacterId == RewardCharacterId; });
    const FRunGoldRewardClaim* Claim = Rewards.Claims.FindByPredicate([this](const FRunGoldRewardClaim& Candidate) { return Candidate.CharacterId == RewardCharacterId; });
    const int32 BonusGold = bPlunder ? 0 : RunTownEffects::RewardGold(Member, Rewards.BonusGold);
    bRewardSelectionAllowed = Controller && Member && RewardCharacterId.IsValid() && View.GoldRewardRecipientIds.Contains(RewardCharacterId) && !Claim && !bPending && !RewardNodeId.IsNone() && Rewards.HasValidChoiceCount();
    RewardInstruction->SetText(Claim ? NSLOCTEXT("CombatReward", "ReceiptComplete", "전투 보상 · 수령 완료") : bPending ? NSLOCTEXT("CombatReward", "ProcessingReceipt", "전투 보상 · 지급 처리 중") : !Member ? NSLOCTEXT("CombatReward", "WaitingRecipients", "전투 보상 · 참가자 선택 대기") : bItemRewards ? NSLOCTEXT("CombatItemReward", "ChooseOne", "전투 보상 · 아이템 3개 중 1개 선택") : NSLOCTEXT("CombatGoldReward", "ChooseOne", "전투 보상 · 3개 중 1개 선택"));
    if (!Claim && !bPending
        && Member && bLoot)
    {
        RewardInstruction->SetText(FText::FromString(Rewards.IsPortrait() ? TEXT("담의 초상화 · 일반 장비 2개 중 1개 선택") : TEXT("전리품 · 모두 획득")));
    }
    if (!Claim && !bPending && Member && bPlunder) RewardInstruction->SetText(FText::Format(FText::FromString(TEXT("약탈 · 상대 장비 {0}개 중 1개 선택")), FText::AsNumber(Rewards.ItemChoices.Num())));
    RewardBonusGold->SetText(bItemRewards ? FText::Format(Claim ? NSLOCTEXT("CombatItemReward", "BonusGoldReceived", "추가 골드 +{0}G · 지급 완료") : NSLOCTEXT("CombatItemReward", "BonusGold", "추가 골드 +{0}G · 아이템 선택 시 함께 지급"), FText::AsNumber(BonusGold)) : FText::GetEmpty());
    if (bLoot && !Claim) RewardBonusGold->SetText(FText::Format(FText::FromString(TEXT("추가 골드 +{0}G · 전리품과 함께 지급")), FText::AsNumber(BonusGold)));
    for (int32 Index = 0; Index < RewardButtons.Num(); ++Index)
    {
        const bool bValid = bItemRewards ? Rewards.ItemChoices.IsValidIndex(Index) : Rewards.GoldChoices.IsValidIndex(Index);
        const bool bSelected = Claim && bValid
            && Rewards.Grants(Claim->ChoiceIndex, Index);
        const bool bCommon = Index < (Rewards.IsPortrait() ? 2 : 1);
        RewardCaptions[Index]->SetText(bLoot ? FText::FromString(bCommon ? TEXT("일반 장비") : TEXT("고유 장비"))
            : FText::Format(NSLOCTEXT("CombatGoldReward", "ChoiceNumber", "선택지 {0}"), FText::AsNumber(Index + 1)));
        RewardCardSizes[Index]->SetVisibility(bValid || !bItemRewards ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        FText Status = bRewardSelectionAllowed && bValid ? NSLOCTEXT("CombatReward", "ChooseReward", "이 보상 선택") : NSLOCTEXT("CombatReward", "ChoiceWaiting", "선택 대기");
        if (bLoot && bRewardSelectionAllowed)
        {
            if (!Rewards.IsPortrait()) Status = FText::FromString(TEXT("모두 받기"));
            else if (!bCommon) Status = FText::FromString(TEXT("선택 시 함께 획득"));
        }
        if (Claim) Status = bSelected ? NSLOCTEXT("CombatGoldReward", "Claimed", "획득 완료") : NSLOCTEXT("CombatGoldReward", "NotSelected", "미선택");
        else if (bPending) Status = Rewards.Grants(PendingChoiceIndex, Index) ? NSLOCTEXT("CombatReward", "ChoiceProcessing", "지급 처리 중")
            : NSLOCTEXT("CombatReward", "OtherChoiceProcessing", "선택 처리 대기");
        RewardButtons[Index]->SetIsEnabled(bRewardSelectionAllowed && Rewards.CanPick(Index));
        RewardIconSizes[Index]->SetVisibility(bItemRewards && bValid ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        RewardItemDetails[Index]->SetVisibility(ESlateVisibility::Collapsed);
        Theme.StyleText(RewardAmounts[Index], true, bItemRewards ? 18 : 30);
        RewardAmounts[Index]->SetText(FText::GetEmpty());
        RewardButtons[Index]->SetToolTipText(FText::GetEmpty());
        if (bItemRewards && bValid)
        {
            // Present the frozen choice after claiming as well; the UI never regenerates items or skills.
            // 수령 후에도 고정 선택지를 표시하며 UI는 아이템이나 스킬을 재생성하지 않습니다.
            const FRunItemDefinition& Item = Rewards.ItemChoices[Index];
            RewardAmounts[Index]->SetText(RunItemPresentation::Name(Item, View.ItemRarities));
            if (const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(Item, View.ItemRarities)) RewardAmounts[Index]->SetColorAndOpacity(Rarity->Color);
            RunItemPresentation::SetItemIcon(RewardIcons[Index], Item, RunItemPresentation::FindRarity(Item, View.ItemRarities));
            const FText Skills = RunItemPresentation::GrantedSkills(Item, false);
            RewardItemDetails[Index]->SetText(Skills);
            RewardItemDetails[Index]->SetVisibility(Skills.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
            // Keep reward details readable after claiming; the enabled wrapper owns the tooltip, not the disabled action.
            // 수령 후에도 상세를 읽을 수 있도록 비활성 선택 버튼 대신 활성 카드에서 툴팁을 보유합니다.
            if (RewardTooltips[Index])
            {
                RewardTooltips[Index]->ConfigureDetails(Item, View.ItemRarities, Status);
                if (RewardCardSizes[Index]->GetToolTip() != RewardTooltips[Index])
                {
                    RewardCardSizes[Index]->SetToolTipText(FText::GetEmpty());
                    RewardTooltips[Index]->AttachToItem(RewardCardSizes[Index]);
                }
            }
            else RewardCardSizes[Index]->SetToolTipText(RunItemPresentation::Tooltip(Item, View.ItemRarities));
        }
        else if (bValid)
        {
            RewardAmounts[Index]->SetText(FText::Format(NSLOCTEXT("CombatGoldReward", "GoldAmount", "+{0}G"), FText::AsNumber(Rewards.GoldChoices[Index])));
            RewardAmounts[Index]->SetColorAndOpacity(FLinearColor(0.95f, 0.76f, 0.34f));
            RewardCardSizes[Index]->SetToolTip(nullptr);
            RewardCardSizes[Index]->SetToolTipText(NSLOCTEXT("CombatGoldReward", "ClaimOnSelection", "선택하면 표시된 골드가 본인 캐릭터에게 지급됩니다. 한 번만 선택할 수 있습니다."));
        }
        else
        {
            RewardCardSizes[Index]->SetToolTip(nullptr);
            RewardCardSizes[Index]->SetToolTipText(FText::GetEmpty());
        }
        RewardStatuses[Index]->SetText(Status);
        Theme.StyleButton(RewardButtons[Index], bSelected);
    }
    RewardBalance->SetText(Member ? FText::Format(NSLOCTEXT("CombatGoldReward", "PersonalBalance", "{0} · 보유 골드 {1}G"), Member->CharacterName, FText::AsNumber(Member->Gold)) : FText::GetEmpty());
    UGoldInterestTooltipWidget::Refresh(RewardBalance, View, Member);
    FText Message;
    if (bLoot && (bPending || Claim))
    {
        TArray<FText> ItemNames;
        const int32 Picked = Claim ? Claim->ChoiceIndex : PendingChoiceIndex;
        for (int32 Index = 0; Index < Rewards.ItemChoices.Num(); ++Index)
        {
            if (Rewards.Grants(Picked, Index)) ItemNames.Add(RunItemPresentation::Name(Rewards.ItemChoices[Index], View.ItemRarities));
        }
        const FText Format = FText::FromString(Claim ? TEXT("{0}, {1}G를 획득했습니다.") : TEXT("{0}, {1}G를 지급하는 중입니다."));
        Message = FText::Format(Format, FText::Join(FText::FromString(TEXT(", ")), ItemNames), FText::AsNumber(BonusGold));
    }
    else if (bPlunder && (bPending || Claim))
    {
        const int32 Index = Claim ? Claim->ChoiceIndex : PendingChoiceIndex;
        const FText ItemName = Rewards.ItemChoices.IsValidIndex(Index) ? RunItemPresentation::Name(Rewards.ItemChoices[Index], View.ItemRarities) : FText::FromString(TEXT("선택한 장비"));
        Message = FText::Format(FText::FromString(Claim ? TEXT("약탈 완료: {0}") : TEXT("약탈하는 중: {0}")), ItemName);
    }
    else if (bPending)
    {
        const FText ItemName = Rewards.ItemChoices.IsValidIndex(PendingChoiceIndex) ? RunItemPresentation::Name(Rewards.ItemChoices[PendingChoiceIndex], View.ItemRarities) : NSLOCTEXT("CombatItemReward", "SelectedItem", "선택한 아이템");
        Message = bItemRewards ? FText::Format(NSLOCTEXT("CombatItemReward", "Pending", "{0}와 {1}G를 지급하는 중입니다."), ItemName, FText::AsNumber(BonusGold)) : NSLOCTEXT("CombatGoldReward", "Pending", "보상을 지급하는 중입니다.");
    }
    else if (bItemRewards && Claim && Rewards.ItemChoices.IsValidIndex(Claim->ChoiceIndex))
    {
        Message = FText::Format(NSLOCTEXT("CombatItemReward", "ClaimComplete", "{0}와 {1}G를 획득했습니다."), RunItemPresentation::Name(Rewards.ItemChoices[Claim->ChoiceIndex], View.ItemRarities), FText::AsNumber(BonusGold));
    }
    else if (Controller && !Controller->GetRewardSelectionMessage().IsEmpty())
    {
        Message = Controller->GetRewardSelectionMessage();
    }
    else if (!Member)
    {
        Message = NSLOCTEXT("CombatGoldReward", "NoRecipient", "보상을 받을 참가자가 선택을 마칠 때까지 기다려 주세요.");
    }
    else if (Claim && Rewards.GoldChoices.IsValidIndex(Claim->ChoiceIndex))
    {
        Message = FText::Format(NSLOCTEXT("CombatGoldReward", "ClaimComplete", "{0}G를 획득했습니다."), FText::AsNumber(Rewards.GoldChoices[Claim->ChoiceIndex]));
    }
    else
    {
        Message = bItemRewards ? FText::FromString(TEXT("마우스를 올리면 상세 정보를 볼 수 있습니다.\n마을에서 I를 눌러 받은 장비를 착용하세요.")) : FText::FromString(TEXT("선택한 골드는 내 캐릭터에게 즉시 지급됩니다."));
    }
    if (Claim || !Member)
    {
        int32 ReceivedCount = 0;
        for (const FGuid& Recipient : View.GoldRewardRecipientIds) if (Rewards.Claims.ContainsByPredicate([Recipient](const FRunGoldRewardClaim& Receipt) { return Receipt.CharacterId == Recipient; })) ++ReceivedCount;
        const FText ContinueHint = !bRewardsComplete ? FText::Format(NSLOCTEXT("CombatReward", "WaitingReceiptCount", "보상 수령 {0}/{1} · 남은 캐릭터의 선택을 기다리고 있습니다."), FText::AsNumber(ReceivedCount), FText::AsNumber(View.GoldRewardRecipientIds.Num())) : !bContinueAllowed ? NSLOCTEXT("CombatGoldReward", "WaitForHost", "Host가 계속하기를 선택하면 다음으로 진행합니다.") : NSLOCTEXT("CombatGoldReward", "ContinueHint", "계속하기를 눌러 다음으로 진행하세요.");
        Message = FText::Format(NSLOCTEXT("CombatGoldReward", "MessageWithContinue", "{0}\n{1}"), Message, ContinueHint);
    }
    RewardMessage->SetText(Message);
}

void UEncounterResultWidget::SetContinueEnabled(bool bEnabled)
{
    bContinueAllowed = bEnabled;
    if (Button_Continue)
    {
        Button_Continue->SetIsEnabled(bContinueAllowed && bRewardsComplete && DisplayedResult == ECombatResult::Victory);
    }
}

void UEncounterResultWidget::HandleRewardSelection(FName ChoiceId)
{
    const int32 ChoiceIndex = RewardChoiceIds.IndexOfByKey(ChoiceId);
    if (!bRewardSelectionAllowed || ChoiceIndex == INDEX_NONE) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>())
    {
        PendingChoiceIndex = ChoiceIndex;
        bRewardSelectionAllowed = false;
        for (UGameplayActionButton* Button : RewardButtons) Button->SetIsEnabled(false);
        Controller->RequestSelectGoldReward(RewardCharacterId, RewardNodeId, ChoiceIndex);
    }
}

void UEncounterResultWidget::HandleMainMenuClicked()
{
    if (DisplayedResult != ECombatResult::Defeat) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestReturnToMainMenu();
}

void UEncounterResultWidget::HandleContinueClicked()
{
    if (!bContinueAllowed || !bRewardsComplete || DisplayedResult != ECombatResult::Victory)
    {
        return;
    }
    if (AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(GetOwningPlayer()))
    {
        Controller->RequestContinueRun();
    }
}
