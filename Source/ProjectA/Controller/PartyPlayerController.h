#pragma once

#include "CoreMinimal.h"
#include "Controller/CombatRoundPlayerController.h"
#include "Game/Run/RunIdentityTypes.h"
#include "PartyPlayerController.generated.h"

class ACombatManager;

// Holds the combat context and participant binding.
// 전투 컨텍스트와 참가자 바인딩을 보유합니다.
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
