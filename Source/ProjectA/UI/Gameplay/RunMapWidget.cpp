#include "UI/Gameplay/RunMapWidget.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "UI/ProjectALocalization.h"

#include "Blueprint/WidgetTree.h"
#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Controller/GameplayPlayerController.h"
#include "Engine/EngineBaseTypes.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunStateSubsystem.h"
#include "ProjectA.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/SnapshotPreviewWidget.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    FText PveFormationName(ERunPveFormation Formation)
    {
        switch (Formation)
        {
        case ERunPveFormation::Standard: return FText::FromString(TEXT("일반 편성"));
        case ERunPveFormation::Swarm: return FText::FromString(TEXT("무리"));
        case ERunPveFormation::Elite: return FText::FromString(TEXT("단독 강적"));
        }
        return FText::GetEmpty();
    }

    // Statuses the town's enemies apply with direct hits, shown before the quest is chosen.
    // 퀘스트를 고르기 전에 이 마을의 적이 직접 적중으로 거는 상태를 보여 줍니다.
    FText PveStatusText(const FRunPveDifficultyOffer& Offer)
    {
        TArray<FText> Lines;
        for (const FRunTownEnemyStatus& Entry : Offer.EnemyStatuses)
        {
            FCombatStatusEntry Status;
            Status.Status = Entry.StatusTag;
            Status.Value = Entry.Value;
            Lines.Add(FText::Format(FText::FromString(TEXT("적의 공격에 맞으면 {0} · 대상마다 {1}초에 한 번")), CombatStatusRules::Summary({Status}), FText::AsNumber(Entry.IntervalSeconds)));
        }
        return FText::Join(FText::FromString(TEXT("\n")), Lines);
    }

    // List each species' candidates so the player can choose a quest for its equipment.
    // 노리는 장비로 퀘스트를 고를 수 있도록 종마다 후보를 나열합니다.
    FText PveDropText(const FRunPveDifficultyOffer& Offer)
    {
        if (Offer.Drops.IsEmpty()) return FText::GetEmpty();
        const FText Comma = FText::FromString(TEXT(", "));
        TArray<FText> Lines;
        for (const FRunPveDropPreview& Drop : Offer.Drops)
        {
            const FRunMonsterDefinition* Monster = Offer.EnemyRoster.FindByPredicate([&Drop](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == Drop.MonsterId; });
            const FText Name = Monster ? ProjectALocalization::AssetName(Monster->UnitClass, Monster->DisplayName) : FText::FromName(Drop.MonsterId);
            FText Line = FText::Format(FText::FromString(TEXT("{0}: {1}")), Name, FText::Join(Comma, Drop.CommonItems));
            if (!Drop.UniqueItems.IsEmpty() && Offer.UniqueBasisPoints > 0)
            {
                Line = FText::Format(FText::FromString(TEXT("{0}\n  고유: {1}")), Line, FText::Join(Comma, Drop.UniqueItems));
            }
            Lines.Add(Line);
        }
        const FText Title = FText::Format(FText::FromString(TEXT("전리품 후보 · 1개 획득 + 고유 {0}%")), FText::AsNumber(Offer.UniqueBasisPoints / 100.f));
        return FText::Format(FText::FromString(TEXT("{0}\n{1}")), Title, FText::Join(FText::FromString(TEXT("\n")), Lines));
    }
}

