#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Controller/MainMenuPlayerController.h"
#include "Engine/GameInstance.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Game/Online/SteamDevelopmentSubsystem.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Layout/WidgetPath.h"
#include "Misc/ConfigCacheIni.h"
#include "ProjectA.h"
#include "UI/MainMenu/EncyclopediaWidget.h"
#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/MainMenu/MainMenuRootWidget.h"
#include "UI/MainMenu/OptionsWidget.h"
#include "UI/MainMenu/RunSurrenderWidget.h"

namespace
{
    const TCHAR* const NameSection = TEXT("ProjectA.LocalProfile");
    const TCHAR* const NameKey = TEXT("DisplayName");

    FString SingleLineName(FString Name)
    {
        Name.ReplaceCharInline(TEXT('\r'), TEXT(' '));
        Name.ReplaceCharInline(TEXT('\n'), TEXT(' '));
        Name.ReplaceCharInline(TEXT('\t'), TEXT(' '));
        Name.TrimStartAndEndInline();
        return Name;
    }
}

void UMainMenuScreenWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UProjectUIAudio::BindControls(WidgetTree);

    if (!Image_Background || !Text_Title || !Button_NewGame || !Button_Continue || !Button_Surrender || !Button_Encyclopedia
        || !Button_Options || !Button_Quit || !SaveStatusPanel || !SaveStatus || !ManagedResumePanel || !Text_ManagedResume || !Button_ConvertToSolo || !Button_ResumeSolo)
    {
        UE_LOG(LogProjectA, Warning, TEXT("메인 메뉴 위젯 바인딩이 없습니다. WBP_MainMenuScreenWidget을 확인해 주세요."));
        return;
    }

    Button_NewGame->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleNewGameClicked);
    Button_Continue->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleContinueClicked);
    Button_Surrender->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleSurrenderClicked);
    Button_Encyclopedia->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleEncyclopediaClicked);
    Button_Options->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleOptionsClicked);
    Button_Quit->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleQuitClicked);
    Button_ConvertToSolo->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandlePartyAction);
    Button_ResumeSolo->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleNextPartyOption);
    if (EditProfileName && ProfileNameInput)
    {
        EditProfileName->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::BeginNameEdit);
        ProfileNameInput->OnTextCommitted.AddUniqueDynamic(this, &UMainMenuScreenWidget::CommitName);
    }
    MenuActions = {Button_Continue, Button_Surrender, Button_NewGame, Button_Encyclopedia, Button_Options, Button_Quit};
    for (UButton* Button : MenuActions)
    {
        Button->OnHovered.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleActionHovered);
    }
}

UWidget* UMainMenuScreenWidget::NativeGetDesiredFocusTarget() const
{
    return Button_Continue && Button_Continue->GetIsEnabled() ? Button_Continue.Get() : Button_NewGame.Get();
}

void UMainMenuScreenWidget::HandleActionHovered()
{
    if (!IsActivated()) return;
    for (UButton* Button : MenuActions)
    {
        if (Button && Button->IsHovered())
        {
            HighlightAction(Button);
            Button->SetUserFocus(GetOwningPlayer());
            return;
        }
    }
}

void UMainMenuScreenWidget::NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent)
{
    Super::NativeOnFocusChanging(PreviousFocusPath, NewWidgetPath, InFocusEvent);
    if (!IsActivated() || !NewWidgetPath.IsValid()) return;
    for (UButton* Button : MenuActions)
    {
        if (Button && NewWidgetPath.ContainsWidget(Button->GetCachedWidget().Get()))
        {
            if (InFocusEvent.GetCause() == EFocusCause::Navigation) UProjectUIAudio::Play(this, EProjectUISound::Hover);
            HighlightAction(Button);
            return;
        }
    }
}

