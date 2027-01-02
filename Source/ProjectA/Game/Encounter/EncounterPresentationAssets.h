#pragma once

#include "CoreMinimal.h"

class URunStateSubsystem;
struct FGameplayTagContainer;

namespace EncounterPresentationAssets
{
    void BeginArenaTransition();
    void Collect(const URunStateSubsystem& Run, TArray<FSoftObjectPath>& Paths);
    void Equipment(const FGameplayTagContainer& Tags, TArray<FSoftObjectPath>& Paths);
}
