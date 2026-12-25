#pragma once

#include "CoreMinimal.h"
#include "RunSkillPriority.generated.h"

struct FCombatRoundSkill;
struct FRunEquipmentVisual;
struct FRunPartyMember;

UENUM()
enum class ERunSkillMode : uint8
{
    Auto,
    Priority,
    Cycle
};

USTRUCT()
struct PROJECTA_API FRunSkillCommand
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    int32 ExpectedRevision = INDEX_NONE;

    UPROPERTY()
    ERunSkillMode Mode = ERunSkillMode::Auto;

    UPROPERTY()
    FName Source;

    UPROPERTY()
    FName Destination;
};

USTRUCT()
struct PROJECTA_API FRunSkillPriority
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    ERunSkillMode Mode = ERunSkillMode::Auto;

    // Unequipped skills keep their positions, but only current legal actions can be selected.
    // 장착을 해제해도 순위는 유지하며 현재 사용할 수 있는 행동만 선택합니다.
    UPROPERTY(SaveGame)
    TArray<FName> Order;

    bool operator==(const FRunSkillPriority& Other) const = default;
    bool IsValid() const;
    TArray<FName> Arrange(const TArray<FName>& Active) const;
    bool Apply(const FRunSkillCommand& Command, const TArray<FName>& Active);
};

namespace RunSkillPriority
{
    PROJECTA_API bool Collect(const FRunPartyMember& Member, const TArray<FRunEquipmentVisual>& Equipment, TArray<FCombatRoundSkill>& Actions, TMap<FName, FSoftObjectPath>& Assets, FText& Error);
    PROJECTA_API bool Apply(FRunPartyMember& Member, const FRunSkillCommand& Command, FText& Error);
}