void UMainMenuScreenWidget::HighlightAction(UButton* Selected)
{
    // The designer owns both colors and all artwork. Keep the hidden ornaments' space while moving the selection.
    // 색상과 그림은 디자이너에서 지정하며 선택이 이동해도 숨긴 장식의 공간을 유지합니다.
    for (UButton* Button : MenuActions)
    {
        if (!Button) continue;
        FString Action = Button->GetName();
        Action.RemoveFromStart(TEXT("Button_"));
        const bool bSelected = Button == Selected;
        const FButtonStyle& Style = Button->GetStyle();
        if (UTextBlock* Label = Cast<UTextBlock>(GetWidgetFromName(*(TEXT("Text_") + Action)))) Label->SetColorAndOpacity(bSelected ? Style.HoveredForeground : Style.NormalForeground);
        for (const TCHAR* Prefix : {TEXT("Image_Marker_"), TEXT("Image_Rule_")})
        {
            if (UWidget* Ornament = GetWidgetFromName(*(Prefix + Action))) Ornament->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
        }
    }
}

void UMainMenuScreenWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (!Run->GetLocalRatingProfileSlot().IsEmpty()) GConfig->GetString(NameSection, NameKey, LocalDisplayName, GGameUserSettingsIni);
    LocalDisplayName = SingleLineName(LocalDisplayName);
    if (LocalDisplayName.IsEmpty()) LocalDisplayName = TEXT("모험가");
    Run->OnRunStateChanged.RemoveAll(this);
    Run->OnRunStateChanged.AddUObject(this, &UMainMenuScreenWidget::RefreshResumeActions);
    UDevelopmentCoopSubsystem* Coop = GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>();
    Coop->OnManagedJoinFailed.RemoveAll(this);
    Coop->OnManagedJoinFailed.AddUObject(this, &UMainMenuScreenWidget::RefreshResumeActions);
    // Settle before the profile is drawn so the menu shows the rating of the Run that just ended.
    // 방금 끝난 Run의 평점을 보여 주도록 프로필을 표시하기 전에 정산합니다.
    FText RatingError;
    const bool bRatingSettled = Run->RetryPendingRating(RatingError);
    RefreshResumeActions();
    if (!bRatingSettled) ShowSaveStatus(RatingError);
    RequestRefreshFocus();
}

