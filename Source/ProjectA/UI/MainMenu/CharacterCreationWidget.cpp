#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/Theme/ProjectUIAudio.h"
#include "ProjectA.h"

#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "Profession/ProfessionBase.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Components/Border.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/Widget.h"
#include "Controller/MainMenuPlayerController.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "TimerManager.h"
#include "InputCoreTypes.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/ShopItemTooltipWidget.h"
#include "UI/MainMenu/MainMenuPreviewStage.h"
#include "UI/ProjectALocalization.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
const TArray<FName>& GetAvailablePartyClassIds()
{
    static const TArray<FName> ClassIds = UProfessionBase::GetPlayableIds();
    return ClassIds;
}

constexpr float PartySlotsFixedHeight = 260.0f;

struct FAppearanceField
{
    const TCHAR* Key;
    FName FCharacterAppearanceSelection::*Id;
};

constexpr FAppearanceField AppearanceFields[] =
{
    { TEXT("Body"), &FCharacterAppearanceSelection::BodyId },
    { TEXT("Face"), &FCharacterAppearanceSelection::FaceId },
    { TEXT("Hair"), &FCharacterAppearanceSelection::HairId },
    { TEXT("SkinTone"), &FCharacterAppearanceSelection::SkinToneId },
    { TEXT("HairColor"), &FCharacterAppearanceSelection::HairColorId },
    { TEXT("Helmet"), &FCharacterAppearanceSelection::HelmetId },
    { TEXT("Clothes"), &FCharacterAppearanceSelection::ClothesId }
};

int32 GetAppearanceChoices(const UCharacterAppearanceCatalog& Catalog, const FCharacterAppearanceSelection& Selection,
    const FAppearanceField& Field, TArray<FCharacterStyleOption>& Options)
{
    FName CurrentId = Selection.*Field.Id;
    if (Field.Id == &FCharacterAppearanceSelection::BodyId)
    {
        if (CurrentId.IsNone()) CurrentId = Catalog.DefaultBodyId;
        for (const FCharacterAppearanceBodyVariant& Body : Catalog.BodyVariants)
        {
            FCharacterStyleOption& Option = Options.AddDefaulted_GetRef();
            Option.Id = Body.BodyId;
            Option.DisplayName = Body.DisplayName;
        }
    }
    else
    {
        Catalog.GetStyleOptions(Selection, Field.Key, Options);
    }

    if (Options.IsEmpty()) return INDEX_NONE;
    if (CurrentId.IsNone()) return 0;
    return Options.IndexOfByPredicate([CurrentId](const FCharacterStyleOption& Option) { return Option.Id == CurrentId; });
}
}

void UAppearanceCycleButton::BindAction(FSimpleDelegate InAction)
{
    Action = MoveTemp(InAction);
    OnClicked.AddUniqueDynamic(this, &UAppearanceCycleButton::HandleClicked);
}

void UAppearanceCycleButton::HandleClicked()
{
    Action.ExecuteIfBound();
}

UCharacterCreationWidget::UCharacterCreationWidget()
{
    bIsBackHandler = true;
}

void UCharacterCreationWidget::InitializeNativeClassData()
{
    Super::InitializeNativeClassData();

    // Native instances use the saved Designer tree and bind only properties available on their own class.
    // 네이티브 인스턴스도 저장된 디자이너 트리를 사용하며 자체 클래스에 있는 속성만 연결합니다.
    const UClass* Layout = LoadClass<UCharacterCreationWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/WBP_CharacterCreationWidget.WBP_CharacterCreationWidget_C"));
    const UWidgetBlueprintGeneratedClass* Designer = Cast<UWidgetBlueprintGeneratedClass>(Layout);
    if (Designer && Designer->GetWidgetTreeArchetype())
    {
        UWidgetBlueprintGeneratedClass::InitializeWidgetStatic(this, GetClass(), Designer->GetWidgetTreeArchetype(), Designer, {}, {});
    }
}

void UCharacterCreationWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (!PartyDefinition)
    {
        PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    }

    // Warn when the required party catalog could not be resolved.
    // 필수 파티 카탈로그를 찾지 못하면 경고한다.
    if (!PartyDefinition)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CharacterCreationWidget] PartyDefinition is not set and DA_VerticalSliceParty could not be loaded."));
    }

    if (!FullscreenInputBlocker || !Text_StartGameStatus)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CharacterCreationWidget] WBP_CharacterCreationWidget is missing required party controls."));
    }

    InitializeClassSlotWidgetArrays();
    InitializeClassSlots();
    bDetailReady = InitializeDetailPanel();
    if (!bDetailReady)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CharacterCreationWidget] WBP_CharacterCreationWidget is missing required character appearance controls."));
    }

    if (FullscreenInputBlocker)
    {
        ConfigureFullscreenInputBlocker();
    }

    ConfigurePartySlotsFixedHeight();

    if (Button_Close)
    {
        Button_Close->OnClicked.AddUniqueDynamic(this, &UCharacterCreationWidget::HandleCloseClicked);
    }

    if (Button_StartGame)
    {
        Button_StartGame->OnClicked.AddUniqueDynamic(this, &UCharacterCreationWidget::HandleStartGameClicked);
    }

    // Click handler names per party slot, in Create/Prev/Next/Edit/Delete/ClassInfo/PlayerControl order.
    // 파티 슬롯별 클릭 핸들러 이름이며 생성/이전/다음/수정/삭제/클래스 정보/직접 조작 순서입니다.
    static const FName SlotClickHandlers[FCharacterPartyDraft::Capacity][7] =
    {
        {
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot0CreateClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot0PrevClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot0NextClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot0EditClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot0DeleteClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot0ClassInfoClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot0ControlClicked)
        },
        {
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot1CreateClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot1PrevClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot1NextClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot1EditClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot1DeleteClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot1ClassInfoClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot1ControlClicked)
        },
        {
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot2CreateClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot2PrevClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot2NextClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot2EditClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot2DeleteClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot2ClassInfoClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot2ControlClicked)
        },
        {
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot3CreateClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot3PrevClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot3NextClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot3EditClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot3DeleteClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot3ClassInfoClicked),
            GET_FUNCTION_NAME_CHECKED(UCharacterCreationWidget, HandleSlot3ControlClicked)
        }
    };

    // Bind every party slot button to its per-slot UFUNCTION handler.
    // 모든 파티 슬롯 버튼을 슬롯별 UFUNCTION 핸들러에 연결합니다.
    for (int32 SlotIndex = 0; SlotIndex < SlotWidgets.Num() && SlotIndex < FCharacterPartyDraft::Capacity; ++SlotIndex)
    {
        const FCharacterCreationSlotWidgets& SlotPresentation = SlotWidgets[SlotIndex];
        UButton* const Buttons[] = {SlotPresentation.CreateButton, SlotPresentation.PreviousClass, SlotPresentation.NextClass, SlotPresentation.Edit, SlotPresentation.Delete, SlotPresentation.ClassInfo, SlotPresentation.PlayerControl};
        static_assert(UE_ARRAY_COUNT(Buttons) == UE_ARRAY_COUNT(SlotClickHandlers[0]), "Every slot button needs a click handler.");
        for (int32 ButtonIndex = 0; ButtonIndex < static_cast<int32>(UE_ARRAY_COUNT(Buttons)); ++ButtonIndex)
        {
            if (Buttons[ButtonIndex])
            {
                FScriptDelegate Delegate;
                Delegate.BindUFunction(this, SlotClickHandlers[SlotIndex][ButtonIndex]);
                Buttons[ButtonIndex]->OnClicked.AddUnique(Delegate);
            }
        }
    }

    RefreshClassSlotWidgets();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StyleHud(Cast<UBorder>(GetWidgetFromName(TEXT("PartyHeader"))));
    Theme.StyleText(Cast<UTextBlock>(GetWidgetFromName(TEXT("PartyHeading"))), true, 28);
    Theme.StyleHud(BottomPanel);
    Theme.StylePanel(ProfessionDetailPanel);
    Theme.StyleText(ProfessionDetailHeading, true, 26);
    Theme.StyleText(Cast<UTextBlock>(GetWidgetFromName(TEXT("AppearanceHeading"))), true, 20);
    Theme.StyleText(Cast<UTextBlock>(GetWidgetFromName(TEXT("ProfessionInfoHeading"))), true, 20);
    Theme.StyleText(Cast<UTextBlock>(GetWidgetFromName(TEXT("StartingItemHeading"))), true, 20);
    Theme.StyleButton(Button_StartGame, true);
    Theme.StyleButton(ProfessionDetailSave, true);
    for (const FCharacterCreationSlotWidgets& SlotPresentation : SlotWidgets)
    {
        Theme.StyleText(SlotPresentation.Title, true, 23);
        if (SlotPresentation.Edit) SlotPresentation.Edit->SetToolTipText(FText::FromString(TEXT("이름, 직업, 외형을 설정합니다.")));
    }
}

