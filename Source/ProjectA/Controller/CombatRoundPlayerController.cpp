#include "Controller/CombatRoundPlayerController.h"

#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Presentation/CombatFollowCamera.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/Encounter/CombatArena.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Layout/WidgetPath.h"
#include "Net/UnrealNetwork.h"
#include "Unit/UnitBase.h"
#include "Widgets/SViewport.h"

ACombatRoundPlayerController::ACombatRoundPlayerController()
{
    bShowMouseCursor = true;
    bAutoManageActiveCameraTarget = false;
}

void ACombatRoundPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    if (InputComponent) InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ACombatRoundPlayerController::HandleRoundWorldClick);
    if (InputComponent) InputComponent->BindKey(EKeys::V, IE_Pressed, this, &ACombatRoundPlayerController::ToggleAutoBattleView);
}

void ACombatRoundPlayerController::ToggleAutoBattleView()
{
    // V switches between the follow view and the top view during auto battle only.
    // V는 자동 전투 중에만 추적 시점과 탑뷰를 전환합니다.
    if (IsLocalController() && IsValid(Coordinator) && Coordinator->IsAutoBattle()) bPreferTacticalView = !bPreferTacticalView;
}

bool ACombatRoundPlayerController::CanSelectRoundWorldTarget() const
{
    if (!IsLocalController() || !IsRoundInputEnabled() || !IsValid(Coordinator) || ParticipantSlot <= 0 || IsRoundRequestPending()) return false;
    const FCombatRoundView& View = Coordinator->GetView();
    if (View.Phase != ECombatRoundPhase::Planning || Coordinator->IsAutoBattle() || Coordinator->IsSAPMovementInProgress()) return false;
    return View.Units.ContainsByPredicate([this](const FCombatRoundUnitView& Unit)
    {
        return IsOwnedLivingAlly(Unit) && IsValid(Unit.Unit) && Unit.Unit->IsUnitAlive();
    });
}

bool ACombatRoundPlayerController::IsCursorOverGameViewport() const
{
    UGameViewportClient* ViewportClient = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
    if (!ViewportClient || !FSlateApplication::IsInitialized()) return false;
    const TSharedPtr<SViewport> ViewportWidget = ViewportClient->GetGameViewportWidget();
    if (!ViewportWidget.IsValid()) return false;
    FSlateApplication& Slate = FSlateApplication::Get();
    const FWidgetPath CursorPath = Slate.LocateWindowUnderMouse(Slate.GetCursorPos(), Slate.GetInteractiveTopLevelWindows());
    // Unhandled panel clicks must not select the world hidden behind the UI.
    // 처리되지 않은 패널 클릭이 UI 뒤의 월드를 선택하지 않도록 합니다.
    return CursorPath.IsValid() && CursorPath.GetLastWidget() == ViewportWidget.ToSharedRef();
}

void ACombatRoundPlayerController::HandleRoundWorldClick()
{
    if (!CanSelectRoundWorldTarget() || !IsCursorOverGameViewport()) return;
    if (!OnRoundWorldUnitClicked.IsBound() && !OnRoundWorldTileClicked.IsBound()) return;
    FVector RayStart;
    FVector RayDirection;
    if (!DeprojectMousePositionToWorld(RayStart, RayDirection)) return;
    const FVector RayEnd = RayStart + RayDirection * HitResultTraceDistance;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RoundWorldClick), false);
    FHitResult WorldHit;
    GetWorld()->LineTraceSingleByChannel(WorldHit, RayStart, RayEnd, ECC_Visibility, Params);
    float ClosestDistance = WorldHit.bBlockingHit ? WorldHit.Distance : HitResultTraceDistance;
    int32 ClickedUnitId = INDEX_NONE;
    // Combat capsules ignore Visibility, so query only the registered units' actual capsules.
    // 전투 캡슐은 Visibility를 무시하므로 등록된 유닛의 실제 캡슐만 직접 검사합니다.
    for (const FCombatRoundUnitView& Unit : Coordinator->GetView().Units)
    {
        if (Unit.HP <= 0.f || !IsValid(Unit.Unit) || !Unit.Unit->IsUnitAlive() || !Unit.Unit->GetActorEnableCollision()) continue;
        UCapsuleComponent* Capsule = Unit.Unit->GetCapsuleComponent();
        if (!Capsule || !Capsule->IsQueryCollisionEnabled()) continue;
        FHitResult UnitHit;
        if (!Capsule->LineTraceComponent(UnitHit, RayStart, RayEnd, Params) || UnitHit.Distance > ClosestDistance) continue;
        ClosestDistance = UnitHit.Distance;
        ClickedUnitId = Unit.UnitId;
    }
    if (ClickedUnitId != INDEX_NONE)
    {
        OnRoundWorldUnitClicked.Broadcast(ClickedUnitId);
        return;
    }
    HandleRoundWorldTileClicked(Cast<ACombatGridTile>(WorldHit.GetActor()));
}

