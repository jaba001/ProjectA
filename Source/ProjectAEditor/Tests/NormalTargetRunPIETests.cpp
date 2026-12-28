#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/Button.h"
#include "Components/MeshComponent.h"
#include "Components/PanelWidget.h"
#include "Controller/GameplayPlayerController.h"
#include "Controller/MainMenuPlayerController.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "GameplayEffect.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "GAS/Effect/GE_Heal.h"
#include "GAS/Effect/GE_Shield.h"
#include "Grid/Combat/CombatGridTile.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/DragAndDrop.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/App.h"
#include "Misc/SecureHash.h"
#include "PlayInEditorDataTypes.h"
#include "RenderingThread.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationEditorCommon.h"
#include "RunEncounterPIEHelpers.h"
#include "TodoReviewWindowPlacement.h"
#include "UI/Gameplay/CharacterInventoryPanel.h"
#include "UI/Gameplay/InventoryItemMenu.h"
#include "UI/Gameplay/InventoryWidget.h"
#include "UI/Gameplay/RunEncounterWidget.h"
#include "UI/Gameplay/RunMapWidget.h"
#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "Unit/UnitBase.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"

namespace NormalTargetRunReview
{
    template <typename T>
    T* Screen(UWorld* World)
    {
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, T::StaticClass(), false);
        for (UUserWidget* Widget : Widgets) if (Widget->GetOwningPlayer() == World->GetFirstPlayerController() && Cast<T>(Widget)->IsActivated()) return Cast<T>(Widget);
        return nullptr;
    }

    // Use visible state and public requests only; a natural defeat is an observed outcome, never repaired into a victory.
    // 표시되는 상태와 공개 요청만 사용하며 자연 패배를 관측 결과로 기록하고 승리로 보정하지 않습니다.
    class FReview : public IAutomationLatentCommand
    {
    public:
        FReview(FAutomationTestBase* InTest, FString InSlot, FString InOutput) : Test(InTest), Slot(MoveTemp(InSlot)), Output(MoveTemp(InOutput)) {}

        virtual ~FReview() override
        {
            ReleaseViewport();
        }

        virtual bool Update() override
        {
            const double Now = FPlatformTime::Seconds();
            if (RunStarted == 0.0) RunStarted = PhaseStarted = LastProgress = Now;
            if (Stage == 99)
            {
                if (AnyPIE())
                {
                    if (Now - PhaseStarted < 30.0) return false;
                    Check(false, TEXT("Normal Run PIE closes within thirty seconds."));
                    return true;
                }
                ReleaseViewport();
                if (UGameplayStatics::DoesSaveGameExist(Slot, 0)) Check(UGameplayStatics::DeleteGameInSlot(Slot, 0), TEXT("Only the previously absent, owned normal-Run slot is removed."));
                FinishReport();
                return true;
            }
            if (Now - RunStarted > 3600.0 || Now - LastProgress > 180.0)
            {
                Outcome = TEXT("ObservationTimeout");
                Check(false, FString::Printf(TEXT("The normal Run reached its observation budget at stage %d; no victory, time dilation or combat repair was applied."), Stage));
                return End();
            }
            if (Stage == 0) return StartPIE(false);
            if (Stage == 5)
            {
                if (AnyPIE()) return false;
                ReleaseViewport();
                Controller.Reset();
                LastProgress = Now;
                return StartPIE(true);
            }
            UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
            if (!World || !World->GetFirstPlayerController()) return false;
            if (Stage == 1 || Stage == 6)
            {
                UMainMenuScreenWidget* Menu = Screen<UMainMenuScreenWidget>(World);
                if (!Cast<AMainMenuPlayerController>(World->GetFirstPlayerController()) || !Menu) return false;
                const bool bContinue = Stage == 6;
                UButton* Button = Cast<UButton>(Menu->GetWidgetFromName(bContinue ? TEXT("Button_Continue") : TEXT("Button_NewGame")));
                if (!Check(Button && Button->GetIsEnabled(), bContinue ? TEXT("The saved target Run enables the actual Continue button after PIE restart.") : TEXT("The actual relocated menu enables New Game for the fresh owned slot."))) return End();
                if (!TodoReviewWindowPlacement::Ensure(Test, World)) return End();
                Button->OnClicked.Broadcast();
                Stage = bContinue ? 7 : 2;
                LastProgress = Now;
                return false;
            }
            if (Stage == 2)
            {
                UGameModeSelectionWidget* Menu = Screen<UGameModeSelectionWidget>(World);
                if (!Menu) return false;
                UButton* Button = Cast<UButton>(Menu->GetWidgetFromName(TEXT("Button_SinglePlayer")));
                if (!Check(Button && Button->GetIsEnabled(), TEXT("The actual menu exposes normal single-player creation."))) return End();
                Button->OnClicked.Broadcast();
                Stage = 3;
                LastProgress = Now;
                return false;
            }
            if (Stage == 3)
            {
                UCharacterCreationWidget* Creation = Screen<UCharacterCreationWidget>(World);
                if (!Creation) return false;
                for (int32 Index = 0; Index < 4; ++Index)
                {
                    UButton* Create = Cast<UButton>(Creation->GetWidgetFromName(FName(*FString::Printf(TEXT("Button_Slot%d_Create"), Index))));
                    if (!Check(Create && Create->GetIsEnabled(), TEXT("Each actual Create button supplies its normal default character."))) return End();
                    Create->OnClicked.Broadcast();
                }
                UButton* Control = Cast<UButton>(Creation->GetWidgetFromName((bSkillPriorityOnly || bQuickEquipOnly) ? TEXT("Button_Slot1_PlayerControl") : TEXT("Button_Slot0_PlayerControl")));
                UButton* Start = Cast<UButton>(Creation->GetWidgetFromName(TEXT("Button_StartGame")));
                if (!Check(Control && Start && Control->GetIsEnabled(), TEXT("The normal four-character party can select its direct-control character."))) return End();
                Control->OnClicked.Broadcast();
                const TArray<FRunPartyMember> Members = Creation->GetPartyMembers();
                if (!Check(Members.FilterByPredicate([](const FRunPartyMember& Member) { return Member.bCreated; }).Num() == 4 && Members.FilterByPredicate([](const FRunPartyMember& Member) { return Member.bCreated && Member.bPlayerControlled; }).Num() == 1 && Start->GetIsEnabled(), TEXT("The real creation UI retains four default characters, one direct and three companions."))) return End();
                Start->OnClicked.Broadcast();
                Stage = 4;
                LastProgress = FPlatformTime::Seconds();
                return false;
            }
            Controller = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
            if (!Controller.IsValid()) return false;
            URunStateSubsystem* Run = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
            if (!Run || Run->GetPhase() == ERunPhase::None) return false;
            RetainViewport(World);
            if (!Check(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == TEXT("/Game/User_JeHoon/LEVEL/Core/Town") && Run->IsTargetRun() && !Run->IsManagedRun() && Run->IsCheckpointSavingEnabled(), TEXT("Normal menu creation enters the real saved single-player target Run on Core/Town."))) return End();
            if (bSkillPriorityOnly || bQuickEquipOnly) return ReviewInventory(World, Run, Now);
            if (!bInitialPartyRecorded)
            {
                if (!Check(Run->GetPartyMembers().FilterByPredicate([](const FRunPartyMember& Member) { return Member.bCreated; }).Num() == 4 && Run->GetNodes().Num() == 20, TEXT("The target Run retains four original characters and its twenty authored combat nodes."))) return End();
                OriginalIdentity = Run->GetRunIdentity();
                OriginalParty = Run->GetPartyMembers();
                if (!Check(Run->UsesWeaponSkills() && Run->GetWeaponSkillRules().SchemaVersion == 1 && Run->GetSkillShopState().SchemaVersion == 0, TEXT("Normal menu creation freezes weapon acquisition without the retired skill shop."))) return End();
                for (const FRunPartyMember& Member : OriginalParty)
                {
                    FProfessionDefinition Profession;
                    FText Error;
                    TArray<FSoftObjectPath> EquippedSkills;
                    Test->AddInfo(FString::Printf(TEXT("Initial party %s: HP=%.1f innate=%d skills=%d consumables=%d quantity=%d expectedQuantity=%d."),
                        *Member.ClassId.ToString(), Member.CurrentHP, Member.InnateSkills.Num(), Member.Skills.Num(), Member.Consumables.Num(),
                        Member.Consumables.IsEmpty() ? -1 : Member.Consumables[0].Quantity, Run->GetRecoveryState().StartingQuantity));
                    const bool bValid = Run->ResolveMemberProfession(Member, Profession, Error)
                        && FMath::IsNearlyEqual(Member.CurrentHP, Profession.MaxHP)
                        && Member.InnateSkills.Num() == 1
                        && !Member.Skills.IsEmpty()
                        && !Member.Skills.Contains(Member.InnateSkills[0])
                        && RunEquipmentRules::BuildEquippedSkills(Member, EquippedSkills, Error)
                        && Member.Skills == EquippedSkills
                        && Member.Consumables.IsEmpty()
                        && Member.CurrentMP >= 0.f;
                    if (!Check(bValid, TEXT("Every fresh character retains authored maximum HP, weapon skills in place of the unarmed attack and no starting consumable: ")
                        + Error.ToString())) return End();
                }
                bInitialPartyRecorded = true;
                Event(Run, TEXT("normal_party_created"));
            }
            ACombatRoundCoordinator* Round = Controller->GetRoundCoordinator();
            if (Stage == 7 && bResumingCombat)
            {
                if (Run->GetPhase() != ERunPhase::Combat || !Round || Round->GetView().Units.IsEmpty() || Round->GetView().Phase != ECombatRoundPhase::Planning) return false;
                const bool bRestored = CombatRestartSave.IsValid()
                    && SameSavedBoundary(*CombatRestartSave.Get(), Run)
                    && FCombatCheckpointData::StaticStruct()->CompareScriptStruct(&CombatRestartSave->CombatCheckpoint, &Run->GetCombatCheckpoint(), 0);
                if (!Check(bRestored, TEXT("Continue during an auto battle restores the saved party, progress and opening checkpoint."))) return End();
                if (!Check(Round->GetView().CombatId.IsValid() && Round->GetView().CombatId != RestartCombatId, TEXT("The resumed battle is a new live combat session.")) || !VerifyLivePlanningBoundary(CombatRestartSave->CombatCheckpoint, Round)) return End();
                bCombatRestartVerified = true;
                bResumingCombat = false;
                CombatRestartSave.Reset();
                Event(Run, TEXT("combat_menu_continue_verified"));
                Stage = 4;
                LastProgress = Now;
            }
            else if (Stage == 7)
            {
                if (Run->GetPhase() != ERunPhase::Result) return false;
                if (!Check(RestartSave.IsValid() && SameSavedBoundary(*RestartSave.Get(), Run), TEXT("Actual post-restart Continue restores the saved first-victory party, progress, rewards and target choices."))) return End();
                bRestartVerified = true;
                RestartSave.Reset();
                Event(Run, TEXT("actual_menu_continue_verified"));
                Stage = 4;
                LastProgress = Now;
            }
            if (!VerifyIdentity(Run)) return End();
            const FString Signature = FString::Printf(TEXT("%d:%s:%s:%d:%d:%d:%d:%d:%d:%d:%d:%d"), static_cast<int32>(Run->GetPhase()), *Run->GetCurrentNodeId().ToString(), *Run->GetEncounterProgress().SelectedEncounterId.ToString(), Run->GetCompletedNodes().Num(), Run->GetTargetRunState().CompletedEncounterChoices.Num(), Round ? static_cast<int32>(Round->GetView().Phase) : -1, Round ? Round->GetView().RoundNumber : 0, Round ? Round->GetView().PlanRevision : 0, Run->GetSkillShopState().Revision, Run->GetItemShopState().Revision, Run->GetRecoveryState().Revision, Run->GetGoldRewardState().Claims.Num());
            if (Signature != LastSignature)
            {
                LastSignature = Signature;
                LastProgress = Now;
            }
            const bool bStable = Run->GetPhase() != ERunPhase::Preparing && (Run->GetPhase() != ERunPhase::Combat || (Round && Round->GetView().Phase == ECombatRoundPhase::Planning && !Controller->IsRoundRequestPending()));
            if (bStable && !VerifySavedBoundary(Run, Signature)) return End();
            int32 ReviewCombatLimit = 0;
            FParse::Value(FCommandLine::Get(), TEXT("ProjectAReviewCombatLimit="), ReviewCombatLimit);
            if (ReviewCombatLimit > 0 && ReviewCombatLimit <= 20 && bRestartVerified
                && Run->GetCompletedNodes().Num() >= ReviewCombatLimit && Run->GetPhase() == ERunPhase::Result && Run->CanContinueAfterRewards())
            {
                Outcome = TEXT("ObservedBoundedReview");
                bBoundedReviewObserved = true;
                Event(Run, Outcome);
                if (!Capture(World, Outcome)) return End();
                return End();
            }
            if (Run->GetPhase() == ERunPhase::Defeat || Run->GetPhase() == ERunPhase::Complete)
            {
                if (TerminalStarted == 0.0)
                {
                    TerminalStarted = Now;
                    return false;
                }
                if (Now - TerminalStarted < 0.75) return false;
                const FRunTargetState& Target = Run->GetTargetRunState();
                const int32 Completed = Run->GetCompletedNodes().Num();
                const bool bComplete = Run->GetPhase() == ERunPhase::Complete;
                const bool bWon = Completed == Run->GetNodes().Num()
                    && Target.CompletedEncounterChoices.Num() == Completed
                    && Target.GetPvpWins(Completed) == FRunTargetState::PvpWinGoal;
                const bool bLost = Run->GetLastResult() == ECombatResult::Defeat
                    && !Target.CanRevive()
                    && !Run->CanContinueAfterRewards();
                if (!Check(bComplete ? bWon : bLost, TEXT("The Run ends either with ten PvP wins or with its last life lost."))) return End();
                Outcome = bComplete ? TEXT("CompletedRun") : TEXT("ObservedNaturalDefeat");
                Event(Run, Outcome);
                if (!Capture(World, Outcome)) return End();
                bTerminalObserved = true;
                if (!bComplete) Test->AddInfo(TEXT("The party lost its last life in actual combat. This observes a natural outcome and does not approve balance."));
                return End();
            }
            if (Run->GetPhase() == ERunPhase::EncounterChoice) return VisitTown(Run);
            if (Run->GetPhase() == ERunPhase::Shop) return VisitShop(Run);
            if (Run->GetPhase() == ERunPhase::Map)
            {
                if (!ScreenSettled(Screen<URunMapWidget>(World), TEXT("Map"), Run)) return false;
                const FRunNodeDefinition* Next = Run->GetNodes().FindByPredicate([Run](const FRunNodeDefinition& Node) { return Run->CanStartNode(Node.NodeId); });
                if (!Check(Next != nullptr, TEXT("An unfinished normal route exposes an eligible authored next combat."))) return End();
                const int32 CombatIndex = Run->GetCompletedNodes().Num();
                const bool bPvp = CombatIndex % 2 != 0;
                if (bPvp && !Check(Run->GetTargetRunState().FindPvpOpponent(CombatIndex) != nullptr, TEXT("Departing for a Snapshot battle matches its opponent."))) return End();
                if (CombatIndex < 2 && !Capture(World, bPvp ? TEXT("SnapshotPreview") : TEXT("QuestBoard"))) return End();
                Event(Run, TEXT("request_start_node"), Next->NodeId.ToString());
                Controller->RequestStartNode(Next->NodeId, bPvp ? FGameplayTag() : RunPveDifficulty::GetMediumTag());
                return Check(Run->GetPhase() == ERunPhase::Preparing || Run->GetPhase() == ERunPhase::Combat, TEXT("The chosen battle starts preparing.")) ? false : End();
            }
            if (Run->GetPhase() == ERunPhase::Result) return ClaimAndContinue(Run);
            if (Run->GetPhase() == ERunPhase::Combat && Round && !Round->GetView().Units.IsEmpty()) return ObserveCombat(World, Run, Round);
            return false;
        }

    private:
        bool Check(bool bCondition, const FString& Message)
        {
            bPassed = Test->TestTrue(*Message, bCondition) && bPassed;
            return bCondition;
        }

        bool AnyPIE() const
        {
            for (const FWorldContext& Context : GEngine->GetWorldContexts()) if (Context.WorldType == EWorldType::PIE) return true;
            return false;
        }

        bool StartPIE(bool bContinue)
        {
            Settings.Reset(DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetPlayNumberOfClients(1);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            Settings->NewWindowWidth = 1280;
            Settings->NewWindowHeight = 720;
            Settings->SetClientWindowSize(FIntPoint(1280, 720));
            if (!TodoReviewWindowPlacement::Configure(Test, Settings.Get())) return End();
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu");
            GEditor->RequestPlaySession(Params);
            Stage = bContinue ? 6 : 1;
            LastProgress = FPlatformTime::Seconds();
            return false;
        }

        bool VerifyIdentity(URunStateSubsystem* Run)
        {
            if (!Check(FRunIdentityData::StaticStruct()->CompareScriptStruct(&OriginalIdentity, &Run->GetRunIdentity(), 0), TEXT("Normal progression preserves the original Run and participant identity."))) return false;
            for (const FRunPartyMember& Original : OriginalParty)
            {
                if (!Original.bCreated) continue;
                const FRunPartyMember* Current = Run->GetPartyMembers().FindByPredicate([&Original](const FRunPartyMember& Member) { return Member.CharacterId == Original.CharacterId; });
                if (!Check(Current && Current->OwnerAccountId == Original.OwnerAccountId && Current->SlotIndex == Original.SlotIndex && Current->ClassId == Original.ClassId && Current->bPlayerControlled == Original.bPlayerControlled, TEXT("Every original character keeps its class, owner, slot and direct/companion assignment."))) return false;
            }
            return Check(Run->GetSaveError().IsEmpty(), TEXT("Normal public requests have no unresolved checkpoint write error: ") + Run->GetSaveError().ToString());
        }

        bool SameSavedBoundary(const URunSaveGame& Saved, URunStateSubsystem* Run)
        {
            if (Saved.Phase != Run->GetPhase() || Saved.Result != Run->GetLastResult() || Saved.CurrentNode != Run->GetCurrentNodeId() || Saved.CurrentEncounter != Run->GetCurrentEncounterId() || Saved.CompletedNodes != Run->GetCompletedNodes() || Saved.Party.Num() != Run->GetPartyMembers().Num() || Saved.WeaponSkillAcquisitionVersion != (Run->UsesWeaponSkills() ? 1 : 0)) return false;
            if (!FRunWeaponSkillRulesState::StaticStruct()->CompareScriptStruct(&Saved.WeaponSkillRules, &Run->GetWeaponSkillRules(), 0) || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&Saved.Identity, &Run->GetRunIdentity(), 0) || !FRunTargetState::StaticStruct()->CompareScriptStruct(&Saved.TargetRun, &Run->GetTargetRunState(), 0) || !FRunEncounterProgress::StaticStruct()->CompareScriptStruct(&Saved.EncounterProgress, &Run->GetEncounterProgress(), 0) || !FRunGoldRewardState::StaticStruct()->CompareScriptStruct(&Saved.GoldRewardState, &Run->GetGoldRewardState(), 0) || !FRunSkillShopState::StaticStruct()->CompareScriptStruct(&Saved.SkillShopState, &Run->GetSkillShopState(), 0) || !FRunItemShopState::StaticStruct()->CompareScriptStruct(&Saved.ItemShopState, &Run->GetItemShopState(), 0)) return false;
            for (int32 Index = 0; Index < Saved.Party.Num(); ++Index) if (!FRunPartyMember::StaticStruct()->CompareScriptStruct(&Saved.Party[Index], &Run->GetPartyMembers()[Index], 0)) return false;
            return true;
        }

        bool VerifySavedBoundary(URunStateSubsystem* Run, const FString& Signature)
        {
            if (VerifiedBoundaries.Contains(Signature)) return true;
            FText Error;
            TStrongObjectPtr<URunSaveGame> Saved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Check(Saved.IsValid() && SameSavedBoundary(*Saved.Get(), Run), TEXT("The isolated on-disk checkpoint deserializes to the exact published stable normal-Run boundary: ") + Error.ToString())) return false;
            if (Run->GetPhase() == ERunPhase::Combat && !Check(FCombatCheckpointData::StaticStruct()->CompareScriptStruct(&Saved->CombatCheckpoint, &Run->GetCombatCheckpoint(), 0), TEXT("The stable normal planning save preserves its complete authoritative combat checkpoint."))) return false;
            // Keep raw disposable boundaries for an independent process to exercise actual menu Continue later.
            // 나중에 독립 프로세스에서 실제 메뉴 이어하기를 검수하도록 일회성 저장 경계의 원본 바이트를 보존합니다.
            TArray<uint8> SavedBytes;
            const FString BoundaryPath = Output / (Run->GetPhase() == ERunPhase::Combat ? TEXT("CombatBoundary.sav") : TEXT("JourneyBoundary.sav"));
            if (!Check(UGameplayStatics::SaveGameToMemory(Saved.Get(), SavedBytes) && FFileHelper::SaveArrayToFile(SavedBytes, *BoundaryPath), TEXT("The disposable saved boundary is available for cross-process Continue review."))) return false;
            VerifiedBoundaries.Add(Signature);
            ++SavedBoundaryReads;
            Event(Run, TEXT("saved_boundary_deserialized"));
            return true;
        }

        const FRunPartyMember* DirectMember(URunStateSubsystem* Run) const
        {
            return Run->GetPartyMembers().FindByPredicate([](const FRunPartyMember& Member) { return Member.bCreated && Member.bPlayerControlled; });
        }

        // Route Slate drag and drop through the live row widgets without moving the desktop pointer.
        // 실제 행 위젯에 Slate 드래그와 놓기 이벤트를 보내며 사용자 마우스는 움직이지 않습니다.
        bool DragSkill(UWidget* Source, UWidget* Target)
        {
            if (!Visible(Source) || !Visible(Target)) return false;
            const FVector2D Center(0.5, 0.5);
            const FVector2D From = Source->GetCachedGeometry().GetAbsolutePositionAtCoordinates(Center);
            const FVector2D To = Target->GetCachedGeometry().GetAbsolutePositionAtCoordinates(Center);
            const TSet<FKey> Held = {EKeys::LeftMouseButton};
            const TSet<FKey> Released;
            const FPointerEvent Press(0, From, From, Held, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
            const FPointerEvent Release(0, To, From, Released, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
            const TSharedRef<SWidget> SlateSource = Source->TakeWidget();
            if (!SlateSource->OnMouseButtonDown(Source->GetCachedGeometry(), Press).IsEventHandled()) return false;
            const TSharedPtr<FDragDropOperation> Drag = SlateSource->OnDragDetected(Source->GetCachedGeometry(), Press).GetDragDropContent();
            if (!Drag.IsValid()) return false;
            const FReply Drop = Target->TakeWidget()->OnDrop(Target->GetCachedGeometry(), FDragDropEvent(Release, Drag));
            Drag->OnDrop(Drop.IsEventHandled(), Release);
            return Drop.IsEventHandled();
        }

        // Stow the starter staff through the normal request, then equip that exact copy using each bag shortcut.
        // 일반 해제 요청으로 시작 지팡이를 가방에 넣고 두 가지 입력으로 같은 사본을 장착합니다.
        bool ReviewQuickEquip(UWorld* World, URunStateSubsystem* Run, UInventoryWidget* Inventory, double Now)
        {
            const FRunPartyMember* Member = DirectMember(Run);
            if (!Check(Member != nullptr, TEXT("The owner is present."))) return End();
            const int32 Revision = Member->Equipment.Revision;
            const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
            const bool bStow = EquipStep == 0 || EquipStep == 2;
            if (bStow)
            {
                StaffIndex = RunEquipmentRules::FindItemIndexAtSlot(*Member, Main);
                if (!Check(StaffIndex != INDEX_NONE, TEXT("The staff is equipped before stowing."))) return End();
                FRunEquipmentCommand Command;
                Command.CharacterId = Member->CharacterId;
                Command.ItemIndex = StaffIndex;
                Command.ExpectedRevision = Revision;
                Controller->RequestChangeEquipment(Command);
            }
            else if (EquipStep == 1 || EquipStep == 3)
            {
                UUserWidget* Panel = Cast<UCharacterInventoryPanel>(Inventory->GetWidgetFromName(TEXT("InventoryPanel")));
                UPanelWidget* List = Panel ? Cast<UPanelWidget>(Panel->GetWidgetFromName(TEXT("InventoryItems"))) : nullptr;
                UWidget* Row = List ? List->GetChildAt(0) : nullptr;
                if (!Check(Visible(Row) && List->GetChildrenCount() == 1, TEXT("The staff has a visible bag row."))) return End();
                const FGeometry Geometry = Row->GetCachedGeometry();
                const FVector2D Point = Geometry.GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5));
                const FKey Key = EquipStep == 1 ? EKeys::LeftMouseButton : EKeys::RightMouseButton;
                const TSet<FKey> Held = {Key};
                const FPointerEvent Press(0, Point, Point, Held, Key, 0.f, FModifierKeysState());
                const TSharedRef<SWidget> SlateRow = Row->TakeWidget();
                if (!Check(SlateRow->OnMouseButtonDown(Geometry, Press).IsEventHandled(), TEXT("The bag row handles a mouse press."))) return End();
                if (!Check(DirectMember(Run)->Equipment.Revision == Revision, TEXT("A single click preserves the equipment."))) return End();
                if (EquipStep == 1 && !Check(SlateRow->OnMouseButtonDoubleClick(Geometry, Press).IsEventHandled(), TEXT("The bag row handles a double click."))) return End();
            }
            else
            {
                TArray<UUserWidget*> Menus;
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Menus, UInventoryItemMenu::StaticClass(), false);
                UUserWidget** Menu = Menus.FindByPredicate([this](UUserWidget* Widget) { return Widget->GetOwningPlayer() == Controller.Get() && Widget->IsVisible(); });
                UButton* Equip = Menu ? Cast<UButton>((*Menu)->GetWidgetFromName(TEXT("MenuEquip"))) : nullptr;
                if (!Check(Visible(Equip) && Equip->GetIsEnabled(), TEXT("The context menu exposes the enabled equip button."))) return End();
                if (!Capture(World, TEXT("QuickEquipMenu"))) return End();
                Equip->OnClicked.Broadcast();
            }
            if (EquipStep != 3)
            {
                Member = DirectMember(Run);
                const bool bUpdated = Member && Member->Equipment.Revision == Revision + 1
                    && RunEquipmentRules::FindItemIndexAtSlot(*Member, Main) == (bStow ? INDEX_NONE : StaffIndex);
                if (!Check(bUpdated, TEXT("One equipment action moves exactly the selected copy."))) return End();
                const FString Action = FString::Printf(TEXT("EquipStep%d"), EquipStep);
                if (!VerifySavedBoundary(Run, Action)) return End();
                Event(Run, TEXT("quick_equip_saved"), Action);
            }
            LastProgress = Now;
            if (++EquipStep < 5) return false;
            Outcome = TEXT("QuickEquip");
            bBoundedReviewObserved = true;
            Event(Run, Outcome);
            return End();
        }

        // Drive the inventory shortcut handler and the visible buttons, allowing CommonUI to refresh between actions.
        // 인벤토리 단축키 처리와 표시된 버튼을 사용하고 각 동작 사이에 CommonUI 갱신을 기다립니다.
        bool ReviewInventory(UWorld* World, URunStateSubsystem* Run, double Now)
        {
            if (NextInventoryRequest == 0.0)
            {
                LastProgress = Now;
                NextInventoryRequest = Now + 0.4;
            }
            if (Now - LastProgress < 0.4) return false;
            if (!Check(Run->GetEncounterProgress().TownTag == RunTownLayout::GetBasicTownTag(), TEXT("The new party is in Golden Wheatfield."))) return End();
            UInventoryWidget* Inventory = Screen<UInventoryWidget>(World);
            if (!Inventory
                && SkillStep == 0
                && EquipStep == 0
                && Now - LastProgress < 60.0)
            {
                if (Now >= NextInventoryRequest)
                {
                    Controller->RequestToggleInventory();
                    NextInventoryRequest = Now + 1.0;
                }
                return false;
            }
            if (!Check(Inventory != nullptr, TEXT("The inventory shortcut opens its actual CommonUI screen."))) return End();
            if (bQuickEquipOnly) return ReviewQuickEquip(World, Run, Inventory, Now);
            UPanelWidget* Rows = Cast<UPanelWidget>(Inventory->GetWidgetFromName(TEXT("InventorySkills")));
            if (SkillStep > 0 && !Check(Visible(Rows) && Rows->GetChildrenCount() >= 2, TEXT("The skills tab displays the starting staff skills."))) return End();
            if (SkillStep == 5 && !Capture(World, TEXT("SkillPriority"))) return End();
            static const FName Actions[] =
            {
                TEXT("Button_SkillsTab"), TEXT("Button_SkillPriority"), TEXT("Button_SkillDown"), TEXT("Button_SkillUp"), TEXT("Button_SkillCycle"), TEXT("Button_SkillAuto"), TEXT("DragFirstSkill")
            };
            const FString ActionName = Actions[SkillStep].ToString();
            const bool bMove = SkillStep == 2 || SkillStep == 3;
            const bool bDrag = SkillStep == 6;
            const FRunPartyMember* Member = DirectMember(Run);
            if (!Check(Member != nullptr, TEXT("The directly controlled character owns the skill order."))) return End();
            const int32 Revision = Member->Equipment.Revision;
            TArray<FName> Expected = Member->SkillPriority.Order;
            if (bMove || bDrag)
            {
                if (!Check(Expected.Num() >= 2, TEXT("Both visible skills have saved positions."))) return End();
                Expected.Swap(0, 1);
            }
            if (bDrag)
            {
                if (!Check(DragSkill(Rows->GetChildAt(0), Rows->GetChildAt(1)), TEXT("The starting skill rows support a real Slate drag and drop."))) return End();
            }
            else
            {
                UUserWidget* Owner = bMove ? Cast<UUserWidget>(Rows->GetChildAt(SkillStep - 2)) : Inventory;
                UButton* Button = Owner ? Cast<UButton>(Owner->GetWidgetFromName(Actions[SkillStep])) : nullptr;
                if (!Check(Visible(Button) && Button->GetIsEnabled(), TEXT("Visible, enabled inventory button: ") + ActionName)) return End();
                Button->OnClicked.Broadcast();
            }
            if (SkillStep > 0)
            {
                Member = DirectMember(Run);
                const ERunSkillMode Mode = SkillStep == 5 ? ERunSkillMode::Auto : SkillStep == 4 ? ERunSkillMode::Cycle : ERunSkillMode::Priority;
                const bool bUpdated = Member && Member->Equipment.Revision == Revision + 1
                    && Member->SkillPriority.Mode == Mode
                    && Member->SkillPriority.Order.Num() == Rows->GetChildrenCount()
                    && (SkillStep == 1 || Member->SkillPriority.Order == Expected);
                if (!Check(bUpdated, TEXT("Skill mode, order and revision match the inventory action: ") + ActionName)) return End();
                if (!VerifySavedBoundary(Run, ActionName)) return End();
                Event(Run, TEXT("skill_priority_saved"), ActionName);
            }
            LastProgress = Now;
            if (++SkillStep < static_cast<int32>(UE_ARRAY_COUNT(Actions))) return false;
            Outcome = TEXT("SkillPriority");
            bBoundedReviewObserved = true;
            Event(Run, Outcome);
            return End();
        }

        // Give a newly shown screen a moment to paint before capturing or using it.
        // 새로 표시한 화면은 그려질 시간을 준 뒤 촬영하거나 이용합니다.
        bool ScreenSettled(UUserWidget* Widget, const TCHAR* Name, URunStateSubsystem* Run)
        {
            if (!RunEncounterPIE::PresentationReady(Controller.Get(), Widget)) return false;
            const FString Key = FString::Printf(TEXT("%s:%d"), Name, Run->GetCompletedNodes().Num());
            if (SettledScreen != Key)
            {
                SettledScreen = Key;
                SettledAt = FPlatformTime::Seconds() + 1.0;
            }
            return FPlatformTime::Seconds() >= SettledAt;
        }

        // A tier keeps one town before and after its quest; a new tier moves on. Every arrival after a battle heals the whole party.
        // 한 구간은 퀘스트 전후에 같은 마을을 쓰고 새 구간은 다른 마을로 갑니다. 전투 뒤 도착할 때마다 전원이 완전히 회복합니다.
        bool CheckTownArrival(URunStateSubsystem* Run)
        {
            const FRunEncounterProgress& Progress = Run->GetEncounterProgress();
            const int32 Completed = Run->GetCompletedNodes().Num();
            const int32 Tier = Completed / 2;
            if (!Check(Progress.IsTownVisit() && Progress.AfterCompletedNodeCount == Completed && Progress.Offers.Num() == RunTownLayout::SlotCount, TEXT("A normal Run stands in a town with every building slot."))) return false;
            if (!Check(Run->IsPveQuestAvailable() == (Completed % 2 == 0), TEXT("The guild offers a quest only before its battle."))) return false;
            if (Completed == 0 && !Check(Progress.TownTag == RunTownLayout::GetBasicTownTag(), TEXT("The first town is Golden Wheatfield."))) return false;
            const FName* Previous = TierTowns.Find(Tier);
            if (Completed % 2 != 0)
            {
                if (!Check(Previous && *Previous == Progress.TownId, TEXT("The party returns to the same town after its quest."))) return false;
            }
            else
            {
                // Only the extra tiers may repeat a town.
                // 추가 구간에서만 마을이 다시 나올 수 있습니다.
                if (Tier < FRunTargetState::PvpWinGoal && !Check(!TierTowns.FindKey(Progress.TownId), TEXT("Each tier visits a new town."))) return false;
                TierTowns.Add(Tier, Progress.TownId);
            }
            for (const FRunPartyMember& Member : Run->GetPartyMembers())
            {
                FProfessionDefinition Profession;
                FText Error;
                if (Member.bCreated && !Check(Run->ResolveMemberProfession(Member, Profession, Error) && FMath::IsNearlyEqual(Member.CurrentHP, Profession.MaxHP), TEXT("Every character arrives in town at full HP: ") + Error.ToString())) return false;
            }
            Event(Run, TEXT("town_arrival_verified"), Progress.TownId.ToString());
            return Capture(Controller->GetWorld(), FString::Printf(TEXT("Town_%02d_%s"), Completed, *Progress.TownId.ToString()));
        }

        // Browse the shops, then take the quest before a PvE or leave through the gate before a Snapshot battle.
        // 상점을 둘러본 뒤 PvE 앞에서는 퀘스트를 받고 Snapshot 전투 앞에서는 성문으로 출발합니다.
        bool VisitTown(URunStateSubsystem* Run)
        {
            if (!ScreenSettled(Screen<URunEncounterWidget>(Controller->GetWorld()), TEXT("Town"), Run)) return false;
            const int32 Completed = Run->GetCompletedNodes().Num();
            if (!TownArrivals.Contains(Completed))
            {
                if (!CheckTownArrival(Run)) return End();
                TownArrivals.Add(Completed);
            }
            const TArray<FRunEncounterOffer> Offers = Run->GetEncounterProgress().Offers;
            for (int32 Index = 0; Index < Offers.Num(); ++Index)
            {
                // The first town checks every shop; later arrivals only need the weapon shop in slot zero.
                // 첫 마을에서는 모든 상점을 확인하고 이후 도착에서는 0번 칸의 무기 상점만 들릅니다.
                const FName ShopId = Offers[Index].EncounterId;
                const FString Key = FString::Printf(TEXT("%d:%s"), Completed, *ShopId.ToString());
                if (!Offers[Index].IsItemShop() || (Completed > 0 && Index > 0) || VisitedShops.Contains(Key)) continue;
                VisitedShops.Add(Key);
                Event(Run, TEXT("request_enter_shop"), ShopId.ToString());
                Controller->RequestSelectRunEncounter(ShopId);
                return Check(Run->GetPhase() == ERunPhase::Shop && Run->GetEncounterProgress().SelectedEncounterId == ShopId, TEXT("The town building opens its shop: ") + ShopId.ToString()) ? false : End();
            }
            const bool bQuest = Run->IsPveQuestAvailable();
            Event(Run, bQuest ? TEXT("request_open_quest_board") : TEXT("request_town_departure"));
            if (bQuest) Controller->RequestLeaveRunEncounter();
            else Controller->RequestTownDeparture();
            return Check(Run->GetPhase() == ERunPhase::Map && Run->GetCompletedNodes().Num() == Completed, TEXT("Leaving town opens the next battle without skipping one.")) ? false : End();
        }

        static bool Visible(UWidget* Widget)
        {
            for (UWidget* Current = Widget; Current; Current = Current->GetParent()) if (!Current->IsVisible()) return false;
            return Widget != nullptr;
        }

        bool VisitShop(URunStateSubsystem* Run)
        {
            if (Controller->IsShopPurchasePending() || Controller->IsEquipmentChangePending()) return false;
            const FRunPartyMember* Member = DirectMember(Run);
            const FRunEncounterOffer* Encounter = Run->GetEncounterProgress().FindSelectedOffer();
            if (!Check(Member && Encounter && Encounter->IsItemShop(), TEXT("The entered building is the selected equipment shop."))) return End();
            if (!RunEncounterPIE::PresentationReady(Controller.Get(), Screen<URunEncounterWidget>(Controller->GetWorld()))) return false;
            if (!PendingPurchase.IsNone())
            {
                const FRunItemShopOffer* Bought = Run->GetItemShopState().Offers.FindByPredicate([this](const FRunItemShopOffer& Offer) { return Offer.OfferId == PendingPurchase; });
                if (!Check(Bought && Bought->bSold, TEXT("The requested purchase marks its offer sold: ") + Controller->GetShopPurchaseMessage().ToString())) return End();
                PendingPurchase = NAME_None;
            }
            const FName ShopId = Encounter->EncounterId;
            if (!ObservedStages.Contains(ShopId))
            {
                if (!Check(!Run->GetItemShopState().Offers.IsEmpty(), TEXT("The shop displays stock: ") + ShopId.ToString())) return End();
                if (!Capture(Controller->GetWorld(), TEXT("Shop_") + ShopId.ToString())) return End();
                ObservedStages.Add(ShopId);
            }
            if (Member->CurrentHP > 0.f && ImproveEquipment(Run, *Member, FString::Printf(TEXT("%d:%s"), Run->GetCompletedNodes().Num(), *ShopId.ToString()))) return false;
            Event(Run, TEXT("request_leave_shop"), ShopId.ToString());
            Controller->RequestLeaveRunEncounter();
            return Check(Run->GetPhase() == ERunPhase::EncounterChoice, TEXT("Leaving a shop returns to the town overview.")) ? false : End();
        }

        bool ClaimAndContinue(URunStateSubsystem* Run)
        {
            if (!Check(Run->GetLastResult() == ECombatResult::Victory, TEXT("Only an actual victory offers normal Run continuation."))) return End();
            if (!bRestartRequested)
            {
                FText Error;
                RestartSave.Reset(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
                if (!Check(RestartSave.IsValid() && SameSavedBoundary(*RestartSave.Get(), Run), TEXT("The first real victory is durable before actual menu Continue: ") + Error.ToString())) return End();
                if (!Capture(Controller->GetWorld(), TEXT("BeforeActualContinue"))) return End();
                Event(Run, TEXT("request_real_menu_restart"));
                bRestartRequested = true;
                RetainViewport(Controller->GetWorld());
                GEditor->RequestEndPlayMap();
                Stage = 5;
                LastProgress = FPlatformTime::Seconds();
                return false;
            }
            if (Controller->IsRewardSelectionPending()) return false;
            const FRunGoldRewardState& Reward = Run->GetGoldRewardState();
            for (const FGuid& CharacterId : Run->GetGoldRewardRecipientIds())
            {
                if (Reward.Claims.ContainsByPredicate([CharacterId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == CharacterId; })) continue;
                int32 Choice = 0;
                if (Reward.HasItemChoices())
                {
                    if (!Check(Reward.HasValidChoiceCount() && Reward.GoldChoices.IsEmpty() && (Reward.IsPlunder() ? Reward.BonusGold == 0 : Reward.BonusGold > 0), TEXT("일반 Run은 전리품과 골드 또는 약탈 후보를 제시한다."))) return End();
                    for (int32 Index = 1; Index < Reward.ItemChoices.Num(); ++Index) if (SkillUtility(Reward.ItemChoices[Index].GrantedSkills, Run->GetWeaponSkillRules()) > SkillUtility(Reward.ItemChoices[Choice].GrantedSkills, Run->GetWeaponSkillRules())) Choice = Index;
                    Event(Run, TEXT("request_offered_item_reward"), Reward.ItemChoices[Choice].DisplayName.ToString());
                }
                else
                {
                    if (!Check(!Reward.GoldChoices.IsEmpty(), TEXT("A legacy pending human reward has actual authored choices."))) return End();
                    for (int32 Index = 1; Index < Reward.GoldChoices.Num(); ++Index) if (Reward.GoldChoices[Index] > Reward.GoldChoices[Choice]) Choice = Index;
                    Event(Run, TEXT("request_offered_gold_reward"), FString::FromInt(Reward.GoldChoices[Choice]));
                }
                Controller->RequestSelectGoldReward(CharacterId, Run->GetCurrentNodeId(), Choice);
                LastProgress = FPlatformTime::Seconds();
                return false;
            }
            if (!Check(Run->CanContinueAfterRewards(), TEXT("The actual victory can continue after its required public reward claims."))) return End();
            if (Run->GetTargetRunState().IsChoosingTown())
            {
                const FGameplayTag Town = Run->GetTargetRunState().Destinations.Last().Candidates[0];
                Event(Run, TEXT("request_town_choice"), Town.ToString());
                Controller->RequestTownChoice(Town);
                return false;
            }
            Event(Run, TEXT("request_continue_run"));
            Controller->RequestContinueRun();
            return false;
        }

        // Evaluate copies with the frozen combat rules; production requests validate and save every change.
        // 고정 전투 규칙으로 사본을 평가하며 실제 변경은 기존 요청의 검증과 저장을 거칩니다.
        static float SkillUtility(const TArray<FSoftObjectPath>& Paths, const FRunWeaponSkillRulesState& Rules)
        {
            float Damage = 0.f;
            float Healing = 0.f;
            float Shield = 0.f;
            for (const FSoftObjectPath& Path : Paths)
            {
                FCombatRoundSkill Skill;
                FText Error;
                if (!RunWeaponSkillRules::ResolveSkill(Path, Rules, Skill, Error)) continue;
                const FGameplayTagContainer Tags = EffectiveTags(Skill);
                float Power = Skill.Power / FMath::Max(1, Skill.MPCost);
                if (CombatRoundRules::UsesChain(Skill)) for (int32 Jump = 1; Jump < Skill.Chain.MaxTargets; ++Jump) Power += Skill.Power * FMath::Pow(Skill.Chain.DamageMultiplierPerJump, static_cast<float>(Jump)) / FMath::Max(1, Skill.MPCost);
                if (Tags.HasTag(ProjectACombatTags::Skill_Effect_Damage)) Damage = FMath::Max(Damage, Power);
                if (Tags.HasTag(ProjectACombatTags::Skill_Effect_Heal)) Healing = FMath::Max(Healing, Power);
                if (Tags.HasTag(ProjectACombatTags::Skill_Effect_Shield)) Shield = FMath::Max(Shield, Power);
            }
            return Damage + Healing * 0.8f + Shield * 0.3f;
        }

        bool ImproveEquipment(URunStateSubsystem* Run, const FRunPartyMember& Member, const FString& VisitKey)
        {
            const float CurrentUtility = SkillUtility(Member.Skills, Run->GetWeaponSkillRules());
            float BestUtility = CurrentUtility;
            FRunEquipmentCommand Best;
            Best.CharacterId = Member.CharacterId;
            Best.ExpectedRevision = Member.Equipment.Revision;
            for (int32 Index = 0; Index < Member.Items.Num(); ++Index)
            {
                for (int32 SlotIndex = 0; SlotIndex < 2; ++SlotIndex)
                {
                    FRunEquipmentCommand Command = Best;
                    Command.ItemIndex = Index;
                    Command.TargetSlot = URunEquipmentCatalog::GetWeaponSlot(SlotIndex);
                    FRunPartyMember Candidate = Member;
                    FText Error;
                    if (!RunEquipmentRules::Apply(Candidate, Command, Error)) continue;
                    const float Utility = SkillUtility(Candidate.Skills, Run->GetWeaponSkillRules());
                    if (Utility <= BestUtility + KINDA_SMALL_NUMBER) continue;
                    BestUtility = Utility;
                    Best = Command;
                }
            }
            if (Best.ItemIndex != INDEX_NONE)
            {
                Event(Run, TEXT("request_owned_equipment_upgrade"), FString::FromInt(Best.ItemIndex));
                Controller->RequestChangeEquipment(Best);
                ++EquipmentRequests;
                return true;
            }
            if (!Run->GetEncounterProgress().IsItemShop()) return false;
            const FRunItemShopOffer* Purchase = nullptr;
            const FGameplayTag Town = Run->GetItemShopState().ActiveTownTag;
            for (const FRunItemShopOffer& Offer : Run->GetItemShopState().Offers)
            {
                if (Offer.bSold || !RunTownShops::CanPay(Member, RunTownShops::GetCost(Town, RunTownShops::Price(Offer.Item, Town))) || AttemptedPurchases.Contains(VisitKey + TEXT(":") + Offer.OfferId.ToString())) continue;
                for (int32 SlotIndex = 0; SlotIndex < 2; ++SlotIndex)
                {
                    FRunPartyMember Candidate = Member;
                    FRunEquipmentCommand Command;
                    Command.CharacterId = Member.CharacterId;
                    Command.ExpectedRevision = Member.Equipment.Revision;
                    Command.ItemIndex = Candidate.Items.Add(Offer.Item);
                    Command.TargetSlot = URunEquipmentCatalog::GetWeaponSlot(SlotIndex);
                    FText Error;
                    if (!RunEquipmentRules::Apply(Candidate, Command, Error)) continue;
                    const float Utility = SkillUtility(Candidate.Skills, Run->GetWeaponSkillRules());
                    if (Utility <= BestUtility + KINDA_SMALL_NUMBER) continue;
                    BestUtility = Utility;
                    Purchase = &Offer;
                }
            }
            if (!Purchase) return false;
            PendingPurchase = Purchase->OfferId;
            AttemptedPurchases.Add(VisitKey + TEXT(":") + Purchase->OfferId.ToString());
            Event(Run, TEXT("request_offered_item_purchase"), Purchase->OfferId.ToString());
            Controller->RequestPurchaseShopOffer(Member.CharacterId, Purchase->OfferId, Run->GetItemShopState().Revision);
            ++ItemPurchaseRequests;
            return true;
        }

        static FGameplayTagContainer EffectiveTags(const FCombatRoundSkill& Skill)
        {
            FGameplayTagContainer Tags = Skill.EffectTags;
            // Resolve the executor's native fallback before reading tags, without changing the skill.
            // 스킬을 바꾸지 않고 실행기가 사용하는 native 대체 효과를 해석한 뒤 태그를 읽습니다.
            const UGameplayEffect* Effect = Skill.EffectClass.GetDefaultObject();
            if (!Effect) Effect = Tags.HasTag(ProjectACombatTags::Skill_Effect_Heal) ? GetDefault<UGE_Heal>() : Tags.HasTag(ProjectACombatTags::Skill_Effect_Shield) ? static_cast<const UGameplayEffect*>(GetDefault<UGE_Shield>()) : GetDefault<UGE_Damage>();
            if (Effect) Tags.AppendTags(Effect->GetAssetTags());
            return Tags;
        }

        // Compare restored actors as well as serialized data before any new plan can spend MP or stock.
        // 새 계획이 AP나 재고를 사용하기 전에 직렬화 데이터와 복구된 액터를 함께 대조합니다.
        bool VerifyLivePlanningBoundary(const FCombatCheckpointData& Checkpoint, ACombatRoundCoordinator* Round)
        {
            const FCombatRoundView& View = Round->GetView();
            ACombatManager* Manager = Cast<ACombatManager>(UGameplayStatics::GetActorOfClass(Controller->GetWorld(), ACombatManager::StaticClass()));
            if (!Check(Manager && View.Phase == ECombatRoundPhase::Planning && View.RoundNumber == Checkpoint.RoundNumber && View.PlanRevision == Checkpoint.PlanRevision && View.Units.Num() == Checkpoint.Units.Num(), TEXT("The live planning session retains the saved round, plan revision and complete unit roster."))) return false;
            for (const FCombatCheckpointUnit& Saved : Checkpoint.Units)
            {
                const FCombatRoundUnitView* Entry = View.Units.FindByPredicate([&Saved](const FCombatRoundUnitView& Candidate) { return Candidate.UnitId == Saved.RoundUnitId; });
                const FCombatCheckpointRoundPlan* Plan = Checkpoint.RoundPlans.FindByPredicate([&Saved](const FCombatCheckpointRoundPlan& Candidate) { return Candidate.UnitId == Saved.RoundUnitId; });
                AUnitBase* Unit = Entry ? Entry->Unit.Get() : nullptr;
                const UAS_Unit* Attributes = Unit ? Unit->GetAttributeSet() : nullptr;
                if (!Check(Unit && Attributes && Plan && FSoftObjectPath(Unit->GetClass()) == Saved.UnitClass && Unit->GetTeam() == Saved.Team && Unit->IsUnitAlive() == !Saved.bDead && Manager->GetCharacterId(Unit) == Saved.CharacterId && Manager->GetOwnerAccountId(Unit) == Saved.OwnerAccountId, TEXT("Each live checkpoint unit keeps its class, team, identity, owner and natural death state."))) return false;
                const bool bPreservedStats = FMath::IsNearlyEqual(Attributes->GetHP(), Saved.HP)
                    && FMath::IsNearlyEqual(Attributes->GetMaxHP(), Saved.MaxHP)
                    && FMath::IsNearlyEqual(Attributes->GetSpeed(), Saved.Speed)
                    && Attributes->GetShield() == 0.f
                    && Unit->GetCurrentMP() == Saved.MP
                    && Unit->GetMaxMP() == Saved.MaxMP;
                if (!Check(bPreservedStats, TEXT("복원 시 유닛의 HP·속도·MP를 보존하고 소모품 비용을 중복 차감하지 않음"))) return false;
                if (!Check(Unit->Consumables.Num() == Saved.Consumables.Num() && Unit->HealingItemCount == Saved.HealingItemCount && FMath::IsNearlyEqual(Unit->HealingItemAmount, Saved.HealingItemAmount), TEXT("Each live unit retains the complete saved consumable inventory."))) return false;
                for (int32 Index = 0; Index < Saved.Consumables.Num(); ++Index) if (!Check(FRunConsumableStack::StaticStruct()->CompareScriptStruct(&Unit->Consumables[Index], &Saved.Consumables[Index], 0), TEXT("Every restored consumable stack preserves its exact tag, skill and decremented quantity."))) return false;
                if (!Check(Entry->HomeCoord == Saved.GridCoord && (Saved.bHasTile ? Unit->GetCurrentTile() && Unit->GetCurrentTile()->GridCoord == Saved.GridCoord && Unit->GetCurrentTile()->GetOccupyingUnit() == Unit : Unit->GetCurrentTile() == nullptr), TEXT("The saved live grid placement and dead-unit vacancy are preserved."))) return false;
                const bool bExpectedReady = Saved.bDead
                    || Entry->OwnerSlot == 0
                    || Plan->bReady;
                const bool bSameCommand = FCombatRoundCommand::StaticStruct()->CompareScriptStruct(&Entry->Command, &Plan->Command, 0);
                if (!Check(bSameCommand && Entry->bReady == bExpectedReady, TEXT("복원한 명령과 준비 여부가 저장된 상태와 일치함"))) return false;
            }
            return true;
        }

        // Reopen the Run from the menu while an auto battle is running; it must resume from the saved opening boundary.
        // 자동 전투 도중 메뉴에서 다시 이어하며, 저장된 전투 시작 경계에서 재개해야 합니다.
        bool RestartInCombat(URunStateSubsystem* Run, ACombatRoundCoordinator* Round)
        {
            FText Error;
            CombatRestartSave.Reset(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            const bool bDurable = CombatRestartSave.IsValid()
                && CombatRestartSave->Phase == ERunPhase::Combat
                && FCombatCheckpointData::StaticStruct()->CompareScriptStruct(&CombatRestartSave->CombatCheckpoint, &Run->GetCombatCheckpoint(), 0);
            if (!Check(bDurable, TEXT("The opening boundary of a running auto battle is durable before the menu restart: ") + Error.ToString())) return End();
            Event(Run, TEXT("request_combat_menu_restart"));
            RestartCombatId = Round->GetView().CombatId;
            bCombatRestartRequested = bResumingCombat = true;
            VerifiedBoundaries.Reset();
            LastSignature.Reset();
            RetainViewport(Controller->GetWorld());
            GEditor->RequestEndPlayMap();
            Stage = 5;
            LastProgress = FPlatformTime::Seconds();
            return false;
        }

        // Both sides must be on screen before the evidence capture.
        // 증거를 촬영하기 전에 양쪽 진영이 화면에 보여야 합니다.
        static bool BothSidesDrawn(UWorld* World, const FCombatRoundView& View)
        {
            bool bDrawn[2] = {false, false};
            for (const FCombatRoundUnitView& Entry : View.Units)
            {
                if (!IsValid(Entry.Unit) || Entry.Unit->IsHidden()) continue;
                TInlineComponentArray<UMeshComponent*> Meshes(Entry.Unit);
                for (const UMeshComponent* Mesh : Meshes) bDrawn[Entry.bEnemy ? 1 : 0] |= Mesh->IsVisible() && World->GetTimeSeconds() - Mesh->GetLastRenderTimeOnScreen() <= 0.25f;
            }
            return bDrawn[0] && bDrawn[1];
        }

        // Auto battle needs no input, so only observe it: opening stats, one capture and one menu restart.
        // 자동 전투는 입력이 필요 없으므로 시작 능력치·촬영 한 번·메뉴 재시작 한 번만 관측합니다.
        bool ObserveCombat(UWorld* World, URunStateSubsystem* Run, ACombatRoundCoordinator* Round)
        {
            const FCombatRoundView& View = Round->GetView();
            if (View.Phase == ECombatRoundPhase::Planning && !VerifiedCombatStats.Contains(View.CombatId))
            {
                ACombatManager* Manager = Controller->GetCombatManager();
                if (!Check(Manager && Round->IsAutoBattle(), TEXT("A normal Run fights by auto battle."))) return End();
                for (const FCombatRoundUnitView& Entry : View.Units)
                {
                    if (Entry.bEnemy || !Entry.Unit) continue;
                    const FGuid CharacterId = Manager->GetCharacterId(Entry.Unit);
                    const FRunPartyMember* Member = Run->GetPartyMembers().FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
                    FProfessionDefinition Profession;
                    FText Error;
                    const UAS_Unit* Attributes = Entry.Unit->GetAttributeSet();
                    const bool bAuthored = Member && Attributes
                        && Run->ResolveMemberProfession(*Member, Profession, Error)
                        && FMath::IsNearlyEqual(Attributes->GetMaxHP(), Profession.MaxHP)
                        && Entry.Unit->GetMaxMP() == Profession.MaxMP
                        && FMath::IsNearlyEqual(Attributes->GetHP(), Member->CurrentHP);
                    if (!Check(bAuthored, TEXT("Each character starts combat with its grown, equipped HP and MP and its saved health: ") + Error.ToString())) return End();
                }
                VerifiedCombatStats.Add(View.CombatId);
                ++CombatsObserved;
                CombatObservedAt = 0.0;
                Event(Run, TEXT("auto_battle_opened"));
            }
            if (View.Phase != ECombatRoundPhase::Resolving || bCombatRestartRequested) return false;
            const double Now = FPlatformTime::Seconds();
            if (CombatObservedAt == 0.0) CombatObservedAt = Now;
            if (Now - CombatObservedAt < 1.0) return false;
            if (!bCombatCaptured)
            {
                if (!BothSidesDrawn(World, View))
                {
                    if (Now - CombatObservedAt < 15.0) return false;
                    Check(false, TEXT("The first auto battle shows both sides on screen."));
                    return End();
                }
                if (!Capture(World, TEXT("FirstAutoBattle"))) return End();
                bCombatCaptured = true;
            }
            return RestartInCombat(Run, Round);
        }

        void Event(URunStateSubsystem* Run, const FString& Kind, const FString& Detail = FString())
        {
            TSharedRef<FJsonObject> Record = MakeShared<FJsonObject>();
            Record->SetStringField(TEXT("event"), Kind);
            Record->SetStringField(TEXT("detail"), Detail);
            Record->SetNumberField(TEXT("elapsed_seconds"), FPlatformTime::Seconds() - RunStarted);
            Record->SetStringField(TEXT("phase"), UEnum::GetValueAsString(Run->GetPhase()));
            Record->SetStringField(TEXT("node"), Run->GetCurrentNodeId().ToString());
            Record->SetStringField(TEXT("encounter"), Run->GetCurrentEncounterId().ToString());
            CompletedCombats = Run->GetCompletedNodes().Num();
            CompletedChoices = Run->GetTargetRunState().CompletedEncounterChoices.Num();
            LivesRemaining = Run->GetTargetRunState().GetLivesRemaining();
            PvpWins = Run->GetTargetRunState().GetPvpWins(CompletedCombats);
            Record->SetNumberField(TEXT("completed_combats"), CompletedCombats);
            Record->SetNumberField(TEXT("completed_encounter_choices"), CompletedChoices);
            TArray<TSharedPtr<FJsonValue>> Party;
            for (const FRunPartyMember& Member : Run->GetPartyMembers())
            {
                if (!Member.bCreated) continue;
                TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
                Entry->SetStringField(TEXT("character_id"), Member.CharacterId.ToString());
                Entry->SetStringField(TEXT("class"), Member.ClassId.ToString());
                Entry->SetBoolField(TEXT("direct_control"), Member.bPlayerControlled);
                Entry->SetNumberField(TEXT("saved_hp"), Member.CurrentHP);
                Entry->SetNumberField(TEXT("gold"), Member.Gold);
                Entry->SetNumberField(TEXT("skills"), Member.Skills.Num());
                int32 Quantity = 0;
                for (const FRunConsumableStack& Stack : Member.Consumables) Quantity += Stack.Quantity;
                Entry->SetNumberField(TEXT("consumable_quantity"), Quantity);
                Party.Add(MakeShared<FJsonValueObject>(Entry));
            }
            Record->SetArrayField(TEXT("party"), Party);
            if (ACombatRoundCoordinator* Round = Controller.IsValid() ? Controller->GetRoundCoordinator() : nullptr)
            {
                Record->SetNumberField(TEXT("round"), Round->GetView().RoundNumber);
                TArray<TSharedPtr<FJsonValue>> Units;
                for (const FCombatRoundUnitView& Unit : Round->GetView().Units)
                {
                    TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
                    Entry->SetNumberField(TEXT("id"), Unit.UnitId);
                    Entry->SetBoolField(TEXT("enemy"), Unit.bEnemy);
                    Entry->SetNumberField(TEXT("owner_slot"), Unit.OwnerSlot);
                    Entry->SetNumberField(TEXT("hp"), Unit.Unit && Unit.Unit->GetAttributeSet() ? Unit.Unit->GetAttributeSet()->GetHP() : Unit.HP);
                    Entry->SetNumberField(TEXT("max_hp"), Unit.Unit && Unit.Unit->GetAttributeSet() ? Unit.Unit->GetAttributeSet()->GetMaxHP() : 0.f);
                    Entry->SetNumberField(TEXT("ap"), Unit.Unit ? Unit.Unit->GetCurrentMP() : 0);
                    Entry->SetNumberField(TEXT("max_ap"), Unit.Unit ? Unit.Unit->GetMaxMP() : 0);
                    int32 Quantity = 0;
                    if (Unit.Unit) for (const FRunConsumableStack& Stack : Unit.Unit->Consumables) Quantity += Stack.Quantity;
                    Entry->SetNumberField(TEXT("consumable_quantity"), Quantity);
                    Entry->SetStringField(TEXT("status"), Unit.Status.ToString());
                    Entry->SetStringField(TEXT("skill"), Unit.Command.SkillId.ToString());
                    Entry->SetNumberField(TEXT("target"), Unit.Command.TargetUnitId);
                    if (const FCombatRoundSkill* Skill = Round->FindSkill(Unit.Command.SkillId))
                    {
                        Entry->SetNumberField(TEXT("skill_power"), Skill->Power);
                        Entry->SetNumberField(TEXT("skill_mp_cost"), Skill->MPCost);
                        Entry->SetNumberField(TEXT("chain_max_targets"), Skill->Chain.MaxTargets);
                    }
                    Units.Add(MakeShared<FJsonValueObject>(Entry));
                }
                Record->SetArrayField(TEXT("units"), Units);
            }
            Events.Add(MakeShared<FJsonValueObject>(Record));
        }

        bool Capture(UWorld* World, const FString& Name)
        {
            if (!TodoReviewWindowPlacement::Ensure(Test, World)) return false;
            UGameViewportClient* Viewport = World->GetGameViewport();
            const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
            TArray<FColor> Pixels;
            FIntVector Size = FIntVector::ZeroValue;
            if (!Check(Widget.IsValid() && FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, Size) && Size.X > 0 && Size.Y > 0 && Pixels.Num() == Size.X * Size.Y, TEXT("The normal-run evidence captures the actual complete gameplay Slate viewport."))) return false;
            for (FColor& Pixel : Pixels) Pixel.A = 255;
            TArray64<uint8> PNG;
            FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, PNG);
            return Check(!PNG.IsEmpty() && FFileHelper::SaveArrayToFile(PNG, *(Output / (Name + TEXT(".png")))), TEXT("The normal-run frame is saved only to its owned report directory."));
        }

        void RetainViewport(UWorld* World)
        {
            if (RetainedViewport.IsValid()) return;
            UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
            const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
            if (Widget.IsValid()) RetainedViewport = Widget->GetViewportInterface().Pin();
        }

        void ReleaseViewport()
        {
            check(IsInGameThread());
            if (!RetainedViewport.IsValid()) return;
            FlushRenderingCommands();
            RetainedViewport.Reset();
        }

        bool End()
        {
            if (Outcome.IsEmpty()) Outcome = TEXT("ValidationFailure");
            if (GEditor && GEditor->PlayWorld) RetainViewport(GEditor->PlayWorld);
            GEditor->RequestEndPlayMap();
            Stage = 99;
            PhaseStarted = FPlatformTime::Seconds();
            return false;
        }

        void FinishReport()
        {
            TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
            Report->SetStringField(TEXT("outcome"), Outcome);
            Report->SetBoolField(TEXT("passed_observation_contract"), bPassed && (bTerminalObserved || bBoundedReviewObserved));
            Report->SetBoolField(TEXT("bounded_review_observed"), bBoundedReviewObserved);
            Report->SetBoolField(TEXT("completed_run"), Outcome == TEXT("CompletedRun") && bPassed);
            Report->SetBoolField(TEXT("actual_menu_continue_verified"), bRestartVerified);
            Report->SetBoolField(TEXT("combat_menu_continue_verified"), bCombatRestartVerified);
            Report->SetNumberField(TEXT("completed_combats"), CompletedCombats);
            Report->SetNumberField(TEXT("completed_encounter_choices"), CompletedChoices);
            Report->SetNumberField(TEXT("auto_battles_observed"), CombatsObserved);
            Report->SetNumberField(TEXT("saved_boundary_deserializations"), SavedBoundaryReads);
            Report->SetNumberField(TEXT("item_purchase_requests"), ItemPurchaseRequests);
            Report->SetNumberField(TEXT("equipment_change_requests"), EquipmentRequests);
            Report->SetNumberField(TEXT("npc_stages_observed"), ObservedStages.Num());
            Report->SetNumberField(TEXT("lives_remaining"), LivesRemaining);
            Report->SetNumberField(TEXT("pvp_wins"), PvpWins);
            Report->SetStringField(TEXT("scope"), TEXT("Actual normal single-player menu creates four default characters. Public town, shop, equipment, quest, start, reward and continue requests only. Every item shop of the first town and the weapon shop of every later arrival are visited, the medium quest is always taken, and combat is the unmodified auto battle, so nothing plans or readies for any character. No HP, damage, MP, gold, roster, timing or result overrides. One menu restart during the first auto battle must restore its opening boundary, and one after the first finished battle must restore its result. A wipe with a life left passes without reward; the last one ends the observation as a natural defeat. One run does not establish balance, online PvP or manual play quality."));
            if (bQuickEquipOnly) Report->SetStringField(TEXT("scope"), TEXT("Golden Wheatfield inventory double click, right-click equip and saved equipment."));
            if (bSkillPriorityOnly) Report->SetStringField(TEXT("scope"), TEXT("Golden Wheatfield inventory and saves for Priority, down/up, Cycle, Auto and drag reordering."));
            Report->SetArrayField(TEXT("events"), Events);
            FString JSON;
            Check(FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&JSON)) && FFileHelper::SaveStringToFile(JSON, *(Output / TEXT("NormalTargetRun.json"))), TEXT("The complete normal-run outcome and unmodified boundary history are saved."));
            Test->AddInfo(FString::Printf(TEXT("Normal target Run outcome=%s; combat=%d towns=%d lives=%d pvpWins=%d; result Continue=%d; combat Continue=%d; file=%s."), *Outcome, CompletedCombats, TierTowns.Num(), LivesRemaining, PvpWins, bRestartVerified, bCombatRestartVerified, *(Output / TEXT("NormalTargetRun.json"))));
        }

        FAutomationTestBase* Test;
        FString Slot;
        FString Output;
        FString Outcome;
        FString LastSignature;
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        TStrongObjectPtr<URunSaveGame> RestartSave;
        TStrongObjectPtr<URunSaveGame> CombatRestartSave;
        TWeakObjectPtr<AGameplayPlayerController> Controller;
        TSharedPtr<ISlateViewport> RetainedViewport;
        TArray<FRunPartyMember> OriginalParty;
        FRunIdentityData OriginalIdentity;
        TArray<TSharedPtr<FJsonValue>> Events;
        TSet<FString> VerifiedBoundaries;
        TSet<FString> AttemptedPurchases;
        TSet<FName> ObservedStages;
        int32 ItemPurchaseRequests = 0;
        int32 EquipmentRequests = 0;
        TSet<FGuid> VerifiedCombatStats;
        // The town of each tier, kept for the return after its quest.
        // 구간마다 방문한 마을이며 퀘스트 뒤에 같은 마을로 돌아왔는지 확인합니다.
        TMap<int32, FName> TierTowns;
        TSet<int32> TownArrivals;
        TSet<FString> VisitedShops;
        FName PendingPurchase;
        FString SettledScreen;
        double SettledAt = 0.0;
        FGuid RestartCombatId;
        const bool bSkillPriorityOnly = FParse::Param(FCommandLine::Get(), TEXT("ProjectASkillPriorityOnly"));
        const bool bQuickEquipOnly = FParse::Param(FCommandLine::Get(), TEXT("ProjectAQuickEquipOnly"));
        int32 EquipStep = 0;
        int32 StaffIndex = INDEX_NONE;
        int32 SkillStep = 0;
        double NextInventoryRequest = 0.0;
        int32 Stage = 0;
        int32 CompletedCombats = 0;
        int32 CompletedChoices = 0;
        int32 LivesRemaining = 0;
        int32 PvpWins = 0;
        int32 CombatsObserved = 0;
        int32 SavedBoundaryReads = 0;
        double RunStarted = 0.0;
        double PhaseStarted = 0.0;
        double LastProgress = 0.0;
        double TerminalStarted = 0.0;
        double CombatObservedAt = 0.0;
        bool bPassed = true;
        bool bInitialPartyRecorded = false;
        bool bRestartRequested = false;
        bool bRestartVerified = false;
        bool bBoundedReviewObserved = false;
        bool bCombatRestartRequested = false;
        bool bCombatRestartVerified = false;
        bool bResumingCombat = false;
        bool bTerminalObserved = false;
        bool bCombatCaptured = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNormalTargetRunPIEReview, "ProjectA.TodoReview.NormalTargetRun", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNormalTargetRunPIEReview::RunTest(const FString& Parameters)
{
    const FString Slot = URunStateSubsystem::ResolveCheckpointSlot(FCommandLine::Get());
    const FString Prefix = TEXT("ProjectA_Automation_NormalRun_");
    FGuid Guid;
    if (!TestTrue(TEXT("Normal target Run requires a rendering editor, no current PIE and no legacy prototype opt-in."), GEditor && GEngine && !GEditor->PlayWorld && FApp::CanEverRender() && FSlateApplication::IsInitialized() && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi")) && !FParse::Param(FCommandLine::Get(), TEXT("ProjectAPrototypeRun")))) return false;
    if (!TestTrue(TEXT("A previously absent owned UUID slot protects all existing user saves."), Slot.StartsWith(Prefix) && Slot.Len() == Prefix.Len() + 32 && FGuid::ParseExact(Slot.Right(32), EGuidFormats::Digits, Guid) && Guid.IsValid() && !UGameplayStatics::DoesSaveGameExist(Slot, 0))) return false;
    FString OutputRoot;
    if (!TodoReviewWindowPlacement::OutputRoot(this, OutputRoot)) return false;
    const FString Output = OutputRoot / TEXT("NormalRun") / Slot;
    if (!TestTrue(TEXT("The normal-run report uses a new unique directory in Saved only."), !IFileManager::Get().DirectoryExists(*Output) && IFileManager::Get().MakeDirectory(*Output, true))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<NormalTargetRunReview::FReview>(this, Slot, Output));
    return true;
}

#endif
