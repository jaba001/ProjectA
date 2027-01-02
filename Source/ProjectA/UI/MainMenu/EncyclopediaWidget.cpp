#include "UI/MainMenu/EncyclopediaWidget.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "Components/WrapBox.h"
#include "Controller/MainMenuPlayerController.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Modules/ModuleManager.h"
#include "ProjectA.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/MainMenu/MainMenuRootWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/SkillIconSet.h"

namespace
{
    void ShowIcon(USizeBox* Box, UImage* Icon, const FEncyclopediaEntry* Entry)
    {
        // SetBrush alone does not cancel UImage streaming when a recycled row switches to an atlas or no icon.
        // 재사용 행이 시트나 빈 아이콘으로 바뀌면 브러시 교체만으로는 이전 이미지 요청이 취소되지 않습니다.
        Icon->SetBrushFromTexture(nullptr);
        Icon->SetBrush(FSlateBrush());
        Box->SetVisibility(ESlateVisibility::Collapsed);
        if (!Entry) return;
        const UDemonicUITheme& Theme = UDemonicUITheme::Get();
        if (Entry->Category == EEncyclopediaCategory::Statuses)
        {
            FSlateBrush Brush;
            if (!UProjectATextBlock::MakeStatusBrush(Entry->Title.ToString(), RunItemPresentation::IconSize, Brush)) return;
            Icon->SetBrush(Brush);
        }
        else if (Entry->SkillAsset.IsValid())
        {
            const USkillIconSet* Icons = Cast<USkillIconSet>(USkillIconSet::DefaultPath().ResolveObject());
            const FSkillIconTile* Tile = Icons ? Icons->Find(Entry->ActiveTag, Entry->SkillAsset) : nullptr;
            if (Tile && Tile->Texture)
            {
                FSlateBrush Brush;
                Brush.SetResourceObject(Tile->Texture);
                Brush.SetUVRegion(FBox2D(Tile->UVMin, Tile->UVMax));
                Brush.SetImageSize(FVector2D(RunItemPresentation::IconSize));
                Icon->SetBrush(Brush);
            }
            else
            {
                UE_LOG(LogProjectA, Warning, TEXT("백과사전 스킬 아이콘 누락 · %s"), *Entry->Title.ToString());
                const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Entry->SkillAsset.ResolveObject());
                if (!Skill || !Skill->SkillIcon) return;
                Icon->SetBrushFromTexture(Skill->SkillIcon);
            }
        }
        else if (!Entry->ItemIcon.IsNone())
        {
            RunItemPresentation::StreamCatalogIcon(Icon, Entry->ItemIcon, Entry->Tags);
        }
        else if (!Entry->MonsterId.IsNone())
        {
            if (!Theme.SetMonsterPortrait(Icon, Entry->MonsterId, RunItemPresentation::IconSize)) return;
        }
        else return;
        Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
        Box->SetVisibility(ESlateVisibility::HitTestInvisible);
    }

    FText SubtitleFor(const FEncyclopediaEntry& Entry)
    {
        return Entry.bHasVisual ? FText::FromString(Entry.Summary.ToString() + TEXT("  ·  이펙트")) : Entry.Summary;
    }

    void HighlightChoice(UPanelWidget* Panel, int32 Index)
    {
        for (int32 I = 0; I < Panel->GetChildrenCount(); ++I) CastChecked<UEncyclopediaChoice>(Panel->GetChildAt(I))->Highlight(I == Index);
    }
}

void UEncyclopediaRow::NativeOnListItemObjectSet(UObject* ListItemObject)
{
    IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);
    const UEncyclopediaListItem* Item = Cast<UEncyclopediaListItem>(ListItemObject);
    if (!Item) return;
    Label->SetText(Item->Entry.Title);
    Subtitle->SetText(SubtitleFor(Item->Entry));
    Subtitle->SetVisibility(Subtitle->GetText().IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    ShowIcon(IconBox, Icon, &Item->Entry);
    Highlight(IsListItemSelected());
}

void UEncyclopediaRow::NativeOnItemSelectionChanged(bool bSelected)
{
    IUserObjectListEntry::NativeOnItemSelectionChanged(bSelected);
    Highlight(bSelected);
}

