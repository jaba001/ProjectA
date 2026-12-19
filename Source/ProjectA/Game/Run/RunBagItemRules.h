#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunBagItemTypes.h"

class URunSaveGame;

namespace RunBagItemRules
{
    // Apply only to a private save candidate. The subsystem publishes notices after the complete transaction commits.
    // 저장 후보에만 적용하고 전체 거래가 저장된 뒤 서브시스템에서 알림을 공개합니다.
    bool Apply(URunSaveGame& Save, const FRunBagItemCommand& Command, TConstArrayView<FGuid> HumanCharacters, TArray<FRunBagItemNotice>& Notices, FText& OutError);
}