TOptional<FUIInputConfig> URunMapWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void URunMapWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UOverlay* Root = Cast<UOverlay>(WidgetTree->FindWidget(TEXT("RootOverlay")));
    UBorder* Background = Cast<UBorder>(WidgetTree->FindWidget(TEXT("Background")));
    UVerticalBox* Content = Cast<UVerticalBox>(WidgetTree->FindWidget(TEXT("ContentBox")));

    if (!Text_Progress || !Text_Party || !Text_FlowMessage || !NodeList)
    {
        // The authored layout lives in WBP_RunMapWidget; building it here must stay visible in the log.
        // 제작된 배치는 WBP_RunMapWidget에 있으므로 여기서 대신 만들 때는 로그에 드러냅니다.
        UE_LOG(LogProjectA, Warning, TEXT("[RunMapWidget] %s has no authored bindings; building the fallback layout in code."), *GetClass()->GetName());
        Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RootOverlay"));
        WidgetTree->RootWidget = Root;
        Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
        Root->AddChildToOverlay(Background);
        Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ContentBox"));
        Root->AddChildToOverlay(Content);
        Text_Progress = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_Progress"));
        Text_Party = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_Party"));
        NodeList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("NodeList"));
        Text_FlowMessage = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_FlowMessage"));
        Content->AddChildToVerticalBox(Text_Progress);
        Theme.AddDivider(WidgetTree, Content);
        Content->AddChildToVerticalBox(Text_Party)->SetPadding(FMargin(0.0f, 8.0f));
        Content->AddChildToVerticalBox(NodeList);
        Content->AddChildToVerticalBox(Text_FlowMessage)->SetPadding(FMargin(0.0f, 16.0f, 0.0f, 0.0f));
    }

    // Preserve custom map roots while always providing an overlay for required difficulty choices.
    // 필수 난이도 선택을 위한 오버레이를 항상 제공하면서 사용자 지도 루트를 보존합니다.
    if (!Root)
    {
        UWidget* PreviousRoot = WidgetTree->RootWidget;
        Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RunMapPresentationRoot"));
        WidgetTree->RootWidget = Root;
        if (PreviousRoot)
        {
            Root->AddChildToOverlay(PreviousRoot);
            MapPanel = PreviousRoot;
        }
    }

    // Keep every node reachable while retaining the known scaffold's list binding and slot layout.
    // 알려진 생성 구조의 목록 바인딩과 슬롯 배치를 유지하면서 모든 노드를 스크롤로 확인할 수 있게 합니다.
    if (Root && Content && Content->GetParent() == Root && NodeList->GetParent() == Content)
    {
        const int32 NodeIndex = Content->GetChildIndex(NodeList);
        UVerticalBoxSlot* NodeSlot = CastChecked<UVerticalBoxSlot>(NodeList->Slot);
        USizeBox* NodeListSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RunMapNodeListSize"));
        NodeListSize->SetMaxDesiredHeight(300.0f);
        UScrollBox* NodeScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RunMapNodeScroll"));
        NodeScroll->SetAllowOverscroll(false);
        NodeScroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
        NodeList->RemoveFromParent();
        Content->InsertChildAt(NodeIndex, NodeListSize, NodeSlot);
        NodeListSize->SetContent(NodeScroll);
        NodeScroll->AddChild(NodeList);
    }

    if (Root && Background && Background->GetParent() == Root)
    {
        WorldBackdrop = Background;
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
        UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RunMapPanel"));
        MapPanel = Panel;
        Theme.StylePanel(Panel);
        Panel->SetPadding(FMargin(32.0f));
        UOverlaySlot* ContentSlot = Root->AddChildToOverlay(Panel);
        ContentSlot->SetHorizontalAlignment(HAlign_Center);
        ContentSlot->SetVerticalAlignment(VAlign_Center);
        ContentSlot->SetPadding(FMargin(24.0f));
        USizeBox* ContentSize = WidgetTree->ConstructWidget<USizeBox>();
        ContentSize->SetMinDesiredWidth(580.0f);
        ContentSize->SetMaxDesiredWidth(680.0f);
        Panel->SetContent(ContentSize);
        ContentSize->SetContent(Content);
        Text_FlowMessage->SetAutoWrapText(true);
        Text_FlowMessage->SetWrapTextAt(580.0f);
    }
    if (!MapPanel)
    {
        UWidget* LegacyContent = NodeList;
        while (LegacyContent && LegacyContent->GetParent() && LegacyContent->GetParent() != Root) LegacyContent = LegacyContent->GetParent();
        if (LegacyContent && LegacyContent->GetParent() == Root) MapPanel = LegacyContent;
    }

    if (Root)
    {
        // Keep the three choices in direction order while allowing narrow screens to scroll instead of clipping.
        // 세 선택의 방향 순서를 유지하고 좁은 화면에서는 잘리지 않고 스크롤로 접근할 수 있게 합니다.
        PveDifficultyPanel = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PveDifficultyPanel"));
        PveDifficultyPanel->SetMaxDesiredHeight(520.f);
        PveDifficultyPanel->SetVisibility(ESlateVisibility::Collapsed);
        UOverlaySlot* DifficultySlot = Root->AddChildToOverlay(PveDifficultyPanel);
        DifficultySlot->SetHorizontalAlignment(HAlign_Fill);
        DifficultySlot->SetVerticalAlignment(VAlign_Bottom);
        DifficultySlot->SetPadding(FMargin(24.f));
        UBorder* DifficultyBorder = WidgetTree->ConstructWidget<UBorder>();
        Theme.StylePanel(DifficultyBorder);
        DifficultyBorder->SetPadding(FMargin(16.f, 12.f));
        PveDifficultyPanel->SetContent(DifficultyBorder);
        UScrollBox* DifficultyScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("PveDifficultyScroll"));
        DifficultyScroll->SetAllowOverscroll(false);
        DifficultyScroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
        DifficultyBorder->SetContent(DifficultyScroll);
        UVerticalBox* DifficultyContent = WidgetTree->ConstructWidget<UVerticalBox>();
        DifficultyScroll->AddChild(DifficultyContent);
        PveDifficultyTitle = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_PveDifficultyTitle"));
        PveDifficultyTitle->SetJustification(ETextJustify::Center);
        PveDifficultyTitle->SetAutoWrapText(true);
        DifficultyContent->AddChildToVerticalBox(PveDifficultyTitle)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
        UScrollBox* ChoiceScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("PveDifficultyChoiceScroll"));
        ChoiceScroll->SetOrientation(Orient_Horizontal);
        ChoiceScroll->SetAllowOverscroll(false);
        ChoiceScroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
        DifficultyContent->AddChildToVerticalBox(ChoiceScroll);
        UHorizontalBox* Choices = WidgetTree->ConstructWidget<UHorizontalBox>();
        CastChecked<UScrollBoxSlot>(ChoiceScroll->AddChild(Choices))->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        for (int32 Index = 0; Index < 3; ++Index)
        {
            USizeBox* CardSize = WidgetTree->ConstructWidget<USizeBox>();
            CardSize->SetMinDesiredWidth(320.f);
            CardSize->SetMinDesiredHeight(196.f);
            UHorizontalBoxSlot* CardSlot = Choices->AddChildToHorizontalBox(CardSize);
            CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            CardSlot->SetPadding(FMargin(6.f, 0.f));
            UGameplayActionButton* Button = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), FName(*FString::Printf(TEXT("Button_PveDifficulty_%d"), Index)));
            Button->OnActionRequested.AddUObject(this, &URunMapWidget::HandlePveDifficultySelected);
            CardSize->SetContent(Button);
            PveDifficultyButtons.Add(Button);
            FRunPveDifficultyCardWidgets& Card = PveDifficultyCards.AddDefaulted_GetRef();
            Card.Content = WidgetTree->ConstructWidget<UVerticalBox>();
            Card.Content->SetVisibility(ESlateVisibility::HitTestInvisible);
            const auto AddCardText = [this, &Theme, &Card](int32 FontSize, float BottomPadding)
            {
                UTextBlock* Text = WidgetTree->ConstructWidget<UProjectATextBlock>();
                // Wrap at the card's actual width so longer translations use the whole card.
                // 더 긴 번역문도 카드 전체를 쓰도록 실제 카드 폭에서 줄바꿈합니다.
                Text->SetAutoWrapText(true);
                Text->SetJustification(ETextJustify::Left);
                Theme.StyleText(Text, false, FontSize);
                Card.Content->AddChildToVerticalBox(Text)->SetPadding(FMargin(0.f, 0.f, 0.f, BottomPadding));
                return Text;
            };
            Card.Heading = AddCardText(22, 12.f);
            Card.Monsters = WidgetTree->ConstructWidget<UHorizontalBox>();
            Card.Content->AddChildToVerticalBox(Card.Monsters)->SetHorizontalAlignment(HAlign_Center);
            Card.Drops = AddCardText(14, 0.f);
            CastChecked<UVerticalBoxSlot>(Card.Drops->Slot)->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
        }
        PveRewardHint = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_PveRewardHint"));
        PveRewardHint->SetJustification(ETextJustify::Center);
        PveRewardHint->SetAutoWrapText(true);
        DifficultyContent->AddChildToVerticalBox(PveRewardHint)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
        PveDifficultyMessage = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_PveDifficultyMessage"));
        PveDifficultyMessage->SetJustification(ETextJustify::Center);
        PveDifficultyMessage->SetAutoWrapText(true);
        DifficultyContent->AddChildToVerticalBox(PveDifficultyMessage)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
        Theme.StyleText(PveRewardHint, false, 16);
        ReturnToTownButton = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), TEXT("Button_ReturnToTown"));
        ReturnToTownButton->Configure(TEXT("ReturnToTown"), NSLOCTEXT("RunMap", "ReturnToTown", "마을로 돌아가기"));
        ReturnToTownButton->OnActionRequested.AddUObject(this, &URunMapWidget::HandleReturnToTown);
        USizeBox* ReturnSize = WidgetTree->ConstructWidget<USizeBox>();
        ReturnSize->SetMinDesiredWidth(260.f);
        ReturnSize->SetContent(ReturnToTownButton);
        UVerticalBoxSlot* ReturnSlot = DifficultyContent->AddChildToVerticalBox(ReturnSize);
        ReturnSlot->SetHorizontalAlignment(HAlign_Center);
        ReturnSlot->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
    }
    Theme.ApplyControls(WidgetTree);
    Theme.StyleText(Text_Progress, true, 28);
    Theme.StyleText(PveDifficultyTitle, true, 22);
    Theme.StyleText(PveDifficultyMessage, false, 16);
}

