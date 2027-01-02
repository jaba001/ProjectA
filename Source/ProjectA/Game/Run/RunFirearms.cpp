#include "Game/Run/RunFirearms.h"

#include "Combat/Round/CombatRoundTypes.h"
#include "Misc/PackageName.h"
#include "NativeGameplayTags.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"
#include "Unit/UnitBase.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_FirearmWeapon, "Item.Weapon.Firearm");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_FirearmAttack, "Skill.Attack.Firearm");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ScopeTarget, "Skill.Target.Farthest");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_NeonPistol, "Skill.Active.NeonPistol");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AlloyBurst, "Skill.Active.AlloyBurst");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_NeonSniper, "Skill.Active.NeonSniper");

namespace RunFirearms
{
    namespace
    {
        bool ReadPath(const FString& Package, FSoftObjectPath& Out)
        {
            if (!FPackageName::IsValidLongPackageName(Package)) return false;
            Out = FSoftObjectPath(Package + TEXT(".") + FPackageName::GetShortName(Package));
            return Out.IsValid();
        }

        bool ReadRules(TArray<FRule>& Out)
        {
            FString Csv;
            if (!ProjectACsv::LoadDataCatalog(TEXT("FIREARMS.csv"), Csv)) return false;
            FCsvParser Parser(MoveTemp(Csv));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("아이템 ID"), TEXT("액티브 태그"), TEXT("탄창"), TEXT("재장전(초)"), TEXT("발사 간격(초)"), TEXT("재장전 후 피해 증가(%)"), TEXT("연발 성공 후 피해 증가(%)"),
                TEXT("근접 불이익(m)"), TEXT("근접 피해(%)"), TEXT("탄속(cm/s)"), TEXT("사격 동작"), TEXT("재장전 동작"), TEXT("아이콘"), TEXT("회당 소모")
            };
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (Row.Num() != UE_ARRAY_COUNT(Headers)) return false;
                FRule Rule;
                Rule.ItemId = FName(Row[0]);
                Rule.Action = FGameplayTag::RequestGameplayTag(FName(Row[1]), false);
                if (Rule.ItemId.IsNone() || !Rule.Action.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active")))
                    || Out.ContainsByPredicate([&Rule](const FRule& Entry) { return Entry.ItemId == Rule.ItemId || Entry.Action == Rule.Action; })
                    || !ProjectACsv::ParseUnsignedInt(Row[2], Rule.Capacity) || !FMath::IsWithinInclusive(Rule.Capacity, 1, 100)
                    || !ProjectACsv::ParseDecimalFloat(Row[3], Rule.Reload) || !FMath::IsWithinInclusive(Rule.Reload, 0.1f, 30.f)
                    || !ProjectACsv::ParseDecimalFloat(Row[4], Rule.Interval) || !FMath::IsWithinInclusive(Rule.Interval, 0.f, 1.f)
                    || !ProjectACsv::ParseDecimalFloat(Row[5], Rule.FreshBonus) || !FMath::IsWithinInclusive(Rule.FreshBonus, 0.f, 100.f)
                    || !ProjectACsv::ParseDecimalFloat(Row[6], Rule.BurstBonus) || !FMath::IsWithinInclusive(Rule.BurstBonus, 0.f, 100.f)
                    || !ProjectACsv::ParseDecimalFloat(Row[7], Rule.CloseRange) || !FMath::IsWithinInclusive(Rule.CloseRange, 0.f, 100.f)
                    || !ProjectACsv::ParseDecimalFloat(Row[8], Rule.CloseScale) || !FMath::IsWithinInclusive(Rule.CloseScale, 0.f, 100.f)
                    || !ProjectACsv::ParseDecimalFloat(Row[9], Rule.Speed) || !FMath::IsWithinInclusive(Rule.Speed, 100.f, 10000.f)
                    || !ReadPath(Row[10], Rule.FireAnimation) || !ReadPath(Row[11], Rule.ReloadAnimation)
                    || !ReadPath(Row[12], Rule.Icon)
                    || !ProjectACsv::ParseUnsignedInt(Row[13], Rule.Shots) || !FMath::IsWithinInclusive(Rule.Shots, 1, 5)
                    || Rule.Capacity % Rule.Shots != 0) return false;
                Rule.FreshBonus /= 100.f;
                Rule.BurstBonus /= 100.f;
                Rule.CloseScale /= 100.f;
                Rule.CloseRange *= 100.f;
                Out.Add(MoveTemp(Rule));
            }
            return true;
        }

        const TArray<FRule>& Rules()
        {
            static const TArray<FRule> Data = []()
            {
                TArray<FRule> Loaded;
                if (!ReadRules(Loaded))
                {
                    Loaded.Reset();
                    UE_LOG(LogProjectA, Error, TEXT("총기 탄창·사격 설정이 올바르지 않습니다."));
                }
                return Loaded;
            }();
            return Data;
        }
    }

    FGameplayTag WeaponTag() { return TAG_FirearmWeapon; }
    bool IsFirearm(const FGameplayTagContainer& Tags) { return Tags.HasTag(TAG_FirearmAttack); }
    bool PrefersFarthest(const FGameplayTagContainer& Tags) { return Tags.HasTagExact(TAG_ScopeTarget); }

    const FRule* Find(FName Action)
    {
        return Rules().FindByPredicate([Action](const FRule& Rule) { return Rule.Action.GetTagName() == Action; });
    }

    const FRule* ByItem(FName ItemId)
    {
        return Rules().FindByPredicate([ItemId](const FRule& Rule) { return Rule.ItemId == ItemId; });
    }

    bool Configure(FCombatRoundSkill& Skill)
    {
        const FRule* Rule = Find(Skill.SkillId);
        if (!Rule || !Skill.EffectTags.HasTagExact(Rule->Action)
            || Skill.Variant.ProjectileCount != Rule->Shots
            || (Rule->Shots > 1 && Rule->Interval <= 0.f)
            || Skill.MPCost != 0 || Skill.AmmoCost != 0) return false;
        Skill.CastMontage = nullptr;
        Skill.ProjectileMesh = nullptr;
        Skill.ProjectileSpeed = Rule->Speed;
        Skill.ProjectileLifetime = Skill.HitRange / Rule->Speed;
        Skill.bTargetOnly = !PrefersFarthest(Skill.EffectTags);
        Skill.bHoming = false;
        return true;
    }

    bool FMagazine::Fire(const FRule& Rule, int32 Count, double Now, float TimeScale)
    {
        if (Reloading(Now) || Count != Rule.Shots
            || Count > Rule.Capacity || TimeScale <= 0.f) return false;
        if (Action != Rule.Action.GetTagName())
        {
            Action = Rule.Action.GetTagName();
            Remaining = Rule.Capacity;
        }
        if (Remaining < Count) return false;
        Remaining -= Count;
        Bonus = 0.f;
        if (!Remaining)
        {
            ReloadStart = Now + Rule.Interval * (Count - 1);
            ReloadEnd = ReloadStart + Rule.Reload * TimeScale;
            bAnimating = false;
        }
        return true;
    }

    bool FMagazine::Reloading(double Now)
    {
        if (ReloadEnd <= 0.0) return false;
        if (Now < ReloadEnd) return true;
        if (const FRule* Rule = Find(Action))
        {
            Remaining = Rule->Capacity;
            Bonus += Rule->FreshBonus;
        }
        ReloadEnd = 0.0;
        return false;
    }

    void FMagazine::Settle(const FRule& Rule, int32 Count, const TMap<int32, int32>& Hits)
    {
        if (Rule.BurstBonus <= 0.f || Count < 2) return;
        for (const auto& Hit : Hits)
        {
            if (Hit.Value < Count) continue;
            Bonus = Rule.BurstBonus;
            return;
        }
    }

    float FMagazine::DamageScale(const FRule& Rule, TConstArrayView<FCombatRoundUnitView> Units, int32 Index) const
    {
        const float Scale = Action == Rule.Action.GetTagName() ? 1.f + Bonus : 1.f;
        if (Rule.CloseRange <= 0.f || !Units.IsValidIndex(Index)
            || !IsValid(Units[Index].Unit)) return Scale;
        const FVector Origin = Units[Index].Unit->GetActorLocation();
        for (const auto& Other : Units)
        {
            if (Other.bEnemy != Units[Index].bEnemy && IsValid(Other.Unit)
                && Other.Unit->IsUnitAlive()
                && FVector::DistSquared2D(Origin, Other.Unit->GetActorLocation()) <= FMath::Square(Rule.CloseRange)) return Scale * Rule.CloseScale;
        }
        return Scale;
    }
}