void UEncyclopediaRow::Highlight(bool bSelected)
{
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    if (bSelected) Theme.StyleSectionHeader(Surface);
    else Theme.StyleInset(Surface);
    Theme.StyleText(Label, bSelected);
    Surface->SetRenderOpacity(bSelected || IsHovered() ? 1.f : 0.9f);
}

void UEncyclopediaChoice::Setup(const FText& Title, FSimpleDelegate OnChosen, const FEncyclopediaEntry* Link)
{
    Selected = MoveTemp(OnChosen);
    Button->OnClicked.AddUniqueDynamic(this, &UEncyclopediaChoice::HandleClicked);
    Label->SetText(Title);
    ShowIcon(IconBox, Icon, Link);
    Highlight(false);
}

void UEncyclopediaChoice::Highlight(bool bSelected)
{
    UDemonicUITheme::Get().StyleButton(Button, bSelected);
}

void UEncyclopediaChoice::HandleClicked()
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

UEncyclopediaChoice* UEncyclopediaWidget::MakeChoice(const FText& Title, FSimpleDelegate Callback, const FEncyclopediaEntry* Link)
{
    UEncyclopediaChoice* Choice = CreateWidget<UEncyclopediaChoice>(this, ChoiceClass);
    Choice->Setup(Title, MoveTemp(Callback), Link);
    return Choice;
}

void UEncyclopediaWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StyleBackgroundImage(Backdrop);
    Theme.StylePanel(Frame);
    Theme.StyleInset(DetailFrame);
    Theme.StyleText(Heading, true);
    Theme.StyleText(DetailTitle, true);
    Theme.StyleText(LinkTitle, true);
    CastChecked<UProjectATextBlock>(DetailBody)->EnableStatusIcons();
    CastChecked<UProjectATextBlock>(DetailSummary)->EnableStatusIcons();
    DetailBody->SetLineHeightPercentage(1.25f);
    Search->SetHintText(FText::FromString(TEXT("이름 또는 설명 검색")));
    Back->OnClicked.AddUniqueDynamic(this, &UEncyclopediaWidget::HandleBack);
    ChoiceClass = LoadClass<UEncyclopediaChoice>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/UI/Encyclopedia/WBP_EncyclopediaChoice.WBP_EncyclopediaChoice_C"));
    if (!ChoiceClass || !List->GetEntryWidgetClass())
    {
        UE_LOG(LogProjectA, Warning, TEXT("백과사전의 분류 또는 목록 위젯을 찾지 못했습니다."));
        return;
    }
    Search->OnTextChanged.AddUniqueDynamic(this, &UEncyclopediaWidget::HandleSearchChanged);
    ClearQuery->OnClicked.AddUniqueDynamic(this, &UEncyclopediaWidget::ClearSearch);
    Play->OnClicked.AddUniqueDynamic(this, &UEncyclopediaWidget::PlayPreview);
    Previous->OnClicked.AddUniqueDynamic(this, &UEncyclopediaWidget::GoPrevious);
    List->OnItemSelectionChanged().AddUObject(this, &UEncyclopediaWidget::SelectEntry);
    for (int32 Index = 0; Index < static_cast<int32>(EEncyclopediaCategory::Count); ++Index)
    {
        const FText Name = EncyclopediaCatalog::CategoryName(static_cast<EEncyclopediaCategory>(Index));
        UEncyclopediaChoice* Tab = MakeChoice(Name, FSimpleDelegate::CreateUObject(this, &UEncyclopediaWidget::SelectCategory, Index));
        TabBar->AddChildToHorizontalBox(Tab)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }
    HighlightChoice(TabBar, static_cast<int32>(ActiveCategory));
}

void UEncyclopediaWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    if (ChoiceClass && List->GetEntryWidgetClass()) BeginLoad();
}

void UEncyclopediaWidget::BeginLoad()
{
    StopLoad();
    bLoading = true;
    bLoadedRuleDependencies = false;
    Entries.Reset();
    Items.Reset();
    History.Reset();
    SelectedIndex = INDEX_NONE;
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
    Paths.Add(USkillIconSet::DefaultPath());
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
            Paths.Add(USkillIconSet::DefaultPath());
            if (Party) Paths.AddUnique(FSoftObjectPath(Party));
            LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateUObject(this, &UEncyclopediaWidget::FinishLoad));
            if (LoadHandle) return;
        }
    }
    EncyclopediaCatalog::Build(Party, SkillPaths, Entries);
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        UEncyclopediaListItem* Item = NewObject<UEncyclopediaListItem>(this);
        Item->Index = Index;
        Item->Entry = Entries[Index];
        Items.Add(Item);
    }
    bLoading = false;
    RebuildSubcategories();
    RefreshEntries();
}

