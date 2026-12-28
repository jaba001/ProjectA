#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunBagItemTypes.h"

class URunSaveGame;
struct FRunEncounterProgress;
struct FRunItemDefinition;
struct FRunItemShopState;
struct FRunPartyMember;

namespace RunBagItemRules
{
    // Apply only to a private save candidate. The subsystem publishes notices after the complete transaction commits.
    // 저장 후보에만 적용하고 전체 거래가 저장된 뒤 서브시스템에서 알림을 공개합니다.
    // Quality order from white to orange.
    // 흰색부터 주황색까지의 등급 순서입니다.
    int32 GetGrade(const FRunItemDefinition& Item);
    // True when the equipped weapon hits harder with magic than with physical damage.
    // 장착한 무기의 마법 피해가 일반 피해보다 크면 참입니다.
    bool UsesMagic(const FRunPartyMember& Member);
    // Equip an item the member does not own yet when it improves the build without losing a usable skill.
    // 아직 갖지 않은 장비가 쓸 수 있는 스킬을 잃지 않고 빌드를 개선할 때만 장착한 결과를 돌려줍니다.
    bool FindUpgrade(const FRunPartyMember& Member, const FRunItemDefinition& Gift, FRunPartyMember& Result);
    // Another build could still want this item's skills, passives or tactics.
    // 스킬·지속 효과·전술이 달라 다른 빌드에서 쓸 수 있는 장비입니다.
    bool HasAlternateUse(const FRunItemDefinition& Item, const FRunItemDefinition& Upgrade);
    // Sell an unequipped item in the given shop visit and close its reward claim.
    // 장착하지 않은 장비를 이용 중인 상점에 팔고 보상 수령 내역에도 기록합니다.
    bool SellSpare(URunSaveGame& Save, FRunPartyMember& Owner, int32 Index, FRunItemShopState& Shop, const FRunEncounterProgress& Encounter);
    bool Apply(URunSaveGame& Save, const FRunBagItemCommand& Command, TConstArrayView<FGuid> HumanCharacters, TArray<FRunBagItemNotice>& Notices, FText& OutError);
}