bool ACombatRoundPlayerController::HandleRoundWorldTileClicked(ACombatGridTile* Tile)
{
    if (!CanSelectRoundWorldTarget() || !IsCursorOverGameViewport() || !IsValid(Tile) || Tile->GetWorld() != GetWorld()) return false;
    const ACombatArena* Arena = Coordinator->GetArena();
    if (!IsValid(Arena) || !IsValid(Arena->Grid) || Tile->GetGridManager() != Arena->Grid || Arena->Grid->GetTileAtCoord(Tile->GridCoord) != Tile) return false;
    OnRoundWorldTileClicked.Broadcast(Tile->GridCoord);
    return true;
}

void ACombatRoundPlayerController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    UpdateRoundCamera();
}

void ACombatRoundPlayerController::EnsureRoundCamera(ACombatArena* Arena)
{
    if (!IsLocalController() || !CanActivateRoundCamera() || !IsValid(Arena)) return;
    if (bCameraInitialized && CameraArena == Arena) return;
    ReturnToTacticalCamera(true);
    Arena->ActivateArena(this);
    TacticalViewTarget = GetViewTarget();
    CameraArena = Arena;
    bCameraInitialized = true;
    bFollowedUnitFell = false;
}

void ACombatRoundPlayerController::SetRoundCameraUnit(int32 UnitId)
{
    if (!IsLocalController() || !IsValid(Coordinator) || Coordinator->GetView().Phase != ECombatRoundPhase::Planning) return;
    const FCombatRoundUnitView* Unit = Coordinator->GetView().Units.FindByPredicate([UnitId](const FCombatRoundUnitView& Entry) { return Entry.UnitId == UnitId; });
    if (Unit && IsOwnedLivingAlly(*Unit)) PreferredCameraUnitId = UnitId;
}

void ACombatRoundPlayerController::UpdateRoundCamera()
{
    if (!IsLocalController()) return;
    if (!CanActivateRoundCamera() || !IsValid(Coordinator) || !IsValid(Coordinator->GetArena()))
    {
        ReturnToTacticalCamera();
        bCameraInitialized = false;
        return;
    }
    EnsureRoundCamera(Coordinator->GetArena());
    // Auto battle uses the intro top view, then a third-person or quarter view; round planning stays in the tactical view.
    // 자동 전투는 시작 탑뷰 후 3인칭이나 쿼터뷰를 쓰고 라운드 계획은 전술 시점을 유지합니다.
    if (Coordinator->IsAutoBattle())
    {
        UpdateAutoBattleCamera();
        return;
    }
    if (IsFollowViewActive()) ReturnToTacticalCamera();
}

bool ACombatRoundPlayerController::IsFollowViewActive() const
{
    if (!FollowCameras.IsValidIndex(ActiveFollowCamera) || !IsValid(FollowCameras[ActiveFollowCamera])) return false;
    // The view target changes only when a blend finishes, so a pending blend toward the camera also counts.
    // 시점 대상은 블렌드가 끝나야 바뀌므로 카메라로 향하는 진행 중 블렌드도 활성으로 봅니다.
    const AActor* Camera = FollowCameras[ActiveFollowCamera];
    return GetViewTarget() == Camera || (PlayerCameraManager && PlayerCameraManager->PendingViewTarget.Target == Camera);
}

