#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunIdentityTypes.h"

// Same-PC development only. The transport carries a single-use reference, never a caller-supplied account.
// 같은 PC 개발 전용입니다. 연결에는 일회용 참조만 보내며 사용자가 지정한 계정을 받지 않습니다.
namespace ManagedCoopProfile
{
    bool LoadOrCreate(const FString& Settings, FGuid& OutProfile, FRunAccountId& OutAccount);
    FGuid Issue(FGuid Profile, FGuid RunId);
    bool Consume(FGuid Ticket, FGuid RunId, FRunAccountId& OutAccount);
    void Discard(FGuid Ticket);
}
