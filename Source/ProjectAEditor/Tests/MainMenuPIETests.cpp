#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Components/Viewport.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Controller/MainMenuPlayerController.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "FXSystemComponent.h"
#include "Game/Rating/PlayerRatingProfile.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunSaveGame.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "PlayInEditorDataTypes.h"
#include "RenderingThread.h"
#include "RunEncounterPIEHelpers.h"
#include "Tests/AutomationEditorCommon.h"
#include "TodoReviewWindowPlacement.h"
#include "UI/Gameplay/TownLoadingScreen.h"
#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/MainMenu/EncyclopediaWidget.h"
#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/MainMenu/MainMenuPreviewStage.h"
#include "UI/MainMenu/MainMenuRootWidget.h"
#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "UI/MainMenu/OptionsWidget.h"
#include "UI/MainMenu/RunSurrenderWidget.h"
#include "UI/Theme/SkillIconSet.h"
#include "UiTextLayoutAudit.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"
#include "WidgetBlueprint.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

namespace MainMenuPIE
{
    enum class EStep : uint8
    {
        Start,
        EmptyMenu,
        Focus,
        Options,
        BackFromOptions,
        Encyclopedia,
        EquipmentList,
        EquipmentDescription,
        Staff,
        Fireball,
        Impact,
        Repeat,
        ReturnToItem,
        MonsterSkills,
        SkillFilter,
        SampleEffect,
        BackFromEncyclopedia,
        Mode,
        BackFromMode,
        SinglePlayer,
        Party,
        FirstTown,
        Restart,
        SavedMenu,
        Surrender,
        Cancelled,
        RestoredTown,
        TownOptions,
        Teardown
    };

    bool HasPIE()
    {
        for (const FWorldContext& Context : GEngine->GetWorldContexts()) if (Context.WorldType == EWorldType::PIE) return true;
        return GEditor->PlayWorld != nullptr;
    }

    // Start a real run in an empty slot and reopen the menu in a fresh game instance before continuing.
    // 빈 슬롯에 실제 진행을 만든 뒤 새 게임 인스턴스에서 메뉴를 다시 열어 이어하기를 확인합니다.
    class FReview final : public IAutomationLatentCommand
    {
    public:
        FReview(FAutomationTestBase* InTest, FString InSlot, FString InOutput) : Test(InTest), Slot(MoveTemp(InSlot)), Output(MoveTemp(InOutput)) {}

