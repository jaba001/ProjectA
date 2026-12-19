#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Combat/AI/PartyControlTypes.h"
#include "Game/Run/RunParticipationTypes.h"
#include "Game/Run/RunTypes.h"
#include "RunParticipationLibrary.generated.h"

using FRunControlModes = TMap<FGuid, EPartyControlMode, TInlineSetAllocator<4>>;

UCLASS()
class PROJECTA_API URunParticipationLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // Missing selection uses the lowest created slot for compatibility, including a dead selected character.
    // 선택이 없으면 호환을 위해 가장 앞 생성 슬롯을 사용하며 사망한 선택 캐릭터도 유지합니다.
    static bool ResolveStandalonePlayerSlot(const TArray<FRunPartyMember>& Members, int32& OutSlot, FText& OutError);

    // New cooperative runs assign one character per original participant without reinterpreting older saves.
    // 새 협동 Run은 원래 참가자마다 한 캐릭터를 배정하며 기존 저장의 편성을 다시 해석하지 않습니다.
    static bool ValidateNewRunRoster(const FRunIdentityData& Identity, const TArray<FRunPartyMember>& Members, FText& OutError);

    // Structural validation does not authenticate accounts or approve a resume, start or return policy.
    // 구조 검증은 계정 인증이나 재개·시작·복귀 정책의 승인을 대신하지 않습니다.
    UFUNCTION(BlueprintCallable, Category = "Run|Participation")
    static bool Validate(const FRunParticipationData& Participation, const FRunIdentityData& Identity, const TArray<FRunPartyMember>& Members, FText& OutError);

    // Validate a cooperative roster once per operation. A failed request must never leave stale permissions.
    // 협동 참여 명단을 한 작업에서 한 번만 검증하고 실패하면 이전 조작 권한을 남기지 않습니다.
    static bool ResolveControlModes(const FRunParticipationData& Participation, const FRunIdentityData& Identity, const TArray<FRunPartyMember>& Members, FRunControlModes& OutModes, FText& OutError);

    static bool ResolveControlMode(const FRunParticipationData& Participation, const FRunIdentityData& Identity, const TArray<FRunPartyMember>& Members, FGuid CharacterId, EPartyControlMode& OutMode, FText& OutError);

    // Resume may remove human participants permanently; original ownership and join order never change.
    // 재개는 인간 참가자를 영구적으로 줄일 수 있지만 원래 소유권과 합류 번호는 변경하지 않습니다.
    static bool ValidateTransition(const FRunParticipationData& Previous, const FRunIdentityData& PreviousIdentity, const FRunParticipationData& Next, const FRunIdentityData& NextIdentity, const TArray<FRunPartyMember>& Members, FText& OutError);
};