void URunMapWidget::RefreshRunMapView(const FGameplayViewState& View, bool bAllowRunCommands, bool bWorldPresentation)
{
    bRunCommandsAllowed = bAllowRunCommands;
    const int32 NextNodeIndex = View.CompletedNodes.Num();
    const bool bSnapshotPreview = View.bSnapshotPreview && View.Phase == ERunPhase::Map && View.Nodes.IsValidIndex(NextNodeIndex);
    const bool bSeries = View.PveDifficultyOffers.Num() == 1 && View.PveDifficultyOffers[0].GladiatorRound > 0;
    const bool bTrial = View.PveDifficultyOffers.Num() == 1 && !View.PveDifficultyOffers[0].TrialHeading.IsEmpty();
    const bool bPveChoice = View.Phase == ERunPhase::Map && (bSeries || bTrial || View.PveDifficultyOffers.Num() == 3)
        && View.Nodes.IsValidIndex(NextNodeIndex) && View.AvailableNodes.Contains(View.Nodes[NextNodeIndex].NodeId);
    PveNodeId = bPveChoice ? View.Nodes[NextNodeIndex].NodeId : NAME_None;
    PveDifficultyTags.Reset();
    if (WorldBackdrop)
    {
        WorldBackdrop->SetVisibility(bPveChoice && bWorldPresentation ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
        WorldBackdrop->SetRenderOpacity(bWorldPresentation ? 0.65f : 1.f);
    }
    // Town Runs advance through the town gate, so the legacy node route panel never appears between battles.
    // 마을 Run은 마을 출구로 진행하므로 전투 사이에 기존 노드 진행 지도 패널을 띄우지 않습니다.
    const bool bHideRoutePanel = bPveChoice || bSnapshotPreview
        || View.EncounterProgress.IsTownVisit();
    if (MapPanel) MapPanel->SetVisibility(bHideRoutePanel ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    if (!bSnapshotPreview && SnapshotPanel) SnapshotPanel->ClearPreview();
    if (PveDifficultyPanel)
    {
        PveDifficultyPanel->SetVisibility(bPveChoice ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        CastChecked<UOverlaySlot>(PveDifficultyPanel->Slot)->SetVerticalAlignment(bWorldPresentation ? VAlign_Bottom : VAlign_Center);
    }
    for (int32 Index = 0; Index < PveDifficultyButtons.Num(); ++Index)
    {
        UGameplayActionButton* Button = PveDifficultyButtons[Index];
        const bool bVisibleChoice = bPveChoice && View.PveDifficultyOffers.IsValidIndex(Index);
        if (UPanelWidget* Box = Button->GetParent()) Box->SetVisibility(bVisibleChoice ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        Button->SetIsEnabled(bVisibleChoice && bRunCommandsAllowed);
        if (!bVisibleChoice) continue;
        const FRunPveDifficultyOffer& Offer = View.PveDifficultyOffers[Index];
        PveDifficultyTags.Add(Offer.DifficultyTag);
        const FText Difficulty = ProjectALocalization::Content(TEXT("Difficulty.") + Offer.DifficultyTag.ToString() + TEXT(".Name"), Offer.DisplayName);
        FText Heading = FText::Format(FText::FromString(TEXT("난이도 {0}\n{1} · 총 {2}마리")), Difficulty, PveFormationName(Offer.Formation), Offer.EnemyRoster.Num());
        if (bSeries) Heading = FText::Format(FText::FromString(TEXT("{0}경기 · 난이도 {1}\n승리 시 각자 {2}~{3}G")), Offer.GladiatorRound, Difficulty, Offer.GoldMin, Offer.GoldMax);
        if (bTrial) Heading = Offer.TrialHeading;
        // Keep one portrait per species in order of first appearance, counting every monster in this offer.
        // 이 카드에 등장하는 몬스터를 모두 세고 처음 등장한 순서대로 종마다 초상화를 하나씩 보입니다.
        TMap<FName, int32> KindCounts;
        TArray<FName> KindIds;
        TArray<FText> KindNames;
        for (const FRunMonsterDefinition& Monster : Offer.EnemyRoster)
        {
            if (++KindCounts.FindOrAdd(Monster.MonsterId) > 1) continue;
            KindIds.Add(Monster.MonsterId);
            KindNames.Add(ProjectALocalization::AssetName(Monster.UnitClass, Monster.DisplayName));
        }
        FRunPveDifficultyCardWidgets& Card = PveDifficultyCards[Index];
        if (Card.ConfiguredTag != Offer.DifficultyTag)
        {
            // Preserve the button's authoritative tag request while keeping its structured content across refreshes.
            // 새로 고침 사이에 구조화된 내용을 유지하면서 버튼의 권위 요청용 태그를 보존합니다.
            Button->Configure(Offer.DifficultyTag.GetTagName(), Heading);
            Button->SetContent(Card.Content);
            UButtonSlot* CardSlot = CastChecked<UButtonSlot>(Card.Content->Slot);
            CardSlot->SetPadding(FMargin(20.f, 14.f));
            CardSlot->SetHorizontalAlignment(HAlign_Fill);
            CardSlot->SetVerticalAlignment(VAlign_Top);
            Card.ConfiguredTag = Offer.DifficultyTag;
        }
        const FLinearColor Colors[] = {FLinearColor(0.6f, 0.95f, 0.65f), FLinearColor(1.f, 0.9f, 0.65f), FLinearColor(1.f, 0.6f, 0.55f)};
        Card.Heading->SetText(Heading);
        Card.Heading->SetColorAndOpacity(Colors[Index]);
        if (Card.ConfiguredMonsters != KindIds)
        {
            // Rebuild the portrait row only when the offered monsters change.
            // 제안된 몬스터가 바뀔 때만 초상화 줄을 다시 만듭니다.
            Card.ConfiguredMonsters = KindIds;
            Card.Monsters->ClearChildren();
            Card.MonsterNames.Reset();
            const UDemonicUITheme& Theme = UDemonicUITheme::Get();
            for (int32 KindIndex = 0; KindIndex < KindIds.Num(); ++KindIndex)
            {
                UVerticalBox* Entry = WidgetTree->ConstructWidget<UVerticalBox>();
                UHorizontalBoxSlot* EntrySlot = Card.Monsters->AddChildToHorizontalBox(Entry);
                EntrySlot->SetPadding(FMargin(8.f, 0.f));
                EntrySlot->SetVerticalAlignment(VAlign_Top);
                UImage* Portrait = WidgetTree->ConstructWidget<UImage>();
                Theme.RequestMonsterPortrait(Portrait, KindIds[KindIndex], 112.f);
                Entry->AddChildToVerticalBox(Portrait)->SetHorizontalAlignment(HAlign_Center);
                UTextBlock* Name = WidgetTree->ConstructWidget<UProjectATextBlock>();
                Card.MonsterNames.Add(Name);
                Name->SetJustification(ETextJustify::Center);
                Theme.StyleText(Name, false, 18);
                UVerticalBoxSlot* NameSlot = Entry->AddChildToVerticalBox(Name);
                NameSlot->SetHorizontalAlignment(HAlign_Center);
                NameSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
            }
        }
        for (int32 KindIndex = 0; KindIndex < KindIds.Num(); ++KindIndex)
        {
            KindNames[KindIndex] = FText::Format(FText::FromString(TEXT("{0} ×{1}")), KindNames[KindIndex], KindCounts.FindChecked(KindIds[KindIndex]));
            Card.MonsterNames[KindIndex]->SetText(KindNames[KindIndex]);
        }
        FText Drops = PveDropText(Offer);
        const FText Statuses = PveStatusText(Offer);
        if (!Statuses.IsEmpty()) Drops = Drops.IsEmpty() ? Statuses : FText::Format(FText::FromString(TEXT("{0}\n{1}")), Statuses, Drops);
        Card.Drops->SetText(Drops);
        Card.Drops->SetVisibility(Drops.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
        const FText Names = FText::Join(FText::FromString(TEXT(", ")), KindNames);
        Button->SetToolTipText(FText::Format(NSLOCTEXT("RunMap", "QuestTooltip", "{0} · {1}\n이 카드를 선택하면 전투를 시작합니다."), Heading, Names));
    }
    if (ReturnToTownButton)
    {
        ReturnToTownButton->SetVisibility(bPveChoice && View.bCanReturnToTown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        ReturnToTownButton->SetIsEnabled(bPveChoice && View.bCanReturnToTown && bRunCommandsAllowed);
    }
    if (bPveChoice)
    {
        const bool bLoot = View.PveDifficultyOffers.ContainsByPredicate([](const FRunPveDifficultyOffer& Offer) { return !Offer.Drops.IsEmpty(); });
        PveRewardHint->SetText(FText::FromString(bLoot ? TEXT("승리 보상: 처치한 몬스터의 전리품 + 랜덤 골드") : TEXT("승리 보상: 아이템 3개 중 1개 + 랜덤 골드")));
        const FRunNodeDefinition& Node = View.Nodes[NextNodeIndex];
        const FText NodeName = ProjectALocalization::Content(TEXT("Node.") + Node.NodeId.ToString() + TEXT(".Name"), Node.DisplayName);
        PveDifficultyTitle->SetText(FText::Format(FText::FromString(TEXT("{0} · 퀘스트 게시판 · 진행 {1} / {2} 완료")), NodeName, View.TargetCompletedSteps, View.GetTargetTotalSteps()));
        if (bSeries)
        {
            const FRunPveDifficultyOffer& Offer = View.PveDifficultyOffers[0];
            const FText Title = FText::Format(FText::FromString(TEXT("검투사 연전 · {0}승 · 직전 상금 +{1}G")), Offer.GladiatorRound - 1, Offer.LastGladiatorGold);
            PveDifficultyTitle->SetText(Offer.GladiatorRound == 1 ? FText::FromString(TEXT("검투사 연전 · 첫 경기")) : Title);
            PveRewardHint->SetText(FText::FromString(TEXT("이어서 싸우면 체력이 유지됩니다. 마을로 돌아가면 전원이 회복되고, 성문을 지나면 연전이 끝납니다.")));
        }
        if (bTrial)
        {
            PveDifficultyTitle->SetText(View.PveDifficultyOffers[0].DisplayName);
            PveRewardHint->SetText(FText::FromString(TEXT("전투가 끝나면 전원이 회복되고 원래 퀘스트를 다시 선택할 수 있습니다.")));
        }
        // Losing the last life ends the Run instead of reviving the party.
        // 마지막 목숨을 잃으면 파티가 부활하지 않고 Run이 끝납니다.
        const FText WipeNotice = View.LivesRemaining > 1 ? NSLOCTEXT("RunMap", "WipeSpendsLife", "전멸하면 목숨 1개를 잃습니다.") : FText::FromString(TEXT("마지막 목숨이라 전멸하면 Run이 끝납니다."));
        const bool bVote = View.bPersonalTown && View.EncounterProgress.IsTownVisit();
        const FText HostMessage = bVote ? FText::Format(FText::FromString(TEXT("토벌 퀘스트에 투표하세요. 모두 투표하면 가장 많이 고른 퀘스트로 출발합니다. {0}")), WipeNotice)
            : bRunCommandsAllowed
            ? FText::Format(FText::FromString(TEXT("토벌 퀘스트를 하나 고르면 전투가 시작됩니다. {0}")), WipeNotice)
            : FText::FromString(TEXT("호스트가 토벌 퀘스트를 고르고 있습니다."));
        // The panel fits one message line, so the tally replaces the longer voting guide.
        // 패널에는 안내가 한 줄만 들어가므로 투표 현황이 있으면 긴 투표 안내 대신 표시합니다.
        if (bTrial) PveDifficultyMessage->SetText(FText::FromString(TEXT("패배해도 목숨이 줄지 않습니다.")));
        else if (bVote && !View.FlowMessage.IsEmpty()) PveDifficultyMessage->SetText(FText::Format(FText::FromString(TEXT("{0} · 모두 투표하면 출발합니다.")), View.FlowMessage));
        else PveDifficultyMessage->SetText(View.FlowMessage.IsEmpty() ? HostMessage : FText::Format(FText::FromString(TEXT("{0}\n{1}")), HostMessage, View.FlowMessage));
    }
    if (!NodeList) return;
    NodeList->ClearChildren();
    Text_FlowMessage->SetText(View.FlowMessage);
    if (bSnapshotPreview)
    {
        if (!SnapshotPanel)
        {
            const TCHAR* Path = TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_SnapshotPreview.WBP_SnapshotPreview_C");
            UClass* PanelClass = LoadClass<USnapshotPreviewWidget>(nullptr, Path);
            UOverlay* Root = Cast<UOverlay>(WidgetTree->RootWidget);
            if (Root && PanelClass) SnapshotPanel = CreateWidget<USnapshotPreviewWidget>(this, PanelClass);
            if (!SnapshotPanel)
            {
                UE_LOG(LogTemp, Warning, TEXT("PvP 미리보기 화면을 불러올 수 없습니다. %s"), Path);
                return;
            }
            UOverlaySlot* SlotInMap = Root->AddChildToOverlay(SnapshotPanel);
            SlotInMap->SetHorizontalAlignment(HAlign_Fill);
            SlotInMap->SetVerticalAlignment(VAlign_Fill);
            SnapshotPanel->OnStartRequested.BindUObject(this, &URunMapWidget::HandleNodeSelected);
        }
        SnapshotPanel->Refresh(View, bRunCommandsAllowed);
        return;
    }
    if (MapPanel && bHideRoutePanel) return;
    Text_Progress->SetText(FText::Format(NSLOCTEXT("RunMap", "Progress", "진행 지도  {0} / {1}"), View.CompletedNodes.Num(), View.Nodes.Num()));
    FString PartyText;

    for (const FRunPartyMember& Member : View.PartyMembers)
    {
        if (Member.bCreated)
        {
            PartyText += FString::Printf(TEXT("[%d] %s (%s)\n"), Member.SlotIndex + 1, *Member.CharacterName.ToString(), *Member.ClassId.ToString());
        }
    }

    Text_Party->SetText(FText::FromString(PartyText));

    for (const FRunNodeDefinition& Node : View.Nodes)
    {
        UGameplayActionButton* Button = WidgetTree->ConstructWidget<UGameplayActionButton>();
        FText Label = ProjectALocalization::Content(TEXT("Node.") + Node.NodeId.ToString() + TEXT(".Name"), Node.DisplayName);

        if (View.CompletedNodes.Contains(Node.NodeId))
        {
            Label = FText::Format(NSLOCTEXT("RunMap", "CompletedNode", "{0} - 완료"), Label);
        }

        Button->Configure(Node.NodeId, Label);
        Button->SetIsEnabled(!bPveChoice && bRunCommandsAllowed && View.AvailableNodes.Contains(Node.NodeId));
        Button->OnActionRequested.AddUObject(this, &URunMapWidget::HandleNodeSelected);
        NodeList->AddChildToVerticalBox(Button)->SetPadding(FMargin(0.0f, 4.0f));
    }

    if (View.Phase == ERunPhase::Complete)
    {
        Text_FlowMessage->SetText(NSLOCTEXT("RunMap", "TextC2BDB6BA", "모든 전투를 완료했습니다."));
    }
    else if (View.Phase == ERunPhase::None)
    {
        Text_FlowMessage->SetText(NSLOCTEXT("RunMap", "TextE331F0FD", "메인 메뉴에서 파티를 만들고 새 게임을 시작해 주세요."));
    }
}

void URunMapWidget::HandleNodeSelected(FName NodeId)
{
    if (!bRunCommandsAllowed || !PveNodeId.IsNone())
    {
        return;
    }
    if (AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(GetOwningPlayer()))
    {
        Controller->RequestStartNode(NodeId);
    }
}

void URunMapWidget::HandleReturnToTown(FName)
{
    if (!bRunCommandsAllowed || PveNodeId.IsNone()) return;
    if (AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(GetOwningPlayer())) Controller->RequestReturnToTown();
}

void URunMapWidget::HandlePveDifficultySelected(FName DifficultyName)
{
    if (!bRunCommandsAllowed || PveNodeId.IsNone()) return;
    const FGameplayTag* Difficulty = PveDifficultyTags.FindByPredicate([DifficultyName](FGameplayTag Tag) { return Tag.GetTagName() == DifficultyName; });
    if (!Difficulty) return;
    if (AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(GetOwningPlayer()))
    {
        Controller->RequestStartNode(PveNodeId, *Difficulty);
    }
}