void UCharacterCreationWidget::ConfigureFullscreenInputBlocker()
{
    if (!FullscreenInputBlocker)
    {
        return;
    }

    FullscreenInputBlocker->SetVisibility(ESlateVisibility::Visible);
    FullscreenInputBlocker->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.01f));
}

void UCharacterCreationWidget::ConfigurePartySlotsFixedHeight()
{
    if (!PartySlotsFixedHeightBox)
    {
        if (BottomPanel && BottomHorizontalBox)
        {
            UE_LOG(LogProjectA, Warning, TEXT("[CharacterCreationWidget] PartySlotsFixedHeightBox is missing; regenerate WBP_CharacterCreationWidget to lock PartySlots height."));
        }

        return;
    }

    // Keep a baseline height while allowing all slot controls to fit at the current UI scale.
    // 기본 높이는 유지하되 현재 UI 배율에서 모든 슬롯 버튼이 들어가도록 확장을 허용합니다.
    PartySlotsFixedHeightBox->ClearHeightOverride();
    PartySlotsFixedHeightBox->SetMinDesiredHeight(PartySlotsFixedHeight);
}

void UCharacterCreationWidget::InitializeClassSlotWidgetArrays()
{
    SlotWidgets.SetNum(FCharacterPartyDraft::Capacity);
    for (int32 Index = 0; Index < SlotWidgets.Num(); ++Index)
    {
        FCharacterCreationSlotWidgets& SlotPresentation = SlotWidgets[Index];
        auto Find = [this, Index](const TCHAR* Pattern) { return GetWidgetFromName(FName(*FString(Pattern).Replace(TEXT("%d"), *FString::FromInt(Index)))); };
        SlotPresentation.CreateButton = Cast<UButton>(Find(TEXT("Button_Slot%d_Create")));
        SlotPresentation.EditorBox = Cast<UVerticalBox>(Find(TEXT("SlotEditorBox_%d")));
        SlotPresentation.Title = Cast<UTextBlock>(Find(TEXT("Text_Slot%d_Title")));
        SlotPresentation.PreviousClass = Cast<UButton>(Find(TEXT("Button_Slot%d_Prev")));
        SlotPresentation.NextClass = Cast<UButton>(Find(TEXT("Button_Slot%d_Next")));
        SlotPresentation.ClassIcon = Cast<UImage>(Find(TEXT("Image_Slot%d_ClassIcon")));
        SlotPresentation.ClassName = Cast<UTextBlock>(Find(TEXT("Text_Slot%d_ClassName")));
        SlotPresentation.Edit = Cast<UButton>(Find(TEXT("Button_Slot%d_Edit")));
        SlotPresentation.PlayerControl = Cast<UButton>(Find(TEXT("Button_Slot%d_PlayerControl")));
        SlotPresentation.Delete = Cast<UButton>(Find(TEXT("Button_Slot%d_Delete")));
        SlotPresentation.ClassInfo = Cast<UButton>(Find(TEXT("Button_Slot%d_ClassInfo")));
    }
}

void UCharacterCreationWidget::SyncDraftProperties()
{
    // Keep existing Blueprint property names as read-only projections of the draft.
    // 기존 Blueprint 속성 이름을 초안의 읽기 전용 표현으로 유지합니다.
    SlotClassIds.Reset(FCharacterPartyDraft::Capacity);
    SlotCharacterNames.Reset(FCharacterPartyDraft::Capacity);
    SlotCreationStates.Reset(FCharacterPartyDraft::Capacity);
    for (const FRunPartyMember& DraftMember : PartyDraft.ExportParty())
    {
        SlotClassIds.Add(DraftMember.ClassId);
        SlotCharacterNames.Add(DraftMember.CharacterName);
        SlotCreationStates.Add(DraftMember.bCreated ? 1 : 0);
    }
}

void UCharacterCreationWidget::InitializeClassSlots()
{
    PartyDraft.Reset(GetAvailablePartyClassIds(), false);
    SyncDraftProperties();
}

bool UCharacterCreationWidget::SelectPlayerControlledSlot(int32 SlotIndex)
{
    if (DetailSlot != INDEX_NONE || !PartyDraft.SelectControlled(SlotIndex)) return false;
    RefreshPlayerControlSelection();
    return true;
}

FText UCharacterCreationWidget::MakeStartStatus(int32 ControlledSlot, int32 PartySize)
{
    FString Status = TEXT("캐릭터를 만든 뒤 직접 조작할 한 명을 선택하세요.");
    if (ControlledSlot != INDEX_NONE) Status = FString::Printf(TEXT("%d번 캐릭터를 직접 조작합니다. 나머지 동료는 AI가 맡습니다."), ControlledSlot + 1);
    if (PartySize > 0 && PartySize < FRunLevelDesignState::FullPartySize)
    {
        Status += FString::Printf(TEXT("\n현재 파티는 %d명입니다. 상대는 인원과 관계없이 %d인 기준으로 나옵니다."), PartySize, FRunLevelDesignState::FullPartySize);
    }
    return FText::FromString(Status);
}