AUnitBase* ACombatRoundPlayerController::ChooseFollowUnit() const
{
    if (!IsValid(Coordinator)) return nullptr;
    const TArray<FCombatRoundUnitView>& Units = Coordinator->GetView().Units;
    const auto IsLivingAlly = [](const FCombatRoundUnitView& Entry) { return !Entry.bEnemy && Entry.HP > 0.f && IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive(); };
    // Own character first, then the other owned characters; auto battle runs every ally as AI, so any living ally is the last choice.
    // 자기 캐릭터를 먼저, 다음은 다른 소유 캐릭터를 고르며 자동 전투는 모든 아군이 AI라 마지막으로 생존 아군을 고릅니다.
    for (const FCombatRoundUnitView& Entry : Units)
    {
        if (IsLivingAlly(Entry) && Entry.UnitId == PreferredCameraUnitId && Entry.OwnerSlot == ParticipantSlot) return Entry.Unit;
    }
    for (const FCombatRoundUnitView& Entry : Units)
    {
        if (IsLivingAlly(Entry) && ParticipantSlot > 0 && Entry.OwnerSlot == ParticipantSlot) return Entry.Unit;
    }
    for (const FCombatRoundUnitView& Entry : Units)
    {
        if (IsLivingAlly(Entry)) return Entry.Unit;
    }
    return nullptr;
}

ACombatFollowCamera* ACombatRoundPlayerController::PrepareNextFollowCamera(int32& OutIndex, FMinimalViewInfo& OutTemplatePOV)
{
    while (FollowCameras.Num() < 2)
    {
        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ACombatFollowCamera* Camera = GetWorld()->SpawnActor<ACombatFollowCamera>(Params);
        if (!IsValid(Camera)) return nullptr;
        FollowCameras.Add(Camera);
    }
    OutIndex = IsFollowViewActive() ? (ActiveFollowCamera + 1) % FollowCameras.Num() : 0;
    if (TacticalViewTarget.IsValid()) TacticalViewTarget->CalcCamera(0.f, OutTemplatePOV);
    return FollowCameras[OutIndex];
}

