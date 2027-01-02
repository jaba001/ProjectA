#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RunEncounterPIEHelpers.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Overlay.h"
#include "UI/Combat/CombatMeterWidget.h"
#include "UI/Combat/CombatAnalysisWidget.h"
#include "TodoReviewWindowPlacement.h"
#include "Algo/AllOf.h"
#include "Algo/Compare.h"
#include "Animation/AnimMontage.h"
#include "AbilitySystemComponent.h"
#include "Combat/CombatManager.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/Encounter/CombatArena.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Game/GameModes/CombatDebugGameMode.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunWeaponActives.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/SViewport.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/RunRewardTestHelpers.h"
#include "UI/Gameplay/InventoryNoticeWidget.h"
#include "UI/Gameplay/EncounterResultWidget.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/RunMapWidget.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"
#include "UObject/StrongObjectPtr.h"

namespace ProjectARunRoundTests
{
template <typename T>
T* Screen(AGameplayPlayerController* Controller)
{
    TArray<UUserWidget*> Widgets;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(Controller, Widgets, T::StaticClass(), false);
    for (UUserWidget* Widget : Widgets)
    {
        T* Typed = Cast<T>(Widget);
        if (Typed && Typed->GetOwningPlayer() == Controller && Typed->IsActivated()) return Typed;
    }
    return nullptr;
}

// Exercise authored encounters through independent PIE NetDrivers and original participant accounts.
// 별도 PIE NetDriver와 원래 참가자 계정으로 작성된 인카운터를 실행합니다.
class FRunRoundPIE : public IAutomationLatentCommand
{
public:
    enum class EGoal
    {
        Run, SwordHit, Inventory, Town
    };

