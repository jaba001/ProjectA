#include "Controller/PartyPlayerController.h"

#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Net/UnrealNetwork.h"

APartyPlayerController::APartyPlayerController()
{
    bEnableClickEvents = false;
    bEnableMouseOverEvents = false;
    bShowMouseCursor = true;
}

void APartyPlayerController::SetCombatContext(ACombatManager* InManager, bool bEnableInput)
{
    if (!HasAuthority()) return;
    CombatManager = InManager;
    bCombatInputEnabled = bEnableInput;
    OnRep_CombatContext();
    ForceNetUpdate();
}

void APartyPlayerController::SetCombatParticipantBinding(const FRunAccountId& AccountId, FGuid BindingId)
{
    if (!HasAuthority()) return;
    BoundParticipantAccount = AccountId;
    ParticipantBindingId = BindingId;
    OnRep_CombatContext();
    ForceNetUpdate();
}

void APartyPlayerController::OnRep_CombatContext()
{
    if (ObservedCombatManager.Get() != CombatManager)
    {
        if (ObservedCombatManager.IsValid()) ObservedCombatManager->OnCombatViewChanged.RemoveAll(this);
        ObservedCombatManager = CombatManager;
        if (CombatManager) CombatManager->OnCombatViewChanged.AddUObject(this, &APartyPlayerController::HandleCombatViewChanged);
    }
    HandleCombatViewChanged();
}

void APartyPlayerController::HandleCombatViewChanged()
{
    if (!HasAuthority()) return;
    ACombatRoundCoordinator* Round = CombatManager ? CombatManager->GetRoundCoordinator() : nullptr;
    SetRoundSession(Round, Round ? Round->GetParticipantSlot(this) : 0);
}

void APartyPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(APartyPlayerController, CombatManager, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(APartyPlayerController, bCombatInputEnabled, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(APartyPlayerController, BoundParticipantAccount, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(APartyPlayerController, ParticipantBindingId, COND_OwnerOnly);
}

void APartyPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (ObservedCombatManager.IsValid()) ObservedCombatManager->OnCombatViewChanged.RemoveAll(this);
    Super::EndPlay(EndPlayReason);
}

// Kept as an inert Blueprint-callable entry point; tile input modes no longer exist.
// 비활성 Blueprint 호출 진입점으로만 유지하며 타일 입력 모드는 더 이상 존재하지 않습니다.
void APartyPlayerController::CancelTileInputMode()
{
}