void UCharacterCreationWidget::RefreshPlayerControlSelection()
{
    const bool bHasSelection = IsSlotCreated(PartyDraft.GetControlledSlot());
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    for (int32 SlotIndex = 0; SlotIndex < SlotClassIds.Num(); ++SlotIndex)
    {
        const bool bSelected = bHasSelection && PartyDraft.GetControlledSlot() == SlotIndex;
        UBorder* Card = Cast<UBorder>(GetWidgetFromName(FName(*FString::Printf(TEXT("SlotPanel_%d"), SlotIndex))));
        if (bSelected) Theme.StyleSectionHeader(Card);
        else Theme.StyleInset(Card);
        if (SlotWidgets.IsValidIndex(SlotIndex) && SlotWidgets[SlotIndex].PlayerControl)
        {
            UButton* Button = SlotWidgets[SlotIndex].PlayerControl;
            Button->SetIsEnabled(IsSlotCreated(SlotIndex) && !bSelected);
            if (UTextBlock* Label = Cast<UTextBlock>(Button->GetChildAt(0))) Label->SetText(bSelected ? NSLOCTEXT("CharacterCreation", "Selected", "선택됨") : NSLOCTEXT("CharacterCreation", "PlayerControl", "직접 조작"));
        }
        if (SlotWidgets.IsValidIndex(SlotIndex) && SlotWidgets[SlotIndex].ClassName)
        {
            SlotWidgets[SlotIndex].ClassName->SetText(FText::Format(NSLOCTEXT("CharacterCreation", "ClassControl", "{0} · {1}"), GetDisplayNameForClassId(SlotClassIds[SlotIndex]), bSelected ? NSLOCTEXT("CharacterCreation", "PlayerControl", "직접 조작") : NSLOCTEXT("CharacterCreation", "AIControl", "AI")));
        }
    }
    int32 PartySize = 0;
    for (int32 SlotIndex = 0; SlotIndex < FCharacterPartyDraft::Capacity; ++SlotIndex) PartySize += IsSlotCreated(SlotIndex) ? 1 : 0;
    const FText Status = MakeStartStatus(bHasSelection ? PartyDraft.GetControlledSlot() : INDEX_NONE, PartySize);
    if (Text_StartGameStatus) Text_StartGameStatus->SetText(Status);
    if (Button_StartGame)
    {
        Button_StartGame->SetIsEnabled(bHasSelection);
        Button_StartGame->SetToolTipText(Status);
    }
}

void UCharacterCreationWidget::RefreshClassSlotWidgets()
{
    for (int32 SlotIndex = 0; SlotIndex < SlotClassIds.Num(); ++SlotIndex)
    {
        SetSlotClass(SlotIndex, SlotClassIds[SlotIndex]);
        RefreshSlotVisibility(SlotIndex);
    }
}

void UCharacterCreationWidget::ChangeSlotClass(int32 SlotIndex, int32 Direction)
{
    if (!SlotClassIds.IsValidIndex(SlotIndex) || GetAvailablePartyClassIds().IsEmpty() || !IsSlotCreated(SlotIndex))
    {
        return;
    }

    int32 CurrentIndex = GetAvailablePartyClassIds().IndexOfByKey(SlotClassIds[SlotIndex]);
    if (CurrentIndex == INDEX_NONE)
    {
        CurrentIndex = 0;
    }

    int32 NextIndex = CurrentIndex + Direction;
    while (NextIndex < 0)
    {
        NextIndex += GetAvailablePartyClassIds().Num();
    }

    NextIndex %= GetAvailablePartyClassIds().Num();
    SetSlotClass(SlotIndex, GetAvailablePartyClassIds()[NextIndex]);
}

void UCharacterCreationWidget::SetSlotClass(int32 SlotIndex, FName ClassId)
{
    if (!UProfessionBase::FindProfession(ClassId)) return;
    if (!SlotClassIds.IsValidIndex(SlotIndex))
    {
        return;
    }

    if (!PartyDraft.SetClass(SlotIndex, ClassId)) return;
    SyncDraftProperties();
    const FText DisplayName = GetDisplayNameForClassId(ClassId);

    if (SlotWidgets.IsValidIndex(SlotIndex) && SlotWidgets[SlotIndex].Title)
    {
        SlotWidgets[SlotIndex].Title->SetText(SlotCharacterNames.IsValidIndex(SlotIndex) && !SlotCharacterNames[SlotIndex].IsEmpty() ? SlotCharacterNames[SlotIndex] : DisplayName);
    }

    if (SlotWidgets.IsValidIndex(SlotIndex) && SlotWidgets[SlotIndex].ClassName)
    {
        SlotWidgets[SlotIndex].ClassName->SetText(DisplayName);
    }

    if (SlotWidgets.IsValidIndex(SlotIndex) && SlotWidgets[SlotIndex].ClassIcon)
    {
        const FProfessionDefinition* Definition = PartyDefinition ? PartyDefinition->Professions.Find(ClassId) : nullptr;
        UTexture2D* Icon = Definition ? Definition->Icon.Get() : nullptr;
        SlotWidgets[SlotIndex].ClassIcon->SetBrushFromTexture(Icon);
        SlotWidgets[SlotIndex].ClassIcon->SetToolTipText(DisplayName);
        SlotWidgets[SlotIndex].ClassIcon->SetVisibility(Icon ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
    RefreshSlotVisibility(SlotIndex);

    // Closing the editor refreshes the model once, after both class and appearance have been saved.
    // 수정창을 닫을 때 직업과 외형을 모두 저장한 뒤 모델을 한 번만 갱신합니다.
    if (!IsSlotCreated(SlotIndex))
    {
        ClearPreviewStageSlot(SlotIndex);
    }
    else if (DetailSlot != SlotIndex)
    {
        UpdatePreviewStageSlot(SlotIndex, ClassId);
    }
    RefreshPlayerControlSelection();
}

void UCharacterCreationWidget::PrepareAppearance(int32 SlotIndex)
{
    const FRunPartyMember* Member = PartyDraft.GetSlot(SlotIndex);
    if (!Member) return;
    FPreparedAppearance& Prepared = PreparedAppearances[SlotIndex];
    Prepared = FPreparedAppearance();
    const UCharacterAppearanceCatalog* Catalog = GetAppearanceCatalog(Member->ClassId);
    if (!Catalog) return;
    FRandomStream Random(static_cast<int32>(GetTypeHash(FGuid::NewGuid())));
    const FCharacterAppearanceSelection Appearance = Catalog->MakeRandomSelection(Random);
    FText Error;
    if (!Catalog->ValidateSelection(Appearance, Error))
    {
        UE_LOG(LogProjectA, Warning, TEXT("Invalid random appearance in slot %d: %s"), SlotIndex, *Error.ToString());
        return;
    }
    Prepared.ClassId = Member->ClassId;
    Prepared.Selection = Appearance;
    TArray<FSoftObjectPath> Assets;
    Catalog->CollectAssets(Appearance, Assets);
    const FCharacterAppearanceBodyVariant* Body = Catalog->FindBodyVariant(Appearance.BodyId);
    if (Body && !Body->PreviewAnimation.IsNull()) Assets.AddUnique(Body->PreviewAnimation.ToSoftObjectPath());
    if (!Assets.IsEmpty()) Prepared.Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Assets));
}

bool UCharacterCreationWidget::IsAppearanceReady(int32 SlotIndex, FName ClassId) const
{
    // Only the look drawn in advance is still loading; anything else was already shown once or is applied at once.
    // 미리 뽑은 외형만 로드 중일 수 있습니다. 그 밖의 외형은 바로 적용합니다.
    const FPreparedAppearance& Prepared = PreparedAppearances[SlotIndex];
    const FRunPartyMember* Member = PartyDraft.GetSlot(SlotIndex);
    if (!Member || Prepared.ClassId != ClassId || !(Prepared.Selection == Member->Appearance)) return true;
    if (Prepared.Load && Prepared.Load->IsLoadingInProgress()) return false;
    const UCharacterAppearanceCatalog* Catalog = GetAppearanceCatalog(ClassId);
    return !Catalog || !Catalog->IsCompilingAssets(Prepared.Selection);
}

