#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Controller/GameplayPlayerController.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/GameState/GameplayGameState.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "GenericPlatform/GenericApplication.h"
#include "GroomComponent.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/CommonUIActionRouterBase.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopedCVar.h"
#include "Misc/ScopeExit.h"
#include "Profession/ProfessionBase.h"
#include "ShaderPipelineCache.h"
#include "Tests/PveEntryTrace.h"
#include "TextureResource.h"
#include "UI/Combat/CombatPortraitSubsystem.h"
#include "UI/Gameplay/InventoryWidget.h"
#include "UI/Gameplay/RunEncounterWidget.h"
#include "UI/Gameplay/RunMapWidget.h"
#include "UI/Gameplay/SnapshotPortraitSession.h"
#include "UI/Gameplay/SnapshotPreviewWidget.h"
#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/PlayerUnit.h"
#include "Unit/UnitBase.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

namespace
{
    bool ResolvePackagedTargetSlot(FAutomationTestBase& Test, FString& Slot)
    {
        FString IdText;
        FString ExplicitSlot;
        FString UserDirectory;
        FGuid Id;
        if (!Test.TestTrue(TEXT("This content test requires an actual cooked game, never an Editor source-tree fallback."), FPlatformProperties::RequiresCookedData() && !GIsEditor)) return false;
        if (!Test.TestTrue(TEXT("Package persistence requires a fresh explicit UUID, isolated UserDir and left-monitor opt-in."), FParse::Value(FCommandLine::Get(), TEXT("ProjectAPackagedTargetId="), IdText) && FGuid::ParseExact(IdText, EGuidFormats::Digits, Id) && Id.IsValid() && FParse::Value(FCommandLine::Get(), TEXT("UserDir="), UserDirectory) && !UserDirectory.IsEmpty() && FParse::Param(FCommandLine::Get(), TEXT("ProjectAReviewLeftMonitor")) && !FParse::Param(FCommandLine::Get(), TEXT("ProjectAPrototypeRun")))) return false;
        Slot = TEXT("ProjectA_Automation_TargetPackage_") + Id.ToString(EGuidFormats::Digits);
        return Test.TestTrue(TEXT("The explicit application save slot must equal this UUID-owned package fixture."), FParse::Value(FCommandLine::Get(), TEXT("ProjectASaveSlot="), ExplicitSlot) && ExplicitSlot == Slot && URunStateSubsystem::ResolveCheckpointSlot(FCommandLine::Get()) == Slot);
    }

    // Fit only this game's existing window to the enumerated leftmost work area; never save display settings.
    // 디스플레이 설정을 저장하지 않고 이 게임의 기존 창만 실제 가장 왼쪽 작업 영역 안에 배치합니다.
    bool PlacePackagedTargetWindow(FAutomationTestBase& Test, UWorld* World)
    {
        const TSharedPtr<SViewport> Viewport = World->GetGameViewport() ? World->GetGameViewport()->GetGameViewportWidget() : nullptr;
        const TSharedPtr<SWindow> Window = Viewport && FSlateApplication::IsInitialized() ? FSlateApplication::Get().FindWidgetWindow(Viewport.ToSharedRef()) : nullptr;
        if (!Test.TestTrue(TEXT("Cooked review owns a real window."), Window && Window->GetNativeWindow())) return false;
        FDisplayMetrics Metrics;
        FDisplayMetrics::RebuildDisplayMetrics(Metrics);
        const FMonitorInfo* Left = nullptr;
        for (const FMonitorInfo& Monitor : Metrics.MonitorInfo)
        {
            if (Monitor.WorkArea.Right <= Monitor.WorkArea.Left || Monitor.WorkArea.Bottom <= Monitor.WorkArea.Top) continue;
            if (!Left || Monitor.WorkArea.Left < Left->WorkArea.Left || (Monitor.WorkArea.Left == Left->WorkArea.Left && Monitor.WorkArea.Top < Left->WorkArea.Top)) Left = &Monitor;
        }
        if (!Test.TestNotNull(TEXT("An actual leftmost monitor is available."), Left)) return false;
        const FPlatformRect& Work = Left->WorkArea;
        const FVector2D Size = Window->GetSizeInScreen();
        if (!Test.TestTrue(TEXT("The packaged window fits on the left monitor."), Size.X > 0 && Size.Y > 0 && Size.X <= Work.Right - Work.Left && Size.Y <= Work.Bottom - Work.Top)) return false;
        const FVector2D Before = Window->GetPositionInScreen();
        const FVector2D Position(FMath::Clamp(Before.X, static_cast<double>(Work.Left), static_cast<double>(Work.Right) - Size.X), FMath::Clamp(Before.Y, static_cast<double>(Work.Top), static_cast<double>(Work.Bottom) - Size.Y));
        if (!Before.Equals(Position, 0.5)) Window->MoveWindowTo(Position);
        const FVector2D After = Window->GetPositionInScreen();
        return Test.TestTrue(TEXT("The full packaged window remains in the physical left work area."), After.X >= Work.Left - 1 && After.Y >= Work.Top - 1 && After.X + Size.X <= Work.Right + 1 && After.Y + Size.Y <= Work.Bottom + 1);
    }

    bool CheckCookedTargetContent(FAutomationTestBase& Test, const URunStateSubsystem& Run)
    {
        const FRunTargetState& Target = Run.GetTargetRunState();
        const FSoftObjectPath PotionPath = RunRecoveryRules::GetHealingSkillPath();
        if (!Test.TestTrue(TEXT("The cooked Run uses service recovery without potions."), Target.Recovery.SchemaVersion == RunRecoveryRules::ServiceSchemaVersion)) return false;
        if (!Test.TestTrue(TEXT("The cooked Run contains twenty combat nodes, ten frozen groups and its Snapshot catalog."), Run.IsTargetRun() && Run.GetNodes().Num() == 20 && Target.Groups.Num() == 10 && Target.OpponentCatalog.TryLoad() != nullptr)) return false;
        TSet<FSoftClassPath> EnemyClasses;
        for (const FTargetRunGroup& Group : Target.Groups)
        {
            for (const FSoftClassPath& Path : Group.EnemyClasses)
            {
                if (!Test.TestTrue(TEXT("Every later fixed PvE class is packaged and loadable, not only the first enemy."), FPackageName::DoesPackageExist(Path.GetLongPackageName()) && Path.TryLoadClass<AUnitBase>() != nullptr)) return false;
                EnemyClasses.Add(Path);
            }
        }
        for (const TPair<FName, FSoftClassPath>& Entry : Target.SnapshotClasses)
        {
            if (!Test.TestTrue(TEXT("Every frozen Snapshot class mapping resolves in the cooked package."), FPackageName::DoesPackageExist(Entry.Value.GetLongPackageName()) && Entry.Value.TryLoadClass<AUnitBase>() != nullptr)) return false;
        }
        for (const TPair<FName, FSoftObjectPath>& Entry : Target.SnapshotSkills)
        {
            if (!Test.TestTrue(TEXT("Every frozen Snapshot skill mapping resolves in the cooked package."), FPackageName::DoesPackageExist(Entry.Value.GetLongPackageName()) && Cast<USkillDefinitionDataAsset>(Entry.Value.TryLoad()) != nullptr)) return false;
        }
        for (const FRunPartyMember& Member : Run.GetPartyMembers())
        {
            if (!Member.bCreated) continue;
            if (!Test.TestTrue(TEXT("Cooked characters start without combat consumables and with tracked MP."), Member.Consumables.IsEmpty() && Member.CurrentMP >= 0.f && !Member.Skills.Contains(PotionPath))) return false;
        }
        Test.AddInfo(FString::Printf(TEXT("Cooked target content: cooked=1; nodes=%d; groups=%d; PvEClassPackages=%d; SnapshotClasses=%d; SnapshotSkills=%d; recovery=%s."), Run.GetNodes().Num(), Target.Groups.Num(), EnemyClasses.Num(), Target.SnapshotClasses.Num(), Target.SnapshotSkills.Num(), *PotionPath.ToString()));
        return true;
    }

    class FPackagedTargetCommand : public IAutomationLatentCommand
    {
    public:
        FPackagedTargetCommand(FAutomationTestBase* InTest, FString InSlot, bool bInWrite) : Test(InTest), Slot(MoveTemp(InSlot)), bWrite(bInWrite), Started(FPlatformTime::Seconds()) {}