    FRunRoundPIE(FAutomationTestBase* InTest, int32 InCount, EGoal Goal = EGoal::Run)
        : Test(InTest), Count(InCount), Slot(TEXT("ProjectA_Automation_RunRound_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)),
          bSwordHitOnly(Goal == EGoal::SwordHit), bInventory(Goal == EGoal::Inventory), bTown(Goal == EGoal::Town)
    {
    }

    virtual bool Update() override
    {
        if (Started == 0.0) Started = FPlatformTime::Seconds();
        if (Stage == 9)
        {
            if (FPlatformTime::Seconds() - Started > 30.0)
            {
                Test->AddError(TEXT("PIE worlds did not close after the Run test."));
                return true;
            }
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                if (Context.WorldType == EWorldType::PIE) return false;
            }
            if (UGameplayStatics::DoesSaveGameExist(Slot, 0)) Test->TestTrue(TEXT("Remove only this test's isolated save."), UGameplayStatics::DeleteGameInSlot(Slot, 0));
            return true;
        }
        if (FPlatformTime::Seconds() - Started > 90.0)
        {
            Test->AddError(FString::Printf(TEXT("Run PIE count=%d stage=%d encounter=%d participant=%d timed out. %s"), Count, Stage, EncounterIndex, Active, *Status));
            return End();
        }
        if (Stage == 0)
        {
            // The map, reward and shop steps click real activated screens, and CommonUI never activates them without a renderer.
            // 지도·보상·상점 단계는 실제 활성 화면을 클릭하며 렌더러가 없으면 CommonUI가 화면을 활성화하지 않습니다.
            if (!bSwordHitOnly && !Check(FApp::CanEverRender(), TEXT("Run PIE screens need a renderer: run with -RenderOffscreen instead of -NullRHI."))) return true;
            Settings.Reset(DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            Settings->SetPlayNetMode(Count == 1 ? PIE_Standalone : PIE_ListenServer);
            Settings->SetPlayNumberOfClients(Count);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            Settings->NewWindowWidth = 1280;
            Settings->NewWindowHeight = 720;
            Settings->SetClientWindowSize(FIntPoint(1280, 720));
            if (!TodoReviewWindowPlacement::Configure(Test, Settings.Get())) return true;
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Core/Town");
            Params.StartLocation = FVector(0, 0, 300);
            GEditor->RequestPlaySession(Params);
            Advance(1);
            return false;
        }
        if (Stage == 1)
        {
            if (!Connect()) return false;
            if (!Initialize()) return End();
            Advance(2);
            return false;
        }
        if (!HostHandle.IsValid() || !IsValid(HostHandle->GetWorld()) || !IsValid(HostHandle->GetGameInstance()) || ClientHandles.ContainsByPredicate([](const TWeakObjectPtr<AGameplayPlayerController>& Client) { return !Client.IsValid() || !IsValid(Client->GetWorld()) || !IsValid(Client->GetGameInstance()); }))
        {
            Test->AddError(FString::Printf(TEXT("Run PIE count=%d stage=%d encounter=%d lost a participant controller or its PIE world."), Count, Stage, EncounterIndex + 1));
            return End();
        }
        URunStateSubsystem* Run = HostHandle->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
        if (!Check(IsValid(Run), TEXT("The active PIE host retains its Run subsystem."))) return End();
        if (bInventory) return CheckInventory(Run);
        if (bTown) return CheckTown(Run);
        if (Run->GetPhase() == ERunPhase::Defeat)
        {
            const int32 Living = Run->GetPartyMembers().FilterByPredicate([](const FRunPartyMember& Member) { return Member.bCreated && Member.CurrentHP > 0.0f; }).Num();
            Test->AddError(FString::Printf(TEXT("Run PIE count=%d stage=%d encounter=%d node=%s ended in defeat with %d living party members instead of the fixture victory."), Count, Stage, EncounterIndex + 1, *Run->GetCurrentNodeId().ToString(), Living));
            return End();
        }
        if (Stage == 2)
        {
            if (bSwordHitOnly)
            {
                // Use the same authoritative request as the map button without requiring a rendered widget for the hit check.
                // 적중 검사에는 렌더링된 위젯을 요구하지 않고 지도 버튼과 같은 권한 요청을 사용합니다.
                if (Run->GetPhase() != ERunPhase::Map) return false;
                const FRunNodeDefinition* Node = Run->GetNodes().FindByPredicate([Run](const FRunNodeDefinition& Candidate) { return Run->CanStartNode(Candidate.NodeId); });
                if (!Check(Node != nullptr, TEXT("The sword-active fixture has an eligible authored Run node."))) return End();
                Host->RequestStartNode(Node->NodeId);
                Advance(3);
                return false;
            }
            URunMapWidget* Map = Screen<URunMapWidget>(Host);
            if (!Map || Run->GetPhase() != ERunPhase::Map || !ClientsAt(ERunPhase::Map)) return false;
            UVerticalBox* Nodes = Cast<UVerticalBox>(Map->GetWidgetFromName(TEXT("NodeList")));
            if (!Nodes) return false;
            for (UWidget* Child : Nodes->GetAllChildren())
            {
                UGameplayActionButton* Node = Cast<UGameplayActionButton>(Child);
                if (!Node || !Node->GetIsEnabled()) continue;
                Node->OnClicked.Broadcast();
                Advance(3);
                return false;
            }
            return false;
        }
        ACombatRoundCoordinator* Round = Host->GetRoundCoordinator();
        if (Stage == 3)
        {
            if (!Round || Run->GetPhase() != ERunPhase::Combat) return false;
            if (!bPreparedCombatHP)
            {
                // The previous combat's finished session can outlive the node request, so wait for this encounter's own combat.
                // 이전 전투의 종료된 세션이 노드 요청 뒤에도 남을 수 있으므로 이번 인카운터의 전투를 기다립니다.
                if (!Round->GetView().CombatId.IsValid() || Round->GetView().CombatId == CombatId) return false;
                if (!Check(Round->IsAutoBattle() && Round->GetView().Phase == ECombatRoundPhase::Planning, TEXT("Every authored Run combat opens in the auto battle intro before any unit acts."))) return End();
                // Combat statistics start from zero for this combat's own units, whatever the previous combat recorded.
                // 전투 통계는 이전 전투의 기록과 관계없이 이번 전투의 유닛으로 0에서 시작합니다.
                const FCombatReport& Fresh = Round->GetCombatReport();
                if (!Check(Fresh.TotalEvents == 0 && Fresh.Lines.IsEmpty() && Fresh.Uses.IsEmpty() && Fresh.Duration == 0.0 && Round->GetLiveUnits().Num() == Round->GetView().Units.Num() && !HasStatistics(Round->GetLiveTotals()), TEXT("Every combat starts its statistics from zero for its own units."))) return End();
                // At the finish the totals the meter was showing must already equal the report the result screen will read.
                // 전투가 끝나는 순간 미터가 보여 주던 합계는 결과창이 읽을 기록의 합계와 이미 같아야 합니다.
                FinishTotals = MakeShared<TOptional<bool>>();
                Round->OnCombatFinished.AddWeakLambda(Round, [Round, Seen = FinishTotals](ECombatResult) { *Seen = SameTotals(Round->GetLiveTotals(), Round->GetCombatReport().Totals()); });
                // Isolate survival and one-hit enemy health through live GAS attributes without modifying authored balance.
                // Until the sword's hit is seen the enemies cannot die: agility sets the charge rate, so faster allies would clear one-hit enemies before the slow sword owner strikes.
                // 작성된 밸런스를 바꾸지 않고 실제 GAS 속성으로 생존과 적 1회 타격 체력을 고정합니다.
                // 검의 적중을 보기 전에는 적이 죽지 않게 합니다. 민첩이 충전 속도를 정하므로 빠른 아군이 느린 검 소유자보다 먼저 1회 타격 체력의 적을 모두 처치하기 때문입니다.
                bSturdyEnemies = !bSawSwordHit;
                for (const auto& Unit : Round->GetView().Units)
                {
                    if (!IsValid(Unit.Unit) || Unit.HP <= 0.0f) continue;
                    UAbilitySystemComponent* AbilitySystem = Unit.Unit->GetAbilitySystemComponent();
                    if (!Check(IsValid(AbilitySystem), TEXT("Every living fixture unit retains its GAS attributes."))) return End();
                    const bool bOneHit = Unit.bEnemy && !bSturdyEnemies;
                    if (!bOneHit) AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetMaxHPAttribute(), FixtureMaxHP);
                    AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), bOneHit ? FMath::Min(Unit.HP, FixtureEnemyHP) : FixtureMaxHP);
                }
                FCombatCheckpointData FixtureCheckpoint;
                FText Error;
                if (!Check(Round->CapturePlanningCheckpoint(FixtureCheckpoint, Error), *FString::Printf(TEXT("The survival fixture satisfies the authored checkpoint validation: %s"), *Error.ToString()))) return End();
                CombatId = Round->GetView().CombatId;
                Active = 0;
                bSawRemoteWalking = false;
                bSawMontage = false;
                bSawSwordCast = false;
                bSawUnarmedCast = false;
                bSawResolvingSync = false;
                bSawMPSpent = false;
                ObservedMP.Reset();
                RemoteCosts.Reset();
                RemoteMontages.Reset();
                RemoteMeters.Reset();
                RewardPartyBefore.Reset();
                RewardChoices.Reset();
                RewardParticipant = 0;
                bRewardRequestSent = false;
                bPreparedCombatHP = true;
                return false;
            }
            if (!Synchronized()) return false;
            const auto& Units = Round->GetView().Units;
            if (Active == 0)
            {
                if (!Check(Units.FilterByPredicate([](const auto& Unit) { return !Unit.bEnemy; }).Num() == Count, TEXT("Authored combat spawns exactly one character per participant."))) return End();
                if (!Check(Units.FilterByPredicate([](const auto& Unit) { return Unit.bEnemy; }).Num() == 4, TEXT("The authored encounter retains all four enemies in every fixture combat."))) return End();
                ManualPlanRevision = Round->GetView().PlanRevision;
            }
            if (Active >= Count)
            {
                Advance(4);
                return false;
            }
            AGameplayPlayerController* Controller = Active == 0 ? Host : Clients[Active - 1];
            const FCombatRoundUnitView* Unit = Units.FindByPredicate([Controller](const auto& Candidate) { return !Candidate.bEnemy && Candidate.OwnerSlot == Controller->GetRoundParticipantSlot(); });
            const FCombatRoundUnitView* Enemy = Units.FindByPredicate([](const auto& Candidate) { return Candidate.bEnemy && Candidate.HP > 0 && IsValid(Candidate.Unit); });
            Status = TEXT("Waiting for the participant's unit, a living enemy and enabled round input.");
            if (!Unit || !Enemy || !IsValid(Unit->Unit) || !Controller->IsRoundInputEnabled()) return false;
            AGameplayGameModeBase* Mode = Host->GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
            const FGuid CharacterId = Mode->GetEncounterManager()->GetCombatManager()->GetCharacterId(Unit->Unit);
            const FRunPartyMember* Member = Run->GetPartyMembers().FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.CharacterId == CharacterId; });
            if (!Check(Member != nullptr, TEXT("Each combat unit resolves its original party character."))) return End();
            const UCharacterEquipmentComponent* Worn = Unit->Unit->CharacterEquipment;
            if (!Check(Worn && Worn->HasEquipmentLoadout() && Worn->GetEquipment().ContainsByPredicate([](const FRunEquipmentVisual& Visual) { return Visual.ItemTags.HasTag(RunItemShopCatalog::GetWeaponTag()); }), TEXT("Each combat character wears its saved starting weapon."))) return End();
            // Weapon actives replace the saved unarmed attack in combat.
            // 전투에서는 무기 액티브가 저장된 비무장 공격을 대체합니다.
            TArray<FName> ActiveIds;
            for (const FRunEquipmentVisual& Visual : Worn->GetEquipment())
            {
                for (const RunWeaponActives::FPreview& Action : RunWeaponActives::Preview(Visual.ItemTags)) ActiveIds.AddUnique(Action.Tag.GetTagName());
            }
            const auto JoinIds = [](const TArray<FName>& Ids) { return FString::JoinBy(Ids, TEXT(","), [](FName Id) { return Id.ToString(); }); };
            const bool bActivesOnly = !Unit->SkillIds.IsEmpty() && Algo::AllOf(Unit->SkillIds, [&ActiveIds, this, Round, Unit](FName Id)
            {
                return ActiveIds.Contains(Id) && Id != UnarmedSkillId && Round->FindSkill(Id, Unit->UnitId);
            });
            const FString Loadout = FString::Printf(TEXT("combat=[%s] actives=[%s] unarmed=%s hp=%d"), *JoinIds(Unit->SkillIds), *JoinIds(ActiveIds), *UnarmedSkillId.ToString(), static_cast<int32>(Unit->HP));
            const FString LoadoutMessage = FString::Printf(TEXT("Each living original owner fights only with its worn weapon actives, never the replaced unarmed attack. %s"), *Loadout);
            if (!Check(bActivesOnly && Unit->HP > 0, *LoadoutMessage)) return End();
            if (CharacterId == SwordOwnerId)
            {
                // The sword owner must carry the sword's melee damage active that the hit checks follow.
                // 검 소유자는 적중 검사가 추적할 검의 근접 피해 액티브를 가져야 합니다.
                const FName* Strike = Unit->SkillIds.FindByPredicate([this, Round, Unit](FName Id)
                {
                    const FCombatRoundSkill* Skill = Round->FindSkill(Id, Unit->UnitId);
                    return SwordActiveIds.Contains(Id) && Skill
                        && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)
                        && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage);
                });
                if (!Check(Strike != nullptr, *FString::Printf(TEXT("The sword owner fights with the melee damage active its starting sword grants. %s"), *Loadout))) return End();
                SwordSkillId = *Strike;
                SwordUnitId = Unit->UnitId;
            }
            const FCombatRoundSkill* ManualSkill = Round->FindSkill(Unit->SkillIds[0], Unit->UnitId);
            if (!Check(ManualSkill != nullptr, TEXT("The combat session resolves every equipped weapon skill."))) return End();
            if (EncounterIndex == 0) Test->AddInfo(FString::Printf(TEXT("Equipped loadout slot=%d class=%s skills=%s"), Unit->OwnerSlot, *Member->ClassId.ToString(), *FString::JoinBy(Unit->SkillIds, TEXT(","), [](FName Id) { return Id.ToString(); })));
            // Auto battle owns every action, so a well-formed manual plan must come back rejected through the real request path.
            // 자동 전투가 모든 행동을 정하므로 형식이 올바른 수동 계획도 실제 요청 경로에서 거절되어야 합니다.
            FCombatRoundCommand Command;
            Command.UnitId = Unit->UnitId;
            Command.SkillId = ManualSkill->SkillId;
            Command.TargetUnitId = Enemy->UnitId;
            Controller->SubmitRoundPlan(Command);
            ++Active;
            return false;
        }
        if (Stage == 4)
        {
            if (!Round) return false;
            TArray<AGameplayPlayerController*> Participants = Clients;
            Participants.Insert(Host, 0);
            for (AGameplayPlayerController* Controller : Participants)
            {
                Status = Controller->GetRoundRequestStatus().ToString();
                if (Controller->IsRoundRequestPending() || Controller->GetRoundRequestStatus().IsEmpty()) return false;
            }
            if (!Check(Round->IsAutoBattle() && Round->GetView().PlanRevision == ManualPlanRevision, TEXT("Each local or remote manual plan request reaches the authoritative auto battle and is rejected without changing any plan."))) return End();
            if (EncounterIndex == 0) Test->AddInfo(FString::Printf(TEXT("Auto battle answered every manual plan request with: %s"), *Status));
            Advance(5);
            return false;
        }
        if (Stage == 5)
        {
            if (Round && Round->GetView().CombatId == CombatId)
            {
                ObserveSwordActive(Round);
                if (bSturdyEnemies && bSawSwordHit)
                {
                    // The sword's hit is recorded, so the living enemies drop to one-hit health and the encounter can end.
                    // 검의 적중을 기록했으므로 살아 있는 적을 1회 타격 체력으로 낮춰 인카운터를 끝낼 수 있게 합니다.
                    bSturdyEnemies = false;
                    for (const auto& Unit : Round->GetView().Units)
                    {
                        if (!Unit.bEnemy || !IsValid(Unit.Unit) || !Unit.Unit->IsUnitAlive()) continue;
                        Unit.Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), FixtureEnemyHP);
                    }
                }
                for (const auto& Unit : Round->GetView().Units)
                {
                    if (IsValid(Unit.Unit) && !Unit.bEnemy && Unit.ActionPhase == ECombatRoundActionPhase::Casting && Unit.Command.SkillId == UnarmedSkillId) bSawUnarmedCast = true;
                    if (Unit.Unit && !Unit.bEnemy && Unit.Unit->HasRoundCastMontageInstance()) bSawMontage = true;
                    if (Unit.Unit && !Unit.bEnemy && ObserveMPSpent(Round, Unit.Unit)) bSawMPSpent = true;
                }
                for (AGameplayPlayerController* Client : Clients)
                {
                    if (ACombatRoundCoordinator* Remote = Client->GetRoundCoordinator())
                    {
                        // A remote meter reads the replicated running totals, which must match the server's once effects have landed.
                        // 원격 화면의 미터는 복제된 누적 합계를 읽으므로 효과가 적중한 뒤 서버의 합계와 일치해야 합니다.
                        if (Remote->GetLiveUnits().Num() == Round->GetLiveUnits().Num() && HasStatistics(Remote->GetLiveTotals()) && SameTotals(Remote->GetLiveTotals(), Round->GetLiveTotals())) RemoteMeters.Add(Client);
                        if (bReviewStats && !bCapturedMeter
                            && RemoteMeters.Contains(Client))
                        {
                            TArray<UUserWidget*> Widgets;
                            UWidgetBlueprintLibrary::GetAllWidgetsOfClass(Client, Widgets, UCombatMeterWidget::StaticClass(), false);
                            for (UUserWidget* Widget : Widgets)
                            {
                                const UCombatMeterWidget* Meter = Cast<UCombatMeterWidget>(Widget);
                                if (!Meter || Meter->GetOwningPlayer() != Client
                                    || Meter->IsFolded() || Meter->GetVisibleRowCount() < 1
                                    || !RunEncounterPIE::IsWidgetVisible(Meter)) continue;
                                if (!CaptureGuest(Client, TEXT("GuestMeter.png"))) return End();
                                bCapturedMeter = true;
                                break;
                            }
                        }
                        for (const auto& Unit : Remote->GetView().Units)
                        {
                            if (!Unit.Unit || Unit.bEnemy) continue;
                            if (ObserveMPSpent(Client, Unit.Unit)) RemoteCosts.Add(Client);
                            if (Unit.Unit->HasRoundCastMontageInstance()) RemoteMontages.Add(Client);
                            if (Unit.Unit->GetVelocity().Size2D() > 1 && Unit.Unit->GetMesh()->GetAnimInstance()) bSawRemoteWalking = true;
                        }
                    }
                }
                // Auto battle never returns to planning, so remote views must match the server while actions resolve.
                // 자동 전투는 계획 단계로 돌아가지 않으므로 행동 해결 중에 원격 화면이 서버와 일치해야 합니다.
                if (Round->GetView().Phase == ECombatRoundPhase::Resolving && Synchronized()) bSawResolvingSync = true;
                if (bSwordHitOnly && bSawSwordHit)
                {
                    Test->AddInfo(TEXT("Sword-active diagnostic ended after the first production melee hit; encounter victory and multiplayer behavior were not validated."));
                    return End();
                }
            }
            if (Run->GetPhase() != ERunPhase::Result || !ClientsAt(ERunPhase::Result)) return false;
            if (!Check(Run->GetLastResult() == ECombatResult::Victory, TEXT("The actual authored attack completes the encounter with victory."))) return End();
            if (bSwordHitOnly && !Check(bSawSwordHit, TEXT("The sword-active fixture lands a real melee hit with the sword's weapon active before the first victory."))) return End();
            UEncounterResultWidget* Result = Screen<UEncounterResultWidget>(Host);
            UButton* Continue = Result ? Cast<UButton>(Result->GetWidgetFromName(TEXT("Button_Continue"))) : nullptr;
            if (!Continue) return false;
            if (RewardPartyBefore.IsEmpty())
            {
                if (!Check(Run->GetGoldRewardState().GoldChoices.Num() == 3 && Run->GetGoldRewardRecipientIds().Num() == Count && Run->GetGoldRewardState().Claims.IsEmpty(), TEXT("Each victory offers three unclaimed gold choices to every human participant."))) return End();
                RewardPartyBefore = Run->GetPartyMembers();
                RewardChoices = Run->GetGoldRewardState().GoldChoices;
                for (int32 Gold : RewardChoices)
                {
                    if (!Check(Gold >= 5 && Gold <= 15, TEXT("Authored victory rewards stay within the inclusive five-to-fifteen gold range."))) return End();
                }
            }
            // Each local owner clicks once, then waits for both the authoritative and replicated personal award.
            // 각 로컬 소유자는 한 번 클릭한 뒤 서버와 복제 화면 양쪽의 개인 보상 반영을 기다립니다.
            if (RewardParticipant < Count)
            {
                AGameplayPlayerController* Controller = RewardParticipant == 0 ? Host : Clients[RewardParticipant - 1];
                AGameplayGameState* State = Controller->GetWorld()->GetGameState<AGameplayGameState>();
                UEncounterResultWidget* RewardScreen = Screen<UEncounterResultWidget>(Controller);
                if (!State || !RewardScreen || State->GetViewState().GoldRewardState.NodeId != Run->GetCurrentNodeId()) return false;
                const FGameplayViewState& View = State->GetViewState();
                const FGuid CharacterId = Controller->GetRewardCharacterId(View);
                const FRunPartyMember* Before = RewardPartyBefore.FindByPredicate([CharacterId](const FRunPartyMember& Member) { return Member.CharacterId == CharacterId; });
                if (!Check(Before && View.GoldRewardRecipientIds.Contains(CharacterId), TEXT("Each result screen resolves its own original reward recipient."))) return End();
                const int32 ChoiceIndex = RewardParticipant % 3;
                UGameplayActionButton* Card = Cast<UGameplayActionButton>(RewardScreen->GetWidgetFromName(FName(*FString::Printf(TEXT("GoldReward%d"), ChoiceIndex + 1))));
                if (!bRewardRequestSent)
                {
                    if (!Card || !Card->GetIsEnabled() || Controller->IsRewardSelectionPending()) return false;
                    if (!Check(!Continue->GetIsEnabled() && !Run->CanContinueAfterRewards(), TEXT("Host Continue waits until every human has collected a reward."))) return End();
                    Card->OnClicked.Broadcast();
                    bRewardRequestSent = true;
                    return false;
                }
                Status = Controller->GetRewardSelectionMessage().ToString();
                const FRunGoldRewardClaim* ServerClaim = Run->GetGoldRewardState().Claims.FindByPredicate([CharacterId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == CharacterId; });
                const FRunGoldRewardClaim* VisibleClaim = View.GoldRewardState.Claims.FindByPredicate([CharacterId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == CharacterId; });
                if (!ServerClaim || !VisibleClaim || Controller->IsRewardSelectionPending()) return false;
                const FRunPartyMember* ServerMember = Run->GetPartyMembers().FindByPredicate([CharacterId](const FRunPartyMember& Member) { return Member.CharacterId == CharacterId; });
                const FRunPartyMember* VisibleMember = View.PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Member) { return Member.CharacterId == CharacterId; });
                const int32 ExpectedGold = Before->Gold + RewardChoices[ChoiceIndex];
                if (!Check(ServerMember && VisibleMember && ServerClaim->ChoiceIndex == ChoiceIndex && VisibleClaim->ChoiceIndex == ChoiceIndex && ServerMember->Gold == ExpectedGold && VisibleMember->Gold == ExpectedGold, TEXT("The selected card pays exactly once to its owner and replicates the same personal balance."))) return End();
                if (!Check(Card && !Card->GetIsEnabled() && Run->GetGoldRewardState().GoldChoices == RewardChoices && View.GoldRewardState.GoldChoices == RewardChoices, TEXT("A claimed card is disabled and reward presentation never rerolls its amounts."))) return End();
                ++RewardParticipant;
                bRewardRequestSent = false;
                return false;
            }
            if (!Continue->GetIsEnabled()) return false;
            for (AGameplayPlayerController* Client : Clients)
            {
                UEncounterResultWidget* RemoteResult = Screen<UEncounterResultWidget>(Client);
                UButton* RemoteContinue = RemoteResult ? Cast<UButton>(RemoteResult->GetWidgetFromName(TEXT("Button_Continue"))) : nullptr;
                const AGameplayGameState* RemoteState = Client->GetWorld()->GetGameState<AGameplayGameState>();
                if (!RemoteContinue || !RemoteState || !RemoteState->GetViewState().bCanContinueAfterRewards || RemoteState->GetViewState().GoldRewardState.Claims.Num() != Count) return false;
                if (!Check(!RemoteContinue->GetIsEnabled() && !Client->CanIssueRunCommands(), TEXT("Only the original host can continue the replicated result."))) return End();
                if (bReviewStats && !bCapturedAnalysis)
                {
                    if (!Check(bCapturedMeter, TEXT("원격 화면의 실시간 전투 미터와 집계를 확인한다"))) return End();
                    UButton* Open = Cast<UButton>(RemoteResult->GetWidgetFromName(TEXT("Button_ShowAnalysis")));
                    if (!Check(Open && Open->IsVisible(), TEXT("참가자도 분석을 열 수 있다"))) return End();
                    if (AnalysisFrames++ == 0) Open->OnClicked.Broadcast();
                    if (AnalysisFrames < 8) return false;
                    const UOverlay* Panel = Cast<UOverlay>(RemoteResult->GetWidgetFromName(TEXT("AnalysisHost")));
                    UCombatAnalysisWidget* Analysis = Panel && Panel->GetChildrenCount() > 0 ? Cast<UCombatAnalysisWidget>(Panel->GetChildAt(0)) : nullptr;
                    if (!Check(Analysis && Panel->IsVisible()
                        && Analysis->GetShownRowCount(false) > 0 && Analysis->GetShownRowCount(true) > 0, TEXT("원격 분석에 양쪽 전투 기록이 표시된다"))) return End();
                    if (!CaptureGuest(Client, TEXT("GuestAnalysis.png"))) return End();
                    UButton* Close = Cast<UButton>(Analysis->GetWidgetFromName(TEXT("Button_CloseAnalysis")));
                    if (!Check(Close != nullptr, TEXT("분석 닫기 버튼"))) return End();
                    Close->OnClicked.Broadcast();
                    bCapturedAnalysis = true;
                }
            }
            if (!Check(bSawMontage, TEXT("The authored montage has an active animation instance during real PIE combat."))) return End();
            if (!Check(bSawSwordCast && !bSawUnarmedCast, TEXT("Every fixture encounter actually casts the sword's weapon active, never the replaced unarmed attack, before its real victory."))) return End();
            if (!Check(bSawResolvingSync, TEXT("Every remote view matches the authoritative units, health and commands while the auto battle resolves."))) return End();
            if (Count > 1 && !Check(bSawRemoteWalking, TEXT("A real remote NetDriver delivers approach walking velocity to an animated mesh."))) return End();
            if (!Check(RemoteMontages.Num() == Clients.Num() && (!bSawMPSpent || RemoteCosts.Num() == Clients.Num()), TEXT("Every remote client receives actual casting montage playback and every MP cost the auto battle paid."))) return End();
            if (!Check(RemoteMeters.Num() == Clients.Num(), TEXT("Every remote client receives the running combat totals its meter shows."))) return End();
            if (!Check(FinishTotals.IsValid() && FinishTotals->IsSet() && FinishTotals->GetValue(), TEXT("The totals the meter shows at the finish equal the report the result screen reads."))) return End();
            // The result keeps the whole combat's totals: they equal the sum of the recorded lines and are not capped with the event list.
            // 결과는 전투 전체의 합계를 유지하며 기록된 집계 행의 합과 같고 시간순 기록 상한의 영향을 받지 않습니다.
            const FCombatReport& Final = Run->GetCombatReport();
            if (!Check(Final.TotalEvents > 0 && Final.Duration > 0.0 && HasStatistics(Final.Totals()) && SameTotals(Final.Totals(), Final.RebuildTotals()), TEXT("The finished combat reports whole-combat totals that match its recorded lines."))) return End();
            FText Error;
            TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Host->GetGameInstance()));
            Restored->EnableCheckpointSaving(Slot);
            if (!Check(Restored->LoadCheckpoint(Error), *FString::Printf(TEXT("A fresh Run subsystem reloads the durable result: %s"), *Error.ToString()))) return End();
            if (!Check(Restored->GetPhase() == ERunPhase::Result && Restored->GetPartyMembers().Num() == Count && Restored->GetRunIdentity().RunId == Run->GetRunIdentity().RunId, TEXT("Reload preserves phase, party and Run identity."))) return End();
            if (!Check(Restored->CanContinueAfterRewards() && FRunGoldRewardState::StaticStruct()->CompareScriptStruct(&Run->GetGoldRewardState(), &Restored->GetGoldRewardState(), 0), TEXT("Durable result reload preserves every selected reward and allows Continue."))) return End();
            if (!Check(Restored->GetCombatReport().TotalEvents == Final.TotalEvents && Restored->GetCombatReport().Duration == Final.Duration && SameTotals(Restored->GetCombatReport().Totals(), Final.Totals()), TEXT("Durable result reload preserves the combat statistics without loss or duplication."))) return End();
            for (const FRunPartyMember& Member : Restored->GetPartyMembers())
            {
                const FRunPartyMember* Live = Run->GetPartyMembers().FindByPredicate([&Member](const FRunPartyMember& Candidate) { return Candidate.CharacterId == Member.CharacterId; });
                if (!Check(Live && Live->Gold == Member.Gold && Live->CurrentHP == Member.CurrentHP && FMath::IsFinite(Member.CurrentHP) && Member.CurrentHP > 0.0f && Member.CurrentHP <= FixtureMaxHP, TEXT("Personal gold and the surviving combat HP persist exactly through result reload."))) return End();
            }
            Continue->OnClicked.Broadcast();
            bPreparedCombatHP = false;
            Advance(6);
            return false;
        }
        if (Stage == 6)
        {
            if (!Check(Run->GetCompletedNodes().Num() == EncounterIndex + 1, TEXT("Each authored victory completes exactly the next Run node."))) return End();
            if (EncounterIndex + 1 < Run->GetNodes().Num())
            {
                bool bFailed = false;
                if (!RunEncounterPIE::TickToMap(Test, Host, Clients, bFailed)) return bFailed ? End() : false;
                ++EncounterIndex;
                Advance(2);
                return false;
            }
            if (Run->GetPhase() != ERunPhase::Complete || !ClientsAt(ERunPhase::Complete)) return false;
            if (!Check(Run->GetCompletedNodes().Num() == Run->GetNodes().Num(), TEXT("All ten authored encounters and the nine intermediate shops complete one Run."))) return End();
            if (!Check(bSawSwordHit, TEXT("The sword's weapon active lands at least one real melee hit through production collision during the Run."))) return End();
            Test->AddInfo(FString::Printf(TEXT("%d-player PIE completed %d real combats and %d intermediate shops, personal reward-card selection, durable result reload and replicated host-only progression."), Count, Run->GetNodes().Num(), Run->GetNodes().Num() - 1));
            if (Count == 1)
            {
                UClass* UnitClass = LoadClass<AUnitBase>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/Unit/BP_PlayerUnit.BP_PlayerUnit_C"));
                UAnimMontage* Original = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/Unit/Animation/Montage/MM_Attack_01_Montage.MM_Attack_01_Montage"));
                if (!Check(UnitClass && Original, TEXT("Saved player and montage are available for termination checks."))) return End();
                MontageUnit = Host->GetWorld()->SpawnActor<AUnitBase>(UnitClass, FVector(0, 0, 500), FRotator::ZeroRotator);
                LoopMontage.Reset(DuplicateObject<UAnimMontage>(Original, GetTransientPackage()));
                LoopMontage->RateScale = LoopMontage->GetPlayLength() / 0.2f;
                LoopMontage->bEnableAutoBlendOut = false;
                LoopMontage->CompositeSections[0].NextSectionName = LoopMontage->CompositeSections[0].SectionName;
                MontageUnit->SetRoundCastMontage(LoopMontage.Get());
                if (!Check(MontageUnit->HasRoundCastMontageInstance(), TEXT("An actual animated unit starts the transient looping montage."))) return End();
                Advance(7);
                return false;
            }
            return End();
        }
        if (Stage == 7)
        {
            if (FPlatformTime::Seconds() - Started < 0.6) return false;
            Check(MontageUnit->HasRoundCastMontageInstance(), TEXT("The looping montage remains active beyond its single-pass duration."));
            MontageUnit->CancelCurrentAction();
            Check(!MontageUnit->HasRoundCastMontageInstance(), TEXT("Cancellation clears the actual looping montage instance."));
            LoopMontage->RateScale = 0.f;
            const FString InvalidRateWarning = FString::Printf(TEXT("[RoundAnimation] Invalid montage duration or rate Unit=%s Montage=%s"), *MontageUnit->GetPathName(), *LoopMontage->GetPathName());
            Test->AddExpectedMessagePlain(InvalidRateWarning, ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
            MontageUnit->SetRoundCastMontage(LoopMontage.Get());
            Check(!MontageUnit->HasRoundCastMontageInstance(), TEXT("An unplayable rate cannot leave an active montage instance."));
            LoopMontage->RateScale = LoopMontage->GetPlayLength() / 0.2f;
            MontageUnit->SetRoundCastMontage(LoopMontage.Get());
            Check(MontageUnit->HasRoundCastMontageInstance(), TEXT("A valid montage can restart after cancellation and invalid data."));
            MontageUnit->Die();
            Check(!MontageUnit->HasRoundCastMontageInstance(), TEXT("Death clears the actual montage before ragdoll presentation."));
            MontageUnit->Destroy();
            return End();
        }
        return false;
    }