void UCharacterCreationWidget::ShowReadyPreviews()
{
    AMainMenuPreviewStage* Stage = GetPreviewStage();
    bool bWaiting = false;
    for (int32 Index = 0; Stage && Index < FCharacterPartyDraft::Capacity; ++Index)
    {
        if (!Stage->IsAwaitingAppearance(Index)) continue;
        const FRunPartyMember* Member = PartyDraft.GetSlot(Index);
        if (!Member) continue;
        if (IsAppearanceReady(Index, Member->ClassId)) Stage->SetPreviewAppearance(Index, GetAppearanceCatalog(Member->ClassId), Member->Appearance);
        else bWaiting = true;
    }
    if (!bWaiting && GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PreviewReadyTimer);
}

void UCharacterCreationWidget::CreateCharacterInSlot(int32 SlotIndex)
{
    if (PartyDraft.IsCreated(SlotIndex) || !PartyDraft.Create(SlotIndex)) return;
    if (PreparedAppearances[SlotIndex].ClassId != PartyDraft.GetSlot(SlotIndex)->ClassId) PrepareAppearance(SlotIndex);
    if (!PreparedAppearances[SlotIndex].ClassId.IsNone()) PartyDraft.SetAppearance(SlotIndex, PreparedAppearances[SlotIndex].Selection);
    SyncDraftProperties();
    SetSlotClass(SlotIndex, SlotClassIds[SlotIndex]);
    UE_LOG(LogProjectA, Log, TEXT("[CharacterCreationWidget] Character created. SlotIndex: %d, ClassId: %s"), SlotIndex, *SlotClassIds[SlotIndex].ToString());
}

void UCharacterCreationWidget::ClearCharacterSlot(int32 SlotIndex)
{
    if (!PartyDraft.Clear(SlotIndex)) return;
    SyncDraftProperties();
    ClearPreviewStageSlot(SlotIndex);
    PrepareAppearance(SlotIndex);
    RefreshSlotVisibility(SlotIndex);
    RefreshPlayerControlSelection();
    UE_LOG(LogProjectA, Log, TEXT("[CharacterCreationWidget] Character creation panel closed. SlotIndex: %d"), SlotIndex);
}

