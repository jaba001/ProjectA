#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/BoxComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Layout/Children.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "Components/VerticalBox.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWorkshop.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownBuilding.h"
#include "GAS/CombatGameplayTags.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/DragAndDrop.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "PlayInEditorDataTypes.h"
#include "RenderingThread.h"
#include "RunEncounterPIEHelpers.h"
#include "Tests/AutomationEditorCommon.h"
#include "TextureCompiler.h"
#include "TodoReviewWindowPlacement.h"
#include "UI/Gameplay/CharacterEquipmentPanel.h"
#include "UI/Gameplay/CharacterInventoryPanel.h"
#include "UI/Gameplay/EquipmentItemSlotWidget.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/PartyGearMenu.h"
#include "UI/Gameplay/GameplayRootWidget.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"
#include "UI/Gameplay/InventoryWidget.h"
#include "UI/Gameplay/InventoryItemMenu.h"
#include "UI/Gameplay/InventoryNoticeWidget.h"
#include "UI/Gameplay/RunEncounterWidget.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/RunMapWidget.h"
#include "UI/Gameplay/ShopItemTooltipWidget.h"
#include "Game/Run/RunTownEncounters.h"
#include "UI/Gameplay/TownEncounterOption.h"
#include "UI/Gameplay/TownEncounterWidget.h"
#include "UI/Gameplay/TownInnWidget.h"
#include "UI/Gameplay/TownNameplate.h"
#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "UiTextLayoutAudit.h"
#include "Unit/UnitBase.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/IToolTip.h"

namespace WheatShopPIE
{
    enum class EStep : uint8
    {
        Start,
        Menu,
        Mode,
        Party,
        EnterWeapons,
        Buy,
        Purchased,
        ShopActions,
        CancelSale,
        OpenInventory,
        InspectBag,
        InspectDetails,
        InspectBoots,
        InspectSkills,
        InspectScatter,
        InspectDaggers,
        RestoreGear,
        EquippedSkills,
        Equipped,
        UnequippedDetails,
        Unequipped,
        Actions,
        Recipients,
        Sent,
        Reroll,
        Rerolled,
        EnterHelmets,
        Helmets,
        Reenter,
        Restored,
        EnterInn,
        ReenterInn,
        InspectInn,
        PayInn,
        ConfirmInn,
        PaidInn,
        ClaimKit,
        TalkToChief,
        ClaimedKit,
        RepeatClaim,
        RejectedClaim,
        Depart,
        Arrive,
        Bathe,
        ReturnFromBath,
        QuestBoard,
        BathCombat,
        Encounter,
        SpringChoice,
        LessonSkills,
        EncounterBoard,
        EncounterCombat,
        Teardown
    };

    bool HasPIE()
    {
        for (const FWorldContext& Context : GEngine->GetWorldContexts()) if (Context.WorldType == EWorldType::PIE) return true;
        return GEditor->PlayWorld != nullptr;
    }

