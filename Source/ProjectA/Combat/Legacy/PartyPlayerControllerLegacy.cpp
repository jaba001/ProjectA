#include "Controller/PartyPlayerController.h"

// Preserve reflected names and inert behavior for existing assets; new combat uses round planning.
// 기존 에셋의 리플렉션 이름과 비활성 동작을 유지하며 새 전투는 라운드 계획을 사용합니다.

namespace
{
    FCombatActionResponse RejectLegacyAction(const FCombatActionRequest& Request)
    {
        FCombatActionResponse Response;
        Response.CombatInstanceId = Request.CombatInstanceId;
        Response.RequestSequence = Request.RequestSequence;
        Response.Result = ECombatRequestResult::InvalidContext;
        Response.Message = NSLOCTEXT("PartyPlayerControllerLegacyText", "M_478C9E4B", "개별 턴 즉시 실행은 종료되었습니다. 라운드 계획을 적용한 뒤 준비 완료를 사용하세요.");
        return Response;
    }
}

AUnitBase* APartyPlayerController::GetActiveUnit() const
{
    return nullptr;
}

void APartyPlayerController::RequestEndTurn()
{
    SubmitCombatActionRequest(FCombatActionRequest());
}

FCombatActionResponse APartyPlayerController::SubmitCombatActionRequest(const FCombatActionRequest& Request)
{
    return RejectLegacyAction(Request);
}

void APartyPlayerController::EnterMoveMode()
{
    CancelTileInputMode();
}

void APartyPlayerController::EnterSkillMode(USkillDefinitionDataAsset* SkillData)
{
    CancelTileInputMode();
}
