#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/CameraActor.h"
#include "Components/Border.h"
#include "Components/BoxComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Controller/GameplayPlayerController.h"
#include "Editor.h"
#include "Engine/Brush.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "GameFramework/Volume.h"
#include "Engine/LevelStreaming.h"
#include "EngineUtils.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Town/TownBuilding.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Slate/SceneViewport.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/Gameplay/RunEncounterWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#include "UnrealClient.h"

namespace ProjectATownThemeTests
{
// Streams every registered town theme into a real PIE Core/Town and checks what the overview camera shows.
// Every shop, the encounter site, quest NPC, exit, inn and first town's chief must each receive clicks and have separate labels.
// 등록된 모든 마을 테마를 실제 PIE Core/Town에 스트리밍하고 전경 카메라가 보여 주는 내용을 검사합니다.
// 상점·인카운터 장소·퀘스트 NPC·출구·여관과 첫 마을의 촌장이 각자 클릭을 받고 이름표가 서로 떨어져 있어야 합니다.
class FTownThemeLevelsPIE : public IAutomationLatentCommand
{
public:
    explicit FTownThemeLevelsPIE(FAutomationTestBase* InTest, FIntPoint InOverviewSize = FIntPoint::ZeroValue) : Test(InTest), OverviewSize(InOverviewSize) {}

