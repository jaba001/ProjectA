#include "UI/MainMenu/EncyclopediaWidget.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "UI/Theme/ProjectATextFit.h"
#include "AssetRegistry/AssetRegistryModule.h"

#include "Blueprint/WidgetTree.h"
#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Controller/MainMenuPlayerController.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Modules/ModuleManager.h"
#include "UI/MainMenu/MainMenuRootWidget.h"
#include "UI/Theme/DemonicUITheme.h"

void UEncyclopediaChoiceButton::BindSelection()
{
    OnClicked.AddUniqueDynamic(this, &UEncyclopediaChoiceButton::HandleClicked);
}

void UEncyclopediaChoiceButton::HandleClicked()
{
    Selected.ExecuteIfBound();
}

UEncyclopediaWidget::UEncyclopediaWidget()
{
    bIsBackHandler = true;
    bAutoRestoreFocus = true;
}

TOptional<FUIInputConfig> UEncyclopediaWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

UTextBlock* UEncyclopediaWidget::MakeText(const FText& Text, int32 FontSize, bool bHeading)
{
    UTextBlock* Label = WidgetTree->ConstructWidget<UProjectATextBlock>();
    Label->SetText(Text);
    Label->SetAutoWrapText(true);
    UDemonicUITheme::Get().StyleText(Label, bHeading, FontSize);
    return Label;
}

UEncyclopediaChoiceButton* UEncyclopediaWidget::MakeButton(const FText& Text, bool bTab)
{
    UEncyclopediaChoiceButton* Button = WidgetTree->ConstructWidget<UEncyclopediaChoiceButton>();
    // Tabs wrap at spaces into at most two short lines; a single long word shrinks instead of splitting.
    // 탭은 띄어쓰기에서 짧게 줄바꿈하고 긴 한 단어는 쪼개지 않고 축소합니다.
    UTextBlock* Label = MakeText(Text, bTab ? 17 : 18);
    Label->SetJustification(bTab ? ETextJustify::Center : ETextJustify::Left);
    UWidget* Content = Label;
    if (bTab && !Text.ToString().Contains(TEXT(" "))) Content = ProjectATextFit::ShrinkToFit(*WidgetTree, Label);
    UButtonSlot* ButtonSlot = CastChecked<UButtonSlot>(Button->AddChild(Content));
    ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
    ButtonSlot->SetPadding(bTab ? FMargin(6.0f, 8.0f) : FMargin(12.0f, 10.0f));
    Button->BindSelection();
    UDemonicUITheme::Get().StyleButton(Button);
    return Button;
}

void UEncyclopediaWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
    WidgetTree->RootWidget = Root;
    UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleMenuBackdrop(WidgetTree, Background);
    UOverlaySlot* BackgroundSlot = Root->AddChildToOverlay(Background);
    BackgroundSlot->SetHorizontalAlignment(HAlign_Fill);
    BackgroundSlot->SetVerticalAlignment(VAlign_Fill);
    // A near full-screen 16:9 layout scales with the viewport so long item details stay readable.
    // 화면 거의 전체를 쓰는 16:9 배치를 뷰포트에 맞춰 확대·축소해 긴 아이템 설명도 읽기 쉽게 합니다.
    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(1760.0f);
    Size->SetHeightOverride(990.0f);
    UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
    Fit->SetStretch(EStretch::ScaleToFit);
    Fit->SetStretchDirection(EStretchDirection::Both);
    Fit->SetContent(Size);
    UOverlaySlot* FitSlot = Root->AddChildToOverlay(Fit);
    FitSlot->SetHorizontalAlignment(HAlign_Fill);
    FitSlot->SetVerticalAlignment(VAlign_Fill);
    FitSlot->SetPadding(FMargin(16.0f));
    UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
    Theme.StylePanel(Frame);
    Frame->SetPadding(FMargin(28.0f, 24.0f));
    Size->SetContent(Frame);
    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
    Frame->SetContent(Content);
    // Header: title and scope on the left, the back button on the right.
    // 머리글: 왼쪽에 제목과 안내, 오른쪽에 돌아가기 버튼을 둡니다.
    UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
    Content->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
    UVerticalBox* HeaderText = WidgetTree->ConstructWidget<UVerticalBox>();
    UHorizontalBoxSlot* HeaderTextSlot = Header->AddChildToHorizontalBox(HeaderText);
    HeaderTextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    HeaderTextSlot->SetVerticalAlignment(VAlign_Center);
    HeaderText->AddChildToVerticalBox(MakeText(NSLOCTEXT("Encyclopedia", "Title", "사전"), 34, true));
    const FText Scope = FText::FromString(TEXT("새 여정의 기본 규칙입니다. 저장된 여정이나 전투 상황에 따라 수치가 달라질 수 있습니다."));
    HeaderText->AddChildToVerticalBox(MakeText(Scope, 16))->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
    Back = MakeButton(NSLOCTEXT("Encyclopedia", "Back", "메인메뉴로 돌아가기"));
    CastChecked<UTextBlock>(Back->GetContent())->SetAutoWrapText(false);
    Back->Selected.BindUObject(this, &UEncyclopediaWidget::HandleBack);
    UHorizontalBoxSlot* BackSlot = Header->AddChildToHorizontalBox(Back);
    BackSlot->SetVerticalAlignment(VAlign_Center);
    BackSlot->SetPadding(FMargin(16.0f, 0.0f, 0.0f, 0.0f));
    UHorizontalBox* TabBar = WidgetTree->ConstructWidget<UHorizontalBox>();
    Content->AddChildToVerticalBox(TabBar)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
    for (int32 Index = 0; Index < static_cast<int32>(EEncyclopediaCategory::Count); ++Index)
    {
        UEncyclopediaChoiceButton* Tab = MakeButton(EncyclopediaCatalog::CategoryName(static_cast<EEncyclopediaCategory>(Index)), true);
        Tab->Selected.BindUObject(this, &UEncyclopediaWidget::SelectCategory, Index);
        UHorizontalBoxSlot* TabSlot = TabBar->AddChildToHorizontalBox(Tab);
        TabSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        TabSlot->SetPadding(FMargin(3.0f, 0.0f));
        Tabs.Add(Tab);
    }
    // Subcategory chips wrap onto extra lines instead of hiding behind a horizontal scroll.
    // 하위 분류 버튼은 가로 스크롤 뒤에 숨지 않고 다음 줄로 넘어갑니다.
    SubcategoryScroll = WidgetTree->ConstructWidget<UScrollBox>();
    SubcategoryScroll->SetOrientation(Orient_Vertical);
    SubcategoryScroll->SetNavigationDestination(EDescendantScrollDestination::IntoView);
    Content->AddChildToVerticalBox(SubcategoryScroll)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
    SubcategoryBar = WidgetTree->ConstructWidget<UWrapBox>();
    SubcategoryBar->SetInnerSlotPadding(FVector2D(6.0f, 6.0f));
    SubcategoryScroll->AddChild(SubcategoryBar);
    UHorizontalBox* SearchRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    Content->AddChildToVerticalBox(SearchRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
    Search = WidgetTree->ConstructWidget<UEditableTextBox>();
    Search->SetHintText(FText::FromString(TEXT("이름 또는 설명 검색")));
    Search->OnTextChanged.AddUniqueDynamic(this, &UEncyclopediaWidget::HandleSearchChanged);
    USizeBox* SearchSize = WidgetTree->ConstructWidget<USizeBox>();
    SearchSize->SetWidthOverride(520.0f);
    SearchSize->SetContent(Search);
    SearchRow->AddChildToHorizontalBox(SearchSize)->SetVerticalAlignment(VAlign_Center);
    Count = MakeText(FText::GetEmpty(), 16);
    UHorizontalBoxSlot* CountSlot = SearchRow->AddChildToHorizontalBox(Count);
    CountSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    CountSlot->SetVerticalAlignment(VAlign_Center);
    CountSlot->SetPadding(FMargin(16.0f, 0.0f, 0.0f, 0.0f));
    UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
    Content->AddChildToVerticalBox(Columns)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    USizeBox* ListSize = WidgetTree->ConstructWidget<USizeBox>();
    ListSize->SetWidthOverride(420.0f);
    Columns->AddChildToHorizontalBox(ListSize)->SetPadding(FMargin(0.0f, 0.0f, 20.0f, 0.0f));
    List = WidgetTree->ConstructWidget<UScrollBox>();
    List->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
    List->SetNavigationDestination(EDescendantScrollDestination::IntoView);
    List->SetAlwaysShowScrollbar(true);
    ListSize->SetContent(List);
    UBorder* DetailFrame = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleInset(DetailFrame);
    DetailFrame->SetPadding(FMargin(36.0f, 28.0f));
    Columns->AddChildToHorizontalBox(DetailFrame)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Details = WidgetTree->ConstructWidget<UScrollBox>();
    Details->SetAlwaysShowScrollbar(true);
    DetailFrame->SetContent(Details);
    UVerticalBox* DetailContent = WidgetTree->ConstructWidget<UVerticalBox>();
    Details->AddChild(DetailContent);
    DetailTitle = MakeText(FText::GetEmpty(), 32, true);
    DetailContent->AddChildToVerticalBox(DetailTitle)->SetPadding(FMargin(0.0f, 0.0f, 24.0f, 20.0f));
    DetailBody = MakeText(FText::GetEmpty(), 21);
    // Keep the line height a multiple of 0.25: the engine's wrapped-line check compares float sums exactly, and 1.2 made long paragraphs fail it by a rounding error.
    // 줄 높이는 0.25의 배수로 둡니다. 엔진의 줄바꿈 검사가 float 합을 정확히 비교하므로 1.2에서는 긴 문단이 반올림 오차로 ensure에 걸렸습니다.
    DetailBody->SetLineHeightPercentage(1.25f);
    DetailContent->AddChildToVerticalBox(DetailBody)->SetPadding(FMargin(0.0f, 0.0f, 24.0f, 0.0f));
    Theme.ApplyControls(WidgetTree);
    SelectCategory(static_cast<int32>(ActiveCategory));
}

void UEncyclopediaWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    BeginLoad();
}

void UEncyclopediaWidget::BeginLoad()
{
    StopLoad();
    bLoading = true;
    bLoadedRuleDependencies = false;
    Entries.Reset();
    RebuildSubcategories();
    RefreshEntries();
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    if (Registry.IsLoadingAssets()) RegistryLoadedHandle = Registry.OnFilesLoaded().AddUObject(this, &UEncyclopediaWidget::LoadDefinitions);
    else LoadDefinitions();
}

void UEncyclopediaWidget::LoadDefinitions()
{
    if (!bLoading || !IsActivated()) return;
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    if (RegistryLoadedHandle.IsValid()) Registry.OnFilesLoaded().Remove(RegistryLoadedHandle);
    RegistryLoadedHandle.Reset();
    EncyclopediaCatalog::GetSkillPaths(SkillPaths);
    URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    Party = Run ? Run->PartyDefinition : nullptr;
    TArray<FSoftObjectPath> Paths = SkillPaths;
    Paths.AddUnique(Party ? FSoftObjectPath(Party) : EncyclopediaCatalog::DefaultPartyPath());
    // Keep the menu responsive while definition packages load, without spawning units or abilities.
    // 유닛이나 어빌리티를 생성하지 않고 정의 패키지를 불러오는 동안 메뉴 응답을 유지합니다.
    LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateUObject(this, &UEncyclopediaWidget::FinishLoad));
    if (!LoadHandle) FinishLoad();
}

