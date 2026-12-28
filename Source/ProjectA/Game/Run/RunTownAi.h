#pragma once

#include "CoreMinimal.h"

struct FRunPartyMember;

namespace RunTownEncounters
{
    struct FEncounter;
    struct FOption;
}

// How AI companions weigh a town visit, read from TOWN_AI_RULES.csv.
// AI 동료가 마을에서 판단하는 기준을 TOWN_AI_RULES.csv에서 읽습니다.
namespace RunTownAi
{
    struct FRules
    {
        // Shares of the maximum to reach before the next battle.
        // 다음 전투 전에 채울 최대치 대비 비율입니다.
        float HPGoal = 0.f;
        float MPGoal = 0.f;
        // HP share that must remain after the worst poison of a draw.
        // 뽑기에서 가장 심한 중독을 받은 뒤에도 남아야 하는 HP 비율입니다.
        float PoisonReserve = 0.f;

        // Value of one point, or of a full 100% for ratios.
        // 수치 1점의 가치이며 비율은 100%의 가치입니다.
        float MainStat = 0.f;
        float Agility = 0.f;
        float MaxHP = 0.f;
        float PoisonDamage = 0.f;
        float Healing = 0.f;
        float Gold = 0.f;
        float Equipment = 0.f;
        float Dealt = 0.f;
        float Critical = 0.f;
        float Leech = 0.f;
        float Charge = 0.f;
        float MoveSpeed = 0.f;
        float OpeningSpeed = 0.f;
        float RewardGold = 0.f;
        float Interest = 0.f;
    };

    // Null when the table cannot be read, so companions stay idle instead of acting on made-up numbers.
    // 표를 읽지 못하면 null이며 임의의 수치로 행동하지 않고 동료가 행동을 쉽니다.
    PROJECTA_API const FRules* GetRules();

    // Value of one option for this character's own build; zero or less means it is not worth taking.
    // 이 캐릭터의 빌드에서 선택지가 갖는 가치이며 0 이하면 받지 않습니다.
    PROJECTA_API float ScoreOption(const FRules& Rules, const FRunPartyMember& Member, const RunTownEncounters::FOption& Option, int32 SkillCount, bool bCoop);
}