    virtual bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Stage == 0)
        {
            TSet<FGameplayTag> Registered;
            FString SelectedTheme;
            FParse::Value(FCommandLine::Get(), TEXT("ProjectATownTheme="), SelectedTheme);
            for (const TSoftObjectPtr<UTownThemeDataAsset>& Entry : GetDefault<UProjectATownSettings>()->Themes)
            {
                UTownThemeDataAsset* Theme = Entry.LoadSynchronous();
                if (!Check(Theme && Theme->TownTag.IsValid(), Entry.ToString() + TEXT(" 테마와 마을 태그를 읽는다."))) continue;
                if (!Check(!Registered.Contains(Theme->TownTag), Theme->TownTag.ToString() + TEXT(" 테마가 한 번만 등록된다."))) continue;
                Registered.Add(Theme->TownTag);
                if (SelectedTheme.IsEmpty() || Theme->TownTag.ToString() == SelectedTheme) Themes.Emplace(Theme);
            }
            if (!Check(!Themes.IsEmpty(), TEXT("검사할 마을 테마가 등록되어 있어야 합니다. ") + SelectedTheme)) return true;
            TArray<FRunTownDefinition> ActiveTowns;
            FText Error;
            if (!RunTownLayout::LoadDefinitions(ActiveTowns, Error))
            {
                Test->AddError(Error.ToString());
                return true;
            }
            for (const FRunTownDefinition& Town : ActiveTowns) Check(Registered.Contains(Town.TownTag), Town.TownName.ToString() + TEXT(" 활성 마을의 테마가 등록되어 있다."));
            Settings.Reset(NewObject<ULevelEditorPlaySettings>());
            Settings->SetPlayNumberOfClients(1);
            Settings->SetPlayNetMode(EPlayNetMode::PIE_Standalone);
            if (OverviewSize != FIntPoint::ZeroValue)
            {
                Settings->NewWindowWidth = OverviewSize.X;
                Settings->NewWindowHeight = OverviewSize.Y;
                Settings->SetClientWindowSize(OverviewSize);
            }
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Core/Town");
            GEditor->RequestPlaySession(Params);
            Started = Now;
            Stage = 1;
            return false;
        }
        if (Stage == 9) return GEditor->PlayWorld == nullptr;
        if (Now - Started > 900.0)
        {
            Check(false, FString::Printf(TEXT("Town theme review timed out at theme %d stage %d."), ThemeIndex, Stage));
            return End();
        }
        UWorld* World = GEditor->PlayWorld;
        APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
        UTownLevelSubsystem* Towns = World ? World->GetSubsystem<UTownLevelSubsystem>() : nullptr;
        if (!Controller || !Towns) return false;
        if (ThemeIndex >= Themes.Num())
        {
            Towns->HideTown();
            return End();
        }
        const UTownThemeDataAsset* Theme = Themes[ThemeIndex].Get();
        if (Stage == 1)
        {
            if (!Towns->ShowTown(Theme->TownTag)) return false;
            // PIE can reuse the previous window geometry. Resize the live viewport after the first town has bound its camera.
            // PIE가 이전 창 크기를 재사용할 수 있어 첫 마을 카메라 연결 후 실제 뷰포트 크기를 지정합니다.
            if (ThemeIndex == 0 && OverviewSize != FIntPoint::ZeroValue)
            {
                UGameViewportClient* Client = World->GetGameViewport();
                FSceneViewport* Viewport = Client ? Client->GetGameViewport() : nullptr;
                if (!Check(Viewport != nullptr, TEXT("마을 검사 뷰포트를 찾는다."))) return End();
                Viewport->SetFixedViewportSize(OverviewSize.X, OverviewSize.Y);
            }
            ACameraActor* Overview = nullptr;
            for (TActorIterator<ACameraActor> It(World); It; ++It)
            {
                if (It->ActorHasTag(TEXT("TownOverview")) && It->ActorHasTag(Theme->TownTag.GetTagName())) Overview = *It;
            }
            if (!Check(Overview != nullptr, Theme->TownTag.ToString() + TEXT(" streams an overview camera tagged TownOverview and its theme."))) return End();
            Controller->SetViewTarget(Overview);
            Shown = Now;
            Stage = 2;
            return false;
        }
        // Give streaming textures and the camera a moment before projecting and capturing.
        // 투영과 캡처 전에 텍스처 스트리밍과 카메라가 자리 잡을 시간을 줍니다.
        if (Stage == 2)
        {
            const bool bOverviewOnly = OverviewSize != FIntPoint::ZeroValue;
            if (Now - Shown < (bOverviewOnly ? 0.25 : 4.0)) return false;
            Review(World, Controller, *Theme);
            if (bOverviewOnly) return Advance();
            const FString Key = FPaths::GetBaseFilename(Theme->GetPathName()).Replace(TEXT("DA_TownTheme_"), TEXT(""));
            const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/TownThemes") / Key / TEXT("Game.png"));
            IFileManager::Get().Delete(*Path, false, true, true);
            // The game viewport captures the world only: without a Run the HUD shows the start-from-menu notice over it.
            // 게임 뷰포트가 월드만 캡처하며 Run이 없으면 HUD가 메뉴 시작 안내로 화면을 덮기 때문입니다.
            FScreenshotRequest::RequestScreenshot(Path, false, false);
            Test->AddInfo(TEXT("Game camera capture: ") + Path);
            Shown = Now;
            Stage = 3;
            return false;
        }
        if (Stage == 3)
        {
            if (Now - Shown < 2.0) return false;
            Stage = 4;
            return false;
        }
        // The town's combat level replaces the town around the fixed grid and is seen through the combat camera.
        // 마을 전투 레벨이 고정 그리드 주변에서 마을을 대신하며 전투 카메라로 봅니다.
        if (Stage == 4)
        {
            if (!Check(!Theme->CombatLevel.IsNull(), Theme->TownTag.ToString() + TEXT(" has a baked combat level."))) return Advance();
            if (!Towns->ShowCombatArena(Theme->TownTag)) return false;
            ACombatArena* Arena = nullptr;
            for (TActorIterator<ACombatArena> It(World); It; ++It) Arena = *It;
            if (!Check(Arena && IsValid(Arena->CameraAnchor), TEXT("Core/Town places a combat arena with a camera anchor."))) return End();
            Controller->SetViewTarget(Arena->CameraAnchor);
            Shown = Now;
            Stage = 5;
            return false;
        }
        if (Stage == 5)
        {
            if (Now - Shown < 4.0) return false;
            ReviewArena(World, *Theme, Towns->IsCombatArenaShown());
            const FString Key = FPaths::GetBaseFilename(Theme->GetPathName()).Replace(TEXT("DA_TownTheme_"), TEXT(""));
            const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/TownThemes") / Key / TEXT("Combat.png"));
            IFileManager::Get().Delete(*Path, false, true, true);
            FScreenshotRequest::RequestScreenshot(Path, false, false);
            Test->AddInfo(TEXT("Combat camera capture: ") + Path);
            Shown = Now;
            Stage = 6;
            return false;
        }
        if (Now - Shown < 2.0) return false;
        Towns->HideCombatArena();
        return Advance();
    }