void UEncyclopediaWidget::FinishLoad()
{
    if (!bLoading || !IsActivated()) return;
    if (!Party) Party = Cast<UPartyDefinitionDataAsset>(EncyclopediaCatalog::DefaultPartyPath().ResolveObject());
    if (!bLoadedRuleDependencies)
    {
        bLoadedRuleDependencies = true;
        TArray<FSoftObjectPath> Paths = SkillPaths;
        const URunWeaponSkillRulesDataAsset* Rules = URunWeaponSkillRulesDataAsset::ResolveForParty(Party);
        bool bNeedsLoad = false;
        for (const FRunWeaponSkillCandidate& Candidate : Rules->Rules.Candidates)
        {
            if (!Candidate.Skill.IsValid()) continue;
            bNeedsLoad |= !Candidate.Skill.ResolveObject();
            Paths.AddUnique(Candidate.Skill);
            SkillPaths.AddUnique(Candidate.Skill);
        }
        if (bNeedsLoad)
        {
            // Retain the first batch while custom rule dependencies load and replace it with a complete handle.
            // 사용자 규칙 의존성을 읽는 동안 첫 묶음을 유지하고 전체 경로를 보존하는 핸들로 교체합니다.
            const TSharedPtr<FStreamableHandle> PreviousHandle = LoadHandle;
            if (Party) Paths.AddUnique(FSoftObjectPath(Party));
            LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateUObject(this, &UEncyclopediaWidget::FinishLoad));
            if (LoadHandle) return;
        }
    }
    EncyclopediaCatalog::Build(Party, SkillPaths, Entries);
    bLoading = false;
    RebuildSubcategories();
    RefreshEntries();
}

