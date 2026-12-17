#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/VerticalBox.h"
#include "Components/WrapBox.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/Texture.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownBuilding.h"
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
#include "UI/Gameplay/InventoryWidget.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/ShopItemTooltipWidget.h"
#include "UI/Gameplay/WheatGearPanel.h"
#include "UI/Gameplay/WheatShopWidget.h"
#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "UiTextLayoutAudit.h"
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
        Select,
        Buy,
        Purchased,
        Equipped,
        Unequipped,
        Inventory,
        Reroll,
        Rerolled,
        EnterHelmets,
        Helmets,
        Reenter,
        Restored,
        Depart,
        Arrive,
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
        FReview(FAutomationTestBase* InTest, FString InSlot, FString InOutput) : Test(InTest), Slot(MoveTemp(InSlot)), Output(MoveTemp(InOutput)) {}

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
                if (!Click(Party, TEXT("Button_Slot0_PlayerControl"))) return End();
                return Advance(EStep::EnterWeapons, Click(Party, TEXT("Button_StartGame")));
            }
            AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
            URunStateSubsystem* Run = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
            if (!Controller || !Run) return false;
            if (Run->GetPhase() == ERunPhase::None || Controller->IsShopPurchasePending()) return false;
            if (!RunId.IsValid()) RunId = Run->GetRunIdentity().RunId;
            if (Step == EStep::Depart)
            {
                if (!RunEncounterPIE::PresentationReady(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
                return Advance(EStep::Arrive, AdvanceToNextTown(Run));
            }
            if (Step == EStep::Arrive)
            {
                if (Controller->IsEncounterPresentationTransitioning())
                {
                    if (!bCapturedNext && !Capture(World, TEXT("06_NextLoading"))) return End();
                    bCapturedNext = true;
                    return false;
                }
                if (!RunEncounterPIE::PresentationReady(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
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
                if (Run->GetPhase() != ERunPhase::EncounterChoice || !RunEncounterPIE::PresentationReady(Controller, RunEncounterPIE::FindScreen(Controller))) return false;
                return Enter(Controller, Run);
            }
            if (Step == EStep::Helmets)
            {
                URunEncounterWidget* Shop = RunEncounterPIE::FindScreen(Controller);
                if (!Ready(Controller, Shop)) return false;
                if (!Test->TestFalse(TEXT("Helmet shop uses only the regular encounter screen."), RunEncounterPIE::FindActiveScreen<UWheatShopWidget>(Controller) != nullptr)) return End();
                if (!Test->TestFalse(TEXT("Helmet shop does not match the wheat weapon shop."), UWheatShopWidget::Matches(FGameplayViewState::FromRun(Run, FText::GetEmpty())))) return End();
                if (!CheckPanelOrder(Shop, TEXT("MerchantSize"), TEXT("InventorySize"))
                    || !CheckPanelOrder(Shop, TEXT("InventorySize"), TEXT("EquipmentSize"))) return End();
                if (!Capture(World, TEXT("05_Helmets"))) return End();
                UVerticalBox* Cards = Cast<UVerticalBox>(Shop->GetWidgetFromName(TEXT("ShopActions")));
                const FGameplayViewState View = FGameplayViewState::FromRun(Run, FText::GetEmpty());
                const int32 Index = View.ItemShopState.Offers.IndexOfByPredicate([](const FRunItemShopOffer& Offer) { return !Offer.Item.AiRules.IsEmpty(); });
                UWidget* Card = Cards ? Cards->GetChildAt(Index == INDEX_NONE ? 0 : Index) : nullptr;
                if (!Test->TestNotNull(TEXT("A regular helmet offer is present."), Card) || !CaptureTooltip(World, Card, TEXT("05b_HelmetDetails"))) return End();
                return Advance(EStep::Reenter, Click(Shop, TEXT("Button_LeaveShop")));
            }
            UInventoryWidget* Inventory = RunEncounterPIE::FindActiveScreen<UInventoryWidget>(Controller);
            if (Step == EStep::Inventory)
            {
                if (!Ready(Controller, Inventory)) return false;
                if (!CheckPanelOrder(Inventory, TEXT("InventoryPanel"), TEXT("EquipmentPanel"))) return End();
                if (!Capture(World, TEXT("03_Inventory"))) return End();
                return Advance(EStep::Reroll, Click(Inventory, TEXT("Button_CloseInventory")));
            }
            UWheatShopWidget* Shop = RunEncounterPIE::FindActiveScreen<UWheatShopWidget>(Controller);
            if (Inventory || !Ready(Controller, Shop)) return false;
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
        bool Enter(AGameplayPlayerController* Controller, const URunStateSubsystem* Run)
        {
            const FRunEncounterProgress& Progress = Run->GetEncounterProgress();
            if (!Test->TestTrue(TEXT("The normal run starts in the wheat town."), Progress.IsTownVisit() && Progress.TownTag == RunTownLayout::GetBasicTownTag())) return End();
            if (!Test->TestFalse(TEXT("The overview has no active wheat shop."), RunEncounterPIE::FindActiveScreen<UWheatShopWidget>(Controller) != nullptr)) return End();
            const bool bHelmet = Step == EStep::EnterHelmets;
            const FGameplayTag Tag = bHelmet ? FGameplayTag::RequestGameplayTag(TEXT("Encounter.Shop.Item.Head")) : FRunEncounterOffer::GetBasicItemShopTag();
            const int32 Index = Progress.Offers.IndexOfByPredicate([Tag](const FRunEncounterOffer& Entry) { return Entry.GetResolvedTag() == Tag; });
            ATownBuilding* Building = Index == INDEX_NONE ? nullptr : Controller->FindTownBuilding(Progress.TownTag, Index);
            if (!Test->TestNotNull(TEXT("The tagged shop has an actual building."), Building)) return End();
            const FName Expected = Progress.Offers[Index].EncounterId;
            Controller->SetFocusedTownBuilding(Building);
            if (!Test->TestTrue(TEXT("Focus opens the actual building."), Controller->ActivateFocusedTownBuilding())) return End();
            if (!Test->TestEqual(TEXT("The server opens the focused offer."), Run->GetEncounterProgress().SelectedEncounterId, Expected)) return End();
            return Advance(bHelmet ? EStep::Helmets : Step == EStep::Reenter ? EStep::Restored : EStep::Select);
        }

        bool Visit(AGameplayPlayerController* Controller, const URunStateSubsystem* Run, UWheatShopWidget* Shop)
        {
            UWorld* World = Controller->GetWorld();
            const FGameplayViewState View = FGameplayViewState::FromRun(Run, FText::GetEmpty());
            const FRunItemShopState& Stock = View.ItemShopState;
            const FRunPartyMember* Buyer = View.FindCreatedMember(Controller->GetShopBuyerCharacterId(View));
            if (!Test->TestTrue(TEXT("Only the direct player buys."), Buyer && Buyer->bPlayerControlled)) return End();
            if (!Test->TestTrue(TEXT("The selected building is the wheat weapon shop."), UWheatShopWidget::Matches(View) && !RunEncounterPIE::FindScreen(Controller))) return End();
            UWheatGearPanel* Gear = Cast<UWheatGearPanel>(Shop->GetWidgetFromName(TEXT("GearPanel")));
            if (!Test->TestTrue(TEXT("The weapon shop shows the gear panel."), RunEncounterPIE::IsWidgetVisible(Gear))) return End();
            UVerticalBox* List = Cast<UVerticalBox>(Shop->GetWidgetFromName(TEXT("OfferList")));
            if (!Test->TestTrue(TEXT("Every real offer has exactly one row."), List && List->GetChildrenCount() == Stock.Offers.Num())) return End();
            for (int32 Index = 0; Index < Stock.Offers.Num(); ++Index)
            {
                if (!CheckIcon(List->GetChildAt(Index), TEXT("ProductIcon"), Stock.Offers[Index].Item)) return End();
            }
            if (Step == EStep::Select)
            {
                const FString Asset = TEXT("/Game/User_JeHoon/UI/Gameplay/WheatField/WBP_WheatShop.WBP_WheatShop_C");
                if (!Test->TestEqual(TEXT("The intended Widget Blueprint is rendered."), Shop->GetClass()->GetPathName(), Asset)) return End();
                const int32 Members = View.PartyMembers.FilterByPredicate([](const FRunPartyMember& Member) { return Member.bCreated; }).Num();
                if (!Test->TestEqual(TEXT("All four party members were created."), Members, 4)) return End();
                FGameplayViewState Other = View;
                Other.PresentedTownTag = Other.EncounterProgress.TownTag = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Snow"));
                if (!Test->TestFalse(TEXT("A weapon shop in another town keeps its existing UI."), UWheatShopWidget::Matches(Other))) return End();
                Other = View;
                Other.Phase = ERunPhase::EncounterChoice;
                if (!Test->TestFalse(TEXT("Only the shop phase can present the shop."), UWheatShopWidget::Matches(Other))) return End();
                if (!Capture(World, TEXT("01_Weapons"))) return End();
                // Pick a later affordable offer to exercise the selection change before purchasing.
                // 구매 전에 선택 전환을 검증하도록 뒤쪽의 구매 가능한 상품을 고릅니다.
                int32 Selected = INDEX_NONE;
                for (int32 Index = 0; Index < Stock.Offers.Num(); ++Index)
                {
                    const FRunItemShopOffer& Offer = Stock.Offers[Index];
                    if (!Offer.bSold && Offer.Item.Price <= Buyer->Gold - Stock.RerollPrice) Selected = Index;
                }
                if (!Test->TestTrue(TEXT("Stock has a weapon affordable alongside one reroll."), Selected != INDEX_NONE)) return End();
                Purchase = Stock.Offers[Selected];
                ExpectedGold = Buyer->Gold - Purchase.Item.Price;
                ExpectedItems = Buyer->Items.Num() + 1;
                ExpectedRevision = Stock.Revision + 1;
                UWheatOfferRow* Row = Cast<UWheatOfferRow>(List->GetChildAt(Selected));
                if (!CaptureTooltip(World, Row, TEXT("01b_OfferDetails"))) return End();
                // Reuse the same widget from a four-action weapon to passive and AI equipment, without changing the stock.
                // 진열 데이터는 그대로 두고 액티브 네 개짜리 무기에서 패시브와 AI 장비로 같은 툴팁을 재사용합니다.
                const TArray<FRunItemDefinition>& Catalog = Run->GetItemShopState().Catalog;
                UShopItemTooltipWidget* Tooltip = CastChecked<UShopItemTooltipWidget>(Row->GetToolTip());
                FRandomStream Random(17);
                for (const FName Id : {FName(TEXT("Common_Bow_Orbit")), FName(TEXT("Common_Feet_Roll")), FName(TEXT("Armor_Head_Green_Executioner"))})
                {
                    const FRunItemDefinition* Sample = Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
                    if (!Test->TestNotNull(*Id.ToString(), Sample)) return End();
                    FRunItemDefinition Reward;
                    FText Error;
                    if (!Test->TestTrue(*Id.ToString(), RunWeaponSkillRules::Generate(*Sample, Run->GetWeaponSkillRules(), Random, Reward, Error))) return End();
                    Tooltip->ConfigureReward(Reward, View.ItemRarities, FText::GetEmpty());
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
                }
                Row->RefreshOffer(Purchase, View);
                return Advance(EStep::Buy, Click(Row, TEXT("SelectButton")));
            }
            if (Step == EStep::Buy)
            {
                UTextBlock* Name = Cast<UTextBlock>(Gear->GetWidgetFromName(TEXT("OfferName")));
                if (!Test->TestTrue(TEXT("The selected offer appears in the comparison."), Name && Name->GetText().ToString() == Purchase.Item.DisplayName.ToString())) return End();
                return Advance(EStep::Purchased, Click(Shop, TEXT("BuyButton")));
            }
            if (!Test->TestEqual(TEXT("The exact confirmed price was charged."), Buyer->Gold, ExpectedGold)) return End();
            if (!Test->TestEqual(TEXT("The buyer gained a single item."), Buyer->Items.Num(), ExpectedItems)) return End();
            if (!Test->TestEqual(TEXT("The buyer retains the purchased item."), Buyer->Items.Last().ItemInstanceId, Purchase.Item.ItemInstanceId)) return End();
            if (Step == EStep::Restored)
            {
                Test->TestTrue(TEXT("Returning to the weapon shop retains every rerolled offer."), OfferIds(Stock) == RerolledIds);
                if (FParse::Param(FCommandLine::Get(), TEXT("ProjectATownLoadingReview"))) return Advance(EStep::Depart, Click(Shop, TEXT("LeaveButton")));
                return End();
            }
            if (!Test->TestEqual(TEXT("Each stock action advances its revision exactly once."), Stock.Revision, ExpectedRevision)) return End();
            if (Step == EStep::Purchased)
            {
                const FRunItemShopOffer* Sold = Stock.Offers.FindByPredicate([this](const FRunItemShopOffer& Offer) { return Offer.OfferId == Purchase.OfferId; });
                if (!Test->TestTrue(TEXT("The selected offer is sold."), Sold && Sold->bSold)) return End();
                if (!Capture(World, TEXT("02_Purchased"))) return End();
                FText Error;
                Hand = RunEquipmentRules::CanDrop(*Buyer, ExpectedItems - 1, URunEquipmentCatalog::GetWeaponSlot(0), Error) ? 0 : 1;
                ExpectedEquipmentRevision = Buyer->Equipment.Revision + 1;
                UWheatGearCell* Cell = PurchasedCell(Gear);
                if (!CheckIcon(Cell, TEXT("CellIcon"), Purchase.Item) || !CaptureTooltip(World, Cell, TEXT("02a_BagDetails"))) return End();
                UWidget* SlotWidget = Gear->GetWidgetFromName(Hand == 0 ? TEXT("MainHandCell") : TEXT("OffHandCell"));
                return Advance(EStep::Equipped, Drag(Cell, SlotWidget, SlotWidget));
            }
            if (Step == EStep::Equipped)
            {
                if (!Test->TestEqual(TEXT("The equip request advanced the equipment revision."), Buyer->Equipment.Revision, ExpectedEquipmentRevision)) return End();
                const int32 EquippedIndex = RunEquipmentRules::FindItemIndexAtSlot(*Buyer, URunEquipmentCatalog::GetWeaponSlot(Hand));
                if (!Test->TestEqual(TEXT("The selected hand holds the purchased item."), EquippedIndex, ExpectedItems - 1)) return End();
                if (!Capture(World, TEXT("02b_Equipped"))) return End();
                UWidget* SlotWidget = Gear->GetWidgetFromName(Hand == 0 ? TEXT("MainHandCell") : TEXT("OffHandCell"));
                if (!CheckIcon(SlotWidget, TEXT("CellIcon"), Purchase.Item) || !CaptureTooltip(World, SlotWidget, TEXT("02c_EquippedDetails"))) return End();
                return Advance(EStep::Unequipped, Drag(SlotWidget, Gear, Gear->GetWidgetFromName(TEXT("BagScroll"))));
            }
            if (Step == EStep::Unequipped)
            {
                if (!Test->TestEqual(TEXT("The unequip request advanced the equipment revision."), Buyer->Equipment.Revision, ExpectedEquipmentRevision + 1)) return End();
                if (!Test->TestFalse(TEXT("The weapon is no longer equipped."), RunEquipmentRules::IsItemEquipped(*Buyer, ExpectedItems - 1))) return End();
                if (!CheckIcon(PurchasedCell(Gear), TEXT("CellIcon"), Purchase.Item)) return End();
                return Advance(EStep::Inventory, Click(Shop, TEXT("InventoryButton")));
            }
            if (Step == EStep::Reroll)
            {
                ExpectedGold -= Stock.RerollPrice;
                ++ExpectedRevision;
                return Advance(EStep::Rerolled, Click(Shop, TEXT("RerollButton")));
            }
            RerolledIds = OfferIds(Stock);
            if (!Test->TestTrue(TEXT("Reroll replaces the purchased offer."), !RerolledIds.IsEmpty() && !RerolledIds.Contains(Purchase.OfferId))) return End();
            if (!Capture(World, TEXT("04_Rerolled"))) return End();
            return Advance(EStep::EnterHelmets, Click(Shop, TEXT("LeaveButton")));
        }

        static TArray<FName> OfferIds(const FRunItemShopState& Stock)
        {
            TArray<FName> Result;
            for (const FRunItemShopOffer& Offer : Stock.Offers) Result.Add(Offer.OfferId);
            return Result;
        }

        bool CheckIcon(UWidget* Widget, FName ImageName, const FRunItemDefinition& Item) const
        {
            UUserWidget* Cell = Cast<UUserWidget>(Widget);
            UImage* Image = Cell ? Cast<UImage>(Cell->GetWidgetFromName(ImageName)) : nullptr;
            if (!Test->TestTrue(*ImageName.ToString(), RunEncounterPIE::IsWidgetVisible(Image))) return false;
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
            return Test->TestEqual(*ImageName.ToString(), GetNameSafe(Texture), TEXT("T_Item_") + Item.ItemId.ToString());
        }

        UWheatGearCell* PurchasedCell(UWheatGearPanel* Gear) const
        {
            UWrapBox* Bag = Cast<UWrapBox>(Gear->GetWidgetFromName(TEXT("BagItems")));
            if (!Bag || Bag->GetChildrenCount() == 0) return nullptr;
            UWheatGearCell* Cell = Cast<UWheatGearCell>(Bag->GetChildAt(Bag->GetChildrenCount() - 1));
            UTextBlock* Label = Cell ? Cast<UTextBlock>(Cell->GetWidgetFromName(TEXT("CellCaption"))) : nullptr;
            return Label && Label->GetText().ToString() == Purchase.Item.DisplayName.ToString() ? Cell : nullptr;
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
            if (!Test->TestTrue(TEXT("Skip the first quest."), Run->SkipPveQuest() && Run->GetNodes().IsValidIndex(1))) return false;
            TMap<int32, float> Health;
            TMap<int32, TArray<FRunConsumableStack>> Stock;
            for (const FRunPartyMember& Member : Run->GetPartyMembers())
            {
                Health.Add(Member.SlotIndex, Member.CurrentHP);
                Stock.Add(Member.SlotIndex, Member.Consumables);
            }
            if (!Test->TestTrue(TEXT("Begin the snapshot."), Run->BeginEncounter(Run->GetNodes()[1].NodeId) && Run->MarkCombatStarted())) return false;
            if (!Test->TestTrue(TEXT("Commit a synthetic win and continue."), Run->CompleteEncounter(ECombatResult::Victory, Health, Stock) && Run->ContinueRun())) return false;
            const FGameplayTag Next = Run->GetEncounterProgress().TownTag;
            Test->AddInfo(Previous.ToString() + TEXT(" -> ") + Next.ToString());
            return Test->TestTrue(TEXT("The next visit changes the destination."), Next.IsValid() && Next != Previous);
        }

        bool CaptureTooltip(UWorld* World, UWidget* Cell, const FString& Name)
        {
            // Exercise the real Slate tooltip without moving the desktop cursor.
            // 데스크톱 커서를 움직이지 않고 실제 슬롯에 연결된 Slate 툴팁을 엽니다.
            const TSharedPtr<IToolTip> Tooltip = Cell->TakeWidget()->GetToolTip();
            if (!Test->TestTrue(TEXT("Slate exposes the item tooltip."), Tooltip.IsValid() && !Tooltip->IsEmpty())) return false;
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
        FString Slot;
        FString Output;
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        TSharedPtr<ISlateViewport> RetainedViewport;
        EStep Step = EStep::Start;
        double StepStart = 0.0;
        double VisibleSince = 0.0;
        uint64 FirstFrame = 0;
        FGuid RunId;
        bool bCapturedArrival = false;
        bool bCapturedNext = false;
        FRunItemShopOffer Purchase;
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

bool FWheatShopPIETest::RunTest(const FString& Parameters)
{
    const TCHAR* Args = FCommandLine::Get();
    const bool bReview = FParse::Param(Args, TEXT("ProjectAWheatShopReview")) && FParse::Param(Args, TEXT("ProjectAReviewLeftMonitor"));
    if (!TestTrue(TEXT("The wheat shop test needs explicit left-monitor rendering."), bReview)) return false;
    if (!TestTrue(TEXT("A separate editor with no active PIE is required."), GEditor && GEngine
        && !WheatShopPIE::HasPIE())) return false;
    if (!TestTrue(TEXT("A rendered Slate viewport is required."), FApp::CanEverRender() && FSlateApplication::IsInitialized()
        && !FParse::Param(Args, TEXT("nullrhi")))) return false;
    const FString Slot = URunStateSubsystem::ResolveCheckpointSlot(Args);
    const FString Prefix = TEXT("ProjectA_Automation_WheatShop_");
    FGuid Id;
    const bool bOwned = Slot.StartsWith(Prefix) && Slot.Len() == Prefix.Len() + 32
        && FGuid::ParseExact(Slot.Right(32), EGuidFormats::Digits, Id) && Id.IsValid();
    if (!TestTrue(TEXT("An absent ProjectA_Automation_WheatShop_<32 hex> checkpoint is required."), bOwned && !IFileManager::Get().FileExists(*FRunCheckpointStorage::GetSlotPath(Slot)))) return false;
    FString Root;
    if (!TodoReviewWindowPlacement::OutputRoot(this, Root)) return false;
    const FString Output = Root / TEXT("WheatShop") / Slot;
    if (!TestTrue(TEXT("The review folder is writable."), IFileManager::Get().MakeDirectory(*Output, true))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<WheatShopPIE::FReview>(this, Slot, Output));
    return true;
}

#endif