    template <typename T>
    T* MenuScreen(UWorld* World)
    {
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, T::StaticClass(), false);
        for (UUserWidget* Widget : Widgets) if (Widget->GetOwningPlayer() == World->GetFirstPlayerController() && Cast<T>(Widget)->IsActivated()) return Cast<T>(Widget);
        return nullptr;
    }

    // Use normal single-player creation, building focus and widget delegates without editing the party or stock.
    // 파티나 진열을 수정하지 않고 일반 싱글플레이 생성과 건물 포커스 및 위젯 델리게이트를 사용합니다.
    class FReview final : public IAutomationLatentCommand
    {
    public:
        FReview(FAutomationTestBase* InTest, FString InSlot, FString InOutput, bool bInHotSpring, FGameplayTag InEncounterTown) : Test(InTest), Slot(MoveTemp(InSlot)), Output(MoveTemp(InOutput)), bHotSpring(bInHotSpring), EncounterTown(InEncounterTown) {}

        virtual bool Update() override
        {
            if (Step == EStep::Start) return Start();
            if (Step == EStep::Teardown) return Cleanup();
            if (FPlatformTime::Seconds() - StepStart > 120.0)
            {
                Test->AddError(FString::Printf(TEXT("Wheat shop PIE timed out at step %d."), static_cast<int32>(Step)));
                return End();
            }
            UWorld* World = GEditor->PlayWorld;
            if (!World || !World->GetFirstPlayerController()) return false;
            if (Step == EStep::Menu)
            {
                UMainMenuScreenWidget* Menu = MenuScreen<UMainMenuScreenWidget>(World);
                if (!Menu) return false;
                if (!TodoReviewWindowPlacement::Ensure(Test, World)) return End();
                if (FirstFrame == 0) FirstFrame = GFrameCounter;
                if (GFrameCounter - FirstFrame < 12) return false;
                if (!Capture(World, TEXT("00_Title"))) return End();
                const TSharedPtr<SViewport> Viewport = World->GetGameViewport()->GetGameViewportWidget();
                RetainedViewport = Viewport->GetViewportInterface().Pin();
                return Advance(EStep::Mode, Click(Menu, TEXT("Button_NewGame")));
            }
            if (Step == EStep::Mode)
            {
                UGameModeSelectionWidget* Mode = MenuScreen<UGameModeSelectionWidget>(World);
                return Mode ? Advance(EStep::Party, Click(Mode, TEXT("Button_SinglePlayer"))) : false;
            }
            if (Step == EStep::Party)
            {
                UCharacterCreationWidget* Party = MenuScreen<UCharacterCreationWidget>(World);
                if (!Party) return false;
                for (int32 Index = 0; Index < 4; ++Index) if (!Click(Party, FName(*FString::Printf(TEXT("Button_Slot%d_Create"), Index)))) return End();
                for (int32 Index = 1; Index < 4; ++Index) Party->SetSlotCharacterName(Index, FText::FromString(TEXT("동료")));
                if (!Click(Party, TEXT("Button_Slot0_PlayerControl"))) return End();
                return Advance(bHotSpring || EncounterTown.IsValid() ? EStep::Depart : EStep::EnterWeapons, Click(Party, TEXT("Button_StartGame")));
            }
            AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
            URunStateSubsystem* Run = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
            if (!Controller || !Run) return false;
            if (Run->GetPhase() == ERunPhase::None || Controller->IsShopPurchasePending()) return false;
            if (!RunId.IsValid()) RunId = Run->GetRunIdentity().RunId;
            if (Step == EStep::OpenInventory)
            {
                if (!Ready(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
                Controller->SetFocusedTownBuilding(ExpectedShop.Get());
                if (!Test->TestNotNull(TEXT("가방을 열기 전에 상점을 선택할 수 있다"), Controller->GetFocusedTownBuilding())) return End();
                Controller->RequestToggleInventory();
                const UInventoryWidget* Opened = RunEncounterPIE::FindActiveScreen<UInventoryWidget>(Controller);
                if (!Test->TestNotNull(TEXT("가방을 열면 즉시 활성화"), Opened)) return End();
                Test->TestEqual(TEXT("처음 열 때 가방 목록은 한 번만 갱신"), Opened->GetRefreshCountForTesting(), 1);
                return Advance(EStep::InspectBag);
            }
            if (Step >= EStep::InspectBag && Step <= EStep::Sent) return InspectBag(Controller, Run);
            if (Step >= EStep::EnterInn && Step <= EStep::RejectedClaim) return VisitServices(Controller, Run);
            if (Step == EStep::Depart)
            {
                if (!RunEncounterPIE::PresentationReady(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
                if (EncounterTown.IsValid()) return Advance(EStep::Encounter, ChooseEncounterTown(Run));
                if (bHotSpring && !ChooseHotSpring(Run)) return End();
                return Advance(EStep::Arrive, AdvanceToNextTown(Run));
            }
            if (EncounterTown.IsValid()) return VisitEncounter(Controller, Run);
            if (bHotSpring) return VisitHotSpring(Controller, Run);
            if (Step == EStep::Arrive)
            {
                if (Controller->IsEncounterPresentationTransitioning())
                {
                    if (!bCapturedNext && !Capture(World, TEXT("06_NextLoading"))) return End();
                    bCapturedNext = true;
                    return false;
                }
                URunEncounterWidget* Town = RunEncounterPIE::FindScreen(Controller);
                if (!Ready(Controller, Town)) return false;
                if (!CheckTownHeading(Town, Run->GetEncounterProgress())) return End();
                Test->TestTrue(TEXT("Both town loading screens appeared."), bCapturedArrival && bCapturedNext);
                Test->TestEqual(TEXT("The next town is visible."), World->GetSubsystem<UTownLevelSubsystem>()->GetShownTownTag(), Run->GetEncounterProgress().TownTag);
                Capture(World, TEXT("07_NextTown"));
                return End();
            }
            if (Step == EStep::EnterWeapons && !bCapturedArrival
                && Controller->IsEncounterPresentationTransitioning())
            {
                if (!Capture(World, TEXT("00_TownLoading"))) return End();
                bCapturedArrival = true;
            }
            if (Step == EStep::EnterWeapons || Step == EStep::EnterHelmets
                || Step == EStep::Reenter)
            {
                URunEncounterWidget* Town = RunEncounterPIE::FindScreen(Controller);
                if (Run->GetPhase() != ERunPhase::EncounterChoice || !Ready(Controller, Town)) return false;
                if (!CheckTownHeading(Town, Run->GetEncounterProgress())) return End();
                if (Step == EStep::EnterWeapons)
                {
                    if (!Capture(World, TEXT("00_FirstTown")) || !CheckTownEmblems(Town, Run)) return End();
                    if (!CheckGoldTooltip(VisibleWidget<UGameplayRootWidget>(World), Run, TEXT("00_GoldInterest"))) return End();
                }
                return Enter(Controller, Run);
            }
            URunEncounterWidget* Shop = RunEncounterPIE::FindScreen(Controller);
            if (Run->GetPhase() != ERunPhase::Shop || !Ready(Controller, Shop)) return false;
            if (!Test->TestTrue(TEXT("선택한 상점의 카메라를 유지한다"), Controller->GetViewTarget() == ExpectedShop.Get())) return End();
            if (!Test->TestFalse(TEXT("상점에서 마을 이름표가 사라진다"), RunEncounterPIE::IsWidgetVisible(Shop->GetWidgetFromName(TEXT("TownHeading"))))) return End();
            const FString Asset = TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_RunEncounterWidget.WBP_RunEncounterWidget_C");
            if (!Test->TestEqual(TEXT("Weapon and helmet shops render the same Widget Blueprint."), Shop->GetClass()->GetPathName(), Asset)) return End();
            if (!Test->TestNull(TEXT("The bag stays inside the shop."), RunEncounterPIE::FindActiveScreen<UInventoryWidget>(Controller))) return End();
            if (!CheckPanelOrder(Shop, TEXT("MerchantSize"), TEXT("InventorySize"))) return End();
            if (!Test->TestNull(TEXT("상점에는 착용 장비 칸이 없다"), Shop->GetWidgetFromName(TEXT("EquipmentPanel")))) return End();
            const UGameplayActionButton* RerollButton = Cast<UGameplayActionButton>(Shop->GetWidgetFromName(TEXT("Button_ShopReroll")));
            const UTextBlock* RerollLabel = RerollButton ? Cast<UTextBlock>(RerollButton->GetContent()) : nullptr;
            if (!Test->TestNotNull(TEXT("장비 상점 리롤 가격 표시"), RerollLabel)) return End();
            const bool bRerolledWeapons = Step == EStep::Rerolled || Step == EStep::Restored;
            if (!Test->TestTrue(TEXT("리롤 직후와 재입장한 무기 상점만 2G 표시"), RerollLabel->GetText().ToString().StartsWith(bRerolledWeapons ? TEXT("리롤 · 2G") : TEXT("리롤 · 1G")))) return End();
            if (Step == EStep::Helmets)
            {
                if (!Capture(World, TEXT("05_Helmets"))) return End();
                UVerticalBox* Cards = Cast<UVerticalBox>(Shop->GetWidgetFromName(TEXT("ShopActions")));
                const FGameplayViewState View = FGameplayViewState::FromRun(Run, FText::GetEmpty());
                const int32 Index = View.ItemShopState.Offers.IndexOfByPredicate([](const FRunItemShopOffer& Offer) { return !Offer.Item.AiRules.IsEmpty(); });
                UWidget* Card = Cards ? Cards->GetChildAt(Index == INDEX_NONE ? 0 : Index) : nullptr;
                if (!Test->TestNotNull(TEXT("A regular helmet offer is present."), Card) || !CaptureTooltip(World, Card, TEXT("05b_HelmetDetails"))) return End();
                return Advance(EStep::Reenter, Click(Shop, TEXT("Button_LeaveShop")));
            }
            return Visit(Controller, Run, Shop);
        }

        bool CheckPanelOrder(UUserWidget* Screen, FName Left, FName Right)
        {
            const UWidget* First = Screen->GetWidgetFromName(Left);
            const UWidget* Second = Screen->GetWidgetFromName(Right);
            if (!Test->TestNotNull(*Left.ToString(), First) || !Test->TestNotNull(*Right.ToString(), Second)) return false;
            const FSlateRect A = First->GetCachedGeometry().GetLayoutBoundingRect();
            const FSlateRect B = Second->GetCachedGeometry().GetLayoutBoundingRect();
            const FString Description = FString::Printf(TEXT("%s is visible to the left of %s without overlap."), *Left.ToString(), *Right.ToString());
            return Test->TestTrue(*Description, A.GetSize().X > 0.f && B.GetSize().X > 0.f
                && A.Right <= B.Left + 1.f);
        }

    private:
        // Exercise every saved town on a detached widget without moving the camera or mutating the run.
        // 카메라와 진행 상태를 바꾸지 않고 화면에 붙이지 않은 위젯으로 저장된 모든 마을을 검증합니다.
        bool CheckTownEmblems(URunEncounterWidget* Screen, const URunStateSubsystem* Run)
        {
            URunEncounterWidget* Probe = CreateWidget<URunEncounterWidget>(Screen->GetOwningPlayer(), Screen->GetClass());
            if (!Test->TestNotNull(TEXT("마을 위젯 생성"), Probe)) return false;
            const TSharedRef<SWidget> ProbeSlate = Probe->TakeWidget();
            FGameplayViewState View = FGameplayViewState::FromRun(Run, FText::GetEmpty());
            const UImage* Emblem = Cast<UImage>(Probe->GetWidgetFromName(TEXT("TownEmblem")));
            const UTextBlock* Name = Cast<UTextBlock>(Probe->GetWidgetFromName(TEXT("TownName")));
            if (!Emblem || !Name) return false;
            TSet<FVector2f> Tiles;
            for (const FRunTownDefinition& Town : Run->GetTargetRunState().Towns)
            {
                View.EncounterProgress.TownTag = Town.TownTag;
                View.EncounterProgress.TownName = Town.TownName;
                Probe->RefreshEncounter(View, true, true);
                const FBox2f Tile = Emblem->GetBrush().GetUVRegion();
                const bool bValid = RunEncounterPIE::IsWidgetVisible(Emblem) && Tile.bIsValid
                    && Tile.Min.X >= 0 && Tile.Min.Y >= 0
                    && Tile.Max.X <= 1 && Tile.Max.Y <= 1
                    && Tile.GetArea() > 0 && !Tiles.Contains(Tile.Min);
                if (!Test->TestTrue(Town.TownName.ToString() + TEXT(" 고유 문장"), bValid)) return false;
                Test->TestEqual(TEXT("마을명 갱신"), Name->GetText().ToString(), Town.TownName.ToString());
                Tiles.Add(Tile.Min);
            }
            Test->AddInfo(FString::Printf(TEXT("마을 문장 %d종 확인"), Tiles.Num()));
            View.FlowMessage = FText::FromString(TEXT("진행 안내"));
            Probe->RefreshEncounter(View, true, true);
            return Test->TestTrue(TEXT("안내 메시지는 계속 표시한다"), RunEncounterPIE::IsWidgetVisible(Probe->GetWidgetFromName(TEXT("Text_DungeonChoiceMessage"))));
        }

        bool CheckTownHeading(URunEncounterWidget* Screen, const FRunEncounterProgress& Progress)
        {
            const UWidget* Heading = Screen->GetWidgetFromName(TEXT("TownHeading"));
            const UTextBlock* Name = Cast<UTextBlock>(Screen->GetWidgetFromName(TEXT("TownName")));
            const UImage* Emblem = Cast<UImage>(Screen->GetWidgetFromName(TEXT("TownEmblem")));
            if (!Test->TestTrue(TEXT("마을 이름과 문장을 표시한다"), RunEncounterPIE::IsWidgetVisible(Heading) && RunEncounterPIE::IsWidgetVisible(Name)
                && RunEncounterPIE::IsWidgetVisible(Emblem))) return false;
            Test->TestEqual(TEXT("마을 이름만 표시한다"), Name->GetText().ToString(), Progress.TownName.ToString());
            Test->TestEqual(TEXT("마을 클릭을 가로채지 않는다"), Heading->GetVisibility(), ESlateVisibility::HitTestInvisible);
            const FSlateRect View = Screen->GetCachedGeometry().GetLayoutBoundingRect();
            const FSlateRect Bounds = Heading->GetCachedGeometry().GetLayoutBoundingRect();
            Test->TestTrue(TEXT("이름표가 상단 중앙에 있다"), FMath::Abs(Bounds.GetCenter().X - View.GetCenter().X) < 2.f && Bounds.Top >= View.Top
                && Bounds.Bottom < View.Top + View.GetSize().Y * 0.15f);
            const FBox2f Region = Emblem->GetBrush().GetUVRegion();
            Test->TestTrue(TEXT("문장에 유효한 텍스처 영역이 있다"), Emblem->GetBrush().GetResourceObject() && Region.bIsValid);
            if (FirstEmblem.bIsValid) Test->TestEqual(TEXT("같은 마을에서만 문장을 유지한다"), Region == FirstEmblem, Progress.TownTag == RunTownLayout::GetBasicTownTag());
            else FirstEmblem = Region;
            Test->TestFalse(TEXT("하단 진행 제목을 숨긴다"), RunEncounterPIE::IsWidgetVisible(Screen->GetWidgetFromName(TEXT("Text_DungeonChoiceTitle"))));
            const bool bMessage = Screen->GetWidgetFromName(TEXT("Text_DungeonChoiceMessage"))->GetVisibility() != ESlateVisibility::Collapsed;
            const bool bDeparture = Screen->GetWidgetFromName(TEXT("TownDepartSize"))->GetVisibility() != ESlateVisibility::Collapsed;
            const bool bQuest = Screen->GetWidgetFromName(TEXT("TownQuestSize"))->GetVisibility() != ESlateVisibility::Collapsed;
            const UWidget* Events = Screen->GetWidgetFromName(TEXT("TownEventsSize"));
            if (!Test->TestNotNull(TEXT("마을 사건 전용 메뉴가 있다"), Events)) return false;
            const bool bEvents = Events->GetVisibility() != ESlateVisibility::Collapsed;
            const bool bBar = bMessage || bDeparture
                || bQuest || bEvents;
            return Test->TestEqual(TEXT("안내나 마을 버튼이 있을 때만 하단 판을 표시한다"), RunEncounterPIE::IsWidgetVisible(Screen->GetWidgetFromName(TEXT("DungeonChoiceBar"))), bBar);
        }

        bool Enter(AGameplayPlayerController* Controller, const URunStateSubsystem* Run)
        {
            const FRunEncounterProgress& Progress = Run->GetEncounterProgress();
            if (!Test->TestTrue(TEXT("The normal run starts in the wheat town."), Progress.IsTownVisit() && Progress.TownTag == RunTownLayout::GetBasicTownTag())) return End();
            const bool bHelmet = Step == EStep::EnterHelmets;
            const FGameplayTag Tag = bHelmet ? FGameplayTag::RequestGameplayTag(TEXT("Encounter.Shop.Item.Head")) : FRunEncounterOffer::GetBasicItemShopTag();
            const int32 Index = Progress.Offers.IndexOfByPredicate([Tag](const FRunEncounterOffer& Entry) { return Entry.GetResolvedTag() == Tag; });
            ATownBuilding* Building = Index == INDEX_NONE ? nullptr : Controller->FindTownBuilding(Progress.TownTag, Index);
            if (!Test->TestNotNull(TEXT("The tagged shop has an actual building."), Building)) return End();
            ExpectedShop = Building;
            const FName Expected = Progress.Offers[Index].EncounterId;
            const UBoxComponent* Box = Building->FindComponentByClass<UBoxComponent>();
            FVector2D Pixel;
            if (!Test->TestTrue(TEXT("상점 클릭 범위의 중심을 화면에 투영"), Box && Controller->ProjectWorldLocationToScreen(Box->Bounds.Origin, Pixel))) return End();
            Controller->FocusTownBuildingAtScreen(Pixel);
            if (!Test->TestTrue(TEXT("상점에 마우스를 올리면 해당 건물만 강조"), Controller->GetFocusedTownBuilding() == Building && Building->IsFocused())) return End();
            const bool bOpened = bHelmet ? Controller->ActivateFocusedTownBuilding() : Controller->SelectTownBuildingAtScreen(Pixel);
            if (!Test->TestTrue(TEXT("포커스 활성화 또는 화면 클릭으로 실제 건물에 입장"), bOpened)) return End();
            if (!Test->TestEqual(TEXT("The server opens the focused offer."), Run->GetEncounterProgress().SelectedEncounterId, Expected)) return End();
            return Advance(bHelmet ? EStep::Helmets : Step == EStep::Reenter ? EStep::Restored : EStep::Buy);
        }

        void CheckShopAvailability(AGameplayPlayerController* Controller, URunEncounterWidget* Shop, FGameplayViewState View, int32 Index)
        {
            // Exercise unavailable states on a separate screen without issuing purchase requests.
            // 별도 화면에서 실제 구매 요청 없이 구매 불가 상태를 확인합니다.
            URunEncounterWidget* Preview = CreateWidget<URunEncounterWidget>(Controller, Shop->GetClass());
            if (!Test->TestNotNull(TEXT("상점 상태 검사 화면"), Preview)) return;
            UVerticalBox* List = Cast<UVerticalBox>(Preview->GetWidgetFromName(TEXT("ShopActions")));
            if (!Test->TestNotNull(TEXT("검사용 상점의 상품 목록"), List)) return;
            const FGuid BuyerId = Controller->GetShopBuyerCharacterId(View);
            FRunPartyMember* Buyer = View.PartyMembers.FindByPredicate([BuyerId](const FRunPartyMember& Member) { return Member.CharacterId == BuyerId; });
            if (!Test->TestNotNull(TEXT("툴팁 검사용 구매자"), Buyer)) return;
            Buyer->Gold = 27;
            Preview->RefreshEncounter(View, true);
            UWidget* Balance = Preview->GetWidgetFromName(TEXT("Text_ShopBalance"));
            auto* Tooltip = Balance ? Cast<UGoldInterestTooltipWidget>(Balance->GetToolTip()) : nullptr;
            if (!Test->TestNotNull(TEXT("상점의 보유 골드 툴팁"), Tooltip)) return;
            auto* Spending = CastChecked<UTextBlock>(Tooltip->GetWidgetFromName(TEXT("SpendingText")));
            auto* Next = CastChecked<UTextBlock>(Tooltip->GetWidgetFromName(TEXT("NextInterestText")));
            Test->TestTrue(TEXT("27G 중 7G 사용 가능"), Spending->GetText().ToString().StartsWith(TEXT("7G")));
            Test->TestTrue(TEXT("3G를 더 모으면 이자가 3G로 오른다"), Next->GetText().ToString().StartsWith(TEXT("3G 더 모으면 이자가 3G")));
            Buyer->Gold = 67;
            Preview->RefreshEncounter(View, true);
            Test->TestTrue(TEXT("최대 이자 기준을 넘은 17G 사용 가능"), Spending->GetText().ToString().StartsWith(TEXT("17G")));
            Test->TestTrue(TEXT("최대 이자에서 다음 단계 안내를 없앤다"), Next->GetText().ToString().Contains(TEXT("최대 이자")));
            View.ItemShopState.Revision = MAX_int32;
            Preview->RefreshEncounter(View, true);
            UGameplayActionButton* Button = FindChild<UGameplayActionButton>(List->GetChildAt(Index));
            if (!Test->TestNotNull(TEXT("구매 가능했던 상품의 버튼"), Button)) return;
            Test->TestFalse(TEXT("다음 변경을 기록할 수 없는 진열은 구매를 막는다"), Button->GetIsEnabled());
            View.ItemShopState.Revision = 1;
            View.ShopBuyerCharacterIds.Reset();
            Preview->RefreshEncounter(View, true);
            Test->TestNull(TEXT("구매자가 없으면 툴팁을 지운다"), Balance->GetToolTip());
            Test->TestFalse(TEXT("구매 대상이 없으면 상품을 구매할 수 없다"), Button->GetIsEnabled());
            const FName Selected = View.EncounterProgress.SelectedEncounterId;
            FRunEncounterOffer* Offer = View.EncounterProgress.Offers.FindByPredicate([Selected](const FRunEncounterOffer& Entry) { return Entry.EncounterId == Selected; });
            if (!Test->TestNotNull(TEXT("선택한 상점"), Offer)) return;
            Offer->EncounterTag = FRunEncounterOffer::GetConsumableShopTag();
            View.SkillShopState.SchemaVersion = 1;
            Preview->RefreshEncounter(View, true);
            UWidget* Recovery = Preview->GetWidgetFromName(TEXT("Button_ShopRecovery"));
            UWidget* Reroll = Preview->GetWidgetFromName(TEXT("Button_ShopReroll"));
            Test->TestTrue(TEXT("특수 인카운터 부지에서 회복 버튼 숨김"), Recovery && Recovery->GetVisibility() == ESlateVisibility::Collapsed);
            Test->TestTrue(TEXT("특수 인카운터 부지에서 리롤 버튼 숨김"), Reroll && Reroll->GetVisibility() == ESlateVisibility::Collapsed);
        }

        bool Visit(AGameplayPlayerController* Controller, const URunStateSubsystem* Run, URunEncounterWidget* Shop)
        {
            UWorld* World = Controller->GetWorld();
            const FGameplayViewState View = FGameplayViewState::FromRun(Run, FText::GetEmpty());
            const FRunItemShopState& Stock = View.ItemShopState;
            const FRunPartyMember* Buyer = View.FindCreatedMember(Controller->GetShopBuyerCharacterId(View));
            if (!Test->TestTrue(TEXT("Only the direct player buys."), Buyer && Buyer->bPlayerControlled)) return End();
            const FRunEncounterOffer* SelectedShop = View.EncounterProgress.FindSelectedOffer();
            if (!Test->TestTrue(TEXT("The selected building is the weapon shop."), SelectedShop && SelectedShop->GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag())) return End();
            UCharacterInventoryPanel* Bag = Cast<UCharacterInventoryPanel>(Shop->GetWidgetFromName(TEXT("InventoryPanel")));
            if (!Test->TestTrue(TEXT("거래 중에는 소지품만 표시한다"), RunEncounterPIE::IsWidgetVisible(Bag))) return End();
            if (!CheckBagTabs(Bag)) return End();
            UVerticalBox* List = Cast<UVerticalBox>(Shop->GetWidgetFromName(TEXT("ShopActions")));
            if (!Test->TestTrue(TEXT("Every real offer has exactly one row."), List && List->GetChildrenCount() == Stock.Offers.Num())) return End();
            for (int32 Index = 0; Index < Stock.Offers.Num(); ++Index)
            {
                if (!CheckIcon(List->GetChildAt(Index), Stock.Offers[Index].Item)) return End();
            }
            if (Step == EStep::Buy)
            {
                const int32 Members = View.PartyMembers.FilterByPredicate([](const FRunPartyMember& Member) { return Member.bCreated; }).Num();
                if (!Test->TestEqual(TEXT("All four party members were created."), Members, 4)) return End();
                if (!Capture(World, TEXT("01_Weapons"))) return End();
                if (!CheckGoldTooltip(Shop, Run, TEXT("01_GoldInterest"))) return End();
                // Prefer a real bow offer to exercise the starting shield being returned to the inventory.
                // 시작 방패가 가방으로 돌아가는 경로를 검증하도록 실제 진열에서 활을 우선 구매합니다.
                const FGameplayTag Bow = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Bow.Common"));
                int32 Selected = INDEX_NONE;
                for (int32 Index = 0; Index < Stock.Offers.Num(); ++Index)
                {
                    const FRunItemShopOffer& Offer = Stock.Offers[Index];
                    if (Offer.bSold || Offer.Item.Price > Buyer->Gold - Stock.RerollPrice) continue;
                    Selected = Index;
                    if (Offer.Item.Tags.HasTag(Bow)) break;
                }
                if (!Test->TestTrue(TEXT("Stock has a weapon affordable alongside one reroll."), Selected != INDEX_NONE)) return End();
                Purchase = Stock.Offers[Selected];
                const FVector2D Position = Shop->GetCachedGeometry().LocalToAbsolute(FVector2D(30, 30));
                UPartyGearMenu* Comparison = Shop->CompareForTesting(Selected, Position);
                if (!Test->TestNotNull(TEXT("실제 상품의 교체 전후 비교창"), Comparison)) return End();
                for (FName Field : {FName(TEXT("BeforeText")), FName(TEXT("AfterText")), FName(TEXT("Advice1")), FName(TEXT("Advice2")), FName(TEXT("Advice3"))})
                {
                    UTextBlock* Value = Cast<UTextBlock>(Comparison->GetWidgetFromName(Field));
                    if (!Test->TestTrue(Field.ToString(), Value && !Value->GetText().IsEmpty()
                        && !Value->GetText().ToString().Contains(TEXT("확인 중")) && !Value->GetText().ToString().Contains(TEXT("다시 비교")))) return End();
                }
                if (!Capture(World, TEXT("01_PartyGear"), Comparison->TakeWidget())) return End();
                Comparison->Close();
                CheckShopAvailability(Controller, Shop, View, Selected);
                ExpectedGold = Buyer->Gold - Purchase.Item.Price;
                ExpectedItems = Buyer->Items.Num() + 1;
                ExpectedRevision = Stock.Revision + 1;
                UWidget* Row = List->GetChildAt(Selected);
                if (!CaptureTooltip(World, Row, TEXT("01b_OfferDetails"))) return End();
                // Reuse the same widget from a four-action weapon to passive and AI equipment, without changing the stock.
                // 진열 데이터는 그대로 두고 액티브 네 개짜리 무기에서 패시브와 AI 장비로 같은 툴팁을 재사용합니다.
                const TArray<FRunItemDefinition>& Catalog = Run->GetItemShopState().Catalog;
                UShopItemTooltipWidget* Tooltip = CastChecked<UShopItemTooltipWidget>(Row->GetToolTip());
                FRandomStream Random(17);
                for (const FName Id : {FName(TEXT("Common_Bow_Snare")), FName(TEXT("Common_Bow_Orbit")), FName(TEXT("Common_Feet_Roll")), FName(TEXT("Armor_Head_Green_Executioner"))})
                {
                    const FRunItemDefinition* Sample = Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
                    if (!Test->TestNotNull(*Id.ToString(), Sample)) return End();
                    FRunItemDefinition Reward;
                    FText Error;
                    if (!Test->TestTrue(*Id.ToString(), RunWeaponSkillRules::Generate(*Sample, Run->GetWeaponSkillRules(), Random, Reward, Error))) return End();
                    Tooltip->ConfigureDetails(Reward, View.ItemRarities, FText::GetEmpty());
                    // The editor may still be compiling the icon when the same frame requests a screenshot.
                    // 같은 프레임에 캡처하므로 에디터에서 아직 컴파일 중인 아이콘만 기다립니다.
                    TArray<UTexture*> Icons;
                    Tooltip->WidgetTree->ForEachWidget([&Icons](UWidget* Child)
                    {
                        const UImage* Image = Cast<UImage>(Child);
                        if (UTexture* Icon = Image ? Cast<UTexture>(Image->GetBrush().GetResourceObject()) : nullptr) Icons.Add(Icon);
                    });
                    if (!Test->TestEqual(TEXT("The reward tooltip has one item icon."), Icons.Num(), 1)) return End();
                    FTextureCompilingManager::Get().FinishCompilation(Icons);
                    if (!CaptureTooltip(World, Row, TEXT("01c_") + Id.ToString())) return End();
                    if (Id == TEXT("Common_Bow_Snare") && !CheckChillHover(World, Row, Tooltip)) return End();
                }
                Tooltip->ConfigureItem(Purchase.Item, View.ItemRarities, FText::GetEmpty());
                UGameplayActionButton* Buy = FindChild<UGameplayActionButton>(Row);
                if (!Test->TestTrue(TEXT("The card has a visible purchase button."), RunEncounterPIE::IsWidgetVisible(Buy) && Buy->GetIsEnabled())) return End();
                const int32 BeforePurchase = Shop->GetRefreshCountForTesting();
                Buy->OnClicked.Broadcast();
                Test->TestEqual(TEXT("구매 시 상점 화면 갱신은 한 번만 실행"), Shop->GetRefreshCountForTesting() - BeforePurchase, 1);
                return Advance(EStep::Purchased);
            }
            if (!Test->TestEqual(TEXT("The exact confirmed price was charged."), Buyer->Gold, ExpectedGold)) return End();
            if (!Test->TestEqual(TEXT("The buyer gained a single item."), Buyer->Items.Num(), ExpectedItems)) return End();
            if (!Test->TestEqual(TEXT("The buyer retains the purchased item."), Buyer->Items.Last().ItemInstanceId, Purchase.Item.ItemInstanceId)) return End();
            if (Step == EStep::Restored)
            {
                Test->TestTrue(TEXT("Returning to the weapon shop retains every rerolled offer."), OfferIds(Stock) == RerolledIds);
                return Advance(EStep::OpenInventory, Click(Shop, TEXT("Button_LeaveShop")));
            }
            if (!Test->TestEqual(TEXT("Each stock action advances its revision exactly once."), Stock.Revision, ExpectedRevision)) return End();
            if (Step == EStep::Purchased)
            {
                if (!CheckGoldTooltip(Shop, Run, TEXT("02_GoldInterest"))) return End();
                const int32 Sold = Stock.Offers.IndexOfByPredicate([this](const FRunItemShopOffer& Offer) { return Offer.OfferId == Purchase.OfferId; });
                if (!Test->TestTrue(TEXT("선택한 상품이 판매됨"), Sold != INDEX_NONE && Stock.Offers[Sold].bSold)) return End();
                UGameplayActionButton* Button = FindChild<UGameplayActionButton>(List->GetChildAt(Sold));
                const UTextBlock* Caption = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
                Test->TestTrue(TEXT("이미 구매한 상품은 재구매 불가"), Button && !Button->GetIsEnabled());
                Test->TestTrue(TEXT("구매한 행에는 품절로 표시"), Caption && Caption->GetText().ToString() == TEXT("품절"));
                if (!Capture(World, TEXT("02_Purchased"))) return End();
                FText Error;
                Hand = RunEquipmentRules::CanDrop(*Buyer, ExpectedItems - 1, URunEquipmentCatalog::GetWeaponSlot(0), Error) ? 0 : 1;
                ExpectedEquipmentRevision = Buyer->Equipment.Revision + 1;
                UEquipmentItemSlotWidget* Cell = PurchasedCell(Bag);
                if (!CheckIcon(Cell, Purchase.Item) || !CaptureTooltip(World, Cell, TEXT("02a_BagDetails"))) return End();
                Controller->RequestToggleInventory();
                if (!Test->TestTrue(TEXT("The inventory shortcut focuses the inline bag."), Bag->HasUserFocusedDescendants(Controller))) return End();
                return Advance(EStep::ShopActions, OpenItemMenu(Cell));
            }
            if (Step == EStep::ShopActions || Step == EStep::CancelSale)
            {
                UInventoryItemMenu* Menu = VisibleWidget<UInventoryItemMenu>(World);
                if (!Test->TestNotNull(TEXT("상점 가방의 우클릭 메뉴"), Menu)) return End();
                if (Step == EStep::CancelSale) return Advance(EStep::Reroll, Click(Menu, TEXT("MenuCancel")));
                if (!Capture(World, TEXT("02d_Sale"), FSlateApplication::Get().FindWidgetWindow(Shop->TakeWidget()))) return End();
                return Advance(EStep::CancelSale, Click(Menu, TEXT("MenuAction1")));
            }
            if (Step == EStep::Reroll)
            {
                if (!Capture(World, TEXT("03_Inventory"))) return End();
                ExpectedGold -= Stock.RerollPrice;
                ++ExpectedRevision;
                const int32 BeforeReroll = Shop->GetRefreshCountForTesting();
                const bool bClicked = Click(Shop, TEXT("Button_ShopReroll"));
                Test->TestEqual(TEXT("리롤 시 상점 화면 갱신은 한 번만 실행"), Shop->GetRefreshCountForTesting() - BeforeReroll, 1);
                return Advance(EStep::Rerolled, bClicked);
            }
            RerolledIds = OfferIds(Stock);
            if (!Test->TestTrue(TEXT("Reroll replaces the purchased offer."), !RerolledIds.IsEmpty() && !RerolledIds.Contains(Purchase.OfferId))) return End();
            if (!Capture(World, TEXT("04_Rerolled"))) return End();
            return Advance(EStep::EnterHelmets, Click(Shop, TEXT("Button_LeaveShop")));
        }

        static TArray<FName> OfferIds(const FRunItemShopState& Stock)
        {
            TArray<FName> Result;
            for (const FRunItemShopOffer& Offer : Stock.Offers) Result.Add(Offer.OfferId);
            return Result;
        }

        template <typename T>
        static T* FindChild(UWidget* Parent)
        {
            if (!Parent) return nullptr;
            if (const UUserWidget* Widget = Cast<UUserWidget>(Parent)) Parent = Widget->WidgetTree->RootWidget;
            T* Found = nullptr;
            UWidgetTree::ForWidgetAndChildren(Parent, [&Found](UWidget* Child)
            {
                if (!Found) Found = Cast<T>(Child);
            });
            return Found;
        }

        bool CheckIcon(UWidget* Cell, const FRunItemDefinition& Item) const
        {
            UImage* Image = FindChild<UImage>(Cell);
            if (!Test->TestTrue(TEXT("The item icon is visible."), RunEncounterPIE::IsWidgetVisible(Image))) return false;
            UShopItemTooltipWidget* Tooltip = Cast<UShopItemTooltipWidget>(Cell->GetToolTip());
            if (!Test->TestNotNull(TEXT("The item has a detailed tooltip."), Tooltip)) return false;
            TArray<FString> Lines;
            Tooltip->WidgetTree->ForEachWidget([&Lines](UWidget* Child)
            {
                if (const UTextBlock* Text = Cast<UTextBlock>(Child)) Lines.Add(Text->GetText().ToString());
            });
            const FString Name = Item.DisplayName.ToString();
            const bool bShowsName = Lines.ContainsByPredicate([&Name](const FString& Line) { return Line.EndsWith(Name); });
            if (!Test->TestTrue(TEXT("The tooltip matches the current item."), bShowsName)) return false;
            for (const auto& Skill : RunItemPresentation::SkillDetails(Item))
            {
                if (!Test->TestTrue(TEXT("The tooltip shows the action, condition and values."), Lines.Contains(Skill.Name.ToString())
                    && Lines.Contains(Skill.Description.ToString())
                    && Lines.Contains(Skill.Stats.ToString()))) return false;
            }
            const UObject* Texture = Image->GetBrush().GetResourceObject();
            return Test->TestEqual(*Item.ItemId.ToString(), GetNameSafe(Texture), TEXT("T_Item_") + Item.ItemId.ToString());
        }

        template <class T>
        T* VisibleWidget(UWorld* World) const
        {
            TArray<UUserWidget*> Widgets;
            UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, T::StaticClass(), false);
            for (UUserWidget* Widget : Widgets)
            {
                if (Widget->GetOwningPlayer() == World->GetFirstPlayerController()
                    && Widget->GetCachedWidget().IsValid()
                    && Widget->IsVisible()) return Cast<T>(Widget);
            }
            return nullptr;
        }

        bool OpenItemMenu(UEquipmentItemSlotWidget* Item)
        {
            if (!Item) return false;
            const FGeometry& Geometry = Item->GetCachedGeometry();
            const FVector2D Position = Geometry.GetAbsolutePositionAtCoordinates(FVector2D(0.6, 0.5));
            const TSet<FKey> Pressed{EKeys::RightMouseButton};
            const FPointerEvent Event(0, Position, Position, Pressed, EKeys::RightMouseButton, 0.f, FModifierKeysState());
            return Test->TestTrue(TEXT("우클릭 메뉴가 열린다"), Item->TakeWidget()->OnMouseButtonDown(Geometry, Event).IsEventHandled());
        }

        bool CheckBagTabs(UCharacterInventoryPanel* Bag)
        {
            const UHorizontalBox* Tabs = Cast<UHorizontalBox>(Bag->GetWidgetFromName(TEXT("InventoryCategoryTabs")));
            return Test->TestTrue(TEXT("소지품에는 스킬을 제외한 다섯 분류만 남는다"), Tabs && Tabs->GetChildrenCount() == 5
                && !Bag->GetWidgetFromName(TEXT("InventorySkills")));
        }

        bool CheckTab(UInventoryWidget* Inventory, FName Expected)
        {
            for (const FName Page : {FName(TEXT("BasicPage")), FName(TEXT("DetailsPage")), FName(TEXT("SkillsPage"))})
            {
                if (!Test->TestEqual(*Page.ToString(), RunEncounterPIE::IsWidgetVisible(Inventory->GetWidgetFromName(Page)), Expected == Page)) return false;
            }
            return true;
        }

        bool CheckDetails(UInventoryWidget* Inventory, const FRunPartyMember& Member)
        {
            if (!CheckTab(Inventory, TEXT("DetailsPage"))) return false;
            const auto* Reduction = Cast<UTextBlock>(Inventory->GetWidgetFromName(TEXT("DetailReduction")));
            float Total = 0.f;
            for (const FRunEquipmentSlot& Equipped : Member.Equipment.Slots) Total += Member.Items[Equipped.ItemIndex].Armor;
            if (!Test->TestTrue(TEXT("방어도가 착용 장비를 반영한다"), Reduction && Reduction->GetText().EqualTo(FText::AsNumber(FMath::RoundToInt(Total))))) return false;
            const auto* Last = Inventory->GetWidgetFromName(TEXT("DetailsNote"));
            const auto* Page = Inventory->GetWidgetFromName(TEXT("DetailsPage"));
            return Test->TestTrue(TEXT("상세 수치가 캐릭터 영역 안에 표시된다"), Last && Last->GetCachedGeometry().GetLayoutBoundingRect().Bottom <= Page->GetCachedGeometry().GetLayoutBoundingRect().Bottom + 1.f);
        }

        bool CheckMoveSpeed(UInventoryWidget* Inventory, const FGameplayViewState& View, FGuid Id, int32 Bonus)
        {
            const auto* Profile = View.SnapshotPartyPortraits.FindByPredicate([Id](const FRunPartyPortraitView& Entry) { return Entry.CharacterId == Id; });
            const auto* Speed = Cast<UTextBlock>(Inventory->GetWidgetFromName(TEXT("DetailMoveSpeed")));
            if (!Test->TestNotNull(TEXT("민첩 정보"), Profile) || !Test->TestNotNull(TEXT("이동속도 수치"), Speed)) return false;
            const float Base = CombatRoundRules::AttackMoveSpeed(FCombatRoundSkill{}, Profile->Agility);
            const FString Expected = FString::Printf(TEXT("%s (+%d%%)"), *FText::AsNumber(Base * (100 + Bonus) / 100.f).ToString(), Bonus);
            return Test->TestEqual(TEXT("이동속도에 상시 보너스만 반영하고 단위 없이 표시한다"), Speed->GetText().ToString(), Expected);
        }

        bool PreviewGear(UInventoryWidget* Inventory, FGameplayViewState Preview, FGuid Id, const URunStateSubsystem* Run, const TArray<TPair<FName, FGameplayTag>>& Gear)
        {
            // Exercise the real equipment rules in an isolated view without changing the Run.
            // 여정을 변경하지 않고 화면 데이터 사본에 실제 장비 규칙을 적용합니다.
            FRunPartyMember* Member = Preview.PartyMembers.FindByPredicate([Id](const FRunPartyMember& Entry) { return Entry.CharacterId == Id; });
            if (!Test->TestNotNull(TEXT("장비 시험 캐릭터"), Member)) return false;
            for (const auto& Piece : Gear)
            {
                const auto* Item = Run->GetItemShopState().Catalog.FindByPredicate([&Piece](const FRunItemDefinition& Entry) { return Entry.ItemId == Piece.Key; });
                if (!Test->TestNotNull(Piece.Key.ToString(), Item)) return false;
                FRunEquipmentCommand Equip;
                Equip.CharacterId = Id;
                Equip.ExpectedRevision = Member->Equipment.Revision;
                Equip.TargetSlot = Piece.Value;
                Equip.ItemIndex = Member->Items.Add(*Item);
                Member->Items[Equip.ItemIndex].ItemInstanceId = FGuid::NewGuid();
                FText Error;
                if (!Test->TestTrue(Piece.Key.ToString(), RunEquipmentRules::Apply(*Member, Equip, Error))) return false;
            }
            Inventory->RefreshInventory(Preview, Id);
            return Step == EStep::InspectDetails || CheckSkills(Inventory, Preview, *Member);
        }

        bool CheckSkills(UInventoryWidget* Inventory, const FGameplayViewState& View, const FRunPartyMember& Member)
        {
            if (!CheckTab(Inventory, TEXT("SkillsPage"))) return false;
            const auto* List = Cast<UVerticalBox>(Inventory->GetWidgetFromName(TEXT("InventorySkills")));
            if (!Test->TestTrue(TEXT("스킬 행이 표시된다"), List && List->GetChildrenCount() > 0)) return false;
            TArray<FRunEquipmentVisual> Visuals;
            FText Error;
            TArray<FCombatRoundSkill> Actions;
            TSet<FSoftObjectPath> Replaced;
            FCombatRoundUnitView Entry;
            Entry.UnitId = 0;
            if (!RunEquipmentRules::BuildVisuals(Member, Visuals, Error, false) || !RunWeaponActives::Append(Visuals, Entry, Actions, Replaced, Error)) return false;
            const FRunPartyPortraitView* Profile = View.FindPartyPortrait(Member.CharacterId);
            if (!Test->TestNotNull(TEXT("스킬 시간을 정하는 민첩"), Profile)) return false;
            TMap<FString, FString> StatsByName;
            for (int32 Index = 0; Index < List->GetChildrenCount(); ++Index)
            {
                const UUserWidget* Row = Cast<UUserWidget>(List->GetChildAt(Index));
                const auto* Label = Row ? Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("SkillName"))) : nullptr;
                const auto* Stats = Row ? Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("SkillValues"))) : nullptr;
                if (!Test->TestTrue(TEXT("각 스킬의 이름과 수치를 표시한다"), Label && !Label->GetText().IsEmpty()
                    && Stats && !Stats->GetText().IsEmpty())) return false;
                StatsByName.Add(Label->GetText().ToString(), Stats->GetText().ToString());
            }
            for (FCombatRoundSkill Action : Actions)
            {
                const FString* Actual = StatsByName.Find(Action.Name.ToString());
                if (!Test->TestNotNull(TEXT("현재 무기 조합의 전투 스킬을 표시한다"), Actual)) return false;
                // The card shows the windup and whole charge ticks this character's agility gives, with the worn gear's statuses.
                // 카드는 민첩을 반영한 선딜과 틱 단위 충전 시간, 착용 장비의 상태 수치를 표시합니다.
                const float Ticks = Action.CooldownSeconds * CombatRoundRules::ChargeGaugePerSecond / CombatRoundRules::ChargePerTick(Profile->Agility);
                Action.CooldownSeconds = FMath::CeilToInt32(Ticks - 0.001f) * CombatRoundRules::ChargeTickSeconds;
                Action.WindupSeconds *= CombatRoundRules::SkillTimeScale(Profile->Agility);
                const auto Preview = RunWeaponActives::PreviewEquipped(Action, &Visuals);
                if (!Test->TestEqual(Action.Name.ToString(), *Actual, Preview.Values.ToString())) return false;
            }
            return true;
        }

        bool InspectBag(AGameplayPlayerController* Controller, const URunStateSubsystem* Run)
        {
            UWorld* World = Controller->GetWorld();
            UInventoryWidget* Inventory = RunEncounterPIE::FindActiveScreen<UInventoryWidget>(Controller);
            if (!Ready(Controller, Inventory)) return false;
            if (FPlatformTime::Seconds() - VisibleSince < 1.4 && (Step == EStep::InspectBag
                || Step == EStep::Equipped
                || Step == EStep::Unequipped)) return false;
            const FGameplayViewState View = FGameplayViewState::FromRun(Run, FText::GetEmpty());
            const FRunPartyMember* Buyer = View.FindCreatedMember(Controller->GetInventoryCharacterId(View));
            UCharacterInventoryPanel* Bag = Cast<UCharacterInventoryPanel>(Inventory->GetWidgetFromName(TEXT("InventoryPanel")));
            UCharacterEquipmentPanel* Gear = Cast<UCharacterEquipmentPanel>(Inventory->GetWidgetFromName(TEXT("EquipmentPanel")));
            if (!Test->TestTrue(TEXT("내 캐릭터의 장비와 가방이 함께 열린다"), Buyer && Bag
                && Gear)) return End();
            if (Step == EStep::InspectBag)
            {
                Test->TestNull(TEXT("가방을 열면 기존 건물 강조를 해제한다"), Controller->GetFocusedTownBuilding());
                Controller->SetFocusedTownBuilding(ExpectedShop.Get());
                Test->TestNull(TEXT("가방을 보는 동안 뒤쪽 상점을 선택할 수 없다"), Controller->GetFocusedTownBuilding());
                if (!CheckBagTabs(Bag) || !CheckTab(Inventory, TEXT("BasicPage"))) return End();
                if (!CheckGoldTooltip(Bag, Run, TEXT("03_GoldInterest"))) return End();
                UImage* Image = Cast<UImage>(Inventory->GetWidgetFromName(TEXT("CharacterPortrait")));
                if (!Test->TestTrue(TEXT("전신 렌더 타깃이 연결된다"), Image && Image->GetBrush().GetResourceObject())) return End();
                for (const TCHAR* Name : {TEXT("CharacterName"), TEXT("CharacterHP"), TEXT("CharacterMP"), TEXT("CharacterStrength"), TEXT("CharacterAgility"), TEXT("CharacterIntelligence")})
                {
                    const UTextBlock* Value = Cast<UTextBlock>(Inventory->GetWidgetFromName(Name));
                    if (!Test->TestTrue(Name, Value && !Value->GetText().IsEmpty()
                        && Value->GetText().ToString() != TEXT("—"))) return End();
                }
                if (!Capture(World, TEXT("08_Inventory"))) return End();
                return Advance(EStep::InspectDetails, Click(Inventory, TEXT("Button_DetailsTab")));
            }
            if (Step == EStep::InspectDetails)
            {
                if (!CheckDetails(Inventory, *Buyer) || !CheckMoveSpeed(Inventory, View, Buyer->CharacterId, 0)) return End();
                if (!Capture(World, TEXT("08a_Details"))) return End();
                const FGameplayTag Feet = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Feet"));
                return Advance(EStep::InspectBoots, PreviewGear(Inventory, View, Buyer->CharacterId, Run, {{TEXT("Common_Feet_Rush"), Feet}}));
            }
            if (Step == EStep::InspectBoots)
            {
                if (!CheckMoveSpeed(Inventory, View, Buyer->CharacterId, 8) || !Capture(World, TEXT("08a_Boots"))) return End();
                Inventory->RefreshInventory(View, Buyer->CharacterId);
                if (!CheckMoveSpeed(Inventory, View, Buyer->CharacterId, 0)) return End();
                return Advance(EStep::InspectSkills, Click(Inventory, TEXT("Button_SkillsTab")));
            }
            if (Step == EStep::InspectSkills)
            {
                if (!CheckSkills(Inventory, View, *Buyer) || !Capture(World, TEXT("08b_Skills"))) return End();
                return Advance(EStep::InspectScatter, PreviewGear(Inventory, View, Buyer->CharacterId, Run, {{TEXT("Common_Bow_Spread"), URunEquipmentCatalog::GetWeaponSlot(0)}}));
            }
            if (Step == EStep::InspectScatter)
            {
                if (!Capture(World, TEXT("08b_Scatter"))) return End();
                const TPair<FName, FGameplayTag> Main(TEXT("Weapon_Dagger_Purple"), URunEquipmentCatalog::GetWeaponSlot(0));
                const TPair<FName, FGameplayTag> Off(TEXT("Weapon_Dagger_White"), URunEquipmentCatalog::GetWeaponSlot(1));
                return Advance(EStep::InspectDaggers, PreviewGear(Inventory, View, Buyer->CharacterId, Run, {Main, Off}));
            }
            if (Step == EStep::InspectDaggers)
            {
                if (!Capture(World, TEXT("08b_Daggers"))) return End();
                Inventory->RefreshInventory(View, Buyer->CharacterId);
                return Advance(EStep::RestoreGear, CheckSkills(Inventory, View, *Buyer));
            }
            if (Step == EStep::RestoreGear)
            {
                UWidget* SlotWidget = HandCell(Gear);
                return Advance(EStep::EquippedSkills, Drag(PurchasedCell(Bag), SlotWidget, SlotWidget));
            }
            if (Step == EStep::EquippedSkills)
            {
                if (!CheckSkills(Inventory, View, *Buyer) || !Capture(World, TEXT("08c_EquippedSkills"))) return End();
                return Advance(EStep::Equipped, Click(Inventory, TEXT("Button_BasicTab")));
            }
            if (Step == EStep::Equipped)
            {
                if (!CheckTab(Inventory, TEXT("BasicPage"))) return End();
                if (!Test->TestEqual(TEXT("The equip request advanced the equipment revision."), Buyer->Equipment.Revision, ExpectedEquipmentRevision)) return End();
                const int32 EquippedIndex = RunEquipmentRules::FindItemIndexAtSlot(*Buyer, URunEquipmentCatalog::GetWeaponSlot(Hand));
                if (!Test->TestEqual(TEXT("The selected hand holds the purchased item."), EquippedIndex, ExpectedItems - 1)) return End();
                if (Purchase.Item.Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Bow.Common"))))
                {
                    const int32 OffHand = RunEquipmentRules::FindItemIndexAtSlot(*Buyer, URunEquipmentCatalog::GetWeaponSlot(1));
                    if (!Test->TestEqual(TEXT("The bow leaves the starting shield in the bag."), OffHand, INDEX_NONE)) return End();
                }
                if (!Capture(World, TEXT("02b_Equipped"))) return End();
                UWidget* SlotWidget = HandCell(Gear);
                if (!CheckIcon(SlotWidget, Purchase.Item) || !CaptureTooltip(World, SlotWidget, TEXT("02c_EquippedDetails"))) return End();
                if (!Click(Inventory, TEXT("Button_DetailsTab"))) return End();
                return Advance(EStep::UnequippedDetails, Drag(SlotWidget, Bag, Bag));
            }
            if (Step == EStep::UnequippedDetails)
            {
                if (!CheckDetails(Inventory, *Buyer)) return End();
                return Advance(EStep::Unequipped, Click(Inventory, TEXT("Button_BasicTab")));
            }
            if (Step == EStep::Unequipped)
            {
                if (!Test->TestEqual(TEXT("The unequip request advanced the equipment revision."), Buyer->Equipment.Revision, ExpectedEquipmentRevision + 1)) return End();
                if (!Test->TestFalse(TEXT("The weapon is no longer equipped."), RunEquipmentRules::IsItemEquipped(*Buyer, ExpectedItems - 1))) return End();
                if (!CheckIcon(PurchasedCell(Bag), Purchase.Item)) return End();
                return Advance(EStep::Actions, OpenItemMenu(PurchasedCell(Bag)));
            }
            if (Step == EStep::Sent)
            {
                if (!Test->TestTrue(TEXT("전달 명령이 한 번 반영된다"), Buyer->Equipment.Revision > ExpectedEquipmentRevision + 1)) return End();
                int32 Copies = 0;
                for (const FRunPartyMember& Member : View.PartyMembers)
                {
                    for (const FRunItemDefinition& Item : Member.Items) if (Item.ItemInstanceId == Purchase.Item.ItemInstanceId) ++Copies;
                }
                if (!Test->TestEqual(TEXT("전달 또는 반환 후 원본은 하나만 남는다"), Copies, 1)) return End();
                if (Buyer->Items.ContainsByPredicate([this](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Purchase.Item.ItemInstanceId; }))
                {
                    if (!Test->TestNotNull(TEXT("반환 알림이 도착한다"), VisibleWidget<UInventoryNoticeWidget>(World))) return End();
                    if (!Capture(World, TEXT("11_Returned"))) return End();
                }
                Controller->SetFocusedTownBuilding(ExpectedShop.Get());
                if (!Test->TestFalse(TEXT("가방 뒤쪽의 상점에 들어갈 수 없다"), Controller->ActivateFocusedTownBuilding())) return End();
                Controller->RequestToggleInventory();
                return Advance(EStep::EnterInn);
            }
            UInventoryItemMenu* Menu = VisibleWidget<UInventoryItemMenu>(World);
            if (!Test->TestNotNull(TEXT("아이템 우클릭 창"), Menu)) return End();
            const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(Inventory->TakeWidget());
            if (Step == EStep::Actions)
            {
                if (!Capture(World, TEXT("09_Actions"), Window)) return End();
                return Advance(EStep::Recipients, Click(Menu, TEXT("MenuAction3")));
            }
            if (!Capture(World, TEXT("10_Recipients"), Window)) return End();
            FGuid ExpectedRecipient;
            int32 ActionIndex = 0;
            for (const FRunPartyMember& Ally : View.PartyMembers)
            {
                if (Ally.CharacterId == Buyer->CharacterId) continue;
                const FName Key(*FString::Printf(TEXT("MenuAction%d"), ++ActionIndex));
                const UButton* Button = Cast<UButton>(Menu->GetWidgetFromName(Key));
                const UTextBlock* Label = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
                if (!Test->TestNotNull(TEXT("전달 대상 이름표"), Label)) return End();
                const FString Expected = FString::Printf(TEXT("[%d] %s"), Ally.SlotIndex + 1, *Ally.CharacterName.ToString());
                Test->TestEqual(TEXT("동명이인은 원래 파티 칸 번호로 구별한다"), Label->GetText().ToString(), Expected);
                Test->TestEqual(TEXT("전달 대상의 툴팁에도 같은 번호와 이름을 표시한다"), Button->GetToolTipText().ToString(), Expected);
                if (ActionIndex == 1) ExpectedRecipient = Ally.CharacterId;
            }
            if (!Test->TestEqual(TEXT("전달 대상 세 명을 표시한다"), ActionIndex, 3)) return End();
            FGuid Selected;
            const FBagItemRecipientDelegate Submit = Menu->OnBagChange;
            Menu->OnBagChange.BindLambda([&Selected, Submit](FGuid Id)
            {
                Selected = Id;
                Submit.ExecuteIfBound(Id);
            });
            const bool bClicked = Click(Menu, TEXT("MenuAction1"));
            Menu->OnBagChange = Submit;
            Test->TestEqual(TEXT("선택한 칸의 캐릭터 식별자를 전달한다"), Selected, ExpectedRecipient);
            return Advance(EStep::Sent, bClicked);
        }

        UEquipmentItemSlotWidget* PurchasedCell(UCharacterInventoryPanel* Bag) const
        {
            UVerticalBox* Items = Cast<UVerticalBox>(Bag->GetWidgetFromName(TEXT("InventoryItems")));
            if (!Items || Items->GetChildrenCount() == 0) return nullptr;
            return Cast<UEquipmentItemSlotWidget>(Items->GetChildAt(Items->GetChildrenCount() - 1));
        }

        UEquipmentItemSlotWidget* HandCell(UCharacterEquipmentPanel* Gear) const
        {
            UEquipmentItemSlotWidget* Found = nullptr;
            const FString Label = Hand == 0 ? TEXT("주 무기") : TEXT("보조 무기");
            Gear->WidgetTree->ForEachWidget([&Found, &Label](UWidget* Child)
            {
                UEquipmentItemSlotWidget* Cell = Cast<UEquipmentItemSlotWidget>(Child);
                if (!Cell) return;
                Cell->WidgetTree->ForEachWidget([Cell, &Found, &Label](UWidget* Part)
                {
                    const UTextBlock* Text = Cast<UTextBlock>(Part);
                    if (Text && Text->GetText().ToString() == Label) Found = Cell;
                });
            });
            return Found;
        }

        // Route drag events directly through the visible Slate widgets, keeping the user's physical cursor still.
        // 실제 마우스 커서를 움직이지 않고 보이는 Slate 위젯에 드래그 이벤트를 전달합니다.
        bool Drag(UWidget* Source, UWidget* Target, UWidget* DropArea)
        {
            if (!Test->TestTrue(TEXT("The drag source and drop area are visible."), RunEncounterPIE::IsWidgetVisible(Source) && RunEncounterPIE::IsWidgetVisible(DropArea))) return false;
            const FVector2D Center(0.5, 0.5);
            const FVector2D From = Source->GetCachedGeometry().GetAbsolutePositionAtCoordinates(Center);
            const FVector2D To = DropArea->GetCachedGeometry().GetAbsolutePositionAtCoordinates(Center);
            const TSet<FKey> Held = {EKeys::LeftMouseButton};
            const TSet<FKey> Released;
            const FPointerEvent Press(0, From, From, Held, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
            const FPointerEvent Release(0, To, From, Released, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
            const FReply DragReply = Source->TakeWidget()->OnDragDetected(Source->GetCachedGeometry(), Press);
            const TSharedPtr<FDragDropOperation> Operation = DragReply.GetDragDropContent();
            if (!Test->TestTrue(TEXT("The actual gear cell provided its drag operation."), Operation.IsValid())) return false;
            const FReply DropReply = Target->TakeWidget()->OnDrop(Target->GetCachedGeometry(), FDragDropEvent(Release, Operation));
            Operation->OnDrop(DropReply.IsEventHandled(), Release);
            return Test->TestTrue(TEXT("The gear panel handled the drop."), DropReply.IsEventHandled());
        }

        bool ActivateService(AGameplayPlayerController* Controller, FGameplayTag TownTag, bool bInn)
        {
            ATownBuilding* Building = Controller->FindTownService(TownTag, bInn);
            const FString Name = bInn ? TEXT("여관") : TEXT("촌장");
            if (!Test->TestNotNull(Name + TEXT("을 찾는다"), Building)) return false;
            Controller->SetFocusedTownBuilding(Building);
            return Test->TestTrue(Name + TEXT("에 포커스하고 상호작용한다"), Controller->GetFocusedTownBuilding() == Building && Controller->ActivateFocusedTownBuilding());
        }

        bool CheckInn(AGameplayPlayerController* Controller, const URunStateSubsystem* Run, UTownInnWidget* Inn)
        {
            const FGameplayViewState View = FGameplayViewState::FromRun(Run, FText::GetEmpty());
            const FGuid Id = Controller->GetInventoryCharacterId(View);
            const FRunPartyMember* Member = View.FindCreatedMember(Id);
            const FRunShopBuyerView* Resources = View.ResourceViews.FindByPredicate([Id](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Id; });
            if (!Test->TestTrue(TEXT("여관에서 본인의 체력과 마나를 확인한다"), Member && Resources)) return false;
            if (!Test->TestTrue(TEXT("오늘의 요리와 손님 두 명"), Resources->Inn.Meal.IsValid() && Resources->Inn.Trade.IsValid()
                && Resources->Inn.Story.IsValid())) return false;
            for (const TCHAR* Name : {TEXT("Button_Rest"), TEXT("Button_Meditation"), TEXT("Button_Treatment")})
            {
                const UButton* Button = Cast<UButton>(Inn->GetWidgetFromName(Name));
                if (!Test->TestTrue(FString(Name) + TEXT(" 버튼이 보인다"), RunEncounterPIE::IsWidgetVisible(Button))) return false;
                if (Member->Gold >= 1 && !Test->TestTrue(FString(Name) + TEXT(" 전투 자원이 가득 차도 선택 가능"), Button->GetIsEnabled())) return false;
            }
            return true;
        }

        bool CheckStarterItems(const TArray<FRunPartyMember>& Party, bool bFirstClaim)
        {
            const FGameplayTag White = FGameplayTag::RequestGameplayTag(TEXT("Item.Rarity.White"));
            if (!Test->TestEqual(TEXT("파티 전원의 아이템을 확인한다"), Party.Num(), BeforeKit.Num())) return false;
            for (const FRunPartyMember& Member : Party)
            {
                const int32* Before = BeforeKit.Find(Member.CharacterId);
                const FString Name = Member.CharacterName.ToString();
                if (!Test->TestNotNull(Name + TEXT("의 수령 전 소지품 수"), Before)) return false;
                if (!Test->TestEqual(Name + TEXT("의 소지품은 최초 수령 전보다 3개 많다"), Member.Items.Num(), *Before + 3)) return false;
                for (int32 Index = *Before; Index < Member.Items.Num(); ++Index)
                {
                    const FRunItemDefinition& Item = Member.Items[Index];
                    if (!Test->TestEqual(Name + TEXT("의 지원 장비는 흰색이다"), Item.RarityTag, White)) return false;
                    if (bFirstClaim)
                    {
                        if (!Test->TestTrue(TEXT("지원 장비마다 고유한 식별자가 있다"), Item.ItemInstanceId.IsValid() && !KitOwners.Contains(Item.ItemInstanceId))) return false;
                        KitOwners.Add(Item.ItemInstanceId, Member.CharacterId);
                    }
                    else if (!Test->TestEqual(TEXT("수령한 장비와 소유자가 유지된다"), KitOwners.FindRef(Item.ItemInstanceId), Member.CharacterId)) return false;
                }
            }
            return true;
        }

        bool PrepareRecoveryGuest(AGameplayPlayerController* Controller, URunStateSubsystem* Run)
        {
            // Injure only the human guest in the disposable PIE checkpoint before testing a real purchase.
            // 실제 결제를 시험하기 위해 일회용 PIE 저장에서만 직접 조작하는 투숙객의 생명력과 마나를 줄입니다.
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test->TestTrue(TEXT("검증 전용 파티 저장"), Saved.IsValid() && Saved->Identity.RunId == RunId)) return false;
            const FGuid Id = Controller->GetInventoryCharacterId(Controller->GetCurrentViewState());
            auto* Guest = Saved->Party.FindByPredicate([Id](const FRunPartyMember& Entry) { return Entry.CharacterId == Id; });
            if (!Test->TestNotNull(TEXT("직접 조작하는 회복 대상"), Guest)) return false;
            FProfessionDefinition Stats;
            if (!Test->TestTrue(TEXT("회복 대상의 능력치"), Run->ResolveMemberProfession(*Guest, Stats, Error))) return false;
            Guest->CurrentHP = Stats.MaxHP * 0.5f;
            Guest->CurrentMP = 0.f;
            InnBalance = Guest->Gold;
            return Test->TestTrue(TEXT("부상한 캐릭터로 이어하기"), FRunCheckpointStorage::Save(Saved.Get(), Slot, Error) && Run->LoadStandaloneCheckpoint(Error));
        }

        bool ChooseHotSpring(URunStateSubsystem* Run)
        {
            // Only change the encounter seed in this test's new checkpoint, then follow the normal town selection.
            // 이번 테스트에서 생성한 저장의 인카운터 시드만 변경하고 일반 마을 선택 절차를 따릅니다.
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test->TestTrue(TEXT("온천 검증 전용 저장 확인"), Saved.IsValid() && Saved->Identity.RunId == RunId)) return false;
            for (int32 Seed = 1; Seed <= 4096; ++Seed)
            {
                Saved->TargetRun.EncounterSeed = Seed;
                const FRunTownDefinition* Town = RunTownLayout::SelectTown(Saved->TargetRun, 2);
                if (!Town || !RunTownServices::IsHotSpring(Town->TownTag)) continue;
                return Test->TestTrue(TEXT("다음 마을이 온천인 저장을 불러온다"), FRunCheckpointStorage::Save(Saved.Get(), Slot, Error) && Run->LoadStandaloneCheckpoint(Error));
            }
            Test->AddError(TEXT("2구간에 온천 마을이 나오는 시드를 찾지 못했습니다."));
            return false;
        }

        bool PrepareWorkshop(URunStateSubsystem* Run)
        {
            // Claim real white equipment in the isolated first town before travelling to the workshop.
            // 격리한 첫 마을에서 실제 흰색 장비를 수령하고 공방으로 출발합니다.
            const auto* Member = Run->GetPartyMembers().FindByPredicate([](const FRunPartyMember& Entry) { return Entry.bPlayerControlled; });
            if (!Test->TestNotNull(TEXT("공방 재료를 받을 본인"), Member)) return false;
            const int32 Before = Member->Items.Num();
            const FRunAccountId Owner = Member->OwnerAccountId;
            FRunTownServiceCommand Kit;
            Kit.CharacterId = Member->CharacterId;
            Kit.TownTag = RunTownLayout::GetBasicTownTag();
            Kit.Visit = 1;
            Kit.Service = ETownService::StarterKit;
            FText Error;
            if (!Test->TestTrue(TEXT("첫 마을 촌장의 지원 세트를 수령한다"), Run->UseTownService(Owner, Kit, Error))) return false;
            Member = Run->GetPartyMembers().FindByPredicate([&Kit](const FRunPartyMember& Entry) { return Entry.CharacterId == Kit.CharacterId; });
            if (!Test->TestTrue(TEXT("공방에 가져갈 여분 세 개를 받는다"), Member && Member->Items.Num() == Before + 3)) return false;
            for (int32 Index = Before; Index < Member->Items.Num(); ++Index)
            {
                const FRunItemDefinition& Item = Member->Items[Index];
                if (!Test->TestTrue(TEXT("공통 흰색 장비 세 개는 서로 다른 사본이다"), RunWorkshop::Rank(Item) == 0 && Item.Tags.HasTag(RunItemCatalog::GetCommonTag())
                    && Item.ItemInstanceId.IsValid() && !WorkshopMaterials.Contains(Item.ItemInstanceId))) return false;
                WorkshopMaterials.Add(Item.ItemInstanceId);
            }
            return true;
        }

        bool ChooseEncounterTown(URunStateSubsystem* Run)
        {
            if (!FParse::Param(FCommandLine::Get(), TEXT("ProjectATownShopReview")))
            {
                if (EncounterTown == FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.GoblinJunk"))) WorkshopEvent = TEXT("Goblin_Exchange");
                if (EncounterTown == FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.DwarfMine"))) WorkshopEvent = TEXT("Dwarf_Forge");
                if (!WorkshopEvent.IsNone() && !PrepareWorkshop(Run)) return false;
            }
            // Only change the encounter seed in this test's new checkpoint, then travel through the normal town order.
            // 이번 테스트에서 생성한 저장의 인카운터 시드만 변경하고 일반 마을 순서대로 이동합니다.
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test->TestTrue(TEXT("인카운터 검증 전용 저장 확인"), Saved.IsValid() && Saved->Identity.RunId == RunId)) return false;
            for (int32 Visit = 2; Visit <= 9; ++Visit)
            {
                for (int32 Seed = 1; Seed <= 4096; ++Seed)
                {
                    Saved->TargetRun.EncounterSeed = Seed;
                    const FRunTownDefinition* Town = RunTownLayout::SelectTown(Saved->TargetRun, (Visit - 1) * 2);
                    if (!Town || Town->TownTag != EncounterTown) continue;
                    if (!Test->TestTrue(TEXT("목표 마을로 이어지는 저장을 불러온다"), FRunCheckpointStorage::Save(Saved.Get(), Slot, Error) && Run->LoadStandaloneCheckpoint(Error))) return false;
                    for (int32 Travelled = 1; Travelled < Visit; ++Travelled) if (!AdvanceToNextTown(Run)) return false;
                    return Test->TestTrue(TEXT("목표 마을 도착"), Run->GetEncounterProgress().TownTag == EncounterTown);
                }
            }
            Test->AddError(TEXT("목표 마을이 나오는 시드를 찾지 못했습니다."));
            return false;
        }

        bool PickEncounterRow(UTownEncounterWidget* Screen, int32 Index)
        {
            const UVerticalBox* List = Cast<UVerticalBox>(Screen->GetWidgetFromName(TEXT("OptionList")));
            UTownEncounterOption* Row = List ? Cast<UTownEncounterOption>(List->GetChildAt(Index)) : nullptr;
            return Click(Row, TEXT("Button_Option"));
        }

        bool PickWorkshopMaterials(UTownEncounterWidget* Screen, const FGameplayViewState& View, bool bForge)
        {
            const FRunPartyMember* Guest = View.FindCreatedMember(BathGuest);
            if (!Test->TestNotNull(TEXT("광장 공방 이용자"), Guest)) return false;
            WorkshopMaterials.SetNum(bForge ? 3 : 1);
            int32 Row = 0;
            int32 Picked = 0;
            for (int32 Index = 0; Index < Guest->Items.Num(); ++Index)
            {
                const FGuid Id = Guest->Items[Index].ItemInstanceId;
                WorkshopInventory.Add(Id);
                if (!RunWorkshop::CanOffer(*Guest, Index, bForge)) continue;
                if (WorkshopMaterials.Contains(Id))
                {
                    if (!PickEncounterRow(Screen, Row)) return false;
                    ++Picked;
                }
                ++Row;
            }
            if (!Test->TestEqual(TEXT("지원 장비를 재료 행에서 직접 고른다"), Picked, WorkshopMaterials.Num())) return false;
            const auto* Summary = Cast<UTextBlock>(Screen->GetWidgetFromName(TEXT("StatHealth")));
            return Test->TestTrue(TEXT("사라질 장비 개수가 표시된다"), RunEncounterPIE::IsWidgetVisible(Summary) && Summary->GetText().ToString().Contains(bForge ? TEXT("3 / 3") : TEXT("1 / 1")));
        }

        bool CheckWorkshopResult(UTownEncounterWidget* Screen, const FGameplayViewState& View, bool bForge, bool& bPending)
        {
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test->TestTrue(TEXT("공방 이용 직후 검증 전용 저장 확인"), Saved.IsValid() && Saved->Identity.RunId == RunId)) return false;
            const auto Match = [this](const auto& Entry) { return Entry.CharacterId == BathGuest; };
            const auto* Buyer = View.ResourceViews.FindByPredicate(Match);
            const auto* State = Buyer ? Buyer->Encounters.FindByPredicate([this](const FRunTownEncounterView& Entry) { return Entry.EncounterId == WorkshopEvent; }) : nullptr;
            const FRunPartyMember* Stored = Saved->Party.FindByPredicate(Match);
            const auto* Receipt = Saved->TargetRun.TownEncounter.Records.FindByPredicate([this](const FRunTownEncounterRecord& Record)
            {
                return Record.Request.CharacterId == BathGuest && Record.Request.EncounterId == WorkshopEvent;
            });
            if (!Test->TestTrue(TEXT("고른 장비만 한 번 맡겼다"), State && Stored && Receipt
                && State->Uses == 1 && State->Last.Request.RequestId == Receipt->Request.RequestId
                && Receipt->Request.Materials == WorkshopMaterials)) return false;
            if (!Test->TestTrue(TEXT("교환은 두 번 남고 합성은 계속 이용할 수 있다"), bForge ? State->Remaining > 0 : State->Remaining == 2)) return false;
            bPending = RunWorkshop::IsPending(*Receipt);
            if (!Test->TestEqual(TEXT("지급 대기 중에는 재료만 소모한다"), Stored->Items.Num(), WorkshopInventory.Num() - WorkshopMaterials.Num() + (bPending ? 0 : 1))) return false;
            for (const FGuid& Id : WorkshopInventory)
            {
                const bool bKept = Stored->Items.ContainsByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Id; });
                if (!Test->TestEqual(TEXT("선택한 사본만 사라지고 다른 장비는 남는다"), bKept, !WorkshopMaterials.Contains(Id))) return false;
            }
            if (bPending)
            {
                const auto* List = Cast<UVerticalBox>(Screen->GetWidgetFromName(TEXT("OptionList")));
                if (!Test->TestNotNull(TEXT("합성 결과 후보 목록"), List)) return false;
                int32 VisibleRows = 0;
                for (int32 Index = 0; Index < List->GetChildrenCount(); ++Index) if (RunEncounterPIE::IsWidgetVisible(List->GetChildAt(Index))) ++VisibleRows;
                if (!Test->TestTrue(TEXT("합성 대성공이면 저장된 세 후보를 제시한다"), bForge && WorkshopChoices.IsEmpty()
                    && VisibleRows == 3 && Receipt->Item.IsEmpty()
                    && Receipt->WorkshopChoices == State->Last.WorkshopChoices)) return false;
                WorkshopChoices = Receipt->WorkshopChoices;
                return Capture(Screen->GetWorld(), TEXT("03_Choices")) && PickEncounterRow(Screen, 1)
                    && Click(Screen, TEXT("Button_Use")) && Click(Screen, TEXT("Button_Use"));
            }
            if (WorkshopChoices.IsEmpty() && !Test->TestEqual(TEXT("즉시 지급은 후보 한 개"), Receipt->WorkshopChoices.Num(), 1)) return false;
            if (!WorkshopChoices.IsEmpty()
                && !Test->TestTrue(TEXT("고정 후보 중 두 번째 장비가 지급된다"), Receipt->WorkshopChoices == WorkshopChoices
                    && Receipt->WorkshopClaim.OptionId == WorkshopChoices[1] && Receipt->OptionId == WorkshopChoices[1])) return false;
            const auto* Reward = Stored->Items.FindByPredicate([this](const FRunItemDefinition& Item) { return !WorkshopInventory.Contains(Item.ItemInstanceId); });
            const auto* Result = Cast<UTextBlock>(Screen->GetWidgetFromName(TEXT("EncounterResult")));
            if (!Test->TestTrue(TEXT("저장된 보상과 화면의 지급 결과가 일치한다"), Reward && Reward->ItemInstanceId.IsValid()
                && Reward->ItemId == Receipt->OptionId && Reward->DisplayName.EqualTo(Receipt->Item)
                && RunEncounterPIE::IsWidgetVisible(Result) && Result->GetText().ToString().Contains(Receipt->Item.ToString()))) return false;
            return Test->TestTrue(TEXT("합성은 등급 상승, 교환은 같은 등급의 다른 장비"), bForge ? RunWorkshop::Rank(*Reward) > 0
                : RunWorkshop::Rank(*Reward) == 0 && !Receipt->WorkshopInputs.Contains(Reward->ItemId));
        }

        bool PickSchoolLesson(UTownEncounterWidget* Screen, const FGameplayViewState& View, const RunTownEncounters::FEncounter& Encounter)
        {
            const FRunPartyMember* Student = View.FindCreatedMember(BathGuest);
            const auto* List = Cast<UVerticalBox>(Screen->GetWidgetFromName(TEXT("OptionList")));
            if (!Test->TestTrue(TEXT("본인이 세 수업 중 하나를 방문당 한 번 배운다"), Student && Student->bPlayerControlled && List
                && Encounter.Mode == RunTownEncounters::EMode::Choose && !Encounter.bPartyTarget && !Encounter.bPairTarget
                && Encounter.Uses == 1 && Encounter.Options.Num() == 3)) return false;
            TArray<FRunEquipmentVisual> Gear;
            FText Error;
            if (!Test->TestTrue(TEXT("수업 전 장착 장비 확인"), RunEquipmentRules::BuildVisuals(*Student, Gear, Error, false))) return false;
            ExpectedGold = Student->Gold;
            ExpectedLessonEffects = Student->TownGrowth.Effects;
            int32 Choice = INDEX_NONE;
            for (const TCHAR* School : {TEXT("Icicle"), TEXT("Fire"), TEXT("Spark")})
            {
                const FName Id(*FString::Printf(TEXT("Lesson_%s"), School));
                const int32 Index = Encounter.Options.IndexOfByPredicate([Id](const RunTownEncounters::FOption& Entry) { return Entry.Id == Id; });
                if (!Test->TestTrue(Id.ToString(), Index != INDEX_NONE)) return false;
                const auto& Option = Encounter.Options[Index];
                const auto* Row = Cast<UTownEncounterOption>(List->GetChildAt(Index));
                const auto* Name = Row ? Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("OptionName"))) : nullptr;
                const FGameplayTag Effect = FGameplayTag::RequestGameplayTag(FName(*FString::Printf(TEXT("Town.Effect.Lesson.%s"), School)), false);
                const FGameplayTag Skill = FGameplayTag::RequestGameplayTag(FName(*FString::Printf(TEXT("Skill.Active.%s"), School)), false);
                if (!Test->TestTrue(Id.ToString() + TEXT(" 무료 수업과 효과가 일치한다"), Option.Gold == 0 && Effect.IsValid() && Option.Effect == Effect
                    && Skill.IsValid() && RunEncounterPIE::IsWidgetVisible(Row) && Name && Name->GetText().EqualTo(Option.Name))) return false;
                // Pick a spell the current weapon does not grant so combat must obtain it from the lesson.
                // 전투에서 수업으로 추가된 스킬을 구분하기 위해 현재 무기에 없는 주문을 고릅니다.
                if (Choice != INDEX_NONE || Gear.ContainsByPredicate([Skill](const FRunEquipmentVisual& Item) { return Item.ItemTags.HasTagExact(Skill); })) continue;
                Choice = Index;
                LessonOption = Id;
                LessonSkill = Skill;
                ExpectedLessonEffects.AddTag(Effect);
            }
            return Test->TestTrue(TEXT("장비에 없는 주문을 수업에서 선택"), Choice != INDEX_NONE) && PickEncounterRow(Screen, Choice);
        }

        bool CheckSchoolLesson(UTownEncounterWidget* Screen, const FGameplayViewState& View)
        {
            const FRunPartyMember* Student = View.FindCreatedMember(BathGuest);
            const UWidget* Use = Screen->GetWidgetFromName(TEXT("Button_Use"));
            if (!Test->TestTrue(TEXT("무료로 선택한 수업 하나만 배우고 재수강이 막힌다"), Student && Student->Gold == ExpectedGold
                && Student->TownGrowth.Effects == ExpectedLessonEffects && Use && !Use->GetIsEnabled())) return false;
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test->TestTrue(TEXT("수강 직후 전용 저장 확인"), Saved.IsValid() && Saved->Identity.RunId == RunId)) return false;
            const auto* Stored = Saved->Party.FindByPredicate([this](const FRunPartyMember& Member) { return Member.CharacterId == BathGuest; });
            const auto* Receipt = Saved->TargetRun.TownEncounter.Records.FindByPredicate([this](const FRunTownEncounterRecord& Record)
            {
                return Record.Request.CharacterId == BathGuest && Record.Request.EncounterId == TEXT("School_Lesson");
            });
            return Test->TestTrue(TEXT("본인의 수강 기록과 장비 외 학습 효과를 함께 저장한다"), Stored && Stored->Gold == ExpectedGold
                && Stored->TownGrowth.Effects == ExpectedLessonEffects && Receipt && Receipt->Gold == 0
                && Receipt->Request.TargetId == BathGuest && Receipt->Request.OptionId == LessonOption && Receipt->OptionId == LessonOption);
        }

        bool CheckLessonSkills(UInventoryWidget* Inventory)
        {
            if (!CheckTab(Inventory, TEXT("SkillsPage"))) return false;
            const auto* List = Cast<UVerticalBox>(Inventory->GetWidgetFromName(TEXT("InventorySkills")));
            const auto Preview = RunWeaponActives::Preview(FGameplayTagContainer(LessonSkill));
            if (!Test->TestTrue(TEXT("수업 주문과 가방 스킬 목록 확인"), List && Preview.Num() == 1)) return false;
            int32 Matching = 0;
            for (int32 Index = 0; Index < List->GetChildrenCount(); ++Index)
            {
                const auto* Row = Cast<UUserWidget>(List->GetChildAt(Index));
                if (!RunEncounterPIE::IsWidgetVisible(Row)) continue;
                const auto* Source = Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("SkillSource")));
                if (!Source || !Source->GetText().ToString().Contains(TEXT("마법학교 특별 수업"))) continue;
                const auto* Name = Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("SkillName")));
                const auto* Values = Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("SkillValues")));
                if (!Test->TestTrue(TEXT("선택한 수업의 스킬명과 MP 무료 표시"), Name && Name->GetText().ToString().Contains(Preview[0].Name.ToString())
                    && Values && Values->GetText().ToString().Contains(TEXT("MP 무료")))) return false;
                ++Matching;
            }
            return Test->TestEqual(TEXT("수업으로 배운 스킬 한 줄"), Matching, 1);
        }

        bool CheckSpringMenu(UTownEncounterWidget* Screen, const RunTownEncounters::FEncounter& Encounter)
        {
            const UVerticalBox* List = Cast<UVerticalBox>(Screen->GetWidgetFromName(TEXT("OptionList")));
            if (!Test->TestTrue(TEXT("본인이 한 번 이용하는 샘물"), Encounter.Mode == RunTownEncounters::EMode::Spring
                && !Encounter.bPartyTarget && !Encounter.bPairTarget
                && Encounter.Uses == 1 && Encounter.ConfirmLabel.IsEmpty())) return false;
            if (!Test->TestTrue(TEXT("샘물의 0~9G 선택지 10개"), List && List->GetChildrenCount() == 10
                && Encounter.Options.Num() == 10)) return false;
            for (int32 Gold = 0; Gold <= 9; ++Gold)
            {
                const auto& Option = Encounter.Options[Gold];
                const FName Expected(*FString::Printf(TEXT("Spring_%d"), Gold));
                const auto* Row = Cast<UTownEncounterOption>(List->GetChildAt(Gold));
                const UTextBlock* Name = Row ? Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("OptionName"))) : nullptr;
                if (!Test->TestTrue(Expected.ToString(), Option.Id == Expected && Option.Gold == -Gold
                    && RunEncounterPIE::IsWidgetVisible(Row) && Name && Name->GetText().EqualTo(Option.Name))) return false;
            }
            // A selected free option distinguishes full resources from a missing choice or insufficient gold.
            // 무료 행을 선택해 미선택이나 골드 부족과 구별하고 자원이 가득 찬 경우의 거절을 확인합니다.
            if (!PickEncounterRow(Screen, 0)) return false;
            const UWidget* Use = Screen->GetWidgetFromName(TEXT("Button_Use"));
            const auto* Status = Cast<UTextBlock>(Screen->GetWidgetFromName(TEXT("EncounterStatus")));
            return Test->TestTrue(TEXT("HP와 MP가 가득 차면 무료 샘물도 거절하고 이유를 표시한다"), RunEncounterPIE::IsWidgetVisible(Use) && !Use->GetIsEnabled()
                && RunEncounterPIE::IsWidgetVisible(Status) && Status->GetText().ToString().Contains(TEXT("HP"))
                && Status->GetText().ToString().Contains(TEXT("MP")));
        }

        bool CheckSpringResult(UTownEncounterWidget* Screen, const FGameplayViewState& View)
        {
            const auto Match = [this](const auto& Entry) { return Entry.CharacterId == BathGuest; };
            const auto* Stats = View.ResourceViews.FindByPredicate(Match);
            const FRunPartyMember* Guest = View.FindCreatedMember(BathGuest);
            const UWidget* Use = Screen->GetWidgetFromName(TEXT("Button_Use"));
            const auto* Result = Cast<UTextBlock>(Screen->GetWidgetFromName(TEXT("EncounterResult")));
            if (!Test->TestTrue(TEXT("9G를 한 번 내고 본인 HP와 MP가 모두 회복된다"), Stats && Guest
                && Guest->Gold == InnBalance - 9
                && Guest->CurrentHP == Stats->MaxHP && Guest->CurrentMP == Stats->MaxMP)) return false;
            if (!Test->TestTrue(TEXT("이번 방문의 샘물 이용 횟수 소진"), Stats->Encounters.Num() == 1 && Stats->Encounters[0].Remaining == 0)) return false;
            if (!Test->TestTrue(TEXT("100% 회복 결과를 표시하고 재이용을 막는다"), RunEncounterPIE::IsWidgetVisible(Result) && Result->GetText().ToString().Contains(TEXT("100%"))
                && Use && !Use->GetIsEnabled())) return false;
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test->TestTrue(TEXT("샘물 이용 후 검증 전용 저장 확인"), Saved.IsValid() && Saved->Identity.RunId == RunId)) return false;
            const FRunPartyMember* Stored = Saved->Party.FindByPredicate(Match);
            const auto* Receipt = Saved->TargetRun.TownEncounter.Records.FindByPredicate([this](const FRunTownEncounterRecord& Record)
            {
                return Record.Request.CharacterId == BathGuest && Record.Request.EncounterId == TEXT("Snow_Spring");
            });
            return Test->TestTrue(TEXT("본인의 샘물 선택과 결제·회복 결과가 함께 저장된다"), Stored && Receipt
                && Stored->Gold == Guest->Gold && Stored->CurrentHP == Guest->CurrentHP && Stored->CurrentMP == Guest->CurrentMP
                && Receipt->Request.TargetId == BathGuest && Receipt->OptionId == TEXT("Spring_9")
                && Receipt->Gold == -9 && Receipt->RecoveryPercent == 100);
        }

        // Look at the town overview and one equipment shop of a town whose shops follow their own rules.
        // 상점 규칙이 다른 마을의 전경과 장비 상점 한 곳을 확인합니다.
        bool VisitTownShop(AGameplayPlayerController* Controller, URunStateSubsystem* Run)
        {
            UWorld* World = Controller->GetWorld();
            if (!Ready(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
            if (EncounterPhase > 0)
            {
                Capture(World, TEXT("02_Shop"));
                return End();
            }
            if (!Capture(World, TEXT("01_Town"))) return End();
            const int32 Index = Run->GetEncounterProgress().Offers.IndexOfByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsItemShop(); });
            Controller->SetFocusedTownBuilding(Controller->FindTownBuilding(EncounterTown, Index));
            if (!Test->TestTrue(TEXT("장비 상점 입장"), Controller->ActivateFocusedTownBuilding())) return End();
            ++EncounterPhase;
            return Advance(EStep::Encounter);
        }

        bool VisitEncounter(AGameplayPlayerController* Controller, URunStateSubsystem* Run)
        {
            UWorld* World = Controller->GetWorld();
            if (FParse::Param(FCommandLine::Get(), TEXT("ProjectATownShopReview"))) return VisitTownShop(Controller, Run);
            const bool bLesson = EncounterTown == FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.MagicSchool"));
            if (Step == EStep::EncounterBoard)
            {
                if (!Ready(Controller, RunEncounterPIE::FindActiveScreen<URunMapWidget>(Controller))) return false;
                const ATownBuilding* Guild = Controller->FindTownQuestGiver(EncounterTown);
                if (!Test->TestTrue(TEXT("퀘스트를 고르는 동안 용병 길드 카메라를 유지한다"), Guild && Controller->GetViewTarget() == Guild)) return End();
                if (!bGuildLeft)
                {
                    bGuildLeft = true;
                    if (!Capture(World, TEXT("05_Guild"))) return End();
                    Controller->RequestReturnToTown();
                    return Advance(EStep::Encounter);
                }
                const auto* Next = Run->GetNodes().FindByPredicate([Run](const FRunNodeDefinition& Node) { return Run->CanStartNode(Node.NodeId); });
                if (!Test->TestNotNull(TEXT("다음 전투"), Next)) return End();
                Controller->RequestStartNode(Next->NodeId, RunPveDifficulty::GetMediumTag());
                return Advance(EStep::EncounterCombat);
            }
            if (Step == EStep::EncounterCombat)
            {
                const ACombatRoundCoordinator* Round = Controller->GetRoundCoordinator();
                const ACombatManager* Manager = Controller->GetCombatManager();
                const bool bInCombat = Round && Manager && !Round->GetView().Units.IsEmpty();
                // A short battle may end before the second look; the first one already checked the units.
                // 짧은 전투는 두 번째 확인 전에 끝날 수 있으며 유닛 검사는 첫 번째 확인에서 이미 마쳤습니다.
                if (!bInCombat && bEncounterCombatCaptured) return End();
                if (!bInCombat || FPlatformTime::Seconds() - StepStart < (bLesson ? 1.0 : 7.0)) return false;
                const FRunPartyMember* Hero = Run->GetPartyMembers().FindByPredicate([this](const FRunPartyMember& Member) { return Member.CharacterId == BathGuest; });
                for (const FCombatRoundUnitView& Entry : Round->GetView().Units)
                {
                    if (!Entry.Unit || Entry.bEnemy
                        || Manager->GetCharacterId(Entry.Unit) != BathGuest) continue;
                    Test->TestTrue(TEXT("전투 유닛에 마을 효과 적용"), Hero && Entry.Unit->GetTownEffects() == Hero->TownGrowth.Effects);
                    if (bLesson)
                    {
                        const FName Id = LessonSkill.GetTagName();
                        const FCombatRoundSkill* Learned = Round->FindSkill(Id, Entry.UnitId);
                        if (!Test->TestTrue(TEXT("수강한 본인의 전투 스킬에 무료 주문이 추가된다"), Entry.SkillIds.Contains(Id) && Learned && Learned->MPCost == 0
                            && Learned->EffectTags.HasTagExact(LessonSkill) && Learned->EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Town.Lesson"), false)))) return End();
                        Capture(World, TEXT("06_Combat"));
                        return End();
                    }
                    const float Size = Hero ? RunTownEffects::Combine(Hero->TownGrowth.Effects).SizeScale : 1.f;
                    Test->TestEqual(TEXT("전투 유닛 크기"), static_cast<float>(Entry.Unit->GetActorScale3D().Z), Size, 0.001f);
                }
                if (bLesson) return false;
                if (!bEncounterCombatCaptured) Capture(World, TEXT("06_Combat"));
                bEncounterCombatCaptured = true;
                // Look again once the battle has begun, when cocoons, stealth and transformations show.
                // 고치·은신·변신이 보이도록 전투가 시작된 뒤에 한 번 더 확인합니다.
                if (FPlatformTime::Seconds() - StepStart < 13.0) return false;
                if (!bEncounterBattleCaptured) Capture(World, TEXT("07_Battle"));
                bEncounterBattleCaptured = true;
                if (!Hero || !RunTownEffects::Combine(Hero->TownGrowth.Effects).bSpotlight) return End();
                // Kills by the star are not certain in a short battle, so show the firework over the first foe directly.
                // 짧은 전투에서는 주인공의 처치가 확실하지 않으므로 첫 번째 적 위에 폭죽을 직접 띄워 확인합니다.
                if (!bFireworkShown)
                {
                    const FCombatRoundUnitView* Foe = Round->GetView().Units.FindByPredicate([](const FCombatRoundUnitView& Entry) { return Entry.bEnemy && IsValid(Entry.Unit); });
                    UFunction* Show = Round->FindFunction(TEXT("MulticastTownFirework"));
                    if (!Test->TestTrue(TEXT("폭죽을 띄울 적과 함수"), Foe && Show)) return End();
                    struct { FVector_NetQuantize Location; float RadiusCm; } Args{Foe->Unit->GetActorLocation(), 300.f};
                    const_cast<ACombatRoundCoordinator*>(Round)->ProcessEvent(Show, &Args);
                    bFireworkShown = true;
                    FireworkStart = FPlatformTime::Seconds();
                }
                if (FPlatformTime::Seconds() - FireworkStart < 0.5) return false;
                Capture(World, TEXT("08_Firework"));
                return End();
            }
            if (!Test->TestTrue(TEXT("인카운터 마을 유지"), Run->GetEncounterProgress().TownTag == EncounterTown)) return End();
            const FGameplayViewState View = Controller->GetCurrentViewState();
            const auto& Encounters = View.TownEncounters;
            const bool bSpring = RunTownServices::IsHotSpring(EncounterTown);
            const bool bWorkshop = !WorkshopEvent.IsNone();
            const bool bForge = WorkshopEvent == TEXT("Dwarf_Forge");
            const int32 EventIndex = bLesson ? Encounters.IndexOfByKey(FName(TEXT("School_Lesson"))) : bWorkshop ? Encounters.IndexOfByKey(WorkshopEvent) : 0;
            if (bLesson && !Test->TestTrue(TEXT("마법학교에 특별 수업이 등장한다"), EventIndex != INDEX_NONE)) return End();
            if (bWorkshop && !Test->TestTrue(TEXT("목표 마을에 공방 사건이 등장한다"), EventIndex != INDEX_NONE)) return End();
            if (bSpring
                && !Test->TestTrue(TEXT("온천 마을 메뉴의 단독 사건은 회복의 샘물"), Encounters.Num() == 1 && Encounters[0] == TEXT("Snow_Spring"))) return End();
            if (Encounters.IsEmpty()) return VisitTownShop(Controller, Run);
            const RunTownEncounters::FEncounter* Encounter = RunTownEncounters::Find(Encounters[EventIndex]);
            if (!Test->TestNotNull(TEXT("실제 방문에 등장한 사건의 정의"), Encounter)) return End();
            const bool bMenu = Controller->UsesTownEventMenu(EncounterTown);
            const FGuid Id = Controller->GetInventoryCharacterId(View);
            UTownEncounterWidget* Screen = RunEncounterPIE::FindActiveScreen<UTownEncounterWidget>(Controller);
            switch (EncounterPhase)
            {
            case 0:
            {
                if (!Ready(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
                if (bSpring && !Test->TestTrue(TEXT("온천은 광장 사건 메뉴로 진입한다"), bMenu)) return End();
                if (bWorkshop && !Test->TestTrue(TEXT("광장 사건 메뉴에서 합성 또는 교환을 연다"), bMenu
                    && Encounter->Mode == (bForge ? RunTownEncounters::EMode::Forge : RunTownEncounters::EMode::Exchange))) return End();
                if (bWorkshop && !Test->TestTrue(TEXT("교환은 방문당 세 번, 합성은 횟수 제한 없음"), Encounter->Uses == (bForge ? 0 : 3) && Encounter->RunUses == 0)) return End();
                if (!Capture(World, TEXT("01_Town"))) return End();
                if (bMenu)
                {
                    if (!Click(RunEncounterPIE::FindScreen(Controller), TEXT("Button_TownEvents"))) return End();
                    if (!Test->TestTrue(TEXT("전용 메뉴에서 사건 입장"), Controller->IsVisitingTownEncounter())) return End();
                }
                else
                {
                    Controller->SetFocusedTownBuilding(Controller->FindTownEncounterSite(EncounterTown));
                    if (!Test->TestTrue(TEXT("인카운터 장소에서 인카운터 입장"), Controller->ActivateFocusedTownBuilding() && Controller->IsVisitingTownEncounter())) return End();
                }
                BathGuest = Id;
                break;
            }
            case 1:
            {
                if (!Ready(Controller, Screen)) return false;
                const AActor* Camera = bMenu ? World->GetSubsystem<UTownLevelSubsystem>()->FindTownOverview(EncounterTown) : Controller->FindTownEncounterSite(EncounterTown);
                if (!Test->TestTrue(TEXT("사건 메뉴는 전경을 유지하고 전용 장소는 담당자를 비춘다"), Camera && Controller->GetViewTarget() == Camera)) return End();
                if (!Capture(World, TEXT("02_Open"))) return End();
                if (Encounters.Num() > 1)
                {
                    if (!CheckSpeech(Screen, RunTownEncounters::GetDialogue(EncounterTown, RunTownEncounters::EDialogueScene::EncounterList, false))) return End();
                    if (!PickEncounterRow(Screen, EventIndex) || !Capture(World, TEXT("02_Picked"))) return End();
                }
                if (!CheckSpeech(Screen, RunTownEncounters::GetDialogue(EncounterTown, RunTownEncounters::EDialogueScene::EncounterDetail, false, Encounter->Id))) return End();
                if (bLesson)
                {
                    if (!PickSchoolLesson(Screen, View, *Encounter)) return End();
                    break;
                }
                if (bWorkshop)
                {
                    if (!PickWorkshopMaterials(Screen, View, bForge)) return End();
                    break;
                }
                if (bSpring)
                {
                    if (!CheckSpringMenu(Screen, *Encounter) || !Capture(World, TEXT("02_SpringFull"))
                        || !PrepareRecoveryGuest(Controller, Run)) return End();
                    break;
                }
                if (Encounter->Mode == RunTownEncounters::EMode::Mirage && !Click(Screen, TEXT("Button_Use"))) return End();
                const int32 Options = Encounter->Options.Num();
                if (Encounter->Mode != RunTownEncounters::EMode::Draw && Options > 1 && !PickEncounterRow(Screen, Options - 1)) return End();
                if (Encounter->bPartyTarget && !PickEncounterRow(Screen, Options)) return End();
                if (Encounter->bPairTarget && !PickEncounterRow(Screen, Options + 1)) return End();
                if (Encounter->Mode == RunTownEncounters::EMode::Wager && !Click(Screen, TEXT("Button_WagerAll"))) return End();
                break;
            }
            case 2:
                if (Controller->IsTownServicePending() || !Ready(Controller, Screen)) return false;
                if (bSpring && Step != EStep::SpringChoice)
                {
                    UScrollBox* Scroll = Cast<UScrollBox>(Screen->GetWidgetFromName(TEXT("OptionScroll")));
                    if (!Test->TestNotNull(TEXT("샘물 가격 목록 스크롤"), Scroll)) return End();
                    Scroll->ScrollToEnd();
                    return Advance(EStep::SpringChoice);
                }
                if (bSpring && !PickEncounterRow(Screen, 9)) return End();
                if (Encounter->Mode == RunTownEncounters::EMode::Mirage)
                {
                    const auto* Stock = View.ItemShopState.MirageStocks.FindByPredicate([Id](const FRunMirageStock& Entry) { return Entry.CharacterId == Id; });
                    if (!Test->TestTrue(TEXT("신기루 상인의 개인 진열 3종"), Stock && Stock->Offers.Num() == 3)) return End();
                    if (!PickEncounterRow(Screen, 0)) return End();
                }
                if (!Capture(World, TEXT("03_Selected")) || !Click(Screen, TEXT("Button_Use"))) return End();
                if (bWorkshop || !Encounter->ConfirmLabel.IsEmpty())
                {
                    if (!Test->TestEqual(TEXT("되돌릴 수 없는 선택은 한 번 더 확인"), RunTownEncounters::GetUses(Run->GetTargetRunState().TownEncounter, *Encounter, Id, 0), 0)) return End();
                    if (!Click(Screen, TEXT("Button_Use"))) return End();
                }
                break;
            case 3:
                if (Controller->IsTownServicePending() || !Ready(Controller, Screen)) return false;
                if (bSpring && !CheckSpringResult(Screen, View)) return End();
                if (bLesson && !CheckSchoolLesson(Screen, View)) return End();
                if (bWorkshop)
                {
                    bool bPending = false;
                    if (!CheckWorkshopResult(Screen, View, bForge, bPending)) return End();
                    if (bPending) return Advance(EStep::Encounter);
                }
                if (!Test->TestEqual(TEXT("한 번 이용"), RunTownEncounters::GetUses(Run->GetTargetRunState().TownEncounter, *Encounter, Id, 0), 1) || !Capture(World, TEXT("04_Result")) || !Click(Screen, TEXT("Button_Leave"))) return End();
                // The first press returns to the list when the place holds several encounters.
                // 한 장소에 인카운터가 여럿이면 첫 번째 클릭은 목록으로 돌아갑니다.
                if (Encounters.Num() > 1)
                {
                    const FRunShopBuyerView* Buyer = View.ResourceViews.FindByPredicate([Id](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Id; });
                    if (!Test->TestNotNull(TEXT("인카운터를 이용한 캐릭터"), Buyer)) return End();
                    const bool bCompleted = !Buyer->Encounters.ContainsByPredicate([](const FRunTownEncounterView& Entry) { return Entry.Remaining > 0; });
                    if (!CheckSpeech(Screen, RunTownEncounters::GetDialogue(EncounterTown, RunTownEncounters::EDialogueScene::EncounterList, bCompleted))) return End();
                    if (!Click(Screen, TEXT("Button_Leave"))) return End();
                }
                break;
            case 4:
                if (!Ready(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
                if (!Test->TestFalse(TEXT("전경으로 복귀"), Controller->IsVisitingTownInn())) return End();
                if (bWorkshop)
                {
                    Test->TestFalse(TEXT("공방을 닫으면 광장으로 돌아간다"), Controller->IsVisitingTownEncounter());
                    return End();
                }
                Controller->RequestToggleInventory();
                break;
            case 5:
                if (!Ready(Controller, RunEncounterPIE::FindActiveScreen<UInventoryWidget>(Controller))) return false;
                if (bLesson)
                {
                    UInventoryWidget* Inventory = RunEncounterPIE::FindActiveScreen<UInventoryWidget>(Controller);
                    if (Step != EStep::LessonSkills) return Advance(EStep::LessonSkills, Click(Inventory, TEXT("Button_SkillsTab")));
                    if (!CheckLessonSkills(Inventory) || !Capture(World, TEXT("05_LessonSkills"))) return End();
                    Controller->RequestToggleInventory();
                    break;
                }
                // The editor may still be compiling the new body's materials when the bag opens.
                // 가방을 열 때 에디터가 새 몸의 재질을 아직 컴파일하고 있을 수 있어 기다립니다.
                if (FPlatformTime::Seconds() - StepStart < 8.0) return false;
                if (!Capture(World, TEXT("05_Inventory"))) return End();
                Controller->RequestToggleInventory();
                break;
            default:
                if (!Ready(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
                if (!Test->TestTrue(TEXT("길드에 들어가기 전과 나온 뒤에는 마을 전경을 비춘다"), Controller->GetViewTarget() == World->GetSubsystem<UTownLevelSubsystem>()->FindTownOverview(EncounterTown))) return End();
                Controller->SetFocusedTownBuilding(Controller->FindTownQuestGiver(EncounterTown));
                return Advance(EStep::EncounterBoard, Test->TestTrue(TEXT("용병 길드를 누르면 카메라 전환을 시작한다"), Controller->ActivateFocusedTownBuilding() && Controller->IsEncounterPresentationTransitioning()));
            }
            ++EncounterPhase;
            return Advance(EStep::Encounter);
        }

        bool VisitHotSpring(AGameplayPlayerController* Controller, URunStateSubsystem* Run)
        {
            UWorld* World = Controller->GetWorld();
            if (Step == EStep::QuestBoard)
            {
                if (!Ready(Controller, RunEncounterPIE::FindActiveScreen<URunMapWidget>(Controller))) return false;
                if (!Capture(World, TEXT("03_Quests"))) return End();
                const auto* Next = Run->GetNodes().FindByPredicate([Run](const FRunNodeDefinition& Node) { return Run->CanStartNode(Node.NodeId); });
                if (!Test->TestNotNull(TEXT("온천 퀘스트 전투를 시작할 수 있다"), Next)) return End();
                Controller->RequestStartNode(Next->NodeId, RunPveDifficulty::GetMediumTag());
                return Advance(EStep::BathCombat);
            }
            if (Step == EStep::BathCombat)
            {
                ACombatRoundCoordinator* Round = Controller->GetRoundCoordinator();
                ACombatManager* Manager = Controller->GetCombatManager();
                if (!Round || !Manager
                    || Round->GetView().Units.IsEmpty()) return false;
                int32 Guests = 0;
                for (const FCombatRoundUnitView& Entry : Round->GetView().Units)
                {
                    if (!Test->TestNotNull(TEXT("온천 전투 유닛 생성"), Entry.Unit.Get())) return End();
                    const bool bGuest = !Entry.bEnemy && Manager->GetCharacterId(Entry.Unit) == BathGuest;
                    if (bGuest) ++Guests;
                    const int32 Actual = Entry.Unit->GetAbilitySystemComponent()->GetTagCount(ProjectACombatTags::Buff_HotSpring);
                    Test->TestEqual(TEXT("입욕한 캐릭터에게만 화염 중첩 부여"), Actual, bGuest ? Baths - 1 : 0);
                }
                Test->TestEqual(TEXT("온천을 이용한 플레이어가 전투에 출전한다"), Guests, 1);
                return End();
            }
            const FGameplayTag Tag = Run->GetEncounterProgress().TownTag;
            if (!Test->TestTrue(TEXT("온천 마을 도착"), RunTownServices::IsHotSpring(Tag))) return End();
            if (Step != EStep::Bathe)
            {
                URunEncounterWidget* Town = RunEncounterPIE::FindScreen(Controller);
                if (!Ready(Controller, Town)) return false;
                int32 Labels = 0;
                Town->WidgetTree->ForEachWidget([&Labels](UWidget* Widget)
                {
                    auto* Plate = Cast<UTownNameplate>(Widget);
                    if (Plate && RunEncounterPIE::IsWidgetVisible(Plate)
                        && Plate->NameplateText->GetText().ToString() == TEXT("온천")) ++Labels;
                });
                if (!Test->TestEqual(TEXT("온천 이름표 하나"), Labels, 1)) return End();
                if (Step == EStep::ReturnFromBath)
                {
                    Test->TestFalse(TEXT("입욕 후 전경으로 복귀"), Controller->IsVisitingTownInn());
                    Controller->RequestLeaveRunEncounter();
                    return Advance(EStep::QuestBoard);
                }
                if (!Capture(World, TEXT("01_Town")) || !PrepareRecoveryGuest(Controller, Run)) return End();
                ATownBuilding* Building = Controller->FindTownService(Tag, true);
                if (!Test->TestNotNull(TEXT("온천 서비스"), Building)) return End();
                const AStaticMeshActor* Bath = nullptr;
                for (const AActor* Actor : Building->GetLevel()->Actors)
                {
                    const AStaticMeshActor* Prop = Cast<AStaticMeshActor>(Actor);
                    if (!Prop) continue;
                    const FName Mesh = GetFNameSafe(Prop->GetStaticMeshComponent()->GetStaticMesh());
                    if (!Test->TestTrue(TEXT("온천에 여관 건물과 간판 없음"), Mesh != TEXT("SM_Lodge") && Mesh != TEXT("SM_SignInn"))) return End();
                    if (Mesh != TEXT("SM_Bath")) continue;
                    if (!Test->TestNull(TEXT("탕은 하나만 배치"), Bath)) return End();
                    Bath = Prop;
                }
                if (!Test->TestNotNull(TEXT("노천탕 배치"), Bath)) return End();
                FVector2D Pixel;
                const FBox Bounds = Bath->GetComponentsBoundingBox(true);
                const FVector Water(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z);
                if (!Test->TestTrue(TEXT("탕 수면을 화면에 투영"), Controller->ProjectWorldLocationToScreen(Water, Pixel))) return End();
                Controller->FocusTownBuildingAtScreen(Pixel);
                if (!Test->TestTrue(TEXT("온천 강조"), Controller->GetFocusedTownBuilding() == Building && Building->IsFocused())) return End();
                return Advance(EStep::Bathe, Test->TestTrue(TEXT("화면 클릭으로 온천에 입장"), Controller->SelectTownBuildingAtScreen(Pixel)));
            }

            UTownInnWidget* Inn = RunEncounterPIE::FindActiveScreen<UTownInnWidget>(Controller);
            if (Controller->IsTownServicePending() || !Ready(Controller, Inn)) return false;
            const FGameplayViewState View = Controller->GetCurrentViewState();
            const FGuid Id = Controller->GetInventoryCharacterId(View);
            const FRunPartyMember* Guest = View.FindCreatedMember(Id);
            const auto* Stats = View.ResourceViews.FindByPredicate([Id](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Id; });
            if (!Test->TestTrue(TEXT("직접 조작하는 입욕객"), Stats && Guest)) return End();
            if (!Test->TestEqual(TEXT("버튼 클릭당 입욕 한 번"), Stats->BathCount, Baths)) return End();
            const int32 Stacks = FMath::Max(0, Baths - 1);
            Test->TestEqual(TEXT("첫 입욕을 제외한 화염 중첩"), Stats->HotSpringStacks, Stacks);
            Test->TestEqual(TEXT("입욕은 매번 무료"), Guest->Gold, InnBalance);
            if (Baths > 0)
            {
                const float ExpectedHP = Stats->MaxHP - Stacks * RunTownServices::BathDamage(Stats->MaxHP);
                Test->TestTrue(TEXT("첫 입욕 후 재입욕마다 최대 HP의 10% 소모"), FMath::IsNearlyEqual(Guest->CurrentHP, ExpectedHP, 0.001f));
                Test->TestEqual(TEXT("MP 전부 회복"), Guest->CurrentMP, Stats->MaxMP);
            }
            const auto Label = [Inn](FName Name)
            {
                const UTextBlock* Text = Cast<UTextBlock>(Inn->GetWidgetFromName(Name));
                return Text ? Text->GetText().ToString() : FString();
            };
            Test->TestEqual(TEXT("온천 제목"), Label(TEXT("InnTitle")), FString(TEXT("온천")));
            Test->TestEqual(TEXT("입욕 동작 안내"), Label(TEXT("RestPrice")), FString(Baths ? TEXT("재입욕") : TEXT("입욕")));
            Test->TestTrue(TEXT("중첩 수 표시"), Label(TEXT("InnStatus")).Contains(FString::Printf(TEXT("%d중첩"), Stacks)));
            for (FName Name : {FName(TEXT("Button_Meditation")), FName(TEXT("Button_Treatment"))})
            {
                Test->TestFalse(TEXT("일반 여관 서비스 숨김"), RunEncounterPIE::IsWidgetVisible(Inn->GetWidgetFromName(Name)));
            }
            if (Baths == 0 || Baths == 3
                || Baths == 10)
            {
                if (!Capture(World, FString::Printf(TEXT("02_Bath_%02d"), Baths))) return End();
            }
            if (Baths == 10)
            {
                BathGuest = Id;
                const UWidget* Bath = Inn->GetWidgetFromName(TEXT("Button_Rest"));
                Test->TestTrue(TEXT("치명적인 재입욕 비활성화"), Bath && !Bath->GetIsEnabled());
                Test->TestTrue(TEXT("입욕 불가 이유 표시"), Label(TEXT("InnStatus")).Contains(TEXT("HP")));
                return Advance(EStep::ReturnFromBath, Click(Inn, TEXT("Button_Leave")));
            }
            ++Baths;
            return Advance(EStep::Bathe, Click(Inn, TEXT("Button_Rest")));
        }

        bool VisitServices(AGameplayPlayerController* Controller, URunStateSubsystem* Run)
        {
            UWorld* World = Controller->GetWorld();
            const FGameplayTag TownTag = Run->GetEncounterProgress().TownTag;
            if (!Test->TestTrue(TEXT("황금밀밭 마을 방문을 유지한다"), Run->GetPhase() == ERunPhase::EncounterChoice && TownTag == RunTownLayout::GetBasicTownTag())) return End();
            if (Step >= EStep::InspectInn && Step <= EStep::PaidInn)
            {
                UTownInnWidget* Inn = RunEncounterPIE::FindActiveScreen<UTownInnWidget>(Controller);
                if (!Ready(Controller, Inn)) return false;
                ATownBuilding* Building = Controller->FindTownService(TownTag, true);
                if (!Test->TestTrue(TEXT("입장부터 결제 후까지 여관 카메라를 유지한다"), Building && Controller->GetViewTarget() == Building)) return End();
                Controller->SetFocusedTownBuilding(Controller->FindTownService(TownTag, false));
                if (!Test->TestNull(TEXT("여관 안에서는 다른 건물을 선택할 수 없다"), Controller->GetFocusedTownBuilding())) return End();
                if (Step == EStep::InspectInn)
                {
                    if (!CheckGoldTooltip(Inn, Run, TEXT("13_GoldInterest"))) return End();
                    if (!CheckInn(Controller, Run, Inn) || !Capture(World, TEXT("13a_Full"))) return End();
                    return Advance(EStep::PayInn, PrepareRecoveryGuest(Controller, Run));
                }
                const auto* Rest = CastChecked<UButton>(Inn->GetWidgetFromName(TEXT("Button_Rest")));
                if (Step == EStep::PayInn)
                {
                    if (!Test->TestTrue(TEXT("오늘의 요리 선택 가능"), Rest->GetIsEnabled()) || !Capture(World, TEXT("13_Inn"))) return End();
                    return Advance(EStep::ConfirmInn, Click(Inn, TEXT("Button_Rest")));
                }
                if (Step == EStep::ConfirmInn)
                {
                    const FGameplayViewState Preview = Controller->GetCurrentViewState();
                    const FRunPartyMember* Buyer = Preview.FindCreatedMember(Controller->GetInventoryCharacterId(Preview));
                    if (!Test->TestTrue(TEXT("주문 확정 전에는 결제하지 않는다"), Buyer && Buyer->Gold == InnBalance)) return End();
                    return Advance(EStep::PaidInn, Click(Inn, TEXT("Button_Rest")));
                }
                if (Controller->IsTownServicePending() || VisibleWidget<UInventoryNoticeWidget>(World)) return false;
                const FGameplayViewState View = Controller->GetCurrentViewState();
                const FGuid Id = Controller->GetInventoryCharacterId(View);
                const FRunPartyMember* Guest = View.FindCreatedMember(Id);
                const auto* Stats = View.ResourceViews.FindByPredicate([Id](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Id; });
                if (!Capture(World, TEXT("13b_Paid"))) return End();
                if (!Test->TestTrue(TEXT("결제한 본인의 자원"), Guest && Stats)) return End();
                Test->TestEqual(TEXT("본인 골드 1 차감"), Guest->Gold, InnBalance - 1);
                Test->TestTrue(TEXT("식탁 이용 기록"), Stats->Inn.bUsed);
                Test->TestFalse(TEXT("같은 방문에 두 번 주문할 수 없다"), Rest->GetIsEnabled());
                return Advance(EStep::ClaimKit, Click(Inn, TEXT("Button_Leave")));
            }
            UInventoryNoticeWidget* Notice = VisibleWidget<UInventoryNoticeWidget>(World);
            if (Step == EStep::TalkToChief || Step == EStep::ClaimedKit
                || Step == EStep::RejectedClaim) return TalkToChief(Controller, Run, Notice);
            if (!Ready(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
            if (Step == EStep::EnterInn || Step == EStep::ReenterInn)
            {
                if (Notice || RunEncounterPIE::FindActiveScreen<UInventoryWidget>(Controller)) return false;
                if (Step == EStep::EnterInn && !Capture(World, TEXT("12_WheatTown"))) return End();
                AActor* Overview = World->GetSubsystem<UTownLevelSubsystem>()->FindTownOverview(TownTag);
                if (!Test->TestTrue(TEXT("여관 입장과 취소 후 재입장은 전경에서 시작한다"), Overview && Controller->GetViewTarget() == Overview)) return End();
                if (!ActivateService(Controller, TownTag, true)) return End();
                if (!Test->TestTrue(TEXT("여관 입장 시 카메라 전환을 시작한다"), Controller->IsEncounterPresentationTransitioning())) return End();
                if (Step == EStep::ReenterInn) return Advance(EStep::InspectInn);
                Controller->CloseTownInn();
                return Advance(EStep::ReenterInn);
            }
            if (Step == EStep::ClaimKit)
            {
                if (!Test->TestNull(TEXT("나가기를 누르면 여관 창이 닫힌다"), RunEncounterPIE::FindActiveScreen<UTownInnWidget>(Controller))) return End();
                AActor* Overview = World->GetSubsystem<UTownLevelSubsystem>()->FindTownOverview(TownTag);
                if (!Test->TestTrue(TEXT("여관에서 나오면 마을 전경으로 돌아온다"), Overview && Controller->GetViewTarget() == Overview)) return End();
                if (!Test->TestFalse(TEXT("첫 수령 전에는 지원 세트를 받지 않았다"), Run->GetTargetRunState().bStarterKitClaimed)) return End();
                for (const FRunPartyMember& Member : Run->GetPartyMembers()) if (Member.bCreated) BeforeKit.Add(Member.CharacterId, Member.Items.Num());
                if (!Test->TestEqual(TEXT("플레이어와 AI 동료 세 명이 함께 있다"), BeforeKit.Num(), 4)) return End();
                if (!ActivateService(Controller, TownTag, false)) return End();
                return Advance(EStep::TalkToChief, Test->TestTrue(TEXT("촌장을 누르면 카메라 전환을 시작한다"), Controller->IsEncounterPresentationTransitioning() && Controller->IsVisitingVillageChief()));
            }
            if (Step == EStep::RepeatClaim)
            {
                if (Notice) return false;
                AActor* Overview = World->GetSubsystem<UTownLevelSubsystem>()->FindTownOverview(TownTag);
                if (!Test->TestTrue(TEXT("촌장과 대화를 마치면 마을 전경으로 돌아온다"), Overview && Controller->GetViewTarget() == Overview)) return End();
                return Advance(EStep::RejectedClaim, ActivateService(Controller, TownTag, false));
            }
            return End();
        }

        bool TalkToChief(AGameplayPlayerController* Controller, const URunStateSubsystem* Run, UInventoryNoticeWidget* Notice)
        {
            UWorld* World = Controller->GetWorld();
            UTownEncounterWidget* Screen = RunEncounterPIE::FindActiveScreen<UTownEncounterWidget>(Controller);
            if (Controller->IsTownServicePending() || !Ready(Controller, Screen)) return false;
            const ATownBuilding* Chief = Controller->FindTownService(Run->GetEncounterProgress().TownTag, false);
            if (!Test->TestTrue(TEXT("대화하는 동안 촌장 카메라를 유지한다"), Chief && Controller->GetViewTarget() == Chief)) return End();
            const UWidget* Use = Screen->GetWidgetFromName(TEXT("Button_Use"));
            const FGameplayTag TownTag = Run->GetEncounterProgress().TownTag;
            if (Step == EStep::TalkToChief)
            {
                if (!Test->TestFalse(TEXT("대화를 여는 것만으로는 지급하지 않는다"), Run->GetTargetRunState().bStarterKitClaimed)) return End();
                if (!CheckSpeech(Screen, RunTownEncounters::GetDialogue(TownTag, RunTownEncounters::EDialogueScene::VillageChief, false))) return End();
                if (!Capture(World, TEXT("14_Chief"))) return End();
                return Advance(EStep::ClaimedKit, Click(Screen, TEXT("Button_Use")));
            }
            const bool bFirstClaim = Step == EStep::ClaimedKit;
            if (bFirstClaim)
            {
                const UTextBlock* Message = Notice ? Cast<UTextBlock>(Notice->GetWidgetFromName(TEXT("NoticeText"))) : nullptr;
                const bool bNotified = RunEncounterPIE::IsWidgetVisible(Message) && Message->GetText().ToString().Contains(TEXT("초보자 지원 세트"));
                if (!bNotified && FPlatformTime::Seconds() - StepStart < 6.0) return false;
                Test->TestTrue(TEXT("수령 알림을 표시한다"), bNotified);
            }
            Test->TestFalse(TEXT("받은 뒤에는 다시 받을 수 없다"), Use && Use->GetIsEnabled());
            if (!Test->TestTrue(TEXT("이번 런의 지원 세트 수령을 기록한다"), Run->GetTargetRunState().bStarterKitClaimed)) return End();
            if (!CheckSpeech(Screen, RunTownEncounters::GetDialogue(TownTag, RunTownEncounters::EDialogueScene::VillageChief, true))) return End();
            if (!CheckStarterItems(Run->GetPartyMembers(), bFirstClaim)) return End();
            if (bFirstClaim) return Advance(EStep::RepeatClaim, Capture(World, TEXT("14_StarterKit")) && Click(Screen, TEXT("Button_Leave")));
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test->TestTrue(TEXT("테스트 런의 저장에 지원 세트 수령을 기록한다"), Saved.IsValid() && Saved->Identity.RunId == RunId
                && Saved->TargetRun.bStarterKitClaimed)) return End();
            if (!CheckStarterItems(Saved->Party, false)) return End();
            return FParse::Param(FCommandLine::Get(), TEXT("ProjectATownLoadingReview")) ? Advance(EStep::Depart) : End();
        }

        bool CheckSpeech(const UUserWidget* Screen, const FText& Written)
        {
            const UTextBlock* Speech = Cast<UTextBlock>(Screen->GetWidgetFromName(TEXT("EncounterSpeech")));
            if (!Test->TestFalse(TEXT("현재 상황에 맞는 대사가 등록되어 있다"), Written.IsEmpty())) return false;
            return Test->TestTrue(TEXT("현재 상황에 맞는 대사를 표시한다"), RunEncounterPIE::IsWidgetVisible(Speech) && Speech->GetText().EqualTo(Written));
        }

        bool Click(UUserWidget* Widget, FName Name)
        {
            UButton* Button = Widget ? Cast<UButton>(Widget->GetWidgetFromName(Name)) : nullptr;
            if (!Test->TestTrue(TEXT("Enabled visible button: ") + Name.ToString(), RunEncounterPIE::IsWidgetVisible(Button) && Button->GetIsEnabled())) return false;
            Button->OnClicked.Broadcast();
            return true;
        }

        bool Ready(AGameplayPlayerController* Controller, UUserWidget* Widget)
        {
            if (!RunEncounterPIE::PresentationReady(Controller, Widget)) return false;
            if (FirstFrame == 0)
            {
                FirstFrame = GFrameCounter;
                VisibleSince = FPlatformTime::Seconds();
            }
            return GFrameCounter - FirstFrame >= 12 && FPlatformTime::Seconds() - VisibleSince >= 0.55;
        }

        // Simulate the snapshot result only in this test's isolated save and let normal Continue select the destination.
        // 테스트 전용 저장에서만 스냅샷 결과를 모의 처리하고 실제 계속 진행으로 목적지를 결정합니다.
        bool AdvanceToNextTown(URunStateSubsystem* Run)
        {
            const FGameplayTag Previous = Run->GetEncounterProgress().TownTag;
            if (!Test->TestTrue(TEXT("Skip the first quest."), Run->SkipPveQuest() && Run->GetNodes().IsValidIndex(Run->GetCompletedNodes().Num()))) return false;
            TMap<int32, float> Health;
            TMap<int32, TArray<FRunConsumableStack>> Stock;
            for (const FRunPartyMember& Member : Run->GetPartyMembers())
            {
                Health.Add(Member.SlotIndex, Member.CurrentHP);
                Stock.Add(Member.SlotIndex, Member.Consumables);
            }
            if (!Test->TestTrue(TEXT("Begin the snapshot."), Run->BeginEncounter(Run->GetNodes()[Run->GetCompletedNodes().Num()].NodeId) && Run->MarkCombatStarted())) return false;
            if (!Test->TestTrue(TEXT("Commit a synthetic win and continue."), Run->CompleteEncounter(ECombatResult::Victory, Health, Stock) && Run->ContinueRun())) return false;
            if (Run->GetTargetRunState().IsChoosingTown())
            {
                // The first card follows the seeded order that the town search above relies on.
                // 첫 번째 카드는 위의 마을 탐색이 기준으로 삼는 시드 순서를 따릅니다.
                const FGameplayTag Card = Run->GetTargetRunState().Destinations.Last().Candidates[0];
                if (!Test->TestTrue(TEXT("Vote for the first town card."), Run->VoteTown(Run->GetRunIdentity().OriginalParticipants[0].AccountId, Run->GetCurrentNodeId(), Card))) return false;
            }
            const FGameplayTag Next = Run->GetEncounterProgress().TownTag;
            Test->AddInfo(Previous.ToString() + TEXT(" -> ") + Next.ToString());
            return Test->TestTrue(TEXT("The next visit changes the destination."), Next.IsValid() && Next != Previous);
        }

        bool CheckGoldTooltip(UUserWidget* Screen, const URunStateSubsystem* Run, const FString& Name)
        {
            if (!Test->TestNotNull(TEXT("골드 표시 화면"), Screen)) return false;
            UWidget* Balance = nullptr;
            Screen->WidgetTree->ForEachWidget([&Balance](UWidget* Widget)
            {
                if (Cast<UGoldInterestTooltipWidget>(Widget->GetToolTip()) && RunEncounterPIE::IsWidgetVisible(Widget)) Balance = Widget;
            });
            if (!Test->TestNotNull(TEXT("보유 골드에 이자 툴팁이 연결된다"), Balance)) return false;
            const FVector2D Center = Balance->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5));
            FSlateApplication& Slate = FSlateApplication::Get();
            const FWidgetPath Path = Slate.LocateWindowUnderMouse(Center, Slate.GetInteractiveTopLevelWindows());
            if (!Test->TestTrue(TEXT("보유 골드 중앙에서 마우스 호버를 받는다"), Path.ContainsWidget(&Balance->TakeWidget().Get()))) return false;
            auto* Tooltip = CastChecked<UGoldInterestTooltipWidget>(Balance->GetToolTip());
            const auto* Interest = CastChecked<UTextBlock>(Tooltip->GetWidgetFromName(TEXT("InterestText")));
            const auto* Member = Run->GetPartyMembers().FindByPredicate([](const FRunPartyMember& Entry) { return Entry.bPlayerControlled; });
            if (!Test->TestNotNull(TEXT("직접 조작 캐릭터"), Member)) return false;
            const FString Expected = FString::Printf(TEXT("+%dG"), FMath::Min(Member->Gold / 10, 5));
            if (!Test->TestTrue(TEXT("실제 잔액을 기준으로 예상 이자를 표시한다"), Interest->GetText().ToString().EndsWith(Expected))) return false;
            return CaptureSlateTooltip(Screen->GetWorld(), Balance, Name);
        }

        bool CaptureTooltip(UWorld* World, UWidget* Cell, const FString& Name)
        {
            UShopItemTooltipWidget* Details = Cast<UShopItemTooltipWidget>(Cell->GetToolTip());
            if (!Test->TestNotNull(TEXT("장비 상세 툴팁"), Details)) return false;
            bool bHasGuide = false;
            Details->WidgetTree->ForEachWidget([&bHasGuide](UWidget* Child)
            {
                const UTextBlock* Text = Cast<UTextBlock>(Child);
                if (!Text) return;
                const FString Line = Text->GetText().ToString();
                bHasGuide |= Line.Contains(TEXT("상점에서 장비를 끌어")) || Line.Contains(TEXT("상점에서 장착"))
                    || Line.Contains(TEXT("가방에 보관"));
            });
            if (!Test->TestFalse(TEXT("아이템 설명에는 상점 조작이나 보관 안내가 없다"), bHasGuide)) return false;
            return CaptureSlateTooltip(World, Cell, Name);
        }

        bool CheckChillHover(UWorld* World, UWidget* Row, UShopItemTooltipWidget* Tooltip)
        {
            TSharedPtr<SWidget> Icon;
            Tooltip->WidgetTree->ForEachWidget([&Icon](UWidget* Child)
            {
                const UProjectATextBlock* Text = Cast<UProjectATextBlock>(Child);
                if (!Text || !Text->GetText().ToString().Contains(TEXT("냉각"))) return;
                const auto Block = Text->GetCachedWidget();
                if (Block && Block->GetChildren()->Num()) Icon = Block->GetChildren()->GetChildAt(0);
            });
            if (!Test->TestTrue(TEXT("올가미 활 툴팁의 냉각 아이콘"), Icon.IsValid())) return false;
            const auto HasHelp = [Tooltip]()
            {
                bool bFound = false;
                Tooltip->WidgetTree->ForEachWidget([&bFound](UWidget* Child)
                {
                    const UTextBlock* Text = Cast<UTextBlock>(Child);
                    if (Text && Text->GetText().ToString().StartsWith(TEXT("냉각\n"))) bFound = true;
                });
                return bFound;
            };
            Icon->OnMouseEnter(FGeometry(), FPointerEvent());
            const bool bShown = Test->TestTrue(TEXT("냉각 아이콘 진입 시 도움말 표시"), HasHelp()) && CaptureTooltip(World, Row, TEXT("01d_ChillHover"));
            Icon->OnMouseLeave(FPointerEvent());
            return Test->TestFalse(TEXT("냉각 아이콘 이탈 시 도움말 제거"), HasHelp()) && bShown;
        }

        bool CaptureSlateTooltip(UWorld* World, UWidget* Cell, const FString& Name)
        {
            // Exercise the real Slate tooltip without moving the desktop cursor.
            // 데스크톱 커서를 움직이지 않고 실제 슬롯에 연결된 Slate 툴팁을 엽니다.
            const TSharedPtr<IToolTip> Tooltip = Cell->TakeWidget()->GetToolTip();
            if (!Test->TestTrue(TEXT("Slate에 툴팁이 연결된다"), Tooltip.IsValid() && !Tooltip->IsEmpty())) return false;
            FSlateApplication& Slate = FSlateApplication::Get();
            Slate.SpawnToolTip(Tooltip.ToSharedRef(), Cell->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5)));
            // Allow the auto-sized tooltip window to finish its first layout before reading back pixels.
            // 크기를 자동으로 맞추는 툴팁 창의 첫 배치를 마친 뒤 화면을 읽습니다.
            const TSharedPtr<SWindow> Window = Slate.FindWidgetWindow(Tooltip->AsWidget());
            if (Window) Slate.ForceRedrawWindow(Window.ToSharedRef());
            const bool bCaptured = Capture(World, Name, Tooltip->AsWidget());
            Slate.CloseToolTip();
            return bCaptured;
        }

        bool Capture(UWorld* World, const FString& Name, TSharedPtr<SWidget> Widget = nullptr)
        {
            if (!TodoReviewWindowPlacement::Ensure(Test, World)) return false;
            const bool bTooltip = Widget.IsValid();
            if (!Widget) Widget = World->GetGameViewport()->GetGameViewportWidget();
            TArray<FColor> Pixels;
            FIntVector Size = FIntVector::ZeroValue;
            if (!Test->TestTrue(TEXT("Slate captured the gameplay viewport."), FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, Size))) return false;
            if (!Test->TestTrue(TEXT("The captured viewport contains pixels."), !Pixels.IsEmpty() && Pixels.Num() == Size.X * Size.Y)) return false;
            if (bTooltip && !Test->TestTrue(TEXT("The tooltip window has expanded to its content."), Size.X > 300
                && Size.Y > 100)) return false;
            for (FColor& Pixel : Pixels) Pixel.A = 255;
            TArray64<uint8> Png;
            FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
            const FString File = Output / (Name + TEXT(".png"));
            if (!Test->TestTrue(TEXT("The rendered PNG was saved."), !Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *File))) return false;
            Test->AddInfo(FString::Printf(TEXT("Wheat shop capture %dx%d %s"), Size.X, Size.Y, *File));
            for (const UiTextLayoutAudit::FIssue& Issue : UiTextLayoutAudit::Run(World)) Test->AddInfo(Name + TEXT(" | ") + Issue.Kind + TEXT(" | ") + Issue.Widget + TEXT(" | ") + Issue.Text);
            return true;
        }

        bool Start()
        {
            FIntPoint Size(1280, 720);
            FString Value, Width, Height;
            if (FParse::Value(FCommandLine::Get(), TEXT("ProjectAUiReviewSize="), Value) && Value.Split(TEXT("x"), &Width, &Height)) Size = FIntPoint(FCString::Atoi(*Width), FCString::Atoi(*Height));
            if (!Test->TestTrue(TEXT("PIE viewport dimensions are valid."), Size.X > 0 && Size.Y > 0)) return true;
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
            return Advance(EStep::Menu);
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

        bool Cleanup()
        {
            if (HasPIE())
            {
                if (FPlatformTime::Seconds() - StepStart < 30.0) return false;
                Test->AddError(TEXT("PIE teardown timed out. The isolated slot was preserved."));
                return true;
            }
            FlushRenderingCommands();
            RetainedViewport.Reset();
            if (!RunId.IsValid()) return true;
            // Only delete the unchanged file belonging to this exact test run after PIE closes.
            // PIE가 끝난 뒤 이번 테스트 진행과 일치하고 바뀌지 않은 파일만 삭제합니다.
            FText Error;
            FString Token;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error, &Token)));
            if (!Test->TestTrue(TEXT("The fresh checkpoint belongs to this run."), Saved.IsValid() && Saved->Identity.RunId == RunId)) return true;
            Test->TestTrue(TEXT("The isolated checkpoint is removed."), FRunCheckpointStorage::DeleteIfUnchanged(Slot, Token, Error));
            return true;
        }

        FAutomationTestBase* Test;
        TWeakObjectPtr<ATownBuilding> ExpectedShop;
        int32 InnBalance = 0;
        FString Slot;
        FString Output;
        bool bHotSpring;
        FGameplayTag EncounterTown;
        FName LessonOption;
        FGameplayTag LessonSkill;
        FGameplayTagContainer ExpectedLessonEffects;
        FName WorkshopEvent;
        TArray<FGuid> WorkshopMaterials;
        TArray<FGuid> WorkshopInventory;
        TArray<FName> WorkshopChoices;
        int32 EncounterPhase = 0;
        bool bEncounterCombatCaptured = false;
        bool bEncounterBattleCaptured = false;
        bool bFireworkShown = false;
        double FireworkStart = 0.0;
        int32 Baths = 0;
        FGuid BathGuest;
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        TSharedPtr<ISlateViewport> RetainedViewport;
        EStep Step = EStep::Start;
        double StepStart = 0.0;
        double VisibleSince = 0.0;
        uint64 FirstFrame = 0;
        FGuid RunId;
        FBox2f FirstEmblem = FBox2f(ForceInit);
        bool bCapturedArrival = false;
        bool bCapturedNext = false;
        bool bGuildLeft = false;
        FRunItemShopOffer Purchase;
        TMap<FGuid, int32> BeforeKit;
        TMap<FGuid, FGuid> KitOwners;
        TArray<FName> RerolledIds;
        int32 ExpectedGold = 0;
        int32 ExpectedItems = 0;
        int32 ExpectedRevision = 0;
        int32 ExpectedEquipmentRevision = 0;
        int32 Hand = INDEX_NONE;
    };
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FWheatShopPIETest, "ProjectA.Town.WheatShopPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