void ACombatRoundPlayerController::UpdateAutoBattleCamera()
{
    const FCombatRoundView& View = Coordinator->GetView();
    // The intro keeps the top view; the blend starts early so the third-person view arrives as the first action begins.
    // 소개 동안 탑뷰를 유지하며 첫 행동 시작에 맞춰 3인칭에 도착하도록 블렌드를 미리 시작합니다.
    bool bWantFollow = !bPreferTacticalView && (View.Phase == ECombatRoundPhase::Resolving || View.Phase == ECombatRoundPhase::Planning);
    if (bWantFollow && View.Phase == ECombatRoundPhase::Planning) bWantFollow = Coordinator->GetCombatServerTime() >= Coordinator->GetAutoBattleStartTime() - FollowBlendInSeconds;
    if (!bWantFollow)
    {
        // A new fight starts in third person again; the fallen flag only lasts for the fight it was set in.
        // 새 전투는 다시 3인칭으로 시작하며 쓰러짐 표시는 설정된 전투 동안만 유지합니다.
        if (View.Phase != ECombatRoundPhase::Resolving && View.Phase != ECombatRoundPhase::Planning) bFollowedUnitFell = false;
        ReturnToTacticalCamera();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    AUnitBase* Current = FollowUnit.Get();
    ACombatFollowCamera* Active = IsFollowViewActive() ? FollowCameras[ActiveFollowCamera].Get() : nullptr;
    if (Active && !Active->IsOverview() && Current && !Current->IsUnitAlive())
    {
        if (FollowDeathTime < 0.0)
        {
            FollowDeathTime = Now;
            Active->SetFrozen(true);
        }
        if (Now - FollowDeathTime < FollowDeathHoldSeconds) return;
        bFollowedUnitFell = true;
    }
    // Once the followed character falls, the fight is watched from the quarter view instead of another character.
    // 따라가던 캐릭터가 쓰러지면 다른 캐릭터로 넘어가지 않고 쿼터뷰로 전투를 봅니다.
    AUnitBase* Desired = bFollowedUnitFell ? nullptr : Active && !Active->IsOverview() && Current && Current->IsUnitAlive() ? Current : ChooseFollowUnit();
    if (Active && Desired && Desired == Current && !Active->IsOverview())
    {
        const FCombatRoundUnitView* Entry = View.Units.FindByPredicate([Desired](const FCombatRoundUnitView& Unit) { return Unit.Unit == Desired; });
        Active->SetReturning(Entry && Entry->ActionPhase == ECombatRoundActionPhase::Returning);
        return;
    }
    // With the followed character down (or no ally standing), watch the whole fight from a distant quarter view.
    // 따라가던 캐릭터가 쓰러지면(또는 생존 아군이 없으면) 멀리서 쿼터뷰로 전황 전체를 봅니다.
    if (!Desired && Active && Active->IsOverview()) return;
    // Leave the view alone while another presentation (result, menu, encounter) owns it.
    // 결과·메뉴·인카운터 등 다른 연출이 시점을 가진 동안에는 건드리지 않습니다.
    if (!Active && (!TacticalViewTarget.IsValid() || GetViewTarget() != TacticalViewTarget.Get())) return;
    int32 Next = INDEX_NONE;
    FMinimalViewInfo TemplatePOV;
    ACombatFollowCamera* Camera = PrepareNextFollowCamera(Next, TemplatePOV);
    if (!Camera) return;
    if (Desired) Camera->FollowUnit(Desired, TemplatePOV);
    else
    {
        TArray<AUnitBase*> Units;
        for (const FCombatRoundUnitView& Entry : View.Units)
        {
            if (IsValid(Entry.Unit)) Units.Add(Entry.Unit);
        }
        Camera->ShowOverview(Units, TemplatePOV);
    }
    const float Blend = !Active ? FollowBlendInSeconds : Desired ? FollowSwitchBlendSeconds : OverviewBlendSeconds;
    SetViewTargetWithBlend(Camera, Blend, VTBlend_EaseInOut, 2.f, true);
    ActiveFollowCamera = Next;
    FollowUnit = Desired;
    FollowDeathTime = -1.0;
}

void ACombatRoundPlayerController::ReturnToTacticalCamera(bool bImmediate)
{
    if (IsLocalController() && IsFollowViewActive() && TacticalViewTarget.IsValid())
    {
        SetViewTargetWithBlend(TacticalViewTarget.Get(), bImmediate ? 0.f : FollowBlendOutSeconds, VTBlend_EaseInOut, 2.f, true);
    }
    ActiveFollowCamera = INDEX_NONE;
    FollowUnit.Reset();
    FollowDeathTime = -1.0;
}

void ACombatRoundPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ReturnToTacticalCamera(true);
    for (ACombatFollowCamera* Camera : FollowCameras)
    {
        if (IsValid(Camera)) Camera->Destroy();
    }
    FollowCameras.Reset();
    Super::EndPlay(EndPlayReason);
}

void ACombatRoundPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ACombatRoundPlayerController, Coordinator, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ACombatRoundPlayerController, ParticipantSlot, COND_OwnerOnly);
}

void ACombatRoundPlayerController::SetRoundSession(ACombatRoundCoordinator* InCoordinator, int32 InSlot)
{
    if (!HasAuthority() || (Coordinator == InCoordinator && ParticipantSlot == InSlot)) return;
    Coordinator = InCoordinator;
    ParticipantSlot = InSlot;
    OnRep_RoundSession();
    ForceNetUpdate();
}