void UMainMenuScreenWidget::RefreshProfile()
{
    if (!ProfileName || !ProfileRating || !ProfileRank
        || !ProfileEmblem || !EditProfileName || !ProfileNameInput)
    {
        UE_LOG(LogProjectA, Warning, TEXT("WBP_MainMenuScreenWidget의 플레이어 프로필 바인딩을 확인해 주세요."));
        return;
    }

    // A platform nickname is display-only. It never identifies a save, a party member or a rating profile.
    // 플랫폼 닉네임은 표시 전용이며 저장, 파티원이나 평점 프로필 식별에 쓰지 않습니다.
    const USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>();
    const FString Nickname = Steam ? SingleLineName(Steam->GetLocalNickname()) : FString();
    ProfileName->SetText(FText::FromString(Nickname.IsEmpty() ? LocalDisplayName : Nickname));
    if (!Nickname.IsEmpty()) ProfileNameInput->SetVisibility(ESlateVisibility::Collapsed);
    EditProfileName->SetVisibility(Nickname.IsEmpty() && !ProfileNameInput->IsVisible() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    ProfileName->SetVisibility(ProfileNameInput->IsVisible() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);

    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    FText Error;
    int32 Rating = 0;
    if (!Run->ReadPlayerRating(Rating, Error))
    {
        ProfileEmblem->SetVisibility(ESlateVisibility::Collapsed);
        ProfileRank->SetVisibility(ESlateVisibility::Collapsed);
        ProfileRating->SetText(FText::FromString(Error.IsEmpty() ? TEXT("MMR —") : TEXT("MMR 불러오기 실패")));
        if (!Error.IsEmpty()) UE_LOG(LogProjectA, Warning, TEXT("%s"), *Error.ToString());
        return;
    }
    const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
    const int32 Tier = Rules.GetRank(Rating).TierIndex;
    ProfileRating->SetText(FText::Format(FText::FromString(TEXT("MMR {0}")), FText::AsNumber(Rating)));
    ProfileRank->SetText(Rules.GetRankText(Rating));
    ProfileRank->SetVisibility(ESlateVisibility::HitTestInvisible);
    const bool bHasEmblem = ProfileEmblem->GetChildAt(Tier) != nullptr;
    ProfileEmblem->SetVisibility(bHasEmblem ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (bHasEmblem) ProfileEmblem->SetActiveWidgetIndex(Tier);
    else UE_LOG(LogProjectA, Warning, TEXT("메인 메뉴에 계급 %d의 문장이 없습니다."), Tier);
}

void UMainMenuScreenWidget::BeginNameEdit()
{
    if (!ProfileName || !ProfileNameInput) return;
    ProfileNameInput->SetText(ProfileName->GetText());
    ProfileName->SetVisibility(ESlateVisibility::Collapsed);
    EditProfileName->SetVisibility(ESlateVisibility::Collapsed);
    ProfileNameInput->SetVisibility(ESlateVisibility::Visible);
    ProfileNameInput->SetUserFocus(GetOwningPlayer());
}

void UMainMenuScreenWidget::CommitName(const FText& Text, ETextCommit::Type Method)
{
    if (!ProfileNameInput->IsVisible()) return;
    const FString Name = SingleLineName(Text.ToString());
    const USteamDevelopmentSubsystem* Steam = GetGameInstance()->GetSubsystem<USteamDevelopmentSubsystem>();
    if (Method == ETextCommit::OnEnter && !Name.IsEmpty()
        && (!Steam || Steam->GetLocalNickname().IsEmpty()))
    {
        LocalDisplayName = Name;
        UProjectUIAudio::Play(this, EProjectUISound::Confirm);
        // Keep isolated review slots out of the player's persistent settings.
        // 별도 검증 슬롯에서는 사용자의 영구 설정에 기록하지 않습니다.
        if (!GetGameInstance()->GetSubsystem<URunStateSubsystem>()->GetLocalRatingProfileSlot().IsEmpty())
        {
            GConfig->SetString(NameSection, NameKey, *LocalDisplayName, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
        }
    }
    ProfileNameInput->SetVisibility(ESlateVisibility::Collapsed);
    RefreshProfile();
    if (Method == ETextCommit::OnEnter || Method == ETextCommit::OnCleared) RequestRefreshFocus();
}

void UMainMenuScreenWidget::ShowSaveStatus(const FText& Message)
{
    if (!SaveStatus || !SaveStatusPanel) return;
    SaveStatus->SetText(Message);
    SaveStatusPanel->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UMainMenuScreenWidget::RefreshSavedActions()
{
    if (MenuActions.IsEmpty()) return;
    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    FText Error;
    const bool bCanContinue = Run && Run->CanContinueStandaloneSavedRun(Error);
    Button_Continue->SetIsEnabled(bCanContinue);
    Button_Continue->SetVisibility(bCanContinue ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    // A resumable run must be continued or surrendered first. An unreadable or finished save never blocks a new game.
    // 이어갈 수 있는 여정은 먼저 이어하거나 항복해야 하며, 읽을 수 없거나 종료된 저장은 새 게임을 막지 않습니다.
    Button_NewGame->SetIsEnabled(!bCanContinue);
    Button_NewGame->SetVisibility(bCanContinue ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);

    FString Token;
    FText SurrenderError;
    const AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    const bool bCanSurrender = bCanContinue && Controller
        && Controller->GetSurrenderToken(Token, SurrenderError);
    Button_Surrender->SetIsEnabled(bCanSurrender);
    Button_Surrender->SetVisibility(bCanContinue ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    Button_Surrender->SetToolTipText(bCanSurrender ? FText::FromString(TEXT("확인 후 저장된 싱글플레이 여정을 포기합니다.")) : SurrenderError);

    // A first launch has no status strip. Keep the actual refusal reason for an incompatible or unreadable save.
    // 첫 실행에는 안내 띠를 숨기고, 호환되지 않거나 읽을 수 없는 저장은 실제 거부 사유를 표시합니다.
    FText Status;
    if (bCanContinue) Status = FText::FromString(TEXT("새 게임은 진행 중인 여정을 항복한 뒤 시작할 수 있습니다."));
    else if (Run && Run->HasCheckpointFile()) Status = Error;
    const FText& DevelopmentStatus = GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->GetStatus();
    ShowSaveStatus(DevelopmentStatus.IsEmpty() ? Status : DevelopmentStatus);
    HighlightAction(bCanContinue ? Button_Continue.Get() : Button_NewGame.Get());
}

void UMainMenuScreenWidget::NativeOnDeactivated()
{
    if (UGameInstance* Instance = GetGameInstance())
    {
        if (URunStateSubsystem* Run = Instance->GetSubsystem<URunStateSubsystem>()) Run->OnRunStateChanged.RemoveAll(this);
        if (UDevelopmentCoopSubsystem* Coop = Instance->GetSubsystem<UDevelopmentCoopSubsystem>()) Coop->OnManagedJoinFailed.RemoveAll(this);
    }
    Super::NativeOnDeactivated();
}

void UMainMenuScreenWidget::RefreshResumeActions()
{
    RefreshProfile();
    RefreshSavedActions();
    if (!ManagedResumePanel || !Text_ManagedResume
        || !Button_ConvertToSolo || !Button_ResumeSolo) return;
    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    const FGuid Selected = PartySaves.IsValidIndex(PartySaveIndex) ? PartySaves[PartySaveIndex].Stamp.RunId : Run->GetManagedResumeTarget();
    PartySaves = Run->FindManagedTownRuns();
    const AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    FManagedRunPreview Explicit;
    FText Error;
    if (PartySaves.IsEmpty() && Controller && Controller->GetManagedResumePreview(Explicit, Error)
        && Explicit.Phase != ERunPhase::Complete && Explicit.Phase != ERunPhase::Defeat) PartySaves.Add(MoveTemp(Explicit));
    PartySaveIndex = FMath::Max(0, PartySaves.IndexOfByPredicate([Selected](const FManagedRunPreview& Entry) { return Entry.Stamp.RunId == Selected; }));
    PartyChoiceIndex = INDEX_NONE;
    bConfirmPartyChange = false;
    RenderManagedParty();
}

void UMainMenuScreenWidget::RenderManagedParty()
{
    const bool bShow = PartySaves.IsValidIndex(PartySaveIndex);
    ManagedResumePanel->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (!bShow) return;
    const FManagedRunPreview& Entry = PartySaves[PartySaveIndex];
    const auto* Coop = GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>();
    const auto& Caller = GetGameInstance()->GetSubsystem<URunStateSubsystem>()->GetLocalCaller();
    const auto* Me = Entry.Identity.OriginalParticipants.FindByPredicate([&](const FRunParticipantData& Player) { return Player.AccountId == Caller; });
    PartyChoices = FManagedTownChoice::Build(Entry, Caller, Coop->UsesManagedRooms());
    const FString Location = Entry.TownName.IsEmpty() ? TEXT("여정") : Entry.TownName.ToString();
    FString Info = FString::Printf(TEXT("파티 저장  %d / %d   ·   %s\n%s  ·  %d구간\n%s  ·  나 %d번"),
        PartySaveIndex + 1, PartySaves.Num(), *Entry.Stamp.RunId.ToString(EGuidFormats::Digits).Left(6), *Location,
        Entry.CompletedNodeCount / 2 + 1, *Entry.CharacterName.ToString(), Me ? Me->JoinOrdinal : 0);
    FString Action = TEXT("이어하기 선택");
    FString Next = PartySaveIndex + 1 < PartySaves.Num() ? TEXT("다음 파티 저장") : TEXT("목록 새로고침");
    if (PartyChoices.IsEmpty()) Info += TEXT("\n\n내 캐릭터가 AI로 전환되어 이 여정에 다시 참가할 수 없습니다.");
    else if (!PartyChoices.IsValidIndex(PartyChoiceIndex))
    {
        Info += FString::Printf(TEXT("\n\n원래 %d명 중 직접 조작 %d명"), Entry.Identity.OriginalParticipants.Num(), Entry.Participation.HumanParticipants.Num());
        Info += PartyChoices.Num() == 1 ? TEXT("\n본인 캐릭터로 이어갑니다.") : TEXT("\n함께할 인원과 이어갈 방법을 고르세요.");
    }
    else
    {
        const auto& Choice = PartyChoices[PartyChoiceIndex];
        Info += FString::Printf(TEXT("\n\n재개 방법  %d / %d\n%s"), PartyChoiceIndex + 1, PartyChoices.Num(), *Choice.Description);
        if (bConfirmPartyChange) Info += TEXT("\n\nAI 전환을 확정할까요?");
        Action = bConfirmPartyChange ? TEXT("AI 전환 확정 후 시작") : Choice.Button;
        Next = bConfirmPartyChange ? TEXT("취소") : PartyChoiceIndex + 1 < PartyChoices.Num() ? TEXT("다른 방법 보기") : TEXT("저장 목록으로");
    }
    Text_ManagedResume->SetText(FText::FromString(Info));
    Button_ConvertToSolo->SetVisibility(PartyChoices.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    Button_ResumeSolo->SetVisibility(ESlateVisibility::Visible);
    Button_ConvertToSolo->SetIsEnabled(!Coop->IsPending());
    Button_ResumeSolo->SetIsEnabled(!Coop->IsPending());
    if (UTextBlock* MainLabel = Cast<UTextBlock>(Button_ConvertToSolo->GetContent())) MainLabel->SetText(FText::FromString(Action));
    if (UTextBlock* NextLabel = Cast<UTextBlock>(Button_ResumeSolo->GetContent())) NextLabel->SetText(FText::FromString(Next));
}

void UMainMenuScreenWidget::HandleEncyclopediaClicked()
{
    if (!IsActivated()) return;
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        UClass* Screen = LoadClass<UEncyclopediaWidget>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/UI/Encyclopedia/WBP_Encyclopedia.WBP_Encyclopedia_C"));
        if (!Screen)
        {
            UE_LOG(LogProjectA, Warning, TEXT("백과사전 화면을 불러올 수 없습니다."));
            return;
        }
        if (UMainMenuRootWidget* Root = Controller->GetMainMenuRootWidget()) Root->PushMenuScreen(Screen);
    }
}

void UMainMenuScreenWidget::HandleNewGameClicked()
{
    RequestNewGame();
}

void UMainMenuScreenWidget::HandleContinueClicked()
{
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        FText Error;
        if (!Controller->ContinueSavedGame(Error))
        {
            ShowSaveStatus(Error);
        }
    }
}

void UMainMenuScreenWidget::HandleSurrenderClicked()
{
    AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    UMainMenuRootWidget* Root = Controller ? Controller->GetMainMenuRootWidget() : nullptr;
    FString Token;
    FText Error;
    if (!Root || !Controller->GetSurrenderToken(Token, Error))
    {
        RefreshSavedActions();
        ShowSaveStatus(Error);
        return;
    }
    if (URunSurrenderWidget* Confirmation = Cast<URunSurrenderWidget>(Root->PushModalScreen(URunSurrenderWidget::StaticClass())))
    {
        Confirmation->ConfigureConfirmation(Token);
        Confirmation->OnSurrendered.RemoveAll(this);
        Confirmation->OnSurrendered.AddUObject(this, &UMainMenuScreenWidget::HandleSurrendered);
    }
}

void UMainMenuScreenWidget::HandleSurrendered()
{
    RefreshResumeActions();
    RequestRefreshFocus();
    ShowSaveStatus(FText::FromString(TEXT("현재 여정을 포기했습니다. 게임 시작에서 새 여정을 만들 수 있습니다.")));
}

void UMainMenuScreenWidget::HandlePartyAction()
{
    auto* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    if (!Controller || !PartySaves.IsValidIndex(PartySaveIndex) || PartyChoices.IsEmpty()) return;
    if (PartyChoiceIndex == INDEX_NONE)
    {
        PartyChoiceIndex = 0;
        RenderManagedParty();
        return;
    }
    if (!PartyChoices.IsValidIndex(PartyChoiceIndex)) return;
    const FManagedTownChoice Choice = PartyChoices[PartyChoiceIndex];
    if (Choice.bConvertsToAI && !bConfirmPartyChange)
    {
        bConfirmPartyChange = true;
        RenderManagedParty();
        return;
    }
    const FManagedRunPreview Shown = PartySaves[PartySaveIndex];
    FText Error;
    if (!Controller->ResumeManagedParty(Shown, Choice, Error))
    {
        RefreshResumeActions();
        ShowSaveStatus(Error);
    }
    else if (Choice.bJoin)
    {
        Text_ManagedResume->SetText(FText::FromString(TEXT("선택한 파티의 방에 접속하고 있습니다.")));
        Button_ConvertToSolo->SetIsEnabled(false);
        Button_ResumeSolo->SetIsEnabled(false);
    }
}

void UMainMenuScreenWidget::HandleNextPartyOption()
{
    if (bConfirmPartyChange) bConfirmPartyChange = false;
    else if (PartyChoiceIndex != INDEX_NONE)
    {
        if (++PartyChoiceIndex >= PartyChoices.Num()) PartyChoiceIndex = INDEX_NONE;
    }
    else if (++PartySaveIndex >= PartySaves.Num())
    {
        PartySaveIndex = 0;
        RefreshResumeActions();
        return;
    }
    RenderManagedParty();
}

void UMainMenuScreenWidget::HandleOptionsClicked()
{
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        if (UClass* Screen = UOptionsWidget::LoadScreenClass()) Controller->GetMainMenuRootWidget()->PushMenuScreen(Screen);
    }
}

void UMainMenuScreenWidget::HandleQuitClicked()
{
    RequestQuitGame();
}

void UMainMenuScreenWidget::RequestNewGame()
{
    AMainMenuPlayerController* MainMenuPlayerController = Cast<AMainMenuPlayerController>(GetOwningPlayer());

    if (!MainMenuPlayerController)
    {
        UE_LOG(LogProjectA, Warning, TEXT("RequestNewGame failed because owning player is not AMainMenuPlayerController."));
        return;
    }

    // Check the save again because it can change after the buttons were refreshed.
    // 버튼을 갱신한 뒤 저장이 바뀔 수 있으므로 다시 확인합니다.
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    FText Error;
    if (Run && Run->CanContinueStandaloneSavedRun(Error))
    {
        RefreshSavedActions();
        RequestRefreshFocus();
        return;
    }
    // Refuse here rather than after the party has been built.
    // 파티를 다 만든 뒤가 아니라 여기서 먼저 알립니다.
    if (Run && !Run->RetryPendingRating(Error))
    {
        ShowSaveStatus(Error);
        return;
    }

    if (UMainMenuRootWidget* Root = MainMenuPlayerController->GetMainMenuRootWidget()) Root->PushMenuScreen(UGameModeSelectionWidget::StaticClass());
}

void UMainMenuScreenWidget::RequestQuitGame()
{
    UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}