void FCharacterCreationSlotWidgets::SetCharacterVisible(bool bCreated) const
{
    if (CreateButton) CreateButton->SetVisibility(bCreated ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    if (EditorBox)
    {
        EditorBox->SetVisibility(bCreated ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        return;
    }
    const TArray<UWidget*> Controls = { PreviousClass.Get(), NextClass.Get(), ClassIcon.Get(), Title.Get(), ClassName.Get(), Edit.Get(), Delete.Get(), ClassInfo.Get(), PlayerControl.Get() };
    for (UWidget* Control : Controls)
    {
        if (Control) Control->SetVisibility(bCreated ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
}

void UCharacterCreationWidget::RefreshSlotVisibility(int32 SlotIndex)
{
    if (SlotWidgets.IsValidIndex(SlotIndex)) SlotWidgets[SlotIndex].SetCharacterVisible(PartyDraft.IsCreated(SlotIndex));
}

bool UCharacterCreationWidget::IsSlotCreated(int32 SlotIndex) const
{
    return PartyDraft.IsCreated(SlotIndex);
}

FText UCharacterCreationWidget::GetDisplayNameForClassId(FName ClassId) const
{
    const UProfessionBase* Definition = UProfessionBase::FindProfession(ClassId);
    return Definition ? ProjectALocalization::Content(TEXT("Profession.") + ClassId.ToString() + TEXT(".Name"), Definition->DisplayName) : FText::FromName(ClassId);
}

AMainMenuPreviewStage* UCharacterCreationWidget::GetPreviewStage() const
{
    const AMainMenuPlayerController* MainMenuPlayerController = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    return MainMenuPlayerController ? MainMenuPlayerController->GetPreviewStage() : nullptr;
}

void UCharacterCreationWidget::UpdatePreviewStageSlot(int32 SlotIndex, FName ClassId)
{
    if (AMainMenuPreviewStage* PreviewStage = GetPreviewStage())
    {
        PreviewStage->SetPreviewActorForSlot(SlotIndex, ClassId);
        const FRunPartyMember* Member = PartyDraft.GetSlot(SlotIndex);
        if (!IsAppearanceReady(SlotIndex, ClassId))
        {
            // Keep the menu responsive and reveal the character once its assets are ready.
            // 메뉴가 멈추지 않게 하고 에셋이 준비되면 캐릭터를 보여줍니다.
            PreviewStage->AwaitPreviewAppearance(SlotIndex);
            GetWorld()->GetTimerManager().SetTimer(PreviewReadyTimer, this, &UCharacterCreationWidget::ShowReadyPreviews, 0.05f, true);
            return;
        }
        if (Member) PreviewStage->SetPreviewAppearance(SlotIndex, GetAppearanceCatalog(ClassId), Member->Appearance);
    }
}

void UCharacterCreationWidget::ClearPreviewStageSlot(int32 SlotIndex)
{
    if (AMainMenuPreviewStage* PreviewStage = GetPreviewStage())
    {
        PreviewStage->ClearPreviewActorForSlot(SlotIndex);
    }
}

void UCharacterCreationWidget::HandleCloseClicked()
{
    RequestBack();
}

void UCharacterCreationWidget::HandleStartGameClicked()
{
    RequestStartGame();
}

void UCharacterCreationWidget::HandleSlot0ControlClicked()
{
    SelectPlayerControlledSlot(0);
}

void UCharacterCreationWidget::HandleSlot1ControlClicked()
{
    SelectPlayerControlledSlot(1);
}

void UCharacterCreationWidget::HandleSlot2ControlClicked()
{
    SelectPlayerControlledSlot(2);
}

void UCharacterCreationWidget::HandleSlot3ControlClicked()
{
    SelectPlayerControlledSlot(3);
}

void UCharacterCreationWidget::HandleSlot0CreateClicked()
{
    CreateCharacterInSlot(0);
}

void UCharacterCreationWidget::HandleSlot0PrevClicked()
{
    ChangeSlotClass(0, -1);
}

void UCharacterCreationWidget::HandleSlot0NextClicked()
{
    ChangeSlotClass(0, 1);
}

void UCharacterCreationWidget::HandleSlot0EditClicked()
{
    ShowSlotDetails(0, true);
}

void UCharacterCreationWidget::HandleSlot0DeleteClicked()
{
    ClearCharacterSlot(0);
}

void UCharacterCreationWidget::HandleSlot0ClassInfoClicked()
{
    ShowSlotDetails(0, false);
}

void UCharacterCreationWidget::HandleSlot1CreateClicked()
{
    CreateCharacterInSlot(1);
}

void UCharacterCreationWidget::HandleSlot1PrevClicked()
{
    ChangeSlotClass(1, -1);
}

void UCharacterCreationWidget::HandleSlot1NextClicked()
{
    ChangeSlotClass(1, 1);
}

void UCharacterCreationWidget::HandleSlot1EditClicked()
{
    ShowSlotDetails(1, true);
}

void UCharacterCreationWidget::HandleSlot1DeleteClicked()
{
    ClearCharacterSlot(1);
}

void UCharacterCreationWidget::HandleSlot1ClassInfoClicked()
{
    ShowSlotDetails(1, false);
}

void UCharacterCreationWidget::HandleSlot2CreateClicked()
{
    CreateCharacterInSlot(2);
}

void UCharacterCreationWidget::HandleSlot2PrevClicked()
{
    ChangeSlotClass(2, -1);
}

void UCharacterCreationWidget::HandleSlot2NextClicked()
{
    ChangeSlotClass(2, 1);
}

void UCharacterCreationWidget::HandleSlot2EditClicked()
{
    ShowSlotDetails(2, true);
}

void UCharacterCreationWidget::HandleSlot2DeleteClicked()
{
    ClearCharacterSlot(2);
}

void UCharacterCreationWidget::HandleSlot2ClassInfoClicked()
{
    ShowSlotDetails(2, false);
}

void UCharacterCreationWidget::HandleSlot3CreateClicked()
{
    CreateCharacterInSlot(3);
}

void UCharacterCreationWidget::HandleSlot3PrevClicked()
{
    ChangeSlotClass(3, -1);
}

void UCharacterCreationWidget::HandleSlot3NextClicked()
{
    ChangeSlotClass(3, 1);
}

void UCharacterCreationWidget::HandleSlot3EditClicked()
{
    ShowSlotDetails(3, true);
}

void UCharacterCreationWidget::HandleSlot3DeleteClicked()
{
    ClearCharacterSlot(3);
}

void UCharacterCreationWidget::HandleSlot3ClassInfoClicked()
{
    ShowSlotDetails(3, false);
}

void UCharacterCreationWidget::SetSlotCharacterName(int32 SlotIndex, const FText& NewName)
{
    if (PartyDraft.SetName(SlotIndex, NewName)) SyncDraftProperties();
}

TArray<FRunPartyMember> UCharacterCreationWidget::GetPartyMembers() const
{
    TArray<FRunPartyMember> PartyMembers = PartyDraft.ExportParty();
    for (FRunPartyMember& Member : PartyMembers)
    {
        // Preserve the readable default name until the user edits this slot.
        // 사용자가 슬롯 이름을 편집하기 전까지 읽기 쉬운 기본 이름을 유지합니다.
        if (Member.bCreated && Member.CharacterName.ToString().TrimStartAndEnd().IsEmpty()) Member.CharacterName = FText::FromString(FString::Printf(TEXT("%s %d"), *GetDisplayNameForClassId(Member.ClassId).ToString(), Member.SlotIndex + 1));
    }
    return PartyMembers;
}

UWidget* UCharacterCreationWidget::NativeGetDesiredFocusTarget() const
{
    if (DetailSlot != INDEX_NONE)
    {
        if (bDetailEditable) return ProfessionNameInput;
        return ProfessionDetailClose;
    }
    if (Button_Slot0_Create && !IsSlotCreated(0)) return Button_Slot0_Create;
    if (SlotWidgets.IsValidIndex(0) && SlotWidgets[0].PlayerControl) return SlotWidgets[0].PlayerControl;
    return Button_Close;
}

bool UCharacterCreationWidget::NativeOnHandleBackAction()
{
    RequestBack();
    return true;
}

void UCharacterCreationWidget::RequestBack()
{
    if (DetailSlot != INDEX_NONE)
    {
        CloseSlotDetails();
        return;
    }

    DeactivateWidget();
}

void UCharacterCreationWidget::RequestStartGame()
{
    AMainMenuPlayerController* MainMenuPlayerController = Cast<AMainMenuPlayerController>(GetOwningPlayer());

    if (!MainMenuPlayerController)
    {
        UE_LOG(LogProjectA, Warning, TEXT("RequestStartGame failed because owning player is not AMainMenuPlayerController."));
        return;
    }

    FText Error;

    if (DetailSlot != INDEX_NONE)
    {
        return;
    }
    // Surface the missing party catalog instead of ignoring the start request.
    // 파티 카탈로그가 없으면 시작 요청을 무시하지 않고 알린다.
    if (!PartyDefinition)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CharacterCreationWidget] RequestStartGame failed because PartyDefinition is missing."));
        if (Text_StartGameStatus)
        {
            Text_StartGameStatus->SetText(NSLOCTEXT("CharacterCreation", "MissingProfessionData", "직업 데이터를 불러올 수 없습니다."));
        }
        return;
    }
    if (!IsSlotCreated(PartyDraft.GetControlledSlot()))
    {
        RefreshPlayerControlSelection();
        return;
    }
    const TArray<FRunPartyMember> Party = GetPartyMembers();
    for (const FRunPartyMember& Member : Party)
    {
        if (!Member.bCreated) continue;
        FProfessionDefinition Definition;
        if (!PartyDefinition->ResolveProfession(Member.ClassId, Definition))
        {
            if (Text_StartGameStatus)
            {
                Text_StartGameStatus->SetText(NSLOCTEXT("CharacterCreation", "InvalidProfessionCombat", "직업 전투 설정을 확인해 주세요."));
            }
            return;
        }
        // Use the same appearance rule as Run creation so the start gate cannot accept what InitializeRun rejects.
        // Run 생성과 같은 외형 규칙을 사용해 InitializeRun이 거부하는 파티를 시작 화면에서 통과시키지 않습니다.
        if (!Definition.ValidateAppearance(Member.Appearance, Error))
        {
            if (Text_StartGameStatus) Text_StartGameStatus->SetText(Error);
            return;
        }
    }
    GetGameInstance()->GetSubsystem<URunStateSubsystem>()->PartyDefinition = PartyDefinition;
    if (!MainMenuPlayerController->StartNewGameFromParty(Party, Error))
    {
        if (Text_StartGameStatus)
        {
            Text_StartGameStatus->SetText(Error);
        }

        if (Button_StartGame)
        {
            Button_StartGame->SetToolTipText(Error);
        }
    }
}

bool UCharacterCreationWidget::InitializeDetailPanel()
{
    DetailUnderlyingRoot = GetWidgetFromName(TEXT("MainOverlay"));
    if (!DetailUnderlyingRoot || !ProfessionOverlay || !ProfessionDetailPanel ||
        !ProfessionDetailHeading || !CharacterDetailScroll || !AppearanceEditor ||
        !ProfessionNameInput || !ProfessionClassSelect || !ProfessionDetailText || !StartingItemRow ||
        !ProfessionDetailError || !ProfessionDetailSave || !ProfessionDetailClose ||
        !AppearanceReset || !AppearanceZoom || !AppearanceZoomLabel)
    {
        return false;
    }

    ProfessionOverlay->SetVisibility(ESlateVisibility::Collapsed);
    ProfessionDetailPanel->SetVisibility(ESlateVisibility::Collapsed);
    CharacterDetailScroll->SetConsumeMouseWheel(EConsumeMouseWheel::Always);
    ProfessionNameInput->SetHintText(FText::FromString(TEXT("캐릭터 이름")));
    ProfessionClassSelect->OnSelectionChanged.AddUniqueDynamic(this, &UCharacterCreationWidget::HandleDetailClassChanged);
    ProfessionDetailSave->OnClicked.AddUniqueDynamic(this, &UCharacterCreationWidget::SaveSlotDetails);
    ProfessionDetailClose->OnClicked.AddUniqueDynamic(this, &UCharacterCreationWidget::CloseSlotDetails);
    AppearanceReset->OnClicked.AddUniqueDynamic(this, &UCharacterCreationWidget::HandleRandomAppearance);
    AppearanceZoom->OnClicked.AddUniqueDynamic(this, &UCharacterCreationWidget::HandleToggleZoom);

    AppearanceSelectors.SetNum(UE_ARRAY_COUNT(AppearanceFields));
    for (int32 Index = 0; Index < AppearanceSelectors.Num(); ++Index)
    {
        const FString Prefix = FString::Printf(TEXT("Appearance%s"), AppearanceFields[Index].Key);
        const auto Find = [this, &Prefix](const TCHAR* Suffix) { return GetWidgetFromName(FName(*(Prefix + Suffix))); };
        FAppearanceSelectorWidgets& Row = AppearanceSelectors[Index];
        Row.Controls = Find(TEXT("Controls"));
        Row.Name = Cast<UTextBlock>(Find(TEXT("Name")));
        Row.Position = Cast<UTextBlock>(Find(TEXT("Position")));
        UAppearanceCycleButton* Previous = Cast<UAppearanceCycleButton>(Find(TEXT("Previous")));
        UAppearanceCycleButton* Next = Cast<UAppearanceCycleButton>(Find(TEXT("Next")));
        if (!Row.Controls || !Row.Name || !Row.Position ||
            !Previous || !Next)
        {
            UE_LOG(LogProjectA, Warning, TEXT("[CharacterCreationWidget] Incomplete appearance row %s."), *Prefix);
            return false;
        }
        if (AppearanceFields[Index].Id == &FCharacterAppearanceSelection::HelmetId)
        {
            Row.Controls->SetToolTipText(FText::FromString(TEXT("외형 전용 투구입니다. 마을에서 머리 장비를 착용하면 장비가 보이고, 벗으면 이 외형으로 돌아옵니다.")));
        }
        if (AppearanceFields[Index].Id == &FCharacterAppearanceSelection::ClothesId)
        {
            Row.Controls->SetToolTipText(FText::FromString(TEXT("외형 전용 복장입니다. 마을에서 몸통 장비를 착용하면 장비가 보이고, 벗으면 이 복장으로 돌아옵니다.")));
        }
        Previous->BindAction(FSimpleDelegate::CreateUObject(this, &UCharacterCreationWidget::ChangeAppearanceOption, Index, -1));
        Next->BindAction(FSimpleDelegate::CreateUObject(this, &UCharacterCreationWidget::ChangeAppearanceOption, Index, 1));
    }
    return true;
}

void UCharacterCreationWidget::ShowSlotDetails(int32 SlotIndex, bool bEditable)
{
    if (!bDetailReady || !IsSlotCreated(SlotIndex) ||
        !SlotClassIds.IsValidIndex(SlotIndex))
    {
        return;
    }
    if (DetailSlot != INDEX_NONE) CloseSlotDetails();
    const FRunPartyMember* Member = PartyDraft.GetSlot(SlotIndex);
    if (!Member || !Member->bCreated) return;
    DetailSlot = SlotIndex;
    bDetailEditable = bEditable;
    ProfessionDetailHeading->SetText(FText::FromString(bEditable ? TEXT("캐릭터 설정") : TEXT("클래스 정보")));
    AppearanceEditor->SetVisibility(bEditable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    PendingClassId = Member->ClassId;
    PendingAppearance = Member->Appearance;
    ProfessionDetailError->SetText(FText::GetEmpty());
    ProfessionNameInput->SetText(GetPartyMembers()[SlotIndex].CharacterName);
    ProfessionNameInput->SetIsReadOnly(!bEditable);
    bUpdatingDetail = true;
    ProfessionClassSelect->ClearOptions();
    for (FName ClassId : GetAvailablePartyClassIds()) ProfessionClassSelect->AddOption(GetDisplayNameForClassId(ClassId).ToString());
    ProfessionClassSelect->SetSelectedIndex(GetAvailablePartyClassIds().IndexOfByKey(PendingClassId));
    bUpdatingDetail = false;
    ProfessionClassSelect->SetIsEnabled(bEditable);
    ProfessionDetailSave->SetVisibility(bEditable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    RefreshStartingItems();
    RefreshAppearanceSelectors();
    DetailUnderlyingVisibility = DetailUnderlyingRoot->GetVisibility();
    DetailUnderlyingRoot->SetVisibility(ESlateVisibility::Collapsed);
    ProfessionOverlay->SetVisibility(ESlateVisibility::Visible);
    ProfessionDetailPanel->SetVisibility(ESlateVisibility::Visible);
    UProjectUIAudio::Play(this, EProjectUISound::Open);
    CharacterDetailScroll->ScrollToStart();
    RefreshDetailPreview(true);
    if (AMainMenuPreviewStage* Stage = GetPreviewStage()) Stage->SetFocusedPreviewSlot(DetailSlot);
    if (bEditable)
    {
        ProfessionNameInput->SetKeyboardFocus();
    }
}

void UCharacterCreationWidget::HandleDetailClassChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    if (bUpdatingDetail || !bDetailEditable ||
        DetailSlot == INDEX_NONE)
    {
        return;
    }
    const int32 Index = ProfessionClassSelect->GetSelectedIndex();
    if (GetAvailablePartyClassIds().IsValidIndex(Index) && PartyDefinition)
    {
        const FName ClassId = GetAvailablePartyClassIds()[Index];
        if (PendingClassId != ClassId) PendingAppearance.ItemIds.Reset();
        PendingClassId = ClassId;
        ProfessionDetailError->SetText(FText::GetEmpty());
        RefreshStartingItems();
        RefreshAppearanceSelectors();
        RefreshDetailPreview(true);
    }
}

UCharacterAppearanceCatalog* UCharacterCreationWidget::GetAppearanceCatalog(FName ClassId) const
{
    FProfessionDefinition Definition;
    return PartyDefinition && PartyDefinition->ResolveProfession(ClassId, Definition) ? Definition.AppearanceCatalog.Get() : nullptr;
}

void UCharacterCreationWidget::RefreshStartingItems()
{
    ProfessionDetailText->SetText(PartyDefinition ? PartyDefinition->GetProfessionSummary(PendingClassId) : FText::GetEmpty());
    TArray<FRunItemDefinition> Items = RunEquipmentRules::GetStartingItemPreviews(PendingClassId);
    const FRunWeaponSkillRulesState& Rules = URunWeaponSkillRulesDataAsset::ResolveForParty(PartyDefinition)->Rules;
    const int32 Capacity = StartingItemRow->GetChildrenCount();
    if (Items.Num() > Capacity) UE_LOG(LogProjectA, Warning, TEXT("캐릭터 생성창의 시작 아이템 칸이 부족합니다. 필요 %d개, 현재 %d개"), Items.Num(), Capacity);
    for (int32 Index = 0; Index < Capacity; ++Index)
    {
        USizeBox* Cell = Cast<USizeBox>(StartingItemRow->GetChildAt(Index));
        UImage* Icon = Cell ? Cast<UImage>(Cell->GetContent()) : nullptr;
        if (!Icon)
        {
            UE_LOG(LogProjectA, Warning, TEXT("캐릭터 생성창의 시작 아이템 칸과 아이콘을 확인하세요. %d"), Index);
            continue;
        }
        if (!Items.IsValidIndex(Index))
        {
            Cell->SetVisibility(ESlateVisibility::Collapsed);
            Cell->SetToolTip(nullptr);
            continue;
        }

        // Preview authored grades and skills without rolling items or allocating inventory IDs.
        // 아이템을 추첨하거나 가방 ID를 만들지 않고 기획된 등급과 스킬을 미리 보여 줍니다.
        FRunItemDefinition& Item = Items[Index];
        Item.GenerationVersion = Rules.SchemaVersion;
        Item.RarityTag = Item.CatalogRarityTag;
        Item.GrantedSkills = Item.FixedSkills;
        RunItemPresentation::SetItemIcon(Icon, Item, RunItemPresentation::FindRarity(Item, Rules.Rarities));
        // The icon ignores hits, so its designer cell owns the tooltip.
        // 아이콘이 입력을 통과시키므로 디자이너의 바깥 칸에 툴팁을 연결합니다.
        Cell->SetVisibility(ESlateVisibility::Visible);
        UShopItemTooltipWidget* Tooltip = Cast<UShopItemTooltipWidget>(Cell->GetToolTip());
        if (!Tooltip)
        {
            Tooltip = CreateWidget<UShopItemTooltipWidget>(this);
            if (Tooltip) Tooltip->AttachToItem(Cell);
        }
        if (Tooltip) Tooltip->ConfigureDetails(Item, Rules.Rarities, FText::GetEmpty());
        else Cell->SetToolTipText(RunItemPresentation::Tooltip(Item, Rules.Rarities));
    }
}

void UCharacterCreationWidget::RefreshAppearanceSelectors()
{
    const UCharacterAppearanceCatalog* Catalog = GetAppearanceCatalog(PendingClassId);
    bool bHasChoices = false;
    for (int32 Index = 0; Index < AppearanceSelectors.Num(); ++Index)
    {
        const FAppearanceSelectorWidgets& Row = AppearanceSelectors[Index];
        TArray<FCharacterStyleOption> Options;
        const int32 Current = Catalog ? GetAppearanceChoices(*Catalog, PendingAppearance, AppearanceFields[Index], Options) : INDEX_NONE;
        Row.Controls->SetVisibility(Options.Num() > 1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        if (Options.Num() < 2) continue;

        bHasChoices = true;
        Row.Name->SetText(Options.IsValidIndex(Current) ? Options[Current].DisplayName : FText::FromString(TEXT("다시 선택")));
        Row.Position->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), Current + 1, Options.Num())));
    }
    AppearanceReset->SetIsEnabled(bHasChoices);
}