void ACombatRoundPlayerController::OnRep_RoundSession()
{
    ReturnToTacticalCamera(true);
    PreferredCameraUnitId = INDEX_NONE;
    TacticalViewTarget.Reset();
    CameraArena.Reset();
    bCameraInitialized = false;
    bRequestPending = false;
    bAwaitingReplicatedResult = false;
    RequestStatus = FText::GetEmpty();
}

bool ACombatRoundPlayerController::IsRoundRequestPending() const
{
    if (!bRequestPending) return false;
    if (!bAwaitingReplicatedResult) return true;
    if (!IsValid(Coordinator)) return false;
    const FCombatRoundView& View = Coordinator->GetView();
    return View.CombatId == RequestedCombatId && View.RoundNumber == RequestedRound && View.PlanRevision <= RequestedRevision;
}

void ACombatRoundPlayerController::BeginRoundRequest(const FCombatRoundView& View, const FText& Status)
{
    RequestedCombatId = View.CombatId;
    RequestedRound = View.RoundNumber;
    RequestedRevision = View.PlanRevision;
    bRequestPending = true;
    bAwaitingReplicatedResult = false;
    RequestStatus = Status;
}

bool ACombatRoundPlayerController::IsOwnedLivingAlly(const FCombatRoundUnitView& Unit) const
{
    return !Unit.bEnemy
        && ParticipantSlot > 0
        && Unit.OwnerSlot == ParticipantSlot
        && Unit.HP > 0.f;
}

void ACombatRoundPlayerController::SubmitRoundPlan(const FCombatRoundCommand& Command)
{
    if (!IsLocalController() || !IsRoundInputEnabled() || !IsValid(Coordinator) || IsRoundRequestPending()) return;
    const FCombatRoundView& View = Coordinator->GetView();
    BeginRoundRequest(View, NSLOCTEXT("CombatRoundPlayerControllerText", "M_254F7259", "계획을 서버에서 확인하고 있습니다."));
    ServerSubmitRoundPlan(View.CombatId, View.RoundNumber, View.PlanRevision, Command);
}

void ACombatRoundPlayerController::SubmitRoundMove(int32 UnitId, FIntPoint Destination)
{
    if (!CanSelectRoundWorldTarget()) return;
    const FCombatRoundView& View = Coordinator->GetView();
    const FCombatRoundUnitView* Unit = View.Units.FindByPredicate([UnitId](const FCombatRoundUnitView& Entry) { return Entry.UnitId == UnitId; });
    if (!Unit || !IsOwnedLivingAlly(*Unit)) return;
    BeginRoundRequest(View, NSLOCTEXT("CombatRound", "MovePending", "이동 예약을 서버에서 확인하고 있습니다."));
    ServerSubmitRoundMove(View.CombatId, View.RoundNumber, View.PlanRevision, UnitId, Destination);
}

void ACombatRoundPlayerController::CancelRoundMove(int32 UnitId)
{
    if (!CanSelectRoundWorldTarget()) return;
    const FCombatRoundView& View = Coordinator->GetView();
    const FCombatRoundUnitView* Unit = View.Units.FindByPredicate([UnitId](const FCombatRoundUnitView& Entry) { return Entry.UnitId == UnitId; });
    if (!Unit || !IsOwnedLivingAlly(*Unit) || !Unit->bHasMovePlan) return;
    BeginRoundRequest(View, NSLOCTEXT("CombatRound", "CancelMovePending", "이동 예약 취소를 서버에서 확인하고 있습니다."));
    ServerCancelRoundMove(View.CombatId, View.RoundNumber, View.PlanRevision, UnitId);
}

void ACombatRoundPlayerController::SetRoundReady(bool bReady)
{
    if (!IsLocalController() || !IsRoundInputEnabled() || !IsValid(Coordinator) || IsRoundRequestPending()) return;
    const FCombatRoundView& View = Coordinator->GetView();
    BeginRoundRequest(View, NSLOCTEXT("CombatRoundPlayerControllerText", "M_E2594D81", "준비 상태를 서버에서 확인하고 있습니다."));
    ServerSetRoundReady(View.CombatId, View.RoundNumber, View.PlanRevision, bReady);
    UpdateRoundCamera();
}

