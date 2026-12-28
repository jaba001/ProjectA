#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunPersonalTypes.h"
#include "Game/Run/RunTypes.h"

class URunSaveGame;
struct FRandomStream;
struct FRunTargetState;

// The shared town fields a personal state is laid over while one character's request or view is resolved.
// 캐릭터 한 명의 요청이나 화면을 처리하는 동안 개인 상태를 덧씌우는 공용 마을 값입니다.
struct FRunPersonalSlots
{
    ERunPhase& Phase;
    FRunEncounterProgress& Progress;
    FRunItemShopState& Shop;
    int32& ServiceRevision;
    FRunGoldRewardState& Reward;
};

namespace RunPersonalRules
{
    // Co-op town Runs stay personal after everyone but the Host left; a single-player Run never is.
    // 협동 마을 Run은 Host만 남아도 개인별 상태를 유지하며 싱글플레이 Run은 쓰지 않습니다.
    PROJECTA_API bool Uses(const FRunIdentityData& Identity, const FRunTargetState& Target);
    PROJECTA_API FRunPersonalSlots SlotsOf(URunSaveGame& Save);
    PROJECTA_API void Initialize(URunSaveGame& Save);
    PROJECTA_API void Open(const FRunPersonalState& State, const FRunPersonalSlots& Slots);
    // Take the character's changes back and return the shared fields to the party's own values.
    // 캐릭터의 변경을 개인 상태로 되돌리고 공용 값은 파티 기준으로 복구합니다.
    PROJECTA_API void Close(FRunPersonalState& State, const FRunPersonalSlots& Slots);
    // Everyone leaves the building or quest board they had open, keeping the stock they were shown.
    // 모두 열어 둔 건물과 퀘스트 게시판에서 나오며 이미 본 진열은 유지합니다.
    PROJECTA_API void LeaveBuildings(TArray<FRunPersonalState>& States);
    // Find the reward claim of an item copy whichever character received it.
    // 어느 캐릭터가 받았든 아이템 사본의 수령 내역을 찾습니다.
    PROJECTA_API FRunGoldRewardClaim* FindItemClaim(URunSaveGame& Save, FGuid ItemInstanceId);
    // Decide once every current human voted; a tie is drawn among the leading choices.
    // The end of the stay closes the vote on the votes received so far, if there are any.
    // 현재 인간 참가자가 모두 투표하면 확정하고 동점은 최다 득표 후보 중에서 뽑습니다.
    // 체류 시간이 끝나면 그때까지 받은 표가 있을 때 그 표로 마감합니다.
    PROJECTA_API bool Decide(FRunQuestVoteState& State, TConstArrayView<FRunAccountId> Voters, FRandomStream& Random, bool bTimeUp = false);
    PROJECTA_API bool Validate(const URunSaveGame& Save, FText& OutError);
}