void UCharacterCreationWidget::ChangeAppearanceOption(int32 FieldIndex, int32 Direction)
{
    if (!bDetailEditable || bUpdatingDetail ||
        DetailSlot == INDEX_NONE || !AppearanceSelectors.IsValidIndex(FieldIndex))
    {
        return;
    }

    const UCharacterAppearanceCatalog* Catalog = GetAppearanceCatalog(PendingClassId);
    if (!Catalog) return;
    const FAppearanceField& Field = AppearanceFields[FieldIndex];
    TArray<FCharacterStyleOption> Options;
    const int32 Current = GetAppearanceChoices(*Catalog, PendingAppearance, Field, Options);
    if (Options.Num() < 2) return;

    const int32 Next = Current == INDEX_NONE ? 0 : (Current + Direction + Options.Num()) % Options.Num();
    FCharacterAppearanceSelection Selection = PendingAppearance;
    Selection.*Field.Id = Options[Next].Id;
    // Body and face changes invalidate only their dependent mesh choices.
    // 체형과 얼굴을 바꿀 때는 해당 메시와 호환되어야 하는 하위 선택만 초기화합니다.
    if (Field.Id == &FCharacterAppearanceSelection::BodyId)
    {
        Selection.FaceId = NAME_None;
        const FCharacterAppearanceBodyVariant* Body = Catalog->FindBodyVariant(Selection.BodyId);
        if (!Body || !Body->FindHelmet(Selection.HelmetId)) Selection.HelmetId = NAME_None;
        if (!Body || !Body->FindClothes(Selection.ClothesId)) Selection.ClothesId = NAME_None;
    }
    if (Field.Id == &FCharacterAppearanceSelection::BodyId || Field.Id == &FCharacterAppearanceSelection::FaceId) Selection.HairId = NAME_None;
    PreviewSelection(MoveTemp(Selection));
}

