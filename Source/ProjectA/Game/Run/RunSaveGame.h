#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Game/Rating/PlayerRatingProfile.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunSkillShopTypes.h"
#include "Game/Run/RunWeaponSkillTypes.h"
#include "Game/Run/RunGoldRewardTypes.h"
#include "Game/Run/RunPersonalTypes.h"
#include "Game/Run/RunParticipationTypes.h"
#include "Game/Run/TargetRunTypes.h"
#include "Game/Run/RunChoiceLogTypes.h"
#include "Combat/Checkpoint/CombatCheckpointTypes.h"
#include "Types/CombatResult.h"
#include "RunSaveGame.generated.h"

UCLASS()
class PROJECTA_API URunSaveGame : public USaveGame
{
    GENERATED_BODY()

public:
    UPROPERTY()
    int32 Version = 2;
    UPROPERTY()
    FRunIdentityData Identity;
    UPROPERTY()
    FRunParticipationData Participation;
    UPROPERTY()
    TArray<FRunPartyMember> Party;
    UPROPERTY()
    TArray<FRunNodeDefinition> Nodes;
    UPROPERTY()
    TArray<FName> CompletedNodes;
    UPROPERTY()
    FName CurrentNode;
    UPROPERTY()
    FName CurrentEncounter;
    UPROPERTY()
    ERunPhase Phase = ERunPhase::None;
    UPROPERTY()
    ECombatResult Result = ECombatResult::None;
    UPROPERTY()
    FCombatReport CombatReport;
    UPROPERTY()
    FSoftObjectPath Catalog;
    UPROPERTY()
    FCombatCheckpointData CombatCheckpoint;
    UPROPERTY()
    FRunEncounterProgress EncounterProgress;
    UPROPERTY()
    FRunSkillShopState SkillShopState;
    UPROPERTY()
    FRunItemShopState ItemShopState;
    // Default to the original acquisition policy when loading an existing Run.
    // 기존 Run을 불러올 때 기본값은 원래 획득 정책을 유지합니다.
    UPROPERTY()
    int32 WeaponSkillAcquisitionVersion = 0;
    UPROPERTY()
    FRunWeaponSkillRulesState WeaponSkillRules;
    UPROPERTY()
    FRunGoldRewardState GoldRewardState;
    UPROPERTY()
    FRunTargetState TargetRun;
    UPROPERTY(SaveGame)
    FRunChoiceLog ChoiceLog;
    // Negative until the clock of the current town starts.
    // 현재 마을의 시계가 시작되기 전에는 음수입니다.
    UPROPERTY(SaveGame)
    float TownSecondsLeft = -1.f;
    // One entry per created character in co-op; a single-player Run keeps only the shop stock of its AI companions here.
    // 협동은 생성한 캐릭터마다 하나씩 두며, 싱글은 AI 동료의 상점 진열만 여기에 보관합니다.
    UPROPERTY(SaveGame)
    TArray<FRunPersonalState> PersonalStates;
    UPROPERTY(SaveGame)
    FRunQuestVoteState QuestVote;
    // Written with the result that decides the Run and emptied once the rating profile holds it.
    // Run의 결과가 정해지는 저장에 함께 쓰고 평점 프로필에 반영되면 비웁니다.
    UPROPERTY(SaveGame)
    FRunRatingSettlement PendingRating;
};