        virtual bool Update() override
        {
            if (FPlatformTime::Seconds() - Started > 45.0)
            {
                Test->AddError(FString::Printf(TEXT("패키지 진행 검사 시간 초과. 단계 %d, 슬롯 %s, %s"), Stage, *Slot, *LastState));
                return true;
            }
            UWorld* World = nullptr;
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetGameInstance() && Context.World()->GetFirstPlayerController()) World = Context.World();
            }
            if (!World || !World->GetGameViewport() || !World->GetGameViewport()->GetGameViewportWidget()) return false;
            if (PlacedWorld.Get() != World)
            {
                if (!PlacePackagedTargetWindow(*Test, World)) return true;
                PlacedWorld = World;
            }
            if (bWrite) return Write();
            URunStateSubsystem* Run = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
            if (!Run) return false;
            LastState = FString::Printf(TEXT("world=%s phase=%d choices=%d error=%s"), *World->GetName(), static_cast<int32>(Run->GetPhase()), Run->GetTargetRunState().CompletedEncounterChoices.Num(), *Run->GetSaveError().ToString());
            if (Stage == 0)
            {
                TArray<UUserWidget*> Menus;
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Menus, UMainMenuScreenWidget::StaticClass(), false);
                for (UUserWidget* Widget : Menus)
                {
                    UMainMenuScreenWidget* Menu = Cast<UMainMenuScreenWidget>(Widget);
                    UButton* Button = Cast<UButton>(Widget->GetWidgetFromName(TEXT("Button_Continue")));
                    if (!Menu->IsActivated() || !Button) continue;
                    FText Error;
                    Saved.Reset(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
                    if (!Test->TestTrue(TEXT("The independent cooked reader opens only the writer's fresh target checkpoint."), Saved && Saved->TargetRun.SchemaVersion == 1 && Saved->Phase == ERunPhase::EncounterChoice && Saved->Party.Num() == 4 && Saved->CompletedNodes.IsEmpty() && Saved->TargetRun.CompletedEncounterChoices.IsEmpty() && UGameplayStatics::LoadDataFromSlot(WriterBytes, Slot, 0))) return true;
                    Menu->RefreshResumeActions();
                    if (!Test->TestTrue(TEXT("The actual packaged menu enables Continue for the cooked target writer."), Button->GetIsEnabled())) return true;
                    Button->OnClicked.Broadcast();
                    Stage = 1;
                    return false;
                }
                return false;
            }
            AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
            AGameplayGameState* State = World->GetGameState<AGameplayGameState>();
            if (!Controller || !State) return false;
            if (Stage == 1)
            {
                if (Run->GetPhase() != ERunPhase::EncounterChoice || State->GetViewState().Phase != ERunPhase::EncounterChoice) return false;
                TArray<uint8> AfterContinue;
                if (!Test->TestTrue(TEXT("Actual menu Continue restores frozen target/identity/encounter values without rewriting the writer's file."), FRunTargetState::StaticStruct()->CompareScriptStruct(&Saved->TargetRun, &Run->GetTargetRunState(), 0) && FRunIdentityData::StaticStruct()->CompareScriptStruct(&Saved->Identity, &Run->GetRunIdentity(), 0) && FRunEncounterProgress::StaticStruct()->CompareScriptStruct(&Saved->EncounterProgress, &Run->GetEncounterProgress(), 0) && Saved->Party.Num() == Run->GetPartyMembers().Num() && UGameplayStatics::LoadDataFromSlot(AfterContinue, Slot, 0) && WriterBytes == AfterContinue)) return true;
                for (int32 Index = 0; Index < Saved->Party.Num(); ++Index)
                {
                    if (!Test->TestTrue(TEXT("Cooked Continue preserves each original owner, HP, gold, equipment and skills."), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Saved->Party[Index], &Run->GetPartyMembers()[Index], 0))) return true;
                }
                if (!CheckCookedTargetContent(*Test, *Run)) return true;
                Stage = 2;
            }
            if (Stage == 2)
            {
                if (!Controller->CanIssueRunCommands()) return false;
                const FRunEncounterProgress& Town = Run->GetEncounterProgress();
                const FRunEncounterOffer* Shop = Town.Offers.FindByPredicate([](const FRunEncounterOffer& Offer)
                {
                    return Offer.GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag();
                });
                if (!Test->TestTrue(TEXT("이어하기로 복원한 마을의 기본 상점과 첫 퀘스트"), Town.IsTownVisit() && Shop
                    && Run->IsPveQuestAvailable() && !Town.TownId.IsNone())) return true;
                const FName ShopId = Shop->EncounterId;
                Controller->RequestSelectRunEncounter(ShopId);
                if (!Test->TestTrue(TEXT("복원된 진열에서 선택한 상점 입장"), Run->GetPhase() == ERunPhase::Shop && Run->GetEncounterProgress().SelectedEncounterId == ShopId)) return true;
                Stage = 3;
                return false;
            }
            if (Stage == 3)
            {
                if (!Controller->CanIssueRunCommands()) return false;
                Controller->RequestLeaveRunEncounter();
                if (!Test->TestTrue(TEXT("상점에서 나오면 같은 마을에서 방문 진행을 유지"), Run->GetPhase() == ERunPhase::EncounterChoice
                    && Run->GetEncounterProgress().TownId == Saved->EncounterProgress.TownId && Run->GetTargetRunState().CompletedEncounterChoices.IsEmpty())) return true;
                Stage = 4;
                return false;
            }
            if (Stage == 4)
            {
                if (!Controller->CanIssueRunCommands()) return false;
                Controller->RequestLeaveRunEncounter();
                if (!Test->TestTrue(TEXT("게시판으로 출발할 때 마을 방문 한 번 기록"), Run->GetPhase() == ERunPhase::Map && Run->CanReturnToTown()
                    && Run->GetTargetRunState().CompletedEncounterChoices == TArray<FName>{Saved->EncounterProgress.TownId})) return true;
                Stage = 5;
                return false;
            }
            if (Stage == 5)
            {
                if (!Controller->CanIssueRunCommands()) return false;
                if (!Test->TestTrue(TEXT("첫 마을에서 PvE 시작 가능"), Run->CanStartNode(TEXT("TargetCombat_01")))) return true;
                Controller->RequestStartNode(TEXT("TargetCombat_01"), RunPveDifficulty::GetMediumTag());
                Stage = 6;
                return false;
            }
            AEncounterManager* Encounter = nullptr;
            for (TActorIterator<AEncounterManager> It(World); It; ++It) Encounter = *It;
            ACombatRoundCoordinator* Round = Encounter && Encounter->GetCombatManager() ? Encounter->GetCombatManager()->GetRoundCoordinator() : nullptr;
            if (Run->GetPhase() != ERunPhase::Combat || !Round || Round->GetView().Phase != ECombatRoundPhase::Planning || !Run->HasCombatCheckpoint()) return false;
            TArray<FRunMonsterDefinition> Roster;
            TArray<int32> Gold;
            FText RosterError;
            const bool bResolved = RunPveDifficulty::Resolve(Run->GetTargetRunState(), 0, Roster, Gold, RosterError);
            if (!Test->TestTrue(TEXT("패키지 첫 전투에서 선택한 퀘스트 해석"), bResolved
                && Run->GetTargetRunState().LevelDesign.SchemaVersion == 1
                && !Roster.IsEmpty())) return true;
            const int32 ExpectedEnemies = Roster.Num();
            int32 Players = 0;
            int32 Enemies = 0;
            for (AUnitBase* Unit : Encounter->GetSpawnedUnits())
            {
                if (!Test->TestNotNull(TEXT("Every cooked encounter actor exists."), Unit)) return true;
                if (Unit->GetTeam() == ETeam::Player)
                {
                    ++Players;
                    if (!Test->TestTrue(TEXT("The actual spawned ally carries no combat-usable potion."), Unit->Consumables.IsEmpty())) return true;
                }
                else
                {
                    if (!Test->TestTrue(TEXT("패키지 첫 전투의 몬스터 클래스와 순서 일치"), Roster.IsValidIndex(Enemies) && FSoftClassPath(Unit->GetClass()) == Roster[Enemies].UnitClass)) return true;
                    ++Enemies;
                }
            }
            if (!Test->TestTrue(TEXT("첫 마을을 거쳐 아군 네 명과 확정된 적 편성으로 전투 진입"), Players == 4 && Enemies == ExpectedEnemies
                && Run->GetCompletedNodes().IsEmpty() && Run->GetTargetRunState().CompletedEncounterChoices == TArray<FName>{Saved->EncounterProgress.TownId})) return true;
            FText Error;
            FString Token;
            TStrongObjectPtr<URunSaveGame> Checkpoint(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error, &Token)));
            if (!Test->TestTrue(TEXT("계획 단계 저장에 동일한 진행과 전체 참가자 보존"), Checkpoint && Checkpoint->Identity.RunId == Saved->Identity.RunId
                && Checkpoint->Phase == ERunPhase::Combat && Checkpoint->TargetRun.SchemaVersion == 1
                && Checkpoint->CombatCheckpoint.Units.Num() == Players + ExpectedEnemies)) return true;
            if (!Test->TestTrue(TEXT("중급 PvE 선택 유지"), Checkpoint->TargetRun.PveDifficulty.SelectedTags == TArray<FGameplayTag>{RunPveDifficulty::GetMediumTag()})) return true;
            if (!Test->TestTrue(TEXT("검증을 마친 전용 슬롯의 동일 저장본만 정리"), FRunCheckpointStorage::DeleteIfUnchanged(Slot, Token, Error) && !UGameplayStatics::DoesSaveGameExist(Slot, 0))) return true;
            Test->AddInfo(FString::Printf(TEXT("패키지 이어하기 성공. 마을 1곳, 아군 %d명, 적 %d명, 계획 단계 저장 및 전용 슬롯 정리 확인."), Players, Enemies));
            return true;
        }

    private:
        bool Write()
        {
            if (!Test->TestFalse(TEXT("A new cooked writer never overwrites an existing checkpoint."), UGameplayStatics::DoesSaveGameExist(Slot, 0))) return true;
            TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
            TStrongObjectPtr<URunStateSubsystem> Run(NewObject<URunStateSubsystem>(Instance.Get()));
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            if (!Test->TestNotNull(TEXT("The actual party catalog is included in the cooked game."), Run->PartyDefinition.Get())) return true;
            Run->EnableCheckpointSaving(Slot);
            TArray<FRunPartyMember> Party;
            const FName Classes[] = {TEXT("Warrior"), TEXT("Mage"), TEXT("Archer"), TEXT("Rogue")};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Classes); ++Index)
            {
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.ClassId = Classes[Index];
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("Cooked target %d"), Index + 1));
                Member.bCreated = true;
                Member.bPlayerControlled = Index == 0;
            }
            FText Error;
            if (!Test->TestTrue(TEXT("Public target initialization validates cooked dependencies and writes the real initial checkpoint."), Run->InitializeTargetRun(Party, Error)))
            {
                Test->AddError(Error.ToString());
                return true;
            }
            if (!CheckCookedTargetContent(*Test, *Run)) return true;
            TStrongObjectPtr<URunSaveGame> Written(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            if (!Test->TestTrue(TEXT("The cooked writer persists a resumable initial target selection with no combat result or earned rewards."), Written && Written->Phase == ERunPhase::EncounterChoice && Written->CompletedNodes.IsEmpty() && Written->TargetRun.CompletedEncounterChoices.IsEmpty() && Written->GoldRewardState.SchemaVersion == 0 && Run->CanContinueStandaloneSavedRun(Error))) return true;
            Test->AddInfo(FString::Printf(TEXT("Cooked target writer passed: slot=%s; cooked=1; party=4; nodes=20; groups=10; recovery=1; phase=EncounterChoice; retainedForIndependentContinue=1."), *Slot));
            return true;
        }

        FAutomationTestBase* Test;
        FString Slot;
        bool bWrite;
        double Started;
        int32 Stage = 0;
        FString LastState;
        TWeakObjectPtr<UWorld> PlacedWorld;
        TStrongObjectPtr<URunSaveGame> Saved;
        TArray<uint8> WriterBytes;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPackagedTargetWriteTest, "ProjectA.Package.TargetWrite", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPackagedTargetWriteTest::RunTest(const FString& Parameters)
{
    FString Slot;
    if (!ResolvePackagedTargetSlot(*this, Slot)) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FPackagedTargetCommand(this, Slot, true));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPackagedTargetContinueTest, "ProjectA.Package.TargetContinue", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPackagedTargetContinueTest::RunTest(const FString& Parameters)
{
    FString Slot;
    if (!ResolvePackagedTargetSlot(*this, Slot)) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FPackagedTargetCommand(this, Slot, false));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPackagedLongCheckpointTest, "ProjectA.Package.LongCheckpoint", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPackagedLongCheckpointTest::RunTest(const FString& Parameters)
{
    // Exercise real Windows files with long final and temporary names, not a string-only path-format test.
    // 경로 문자열 형식만 검사하지 않고 최종·임시 이름이 모두 긴 실제 Windows 파일을 검증합니다.
    FString Slot;
    if (!ResolvePackagedTargetSlot(*this, Slot)) return false;
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetFirstPlayerController()) World = Context.World();
    }
    if (!TestNotNull(TEXT("The long-path storage review owns the running cooked world."), World) || !PlacePackagedTargetWindow(*this, World)) return false;
    const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav")));
    if (!TestTrue(TEXT("The isolated UserDir makes the final checkpoint itself exceed the classic 260-character boundary."), Path.Len() >= 260 && Path.Len() < 1024)) return false;
    if (!TestFalse(TEXT("The long-path fixture cannot overwrite an existing save."), UGameplayStatics::DoesSaveGameExist(Slot, 0))) return false;
    TArray<FString> TemporaryFiles;
    IFileManager::Get().FindFiles(TemporaryFiles, *(Path + TEXT(".*.tmp")), true, false);
    if (!TestTrue(TEXT("This fresh UUID has no pre-existing temporary checkpoint."), TemporaryFiles.IsEmpty())) return false;

    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->CurrentNode = TEXT("LongCheckpoint_Original");
    FText Error;
    if (!TestTrue(TEXT("Actual storage writes and atomically publishes a long-path checkpoint."), FRunCheckpointStorage::Save(Save.Get(), Slot, Error)))
    {
        AddError(Error.ToString());
        return false;
    }
    FString OriginalToken;
    TStrongObjectPtr<URunSaveGame> Original(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error, &OriginalToken)));
    TArray<uint8> OriginalBytes;
    if (!TestTrue(TEXT("Actual storage reloads the original long-path bytes and confirmation token."), Original && Original->CurrentNode == Save->CurrentNode && !OriginalToken.IsEmpty() && UGameplayStatics::LoadDataFromSlot(OriginalBytes, Slot, 0) && !OriginalBytes.IsEmpty())) return false;

    Save->CurrentNode = TEXT("LongCheckpoint_Replaced");
    if (!TestTrue(TEXT("The same long destination is atomically replaced without deleting it first."), FRunCheckpointStorage::Save(Save.Get(), Slot, Error))) return false;
    FString ReplacementToken;
    TStrongObjectPtr<URunSaveGame> Replacement(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error, &ReplacementToken)));
    TArray<uint8> ReplacementBytes;
    if (!TestTrue(TEXT("Reload observes only the new long-path checkpoint with a changed token."), Replacement && Replacement->CurrentNode == Save->CurrentNode && !ReplacementToken.IsEmpty() && ReplacementToken != OriginalToken && UGameplayStatics::LoadDataFromSlot(ReplacementBytes, Slot, 0) && ReplacementBytes != OriginalBytes)) return false;

    Save->CurrentNode = TEXT("LongCheckpoint_Rejected");
    FRunCheckpointStorage::FailNextWriteForTesting();
    if (!TestFalse(TEXT("An injected write failure prevents long-path replacement publication."), FRunCheckpointStorage::Save(Save.Get(), Slot, Error))) return false;
    TArray<uint8> AfterFailure;
    FString PreservedToken;
    TStrongObjectPtr<URunSaveGame> Preserved(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error, &PreservedToken)));
    IFileManager::Get().FindFiles(TemporaryFiles, *(Path + TEXT(".*.tmp")), true, false);
    if (!TestTrue(TEXT("Failed long-path replacement preserves exact prior bytes, value and token and removes its temporary file."), UGameplayStatics::LoadDataFromSlot(AfterFailure, Slot, 0) && AfterFailure == ReplacementBytes && Preserved && Preserved->CurrentNode == Replacement->CurrentNode && PreservedToken == ReplacementToken && TemporaryFiles.IsEmpty())) return false;
    if (!TestFalse(TEXT("The original stale confirmation cannot delete the replaced long-path checkpoint."), FRunCheckpointStorage::DeleteIfUnchanged(Slot, OriginalToken, Error))) return false;
    if (!TestTrue(TEXT("Stale deletion preserves the replaced bytes."), UGameplayStatics::LoadDataFromSlot(AfterFailure, Slot, 0) && AfterFailure == ReplacementBytes)) return false;
    FRunCheckpointStorage::FailNextDeleteForTesting();
    if (!TestFalse(TEXT("Injected exclusive-handle deletion failure preserves the long-path checkpoint."), FRunCheckpointStorage::DeleteIfUnchanged(Slot, ReplacementToken, Error))) return false;
    if (!TestTrue(TEXT("Failed deletion leaves exact bytes for a valid retry."), UGameplayStatics::LoadDataFromSlot(AfterFailure, Slot, 0) && AfterFailure == ReplacementBytes)) return false;
    if (!TestTrue(TEXT("The current token deletes only the owned long-path checkpoint through the exclusive Win32 handle."), FRunCheckpointStorage::DeleteIfUnchanged(Slot, ReplacementToken, Error) && !UGameplayStatics::DoesSaveGameExist(Slot, 0))) return false;
    IFileManager::Get().FindFiles(TemporaryFiles, *(Path + TEXT(".*.tmp")), true, false);
    if (!TestTrue(TEXT("Successful completion leaves neither the UUID save nor a temporary file."), TemporaryFiles.IsEmpty())) return false;
    AddInfo(FString::Printf(TEXT("Cooked long checkpoint passed: slot=%s; finalPathChars=%d; temporaryPathChars=%d; wrote=1; reloaded=1; replaced=1; writeFailurePreserved=1; staleTokenRejected=1; deleteFailurePreserved=1; deleted=1."), *Slot, Path.Len(), Path.Len() + 37));
    return true;
}