void FWheatShopPIETest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ProjectAWheatShopReview"))) return;
    Names.Add(GetBeautifiedTestName());
    Commands.Add(FString());
}

static bool QueueTownShopReview(FAutomationTestBase* Test, bool bHotSpring, FGameplayTag EncounterTown = FGameplayTag())
{
    const TCHAR* Args = FCommandLine::Get();
    const bool bReview = (EncounterTown.IsValid() || FParse::Param(Args, bHotSpring ? TEXT("ProjectAHotSpringReview") : TEXT("ProjectAWheatShopReview"))) && FParse::Param(Args, TEXT("ProjectAReviewLeftMonitor"));
    if (!Test->TestTrue(TEXT("마을 검증은 왼쪽 모니터에서 실행합니다."), bReview)) return false;
    if (!Test->TestTrue(TEXT("A separate editor with no active PIE is required."), GEditor && GEngine
        && !WheatShopPIE::HasPIE())) return false;
    if (!Test->TestTrue(TEXT("A rendered Slate viewport is required."), FApp::CanEverRender() && FSlateApplication::IsInitialized()
        && !FParse::Param(Args, TEXT("nullrhi")))) return false;
    const FString Slot = URunStateSubsystem::ResolveCheckpointSlot(Args);
    const FString Prefix = EncounterTown.IsValid() ? TEXT("ProjectA_Automation_TownEncounter_") : bHotSpring ? TEXT("ProjectA_Automation_HotSpring_") : TEXT("ProjectA_Automation_WheatShop_");
    FGuid Id;
    const bool bOwned = Slot.StartsWith(Prefix) && Slot.Len() == Prefix.Len() + 32
        && FGuid::ParseExact(Slot.Right(32), EGuidFormats::Digits, Id) && Id.IsValid();
    if (!Test->TestTrue(Prefix + TEXT(" 뒤에 새 GUID 32자리를 붙인 빈 저장 슬롯이 필요합니다."), bOwned && !IFileManager::Get().FileExists(*FRunCheckpointStorage::GetSlotPath(Slot)))) return false;
    FString Root;
    if (!TodoReviewWindowPlacement::OutputRoot(Test, Root)) return false;
    const FString Output = Root / (EncounterTown.IsValid() ? TEXT("TownEncounter") : bHotSpring ? TEXT("HotSpring") : TEXT("WheatShop")) / Slot;
    if (!Test->TestTrue(TEXT("The review folder is writable."), IFileManager::Get().MakeDirectory(*Output, true))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<WheatShopPIE::FReview>(Test, Slot, Output, bHotSpring, EncounterTown));
    return true;
}

bool FWheatShopPIETest::RunTest(const FString& Parameters)
{
    return QueueTownShopReview(this, false);
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FHotSpringPIETest, "ProjectA.Town.HotSpringPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

void FHotSpringPIETest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ProjectAHotSpringReview"))) return;
    Names.Add(GetBeautifiedTestName());
    Commands.Add(FString());
}

bool FHotSpringPIETest::RunTest(const FString& Parameters)
{
    return QueueTownShopReview(this, true);
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FTownEncounterPIETest, "ProjectA.Town.EncounterPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

void FTownEncounterPIETest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    FString Theme;
    if (!FParse::Value(FCommandLine::Get(), TEXT("ProjectATownEncounterReview="), Theme)) return;
    Names.Add(Theme);
    Commands.Add(TEXT("Town.Theme.") + Theme);
}

bool FTownEncounterPIETest::RunTest(const FString& Parameters)
{
    const FGameplayTag Town = FGameplayTag::RequestGameplayTag(FName(*Parameters), false);
    return TestTrue(TEXT("마을 태그"), Town.IsValid()) && QueueTownShopReview(this, false, Town);
}

#endif
