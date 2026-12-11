#pragma once

#include "CoreMinimal.h"
#include "Controller/CombatRoundPlayerController.h"
#include "Combat/Commands/CombatActionTypes.h"
#include "Game/Run/RunIdentityTypes.h"
#include "PartyPlayerController.generated.h"

class AUnitBase;
class ACombatManager;
class ACombatGridTile;
class USkillDefinitionDataAsset;

// Holds the combat context and participant binding; its Legacy entry points stay only for asset compatibility and do nothing.
// 전투 컨텍스트와 참가자 바인딩을 보유하며 Legacy 진입점은 에셋 호환용으로만 남아 아무 동작도 하지 않습니다.
UCLASS()
class PROJECTA_API APartyPlayerController : public ACombatRoundPlayerController
{
    GENERATED_BODY()

public:
    APartyPlayerController();
    void SetCombatContext(ACombatManager* InManager, bool bEnableInput);
    void SetCombatParticipantBinding(const FRunAccountId& AccountId, FGuid BindingId);
    FGuid GetParticipantBindingId() const { return ParticipantBindingId; }
    bool IsCombatInputEnabled() const { return bCombatInputEnabled; }
    virtual bool IsRoundInputEnabled() const override { return bCombatInputEnabled; }

    UFUNCTION(BlueprintCallable, Category = "Combat")
    ACombatManager* GetCombatManager() const { return CombatManager; }

    // Legacy serialized calls reject execution instead of bypassing the round lock.
    // 기존 직렬화 호출은 라운드 잠금을 우회하지 않고 실행을 거부합니다.
    UFUNCTION(BlueprintCallable, Category = "Combat|Legacy", meta = (DeprecatedFunction, DeprecationMessage = "Select a unit in round planning."))
    AUnitBase* GetActiveUnit() const;

    UFUNCTION(BlueprintCallable, Category = "Combat|Legacy", meta = (DeprecatedFunction, DeprecationMessage = "Use round readiness."))
    void RequestEndTurn();

    FCombatActionResponse SubmitCombatActionRequest(const FCombatActionRequest& Request);

    UFUNCTION(BlueprintCallable, Category = "Tile|Legacy", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    void EnterMoveMode();

    UFUNCTION(BlueprintCallable, Category = "Tile|Legacy", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    void EnterSkillMode(USkillDefinitionDataAsset* SkillData);

    UFUNCTION(BlueprintCallable, Category = "Tile")
    void CancelTileInputMode();

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    UFUNCTION()
    void OnRep_CombatContext();

    void HandleCombatViewChanged();
    TWeakObjectPtr<ACombatManager> ObservedCombatManager;

    UPROPERTY(ReplicatedUsing = OnRep_CombatContext)
    FRunAccountId BoundParticipantAccount;

    UPROPERTY(ReplicatedUsing = OnRep_CombatContext)
    FGuid ParticipantBindingId;

    UPROPERTY(ReplicatedUsing = OnRep_CombatContext)
    bool bCombatInputEnabled = false;

    UPROPERTY(ReplicatedUsing = OnRep_CombatContext)
    TObjectPtr<ACombatManager> CombatManager;
};