void UEncyclopediaWidget::StopLoad()
{
    bLoading = false;
    if (RegistryLoadedHandle.IsValid())
    {
        if (FAssetRegistryModule* Module = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry"))) Module->Get().OnFilesLoaded().Remove(RegistryLoadedHandle);
        RegistryLoadedHandle.Reset();
    }
    if (LoadHandle) LoadHandle->CancelHandle();
    LoadHandle.Reset();
}

void UEncyclopediaWidget::NativeOnDeactivated()
{
    StopLoad();
    Party = nullptr;
    Super::NativeOnDeactivated();
}

void UEncyclopediaWidget::NativeDestruct()
{
    StopLoad();
    Super::NativeDestruct();
}

void UEncyclopediaWidget::SelectCategory(int32 Index)
{
    if (Index < 0 || Index >= static_cast<int32>(EEncyclopediaCategory::Count)) return;
    ActiveCategory = static_cast<EEncyclopediaCategory>(Index);
    SelectedIndex = INDEX_NONE;
    for (int32 TabIndex = 0; TabIndex < Tabs.Num(); ++TabIndex) UDemonicUITheme::Get().StyleButton(Tabs[TabIndex], TabIndex == Index);
    RebuildSubcategories();
    RefreshEntries();
}

void UEncyclopediaWidget::RebuildSubcategories()
{
    if (!SubcategoryBar || !SubcategoryScroll) return;
    SubcategoryBar->ClearChildren();
    SubcategoryButtons.Reset();
    ActiveSubcategory = 0;
    EncyclopediaCatalog::GetSubcategories(ActiveCategory, Entries, Subcategories);
    SubcategoryScroll->SetVisibility(Subcategories.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    SubcategoryScroll->ScrollToStart();
    for (int32 Index = 0; Index < Subcategories.Num(); ++Index)
    {
        UEncyclopediaChoiceButton* Button = MakeButton(Subcategories[Index].Label);
        Button->Selected.BindUObject(this, &UEncyclopediaWidget::SelectSubcategory, Index);
        SubcategoryBar->AddChildToWrapBox(Button);
        UDemonicUITheme::Get().StyleButton(Button, Index == ActiveSubcategory);
        SubcategoryButtons.Add(Button);
    }
}

void UEncyclopediaWidget::SelectSubcategory(int32 Index)
{
    if (!Subcategories.IsValidIndex(Index)) return;
    ActiveSubcategory = Index;
    SelectedIndex = INDEX_NONE;
    for (int32 ButtonIndex = 0; ButtonIndex < SubcategoryButtons.Num(); ++ButtonIndex) UDemonicUITheme::Get().StyleButton(SubcategoryButtons[ButtonIndex], ButtonIndex == Index);
    RefreshEntries();
}

void UEncyclopediaWidget::RefreshEntries()
{
    if (!List || !Search) return;
    List->ClearChildren();
    List->ScrollToStart();
    Rows.Reset();
    VisibleIndices.Reset();
    const FString Query = Search->GetText().ToString().TrimStartAndEnd();
    int32 CategoryCount = 0;
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        const FEncyclopediaEntry& Entry = Entries[Index];
        if (Entry.Category != ActiveCategory) continue;
        if (Subcategories.IsValidIndex(ActiveSubcategory) && !Subcategories[ActiveSubcategory].Query.IsEmpty() && !Subcategories[ActiveSubcategory].Query.Matches(Entry.Tags)) continue;
        ++CategoryCount;
        if (!Query.IsEmpty() && !Entry.Title.ToString().Contains(Query) && !Entry.Body.ToString().Contains(Query)) continue;
        UEncyclopediaChoiceButton* Row = MakeButton(Entry.Title);
        Row->Selected.BindUObject(this, &UEncyclopediaWidget::SelectEntry, Index);
        CastChecked<UScrollBoxSlot>(List->AddChild(Row))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
        Rows.Add(Row);
        VisibleIndices.Add(Index);
    }
    const FText Scope = Subcategories.IsValidIndex(ActiveSubcategory) ? FText::Format(NSLOCTEXT("Encyclopedia", "CategoryScope", "{0} / {1}"), EncyclopediaCatalog::CategoryName(ActiveCategory), Subcategories[ActiveSubcategory].Label) : EncyclopediaCatalog::CategoryName(ActiveCategory);
    Count->SetText(bLoading ? NSLOCTEXT("Encyclopedia", "Loading", "사전 데이터를 불러오는 중…") : FText::Format(NSLOCTEXT("Encyclopedia", "ResultCount", "{0} · {1} / {2}개 항목"), Scope, FText::AsNumber(Rows.Num()), FText::AsNumber(CategoryCount)));
    if (!VisibleIndices.IsEmpty()) SelectEntry(VisibleIndices.Contains(SelectedIndex) ? SelectedIndex : VisibleIndices[0]);
    else
    {
        SelectedIndex = INDEX_NONE;
        DetailTitle->SetText(bLoading ? NSLOCTEXT("Encyclopedia", "LoadingTitle", "잠시 기다려 주세요") : NSLOCTEXT("Encyclopedia", "NoResults", "검색 결과가 없습니다"));
        DetailBody->SetText(bLoading ? FText::GetEmpty() : NSLOCTEXT("Encyclopedia", "SearchHelp", "검색어를 줄이거나 다른 탭을 선택해 주세요."));
    }
}

void UEncyclopediaWidget::SelectEntry(int32 Index)
{
    if (!Entries.IsValidIndex(Index) || !VisibleIndices.Contains(Index)) return;
    SelectedIndex = Index;
    DetailTitle->SetText(Entries[Index].Title);
    DetailBody->SetText(Entries[Index].Body);
    Details->ScrollToStart();
    for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex) UDemonicUITheme::Get().StyleButton(Rows[RowIndex], VisibleIndices[RowIndex] == Index);
}

void UEncyclopediaWidget::HandleSearchChanged(const FText& Text)
{
    RefreshEntries();
}

UWidget* UEncyclopediaWidget::NativeGetDesiredFocusTarget() const
{
    return Tabs.IsEmpty() ? Back.Get() : Tabs[0].Get();
}

bool UEncyclopediaWidget::NativeOnHandleBackAction()
{
    HandleBack();
    return true;
}

void UEncyclopediaWidget::HandleBack()
{
    if (!IsActivated()) return;
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        if (UMainMenuRootWidget* Root = Controller->GetMainMenuRootWidget())
        {
            Root->ClearMenuStack();
            return;
        }
    }
    DeactivateWidget();
}
