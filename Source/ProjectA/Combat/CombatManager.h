#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Types/CombatResult.h"
#include "Combat/Network/CombatViewTypes.h"
#include "CombatManager.generated.h"

class AUnitBase;
class ACombatGridManager;
class ACombatGridTile;
class UCombatActionAuthority;
class ACombatRoundCoordinator;
class APartyPlayerController;

DECLARE_MULTICAST_DELEGATE(FOnCombatViewChanged);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCombatResult, ECombatResult);

// Connects persistent encounter ownership to the authoritative auto-battle round coordinator (DebugCombat keeps round planning).
// 영속 인카운터 소유권을 서버 권위의 자동 전투 라운드 조정자에 연결합니다(DebugCombat은 라운드 계획을 유지합니다).
UCLASS()
class PROJECTA_API ACombatManager : public AActor
{
    GENERATED_BODY()

public:
    FOnCombatResult OnCombatResult;
    FOnCombatViewChanged OnCombatViewChanged;
    void SuspendCombatForRecovery();
    bool IsCombatActive() const;
    void EndCombat();
    void ResetCombat();
    void SetCombatGrid(ACombatGridManager* Grid);
    const TArray<AUnitBase*>& GetRegisteredUnits() const { return CombatUnits; }
    UCombatActionAuthority* GetActionAuthority() const { return ActionAuthority; }
    ACombatRoundCoordinator* GetRoundCoordinator() const { return RoundCoordinator; }
    ACombatGridManager* GetCombatGrid() const { return CombatGridManager; }
    const FCombatViewState& GetCombatViewState() const { return CombatView; }
    FGuid GetCombatInstanceId() const { return CombatView.CombatInstanceId; }
    ECombatResult GetCombatResult() const;
    FGuid GetRuntimeUnitId(const AUnitBase* Unit) const;
    FGuid GetCharacterId(const AUnitBase* Unit) const;
    FRunAccountId GetOwnerAccountId(const AUnitBase* Unit) const;
    bool IsPartyAIControlled(const AUnitBase* Unit) const;

    // Publish from server state changes; clients can only consume the replicated view.
    // 서버 상태 변경 시 게시하며 클라이언트는 복제된 뷰만 읽습니다.
    void PublishCombatView();
    // Clear a disposable result before debug revival resumes the same battle.
    // 디버그 부활로 같은 전투를 재개하기 전에 일회성 결과를 초기화합니다.
    void ClearDebugCombatResult();

    // Sets combat manager defaults.
    // 전투 매니저 기본값을 설정합니다.
    ACombatManager();

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    // Initializes combat references after actor startup.
    // 액터 시작 후 전투 참조를 초기화합니다.
    virtual void BeginPlay() override;

    // Registers replicated combat state.
    // 복제되는 전투 상태를 등록합니다.
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;


private:
    UPROPERTY(ReplicatedUsing = OnRep_CombatView)
    FCombatViewState CombatView;

    UFUNCTION()
    void OnRep_CombatView();

    UFUNCTION()
    void OnRep_CombatGrid();

    UFUNCTION()
    void OnRep_RoundCoordinator();

    bool bSuspendedForRecovery = false;
    UPROPERTY(VisibleAnywhere, Category = "Combat|Commands")
    TObjectPtr<UCombatActionAuthority> ActionAuthority;

    void HandleUnitDied(AUnitBase* Unit);
    void HandleCombatResult(ECombatResult Result);
    // Returns the replicated view entry for a unit, or null when the unit is not in the combat view.
    // 유닛의 복제된 뷰 항목을 반환하며 전투 뷰에 없으면 null을 반환합니다.
    const FCombatUnitView* FindUnitView(const AUnitBase* Unit) const;
    // Unbinds, stops, destroys and clears the current round coordinator.
    // 현재 라운드 조정자의 바인딩을 해제하고 정지·파괴한 뒤 참조를 비웁니다.
    void DestroyRoundCoordinator();

private:
    // Clients discover the same server-owned round coordinator through this reference.
    // 클라이언트는 이 참조로 동일한 서버 소유 라운드 조정자를 찾습니다.
    UPROPERTY(ReplicatedUsing = OnRep_RoundCoordinator)
    TObjectPtr<ACombatRoundCoordinator> RoundCoordinator = nullptr;

    // Combat unit list (owned by server)
    // 전투 유닛 목록 (서버 소유)
    UPROPERTY()
    TArray<AUnitBase*> CombatUnits;

    UPROPERTY(ReplicatedUsing = OnRep_CombatGrid)
    TObjectPtr<ACombatGridManager> CombatGridManager;

public:
    void StartCombat_Internal();

    // Register units (server only)
    // 유닛 등록 (서버 전용)
    void RegisterUnits(const TArray<AUnitBase*>& Units);
    // Add a validated debug actor while preserving the current session and registered actors.
    // 현재 세션과 등록된 액터를 보존하며 검증된 디버그 액터를 추가합니다.
    bool RegisterDebugUnit(AUnitBase* Unit, APartyPlayerController* Controller);

private:
    void ClearPlayerSelection();

public:
    // Refreshes rear-tile protection from living front-line units on both teams.
    // 양 진영의 생존 전열 유닛을 기준으로 후열 타일의 보호 표시를 갱신합니다.
    UFUNCTION(BlueprintCallable, Category = "Combat")
    void RefreshTileProtectedByFront();
};