void UCharacterCreationWidget::HandleRandomAppearance()
{
    if (!bDetailEditable || DetailSlot == INDEX_NONE) return;
    const UCharacterAppearanceCatalog* Catalog = GetAppearanceCatalog(PendingClassId);
    if (!Catalog) return;
    // Draw with the same rule as a newly created character.
    // 새 캐릭터를 만들 때와 같은 규칙으로 외형을 뽑습니다.
    FRandomStream Random(static_cast<int32>(GetTypeHash(FGuid::NewGuid())));
    FCharacterAppearanceSelection Selection = Catalog->MakeRandomSelection(Random);
    Selection.ItemIds = PendingAppearance.ItemIds;
    PreviewSelection(MoveTemp(Selection));
}

void UCharacterCreationWidget::PreviewSelection(FCharacterAppearanceSelection Selection)
{
    const UCharacterAppearanceCatalog* Catalog = GetAppearanceCatalog(PendingClassId);
    if (!Catalog) return;
    FText Error;
    if (!Catalog->ValidateSelection(Selection, Error))
    {
        ProfessionDetailError->SetText(Error);
        return;
    }
    PendingAppearance = MoveTemp(Selection);
    ProfessionDetailError->SetText(FText::GetEmpty());
    RefreshAppearanceSelectors();
    RefreshDetailPreview(false);
}

void UCharacterCreationWidget::HandleToggleZoom()
{
    if (!bDetailEditable || DetailSlot == INDEX_NONE) return;
    if (AMainMenuPreviewStage* Stage = GetPreviewStage())
    {
        bFaceZoom = !bFaceZoom;
        Stage->SetFaceZoom(bFaceZoom);
        AppearanceZoomLabel->SetText(FText::FromString(bFaceZoom ? TEXT("전신 보기") : TEXT("얼굴 확대")));
    }
}

void UCharacterCreationWidget::RefreshDetailPreview(bool bReplaceActor)
{
    if (DetailSlot == INDEX_NONE) return;
    AMainMenuPreviewStage* Stage = GetPreviewStage();
    if (!Stage) return;
    if (bReplaceActor) Stage->SetPreviewActorForSlot(DetailSlot, PendingClassId);
    if (!Stage->SetPreviewAppearance(DetailSlot, GetAppearanceCatalog(PendingClassId), PendingAppearance))
    {
        ProfessionDetailError->SetText(FText::FromString(TEXT("몸체를 표시할 수 없습니다. 선택을 다시 확인해 주세요.")));
    }
}

