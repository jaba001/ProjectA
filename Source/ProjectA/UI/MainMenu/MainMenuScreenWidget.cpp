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
    Button_ConvertToSolo->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleConvertToSoloClicked);
    Button_ResumeSolo->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleResumeSoloClicked);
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
    }
    Super::NativeOnDeactivated();
}

void UMainMenuScreenWidget::RefreshResumeActions()
{
    RefreshProfile();
    RefreshSavedActions();
    if (!ManagedResumePanel || !Text_ManagedResume
        || !Button_ConvertToSolo || !Button_ResumeSolo) return;
    const URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const bool bSelected = Run && Run->GetManagedResumeTarget().IsValid();
    ManagedResumePanel->SetVisibility(bSelected ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    Button_ConvertToSolo->SetIsEnabled(false);
    Button_ResumeSolo->SetIsEnabled(false);
    Button_ConvertToSolo->SetVisibility(ESlateVisibility::Collapsed);
    Button_ResumeSolo->SetVisibility(ESlateVisibility::Collapsed);
    if (!bSelected) return;
    const AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    FManagedRunPreview Preview;
    FText Error;
    if (!Controller || !Controller->GetManagedResumePreview(Preview, Error))
    {
        Text_ManagedResume->SetText(Error);
        return;
    }
    if (Preview.Phase == ERunPhase::Complete || Preview.Phase == ERunPhase::Defeat)
    {
        Text_ManagedResume->SetText(FText::FromString(TEXT("종료된 파티 진행입니다.")));
        return;
    }
    if (!Preview.Participation.HumanParticipants.Contains(Run->GetLocalCaller()))
    {
        Text_ManagedResume->SetText(FText::FromString(TEXT("본인 캐릭터가 이미 AI로 전환된 진행입니다. 해당 Run에서는 인간 조작으로 복귀할 수 없습니다.")));
        return;
    }
    const FRunParticipantData* Participant = Preview.Identity.OriginalParticipants.FindByPredicate([Run](const FRunParticipantData& Entry) { return Entry.AccountId == Run->GetLocalCaller(); });
    if (!Participant) return;
    const bool bConvert = Preview.Participation.HumanParticipants.Num() > 1;
    const FText Summary = bConvert
        ? FText::FromString(TEXT("파티 저장 · 본인 {0}번\n\n본인이 Host가 되어 이어갑니다. 나머지 캐릭터는 이 Run이 끝날 때까지 AI로 유지되며, 돌아와도 직접 조작할 수 없습니다."))
        : FText::FromString(TEXT("파티 저장 · 본인 {0}번\n\n본인 캐릭터로 이어갑니다. 나머지 캐릭터는 계속 AI가 조작합니다."));
    Text_ManagedResume->SetText(FText::Format(Summary, FText::AsNumber(Participant->JoinOrdinal)));
    Button_ConvertToSolo->SetVisibility(bConvert ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    Button_ConvertToSolo->SetIsEnabled(bConvert);
    Button_ResumeSolo->SetVisibility(bConvert ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    Button_ResumeSolo->SetIsEnabled(!bConvert);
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

void UMainMenuScreenWidget::HandleConvertToSoloClicked()
{
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        FText Error;
        if (!Controller->ConvertManagedRunToSolo(Error))
        {
            RefreshResumeActions();
            if (Text_ManagedResume) Text_ManagedResume->SetText(Error);
        }
    }
}

void UMainMenuScreenWidget::HandleResumeSoloClicked()
{
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        FText Error;
        if (!Controller->ContinueManagedSoloRun(Error))
        {
            RefreshResumeActions();
            if (Text_ManagedResume) Text_ManagedResume->SetText(Error);
        }
    }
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