namespace StandaloneEntry
{
    enum class EScenario : uint8
    {
        NewGameSaveRetry,
        PartyBack,
        TownInterface,
        PveCancelSpawn,
        PveEntry,
        PvePortraits,
        PvpPortraits
    };

    bool SlotExists(const FString& Slot)
    {
        return FPaths::FileExists(FRunCheckpointStorage::GetSlotPath(Slot)) || UGameplayStatics::DoesSaveGameExist(Slot, 0);
    }

    template <typename T>
    T* ActiveScreen(UWorld* World)
    {
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, T::StaticClass(), false);
        for (UUserWidget* Widget : Widgets)
        {
            if (Widget->GetOwningPlayer() == World->GetFirstPlayerController() && Cast<T>(Widget)->IsActivated()) return Cast<T>(Widget);
        }
        return nullptr;
    }

    struct FFrameWindow
    {
        TArray<double> Intervals;
        double Peak = 0.0;
        double PeakAt = 0.0;
        uint32 PendingBeforePeak = 0;
        uint32 PendingAfterPeak = 0;
        int32 OverThirtyFpsBudget = 0;
        double Excess = 0.0;

        void Record(double Interval, double Elapsed, uint32 PendingBefore, uint32 PendingAfter)
        {
            Intervals.Add(Interval);
            if (Interval > Peak)
            {
                Peak = Interval;
                PeakAt = Elapsed;
                PendingBeforePeak = PendingBefore;
                PendingAfterPeak = PendingAfter;
            }
            constexpr double FrameBudget = 1.0 / 30.0;
            if (Interval <= FrameBudget) return;
            ++OverThirtyFpsBudget;
            Excess += Interval - FrameBudget;
        }

        double Percentile95()
        {
            if (Intervals.IsEmpty()) return 0.0;
            Intervals.Sort();
            return Intervals[FMath::CeilToInt(Intervals.Num() * 0.95) - 1];
        }

        void Report(FAutomationTestBase& Test, const TCHAR* Phase)
        {
            // Global queue counts bracket the longest frame. They cannot attribute the stall to a particular shader.
            // 가장 긴 프레임 전후의 전체 대기열 수이며 특정 셰이더가 지연을 일으켰다는 의미는 아닙니다.
            Test.AddInfo(FString::Printf(TEXT("[StandalonePVE] Phase=%s Frames=%d P95Ms=%.2f Over30FpsBudget=%d ExcessMs=%.2f PeakAtMs=%.2f PendingPSOBefore=%u PendingPSOAfter=%u"),
                Phase, Intervals.Num(), Percentile95() * 1000.0, OverThirtyFpsBudget, Excess * 1000.0, PeakAt * 1000.0, PendingBeforePeak, PendingAfterPeak));
        }
    };

    class FEntryCommand final : public IAutomationLatentCommand
    {
    public:
        FEntryCommand(FAutomationTestBase* InTest, FString InSlot, EScenario InScenario, int32 InPartySize) : Test(InTest), Slot(MoveTemp(InSlot)), Scenario(InScenario), PartySize(InPartySize)
        {
        }

        ~FEntryCommand() override
        {
            if (!bFinished) Cleanup();
        }

        virtual bool Update() override
        {
            if (FPlatformTime::Seconds() - Started > 120.0) return End(FString::Printf(TEXT("전투 진입 검증 시간 초과. 단계 %d, 슬롯 %s"), static_cast<int32>(Stage), *Slot));
            if (Stage == EStage::Measure) return CheckMeasurement();

            UWorld* World = nullptr;
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                if (Context.WorldType != EWorldType::Game || !Context.World()) continue;
                if (World) return End(TEXT("게임 월드가 여러 개여서 중단합니다."));
                World = Context.World();
            }
            if (!World || !World->GetGameInstance()
                || !World->GetFirstPlayerController()) return false;
            if (!World->GetGameViewport() || !World->GetGameViewport()->GetGameViewportWidget()) return false;
            if (World->GetNetMode() != NM_Standalone || !World->GetFirstPlayerController()->IsLocalController()) return End(TEXT("독립 실행 게임이 아닙니다."));
            if (PlacedWorld.Get() != World)
            {
                if (!PlacePackagedTargetWindow(*Test, World)) return End();
                PlacedWorld = World;
            }
            URunStateSubsystem* State = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
            if (!State || State->IsManagedRun()) return End(TEXT("싱글플레이 진행 상태가 필요합니다."));
            if (!RunId.IsValid()) return CreateParty(World, State);
            if (State != Run.Get() || State->GetRunIdentity().RunId != RunId) return End(TEXT("측정 도중 진행 식별자가 바뀌었습니다."));
            Controller = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
            if (!Controller.IsValid() || !Controller->CanIssueRunCommands()) return false;
            if (Stage == EStage::Preview) return CheckPvpPreview(World);
            if (Stage == EStage::PvpCombat) return CheckPvpCombat(World);
            if (Stage == EStage::Town)
            {
                const AGameplayGameModeBase* Mode = World->GetAuthGameMode<AGameplayGameModeBase>();
                if (!Mode || !Mode->GetEncounterManager()) return false;
                if (State->GetPhase() != ERunPhase::EncounterChoice || !State->IsPveQuestAvailable()) return End(TEXT("첫 마을의 PvE 퀘스트를 찾을 수 없습니다."));
                if (Scenario == EScenario::NewGameSaveRetry) return End();
                if (Scenario == EScenario::TownInterface) return CheckTownInterface(World);
                if (Scenario == EScenario::PvpPortraits)
                {
                    // An isolated slot normally mirrors the party; -PvpDummyOpponent meets a dummy player instead.
                    // 분리 슬롯은 보통 파티를 복제하며 -PvpDummyOpponent를 붙이면 더미 유저를 만납니다.
                    if (UsesDummyOpponent()) State->EnablePvpDummies();
                    Controller->RequestSkipPveQuest();
                    if (State->GetPhase() != ERunPhase::Map || State->GetCompletedNodes().Num() != 1) return End(TEXT("퀘스트 건너뛰기 실패. ") + State->GetSaveError().ToString());
                    Stage = EStage::Preview;
                    return false;
                }
                if (!CheckTravelAssets(*State)) return End();
                // Measure the board separately because its save happens before the combat entry sample.
                // 게시판을 열 때의 저장은 전투 진입 측정 전에 일어나므로 별도로 측정합니다.
                SyncLoadHandle = FCoreDelegates::OnSyncLoadPackage.AddRaw(this, &FEntryCommand::RecordSyncLoad);
                const double BoardStarted = FPlatformTime::Seconds();
                Controller->RequestLeaveRunEncounter();
                const double BoardMs = (FPlatformTime::Seconds() - BoardStarted) * 1000.0;
                Trace.BoardMs = BoardMs;
                Trace.BoardLoads = SyncLoads.Num();
                Test->AddInfo(FString::Printf(TEXT("[StandalonePVE] BoardRequestMs=%.2f BoardSyncLoads=%d"), BoardMs, SyncLoads.Num()));
                if (!SyncLoads.IsEmpty()) Test->AddInfo(TEXT("[StandalonePVE] BoardPackages=") + FString::Join(SyncLoads, TEXT(", ")));
                for (const FString& Package : SyncLoads)
                {
                    if (Package.Contains(TEXT("/UI/MonsterPortraits/"))) Test->AddError(TEXT("게시판에서 초상화를 동기 로드했습니다. ") + Package);
                }
                if (State->GetPhase() != ERunPhase::Map) return End(TEXT("퀘스트 게시판 진입에 실패했습니다."));
                FrameHandle = FCoreDelegates::OnEndFrame.AddRaw(this, &FEntryCommand::SampleFrame);
                Stage = EStage::Board;
                return false;
            }

            if (LastFrame == 0.0) return false;
            if (Scenario == EScenario::PvePortraits) return CheckBoardPortraits(World);
            const FName Node(TEXT("TargetCombat_01"));
            const FGameplayTag Difficulty = RunPveDifficulty::GetMediumTag();
            if (!State->CanStartNode(Node) || !Difficulty.IsValid()) return End(TEXT("첫 PvE 노드 또는 보통 난이도를 선택할 수 없습니다."));
            TArray<FRunPveDifficultyOffer> Cards;
            FText Error;
            if (!RunPveDifficulty::BuildOffers(State->GetTargetRunState(), 0, Cards, Error)
                || Cards.Num() != 3
                || Cards[1].DifficultyTag != Difficulty) return End(TEXT("첫 마을의 중급 카드를 확인할 수 없습니다."));
            for (const FRunMonsterDefinition& Monster : Cards[1].EnemyRoster) PreviewClasses.Add(Monster.UnitClass);
            if (Scenario == EScenario::PveCancelSpawn) SpawnBudget.Emplace(TEXT("projecta.Encounter.PveSpawnBudgetMs"), 0.001f);
            SyncLoads.Reset();
            // Reserve the sample buffers before the request so their initial allocation stays outside the measured work.
            // 첫 버퍼 할당이 측정에 섞이지 않도록 요청 전에 표본 공간을 확보합니다.
            EntryFrames.Intervals.Reserve(128);
            ActionFrames.Intervals.Reserve(2048);
            PendingPSOs = FShaderPipelineCache::NumPrecompilesRemaining();
            if (Scenario == EScenario::PveEntry) Trace.Begin();
            Requested = FPlatformTime::Seconds();
            Controller->RequestStartNode(Node, Difficulty);
            if (State->GetPhase() != ERunPhase::Preparing || State->GetCurrentNodeId() != Node) return End(TEXT("첫 PvE 요청이 배경 준비 단계로 진입하지 않았습니다."));
            Stage = EStage::Measure;
            return false;
        }

    private:
        static constexpr int32 PvpOpponentCount = 4;

        struct FPreviewUnit
        {
            FString Name;
            FSoftClassPath CombatClass;
            FCharacterAppearanceSelection Appearance;
        };

        enum class EStage : uint8
        {
            Menu,
            Mode,
            Party,
            Details,
            CloseDraft,
            BackToMode,
            Town,
            Board,
            Measure,
            Preview,
            PvpCombat
        };

        bool Click(UUserWidget* Screen, FName Name)
        {
            UButton* Button = Cast<UButton>(Screen->GetWidgetFromName(Name));
            if (!Button || !Button->GetIsEnabled())
            {
                Test->AddError(FString::Printf(TEXT("활성 버튼을 찾지 못했습니다. %s"), *Name.ToString()));
                return false;
            }
            Button->OnClicked.Broadcast();
            return true;
        }

        bool CheckTownInterface(UWorld* World)
        {
            URunEncounterWidget* Town = ActiveScreen<URunEncounterWidget>(World);
            if (!Town) return false;
            UInventoryWidget* Inventory = ActiveScreen<UInventoryWidget>(World);
            if (!Inventory)
            {
                Controller->RequestToggleInventory();
                return false;
            }
            FGameplayViewState View = Controller->GetCurrentViewState();
            const FGuid CharacterId = Controller->GetInventoryCharacterId(View);
            if (!View.FindCreatedMember(CharacterId) || !View.FindPartyPortrait(CharacterId)) return End(TEXT("첫 마을의 캐릭터 정보를 찾지 못했습니다."));
            UButton* Basic = Cast<UButton>(Inventory->GetWidgetFromName(TEXT("Button_BasicTab")));
            UButton* Skills = Cast<UButton>(Inventory->GetWidgetFromName(TEXT("Button_SkillsTab")));
            UWidget* BasicPage = Inventory->GetWidgetFromName(TEXT("BasicPage"));
            UWidget* SkillsPage = Inventory->GetWidgetFromName(TEXT("SkillsPage"));
            if (!Basic || !Skills
                || !BasicPage || !SkillsPage) return End(TEXT("가방의 기본·스킬 탭 연결이 필요합니다."));
            const FButtonStyle Primary = Basic->GetStyle();
            auto IsPrimary = [&Primary](const UButton* Button)
            {
                return FButtonStyle::StaticStruct()->CompareScriptStruct(&Primary, &Button->GetStyle(), 0);
            };
            if (!Click(Inventory, TEXT("Button_SkillsTab"))) return End();
            Test->TestTrue(TEXT("스킬을 선택하면 페이지와 강조가 함께 바뀐다"), SkillsPage->IsVisible() && IsPrimary(Skills));
            TArray<FRunPartyPortraitView> Portraits = MoveTemp(View.SnapshotPartyPortraits);
            Inventory->RefreshInventory(View, CharacterId);
            Test->TestTrue(TEXT("프로필이 없으면 기본 탭만 강조한다"), BasicPage->IsVisible() && IsPrimary(Basic)
                && !IsPrimary(Skills) && !Skills->GetIsEnabled());
            View.SnapshotPartyPortraits = MoveTemp(Portraits);
            Inventory->RefreshInventory(View, CharacterId);
            Test->TestTrue(TEXT("프로필이 돌아오면 선택했던 스킬 탭을 복원한다"), SkillsPage->IsVisible() && IsPrimary(Skills)
                && !IsPrimary(Basic) && Skills->GetIsEnabled());
            Controller->RequestToggleInventory();

            URunEncounterWidget* Panel = CreateWidget<URunEncounterWidget>(Controller.Get(), Town->GetClass());
            if (!Panel) return End(TEXT("마을 대체 패널을 만들지 못했습니다."));
            const TSharedRef<SWidget> SlatePanel = Panel->TakeWidget();
            Panel->RefreshEncounter(View, true, false);
            const UButton* Leave = Cast<UButton>(Panel->GetWidgetFromName(TEXT("Button_LeaveShop")));
            const UTextBlock* Label = Leave ? Cast<UTextBlock>(Leave->GetContent()) : nullptr;
            if (!Label || !Leave->IsVisible()) return End(TEXT("마을 대체 패널에 진행 버튼이 없습니다."));
            Test->TestEqual(TEXT("토벌을 받을 수 있을 때 게시판을 안내한다"), Label->GetText().ToString(), FString(TEXT("퀘스트 게시판")));
            View.bPveQuestAvailable = false;
            Panel->RefreshEncounter(View, false, false);
            Test->TestEqual(TEXT("퀘스트를 마친 뒤 출발을 안내한다"), Label->GetText().ToString(), FString(TEXT("출발")));
            Test->TestFalse(TEXT("진행 권한이 없으면 출발할 수 없다"), Leave->GetIsEnabled());
            return End();
        }

        bool CheckNewGameRetry(UCharacterCreationWidget* Creation, URunStateSubsystem* State)
        {
            int32 Published = 0;
            const FDelegateHandle Handle = State->OnRunStateChanged.AddLambda([this, State, &Published]()
            {
                ++Published;
                Test->TestTrue(TEXT("진행 변경 알림보다 첫 저장이 먼저 끝난다"), State->IsCheckpointSavingEnabled() && SlotExists(Slot));
            });
            ON_SCOPE_EXIT
            {
                State->OnRunStateChanged.Remove(Handle);
            };
            FRunCheckpointStorage::FailNextWriteForTesting();
            if (!Click(Creation, TEXT("Button_StartGame"))) return false;
            const UTextBlock* Status = Cast<UTextBlock>(Creation->GetWidgetFromName(TEXT("Text_StartGameStatus")));
            Test->TestTrue(TEXT("캐릭터 생성 화면에서 첫 저장 실패를 안내한다"), Status && !State->GetSaveError().IsEmpty()
                && Status->GetText().EqualTo(State->GetSaveError()));
            Test->TestEqual(TEXT("저장 실패 시 진행 변경을 알리지 않는다"), Published, 0);
            Test->TestFalse(TEXT("저장 실패 시 자동 저장이 켜지지 않는다"), State->IsCheckpointSavingEnabled());
            Test->TestTrue(TEXT("저장 실패 시 파티와 선택 기록이 비어 있다"), State->GetPartyMembers().IsEmpty() && State->GetChoiceLog().Records.IsEmpty());
            if (!Test->TestTrue(TEXT("첫 저장 실패 후 시작 전 상태를 유지한다"), State->GetPhase() == ERunPhase::None
                && !State->GetRunIdentity().RunId.IsValid()
                && !SlotExists(Slot))) return false;
            if (!Click(Creation, TEXT("Button_StartGame"))) return false;
            Test->TestEqual(TEXT("같은 파티로 재시도하면 한 번만 진행 변경을 알린다"), Published, 1);
            Test->TestTrue(TEXT("재시도 성공 후 저장 오류를 해제한다"), State->GetSaveError().IsEmpty());
            return true;
        }

        bool CheckPartyBack(UCharacterCreationWidget* Creation)
        {
            const UWidget* Details = Creation->GetWidgetFromName(TEXT("ProfessionDetailPanel"));
            if (!Details) return End(TEXT("캐릭터 상세 화면을 찾지 못했습니다."));
            if (Stage == EStage::Party)
            {
                const UWidget* CreateButton = Creation->GetWidgetFromName(TEXT("Button_Slot0_Create"));
                if (!Test->TestTrue(TEXT("첫 생성 버튼에 키보드 포커스"), CreateButton && CreateButton->HasUserFocus(Creation->GetOwningPlayer()))) return End();
                if (!Click(Creation, TEXT("Button_Slot0_Create"))) return End();
                Creation->ShowSlotDetails(0, true);
                if (!Details->IsVisible()) return End(TEXT("캐릭터 상세 화면을 열지 못했습니다."));
                Stage = EStage::Details;
                return false;
            }
            if (Stage == EStage::CloseDraft)
            {
                const UWidget* EditButton = Creation->GetWidgetFromName(TEXT("Button_Slot0_Edit"));
                if (!Test->TestTrue(TEXT("상세 닫기 후 편집 버튼에 포커스 복원"), EditButton && EditButton->HasUserFocus(Creation->GetOwningPlayer()))) return End();
            }
            // Route Escape in the game, where the editor's stop-play shortcut cannot intercept it.
            // 에디터의 플레이 종료 단축키가 가로채지 않도록 독립 게임에서 Esc를 전달합니다.
            UCommonUIActionRouterBase* Router = UCommonUIActionRouterBase::Get(*Creation);
            if (!Router) return End(TEXT("메뉴 입력 라우터를 찾지 못했습니다."));
            const ERouteUIInputResult Result = Router->ProcessInput(EKeys::Escape, IE_Pressed);
            Router->ProcessInput(EKeys::Escape, IE_Released);
            if (Result != ERouteUIInputResult::Handled) return End(TEXT("캐릭터 생성 화면이 Esc를 처리하지 않았습니다."));
            if (Stage == EStage::Details)
            {
                const TArray<FRunPartyMember> Members = Creation->GetPartyMembers();
                if (!Creation->IsActivated() || Details->IsVisible()
                    || !Members.IsValidIndex(0) || !Members[0].bCreated) return End(TEXT("첫 Esc는 상세 화면만 닫고 파티를 유지해야 합니다."));
                Stage = EStage::CloseDraft;
                return false;
            }
            if (Creation->IsActivated()) return End(TEXT("두 번째 Esc로 파티 생성 화면을 닫지 못했습니다."));
            Stage = EStage::BackToMode;
            return false;
        }

        bool CreateParty(UWorld* World, URunStateSubsystem* State)
        {
            if (State->GetPhase() != ERunPhase::None || State->IsCheckpointSavingEnabled()) return End(TEXT("진행 중인 게임이 있어 중단합니다."));
            if (Stage == EStage::Menu)
            {
                UMainMenuScreenWidget* Menu = ActiveScreen<UMainMenuScreenWidget>(World);
                if (!Menu) return false;
                if (State->HasCheckpointFile() || SlotExists(Slot)) return End(TEXT("이미 존재하는 저장 슬롯은 사용하지 않습니다."));
                if (!Click(Menu, TEXT("Button_NewGame"))) return End();
                Stage = EStage::Mode;
                return false;
            }
            if (Stage == EStage::Mode || Stage == EStage::BackToMode)
            {
                UGameModeSelectionWidget* Mode = ActiveScreen<UGameModeSelectionWidget>(World);
                if (!Mode) return false;
                if (Stage == EStage::BackToMode) return End();
                if (!Click(Mode, TEXT("Button_SinglePlayer"))) return End();
                Stage = EStage::Party;
                return false;
            }
            UCharacterCreationWidget* Creation = ActiveScreen<UCharacterCreationWidget>(World);
            if (!Creation) return false;
            if (Scenario == EScenario::PartyBack) return CheckPartyBack(Creation);
            for (int32 Index = 0; Index < PartySize; ++Index)
            {
                if (!Click(Creation, FName(*FString::Printf(TEXT("Button_Slot%d_Create"), Index)))) return End();
            }
            if (!Click(Creation, TEXT("Button_Slot0_PlayerControl"))) return End();
            const TArray<FRunPartyMember> Members = Creation->GetPartyMembers();
            const bool bCreated = Members.Num() == 4 && !Members.ContainsByPredicate([this](const FRunPartyMember& Member)
            {
                return Member.bCreated != (Member.SlotIndex < PartySize) || Member.bPlayerControlled != (Member.SlotIndex == 0);
            });
            if (!bCreated) return End(TEXT("파티 생성 또는 첫 캐릭터 선택에 실패했습니다."));
            if (State->HasCheckpointFile() || SlotExists(Slot)) return End(TEXT("캐릭터 생성 중 슬롯이 생겨 저장을 중단합니다."));
            if (Scenario == EScenario::NewGameSaveRetry)
            {
                if (!CheckNewGameRetry(Creation, State)) return End();
            }
            else if (!Click(Creation, TEXT("Button_StartGame"))) return End();
            Run = State;
            RunId = State->GetRunIdentity().RunId;
            if (!RunId.IsValid() || !State->IsTargetRun()
                || !State->IsCheckpointSavingEnabled()
                || !SlotExists(Slot)) return End(TEXT("격리 슬롯에 새 게임을 저장하지 못했습니다."));
            Stage = EStage::Town;
            return false;
        }

        // Capture the Slate viewport with both teams and the start button.
        // 양 팀과 시작 버튼을 모두 담도록 슬레이트 뷰포트를 캡처합니다.
        bool CapturePreview(UWorld* World)
        {
            const TSharedPtr<SViewport> Viewport = World->GetGameViewport()->GetGameViewportWidget();
            TArray<FColor> Pixels;
            FIntVector Size = FIntVector::ZeroValue;
            if (!FSlateApplication::Get().TakeScreenshot(Viewport.ToSharedRef(), Pixels, Size)
                || Size.X <= 0 || Size.Y <= 0
                || Pixels.Num() != Size.X * Size.Y) return false;
            for (FColor& Pixel : Pixels) Pixel.A = 255;
            TArray64<uint8> Png;
            FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
            const FString Directory = FPaths::ProjectSavedDir() / TEXT("Automation/PvpPortraits");
            const FString File = Directory / (PartySize == 4 ? FString(TEXT("Preview.png")) : FString::Printf(TEXT("Preview_%d.png"), PartySize));
            if (Png.IsEmpty() || !IFileManager::Get().MakeDirectory(*Directory, true)
                || !FFileHelper::SaveArrayToFile(Png, *File)) return false;
            Test->AddInfo(TEXT("PvP 미리보기 캡처 저장 완료. ") + File);
            return true;
        }

        // Compare rendered screen rectangles so DPI scaling and the window origin cancel out.
        // 실제 화면 좌표로 비교해 DPI 배율과 창 위치의 영향을 없앱니다.
        static bool Fits(const UWidget* Widget, const FSlateRect& Bounds)
        {
            if (!Widget || !Widget->IsVisible() || Widget->GetRenderOpacity() <= 0.f) return false;
            const FSlateRect Rect = Widget->GetCachedGeometry().GetRenderBoundingRect();
            return !Rect.IsEmpty() && Bounds.ExtendBy(FMargin(1.f)).ContainsRect(Rect);
        }

        bool CheckBoardPortraits(UWorld* World)
        {
            if (PreviewStarted == 0.0) PreviewStarted = FPlatformTime::Seconds();
            if (FPlatformTime::Seconds() - PreviewStarted > 15.0) return End(TEXT("게시판 초상화 표시 시간이 초과되었습니다."));
            const AGameplayGameState* GameState = World->GetGameState<AGameplayGameState>();
            URunMapWidget* Map = ActiveScreen<URunMapWidget>(World);
            if (!GameState || !Map) return false;
            const TArray<FRunPveDifficultyOffer>& Cards = GameState->GetViewState().PveDifficultyOffers;
            if (Cards.Num() != 3) return End(TEXT("난이도 카드 세 장을 찾을 수 없습니다."));
            int32 PortraitCount = 0;
            for (int32 Index = 0; Index < Cards.Num(); ++Index)
            {
                const FName ButtonName(*FString::Printf(TEXT("Button_PveDifficulty_%d"), Index));
                UButton* Button = Cast<UButton>(Map->GetWidgetFromName(ButtonName));
                if (!Button || !Button->GetIsEnabled()) return End(TEXT("게시판 난이도 선택 버튼이 비활성 상태입니다."));
                TArray<FName> Species;
                for (const FRunMonsterDefinition& Monster : Cards[Index].EnemyRoster) Species.AddUnique(Monster.MonsterId);
                TArray<UWidget*> Children;
                UWidgetTree::GetChildWidgets(Button, Children);
                int32 Kind = 0;
                for (UWidget* Child : Children)
                {
                    const UImage* Image = Cast<UImage>(Child);
                    if (!Image) continue;
                    if (!Image->IsVisible() || Image->GetCachedGeometry().GetLocalSize().IsNearlyZero()) return false;
                    const UTexture2D* Texture = Cast<UTexture2D>(Image->GetBrush().GetResourceObject());
                    if (!Texture || !Species.IsValidIndex(Kind)) return End(TEXT("게시판 초상화의 텍스처 또는 개수가 올바르지 않습니다."));
                    const FName Expected(*FString::Printf(TEXT("T_MonsterPortrait_%s"), *Species[Kind].ToString()));
                    if (Texture->GetFName() != Expected) return End(TEXT("카드의 몬스터 순서와 초상화가 다릅니다. ") + Expected.ToString());
                    ++Kind;
                }
                if (Kind == 0 || Kind != Species.Num()) return End(TEXT("카드의 몬스터 종류와 초상화 수가 다릅니다."));
                PortraitCount += Kind;
            }
            Test->AddInfo(FString::Printf(TEXT("[StandalonePVE] BoardCards=%d Portraits=%d"), Cards.Num(), PortraitCount));
            return End();
        }

        // Compare the first opponent's actual card with the same pose captured with and without its grooms.
        // 첫 상대 카드의 실제 사진을 같은 자세에서 머리카락과 수염을 보이거나 숨긴 사진과 비교합니다.
        bool CheckPortraitHair(UClass* ModelClass, const FRunPartyMember& Source, UTextureRenderTarget2D& Portrait)
        {
            const TSharedPtr<FSnapshotPortraitSession> Studio = FSnapshotPortraitSession::Create(1);
            FText Error;
            AUnitBase* Model = Studio ? Studio->PoseMember(ModelClass, Source, Error) : nullptr;
            if (!Model) return false;
            UTextureRenderTarget2D* Reference = Studio->AddModel(0, *Model, FIntPoint(Portrait.SizeX, Portrait.SizeY));
            FTextureRenderTargetResource* Card = Portrait.GameThread_GetRenderTargetResource();
            FTextureRenderTargetResource* Target = Reference ? Reference->GameThread_GetRenderTargetResource() : nullptr;
            TArray<FColor> Actual, Visible, Hidden;
            if (!Card || !Target
                || !Card->ReadPixels(Actual) || !Target->ReadPixels(Visible)) return false;
            for (UGroomComponent* Groom : TInlineComponentArray<UGroomComponent*>(Model)) Groom->SetVisibility(false);
            if (!Studio->Photograph(0, Reference) || !Target->ReadPixels(Hidden)
                || Actual.Num() != Visible.Num() || Actual.Num() != Hidden.Num()) return false;

            // Ignore minor shading noise and require the card to match most of the pixels affected by hair.
            // 미세한 명암 차이는 제외하고 헤어로 달라지는 픽셀의 과반이 실제 카드와 일치하는지 확인합니다.
            int32 Changed = 0;
            int32 Matched = 0;
            for (int32 Pixel = 0; Pixel < Actual.Num(); ++Pixel)
            {
                const FLinearColor WithHair = Visible[Pixel].ReinterpretAsLinear();
                const FLinearColor WithoutHair = Hidden[Pixel].ReinterpretAsLinear();
                if (WithHair.Equals(WithoutHair, 0.1f)) continue;
                ++Changed;
                const FLinearColor Shown = Actual[Pixel].ReinterpretAsLinear();
                if (FLinearColor::Dist(Shown, WithHair) < FLinearColor::Dist(Shown, WithoutHair)) ++Matched;
            }
            Test->AddInfo(FString::Printf(TEXT("첫 상대 헤어 비교 픽셀 %d개 중 일치 %d개"), Changed, Matched));
            return Changed > Actual.Num() / 100 && Matched * 2 > Changed;
        }

        static bool UsesDummyOpponent() { return FParse::Param(FCommandLine::Get(), TEXT("PvpDummyOpponent")); }

        bool CheckPvpPreview(UWorld* World)
        {
            if (Run->GetPhase() != ERunPhase::Map) return End(TEXT("시작 버튼을 누르기 전에 PvP 미리보기를 벗어났습니다."));
            const AGameplayGameState* GameState = World->GetGameState<AGameplayGameState>();
            URunMapWidget* Map = ActiveScreen<URunMapWidget>(World);
            if (!GameState || !GameState->GetViewState().bSnapshotPreview
                || !Map || !Map->IsVisible()) return false;
            // Let the live preview render before reading brush resources and capturing the frame.
            // 실제 미리보기를 여러 프레임 그린 뒤 브러시 리소스를 확인하고 화면을 캡처합니다.
            if (PreviewStarted == 0.0)
            {
                PreviewStarted = FPlatformTime::Seconds();
                PreviewFrame = GFrameCounter;
            }
            if (GFrameCounter - PreviewFrame < 30 || FPlatformTime::Seconds() - PreviewStarted < 1.5) return false;
            if (!CapturePreview(World)) return End(TEXT("PvP 미리보기 화면을 저장하지 못했습니다."));
            TArray<UWidget*> Children;
            Map->WidgetTree->GetAllWidgets(Children);
            USnapshotPreviewWidget* Preview = nullptr;
            for (UWidget* Child : Children)
            {
                if (USnapshotPreviewWidget* Panel = Cast<USnapshotPreviewWidget>(Child); Panel && Panel->IsVisible())
                {
                    Preview = Panel;
                    break;
                }
            }
            if (!Preview) return End(TEXT("활성 지도에서 PvP 미리보기 위젯을 찾지 못했습니다."));
            const FGameplayViewState& View = GameState->GetViewState();
            const TArray<FPartySnapshotMember>& Opponents = View.SnapshotOpponentMembers;
            TArray<const FRunPartyMember*> Allies;
            for (const FRunPartyMember& Member : Run->GetPartyMembers()) if (Member.bCreated) Allies.Add(&Member);
            Allies.Sort([](const FRunPartyMember& A, const FRunPartyMember& B) { return A.SlotIndex < B.SlotIndex; });
            if (Opponents.Num() != PvpOpponentCount || Allies.Num() != PartySize) return End(FString::Printf(TEXT("미리보기에는 상대 4명과 아군 %d명이 필요합니다."), PartySize));
            const UTextBlock* Owner = Cast<UTextBlock>(Preview->GetWidgetFromName(TEXT("OpponentHeading")));
            const FString ExpectedOwner = UsesDummyOpponent() ? View.SnapshotOpponentName : FString(TEXT("상대 파티"));
            if (!Owner || ExpectedOwner.IsEmpty() || Owner->GetText().ToString() != ExpectedOwner) return End(TEXT("상대 유저 이름이 대전 화면과 다릅니다."));
            Test->AddInfo(TEXT("대전 상대 ") + ExpectedOwner);
            UButton* Button = Cast<UButton>(Preview->GetWidgetFromName(TEXT("Button_StartSnapshotCombat")));
            const FSlateRect Screen = World->GetGameViewport()->GetGameViewportWidget()->GetCachedGeometry().GetRenderBoundingRect();
            if (!Fits(Button, Screen)) return End(TEXT("PvP 전투 시작 버튼이 보이지 않거나 화면 밖으로 잘렸습니다."));
            const FSlateRect StartBounds = Button->GetCachedGeometry().GetRenderBoundingRect();
            const float Height = Screen.GetSize2f().Y;
            if (FMath::Abs(StartBounds.GetCenter2f().Y - Screen.GetCenter2f().Y) > Height * 0.1f) return End(TEXT("시작 버튼이 화면 중앙에서 벗어났습니다."));
            TMap<const UImage*, const UTextureRenderTarget2D*> Images;
            for (bool bEnemy : {true, false})
            {
                float PreviousRight = Screen.Left;
                for (int32 Index = 0; Index < PvpOpponentCount; ++Index)
                {
                    const FString Key = FString::Printf(TEXT("%s_%d"), bEnemy ? TEXT("Opponent") : TEXT("Ally"), Index);
                    const UWidget* Card = Preview->GetWidgetFromName(FName(*Key));
                    if (Preview->GetWidgetFromName(FName(*(Key + TEXT("Stats"))))) return End(Key + TEXT("에 능력치 위젯이 남았습니다."));
                    if (!bEnemy && Index >= PartySize)
                    {
                        if (Card && Card->IsVisible()) return End(Key + TEXT("에 빈 파티 슬롯이 표시됩니다."));
                        continue;
                    }
                    if (!Fits(Card, Screen)) return End(Key + TEXT(" 카드가 보이지 않거나 잘렸습니다."));
                    const FSlateRect Bounds = Card->GetCachedGeometry().GetRenderBoundingRect();
                    const bool bCorrectSide = bEnemy ? Bounds.Bottom <= StartBounds.Top + 1.f : Bounds.Top >= StartBounds.Bottom - 1.f;
                    const float EdgeGap = bEnemy ? Bounds.Top - Screen.Top : Screen.Bottom - Bounds.Bottom;
                    if (!bCorrectSide || Bounds.Left < PreviousRight - 1.f
                        || Bounds.GetSize2f().Y < Height * 0.30f || EdgeGap > Height * 0.15f) return End(Key + TEXT("의 상하 배치 또는 카드 간격을 확인하세요."));
                    PreviousRight = Bounds.Right;
                    const FName ImageName(*FString::Printf(TEXT("%s_%d"), bEnemy ? TEXT("Portrait") : TEXT("AllyPortrait"), Index));
                    const UImage* Portrait = Cast<UImage>(Preview->GetWidgetFromName(ImageName));
                    const UTextBlock* Name = Cast<UTextBlock>(Preview->GetWidgetFromName(FName(*(Key + TEXT("Name")))));
                    const UTextBlock* Profession = Cast<UTextBlock>(Preview->GetWidgetFromName(FName(*(Key + TEXT("Class")))));
                    if (!Fits(Portrait, Bounds) || !Fits(Name, Bounds)
                        || !Fits(Profession, Bounds)) return End(Key + TEXT(" 카드 안의 초상화·이름·직업이 보이지 않거나 잘렸습니다."));
                    UTextureRenderTarget2D* Target = Cast<UTextureRenderTarget2D>(Portrait->GetBrush().GetResourceObject());
                    if (!IsValid(Target) || Images.FindKey(Target)
                        || Target->SizeX <= 0 || Target->SizeY <= 0) return End(Key + TEXT("에 독립 렌더 타깃이 없습니다."));
                    Images.Add(Portrait, Target);
                    // The fixture creates allies in slot order. A three-member party must face A, B, C, A.
                    // 슬롯 순서대로 생성한 아군이 세 명이라면 상대는 첫째, 둘째, 셋째, 첫째 순입니다.
                    const FRunPartyMember& Source = *Allies[Index % PartySize];
                    const bool bDummy = bEnemy && UsesDummyOpponent();
                    const UProfessionBase* ExpectedClass = UProfessionBase::FindProfession(bDummy ? Opponents[Index].ClassId : Source.ClassId);
                    const FString ExpectedName = bDummy ? Opponents[Index].CharacterName : Source.CharacterName.ToString();
                    if (!ExpectedClass || !Profession->GetText().EqualTo(ExpectedClass->DisplayName)
                        || Name->GetText().ToString() != ExpectedName) return End(Key + TEXT("에 표시된 이름 또는 직업 순서가 다릅니다."));
                    if (bDummy)
                    {
                        const FPartySnapshotMember& Opponent = Opponents[Index];
                        if (Opponent.bPartyMirror || Opponent.FormationSlot != Index) return End(Key + TEXT("가 더미 유저의 편성이 아닙니다."));
                        OpponentPreviews.Add({ExpectedName, Run->GetTargetRunState().SnapshotClasses.FindRef(Opponent.ClassId), Opponent.Appearance});
                    }
                    else if (bEnemy)
                    {
                        const FPartySnapshotMember& Opponent = Opponents[Index];
                        if (!Opponent.bPartyMirror
                            || Opponent.FormationSlot != Index
                            || Opponent.ClassId != Source.ClassId
                            || Opponent.CharacterName != ExpectedName
                            || Opponent.Appearance != Source.Appearance) return End(Key + TEXT("의 편성이 아군 생성 순서를 반복하지 않습니다."));
                        const FSoftClassPath CombatClass = Run->GetTargetRunState().SnapshotClasses.FindRef(Source.ClassId);
                        if (Index == 0 && !CheckPortraitHair(CombatClass.ResolveClass(), Source, *Target)) return End(TEXT("첫 상대 초상화에 머리카락과 수염이 반영되지 않았습니다."));
                        OpponentPreviews.Add({ExpectedName, CombatClass, Source.Appearance});
                    }
                    else
                    {
                        const FRunPartyPortraitView* Model = View.SnapshotPartyPortraits.FindByPredicate([&Source](const FRunPartyPortraitView& Entry)
                        {
                            return Entry.CharacterId == Source.CharacterId;
                        });
                        if (!Model || !Model->CombatClass) return End(Key + TEXT("의 아군 전투 클래스를 찾을 수 없습니다."));
                        AllyPreviews.Add({ExpectedName, FSoftClassPath(Model->CombatClass.Get()), Source.Appearance});
                    }
                }
            }
            for (bool bAllow : {false, true})
            {
                Preview->Refresh(View, bAllow);
                if (Button->GetIsEnabled() != bAllow) return End(TEXT("PvP 시작 버튼이 진행 권한과 일치하지 않습니다."));
                for (const auto& Entry : Images)
                {
                    if (Entry.Key->GetBrush().GetResourceObject() != Entry.Value) return End(TEXT("같은 편성의 권한 변경에서 초상화가 바뀌었습니다."));
                }
            }
            if (!Button->IsVisible() || !Button->GetIsEnabled()) return End(TEXT("PvP 전투 시작 버튼이 표시되거나 활성화되지 않았습니다."));
            Button->OnClicked.Broadcast();
            Stage = EStage::PvpCombat;
            return false;
        }

        bool CheckPvpCombat(UWorld* World)
        {
            if (Run->GetPhase() == ERunPhase::Preparing) return false;
            if (Run->GetPhase() != ERunPhase::Combat) return End(TEXT("시작 버튼으로 PvP 전투에 진입하지 못했습니다. ") + Run->GetSaveError().ToString());
            if (!Run->HasCombatCheckpoint() || !Controller->GetRoundCoordinator()) return false;
            const AGameplayGameModeBase* Mode = World->GetAuthGameMode<AGameplayGameModeBase>();
            if (!Mode || !Mode->GetEncounterManager()) return End(TEXT("PvP 전투 출전자를 확인할 수 없습니다."));
            int32 Enemies = 0;
            int32 Allies = 0;
            for (const AUnitBase* Unit : Mode->GetEncounterManager()->GetSpawnedUnits())
            {
                if (!IsValid(Unit)) return End(TEXT("PvP 출전 유닛이 유효하지 않습니다."));
                const bool bEnemy = Unit->GetTeam() == ETeam::Enemy;
                const TArray<FPreviewUnit>& Team = bEnemy ? OpponentPreviews : AllyPreviews;
                int32& Index = bEnemy ? Enemies : Allies;
                if (!Team.IsValidIndex(Index)) return End(TEXT("PvP에 미리보기보다 많은 유닛이 출전했습니다."));
                const FPreviewUnit& Expected = Team[Index];
                if (Unit->RuntimeCharacterName.ToString() != Expected.Name
                    || FSoftClassPath(Unit->GetClass()) != Expected.CombatClass
                    || !Unit->CharacterAppearance
                    || Unit->CharacterAppearance->Selection != Expected.Appearance) return End(FString::Printf(TEXT("%s %d번의 이름·직업·외형이 미리보기와 다릅니다."), bEnemy ? TEXT("상대") : TEXT("아군"), Index + 1));
                ++Index;
            }
            if (Enemies != PvpOpponentCount || Allies != PartySize) return End(TEXT("PvP 실제 출전 인원이 미리보기와 다릅니다."));
            Test->AddInfo(FString::Printf(TEXT("상대 4명과 아군 %d명의 초상화·이름·직업·외형, 순환 복제와 실제 출전 순서를 확인했습니다."), PartySize));
            return End();
        }

        bool CheckTravelAssets(const URunStateSubsystem& State) const
        {
            const auto IsReady = [this](const FSoftObjectPath& Path)
            {
                if (IsValid(Path.ResolveObject())) return true;
                Test->AddError(FString::Printf(TEXT("첫 마을 이동 중 저장 검증에 필요한 에셋이 해제됐습니다. %s"), *Path.ToString()));
                return false;
            };
            const FRunTargetState& Target = State.GetTargetRunState();
            if (!IsReady(Target.OpponentCatalog)) return false;
            for (const FTargetRunGroup& Group : Target.Groups)
            {
                for (const FRunMonsterDefinition& Monster : Group.EnemyRoster)
                {
                    // Save validation checks the packages of unselected monsters without loading their classes or skills.
                    // 저장 검증은 미선택 몬스터의 클래스와 스킬을 로드하지 않고 패키지를 확인합니다.
                    FText Error;
                    if (!Monster.CheckContent(Error))
                    {
                        Test->AddError(Monster.UnitClass.ToString() + TEXT(" ") + Error.ToString());
                        return false;
                    }
                }
            }
            for (const FRunWeaponSkillCandidate& Candidate : State.GetWeaponSkillRules().Candidates) if (!IsReady(Candidate.Skill)) return false;
            for (const FRunPartyMember& Member : State.GetPartyMembers())
            {
                for (const FSoftObjectPath& Skill : Member.Skills) if (!IsReady(Skill)) return false;
            }
            return true;
        }

        void RecordSyncLoad(const FString& PackageName)
        {
            if (FirstAction == 0.0) SyncLoads.Add(PackageName);
        }

        // Sample actual end-of-frame intervals independently of the automation polling rate.
        // 자동화 명령의 호출 주기와 무관하게 실제 게임 프레임 종료 간격을 측정합니다.
        void SampleFrame()
        {
            if (FirstAction > 0.0) return;
            const double Now = FPlatformTime::Seconds();
            const double Interval = Now - LastFrame;
            LastFrame = Now;
            if (Requested == 0.0) return;
            const uint32 Remaining = FShaderPipelineCache::NumPrecompilesRemaining();
            FFrameWindow& Window = CombatReady == 0.0 ? EntryFrames : ActionFrames;
            Window.Record(Interval, Now - Requested, PendingPSOs, Remaining);
            if (Scenario == EScenario::PveEntry) Trace.Record(Interval, Now - Requested, CombatReady == 0.0, SyncLoads.Num(), PendingPSOs, Remaining);
            PendingPSOs = Remaining;
            if (!Run.IsValid() || !Controller.IsValid()) return;
            if (Run->GetPhase() == ERunPhase::Preparing)
            {
                const AGameplayGameModeBase* Mode = Controller->GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
                const AEncounterManager* Encounter = Mode ? Mode->GetEncounterManager() : nullptr;
                const int32 UnitCount = Encounter ? Encounter->GetSpawnedUnits().Num() : 0;
                if (UnitCount > 0)
                {
                    if (UnitCount != SpawnedCount)
                    {
                        SpawnedCount = UnitCount;
                        ++SpawnFrames;
                        SpawnPeak = FMath::Max(SpawnPeak, Interval);
                    }
                    if (Run->HasCombatCheckpoint() || Controller->IsCombatInputEnabled()) Test->AddError(TEXT("유닛 생성 프레임에 전투 입력 또는 체크포인트가 먼저 활성화됐습니다."));
                    if (Scenario == EScenario::PveCancelSpawn && !bAbortRequested
                        && UnitCount >= FMath::Min(PartySize + 1, PartySize + PreviewClasses.Num() - 1))
                    {
                        bAbortRequested = true;
                        for (AUnitBase* Unit : Encounter->GetSpawnedUnits()) CancelledUnits.Add(Unit);
                        Test->TestTrue(TEXT("여러 프레임에 걸쳐 유닛을 생성했다"), SpawnFrames > 1);
                        Test->TestTrue(TEXT("적이 모두 생성되기 전에 취소한다"), UnitCount < PartySize + PreviewClasses.Num());
                        Test->TestTrue(TEXT("준비 중인 전투를 취소한다"), Run->AbortEncounter());
                    }
                }
                else LoadingPeak = FMath::Max(LoadingPeak, Interval);
                return;
            }
            const ACombatRoundCoordinator* Round = Controller->GetRoundCoordinator();
            if (Run->GetPhase() != ERunPhase::Combat || !Run->HasCombatCheckpoint()
                || !IsValid(Round)
                || !Round->IsAutoBattle()) return;
            if (CombatReady == 0.0)
            {
                CombatReady = Now;
                CheckpointFrame = Interval;
            }
            const FCombatRoundView& View = Round->GetView();
            if (View.Phase != ECombatRoundPhase::Resolving) return;
            for (const FCombatRoundUnitView& Unit : View.Units)
            {
                if (Unit.Command.SkillId.IsNone()) continue;
                if (Unit.ActionPhase != ECombatRoundActionPhase::Approaching && Unit.ActionPhase != ECombatRoundActionPhase::Casting) continue;
                FirstAction = Now;
                FirstSkill = Unit.Command.SkillId;
                break;
            }
        }

        bool CheckMeasurement()
        {
            if (!Run.IsValid() || !Controller.IsValid()
                || Run->GetRunIdentity().RunId != RunId)
            {
                return End(TEXT("측정 중 플레이어 또는 진행 상태가 바뀌었습니다."));
            }
            if (bAbortRequested && !bRetried)
            {
                if (Run->GetPhase() != ERunPhase::Map) return End(TEXT("유닛 생성 도중 취소 후 지도로 돌아오지 못했습니다."));
                const AGameplayGameModeBase* Mode = Controller->GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
                const AEncounterManager* Encounter = Mode ? Mode->GetEncounterManager() : nullptr;
                if (!Encounter) return End(TEXT("전투 취소 후 인카운터 관리자가 사라졌습니다."));
                if (!Encounter->GetSpawnedUnits().IsEmpty() || Controller->IsEncounterPresentationTransitioning()) return false;
                for (const TWeakObjectPtr<AUnitBase>& Unit : CancelledUnits) Test->TestFalse(TEXT("취소한 유닛 액터를 제거했다"), Unit.IsValid());
                Test->TestFalse(TEXT("취소한 전투의 체크포인트가 없다"), Run->HasCombatCheckpoint());
                Test->TestFalse(TEXT("취소한 전투에 입력할 수 없다"), Controller->IsCombatInputEnabled());
                FText Error;
                const URunSaveGame* Saved = Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error));
                Test->TestTrue(TEXT("취소 후 저장도 지도 상태다"), Saved && Saved->Phase == ERunPhase::Map);
                SpawnBudget.Reset();
                Test->TestTrue(TEXT("지도로 복귀한 뒤 진행 명령을 허용한다"), Controller->CanIssueRunCommands());
                Test->TestTrue(TEXT("취소한 노드를 다시 선택할 수 있다"), Run->CanStartNode(TEXT("TargetCombat_01")));
                bRetried = true;
                SpawnFrames = 0;
                SpawnedCount = 0;
                Controller->RequestStartNode(TEXT("TargetCombat_01"), RunPveDifficulty::GetMediumTag());
                if (Run->GetPhase() != ERunPhase::Preparing) return End(TEXT("취소한 노드에 다시 진입하지 못했습니다."));
                return false;
            }
            if (Run->GetPhase() != ERunPhase::Preparing && Run->GetPhase() != ERunPhase::Combat) return End(TEXT("첫 행동 전에 전투 준비가 중단되었습니다. ") + Run->GetSaveError().ToString());
            if (Scenario == EScenario::PveCancelSpawn && !bRetried
                && Run->GetPhase() == ERunPhase::Combat) return End(TEXT("생성 도중 취소하기 전에 전투가 시작됐습니다."));
            if (FirstAction == 0.0) return false;
            if (!SpawnFrames) return End(TEXT("유닛 생성과 첫 체크포인트 저장이 별도 프레임으로 나뉘지 않았습니다."));
            const AGameplayGameModeBase* Mode = Controller->GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
            if (!Mode || !Mode->GetEncounterManager()) return End(TEXT("첫 전투 출전자를 확인할 수 없습니다."));
            TArray<FSoftClassPath> SpawnedClasses;
            for (const AUnitBase* Unit : Mode->GetEncounterManager()->GetSpawnedUnits())
            {
                if (IsValid(Unit) && Unit->GetTeam() == ETeam::Enemy) SpawnedClasses.Add(FSoftClassPath(Unit->GetClass()));
            }
            if (PreviewClasses.IsEmpty() || SpawnedClasses != PreviewClasses) return End(TEXT("중급 카드와 실제 적의 종류 또는 배치 순서가 다릅니다."));
            if (bRetried) return End();
            Test->AddInfo(FString::Printf(TEXT("[StandalonePVE] LoadingPeakMs=%.2f SpawnPeakMs=%.2f CheckpointFrameMs=%.2f SpawnFrames=%d Units=%d"),
                LoadingPeak * 1000.0, SpawnPeak * 1000.0, CheckpointFrame * 1000.0, SpawnFrames, SpawnedCount));
            Test->AddInfo(FString::Printf(TEXT("[StandalonePVE] RequestToFirstActionSyncLoads=%d"), SyncLoads.Num()));
            if (!SyncLoads.IsEmpty()) Test->AddInfo(TEXT("[StandalonePVE] EntryPackages=") + FString::Join(SyncLoads, TEXT(", ")));
            const int32 Frames = EntryFrames.Intervals.Num() + ActionFrames.Intervals.Num();
            Test->AddInfo(FString::Printf(TEXT("[StandalonePVE] EntryMs=%.2f FirstActionMs=%.2f EntryPeakFrameMs=%.2f ActionPeakFrameMs=%.2f Frames=%d Skill=%s"),
                (CombatReady - Requested) * 1000.0, (FirstAction - Requested) * 1000.0, EntryFrames.Peak * 1000.0, ActionFrames.Peak * 1000.0, Frames, *FirstSkill.ToString()));
            EntryFrames.Report(*Test, TEXT("Entry"));
            ActionFrames.Report(*Test, TEXT("Action"));
            if (Scenario == EScenario::PveEntry)
            {
                TArray<FString> Roster;
                for (const auto& Member : Run->GetPartyMembers()) if (Member.bCreated) Roster.Add(Member.ClassId.ToString());
                for (const auto& Enemy : PreviewClasses) Roster.Add(Enemy.ToString());
                FIntPoint Size;
                Controller->GetViewportSize(Size.X, Size.Y);
                Trace.Save(*Test, RunId, Size, FString::Join(Roster, TEXT("|")), FirstSkill, SyncLoads);
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("ProjectAResultPortraits"))) CheckRestoredPortraits();
            return End();
        }

        void CheckRestoredPortraits()
        {
            // Serialize an actual party report after timing ends. Clear the photo cache so the test cannot reuse the live meter.
            // 측정 종료 후 실제 출전 명단을 직렬화합니다. 실시간 미터의 사진을 재사용할 수 없도록 캐시를 비웁니다.
            URunSaveGame* Save = NewObject<URunSaveGame>();
            Save->CombatReport = Controller->GetRoundCoordinator()->GetCombatReport();
            TArray<uint8> Bytes;
            if (!Test->TestTrue(TEXT("결과 저장 직렬화"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return;
            URunSaveGame* Loaded = Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
            if (!Test->TestNotNull(TEXT("결과 저장 읽기"), Loaded)) return;
            const FCombatReport& Report = Loaded->CombatReport;
            if (!Test->TestEqual(TEXT("플레이어 전원의 촬영 정보 저장"), Report.Portraits.Num(), PartySize)) return;
            UCombatPortraitSubsystem* Studio = Controller->GetGameInstance()->GetSubsystem<UCombatPortraitSubsystem>();
            Studio->PrepareResult(FCombatReport());
            Studio->PrepareResult(Report);
            UImage* Image = NewObject<UImage>();
            TSet<UObject*> Faces;
            for (const FCombatReportPortrait& Entry : Report.Portraits)
            {
                if (!Test->TestTrue(TEXT("유효한 명단 순서"), Report.Units.IsValidIndex(Entry.UnitIndex))) return;
                Studio->Apply(Image, Report.Units[Entry.UnitIndex], Entry.UnitIndex, 128.f);
                UTextureRenderTarget2D* Photo = Cast<UTextureRenderTarget2D>(Image->GetBrush().GetResourceObject());
                if (!Test->TestNotNull(TEXT("결과창이 기본 아이콘 대신 촬영한 캐릭터를 표시"), Photo)) return;
                Faces.Add(Photo);
            }
            Test->TestEqual(TEXT("캐릭터마다 개별 렌더 타깃 복원"), Faces.Num(), PartySize);
            Test->AddInfo(FString::Printf(TEXT("[ResultPortraits] Restored=%d"), Faces.Num()));
        }

        bool Cleanup()
        {
            if (SyncLoadHandle.IsValid()) FCoreDelegates::OnSyncLoadPackage.Remove(SyncLoadHandle);
            if (FrameHandle.IsValid()) FCoreDelegates::OnEndFrame.Remove(FrameHandle);
            if (!RunId.IsValid()) return true;
            if (Run.IsValid() && Run->GetRunIdentity().RunId == RunId
                && Controller.IsValid())
            {
                UWorld* World = Controller->GetWorld();
                const AGameplayGameModeBase* Mode = World ? World->GetAuthGameMode<AGameplayGameModeBase>() : nullptr;
                if (Mode && Mode->GetEncounterManager()) Mode->GetEncounterManager()->ShutdownGameplay();
            }
            // The run ID establishes ownership and the storage token guards against replacement during cleanup.
            // 진행 식별자로 테스트 소유권을 확인하고 정리 중 교체된 파일은 저장 토큰으로 보호합니다.
            if (!SlotExists(Slot)) return true;
            FText Error;
            FString Token;
            const URunSaveGame* Save = Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error, &Token));
            if (!Save || Save->Identity.RunId != RunId) return false;
            return FRunCheckpointStorage::DeleteIfUnchanged(Slot, Token, Error) && !SlotExists(Slot);
        }

        bool End(const FString& Error = FString())
        {
            if (!Error.IsEmpty()) Test->AddError(Error);
            if (!Cleanup()) Test->AddError(FString::Printf(TEXT("테스트 저장 파일의 소유권 확인 또는 정리에 실패했습니다. %s"), *Slot));
            bFinished = true;
            return true;
        }

        FAutomationTestBase* Test;
        FString Slot;
        EScenario Scenario;
        int32 PartySize;
        FGuid RunId;
        TWeakObjectPtr<UWorld> PlacedWorld;
        TWeakObjectPtr<URunStateSubsystem> Run;
        TWeakObjectPtr<AGameplayPlayerController> Controller;
        EStage Stage = EStage::Menu;
        FDelegateHandle FrameHandle;
        FDelegateHandle SyncLoadHandle;
        TArray<FString> SyncLoads;
        int32 SpawnedCount = 0;
        TOptional<FScopedCVar<float>> SpawnBudget;
        TArray<TWeakObjectPtr<AUnitBase>> CancelledUnits;
        bool bAbortRequested = false;
        bool bRetried = false;
        int32 SpawnFrames = 0;
        double LoadingPeak = 0.0;
        double SpawnPeak = 0.0;
        double CheckpointFrame = 0.0;
        double Started = FPlatformTime::Seconds();
        double Requested = 0.0;
        double LastFrame = 0.0;
        double CombatReady = 0.0;
        double FirstAction = 0.0;
        FFrameWindow EntryFrames;
        FFrameWindow ActionFrames;
        FEntryTrace Trace;
        uint32 PendingPSOs = 0;
        FName FirstSkill;
        double PreviewStarted = 0.0;
        uint64 PreviewFrame = 0;
        TArray<FPreviewUnit> OpponentPreviews;
        TArray<FPreviewUnit> AllyPreviews;
        TArray<FSoftClassPath> PreviewClasses;
        bool bFinished = false;
    };

    bool Start(FAutomationTestBase& Test, EScenario Scenario)
    {
        const TCHAR* Args = FCommandLine::Get();
        const bool bStandalone = !GIsEditor && !FPlatformProperties::RequiresCookedData()
            && FParse::Param(Args, TEXT("game"))
            && FParse::Param(Args, TEXT("Windowed"))
            && FParse::Param(Args, TEXT("ProjectAReviewLeftMonitor"))
            && !FParse::Param(Args, TEXT("ProjectAPrototypeRun"));
        if (!Test.TestTrue(TEXT("왼쪽 모니터의 독립 실행 게임 창이 필요합니다."), bStandalone)) return false;
        const FString Prefix = TEXT("ProjectA_Automation_Entry_");
        FString Slot;
        FGuid Id;
        const bool bIsolated = FParse::Value(Args, TEXT("ProjectASaveSlot="), Slot)
            && Slot.StartsWith(Prefix, ESearchCase::CaseSensitive)
            && FGuid::ParseExact(Slot.Mid(Prefix.Len()), EGuidFormats::Digits, Id)
            && Id.IsValid()
            && FRunCheckpointStorage::IsSafeSlotName(Slot)
            && URunStateSubsystem::ResolveCheckpointSlot(Args) == Slot;
        if (!Test.TestTrue(TEXT("새 UUID가 붙은 전용 슬롯이 필요합니다."), bIsolated)) return false;
        if (!Test.TestFalse(TEXT("기존 저장 파일을 보존하고 검증을 중단합니다."), SlotExists(Slot))) return false;
        int32 PartySize = 4;
        FString RequestedSize;
        if (Scenario == EScenario::PvpPortraits && FParse::Value(Args, TEXT("PvpPortraitPartySize="), RequestedSize))
        {
            const bool bValidSize = LexTryParseString(PartySize, *RequestedSize) && FMath::IsWithinInclusive(PartySize, 1, 4);
            if (!Test.TestTrue(TEXT("PvP 초상화 검사의 파티 인원은 1명에서 4명까지입니다."), bValidSize)) return false;
        }
        ADD_LATENT_AUTOMATION_COMMAND(FEntryCommand(&Test, Slot, Scenario, PartySize));
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPveFrameWindowTest, "ProjectA.Encounter.PveFrameWindow", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPveFrameWindowTest::RunTest(const FString& Parameters)
{
    StandaloneEntry::FFrameWindow Window;
    TestEqual(TEXT("첫 행동이 진입 프레임에 시작하면 이후 표본이 없음"), Window.Percentile95(), 0.0);
    Window.Record(0.100, 0.174, 11, 3);
    TestEqual(TEXT("단일 표본의 백분위"), Window.Percentile95(), 0.100);
    Window.Record(1.0 / 30.0, 0.208, 3, 1);
    for (int32 Index = 1; Index <= 18; ++Index) Window.Record(0.010, 0.208 + Index * 0.010, 0, 0);
    TestEqual(TEXT("20개 표본에서 95백분위는 19번째"), Window.Percentile95(), 1.0 / 30.0);
    TestEqual(TEXT("경계값은 초과 프레임에서 제외"), Window.OverThirtyFpsBudget, 1);
    TestEqual(TEXT("초과한 시간만 합산"), Window.Excess, 0.100 - 1.0 / 30.0);
    TestEqual(TEXT("최장 프레임 길이"), Window.Peak, 0.100);
    TestEqual(TEXT("최장 프레임 종료 시점"), Window.PeakAt, 0.174);
    TestEqual(TEXT("최장 프레임 직전 대기열"), Window.PendingBeforePeak, 11u);
    TestEqual(TEXT("최장 프레임 직후 대기열"), Window.PendingAfterPeak, 3u);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPackagedPveEntryTest, "ProjectA.Package.PveEntry", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPackagedPveEntryTest::RunTest(const FString& Parameters)
{
    FString Slot;
    if (!ResolvePackagedTargetSlot(*this, Slot)) return false;
    if (!TestTrue(TEXT("왼쪽 모니터에 표시할 패키지 창이 필요합니다."), FParse::Param(FCommandLine::Get(), TEXT("Windowed")))) return false;
    if (!TestFalse(TEXT("기존 패키지 저장 파일을 보존하고 검증을 중단합니다."), StandaloneEntry::SlotExists(Slot))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(StandaloneEntry::FEntryCommand(this, Slot, StandaloneEntry::EScenario::PveEntry, 4));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStandalonePveEntryTest, "ProjectA.Standalone.PveEntry", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FStandalonePveEntryTest::RunTest(const FString& Parameters)
{
    return StandaloneEntry::Start(*this, StandaloneEntry::EScenario::PveEntry);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStandalonePveCancelSpawnTest, "ProjectA.Standalone.PveCancelSpawn", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FStandalonePveCancelSpawnTest::RunTest(const FString& Parameters)
{
    return StandaloneEntry::Start(*this, StandaloneEntry::EScenario::PveCancelSpawn);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStandalonePartyBackTest, "ProjectA.Standalone.PartyBack", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FStandalonePartyBackTest::RunTest(const FString& Parameters)
{
    return StandaloneEntry::Start(*this, StandaloneEntry::EScenario::PartyBack);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStandaloneNewGameSaveRetryTest, "ProjectA.Standalone.NewGameSaveRetry", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FStandaloneNewGameSaveRetryTest::RunTest(const FString& Parameters)
{
    return StandaloneEntry::Start(*this, StandaloneEntry::EScenario::NewGameSaveRetry);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStandaloneTownInterfaceTest, "ProjectA.Standalone.TownInterface", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FStandaloneTownInterfaceTest::RunTest(const FString& Parameters)
{
    return StandaloneEntry::Start(*this, StandaloneEntry::EScenario::TownInterface);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStandalonePvePortraitsTest, "ProjectA.Standalone.PvePortraits", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FStandalonePvePortraitsTest::RunTest(const FString& Parameters)
{
    return StandaloneEntry::Start(*this, StandaloneEntry::EScenario::PvePortraits);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStandalonePvpPortraitsTest, "ProjectA.Standalone.PvpPortraits", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FStandalonePvpPortraitsTest::RunTest(const FString& Parameters)
{
    return StandaloneEntry::Start(*this, StandaloneEntry::EScenario::PvpPortraits);
}

#endif