FReply UCharacterCreationWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    // Start on the preview backdrop only; form controls keep their normal mouse behavior.
    // 미리보기 배경에서만 회전을 시작하고 설정 입력 요소는 기존 마우스 동작을 유지합니다.
    if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton && !InMouseEvent.IsTouchEvent() &&
        IsActivated() && DetailSlot != INDEX_NONE && ProfessionDetailPanel && ProfessionDetailPanel->IsVisible() &&
        InGeometry.IsUnderLocation(InMouseEvent.GetScreenSpacePosition()) &&
        !ProfessionDetailPanel->GetCachedGeometry().IsUnderLocation(InMouseEvent.GetScreenSpacePosition()))
    {
        if (GetPreviewStage())
        {
            PreviewDragUserIndex = InMouseEvent.GetUserIndex();
            return FReply::Handled().CaptureMouse(TakeWidget()).PreventThrottling();
        }
    }
    return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UCharacterCreationWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    // A quick second press must also begin a new rotation gesture.
    // 빠르게 두 번째로 누른 우클릭도 새 회전 드래그를 시작합니다.
    if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton) return NativeOnMouseButtonDown(InGeometry, InMouseEvent);
    return Super::NativeOnMouseButtonDoubleClick(InGeometry, InMouseEvent);
}

FReply UCharacterCreationWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (PreviewDragUserIndex != INDEX_NONE && InMouseEvent.GetUserIndex() == PreviewDragUserIndex && InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
    {
        PreviewDragUserIndex = INDEX_NONE;
        return FReply::Handled().ReleaseMouseCapture();
    }
    return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

FReply UCharacterCreationWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (PreviewDragUserIndex == INDEX_NONE || InMouseEvent.GetUserIndex() != PreviewDragUserIndex) return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
    if (!IsActivated() || DetailSlot == INDEX_NONE || !InMouseEvent.IsMouseButtonDown(EKeys::RightMouseButton))
    {
        PreviewDragUserIndex = INDEX_NONE;
        return FReply::Handled().ReleaseMouseCapture();
    }
    if (AMainMenuPreviewStage* Stage = GetPreviewStage())
    {
        const FVector2D LocalDelta = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()) - InGeometry.AbsoluteToLocal(InMouseEvent.GetLastScreenSpacePosition());
        Stage->RotateFocusedPreview(LocalDelta.X * PreviewRotationSensitivity);
    }
    return FReply::Handled();
}

void UCharacterCreationWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
    PreviewDragUserIndex = INDEX_NONE;
    Super::NativeOnMouseCaptureLost(CaptureLostEvent);
}

void UCharacterCreationWidget::StopPreviewRotation()
{
    const int32 UserIndex = PreviewDragUserIndex;
    PreviewDragUserIndex = INDEX_NONE;
    // Release only this gesture's cursor capture when the details close or the widget is removed.
    // 상세창을 닫거나 위젯을 제거하면 이 드래그가 소유한 커서 캡처만 해제합니다.
    if (UserIndex != INDEX_NONE && FSlateApplication::IsInitialized() && HasMouseCaptureByUser(UserIndex))
    {
        if (const TSharedPtr<FSlateUser> SlateUser = FSlateApplication::Get().GetUser(UserIndex)) SlateUser->ReleaseCursorCapture();
    }
}

void UCharacterCreationWidget::SaveSlotDetails()
{
    if (!bDetailEditable || DetailSlot == INDEX_NONE ||
        !IsSlotCreated(DetailSlot))
    {
        return;
    }
    const FString Name = ProfessionNameInput->GetText().ToString().TrimStartAndEnd();
    const int32 Index = ProfessionClassSelect->GetSelectedIndex();
    FProfessionDefinition Definition;
    if (Name.IsEmpty() || Name.Len() > 32)
    {
        ProfessionDetailError->SetText(FText::FromString(TEXT("이름은 1~32자로 입력해 주세요.")));
        UProjectUIAudio::Play(this, EProjectUISound::Error);
        return;
    }
    if (!GetAvailablePartyClassIds().IsValidIndex(Index) || !PartyDefinition ||
        !PartyDefinition->ResolveProfession(GetAvailablePartyClassIds()[Index], Definition))
    {
        ProfessionDetailError->SetText(FText::FromString(TEXT("직업 전투 설정을 확인해 주세요.")));
        UProjectUIAudio::Play(this, EProjectUISound::Error);
        return;
    }
    FText AppearanceError;
    if (Definition.AppearanceCatalog && !Definition.AppearanceCatalog->ValidateSelection(PendingAppearance, AppearanceError))
    {
        ProfessionDetailError->SetText(AppearanceError);
        UProjectUIAudio::Play(this, EProjectUISound::Error);
        return;
    }
    SetSlotCharacterName(DetailSlot, FText::FromString(Name));
    SetSlotClass(DetailSlot, GetAvailablePartyClassIds()[Index]);
    PartyDraft.SetAppearance(DetailSlot, PendingAppearance);
    UProjectUIAudio::Play(this, EProjectUISound::Confirm);
    CloseSlotDetails();
}

void UCharacterCreationWidget::CloseSlotDetails()
{
    StopPreviewRotation();
    const int32 PreviousSlot = DetailSlot;
    const bool bWasEditable = bDetailEditable;
    DetailSlot = INDEX_NONE;
    bDetailEditable = false;
    PendingAppearance = FCharacterAppearanceSelection();
    PendingClassId = NAME_None;
    bFaceZoom = false;
    if (AMainMenuPreviewStage* Stage = GetPreviewStage())
    {
        Stage->SetFaceZoom(false);
        Stage->ClearPreviewFocus();
    }
    if (bDetailReady)
    {
        AppearanceZoomLabel->SetText(FText::FromString(TEXT("얼굴 확대")));
        CharacterDetailScroll->ScrollWidgetIntoView(nullptr);
        ProfessionDetailPanel->SetVisibility(ESlateVisibility::Collapsed);
        ProfessionOverlay->SetVisibility(ESlateVisibility::Collapsed);
        if (PreviousSlot != INDEX_NONE) DetailUnderlyingRoot->SetVisibility(DetailUnderlyingVisibility);
    }
    if (IsSlotCreated(PreviousSlot)) UpdatePreviewStageSlot(PreviousSlot, PartyDraft.GetSlot(PreviousSlot)->ClassId);
    if (IsActivated() && SlotWidgets.IsValidIndex(PreviousSlot))
    {
        const FCharacterCreationSlotWidgets& Controls = SlotWidgets[PreviousSlot];
        UButton* Opener = bWasEditable ? Controls.Edit.Get() : Controls.ClassInfo.Get();
        if (Opener && Opener->IsVisible()) Opener->SetFocus();
    }
}

void UCharacterCreationWidget::NativeOnDeactivated()
{
    CloseSlotDetails();
    for (int32 Index = 0; Index < SlotClassIds.Num(); ++Index)
    {
        ClearPreviewStageSlot(Index);
    }
    for (FPreparedAppearance& Prepared : PreparedAppearances) Prepared = FPreparedAppearance();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PreviewReadyTimer);
    Super::NativeOnDeactivated();
}

void UCharacterCreationWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    // A new visit starts a fresh draft even when CommonUI reuses the widget instance.
    // CommonUI가 위젯 인스턴스를 재사용해도 재진입 시 새 파티 초안으로 시작합니다.
    InitializeClassSlots();
    RefreshClassSlotWidgets();
    for (int32 Index = 0; Index < FCharacterPartyDraft::Capacity; ++Index) PrepareAppearance(Index);
}

void UCharacterCreationWidget::NativeDestruct()
{
    StopPreviewRotation();
    Super::NativeDestruct();
}