        virtual bool Update() override
        {
            if (Step == EStep::Start) return Start();
            if (Step == EStep::Restart || Step == EStep::Teardown) return Finish();
            if (FPlatformTime::Seconds() - StepStart > 120.0)
            {
                Test->AddError(FString::Printf(TEXT("Main menu PIE timed out at step %d."), static_cast<int32>(Step)));
                return End();
            }
            UWorld* World = GEditor->PlayWorld;
            if (!World || !World->GetFirstPlayerController()) return false;
            if (Step == EStep::TownOptions)
            {
                if (!Warm()) return false;
                TArray<UUserWidget*> Screens;
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Screens, UOptionsWidget::StaticClass(), false);
                for (UUserWidget* Screen : Screens)
                {
                    if (!CastChecked<UOptionsWidget>(Screen)->IsActivated()) continue;
                    if (!Capture(World, TEXT("08_TownOptions"))) return End();
                    Click(Screen, TEXT("CloseOptionsButton"));
                    return End();
                }
                Test->AddError(TEXT("마을에서 O 키로 설정 화면을 열 수 없습니다."));
                return End();
            }
            if (Step == EStep::FirstTown || Step == EStep::RestoredTown) return CheckTown(World);
            AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(World->GetFirstPlayerController());
            UMainMenuRootWidget* Root = Controller ? Controller->GetMainMenuRootWidget() : nullptr;
            if (!Root || !Warm()) return false;
            UCommonActivatableWidgetStack* Main = Cast<UCommonActivatableWidgetStack>(Root->GetWidgetFromName(TEXT("MainStack")));
            UCommonActivatableWidgetStack* Flow = Cast<UCommonActivatableWidgetStack>(Root->GetWidgetFromName(TEXT("MenuStack")));
            UCommonActivatableWidgetStack* Modal = Cast<UCommonActivatableWidgetStack>(Root->GetWidgetFromName(TEXT("ModalStack")));
            if (!Test->TestTrue(TEXT("The menu exposes all three stacks."), Main && Flow
                && Modal)) return End();
            if (Step == EStep::Surrender)
            {
                URunSurrenderWidget* Confirmation = Cast<URunSurrenderWidget>(Modal->GetActiveWidget());
                if (!Confirmation || !Confirmation->IsActivated()) return false;
                if (!Capture(World, TEXT("07_Surrender"))) return End();
                return Advance(EStep::Cancelled, Click(Confirmation, TEXT("Button_SurrenderCancel")));
            }
            if (UCommonActivatableWidget* Screen = Flow->GetActiveWidget())
            {
                if (!Screen->IsActivated()) return false;
                if (!Test->TestFalse(TEXT("Submenus hide the main screen."), Main->IsVisible())) return End();
                if (!Test->TestTrue(TEXT("숨겨진 첫 화면이 하위 메뉴의 입력을 가로채지 않는다"), Main->GetActiveWidget() && !Main->GetActiveWidget()->IsVisible())) return End();
                return CheckFlow(World, Screen);
            }
            UMainMenuScreenWidget* Menu = Cast<UMainMenuScreenWidget>(Main->GetActiveWidget());
            if (Modal->GetActiveWidget() || !Main->IsVisible()) return false;
            if (!Menu || !Menu->IsActivated()) return false;
            if (!Test->TestTrue(TEXT("첫 화면으로 복귀하면 표시 상태 복원"), Menu->IsVisible())) return End();
            if (Step == EStep::EmptyMenu || Step == EStep::SavedMenu)
            {
                if (!TodoReviewWindowPlacement::Ensure(Test, World)) return End();
                RetainedViewport = World->GetGameViewport()->GetGameViewportWidget()->GetViewportInterface().Pin();
                const bool bSaved = Step == EStep::SavedMenu;
                if (!bProfileReady)
                {
                    if (!PrepareProfile(World, Menu, bSaved)) return End();
                    bProfileReady = true;
                    return Advance(Step);
                }
                if (!Capture(World, bSaved ? TEXT("06_Saved") : TEXT("01_Empty")) || !CheckTitle(Menu, bSaved)) return End();
                if (bSaved) return Advance(EStep::Surrender, Click(Menu, TEXT("Button_Surrender")));
                if (!CheckNameEdit(Menu)) return End();
                // Route a hover through Slate without moving the user's desktop cursor.
                // 사용자 마우스 위치를 옮기지 않고 Slate에 올림 이벤트를 전달합니다.
                UButton* Book = GetButton(Menu, TEXT("Button_Encyclopedia"));
                const FGeometry Geometry = Book->GetCachedGeometry();
                const FVector2D Center = Geometry.GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5));
                const FPointerEvent Hover(0, Center, Center, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
                Book->TakeWidget()->OnMouseEnter(Geometry, Hover);
                const bool bHighlighted = CheckMarkers(Menu, TEXT("Encyclopedia"));
                Book->TakeWidget()->OnMouseLeave(Hover);
                if (!bHighlighted) return End();
                GetButton(Menu, TEXT("Button_Options"))->SetUserFocus(Controller);
                return Advance(EStep::Focus);
            }
            if (Step == EStep::Focus)
            {
                UButton* Options = GetButton(Menu, TEXT("Button_Options"));
                if (!Capture(World, TEXT("02_Focus"))) return End();
                if (!Test->TestTrue(TEXT("Settings receives keyboard focus."), Options && Options->HasUserFocus(Controller))) return End();
                if (!CheckMarkers(Menu, TEXT("Options"))) return End();
                const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
                const TSharedRef<SWidget> Button = Options->TakeWidget();
                Button->OnKeyDown(Options->GetCachedGeometry(), Enter);
                const FReply Reply = Button->OnKeyUp(Options->GetCachedGeometry(), Enter);
                return Advance(EStep::Options, Test->TestTrue(TEXT("Enter activates settings through Slate."), Reply.IsEventHandled()));
            }
            if (Step == EStep::BackFromOptions) return Advance(EStep::Encyclopedia, Click(Menu, TEXT("Button_Encyclopedia")));
            if (Step == EStep::BackFromEncyclopedia) return Advance(EStep::Mode, Click(Menu, TEXT("Button_NewGame")));
            if (Step == EStep::BackFromMode) return Advance(EStep::SinglePlayer, Click(Menu, TEXT("Button_NewGame")));
            if (Step == EStep::Cancelled)
            {
                FText Error;
                FString CurrentToken;
                const bool bUnchanged = Controller->GetSurrenderToken(CurrentToken, Error) && CurrentToken == SavedToken;
                if (!Test->TestTrue(TEXT("Cancelling surrender leaves the original checkpoint intact."), bUnchanged)) return End();
                return Advance(EStep::RestoredTown, Click(Menu, TEXT("Button_Continue")));
            }
            return false;
        }

    private:
        static UButton* GetButton(UUserWidget* Screen, FName Name)
        {
            return Cast<UButton>(Screen->GetWidgetFromName(Name));
        }

        bool Click(UUserWidget* Screen, FName Name)
        {
            UButton* Button = GetButton(Screen, Name);
            if (!Test->TestTrue(TEXT("Visible enabled button: ") + Name.ToString(), RunEncounterPIE::IsWidgetVisible(Button) && Button->GetIsEnabled())) return false;
            Button->OnClicked.Broadcast();
            return true;
        }

        bool PrepareProfile(UWorld* World, UMainMenuScreenWidget* Menu, bool bSaved)
        {
            URunStateSubsystem* Run = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
            if (!Test->TestTrue(TEXT("분리한 진행에서 기본 프로필에 접근하지 않는다"), Run->GetLocalRatingProfileSlot().IsEmpty())) return false;
            const FString RatingSlot = Slot + TEXT("_Rating");
            const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
            UTextBlock* Rating = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("ProfileRating")));
            UTextBlock* Rank = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("ProfileRank")));
            UWidgetSwitcher* Emblem = Cast<UWidgetSwitcher>(Menu->GetWidgetFromName(TEXT("ProfileEmblem")));
            if (!Test->TestTrue(TEXT("메인 메뉴 평점과 계급 위젯"), Rating && Rank
                && Emblem)) return false;
            if (!Test->TestTrue(TEXT("분리된 슬롯에서는 실제 평점을 표시하지 않는다"), Rating->GetText().ToString() == TEXT("MMR —") && !Emblem->IsVisible())) return false;
            if (!Test->TestFalse(TEXT("검증용 평점 슬롯은 비어 있다"), IFileManager::Get().FileExists(*FRunCheckpointStorage::GetSlotPath(RatingSlot)))) return false;
            FPlayerRatingProfile Profile;
            FText Error;
            if (bSaved)
            {
                if (!Test->TestTrue(TEXT("검증용 평점 정산"), PlayerRatingProfile::Settle(RatingSlot, Rules, RunId, 2275, Profile, Error))) return false;
                if (!Test->TestNotNull(TEXT("검증용 평점 저장 확인"), FRunCheckpointStorage::Load(RatingSlot, Error, &RatingToken))) return false;
            }
            Run->SetRatingProfileSlot(RatingSlot);
            Menu->RefreshResumeActions();
            const int32 Expected = bSaved ? Profile.Rating : Rules.InitialRating;
            Test->TestEqual(TEXT("메뉴에 현재 평점을 표시한다"), Rating->GetText().ToString(), FString(TEXT("MMR ")) + FText::AsNumber(Expected).ToString());
            Test->TestTrue(TEXT("평점의 계급명이 일치한다"), Rank->GetText().EqualTo(Rules.GetRankText(Expected)));
            Test->TestTrue(TEXT("평점의 문장이 일치한다"), Emblem->IsVisible() && Emblem->GetActiveWidgetIndex() == Rules.GetRank(Expected).TierIndex);
            return Test->TestEqual(TEXT("조회만으로 저장을 만들지 않는다"), IFileManager::Get().FileExists(*FRunCheckpointStorage::GetSlotPath(RatingSlot)), bSaved);
        }

        bool CheckNameEdit(UMainMenuScreenWidget* Menu)
        {
            UTextBlock* Name = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("ProfileName")));
            UEditableTextBox* Input = Cast<UEditableTextBox>(Menu->GetWidgetFromName(TEXT("ProfileNameInput")));
            if (!Test->TestTrue(TEXT("오프라인 기본 이름과 이름 입력란"), Name && Input
                && Name->GetText().ToString() == TEXT("모험가"))) return false;
            if (!Click(Menu, TEXT("EditProfileName")) || !Test->TestTrue(TEXT("이름 입력란이 열린다"), Input->IsVisible())) return false;
            Input->OnTextCommitted.Broadcast(FText::FromString(TEXT("  밀밭의 모험가  ")), ETextCommit::OnEnter);
            Test->TestEqual(TEXT("입력한 로컬 이름을 표시한다"), Name->GetText().ToString(), FString(TEXT("밀밭의 모험가")));
            if (!Click(Menu, TEXT("EditProfileName"))) return false;
            Input->OnTextCommitted.Broadcast(FText::FromString(TEXT("취소")), ETextCommit::OnCleared);
            return Test->TestEqual(TEXT("취소하면 원래 이름을 유지한다"), Name->GetText().ToString(), FString(TEXT("밀밭의 모험가")));
        }

        bool CheckTitle(UMainMenuScreenWidget* Menu, bool bSaved)
        {
            UTextBlock* Title = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("Text_Title")));
            if (!Test->TestTrue(TEXT("The title is visible."), RunEncounterPIE::IsWidgetVisible(Title))) return false;
            UWidgetBlueprint* Designer = Cast<UWidgetBlueprint>(Menu->GetClass()->ClassGeneratedBy);
            const UTextBlock* Original = Designer ? Cast<UTextBlock>(Designer->WidgetTree->FindWidget(TEXT("Text_Title"))) : nullptr;
            if (!Test->TestTrue(TEXT("The designer has a title."), Original && !Original->GetText().IsEmpty())) return false;
            if (!Test->TestEqual(TEXT("The title keeps its authored spelling."), Title->GetText().ToString(), Original->GetText().ToString())) return false;
            for (const TCHAR* Name : {TEXT("Button_Encyclopedia"), TEXT("Button_Options"), TEXT("Button_Quit")})
            {
                UButton* Button = GetButton(Menu, Name);
                if (!Test->TestTrue(Name, RunEncounterPIE::IsWidgetVisible(Button) && Button->GetIsEnabled())) return false;
            }
            UButton* Resume = GetButton(Menu, TEXT("Button_Continue"));
            UButton* Surrender = GetButton(Menu, TEXT("Button_Surrender"));
            if (!Test->TestTrue(TEXT("Both saved-run controls are bound."), Resume && Surrender)) return false;
            if (!Test->TestEqual(TEXT("Continue is visible only with a checkpoint."), RunEncounterPIE::IsWidgetVisible(Resume), bSaved)) return false;
            if (!Test->TestEqual(TEXT("Surrender is visible only with a checkpoint."), RunEncounterPIE::IsWidgetVisible(Surrender), bSaved)) return false;
            if (!Test->TestEqual(TEXT("The status strip is absent on a clean first launch."), RunEncounterPIE::IsWidgetVisible(Menu->GetWidgetFromName(TEXT("SaveStatus"))), bSaved)) return false;
            UButton* NewGame = GetButton(Menu, TEXT("Button_NewGame"));
            if (!Test->TestTrue(TEXT("이어갈 저장이 없을 때만 새 게임을 시작할 수 있다"), NewGame && RunEncounterPIE::IsWidgetVisible(NewGame) != bSaved && NewGame->GetIsEnabled() != bSaved)) return false;
            if (bSaved)
            {
                const UCommonActivatableWidgetStack* Flow = Cast<UCommonActivatableWidgetStack>(CastChecked<AMainMenuPlayerController>(Menu->GetOwningPlayer())->GetMainMenuRootWidget()->GetWidgetFromName(TEXT("MenuStack")));
                Menu->RequestNewGame();
                if (!Test->TestTrue(TEXT("이어갈 저장이 있으면 새 게임 요청을 거절한다"), Flow && !Flow->GetActiveWidget())) return false;
            }
            UButton* Primary = bSaved ? Resume : NewGame;
            if (!Test->TestTrue(TEXT("The default action follows checkpoint availability."), Menu->GetDesiredFocusTarget() == Primary)) return false;
            return CheckMarkers(Menu, bSaved ? TEXT("Continue") : TEXT("NewGame"));
        }

        bool CheckMarkers(UMainMenuScreenWidget* Menu, FName Selected)
        {
            for (const TCHAR* Action : {TEXT("NewGame"), TEXT("Continue"), TEXT("Options"), TEXT("Encyclopedia"), TEXT("Surrender"), TEXT("Quit")})
            {
                const FName Name(*FString::Printf(TEXT("Image_Marker_%s"), Action));
                UImage* Marker = Cast<UImage>(Menu->GetWidgetFromName(Name));
                const ESlateVisibility Expected = Selected == Action ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
                if (!Test->TestTrue(TEXT("Menu selection marker: ") + Name.ToString(), Marker && Marker->GetVisibility() == Expected)) return false;
            }
            return true;
        }

        bool ClickChoice(UUserWidget* Screen, FName PanelName, const FString& Title)
        {
            UPanelWidget* Panel = CastChecked<UPanelWidget>(Screen->GetWidgetFromName(PanelName));
            for (UWidget* Child : Panel->GetAllChildren())
            {
                UEncyclopediaChoice* Choice = CastChecked<UEncyclopediaChoice>(Child);
                if (CastChecked<UTextBlock>(Choice->GetWidgetFromName(TEXT("Label")))->GetText().ToString() == Title) return Click(Choice, TEXT("Button"));
            }
            Test->AddError(TEXT("백과사전 버튼 누락 · ") + Title);
            return false;
        }

        bool EffectVisible(UViewport* View)
        {
            const double Time = View->GetViewportWorld()->GetTimeSeconds();
            if (EffectStart < 0.0) EffectStart = Time;
            return Time - EffectStart >= 0.19;
        }

        bool StartEffectSample(UUserWidget* Screen)
        {
            const TArray<FString> Names = {TEXT("서리 파쇄"), TEXT("번개 연결"), TEXT("휩쓸기"), TEXT("사격")};
            if (!Names.IsValidIndex(SampleIndex)) return Advance(EStep::BackFromEncyclopedia, Click(Screen, TEXT("Back")));
            UListView* List = CastChecked<UListView>(Screen->GetWidgetFromName(TEXT("List")));
            for (UObject* Object : List->GetListItems())
            {
                const FEncyclopediaEntry& Entry = CastChecked<UEncyclopediaListItem>(Object)->Entry;
                if (Entry.Title.ToString() != Names[SampleIndex]) continue;
                List->SetSelectedItem(Object);
                List->RequestScrollItemIntoView(Object);
                EffectStart = -1.0;
                return Advance(EStep::SampleEffect);
            }
            Test->AddError(TEXT("이펙트 샘플 누락 · ") + Names[SampleIndex]);
            return End();
        }

        bool CheckFlow(UWorld* World, UCommonActivatableWidget* Screen)
        {
            if (Step == EStep::Options && Screen->IsA<UOptionsWidget>())
            {
                if (!Capture(World, TEXT("03_Options"))) return End();
                UCheckBox* Sync = Cast<UCheckBox>(Screen->GetWidgetFromName(TEXT("VSyncCheck")));
                if (!Test->TestNotNull(TEXT("수직 동기화 스위치"), Sync)) return End();
                const bool bBefore = Sync->IsChecked();
                const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
                Sync->TakeWidget()->OnKeyDown(Sync->GetCachedGeometry(), Enter);
                Sync->TakeWidget()->OnKeyUp(Sync->GetCachedGeometry(), Enter);
                Test->TestTrue(TEXT("키보드로 수직 동기화 변경"), Sync->IsChecked() != bBefore);
                return Advance(EStep::BackFromOptions, Click(Screen, TEXT("CloseOptionsButton")));
            }
            if (Step == EStep::Encyclopedia && Screen->IsA<UEncyclopediaWidget>())
            {
                if (!CastChecked<UEncyclopediaWidget>(Screen)->IsCatalogReady()) return false;
                return Advance(EStep::EquipmentList);
            }
            if (Step == EStep::EquipmentList)
            {
                if (!Capture(World, TEXT("04_Encyclopedia"))) return End();
                UListView* List = CastChecked<UListView>(Screen->GetWidgetFromName(TEXT("List")));
                const auto Shield = List->GetListItems().FindByPredicate([](UObject* Object)
                {
                    return CastChecked<UEncyclopediaListItem>(Object)->Entry.Title.ToString() == TEXT("철테 방패");
                });
                if (!Test->TestNotNull(TEXT("The shield is listed in the equipment tab."), Shield)) return End();
                // Change selection in one frame so late icon requests must yield to the final item.
                // 같은 프레임에 여러 항목을 골라도 늦게 도착한 아이콘이 마지막 선택을 덮지 않아야 합니다.
                int32 SyncIcons = 0;
                const FDelegateHandle Handle = FCoreDelegates::OnSyncLoadPackage.AddLambda([&SyncIcons](const FString& PackageName)
                {
                    if (PackageName.Contains(TEXT("/ItemIcons/T_Item_"))) ++SyncIcons;
                });
                const auto& Objects = List->GetListItems();
                int32 Selected = 0;
                for (int32 Index = Objects.Num() - 1; Index >= 0 && Selected < 4; --Index)
                {
                    if (CastChecked<UEncyclopediaListItem>(Objects[Index])->Entry.ItemIcon.IsNone()) continue;
                    List->SetSelectedItem(Objects[Index]);
                    ++Selected;
                }
                List->SetSelectedItem(*Shield);
                FCoreDelegates::OnSyncLoadPackage.Remove(Handle);
                Test->TestEqual(TEXT("목록 끝에서 장비 네 개를 차례로 선택"), Selected, 4);
                Test->TestEqual(TEXT("백과사전에서 장비를 연달아 선택해도 아이콘을 동기로 읽지 않음"), SyncIcons, 0);
                return Advance(EStep::EquipmentDescription);
            }
            if (Step == EStep::EquipmentDescription && Screen->IsA<UEncyclopediaWidget>())
            {
                const FString Body = CastChecked<UTextBlock>(Screen->GetWidgetFromName(TEXT("DetailBody")))->GetText().ToString();
                const UImage* Icon = CastChecked<UImage>(Screen->GetWidgetFromName(TEXT("DetailIcon")));
                UObject* Resource = Icon->GetBrush().GetResourceObject();
                if (!Test->TestTrue(TEXT("방패 가격의 조건과 충전"), Body.Contains(TEXT("방패 가격")) && Body.Contains(TEXT("충전")))) return End();
                if (!Test->TestTrue(TEXT("철테 방패 전용 아이콘"), Resource && Resource->GetName() == TEXT("T_Item_Shield_White"))) return End();
                if (!Capture(World, TEXT("04b_Shield"))) return End();
                UEditableTextBox* Search = CastChecked<UEditableTextBox>(Screen->GetWidgetFromName(TEXT("Search")));
                Search->SetText(FText::FromString(TEXT("불씨 지팡이")));
                Search->OnTextChanged.Broadcast(Search->GetText());
                return Advance(EStep::Staff);
            }
            if (Step == EStep::Staff || Step == EStep::ReturnToItem)
            {
                const FString Title = CastChecked<UTextBlock>(Screen->GetWidgetFromName(TEXT("DetailTitle")))->GetText().ToString();
                const FString Query = CastChecked<UEditableTextBox>(Screen->GetWidgetFromName(TEXT("Search")))->GetText().ToString();
                if (!Test->TestTrue(TEXT("아이템 검색과 복귀"), Title == TEXT("불씨 지팡이") && Query == Title)) return End();
                if (Step == EStep::ReturnToItem)
                {
                    if (!Test->TestFalse(TEXT("아이템 복귀 시 이펙트 정리"), Screen->GetWidgetFromName(TEXT("PreviewBox"))->IsVisible() || FireballAnchor.IsValid())) return End();
                    if (!Click(Screen, TEXT("ClearQuery"))) return End();
                    UListView* List = CastChecked<UListView>(Screen->GetWidgetFromName(TEXT("List")));
                    if (!Test->TestTrue(TEXT("지우기 후 전체 목록 복원"), List->GetNumItems() > 1)) return End();
                    return Advance(EStep::MonsterSkills, ClickChoice(Screen, TEXT("TabBar"), TEXT("스킬")));
                }
                if (!Capture(World, TEXT("04c_Staff"))) return End();
                return Advance(EStep::Fireball, ClickChoice(Screen, TEXT("SkillLinks"), TEXT("불덩이")));
            }
            if (Step == EStep::Fireball || Step == EStep::SampleEffect)
            {
                if (!Test->TestFalse(TEXT("이펙트 선택 시 재생 버튼 없이 자동 시작"), GetButton(Screen, TEXT("Play"))->IsVisible())) return End();
                if (!Screen->GetWidgetFromName(TEXT("PreviewBox"))->IsVisible()) return false;
                UViewport* View = CastChecked<UViewport>(Screen->GetWidgetFromName(TEXT("Preview")));
                if (!Test->TestTrue(TEXT("격리된 스킬 이펙트 월드"), View->GetViewportWorld() && View->GetViewportWorld() != World)) return End();
                if (!EffectVisible(View)) return false;
            }
            if (Step == EStep::Fireball)
            {
                const FString Title = CastChecked<UTextBlock>(Screen->GetWidgetFromName(TEXT("DetailTitle")))->GetText().ToString();
                if (!Test->TestEqual(TEXT("연결된 액티브"), Title, FString(TEXT("불덩이")))) return End();
                const FSlateBrush& Brush = CastChecked<UImage>(Screen->GetWidgetFromName(TEXT("DetailIcon")))->GetBrush();
                const USkillIconSet* Icons = Cast<USkillIconSet>(USkillIconSet::DefaultPath().ResolveObject());
                const FSkillIconTile* Fire = Icons ? Icons->ActiveIcons.Find(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Fire"))) : nullptr;
                if (!Test->TestTrue(TEXT("불덩이 전용 아이콘"), Fire && Brush.GetResourceObject() == Fire->Texture.Get()
                    && static_cast<FBox2f>(Brush.GetUVRegion()) == FBox2f(FVector2f(Fire->UVMin), FVector2f(Fire->UVMax)))) return End();
                UViewport* View = CastChecked<UViewport>(Screen->GetWidgetFromName(TEXT("Preview")));
                FireballAnchor = UGameplayStatics::GetActorOfClass(View->GetViewportWorld(), AStaticMeshActor::StaticClass());
                if (!Test->TestTrue(TEXT("불덩이 이펙트 생성"), FireballAnchor.IsValid() && FireballAnchor->FindComponentByClass<UFXSystemComponent>())) return End();
                if (!Capture(World, TEXT("04d_Fireball"))) return End();
                return Advance(EStep::Impact);
            }
            if (Step == EStep::Impact || Step == EStep::Repeat)
            {
                UViewport* View = CastChecked<UViewport>(Screen->GetWidgetFromName(TEXT("Preview")));
                if (!Test->TestTrue(TEXT("재생 중 미리보기 유지"), FireballAnchor.IsValid() && Screen->GetWidgetFromName(TEXT("PreviewBox"))->IsVisible())) return End();
                const double X = FireballAnchor->GetActorLocation().X;
                if (Step == EStep::Impact)
                {
                    if (View->GetViewportWorld()->GetTimeSeconds() - EffectStart < 1.3) return false;
                    if (!Capture(World, TEXT("04d_Hit"))) return End();
                    ProjectileX = X;
                    EffectStart = -1.0;
                    return Advance(EStep::Repeat);
                }
                // A second launch moves the same projectile back from the impact point without any input.
                // 별도 입력 없이 같은 투사체가 피격 지점에서 출발 쪽으로 돌아와 다시 날아갑니다.
                if (EffectStart < 0.0)
                {
                    if (X >= ProjectileX) return false;
                    ProjectileX = X;
                }
                if (!EffectVisible(View)) return false;
                const UFXSystemComponent* Effect = FireballAnchor->FindComponentByClass<UFXSystemComponent>();
                if (!Test->TestTrue(TEXT("불덩이 자동 재발사와 전진"), X > ProjectileX && Effect
                    && Effect->IsActive())) return End();
                if (!Capture(World, TEXT("04d_Repeat"))) return End();
                return Advance(EStep::ReturnToItem, Click(Screen, TEXT("Previous")));
            }
            if (Step == EStep::MonsterSkills) return Advance(EStep::SkillFilter, ClickChoice(Screen, TEXT("SubcategoryBar"), TEXT("몬스터 스킬")));
            if (Step == EStep::SkillFilter)
            {
                UListView* List = CastChecked<UListView>(Screen->GetWidgetFromName(TEXT("List")));
                if (!Test->TestTrue(TEXT("몬스터 스킬 목록 표시"), List->GetNumItems() > 0)) return End();
                for (UObject* Object : List->GetListItems())
                {
                    const FEncyclopediaEntry& Skill = CastChecked<UEncyclopediaListItem>(Object)->Entry;
                    if (!Test->TestFalse(TEXT("사용 몬스터와 표시명 확인"), Skill.MonsterId.IsNone() || Skill.Title.ToString().StartsWith(TEXT("Monster_")))) return End();
                }
                if (!Capture(World, TEXT("04e_MonsterSkills"))) return End();
                if (!ClickChoice(Screen, TEXT("SubcategoryBar"), TEXT("이펙트 보기"))) return End();
                for (UObject* Object : List->GetListItems())
                {
                    if (!Test->TestTrue(TEXT("이펙트 필터"), CastChecked<UEncyclopediaListItem>(Object)->Entry.bHasVisual)) return End();
                }
                return StartEffectSample(Screen);
            }
            if (Step == EStep::SampleEffect)
            {
                if (!Capture(World, FString::Printf(TEXT("04e_Effect%d"), SampleIndex))) return End();
                ++SampleIndex;
                return StartEffectSample(Screen);
            }
            if (Step == EStep::Mode && Screen->IsA<UGameModeSelectionWidget>())
            {
                if (!Capture(World, TEXT("05_Mode"))) return End();
                return Advance(EStep::BackFromMode, Click(Screen, TEXT("Button_GameModeBack")));
            }
            if (Step == EStep::SinglePlayer && Screen->IsA<UGameModeSelectionWidget>()) return Advance(EStep::Party, Click(Screen, TEXT("Button_SinglePlayer")));
            if (Step == EStep::Party && Screen->IsA<UCharacterCreationWidget>())
            {
                const AMainMenuPreviewStage* Stage = CastChecked<AMainMenuPlayerController>(World->GetFirstPlayerController())->GetPreviewStage();
                if (PartyCreated == 0.0)
                {
                    for (int32 Index = 0; Index < 4; ++Index)
                    {
                        const double CreateStart = FPlatformTime::Seconds();
                        if (!Click(Screen, FName(*FString::Printf(TEXT("Button_Slot%d_Create"), Index)))) return End();
                        Test->AddInfo(FString::Printf(TEXT("%d번 캐릭터 생성 %.0fms"), Index + 1, (FPlatformTime::Seconds() - CreateStart) * 1000.0));
                    }
                    PartyCreated = LastPartyFrame = FPlatformTime::Seconds();
                    return false;
                }
                const double Now = FPlatformTime::Seconds();
                LongestPartyFrame = FMath::Max(LongestPartyFrame, Now - LastPartyFrame);
                LastPartyFrame = Now;
                bool bPreviewsReady = true;
                for (int32 Index = 0; Index < 4; ++Index)
                {
                    const AActor* Actor = Stage->GetPreviewActorForSlot(Index);
                    if (!Test->TestNotNull(TEXT("생성한 캐릭터의 미리보기"), Actor)) return End();
                    // A character stays hidden until its own look is applied.
                    // 자기 외형이 적용되기 전에는 캐릭터를 보여주지 않습니다.
                    if (!Test->TestEqual(TEXT("준비되지 않은 미리보기만 숨긴다"), Actor->IsHidden(), Stage->IsAwaitingAppearance(Index))) return End();
                    bPreviewsReady &= !Stage->IsAwaitingAppearance(Index);
                }
                if (!bPreviewsReady) return Now - PartyCreated > 30.0 ? End() : false;
                Test->AddInfo(FString::Printf(TEXT("캐릭터 생성 후 모두 표시까지 %.1f초, 가장 긴 멈춤 %.0fms"), Now - PartyCreated, LongestPartyFrame * 1000.0));
                if (!Capture(World, TEXT("05a_Party"))) return End();
                if (!Click(Screen, TEXT("Button_Slot0_PlayerControl"))) return End();
                TravelStart = FPlatformTime::Seconds();
                if (!Click(Screen, TEXT("Button_StartGame"))) return End();
                Test->AddInfo(FString::Printf(TEXT("새 여정 시작 처리 %.0fms"), (FPlatformTime::Seconds() - TravelStart) * 1000.0));
                if (!Test->TestTrue(TEXT("맵을 옮기기 전에 마을 로딩 화면을 표시한다"), World->GetGameInstance()->GetSubsystem<UTownLoadingScreenSubsystem>()->IsShowing())) return End();
                if (!Capture(World, TEXT("05b_TownLoading"))) return End();
                // Starting a run must not load monsters that are not part of an approaching battle.
                // 여정을 시작할 때 전투에 나오지 않을 몬스터까지 로드하지 않아야 합니다.
                int32 LoadedMonsters = 0;
                TArray<FRunMonsterDefinition> Catalog;
                Test->TestTrue(TEXT("몬스터 목록을 읽는다"), RunLevelDesign::LoadMonsterCatalog(Catalog));
                for (const FRunMonsterDefinition& Monster : Catalog) LoadedMonsters += Monster.UnitClass.ResolveClass() ? 1 : 0;
                Test->AddInfo(FString::Printf(TEXT("시작 직후 메모리에 있는 몬스터 %d / %d"), LoadedMonsters, Catalog.Num()));
                RunId = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>()->GetRunIdentity().RunId;
                return Advance(EStep::FirstTown, Test->TestTrue(TEXT("The menu created a real single-player run."), RunId.IsValid()));
            }
            return false;
        }

        bool CheckTown(UWorld* World)
        {
            AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
            const UTownLoadingScreenSubsystem* Loading = World->GetGameInstance()->GetSubsystem<UTownLoadingScreenSubsystem>();
            if (!Controller || !RunEncounterPIE::PresentationReady(Controller, RunEncounterPIE::FindScreen(Controller)))
            {
                // The artwork must cover every frame until the town camera is ready.
                // 마을 카메라가 준비될 때까지 모든 프레임을 로딩 그림이 가려야 합니다.
                if (Step == EStep::FirstTown && !Loading->IsShowing()) ++UncoveredFrames;
                return false;
            }
            if (Step == EStep::FirstTown)
            {
                Test->AddInfo(FString::Printf(TEXT("시작 버튼부터 마을 표시까지 %.1f초"), FPlatformTime::Seconds() - TravelStart));
                if (!Test->TestEqual(TEXT("마을이 준비되기 전에 로딩 화면이 사라진 프레임"), UncoveredFrames, 0)) return End();
                if (!Capture(World, TEXT("05c_FirstTown"))) return End();
            }
            if (!Test->TestFalse(TEXT("마을이 준비되면 로딩 화면을 닫는다"), Loading->IsShowing())) return End();
            URunStateSubsystem* Run = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
            if (!Test->TestEqual(TEXT("Town uses the same run identity."), Run->GetRunIdentity().RunId, RunId)) return End();
            if (!Test->TestTrue(TEXT("The town overview is ready."), Run->GetPhase() == ERunPhase::EncounterChoice && Run->GetEncounterProgress().IsTownVisit())) return End();
            if (Step == EStep::RestoredTown)
            {
                FSlateApplication& Slate = FSlateApplication::Get();
                Slate.SetAllUserFocusToGameViewport(EFocusCause::SetDirectly);
                const FKeyEvent Key(EKeys::O, FModifierKeysState(), 0, false, 0, 0);
                Slate.ProcessKeyDownEvent(Key);
                Slate.ProcessKeyUpEvent(Key);
                return Advance(EStep::TownOptions);
            }
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error, &SavedToken)));
            if (!Test->TestTrue(TEXT("The isolated save belongs to the new run."), Saved.IsValid() && Saved->Identity.RunId == RunId)) return End();
            GEditor->RequestEndPlayMap();
            return Advance(EStep::Restart);
        }

        bool Capture(UWorld* World, const FString& Name)
        {
            if (!TodoReviewWindowPlacement::Ensure(Test, World)) return false;
            const TSharedPtr<SViewport> Widget = World->GetGameViewport()->GetGameViewportWidget();
            TArray<FColor> Pixels;
            FIntVector Size = FIntVector::ZeroValue;
            if (!Test->TestTrue(TEXT("Slate captured the menu."), FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, Size))) return false;
            if (!Test->TestTrue(TEXT("The viewport contains pixels."), !Pixels.IsEmpty() && Pixels.Num() == Size.X * Size.Y)) return false;
            for (FColor& Pixel : Pixels) Pixel.A = 255;
            TArray64<uint8> Png;
            FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
            const FString File = Output / (Name + TEXT(".png"));
            if (!Test->TestTrue(TEXT("The rendered menu is saved."), !Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *File))) return false;
            Test->AddInfo(FString::Printf(TEXT("Main menu capture %dx%d %s"), Size.X, Size.Y, *File));
            for (const UiTextLayoutAudit::FIssue& Issue : UiTextLayoutAudit::Run(World)) Test->AddInfo(Name + TEXT(" | ") + Issue.Kind + TEXT(" | ") + Issue.Widget + TEXT(" | ") + Issue.Text);
            return true;
        }

        bool Start()
        {
            bProfileReady = false;
            FIntPoint Size(1280, 720);
            FString Value, Width, Height;
            if (FParse::Value(FCommandLine::Get(), TEXT("ProjectAUiReviewSize="), Value) && Value.Split(TEXT("x"), &Width, &Height)) Size = FIntPoint(FCString::Atoi(*Width), FCString::Atoi(*Height));
            if (!Test->TestTrue(TEXT("Valid menu viewport size."), Size.X > 0 && Size.Y > 0)) return true;
            Settings.Reset(DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetPlayNumberOfClients(1);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            Settings->NewWindowWidth = Size.X;
            Settings->NewWindowHeight = Size.Y;
            Settings->SetClientWindowSize(Size);
            if (!TodoReviewWindowPlacement::Configure(Test, Settings.Get())) return true;
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu");
            GEditor->RequestPlaySession(Params);
            return Advance(RunId.IsValid() ? EStep::SavedMenu : EStep::EmptyMenu);
        }

        bool Warm()
        {
            if (Step == EStep::Fireball || Step == EStep::SampleEffect) return true;
            if (FirstFrame == 0)
            {
                FirstFrame = GFrameCounter;
                VisibleSince = FPlatformTime::Seconds();
            }
            return GFrameCounter - FirstFrame >= 10 && FPlatformTime::Seconds() - VisibleSince > 0.35;
        }

        bool Advance(EStep Next, bool bSuccess = true)
        {
            if (!bSuccess) return End();
            Step = Next;
            StepStart = FPlatformTime::Seconds();
            FirstFrame = 0;
            return false;
        }

        bool End()
        {
            GEditor->RequestEndPlayMap();
            return Advance(EStep::Teardown);
        }

        bool Finish()
        {
            if (HasPIE())
            {
                if (FPlatformTime::Seconds() - StepStart < 30.0) return false;
                Test->AddError(TEXT("PIE did not close. The isolated checkpoint was preserved."));
                return true;
            }
            FlushRenderingCommands();
            RetainedViewport.Reset();
            if (Step == EStep::Restart) return Advance(EStep::Start);
            if (!RunId.IsValid()) return true;
            // Preserve any replacement and remove only the checkpoint owned by this test.
            // 다른 진행으로 교체된 경우 보존하고 이번 테스트가 소유한 체크포인트만 정리합니다.
            FText Error;
            if (!RatingToken.IsEmpty()) Test->TestTrue(TEXT("검증용 평점만 정리한다"), FRunCheckpointStorage::DeleteIfUnchanged(Slot + TEXT("_Rating"), RatingToken, Error));
            FString Token;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error, &Token)));
            if (!Test->TestTrue(TEXT("The checkpoint still belongs to this run."), Saved.IsValid() && Saved->Identity.RunId == RunId)) return true;
            Test->TestTrue(TEXT("The isolated checkpoint is removed."), FRunCheckpointStorage::DeleteIfUnchanged(Slot, Token, Error));
            return true;
        }

        FAutomationTestBase* Test;
        FString Slot;
        FString Output;
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        TSharedPtr<ISlateViewport> RetainedViewport;
        EStep Step = EStep::Start;
        int32 SampleIndex = 0;
        double EffectStart = -1.0;
        TWeakObjectPtr<AActor> FireballAnchor;
        double ProjectileX = 0.0;
        double PartyCreated = 0.0;
        double LastPartyFrame = 0.0;
        double LongestPartyFrame = 0.0;
        double StepStart = 0.0;
        double TravelStart = 0.0;
        int32 UncoveredFrames = 0;
        double VisibleSince = 0.0;
        uint64 FirstFrame = 0;
        FGuid RunId;
        FString SavedToken;
        FString RatingToken;
        bool bProfileReady = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScrollableTextClipTest, "ProjectA.UI.TextLayout.ScrollClipping", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScrollableTextClipTest::RunTest(const FString& Parameters)
{
    const FSlateRect View(0.f, 0.f, 100.f, 100.f);
    const FSlateRect LastRow(0.f, 80.f, 100.f, 130.f);
    const FSlateRect Label(10.f, 90.f, 90.f, 120.f);
    UiTextLayoutAudit::FContext Vertical{View, true};
    TestTrue(TEXT("고정 영역 아래를 벗어난 라벨은 잘림"), Vertical.ClipsText(Label));
    Vertical.IncludeScrollChild({View, Orient_Vertical}, LastRow);
    TestFalse(TEXT("아래로 스크롤하면 보이는 라벨"), Vertical.ClipsText(Label));
    TestTrue(TEXT("세로 목록의 가로 넘침 유지"), Vertical.ClipsText(FSlateRect(10.f, 90.f, 110.f, 120.f)));
    TestTrue(TEXT("행의 끝도 벗어난 텍스트는 잘림"), Vertical.ClipsText(FSlateRect(10.f, 90.f, 90.f, 140.f)));
    Vertical.Clip = Vertical.Clip.IntersectionWith(FSlateRect(0.f, 80.f, 100.f, 110.f));
    TestTrue(TEXT("행 내부의 작은 영역에 가려진 라벨은 잘림"), Vertical.ClipsText(Label));
    UiTextLayoutAudit::FContext Parent{FSlateRect(0.f, 0.f, 100.f, 85.f), true};
    Parent.IncludeScrollChild({View, Orient_Vertical}, LastRow);
    TestTrue(TEXT("목록 자체가 상위 창에 가려지면 잘림"), Parent.ClipsText(Label));
    UiTextLayoutAudit::FContext Horizontal{View, true};
    Horizontal.IncludeScrollChild({View, Orient_Horizontal}, FSlateRect(-20.f, 0.f, 30.f, 100.f));
    TestFalse(TEXT("왼쪽으로 스크롤하면 보이는 라벨"), Horizontal.ClipsText(FSlateRect(-15.f, 10.f, 20.f, 60.f)));
    TestTrue(TEXT("가로 목록의 세로 잘림 유지"), Horizontal.ClipsText(Label));
    return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FMainMenuPIETest, "ProjectA.Menu.MainMenuPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

void FMainMenuPIETest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ProjectAMainMenuReview"))) return;
    Names.Add(GetBeautifiedTestName());
    Commands.Add(FString());
}