private:
    static FString NoticeFor(AGameplayPlayerController* Controller)
    {
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(Controller, Widgets, UInventoryNoticeWidget::StaticClass(), false);
        for (UUserWidget* Widget : Widgets)
        {
            if (Widget->GetOwningPlayer() != Controller || !Widget->IsVisible()) continue;
            if (UTextBlock* Label = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("NoticeText")))) return Label->GetText().ToString();
        }
        return FString();
    }

    // Move the same weapon in both directions over the listen server using the two original owners.
    // 리슨 서버에서 원래 소유자 두 명이 같은 무기를 양방향으로 전달합니다.
    bool CheckInventory(URunStateSubsystem* Run)
    {
        if (Stage == 2)
        {
            if (!Check(Run->BeginEncounter(TEXT("Combat_01")) && Run->MarkCombatStarted(), TEXT("협동 전투를 시작한다"))) return End();
            for (const FRunPartyMember& Entry : Run->GetPartyMembers()) Run->UpdatePartyMemberHP(Entry.SlotIndex, 70.f);
            if (!Check(Run->CompleteEncounter(ECombatResult::Victory)
                && RunRewardTests::CollectPendingGoldRewards(Run)
                && Run->ContinueRun(), TEXT("전투 보상 후 마을에 도착한다"))) return End();
            Advance(3);
            return false;
        }
        AGameplayPlayerController* Guest = Clients[0];
        const AGameplayGameState* State = Guest->GetWorld()->GetGameState<AGameplayGameState>();
        const FGameplayViewState View = Guest->GetCurrentViewState();
        const FRunPartyMember& Authority = Run->GetPartyMembers()[1];
        const FRunPartyMember* Local = View.FindCreatedMember(Guest->GetInventoryCharacterId(View));
        if (!State
            || !Local
            || Local->CharacterId != Authority.CharacterId
            || !Guest->CanChangeBagItems(View, Local->CharacterId)
            || Local->Equipment.Revision != Authority.Equipment.Revision
            || Local->Items.Num() != Authority.Items.Num()) return false;
        const FRunPartyMember& Other = Run->GetPartyMembers()[0];
        const bool bHidden = Algo::AllOf(State->GetViewState().PartyMembers, [](const FRunPartyMember& Entry) { return Entry.Items.IsEmpty() && Entry.Equipment.Slots.IsEmpty(); });
        if (!Check(bHidden, TEXT("공용 상태에 장비와 소지품이 노출되지 않는다"))) return End();
        if (Stage == 3)
        {
            const FRunPartyMember* VisibleHost = View.FindCreatedMember(Other.CharacterId);
            if (!Check(VisibleHost
                && VisibleHost->Items.IsEmpty()
                && View.SnapshotPartyPortraits.Num() == 1
                && View.SnapshotPartyPortraits[0].CharacterId == Local->CharacterId, TEXT("게스트에게 본인 외형과 가방만 표시한다"))) return End();
            GiftIndex = RunEquipmentRules::FindItemIndexAtSlot(*Local, URunEquipmentCatalog::GetWeaponSlot(0));
            if (!Check(Local->Items.IsValidIndex(GiftIndex), TEXT("게스트가 착용한 무기를 확인한다"))) return End();
            GiftName = Local->Items[GiftIndex].DisplayName.ToString().Replace(TEXT("_"), TEXT(" "));
            FRunEquipmentCommand Unequip;
            Unequip.CharacterId = Local->CharacterId;
            Unequip.ItemIndex = GiftIndex;
            Unequip.ExpectedRevision = Local->Equipment.Revision;
            Guest->RequestChangeEquipment(Unequip);
            Advance(4);
        }
        else if (Stage == 4 || Stage == 5)
        {
            const bool bReply = Stage == 5;
            if (bReply)
            {
                const FString Notice = NoticeFor(Host);
                if (!Check(Notice.Contains(Local->CharacterName.ToString())
                    && Notice.Contains(GiftName)
                    && NoticeFor(Guest).IsEmpty(), TEXT("호스트만 전달자와 물건 이름을 받는다"))) return End();
            }
            const FRunPartyMember& From = bReply ? Other : *Local;
            FRunBagItemCommand Give;
            Give.CharacterId = From.CharacterId;
            Give.RecipientId = bReply ? Local->CharacterId : Other.CharacterId;
            Give.ExpectedRevision = From.Equipment.Revision;
            Give.ItemIndex = bReply ? From.Items.Num() - 1 : GiftIndex;
            if (!Check(From.Items.IsValidIndex(Give.ItemIndex) && !RunEquipmentRules::IsItemEquipped(From, Give.ItemIndex), TEXT("전달할 물건이 가방에 있다"))) return End();
            Give.ItemInstanceId = From.Items[Give.ItemIndex].ItemInstanceId;
            (bReply ? Host : Guest)->RequestChangeBagItem(Give);
            Advance(Stage + 1);
        }
        else
        {
            const FString Notice = NoticeFor(Guest);
            if (Notice.IsEmpty()) return false;
            Check(Notice.Contains(Other.CharacterName.ToString())
                && Notice.Contains(GiftName)
                && !Local->Items.IsEmpty()
                && Local->Items.Last().DisplayName.ToString().Replace(TEXT("_"), TEXT(" ")) == GiftName, TEXT("게스트가 회신 알림과 원래 무기를 받는다"));
            return End();
        }
        return false;
    }

    // Follow the sword owner's weapon active from a real cast to the production melee hit it lands, without changing authored data.
    // 작성 데이터를 바꾸지 않고 검 소유자 무기 액티브의 실제 시전부터 제품 근접 판정이 남긴 적중까지 추적합니다.
    void ObserveSwordActive(ACombatRoundCoordinator* Round)
    {
        const auto& Units = Round->GetView().Units;
        const FCombatRoundUnitView* Sword = Units.FindByPredicate([this](const auto& Candidate) { return !Candidate.bEnemy && Candidate.UnitId == SwordUnitId; });
        if (!Sword || !IsValid(Sword->Unit)) return;
        if (!bSawSwordCast
            && Sword->ActionPhase == ECombatRoundActionPhase::Casting
            && Sword->Command.SkillId == SwordSkillId)
        {
            bSawSwordCast = true;
            const FCombatRoundSkill* Skill = Round->FindSkill(SwordSkillId, SwordUnitId);
            const FCombatRoundUnitView* Target = Units.FindByPredicate([Sword](const auto& Candidate) { return Candidate.UnitId == Sword->Command.TargetUnitId; });
            if (EncounterIndex == 0 && Skill && Target && IsValid(Target->Unit))
            {
                const double Distance = FVector::Dist2D(Sword->Unit->GetActorLocation(), Target->Unit->GetActorLocation());
                const float TargetRadius = Target->Unit->GetCapsuleComponent()->GetScaledCapsuleRadius();
                Test->AddInfo(FString::Printf(TEXT("Sword active cast skill=%s range=%.1f distance=%.1f targetRadius=%.1f"), *SwordSkillId.ToString(), Skill->HitRange, Distance, TargetRadius));
            }
        }
        for (const auto& Enemy : Units)
        {
            // A production melee hit stamps its attacker with the same direct and melee hit time on the struck enemy.
            // 제품 근접 적중은 맞은 적에 공격자와 같은 직접·근접 적중 시각을 함께 기록합니다.
            if (bSawSwordHit || !Enemy.bEnemy || Enemy.LastAttackerId != SwordUnitId
                || Enemy.LastMeleeHitSeconds < 0.f || Enemy.LastMeleeHitSeconds != Enemy.LastDirectHitSeconds) continue;
            bSawSwordHit = true;
            Test->AddInfo(FString::Printf(TEXT("Sword active melee hit encounter=%d skill=%s target=%d time=%.2f"), EncounterIndex + 1, *SwordSkillId.ToString(), Enemy.UnitId, Enemy.LastMeleeHitSeconds));
        }
    }

    bool Connect()
    {
        Host = nullptr;
        Clients.Reset();
        ServerControllers.Reset();
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (Context.WorldType != EWorldType::PIE || !World) continue;
            if (World->GetNetMode() == NM_Client)
            {
                AGameplayPlayerController* Client = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
                if (Client && World->GetNetDriver() && World->GetNetDriver()->ServerConnection && World->GetNetDriver()->ServerConnection->GetConnectionState() == USOCK_Open) Clients.Add(Client);
            }
            else
            {
                for (auto It = World->GetPlayerControllerIterator(); It; ++It)
                {
                    AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(It->Get());
                    if (!Controller) continue;
                    if (Controller->IsLocalController()) Host = Controller;
                    else ServerControllers.Add(Controller);
                }
            }
        }
        if (!Host || Clients.Num() != Count - 1 || ServerControllers.Num() != Count - 1) return false;
        if (!TodoReviewWindowPlacement::Ensure(Test, Host->GetWorld())) return false;
        for (AGameplayPlayerController* Client : Clients) if (!TodoReviewWindowPlacement::Ensure(Test, Client->GetWorld())) return false;
        AGameplayGameModeBase* Mode = Host->GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
        if (!Mode || !Mode->PartyDefinition || !Mode->GetEncounterManager() || !Mode->GetEncounterManager()->GetCombatManager()) return false;
        HostHandle = Host;
        ClientHandles.Reset();
        for (AGameplayPlayerController* Client : Clients) ClientHandles.Add(Client);
        return true;
    }

    bool Initialize()
    {
        AGameplayGameModeBase* Mode = Host->GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
        URunStateSubsystem* Run = Host->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
        Run->PartyDefinition = Mode->PartyDefinition;
        Run->EnableCheckpointSaving(Slot);
        FRunIdentityData Identity;
        Identity.SchemaVersion = 2;
        Identity.Origin = ERunIdentityOrigin::AccountProvider;
        Identity.RunId = FGuid::NewGuid();
        Identity.HostEpoch = 1;
        TArray<FRunPartyMember> Party;
        const FName Classes[] = { TEXT("Warrior"), TEXT("Mage"), TEXT("Archer"), TEXT("Rogue") };
        for (int32 Index = 0; Index < Count; ++Index)
        {
            auto& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
            Participant.AccountId.Provider = TEXT("TodoPIEFixture");
            Participant.AccountId.Subject = FString::Printf(TEXT("Owner%d"), Index);
            Participant.JoinOrdinal = Index + 1;
            auto& Member = Party.AddDefaulted_GetRef();
            Member.SlotIndex = Index;
            Member.bCreated = true;
            Member.bPlayerControlled = Index == 0;
            Member.ClassId = Classes[Index];
            Member.CharacterName = FText::FromString(Participant.AccountId.Subject);
            if (Count > 1)
            {
                Member.CharacterId = FGuid::NewGuid();
                Member.OwnerAccountId = Participant.AccountId;
            }
        }
        Identity.HostAccountId = Identity.OriginalParticipants[0].AccountId;
        FText Error;
        const bool bInitialized = Count == 1 ? Run->InitializeRun(Party, Error) : Run->InitializeRunWithIdentity(Party, Identity, Error, bTown);
        if (!Check(bInitialized, *FString::Printf(TEXT("Initialize authored Run: %s"), *Error.ToString()))) return false;
        if (bTown)
        {
            for (const FRunPartyMember& Member : Run->GetPartyMembers()) const_cast<FRunPartyMember&>(Member).Gold = 100000;
            return BindParticipants(Mode, Identity);
        }
        if (!Check(Run->GetNodes().Num() == 10, TEXT("The newly initialized Run exposes ten sequential combat nodes."))) return false;
        // The prototype route keeps the initialized unarmed loadout and ungenerated starting items, so combat must replace the unarmed attack with each worn weapon's actives.
        // prototype 경로는 초기화된 비무장 구성과 미생성 시작 아이템을 유지하므로 전투에서 착용 무기의 액티브가 비무장 공격을 대체해야 합니다.
        FixtureEnemyHP = 0.0f;
        for (const FRunPartyMember& Member : Run->GetPartyMembers())
        {
            if (!Check(Member.bHasSkillLoadout && Member.Skills.Num() == 1 && Member.InnateSkills.IsEmpty() && Member.Gold == 10, TEXT("Every newly initialized character starts with the unarmed attack and ten gold."))) return false;
            USkillDefinitionDataAsset* Unarmed = Cast<USkillDefinitionDataAsset>(Member.Skills[0].TryLoad());
            FCombatRoundSkill UnarmedDefinition;
            if (!Check(Unarmed && Unarmed->ResolveRoundSkill(UnarmedDefinition, Error) && UnarmedDefinition.Power > 0.0f && UnarmedDefinition.Kind == ECombatRoundSkillKind::Melee && UnarmedDefinition.TargetRule == ESkillTargetRule::EnemyUnit && UnarmedDefinition.Approach == ECombatRoundApproach::Unit && !UnarmedDefinition.bUseWeaponTrace && !UnarmedDefinition.bUseEffectCollision, TEXT("The saved starting skill retains its original non-blade melee collision profile."))) return false;
            if (UnarmedSkillId.IsNone()) UnarmedSkillId = UnarmedDefinition.SkillId;
            if (!Check(UnarmedDefinition.SkillId == UnarmedSkillId, TEXT("All original owners start from the same unarmed attack."))) return false;
            const int32 WeaponIndex = RunEquipmentRules::FindItemIndexAtSlot(Member, URunEquipmentCatalog::GetWeaponSlot(0));
            if (!Check(Member.Equipment.bHasLoadout && RunEquipmentRules::Validate(Member, Error) && Member.Items.IsValidIndex(WeaponIndex) && Member.Items[WeaponIndex].Tags.HasTag(RunItemShopCatalog::GetWeaponTag()) && Member.Items[WeaponIndex].WeaponDamage > 0.0f, *FString::Printf(TEXT("Every new character has its authored starting weapon equipped: %s"), *Error.ToString()))) return false;
            if (Member.SlotIndex == 0)
            {
                // The first owner is the warrior, whose starting sword must carry the weapon actives that replace the unarmed attack.
                // 첫 소유자는 전사이며 시작 검에는 비무장 공격을 대체할 무기 액티브가 있어야 합니다.
                SwordActiveIds.Reset();
                for (const RunWeaponActives::FPreview& Action : RunWeaponActives::Preview(Member.Items[WeaponIndex].Tags)) SwordActiveIds.Add(Action.Tag.GetTagName());
                if (!Check(Member.ClassId == TEXT("Warrior") && !SwordActiveIds.IsEmpty(), TEXT("The warrior's equipped starting sword carries the weapon actives that replace the unarmed attack."))) return false;
                SwordOwnerId = Member.CharacterId;
            }
            FixtureEnemyHP = FixtureEnemyHP > 0.0f ? FMath::Min(FixtureEnemyHP, Member.Items[WeaponIndex].WeaponDamage) : Member.Items[WeaponIndex].WeaponDamage;
        }
        if (!Check(SwordOwnerId.IsValid() && FixtureEnemyHP > 0.0f, TEXT("The fixture resolves the warrior's sword actives and a one-hit enemy health from equipped weapon damage."))) return false;
        if (Count == 1)
        {
            FRunAccountId AccountId;
            if (!Check(Run->GetRunIdentity().Origin == ERunIdentityOrigin::LocalDevelopment && Run->GetRunIdentity().OriginalParticipants.Num() == 1 && Mode->ResolveRunParticipant(Host, AccountId) && AccountId == Run->GetRunIdentity().HostAccountId, TEXT("The standalone fixture resolves the normalized local Run account."))) return false;
            // Real menu travel creates Gameplay after the Run; this in-place fixture must refresh that same account context.
            // 실제 메뉴 이동은 Run 생성 뒤 Gameplay를 만들므로 현재 레벨 픽스처에서도 같은 계정 문맥을 갱신합니다.
            Host->RefreshRunFlowPermissions();
            AGameplayGameState* State = Host->GetWorld()->GetGameState<AGameplayGameState>();
            const FGuid CharacterId = State ? Host->GetInventoryCharacterId(State->GetViewState()) : FGuid();
            if (!Check(CharacterId.IsValid() && Run->GetPartyMembers().ContainsByPredicate([AccountId, CharacterId](const FRunPartyMember& Member) { return Member.bCreated && Member.bPlayerControlled && Member.OwnerAccountId == AccountId && Member.CharacterId == CharacterId; }), TEXT("The standalone controller resolves its original character before combat, shops and rewards."))) return false;
        }
        else
        {
            return BindParticipants(Mode, Identity);
        }
        return true;
    }

    bool BindParticipants(AGameplayGameModeBase* Mode, const FRunIdentityData& Identity)
    {
        if (!Check(Mode->AssignRunParticipant(Host, Identity.HostAccountId), TEXT("Explicitly bind the original host."))) return false;
        for (int32 Index = 0; Index < ServerControllers.Num(); ++Index)
        {
            if (!Check(Mode->AssignRunParticipant(ServerControllers[Index], Identity.OriginalParticipants[Index + 1].AccountId), TEXT("Explicitly bind each original remote owner."))) return false;
        }
        return true;
    }

    // Two participants use the town at the same time through their own screens and Server RPCs.
    // 두 참가자가 각자의 화면과 서버 요청으로 같은 마을을 동시에 이용합니다.
    bool CheckTown(URunStateSubsystem* Run)
    {
        AGameplayPlayerController* Guest = Clients[0];
        const AGameplayGameState* Shared = Guest->GetWorld()->GetGameState<AGameplayGameState>();
        if (!Shared) return false;
        const FGameplayViewState HostView = Host->GetCurrentViewState();
        const FGameplayViewState GuestView = Guest->GetCurrentViewState();
        Status = FString::Printf(TEXT("party=%d host=%d guest=%d message=%s"), static_cast<int32>(Run->GetPhase()), static_cast<int32>(HostView.Phase), static_cast<int32>(GuestView.Phase), *GuestView.FlowMessage.ToString());
        if (Stage < 8 && (Host->IsEncounterPresentationTransitioning() || Guest->IsEncounterPresentationTransitioning() || Guest->IsShopPurchasePending())) return false;
        const FGuid GuestId = Run->GetPartyMembers()[1].CharacterId;
        if (Stage == 2)
        {
            // Both screens must finish loading the town before the shared clock runs.
            // 두 화면이 모두 마을을 불러와야 공용 시계가 흐릅니다.
            if (!GuestView.bPersonalTown || GuestView.Phase != ERunPhase::EncounterChoice || HostView.Phase != ERunPhase::EncounterChoice || ServerControllers[0]->GetShownTown() != Run->GetEncounterProgress().TownTag || Run->GetTownSecondsLeft() >= HostClock(Run)) return false;
            TArray<FName> Shops;
            for (const FRunEncounterOffer& Offer : GuestView.EncounterProgress.Offers) if (Offer.IsItemShop()) Shops.Add(Offer.EncounterId);
            if (!Check(Shops.Num() >= 2, TEXT("마을에 서로 다른 상점이 두 곳 이상 있다"))) return End();
            GuestShop = Shops[0];
            HostShop = Shops[1];
            Guest->RequestSelectRunEncounter(GuestShop);
            Host->RequestSelectRunEncounter(HostShop);
            Advance(3);
        }
        else if (Stage == 3)
        {
            if (GuestView.Phase != ERunPhase::Shop || HostView.Phase != ERunPhase::Shop) return false;
            const bool bApart = GuestView.EncounterProgress.SelectedEncounterId == GuestShop && HostView.EncounterProgress.SelectedEncounterId == HostShop && !GuestView.ItemShopState.Offers.IsEmpty();
            if (!Check(bApart && Run->GetPhase() == ERunPhase::EncounterChoice, TEXT("두 참가자가 동시에 다른 상점을 이용한다"))) return End();
            if (!Check(Shared->GetViewState().ItemShopState.Offers.IsEmpty() && Shared->GetViewState().EncounterProgress.SelectedEncounterId.IsNone(), TEXT("공용 상태에 개인 상점이 노출되지 않는다"))) return End();
            const FRunPartyMember* Member = GuestView.FindCreatedMember(GuestId);
            if (!Member || Member->Items.Num() != Run->GetPartyMembers()[1].Items.Num()) return false;
            BagCount = Member->Items.Num();
            HostRevision = HostView.ItemShopState.Revision;
            Guest->RequestPurchaseShopOffer(GuestId, GuestView.ItemShopState.Offers[0].OfferId, GuestView.ItemShopState.Revision);
            Advance(4);
        }
        else if (Stage == 4)
        {
            const FRunPartyMember* Member = GuestView.FindCreatedMember(GuestId);
            if (!Member || Member->Items.Num() <= BagCount || !GuestView.ItemShopState.Offers[0].bSold) return false;
            if (!Check(HostView.ItemShopState.Revision == HostRevision && HostView.Phase == ERunPhase::Shop, TEXT("게스트의 구매가 Host 진열에 영향을 주지 않는다"))) return End();
            Guest->RequestLeaveRunEncounter();
            Advance(5);
        }
        else if (Stage == 5)
        {
            if (GuestView.Phase != ERunPhase::EncounterChoice) return false;
            if (!Check(HostView.Phase == ERunPhase::Shop, TEXT("게스트가 나가도 Host는 상점에 남는다"))) return End();
            Guest->RequestLeaveRunEncounter();
            Advance(6);
        }
        else if (Stage == 6)
        {
            if (GuestView.Phase != ERunPhase::Map || GuestView.PveDifficultyOffers.Num() != 3 || !Screen<URunMapWidget>(Guest)) return false;
            Guest->RequestStartNode(GuestView.AvailableNodes[0], GuestView.PveDifficultyOffers[0].DifficultyTag);
            Advance(7);
        }
        else if (Stage == 7)
        {
            // Let the board finish fading in before its capture.
            // 게시판이 다 나타난 뒤 캡처합니다.
            if (!GuestView.FlowMessage.ToString().Contains(TEXT("1/2")) || FPlatformTime::Seconds() - Started < 2.0) return false;
            if (!Check(Run->GetPhase() == ERunPhase::EncounterChoice && HostView.Phase == ERunPhase::Shop, TEXT("한 표만으로는 출발하지 않는다"))) return End();
            if (!CaptureGuest(Guest)) return End();
            Host->RequestStartNode(GuestView.AvailableNodes[0], GuestView.PveDifficultyOffers[0].DifficultyTag);
            Advance(8);
        }
        else
        {
            if (Run->GetPhase() != ERunPhase::Combat || GuestView.Phase != ERunPhase::Combat) return false;
            Check(HostView.Phase == ERunPhase::Combat, TEXT("마지막 표로 두 참가자가 함께 전투를 시작한다"));
            return End();
        }
        return false;
    }

    float HostClock(URunStateSubsystem* Run)
    {
        if (FirstClock < 0.f) FirstClock = Run->GetTownSecondsLeft();
        return FirstClock;
    }

    bool CaptureGuest(AGameplayPlayerController* Guest, const TCHAR* Filename = TEXT("GuestQuestBoard.png"))
    {
        const TSharedPtr<SViewport> Widget = Guest->GetWorld()->GetGameViewport() ? Guest->GetWorld()->GetGameViewport()->GetGameViewportWidget() : nullptr;
        TArray<FColor> Pixels;
        FIntVector Size = FIntVector::ZeroValue;
        if (!Check(Widget.IsValid() && FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, Size), TEXT("참가자 화면을 캡처한다"))) return false;
        for (FColor& Pixel : Pixels) Pixel.A = 255;
        TArray64<uint8> Png;
        FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
        return Check(FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("Automation/TodoReview/CoopTown") / Filename)), TEXT("참가자 화면을 저장한다"));
    }

    bool ClientsAt(ERunPhase Phase)
    {
        for (AGameplayPlayerController* Client : Clients)
        {
            AGameplayGameState* State = Client->GetWorld()->GetGameState<AGameplayGameState>();
            if (!State || State->GetViewState().Phase != Phase) return false;
        }
        return true;
    }

    bool Synchronized()
    {
        ACombatRoundCoordinator* Server = Host->GetRoundCoordinator();
        if (!Server) return false;
        for (AGameplayPlayerController* Client : Clients)
        {
            ACombatRoundCoordinator* Remote = Client->GetRoundCoordinator();
            Status = Client->GetRoundRequestStatus().ToString();
            if (!Remote || Client->GetRoundParticipantSlot() <= 0 || Client->IsRoundRequestPending() || Remote->GetView().CombatId != Server->GetView().CombatId || Remote->GetView().PlanRevision != Server->GetView().PlanRevision || Remote->GetView().Phase != Server->GetView().Phase) return false;
            if (Remote->GetView().Units.Num() != Server->GetView().Units.Num()) return false;
            for (const auto& Unit : Server->GetView().Units)
            {
                const auto* Received = Remote->GetView().Units.FindByPredicate([&Unit](const auto& Candidate) { return Candidate.UnitId == Unit.UnitId; });
                if (!Received || Received->OwnerSlot != Unit.OwnerSlot || Received->HP != Unit.HP || Received->Command.SkillId != Unit.Command.SkillId || Received->Command.TargetUnitId != Unit.Command.TargetUnitId) return false;
            }
        }
        return !Host->IsRoundRequestPending();
    }

    // MP rises from zero in every battle, so only a drop between two looks proves a paid cost. Each observer keeps its own last value.
    // MP는 전투마다 0에서 차오르므로 두 번 확인한 사이에 줄어든 경우만 비용 지불로 봅니다. 관찰자마다 마지막 값을 따로 보관합니다.
    bool ObserveMPSpent(const UObject* Observer, const AUnitBase* Unit)
    {
        const int32 Current = Unit->GetCurrentMP();
        int32& Last = ObservedMP.FindOrAdd({Observer, Unit}, Current);
        const bool bSpent = Current < Last;
        Last = Current;
        return bSpent;
    }

    static bool SameTotals(const TArray<FCombatReportTotals>& Left, const TArray<FCombatReportTotals>& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FCombatReportTotals::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    }

    static bool HasStatistics(const TArray<FCombatReportTotals>& Totals)
    {
        const FCombatReportTotals Empty;
        return Totals.ContainsByPredicate([&Empty](const FCombatReportTotals& Total) { return !FCombatReportTotals::StaticStruct()->CompareScriptStruct(&Total, &Empty, 0); });
    }

    bool Check(bool bValue, const TCHAR* Message) { return Test->TestTrue(Message, bValue); }
    void Advance(int32 Next) { Stage = Next; Started = FPlatformTime::Seconds(); }
    bool End() { GEditor->RequestEndPlayMap(); Advance(9); return false; }
    FAutomationTestBase* Test;
    int32 Count;
    FString Slot;
    FString Status;
    int32 Stage = 0;
    int32 Active = 0;
    int32 EncounterIndex = 0;
    int32 ManualPlanRevision = 0;
    int32 RewardParticipant = 0;
    double Started = 0;
    bool bSawMontage = false;
    bool bSawSwordCast = false;
    bool bSawSwordHit = false;
    bool bSawUnarmedCast = false;
    bool bSawResolvingSync = false;
    bool bSawMPSpent = false;
    TMap<TPair<const UObject*, const AUnitBase*>, int32> ObservedMP;
    bool bPreparedCombatHP = false;
    bool bSturdyEnemies = false;
    static constexpr float FixtureMaxHP = 10000.0f;
    float FixtureEnemyHP = 0.0f;
    FName SwordSkillId;
    FName UnarmedSkillId;
    TArray<FName> SwordActiveIds;
    FGuid SwordOwnerId;
    int32 SwordUnitId = INDEX_NONE;
    FGuid CombatId;
    bool bSawRemoteWalking = false;
    bool bRewardRequestSent = false;
    AGameplayPlayerController* Host = nullptr;
    TWeakObjectPtr<AGameplayPlayerController> HostHandle;
    TArray<TWeakObjectPtr<AGameplayPlayerController>> ClientHandles;
    TArray<AGameplayPlayerController*> Clients;
    TArray<AGameplayPlayerController*> ServerControllers;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TStrongObjectPtr<UAnimMontage> LoopMontage;
    AUnitBase* MontageUnit = nullptr;
    TSet<AGameplayPlayerController*> RemoteCosts;
    TSet<AGameplayPlayerController*> RemoteMontages;
    TSet<AGameplayPlayerController*> RemoteMeters;
    const bool bReviewStats = FParse::Param(FCommandLine::Get(), TEXT("ProjectARemoteStatsReview"));
    bool bCapturedMeter = false;
    bool bCapturedAnalysis = false;
    int32 AnalysisFrames = 0;
    TSharedPtr<TOptional<bool>> FinishTotals;
    TArray<FRunPartyMember> RewardPartyBefore;
    TArray<int32> RewardChoices;
    bool bSwordHitOnly = false;
    bool bInventory = false;
    bool bTown = false;
    FName GuestShop;
    FName HostShop;
    int32 BagCount = 0;
    int32 HostRevision = 0;
    float FirstClock = -1.f;
    int32 GiftIndex = INDEX_NONE;
    FString GiftName;
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FRunRoundPIETest, "ProjectA.RunRoundPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FRunRoundPIETest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    for (int32 Count : { 1, 2, 4 })
    {
        Names.Add(FString::Printf(TEXT("%dPlayers"), Count));
        Commands.Add(FString::FromInt(Count));
    }
}