void ACombatRoundPlayerController::ServerSubmitRoundPlan_Implementation(FGuid CombatId, int32 RoundNumber, int32 Revision, FCombatRoundCommand Command)
{
    FText Error = NSLOCTEXT("CombatRoundPlayerControllerText", "M_0B941F54", "라운드 세션에 연결되지 않았습니다.");
    const bool bAccepted = IsRoundInputEnabled() && IsValid(Coordinator) && Coordinator->SubmitPlan(this, CombatId, RoundNumber, Revision, Command, Error);
    ClientReceiveRoundResponse(bAccepted, bAccepted ? NSLOCTEXT("CombatRoundPlayerControllerText", "M_27EFC966", "계획 적용 완료. 모든 아군 계획을 확인한 뒤 준비 완료를 누르세요.") : Error);
}

void ACombatRoundPlayerController::ServerSubmitRoundMove_Implementation(FGuid CombatId, int32 RoundNumber, int32 Revision, int32 UnitId, FIntPoint Destination)
{
    FText Error = NSLOCTEXT("CombatRound", "MoveNoSession", "라운드 세션에 연결되지 않았습니다.");
    const bool bAccepted = IsRoundInputEnabled() && IsValid(Coordinator) && Coordinator->SubmitMove(this, CombatId, RoundNumber, Revision, UnitId, Destination, Error);
    ClientReceiveRoundResponse(bAccepted, bAccepted ? NSLOCTEXT("CombatRound", "MoveAccepted", "이동을 예약했습니다. 준비 완료 후 SAP 이동을 먼저 실행하고 스킬을 사용합니다.") : Error);
}

void ACombatRoundPlayerController::ServerCancelRoundMove_Implementation(FGuid CombatId, int32 RoundNumber, int32 Revision, int32 UnitId)
{
    FText Error = NSLOCTEXT("CombatRound", "CancelMoveNoSession", "라운드 세션에 연결되지 않았습니다.");
    const bool bAccepted = IsRoundInputEnabled() && IsValid(Coordinator) && Coordinator->CancelMove(this, CombatId, RoundNumber, Revision, UnitId, Error);
    ClientReceiveRoundResponse(bAccepted, bAccepted ? NSLOCTEXT("CombatRound", "CancelMoveAccepted", "이동 예약을 취소했습니다. 스킬 계획을 확인해 주세요.") : Error);
}

void ACombatRoundPlayerController::ServerSetRoundReady_Implementation(FGuid CombatId, int32 RoundNumber, int32 Revision, bool bReady)
{
    FText Error = NSLOCTEXT("CombatRoundPlayerControllerText", "M_0B941F54", "라운드 세션에 연결되지 않았습니다.");
    const bool bAccepted = IsRoundInputEnabled() && IsValid(Coordinator) && Coordinator->SetParticipantReady(this, CombatId, RoundNumber, Revision, bReady, Error);
    ClientReceiveRoundResponse(
        bAccepted,
        bAccepted
            ? (bReady ? NSLOCTEXT("CombatRoundPlayerControllerText", "M_9F8EA735", "준비 완료를 반영했습니다.") : NSLOCTEXT("CombatRoundPlayerControllerText", "M_13877AFC", "준비 완료를 취소했습니다."))
            : Error);
}

void ACombatRoundPlayerController::ClientReceiveRoundResponse_Implementation(bool bAccepted, const FText& Message)
{
    // Reliable replies and replicated actor state can arrive independently; wait for the accepted revision.
    // Reliable 응답과 액터 상태 복제는 독립적으로 도착할 수 있으므로 승인된 수정 상태를 기다립니다.
    bRequestPending = bAccepted;
    bAwaitingReplicatedResult = bAccepted;
    RequestStatus = bAccepted ? Message : FText::Format(NSLOCTEXT("CombatRound", "Rejected", "요청 불가: {0}"), Message);
}
