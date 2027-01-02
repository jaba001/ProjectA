#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

struct FCombatRoundSkill;
struct FCombatRoundUnitView;

namespace RunFirearms
{
    struct FRule
    {
        FName ItemId;
        FGameplayTag Action;
        int32 Capacity = 0;
        int32 Shots = 0;
        float Reload = 0.f;
        float Interval = 0.f;
        float FreshBonus = 0.f;
        float BurstBonus = 0.f;
        float CloseRange = 0.f;
        float CloseScale = 1.f;
        float Speed = 0.f;
        FSoftObjectPath FireAnimation;
        FSoftObjectPath ReloadAnimation;
        FSoftObjectPath Icon;
    };

    // Ammunition belongs to the active combat only. No quiver or persistent ammo is consumed.
    // 탄창은 현재 전투에서만 사용하며 화살통과 저장 탄약은 소모하지 않습니다.
    struct FMagazine
    {
        FName Action;
        int32 Remaining = 0;
        float Bonus = 0.f;
        double ReloadStart = 0.0;
        double ReloadEnd = 0.0;
        bool bAnimating = false;

        bool Fire(const FRule& Rule, int32 Count, double Now, float TimeScale);
        bool Reloading(double Now);
        void Settle(const FRule& Rule, int32 Count, const TMap<int32, int32>& Hits);
        float DamageScale(const FRule& Rule, TConstArrayView<FCombatRoundUnitView> Units, int32 Index) const;
    };

    FGameplayTag WeaponTag();
    bool IsFirearm(const FGameplayTagContainer& Tags);
    bool PrefersFarthest(const FGameplayTagContainer& Tags);
    const FRule* Find(FName Action);
    const FRule* ByItem(FName ItemId);
    bool Configure(FCombatRoundSkill& Skill);
}