bool FMainMenuPIETest::RunTest(const FString& Parameters)
{
    const TCHAR* Args = FCommandLine::Get();
    if (!TestTrue(TEXT("Main menu review requires opt-in."), FParse::Param(Args, TEXT("ProjectAMainMenuReview")) && FParse::Param(Args, TEXT("ProjectAReviewLeftMonitor")))) return false;
    if (!TestTrue(TEXT("The editor must have no existing PIE."), GEditor && GEngine
        && !MainMenuPIE::HasPIE())) return false;
    if (!TestTrue(TEXT("A rendered Slate viewport is required."), FApp::CanEverRender() && FSlateApplication::IsInitialized()
        && !FParse::Param(Args, TEXT("nullrhi")))) return false;
    const FString Slot = URunStateSubsystem::ResolveCheckpointSlot(Args);
    const FString Prefix = TEXT("ProjectA_Automation_MainMenu_");
    FGuid Id;
    const bool bOwned = Slot.StartsWith(Prefix) && Slot.Len() == Prefix.Len() + 32
        && FGuid::ParseExact(Slot.Right(32), EGuidFormats::Digits, Id) && Id.IsValid();
    if (!TestTrue(TEXT("An unused ProjectA_Automation_MainMenu_<32 hex> slot is required."), bOwned && !IFileManager::Get().FileExists(*FRunCheckpointStorage::GetSlotPath(Slot)))) return false;
    FString Root;
    if (!TodoReviewWindowPlacement::OutputRoot(this, Root)) return false;
    const FString Output = Root / TEXT("MainMenu") / Slot;
    if (!TestTrue(TEXT("The review output directory is available."), IFileManager::Get().MakeDirectory(*Output, true))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<MainMenuPIE::FReview>(this, Slot, Output));
    return true;
}

#endif