bool FRunRoundPIETest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<ProjectARunRoundTests::FRunRoundPIE>(this, FCString::Atoi(*Parameters)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRoundSwordActiveTest, "ProjectA.RunRoundSwordActive", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRoundSwordActiveTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<ProjectARunRoundTests::FRunRoundPIE>(this, 1, ProjectARunRoundTests::FRunRoundPIE::EGoal::SwordHit));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatDeathRagdollPIETest, "ProjectA.Combat.DeathRagdollPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatDeathRagdollPIETest::RunTest(const FString& Parameters)
{
    if (!TestFalse(TEXT("기존 PIE 세션이 없어야 한다"), GEditor->IsPlaySessionInProgress())) return false;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings(NewObject<ULevelEditorPlaySettings>());
    Settings->SetPlayNetMode(PIE_Standalone);
    Settings->SetPlayNumberOfClients(1);
    Settings->SetRunUnderOneProcess(true);
    Settings->bLaunchSeparateServer = false;
    if (!TodoReviewWindowPlacement::Configure(this, Settings.Get())) return false;
    FRequestPlaySessionParams Params;
    Params.EditorPlaySettings = Settings.Get();
    Params.SessionDestination = EPlaySessionDestinationType::InProcess;
    Params.WorldType = EPlaySessionWorldType::PlayInEditor;
    Params.bAllowOnlineSubsystem = false;
    Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Development/DebugCombat");
    GEditor->RequestPlaySession(Params);

    // The debug spawn menu loads every monster, and building their meshes can take a minute. Load them before the timed check starts.
    // 디버그 소환 메뉴는 모든 몬스터를 불러오며 메시 빌드에 1분까지 걸릴 수 있어 시간을 재는 검사 전에 미리 불러옵니다.
    ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Settings]()
    {
        const ACombatDebugGameMode* Mode = GEditor->PlayWorld ? GEditor->PlayWorld->GetAuthGameMode<ACombatDebugGameMode>() : nullptr;
        if (!Mode) return false;
        TArray<FName> Ids;
        TArray<FText> Names;
        Mode->GetDebugSpawnOptions(true, Ids, Names);
        return true;
    }, [this]() { AddError(TEXT("디버그 전투 PIE 시작 시간 초과")); return true; }, 45.f));

    // Compare consecutive hits on the same warrior and recheck the settled pose one second later.
    // 같은 전사에게 마지막 피해를 달리해 거리를 비교하고 멈춘 자세를 1초 뒤 다시 검사합니다.
    auto CheckDeath = [this, Settings, Hit = 0, LastChange = 0.0, LastDistance = 0.0, Start = FVector::ZeroVector, Pose = TArray<FTransform>(), Fallen = FTransform::Identity]() mutable
    {
        constexpr float Damage[] = {10.f, 50.f, 100.f};
        UWorld* World = GEditor->PlayWorld;
        ACombatDebugGameMode* Mode = World ? World->GetAuthGameMode<ACombatDebugGameMode>() : nullptr;
        ACombatManager* Combat = Mode ? Mode->GetCombatManager() : nullptr;
        if (!Combat
            || !Combat->GetRoundCoordinator()
            || Combat->GetRegisteredUnits().Num() != 2
            || World->GetTimeSeconds() - LastChange < 0.75) return false;
        AUnitBase* Ally = Combat->GetRegisteredUnits()[0];
        AUnitBase* Enemy = Combat->GetRegisteredUnits()[1];
        if (Ally->GetTeam() == ETeam::Enemy) Swap(Ally, Enemy);
        USkeletalMeshComponent* Mesh = Ally->GetMesh();
        const FVector Pelvis = Mesh->GetSocketLocation(TEXT("pelvis"));
        FText Error;
        if (Ally->IsUnitAlive())
        {
            if (!TestTrue(TEXT("전사 골반을 추적할 수 있다"), Mesh->DoesSocketExist(TEXT("pelvis")))) return true;
            const bool bReady = Combat->GetRoundCoordinator()->SetDebugUnitHealth(World->GetFirstPlayerController(), Ally->UnitIndex, 100.f, 1.f, Error);
            if (!TestTrue(TEXT("최대 체력 100, 남은 체력 1로 설정 ") + Error.ToString(), bReady)) return true;
            LastChange = World->GetTimeSeconds();
            Start = Pelvis;
            if (!TestTrue(TEXT("GAS 피해로 전사 처치"), UCombatEffectLibrary::ApplyDamageToUnit(Enemy, Ally, UGE_Damage::StaticClass(), Damage[Hit]) && !Ally->IsUnitAlive())) return true;
            TestTrue(TEXT("사망 시 래그돌 물리가 시작된다"), Mesh->IsAnySimulatingPhysics());
            TestTrue(TEXT("래그돌끼리 서로 밀지 않는다"), Mesh->GetCollisionResponseToChannel(ECC_PhysicsBody) == ECR_Ignore);
            TestTrue(TEXT("처치자의 반대 방향으로 튕긴다"), FVector::DotProduct(Ally->DeathImpulse, Ally->GetActorLocation() - Enemy->GetActorLocation()) > 0.0);
            return false;
        }
        const double Age = World->GetTimeSeconds() - LastChange;
        if (Age < 2.5) return false;
        if (Pose.IsEmpty())
        {
            Fallen = Mesh->GetComponentTransform();
            Pose = Mesh->GetComponentSpaceTransforms();
            const double Distance = FVector::Dist2D(Start, Pelvis);
            AddInfo(FString::Printf(TEXT("마지막 피해 %.0f%%, 수평 이동 %.1fcm, 골반 위치 %s → %s"), Damage[Hit], Distance, *Start.ToString(), *Pelvis.ToString()));
            TestTrue(TEXT("마지막 피해가 클수록 멀리 밀려난다"), Distance > LastDistance);
            LastDistance = Distance;
            TestTrue(TEXT("바닥에 쓰러진다"), FMath::IsWithin(Pelvis.Z, 0.0, Start.Z - 30.0));
            TestFalse(TEXT("쓰러진 뒤 물리 시뮬레이션이 끝난다"), Mesh->IsAnySimulatingPhysics());
            TestTrue(TEXT("시체와 추가 충돌이 없다"), Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
            return false;
        }
        if (Age < 3.5) return false;
        TestTrue(TEXT("시체의 위치와 회전이 고정된다"), Fallen.Equals(Mesh->GetComponentTransform()));
        const auto SameBone = [](const FTransform& A, const FTransform& B) { return A.Equals(B); };
        TestTrue(TEXT("마지막 자세에서 모든 본이 멈춘다"), Algo::Compare(Pose, Mesh->GetComponentSpaceTransforms(), SameBone));
        const bool bRevived = Combat->GetRoundCoordinator()->ReviveDebugUnit(World->GetFirstPlayerController(), Ally->UnitIndex, Error);
        if (!TestTrue(TEXT("디버그 부활 성공 ") + Error.ToString(), bRevived)) return true;
        TestTrue(TEXT("부활하면 애니메이션이 다시 동작한다"), Mesh->IsComponentTickEnabled()
            && Mesh->GetAnimInstance()
            && !Mesh->bPauseAnims);
        Pose.Reset();
        LastChange = World->GetTimeSeconds();
        return ++Hit == UE_ARRAY_COUNT(Damage);
    };
    ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand(MoveTemp(CheckDeath), [this]() { AddError(TEXT("사망 물리 PIE 시간 초과")); return true; }, 45.f));

    // This attack scales cloth bones to zero. Dying during it once created bodies without mass and spread NaN through the scene.
    // 이 공격은 옷 장식 본을 0으로 줄입니다. 공격 중에 사망하면 질량 없는 바디가 생겨 물리 전체에 NaN이 퍼지던 경우를 검사합니다.
    auto CheckHiddenPartDeath = [this, Unit = TWeakObjectPtr<AUnitBase>(), Killer = TWeakObjectPtr<AUnitBase>(), StartTime = 0.0, Origin = FVector::ZeroVector]() mutable
    {
        UWorld* World = GEditor->PlayWorld;
        if (!World) return false;
        const auto CountTinyBodies = [&Unit]()
        {
            int32 Count = 0;
            for (const FBodyInstance* Body : Unit->GetMesh()->Bodies) Count += Body && Body->IsValidBodyInstance() && Body->Scale3D.GetAbsMin() < 0.01 ? 1 : 0;
            return Count;
        };
        if (!Unit.IsValid())
        {
            UClass* Class = LoadClass<AUnitBase>(nullptr, TEXT("/Game/User_JeHoon/Assets/ParagonFengMao/Characters/Heroes/FengMao/Blueprints/BP_Monster_GlaiveMonkGuard.BP_Monster_GlaiveMonkGuard_C"));
            UAnimMontage* Attack = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/User_JeHoon/Assets/ParagonFengMao/Characters/Heroes/FengMao/Animations/AM_MonsterMagic_GlaiveMonk.AM_MonsterMagic_GlaiveMonk"));
            const ACombatDebugGameMode* Mode = World->GetAuthGameMode<ACombatDebugGameMode>();
            ACombatManager* Combat = Mode ? Mode->GetCombatManager() : nullptr;
            if (!TestTrue(TEXT("언월도 몬스터와 공격 몽타주"), Class && Attack
                && Combat && !Combat->GetRegisteredUnits().IsEmpty())) return true;
            Killer = Combat->GetRegisteredUnits()[0];
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Unit = World->SpawnActor<AUnitBase>(Class, Killer->GetActorLocation() + FVector(0.0, 600.0, 0.0), FRotator::ZeroRotator, Spawn);
            if (!TestTrue(TEXT("몬스터 생성과 공격 재생"), Unit.IsValid() && Unit->GetMesh()->GetAnimInstance() && Unit->GetMesh()->GetAnimInstance()->Montage_Play(Attack) > 0.f)) return true;
            StartTime = World->GetTimeSeconds();
            return false;
        }
        if (Unit->IsUnitAlive())
        {
            if (World->GetTimeSeconds() - StartTime < 0.5) return false;
            if (!TestTrue(TEXT("공격 중 크기가 0인 물리 바디가 있다"), CountTinyBodies() > 0)) return true;
            Origin = Unit->GetMesh()->GetSocketLocation(TEXT("pelvis"));
            Unit->Die(Killer.Get(), 50.f);
            TestEqual(TEXT("래그돌이 시작될 때 크기가 0인 바디가 없다"), CountTinyBodies(), 0);
            TestTrue(TEXT("숨긴 파츠가 있어도 래그돌이 시작된다"), Unit->GetMesh()->IsAnySimulatingPhysics());
            StartTime = World->GetTimeSeconds();
            return false;
        }
        if (World->GetTimeSeconds() - StartTime < 2.5) return false;
        const bool bFinite = Algo::AllOf(Unit->GetMesh()->GetComponentSpaceTransforms(), [](const FTransform& Bone) { return !Bone.ContainsNaN(); });
        TestTrue(TEXT("쓰러진 자세에 NaN이 없다"), bFinite);
        const double Distance = FVector::Dist(Origin, Unit->GetMesh()->GetSocketLocation(TEXT("pelvis")));
        AddInfo(FString::Printf(TEXT("숨긴 파츠가 있는 몬스터의 골반 이동 %.1fcm"), Distance));
        TestTrue(TEXT("시체가 튕겨 나가지 않는다"), Distance < 600.0);
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand(MoveTemp(CheckHiddenPartDeath), [this]() { AddError(TEXT("숨긴 파츠 사망 물리 시간 초과")); return true; }, 45.f));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopTownPIETest, "ProjectA.CoopTownPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopTownPIETest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<ProjectARunRoundTests::FRunRoundPIE>(this, 2, ProjectARunRoundTests::FRunRoundPIE::EGoal::Town));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryCoopPIETest, "ProjectA.InventoryCoopPIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInventoryCoopPIETest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<ProjectARunRoundTests::FRunRoundPIE>(this, 2, ProjectARunRoundTests::FRunRoundPIE::EGoal::Inventory));
    return true;
}

#endif
