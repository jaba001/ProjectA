#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

// Fixed helmet AI lines: target filters narrow candidates, one sort picks among them, and skill, move and party lines adjust behavior.
// 고정 투구 AI 줄: 대상 조건이 후보를 거르고 정렬 하나가 그중에서 고르며, 스킬·이동·파티 줄이 행동을 조정합니다.
namespace RunItemAiRules
{
    // A helmet carries at most this many AI lines.
    // 투구 하나에 붙는 AI 줄의 최대 개수입니다.
    constexpr int32 MaximumLines = 2;

    // Parses ';'-separated AI line tags in authored order, rejecting unknown tags, duplicates and lines that exceed their group limit.
    // ';'로 구분한 AI 줄 태그를 작성 순서대로 읽으며, 알 수 없는 태그·중복·그룹 한도를 넘는 줄을 거절합니다.
    PROJECTA_API bool Parse(const FString& Text, TArray<FGameplayTag>& OutRules, FString& OutError);
}