private:
    void Review(UWorld* World, APlayerController* Controller, const UTownThemeDataAsset& Theme)
    {
        const FString Name = Theme.TownTag.ToString();
        int32 SizeX = 0;
        int32 SizeY = 0;
        Controller->GetViewportSize(SizeX, SizeY);
        if (!Check(SizeX > 0 && SizeY > 0, Name + TEXT(" has a PIE viewport to project into."))) return;
        if (OverviewSize != FIntPoint::ZeroValue) Check(FIntPoint(SizeX, SizeY) == OverviewSize, Name + TEXT(" 요청한 해상도에서 검사한다."));
        TArray<ATownBuilding*> Buildings;
        const AActor* Overview = Controller->GetViewTarget();
        for (TActorIterator<ATownBuilding> It(World); It; ++It)
        {
            if (It->BelongsToTown(Theme.TownTag)) Buildings.Add(*It);
            else if (Overview && It->GetLevel() == Overview->GetLevel()) Check(false, Name + TEXT(" 전경 레벨에 다른 마을의 건물이 있다. ") + It->GetActorNameOrLabel());
        }
        TSet<int32> Slots;
        int32 Quests = 0;
        int32 Exits = 0;
        int32 Inns = 0;
        int32 Chiefs = 0;
        int32 Sites = 0;
        // The mercenary guild occupies the closed shop slot. Only towns with a dedicated menu can omit the event site.
        // 닫힌 상점 자리에는 용병 길드가 있으며 사건 메뉴가 있는 마을만 별도 사건 장소를 생략할 수 있습니다.
        constexpr int32 ExpectedShops = RunTownLayout::SlotCount - 1;
        const int32 ExpectedChiefs = Theme.TownTag == RunTownLayout::GetBasicTownTag() ? 1 : 0;
        AGameplayPlayerController* Gameplay = Cast<AGameplayPlayerController>(Controller);
        Check(Gameplay != nullptr, Name + TEXT(" 마을 컨트롤러를 사용한다."));
        const bool bEventMenu = Gameplay && Gameplay->UsesTownEventMenu(Theme.TownTag);
        const int32 ExpectedSites = RunTownEncounters::FindInTown(Theme.TownTag).IsEmpty() || bEventMenu ? 0 : 1;
        const FArrayProperty* HighlightProperty = FindFProperty<FArrayProperty>(ATownBuilding::StaticClass(), TEXT("HighlightActors"));
        TArray<TPair<FString, FVector2D>> Labels;
        for (ATownBuilding* Building : Buildings)
        {
            const FString Label = Name + TEXT(" ") + Building->GetActorNameOrLabel();
            const int32 Roles = Building->IsDeparture() + Building->IsQuestGiver() + Building->IsInn() + Building->IsVillageChief() + Building->IsEncounterSite();
            Check(Roles <= 1, Label + TEXT(" 한 액터에 여러 역할을 겹치지 않는다."));
            Exits += Building->IsDeparture();
            Quests += Building->IsQuestGiver();
            Inns += Building->IsInn();
            Chiefs += Building->IsVillageChief();
            Sites += Building->IsEncounterSite();
            if (Gameplay && Building->IsEncounterSite()) Check(Gameplay->FindTownEncounterSite(Theme.TownTag) == Building, Label + TEXT(" 인카운터 장소를 찾는다."));
            if (Roles == 0)
            {
                const int32 Slot = Building->GetSlotIndex();
                bool bAlreadyUsed = false;
                Slots.Add(Slot, &bAlreadyUsed);
                Check(Slot >= 0 && Slot < RunTownLayout::SlotCount, Label + TEXT(" 상점 슬롯이 유효하다."));
                Check(!bAlreadyUsed, Label + TEXT(" owns a unique shop slot."));
                if (Gameplay) Check(Gameplay->FindTownBuilding(Theme.TownTag, Slot) == Building, Label + TEXT(" 상점 검색이 해당 슬롯의 상점을 반환한다."));
            }
            const bool bHighlighted = HighlightProperty && FScriptArrayHelper(HighlightProperty, HighlightProperty->ContainerPtrToValuePtr<void>(Building)).Num() > 0;
            Check(bHighlighted, Label + TEXT(" has baked HighlightActors for the focus outline."));
            // The label point and the click volume centre must both be on screen inside a small margin.
            // 이름표 지점과 클릭 범위 중심이 작은 여백 안쪽 화면에 있어야 합니다.
            FVector2D LabelScreen = FVector2D::ZeroVector;
            const bool bLabel = Controller->ProjectWorldLocationToScreen(Building->GetLabelLocation(), LabelScreen);
            Check(bLabel && LabelScreen.X > SizeX * 0.04 && LabelScreen.X < SizeX * 0.96 && LabelScreen.Y > SizeY * 0.05 && LabelScreen.Y < SizeY * 0.95, Label + TEXT(" label is on screen."));
            Labels.Emplace(Label, LabelScreen);
            const UBoxComponent* Box = Building->FindComponentByClass<UBoxComponent>();
            FVector2D ClickScreen = FVector2D::ZeroVector;
            if (!Check(Box && Controller->ProjectWorldLocationToScreen(Box->Bounds.Origin, ClickScreen), Label + TEXT(" click volume projects to the screen."))) continue;
            FVector Origin;
            FVector Direction;
            if (!Check(ClickScreen.X >= 0 && ClickScreen.X < SizeX
                && ClickScreen.Y >= 0 && ClickScreen.Y < SizeY, Label + TEXT(" 클릭 지점이 화면 안에 있다."))) continue;
            if (!Check(Controller->DeprojectScreenPositionToWorld(ClickScreen.X, ClickScreen.Y, Origin, Direction), Label + TEXT(" 클릭 지점을 월드에 역투영한다."))) continue;
            const FVector End = Origin + Direction * 200000.f;
            ATownBuilding* Nearest = nullptr;
            float NearestDistance = TNumericLimits<float>::Max();
            for (ATownBuilding* Other : Buildings)
            {
                float Distance = 0.f;
                if (Other->TraceClick(Origin, End, Distance) && Distance < NearestDistance)
                {
                    Nearest = Other;
                    NearestDistance = Distance;
                }
            }
            Check(Nearest == Building, Label + TEXT(" wins the click at its own screen point (no other volume in front)."));
        }
        Test->TestEqual(Name + TEXT(" 상점 슬롯 수"), Slots.Num(), ExpectedShops);
        Test->TestEqual(Name + TEXT(" 인카운터 장소 수"), Sites, ExpectedSites);
        Test->TestEqual(Name + TEXT(" 퀘스트 NPC 수"), Quests, 1);
        Test->TestEqual(Name + TEXT(" 출구 수"), Exits, 1);
        Test->TestEqual(Name + TEXT(" 여관 수"), Inns, 1);
        Test->TestEqual(Name + TEXT(" 촌장 수"), Chiefs, ExpectedChiefs);
        Test->TestEqual(Name + TEXT(" 독립 클릭 대상 수"), Buildings.Num(), ExpectedShops + ExpectedSites + 3 + ExpectedChiefs);
        if (Gameplay) ReviewNameplates(Gameplay, Theme.TownTag, Buildings.Num(), ExpectedChiefs);
        // Use the widget DPI scale for the design-space clearance, including width-limited windows.
        // 가로가 좁은 창에서도 위젯 DPI 배율로 디자인 기준 간격을 검사합니다.
        const double Scale = UWidgetLayoutLibrary::GetViewportScale(Controller);
        for (int32 A = 0; A < Labels.Num(); ++A)
        {
            for (int32 B = A + 1; B < Labels.Num(); ++B)
            {
                const FVector2D Delta = (Labels[A].Value - Labels[B].Value).GetAbs();
                Check(Delta.X > 200.0 * Scale || Delta.Y > 44.0 * Scale, Labels[A].Key + TEXT(" and ") + Labels[B].Key + TEXT(" labels do not overlap."));
            }
        }
        Test->AddInfo(FString::Printf(TEXT("%s reviewed %d town actors in a %dx%d viewport."), *Name, Buildings.Num(), SizeX, SizeY));
    }

    // Bind the real overview to a detached widget so the camera captures remain free of test data.
    // 실제 전경 위젯에 테스트 방문을 연결하되 화면에는 추가하지 않아 카메라 캡처에 테스트 데이터가 남지 않습니다.
    void ReviewNameplates(AGameplayPlayerController* Controller, FGameplayTag TownTag, int32 BuildingCount, int32 ExpectedChiefs)
    {
        const FString Name = TownTag.ToString();
        UClass* WidgetClass = LoadClass<URunEncounterWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_RunEncounterWidget.WBP_RunEncounterWidget_C"));
        URunEncounterWidget* Screen = WidgetClass ? CreateWidget<URunEncounterWidget>(Controller, WidgetClass) : nullptr;
        if (!Check(Screen != nullptr, Name + TEXT(" 마을 전경 위젯을 생성한다."))) return;
        const TSharedRef<SWidget> Slate = Screen->TakeWidget();
        FGameplayViewState View;
        View.Phase = ERunPhase::EncounterChoice;
        View.bPveQuestAvailable = true;
        View.EncounterProgress.SchemaVersion = FRunEncounterProgress::TownSchemaVersion;
        View.EncounterProgress.TownTag = TownTag;
        for (const RunTownEncounters::FEncounter* Encounter : RunTownEncounters::FindInTown(TownTag)) View.TownEncounters.Add(Encounter->Id);
        const TCHAR* ShopNames[] = { TEXT("무기상점"), TEXT("투구상점"), TEXT("액세서리상점"), TEXT("갑옷상점"), TEXT("물약 상점"), TEXT("장갑상점"), TEXT("신발상점") };
        static_assert(UE_ARRAY_COUNT(ShopNames) == RunTownLayout::SlotCount);
        for (int32 Index = 0; Index < RunTownLayout::SlotCount; ++Index)
        {
            FRunEncounterOffer& Offer = View.EncounterProgress.Offers.AddDefaulted_GetRef();
            Offer.EncounterId = FName(*FString::Printf(TEXT("TestShop_%d"), Index));
            Offer.DisplayName = FText::FromString(ShopNames[Index]);
        }
        Screen->RefreshEncounter(View, true, true);
        Screen->ForceLayoutPrepass();
        const UWidget* MenuSlot = Screen->GetWidgetFromName(TEXT("TownEventsSize"));
        const UWidget* MenuButton = Screen->GetWidgetFromName(TEXT("Button_TownEvents"));
        const UWidget* Bar = Screen->GetWidgetFromName(TEXT("DungeonChoiceBar"));
        if (!Check(MenuSlot && MenuButton && Bar, Name + TEXT(" 전용 사건 메뉴가 연결된다."))) return;
        const bool bMenu = !View.TownEncounters.IsEmpty() && Controller->UsesTownEventMenu(TownTag);
        Test->TestEqual(Name + TEXT(" 담당자가 없는 메뉴 지정 마을만 사건 버튼을 표시한다."), MenuSlot->IsVisible(), bMenu);
        if (bMenu) Check(Bar->IsVisible() && MenuButton->IsVisible(), Name + TEXT(" 사건 버튼과 하단 패널이 함께 보인다."));
        const FVector2D ViewSize = UWidgetLayoutLibrary::GetViewportSize(Controller) / UWidgetLayoutLibrary::GetViewportScale(Controller);
        const UCanvasPanel* Canvas = Cast<UCanvasPanel>(Screen->GetWidgetFromName(TEXT("TownLabelCanvas")));
        if (!Check(Canvas && Canvas->IsVisible(), Name + TEXT(" 마을 이름표를 표시한다."))) return;
        int32 Visible = 0;
        const FString ServiceName = TownTag == RunTownLayout::GetHotSpringTownTag() ? TEXT("온천") : TEXT("여관");
        int32 Inns = 0;
        int32 Chiefs = 0;
        for (UWidget* Child : Canvas->GetAllChildren())
        {
            if (!Child || !Child->IsVisible()) continue;
            ++Visible;
            const UUserWidget* Plate = Cast<UUserWidget>(Child);
            const UTextBlock* Text = Plate ? Cast<UTextBlock>(Plate->GetWidgetFromName(TEXT("NameplateText"))) : nullptr;
            if (!Check(Text && Text->IsVisible(), Name + TEXT(" 이름표 글자가 보인다."))) continue;
            const FString Title = Text->GetText().ToString();
            const UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Child->Slot);
            if (!Check(Slot != nullptr, Name + TEXT(" 이름표 캔버스 슬롯을 찾는다."))) continue;
            const FVector2D Size = Child->GetDesiredSize();
            const FVector2D Corner = Slot->GetPosition() - Size * Slot->GetAlignment();
            Check(Size.X > 0 && Size.Y > 0
                && Corner.X >= 0 && Corner.Y >= 0
                && Corner.X + Size.X <= ViewSize.X && Corner.Y + Size.Y <= ViewSize.Y, Name + TEXT(" ") + Title + TEXT(" 이름표 전체가 화면 안에 있다."));
            const bool bInn = Title == ServiceName;
            if (!bInn && Title != TEXT("촌장")) continue;
            if (bInn) ++Inns;
            else ++Chiefs;
            const FString Label = Name + TEXT(" ") + Title;
            const UBorder* Border = Cast<UBorder>(Plate->GetWidgetFromName(TEXT("NameplateBorder")));
            Check(Border && Border->IsVisible()
                && Text->IsVisible(), Label + TEXT(" 이름표와 글자가 보인다."));
            const ATownBuilding* Building = Controller->FindTownService(TownTag, bInn);
            if (!Check(Building && Building->BelongsToTown(TownTag)
                && (bInn ? Building->IsInn() : Building->IsVillageChief()), Label + TEXT(" 현재 마을에서 역할에 맞는 건물을 찾는다."))) continue;
            FVector2D Position;
            Check(UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Controller, Building->GetLabelLocation(), Position, false)
                && Slot->GetPosition().Equals(Position, 1.0), Label + TEXT(" 이름표가 해당 건물 위에 있다."));
        }
        Test->TestEqual(Name + TEXT(" 화면에 표시된 이름표 수"), Visible, BuildingCount);
        Test->TestEqual(Name + TEXT(" ") + ServiceName + TEXT(" 이름표 수"), Inns, 1);
        Test->TestEqual(Name + TEXT(" 촌장 이름표 수"), Chiefs, ExpectedChiefs);
        if (bMenu)
        {
            View.TownEncounters.Reset();
            Screen->RefreshEncounter(View, true, true);
            Check(!MenuSlot->IsVisible(), Name + TEXT(" 이용할 사건이 없으면 사건 메뉴를 숨긴다."));
        }
    }

    void ReviewArena(UWorld* World, const UTownThemeDataAsset& Theme, bool bShown)
    {
        const FString Name = Theme.TownTag.ToString();
        if (!Check(bShown, Name + TEXT(" combat level is shown."))) return;
        const FName FloorTag = GetDefault<UProjectATownSettings>()->CombatFloorTag;
        int32 Floors = 0;
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            if (!It->ActorHasTag(FloorTag)) continue;
            ++Floors;
            Check(It->GetRootComponent() && !It->GetRootComponent()->IsVisible(), Name + TEXT(" hides the plain combat floor under its own ground."));
        }
        Check(Floors > 0, TEXT("Core/Town tags the plain combat floor with ") + FloorTag.ToString() + TEXT("."));
        // Scenery must not bring town click volumes or collision onto the battlefield.
        // 배경이 마을 클릭 범위나 충돌을 전장에 가져오면 안 됩니다.
        const FString Instance = TEXT("TownArena_") + Theme.TownTag.GetTagName().ToString().Replace(TEXT("."), TEXT("_"));
        const ULevel* Level = nullptr;
        for (const ULevelStreaming* Streaming : World->GetStreamingLevels())
        {
            if (Streaming && Streaming->IsLevelVisible() && Streaming->GetWorldAssetPackageName().Contains(Instance)) Level = Streaming->GetLoadedLevel();
        }
        if (!Check(Level != nullptr, Name + TEXT(" combat level instance is loaded."))) return;
        int32 Meshes = 0;
        for (const AActor* Actor : Level->Actors)
        {
            // Every level owns a default builder brush without geometry; it is not scenery.
            // 모든 레벨은 형상 없는 기본 빌더 브러시를 가지며 배경이 아닙니다.
            if (!Actor || (Actor->IsA<ABrush>() && !Actor->IsA<AVolume>())) continue;
            Check(!Actor->IsA<ATownBuilding>() && !Actor->IsA<ACameraActor>(), Name + TEXT(" combat level has no town click volume or camera: ") + Actor->GetActorNameOrLabel());
            Actor->ForEachComponent<UPrimitiveComponent>(false, [&](const UPrimitiveComponent* Component)
            {
                Meshes += Component->IsA<UStaticMeshComponent>() ? 1 : 0;
                Check(Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision, Name + TEXT(" combat scenery has no collision: ") + Actor->GetActorNameOrLabel());
            });
        }
        Check(Meshes > 20, FString::Printf(TEXT("%s combat level keeps the town scenery (%d meshes)."), *Name, Meshes));
    }

    bool Advance()
    {
        ++ThemeIndex;
        Stage = 1;
        return false;
    }

    bool Check(bool bCondition, const FString& Message)
    {
        if (!bCondition) Test->AddError(Message);
        return bCondition;
    }

    bool End()
    {
        if (GEditor->PlayWorld) GEditor->RequestEndPlayMap();
        Stage = 9;
        return false;
    }

    FAutomationTestBase* Test;
    FIntPoint OverviewSize;
    TArray<TStrongObjectPtr<UTownThemeDataAsset>> Themes;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    int32 Stage = 0;
    int32 ThemeIndex = 0;
    double Started = 0.0;
    double Shown = 0.0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownThemeLevelsPIETest, "ProjectA.Town.ThemeLevels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownThemeLevelsPIETest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<ProjectATownThemeTests::FTownThemeLevelsPIE>(this));
    return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FTownNameplatePIETest, "ProjectA.Town.Nameplates", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FTownNameplatePIETest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    Names.Add(TEXT("Narrow"));
    Commands.Add(TEXT("Narrow"));
    Names.Add(TEXT("Wide"));
    Commands.Add(TEXT("Wide"));
}

bool FTownNameplatePIETest::RunTest(const FString& Parameters)
{
    const FIntPoint Size = Parameters == TEXT("Narrow") ? FIntPoint(800, 742) : FIntPoint(1280, 720);
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<ProjectATownThemeTests::FTownThemeLevelsPIE>(this, Size));
    return true;
}

#endif
