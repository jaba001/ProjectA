#include "Unit/PlayerUnit.h"
#include "Net/UnrealNetwork.h"

APlayerUnit::APlayerUnit()
{
    InitMaxHP = 200.0f;
}

void APlayerUnit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(APlayerUnit, PartyControlMode);
}

bool APlayerUnit::ApplyPartyControlMode(EPartyControlMode Mode)
{
    if (!HasAuthority() || IsBusy() || (Mode != EPartyControlMode::Human && Mode != EPartyControlMode::ServerAI) || (Mode == EPartyControlMode::ServerAI && GetTeam() != ETeam::Player))
    {
        return false;
    }
    if (PartyControlMode == Mode)
    {
        return true;
    }
    PartyControlMode = Mode;
    AIControlSessionId = Mode == EPartyControlMode::ServerAI ? FGuid::NewGuid() : FGuid();
    ForceNetUpdate();
    OnRep_PartyControlMode();
    return true;
}

void APlayerUnit::OnRep_PartyControlMode()
{
    // Ownership presentation never activates local AI or mutates combat state.
    // 소유권 표시는 로컬 AI를 활성화하거나 전투 상태를 변경하지 않습니다.
    OnRep_Team();
}
