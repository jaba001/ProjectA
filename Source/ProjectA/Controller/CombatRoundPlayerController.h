#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Presentation/CombatShoulderFocus.h"
#include "CombatRoundPlayerController.generated.h"

class ACombatRoundCoordinator;
class ACombatGridTile;
class ACombatArena;
class ACombatShoulderCamera;
class ACombatFirstPersonCamera;
class AUnitBase;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnRoundWorldUnitClicked, int32);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRoundWorldTileClicked, FIntPoint);

// Drives the combat camera (auto-battle top view and first person, shoulder view otherwise) and sends round-planning requests used outside auto battle.
// 전투 카메라(자동 전투 탑뷰와 1인칭, 그 외 숄더뷰)를 구동하고 자동 전투 밖에서 쓰는 라운드 계획 요청을 보냅니다.
UCLASS()
class PROJECTA_API ACombatRoundPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    ACombatRoundPlayerController();
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    void SetRoundSession(ACombatRoundCoordinator* InCoordinator, int32 InSlot);
    ACombatRoundCoordinator* GetRoundCoordinator() const { return Coordinator; }
    int32 GetRoundParticipantSlot() const { return ParticipantSlot; }
    const FText& GetRoundRequestStatus() const { return RequestStatus; }
    bool IsRoundRequestPending() const;
    virtual bool IsRoundInputEnabled() const { return true; }
    void SubmitRoundPlan(const FCombatRoundCommand& Command);
    void SubmitRoundMove(int32 UnitId, FIntPoint Destination);
    void CancelRoundMove(int32 UnitId);
    void SetRoundReady(bool bReady);
    void SetRoundCameraUnit(int32 UnitId);
    FOnRoundWorldUnitClicked OnRoundWorldUnitClicked;
    FOnRoundWorldTileClicked OnRoundWorldTileClicked;
    bool HandleRoundWorldTileClicked(ACombatGridTile* Tile);

    UFUNCTION(Client, Reliable)
    void ClientReceiveRoundResponse(bool bAccepted, const FText& Message);

protected:
    virtual void SetupInputComponent() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual bool CanActivateRoundCamera() const { return true; }
    void EnsureRoundCamera(ACombatArena* Arena);

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera", meta = (ClampMin = "0", ClampMax = "2"))
    float ShoulderBlendInSeconds = 0.3f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera", meta = (ClampMin = "0", ClampMax = "2"))
    float ShoulderBlendOutSeconds = 0.45f;

    // Top view to first person at the end of the auto battle intro.
    // 자동 전투 소개가 끝날 때 탑뷰에서 1인칭으로 전환하는 시간입니다.
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera", meta = (ClampMin = "0", ClampMax = "3"))
    float FirstPersonBlendInSeconds = 1.2f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera", meta = (ClampMin = "0", ClampMax = "3"))
    float FirstPersonBlendOutSeconds = 0.8f;

    // The fallen unit's last view holds this long before moving to a living ally.
    // 쓰러진 유닛의 마지막 시점을 이 시간 동안 유지한 뒤 생존 아군으로 넘어갑니다.
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera", meta = (ClampMin = "0", ClampMax = "3"))
    float FirstPersonDeathHoldSeconds = 1.f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera", meta = (ClampMin = "0", ClampMax = "2"))
    float FirstPersonSwitchBlendSeconds = 0.6f;

private:
    void UpdateRoundCamera();
    // Auto battle: top view during the intro, then the first-person view of the local player's character.
    // 자동 전투: 소개 동안 탑뷰, 이후 로컬 플레이어 캐릭터의 1인칭 시점입니다.
    void UpdateAutoBattleCamera();
    AUnitBase* ChooseFirstPersonUnit() const;
    bool IsFirstPersonViewActive() const;
    void ToggleAutoBattleView();
    void ReturnToTacticalCamera(bool bImmediate = false);
    bool CanSelectRoundWorldTarget() const;
    bool IsCursorOverGameViewport() const;
    void HandleRoundWorldClick();
    // Records the view the pending request targets and shows its status until the server replies.
    // 대기 중 요청이 대상으로 하는 뷰를 기록하고 서버 응답 전까지 상태 문구를 표시합니다.
    void BeginRoundRequest(const FCombatRoundView& View, const FText& Status);
    // A unit this participant controls in the planning flow: a living ally of its own slot.
    // 계획 흐름에서 이 참가자가 조작하는 유닛, 즉 자기 슬롯의 생존 아군입니다.
    bool IsOwnedLivingAlly(const FCombatRoundUnitView& Unit) const;

    UFUNCTION(Server, Reliable)
    void ServerSubmitRoundPlan(FGuid CombatId, int32 RoundNumber, int32 Revision, FCombatRoundCommand Command);

    UFUNCTION(Server, Reliable)
    void ServerSubmitRoundMove(FGuid CombatId, int32 RoundNumber, int32 Revision, int32 UnitId, FIntPoint Destination);

    UFUNCTION(Server, Reliable)
    void ServerCancelRoundMove(FGuid CombatId, int32 RoundNumber, int32 Revision, int32 UnitId);

    UFUNCTION(Server, Reliable)
    void ServerSetRoundReady(FGuid CombatId, int32 RoundNumber, int32 Revision, bool bReady);

    UFUNCTION()
    void OnRep_RoundSession();

    UPROPERTY(ReplicatedUsing = OnRep_RoundSession)
    TObjectPtr<ACombatRoundCoordinator> Coordinator;

    UPROPERTY(Replicated)
    int32 ParticipantSlot = 0;

    FText RequestStatus;
    FGuid RequestedCombatId;
    int32 RequestedRound = 0;
    int32 RequestedRevision = 0;
    bool bRequestPending = false;
    bool bAwaitingReplicatedResult = false;
    bool bCameraInitialized = false;
    bool bShoulderCameraActive = false;
    int32 PreferredCameraUnitId = INDEX_NONE;
    FCombatShoulderFocus ShoulderFocus;
    TWeakObjectPtr<AActor> TacticalViewTarget;
    TWeakObjectPtr<ACombatArena> CameraArena;
    TWeakObjectPtr<AUnitBase> CameraUnit;
    FGuid CameraCombatId;
    int32 CameraRoundNumber = 0;

    UPROPERTY(Transient)
    TObjectPtr<ACombatShoulderCamera> ShoulderCamera;

    // Two cameras alternate so a switch between allies blends instead of cutting.
    // 아군 간 전환이 끊기지 않고 블렌드되도록 카메라 두 대를 번갈아 씁니다.
    UPROPERTY(Transient)
    TArray<TObjectPtr<ACombatFirstPersonCamera>> FirstPersonCameras;
    int32 ActiveFirstPersonCamera = INDEX_NONE;
    TWeakObjectPtr<AUnitBase> FirstPersonUnit;
    double FirstPersonDeathTime = -1.0;
    bool bPreferTacticalView = false;
};
