#pragma once

#include "CoreMinimal.h"
#include "Combat/AI/PartyControlTypes.h"
#include "Game/Run/RunIdentityTypes.h"
#include "Types/CombatResult.h"
#include "CombatViewTypes.generated.h"

class AUnitBase;

// Actor references belong only to this replicated presentation view, never to persistent Run or command data.
// 액터 참조는 이 복제 표시 뷰에만 속하며 영구 Run 또는 명령 데이터에는 저장하지 않습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatUnitView
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    TObjectPtr<AUnitBase> Unit = nullptr;

    UPROPERTY(BlueprintReadOnly)
    FGuid RuntimeUnitId;

    UPROPERTY(BlueprintReadOnly)
    FGuid CharacterId;

    UPROPERTY(BlueprintReadOnly)
    FRunAccountId OwnerAccountId;

    UPROPERTY(BlueprintReadOnly)
    EPartyControlMode PartyControlMode = EPartyControlMode::Human;
};

// Clients observe a server-produced round combat view without running the round coordinator logic themselves.
// 클라이언트는 라운드 조정자 로직을 직접 실행하지 않고 서버가 만든 라운드 전투 뷰를 관찰합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatViewState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    FGuid CombatInstanceId;

    UPROPERTY(BlueprintReadOnly)
    FGuid RunId;

    UPROPERTY(BlueprintReadOnly)
    int32 HostEpoch = 0;

    // Carries the current round number from the round coordinator, not an individual unit turn.
    // 개별 유닛 턴이 아닌 라운드 조정자의 현재 라운드 번호를 담습니다.
    UPROPERTY(BlueprintReadOnly)
    int32 TurnSerial = 0;

    UPROPERTY(BlueprintReadOnly)
    bool bCombatActive = false;

    UPROPERTY(BlueprintReadOnly)
    bool bSuspendedForRecovery = false;

    UPROPERTY(BlueprintReadOnly)
    ECombatResult CombatResult = ECombatResult::None;

    UPROPERTY(BlueprintReadOnly)
    TArray<FCombatUnitView> Units;

    // A revision bump refreshes observers even when no other replicated view field changed.
    // 다른 복제 뷰 필드가 바뀌지 않아도 리비전 증가로 관찰자를 갱신합니다.
    UPROPERTY()
    uint32 ViewRevision = 0;
};
