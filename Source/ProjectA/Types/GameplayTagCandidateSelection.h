#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "GameplayTagCandidateSelection.generated.h"

// Share tag filtering and weighted sampling across content catalogs.
// 콘텐츠 카탈로그가 태그 필터와 가중치 추첨을 공통으로 사용합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FGameplayTagWeightedCandidate
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection")
    FGameplayTagContainer Tags;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "0"))
    float BaseWeight = 1.0f;
};

namespace GameplayTagCandidateSelection
{
    PROJECTA_API bool Select(TConstArrayView<FGameplayTagWeightedCandidate> Candidates, const FGameplayTagQuery& Query, int32 Count, bool bAllowDuplicates, FRandomStream& Random, TArray<int32>& OutIndices);
    // Parses an exact, registered, non-repeating 'A|B|C' tag list into OutTags; empty text yields no tags.
    // 등록된 태그를 정확한 이름으로 중복 없이 'A|B|C' 형식에서 OutTags로 해석하며 빈 문자열은 태그 없음입니다.
    PROJECTA_API bool ParseTagList(const FString& Value, FGameplayTagContainer& OutTags);
    // Builds All(Required) AND None(Excluded); both empty yields an empty query.
    // All(Required) AND None(Excluded) 쿼리를 만들며 둘 다 비면 빈 쿼리입니다.
    PROJECTA_API FGameplayTagQuery MakeRequiredExcludedQuery(const FGameplayTagContainer& Required, const FGameplayTagContainer& Excluded);
    // Builds Any(Choices[0]) AND Any(Choices[1]) AND ...; empty groups do not restrict and all empty yields an empty query.
    // Any(Choices[0]) AND Any(Choices[1]) AND ... 쿼리를 만들며 빈 묶음은 제한하지 않고 모두 비면 빈 쿼리입니다.
    PROJECTA_API FGameplayTagQuery MakeAnyOfEachQuery(TConstArrayView<FGameplayTagContainer> Choices);
}