void UEncyclopediaWidget::StopLoad()
{
    StopPreview();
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
    HighlightChoice(TabBar, Index);
    SelectedIndex = INDEX_NONE;
    {
        TGuardValue<bool> Guard(bChangingPage, true);
        Search->SetText(FText::GetEmpty());
    }
    RebuildSubcategories();
    RefreshEntries();
}

void UEncyclopediaWidget::RebuildSubcategories()
{
    SubcategoryBar->ClearChildren();
    ActiveSubcategory = 0;
    EncyclopediaCatalog::GetSubcategories(ActiveCategory, Entries, Subcategories);
    SubcategoryBar->SetVisibility(Subcategories.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    for (int32 Index = 0; Index < Subcategories.Num(); ++Index)
    {
        UEncyclopediaChoice* Filter = MakeChoice(Subcategories[Index].Label, FSimpleDelegate::CreateUObject(this, &UEncyclopediaWidget::SelectSubcategory, Index));
        SubcategoryBar->AddChildToWrapBox(Filter);
    }
    HighlightChoice(SubcategoryBar, ActiveSubcategory);
}

void UEncyclopediaWidget::SelectSubcategory(int32 Index)
{
    if (!Subcategories.IsValidIndex(Index)) return;
    ActiveSubcategory = Index;
    SelectedIndex = INDEX_NONE;
    HighlightChoice(SubcategoryBar, Index);
    RefreshEntries();
}

void UEncyclopediaWidget::RefreshEntries()
{
    StopPreview();
    const FString Query = Search->GetText().ToString().TrimStartAndEnd();
    const FEncyclopediaSubcategory* Filter = Subcategories.IsValidIndex(ActiveSubcategory) ? &Subcategories[ActiveSubcategory] : nullptr;
    TArray<UEncyclopediaListItem*> Matches;
    TArray<UEncyclopediaListItem*> Descriptions;
    int32 Total = 0;
    for (UEncyclopediaListItem* Item : Items)
    {
        const FEncyclopediaEntry& Entry = Item->Entry;
        if (Entry.Category != ActiveCategory) continue;
        if (Filter && Filter->bVisualsOnly
            && !Entry.bHasVisual) continue;
        if (Filter && !Filter->Query.IsEmpty()
            && !Filter->Query.Matches(Entry.Tags)) continue;
        ++Total;
        if (Query.IsEmpty() || Entry.Title.ToString().Contains(Query)) Matches.Add(Item);
        else if (Entry.Summary.ToString().Contains(Query) || Entry.Body.ToString().Contains(Query)) Descriptions.Add(Item);
    }
    Matches.Append(Descriptions);
    ClearQuery->SetIsEnabled(!Search->GetText().IsEmpty());
    Previous->SetVisibility(History.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    Count->SetText(bLoading ? FText::FromString(TEXT("불러오는 중…")) : FText::FromString(FString::Printf(TEXT("%d / %d개"), Matches.Num(), Total)));
    List->SetListItems(Matches);
    List->ScrollToTop();
    if (!Matches.IsEmpty())
    {
        UEncyclopediaListItem* Selected = Items.IsValidIndex(SelectedIndex) ? Items[SelectedIndex].Get() : nullptr;
        if (!Matches.Contains(Selected)) Selected = Matches[0];
        SelectedIndex = INDEX_NONE;
        List->SetSelectedItem(Selected);
        if (SelectedIndex == INDEX_NONE) SelectEntry(Selected);
        if (Selected != Matches[0]) List->RequestScrollItemIntoView(Selected);
        return;
    }
    SelectedIndex = INDEX_NONE;
    Links->ClearChildren();
    SkillLinks->ClearChildren();
    SkillBar->SetVisibility(ESlateVisibility::Collapsed);
    LinkTitle->SetVisibility(ESlateVisibility::Collapsed);
    Play->SetVisibility(ESlateVisibility::Collapsed);
    ShowIcon(DetailIconBox, DetailIcon, nullptr);
    DetailSummary->SetVisibility(ESlateVisibility::Collapsed);
    DetailTitle->SetText(FText::FromString(bLoading ? TEXT("잠시 기다려 주세요") : TEXT("검색 결과가 없습니다")));
    DetailBody->SetText(bLoading ? FText::GetEmpty() : FText::FromString(TEXT("검색어를 줄이거나 다른 분류를 선택해 주세요.")));
    Details->ScrollToStart();
}

void UEncyclopediaWidget::SelectEntry(UObject* Object)
{
    const UEncyclopediaListItem* Item = Cast<UEncyclopediaListItem>(Object);
    if (!Item || !Entries.IsValidIndex(Item->Index)) return;
    StopPreview();
    if (SelectedIndex != INDEX_NONE && SelectedIndex != Item->Index) UProjectUIAudio::Play(this, EProjectUISound::Select);
    SelectedIndex = Item->Index;
    const FEncyclopediaEntry& Entry = Entries[SelectedIndex];
    ShowIcon(DetailIconBox, DetailIcon, &Entry);
    DetailTitle->SetText(Entry.Title);
    DetailSummary->SetText(Entry.Summary);
    DetailSummary->SetVisibility(Entry.Summary.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    DetailBody->SetText(Entry.Body);
    Play->SetVisibility(Entry.bHasVisual ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    Links->ClearChildren();
    SkillLinks->ClearChildren();
    const bool bToSkills = Entry.Category != EEncyclopediaCategory::Skills;
    SkillBar->SetVisibility(bToSkills && !Entry.Related.IsEmpty() ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    LinkTitle->SetVisibility(!bToSkills && !Entry.Related.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    LinkTitle->SetText(FText::FromString(Entry.MonsterId.IsNone() ? TEXT("사용 장비") : TEXT("사용 몬스터")));
    for (int32 Index : Entry.Related)
    {
        const FEncyclopediaEntry& Target = Entries[Index];
        UWrapBox* Bar = bToSkills ? SkillLinks : Links;
        Bar->AddChildToWrapBox(MakeChoice(Target.Title, FSimpleDelegate::CreateUObject(this, &UEncyclopediaWidget::FollowLink, Index), &Target));
    }
    Details->ScrollToStart();
}

void UEncyclopediaWidget::FollowLink(int32 Index)
{
    if (!Entries.IsValidIndex(Index) || !Entries.IsValidIndex(SelectedIndex)) return;
    if (History.Num() >= 32) History.RemoveAt(0);
    History.Add({SelectedIndex, ActiveSubcategory, Search->GetText()});
    ShowPage(Index, 0, FText::GetEmpty());
}

void UEncyclopediaWidget::ShowPage(int32 Index, int32 Filter, const FText& Query)
{
    ActiveCategory = Entries[Index].Category;
    HighlightChoice(TabBar, static_cast<int32>(ActiveCategory));
    RebuildSubcategories();
    ActiveSubcategory = Filter;
    HighlightChoice(SubcategoryBar, Filter);
    {
        TGuardValue<bool> Guard(bChangingPage, true);
        Search->SetText(Query);
    }
    SelectedIndex = Index;
    RefreshEntries();
    if (GetOwningPlayer()) List->SetUserFocus(GetOwningPlayer());
}

void UEncyclopediaWidget::GoPrevious()
{
    if (History.IsEmpty()) return;
    const FPage Page = History.Pop();
    ShowPage(Page.Index, Page.Filter, Page.Query);
}

void UEncyclopediaWidget::ClearSearch()
{
    Search->SetText(FText::GetEmpty());
    HandleSearchChanged(Search->GetText());
    Search->SetKeyboardFocus();
}

void UEncyclopediaWidget::HandleSearchChanged(const FText& Text)
{
    if (bChangingPage) return;
    SelectedIndex = INDEX_NONE;
    RefreshEntries();
}

UWidget* UEncyclopediaWidget::NativeGetDesiredFocusTarget() const
{
    const UEncyclopediaChoice* Tab = Cast<UEncyclopediaChoice>(TabBar->GetChildAt(static_cast<int32>(ActiveCategory)));
    if (Tab) return Tab->GetButton();
    return Back;
}

bool UEncyclopediaWidget::NativeOnHandleBackAction()
{
    if (!History.IsEmpty()) GoPrevious();
    else HandleBack();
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
