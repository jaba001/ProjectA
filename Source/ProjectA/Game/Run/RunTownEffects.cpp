#include "Game/Run/RunTownEffects.h"

#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTypes.h"
#include "NativeGameplayTags.h"
#include "ProjectA.h"
#include "Types/ProjectACsv.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffect, "Town.Effect");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffectClass, "Town.Effect.Class");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffectConstraint, "Town.Effect.Constraint");

namespace
{
    constexpr int32 MaximumEffects = 64;
    constexpr int32 MaximumGrowth = 1000000;

    struct FEffectTable
    {
        TMap<FGameplayTag, RunTownEffects::FRule> Rules;

        FEffectTable()
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(TEXT("TOWN_EFFECTS.csv"), Text))
            {
                UE_LOG(LogProjectA, Error, TEXT("마을 효과 표를 읽을 수 없습니다."));
                return;
            }
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("효과 태그"), TEXT("이름"), TEXT("축복"), TEXT("대가"), TEXT("최대 HP 배율"), TEXT("민첩"), TEXT("지능"), TEXT("크기 배율"),
                TEXT("주는 직접 피해"), TEXT("받는 피해"), TEXT("치명타 확률"), TEXT("흡혈"), TEXT("초당 HP 감소"), TEXT("충전 시간 배율"),
                TEXT("이동 속도"), TEXT("시작 이동 속도"), TEXT("시작 시간(초)"), TEXT("먼 적 직접 피해"), TEXT("먼 적 거리(m)"),
                TEXT("전투 골드 배율"), TEXT("리롤 배율"), TEXT("이자 배율"), TEXT("이자 한도 해제"), TEXT("무작위 대상"), TEXT("같은 스킬 연속 금지")
            };
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("TOWN_EFFECTS.csv의 열 이름과 순서 또는 데이터 행을 확인하세요."));
                return;
            }
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                RunTownEffects::FRule Rule;
                float Uncapped = 0.f;
                float Random = 0.f;
                float NoRepeat = 0.f;
                float* Values[] =
                {
                    &Rule.MaxHPScale, &Rule.Agility, &Rule.Intelligence, &Rule.SizeScale, &Rule.Dealt, &Rule.Taken, &Rule.CriticalChance,
                    &Rule.Leech, &Rule.DrainPerSecond, &Rule.ChargeScale, &Rule.MoveSpeed, &Rule.OpeningSpeed, &Rule.OpeningSeconds, &Rule.FarDamage,
                    &Rule.FarCm, &Rule.RewardGoldScale, &Rule.RerollScale, &Rule.InterestScale, &Uncapped, &Random, &NoRepeat
                };
                static_assert(UE_ARRAY_COUNT(Values) + 4 == UE_ARRAY_COUNT(Headers));
                bool bValid = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers));
                if (bValid) Rule.Tag = FGameplayTag::RequestGameplayTag(FName(Row[0]), false);
                for (int32 Column = 0; bValid && Column < static_cast<int32>(UE_ARRAY_COUNT(Values)); ++Column) bValid = ProjectACsv::ParseDecimalFloat(Row[Column + 4], *Values[Column]);
                if (!bValid || !Rule.Tag.MatchesTag(TAG_TownEffect)
                    || Rules.Contains(Rule.Tag)
                    || Rule.MaxHPScale <= 0.f || Rule.SizeScale <= 0.f || Rule.ChargeScale <= 0.f
                    || Rule.RewardGoldScale < 1.f || Rule.RerollScale < 1.f || Rule.InterestScale < 1.f)
                {
                    UE_LOG(LogProjectA, Error, TEXT("TOWN_EFFECTS.csv %d행을 확인하세요."), Index + 1);
                    continue;
                }
                Rule.Name = FText::FromString(Row[1]);
                Rule.Blessing = FText::FromString(Row[2]);
                Rule.Curse = FText::FromString(Row[3]);
                Rule.FarCm *= 100.f;
                Rule.bUncappedInterest = Uncapped != 0.f;
                Rule.bRandomTarget = Random != 0.f;
                Rule.bNoRepeat = NoRepeat != 0.f;
                Rules.Add(Rule.Tag, MoveTemp(Rule));
            }
        }
    };

    int32 ScaleGold(int32 Amount, float Scale)
    {
        return static_cast<int32>(FMath::Min<int64>(MAX_int32, FMath::RoundToInt64(static_cast<double>(Amount) * Scale)));
    }
}

FGameplayTag RunTownEffects::GetEffectTag()
{
    return TAG_TownEffect;
}

FGameplayTag RunTownEffects::GetConstraintTag()
{
    return TAG_TownEffectConstraint;
}

const RunTownEffects::FRule* RunTownEffects::Find(FGameplayTag Effect)
{
    static const FEffectTable Table;
    return Table.Rules.Find(Effect);
}

RunTownEffects::FRule RunTownEffects::Combine(const FGameplayTagContainer& Effects)
{
    FRule Total;
    for (const FGameplayTag& Effect : Effects)
    {
        const FRule* Rule = Find(Effect);
        if (!Rule)
        {
            UE_LOG(LogProjectA, Warning, TEXT("마을 효과의 수치를 찾을 수 없습니다. %s"), *Effect.ToString());
            continue;
        }
        Total.MaxHPScale *= Rule->MaxHPScale;
        Total.Agility += Rule->Agility;
        Total.Intelligence += Rule->Intelligence;
        Total.SizeScale *= Rule->SizeScale;
        Total.Dealt += Rule->Dealt;
        Total.Taken += Rule->Taken;
        Total.CriticalChance += Rule->CriticalChance;
        Total.Leech += Rule->Leech;
        Total.DrainPerSecond += Rule->DrainPerSecond;
        Total.ChargeScale *= Rule->ChargeScale;
        Total.MoveSpeed += Rule->MoveSpeed;
        Total.OpeningSpeed += Rule->OpeningSpeed;
        Total.OpeningSeconds = FMath::Max(Total.OpeningSeconds, Rule->OpeningSeconds);
        Total.FarDamage += Rule->FarDamage;
        Total.FarCm = FMath::Max(Total.FarCm, Rule->FarCm);
        Total.RewardGoldScale *= Rule->RewardGoldScale;
        Total.RerollScale *= Rule->RerollScale;
        Total.InterestScale *= Rule->InterestScale;
        Total.bUncappedInterest |= Rule->bUncappedInterest;
        Total.bRandomTarget |= Rule->bRandomTarget;
        Total.bNoRepeat |= Rule->bNoRepeat;
    }
    return Total;
}

void RunTownEffects::ApplyFinalStats(const FGameplayTagContainer& Effects, float& MaxHP, float& Agility, float& Intelligence)
{
    if (Effects.IsEmpty()) return;
    const FRule Total = Combine(Effects);
    if (Total.MaxHPScale != 1.f) MaxHP = FMath::Max(1.f, FMath::RoundToFloat(MaxHP * Total.MaxHPScale));
    // A penalty stops at one but never raises a stat that was already lower.
    // 감소 효과는 1에서 멈추며 원래 더 낮았던 능력치를 올리지는 않습니다.
    if (Total.Agility != 0.f) Agility = FMath::Max(FMath::Min(1.f, Agility), Agility + Total.Agility);
    if (Total.Intelligence != 0.f) Intelligence = FMath::Max(FMath::Min(1.f, Intelligence), Intelligence + Total.Intelligence);
}

int32 RunTownEffects::GoldInterest(const FRunPartyMember& Member)
{
    const FRule Total = Combine(Member.TownGrowth.Effects);
    if (Total.InterestScale == 1.f && !Total.bUncappedInterest) return RunTownServices::GoldInterest(Member.Gold);
    if (Member.Gold <= 0) return 0;
    const int32 Steps = Member.Gold / RunTownServices::GoldPerInterest;
    const int32 Interest = ScaleGold(Total.bUncappedInterest ? Steps : FMath::Min(Steps, RunTownServices::MaxInterest), Total.InterestScale);
    return FMath::Min(Interest, MAX_int32 - Member.Gold);
}

int32 RunTownEffects::RewardGold(const FRunPartyMember* Member, int32 Amount)
{
    return Member ? ScaleGold(Amount, Combine(Member->TownGrowth.Effects).RewardGoldScale) : Amount;
}

int32 RunTownEffects::RerollPrice(const FRunPartyMember* Member, int32 Price)
{
    return Member ? ScaleGold(Price, Combine(Member->TownGrowth.Effects).RerollScale) : Price;
}

bool RunTownEffects::ValidateTags(const FGameplayTagContainer& Effects)
{
    if (Effects.Num() > MaximumEffects) return false;
    for (const FGameplayTag& Effect : Effects) if (!Effect.MatchesTag(TAG_TownEffect)) return false;
    return true;
}

bool RunTownEffects::Validate(const FRunTownGrowth& Growth)
{
    const auto InRange = [](int32 Value) { return FMath::IsWithinInclusive(Value, -MaximumGrowth, MaximumGrowth); };
    return InRange(Growth.Strength)
        && InRange(Growth.Agility)
        && InRange(Growth.Intelligence)
        && InRange(Growth.MaxHP)
        && FMath::IsWithinInclusive(Growth.OpeningPoison, 0, MaximumGrowth)
        && ValidateTags(Growth.Effects);
}

FText RunTownEffects::DescribeTransformations(const FGameplayTagContainer& Effects)
{
    TArray<FText> Names;
    // Class changes come first, then constraints.
    // 전직을 먼저 적고 제약을 뒤에 적습니다.
    for (const FGameplayTag& Kind : {FGameplayTag(TAG_TownEffectClass), FGameplayTag(TAG_TownEffectConstraint)})
    {
        for (const FGameplayTag& Effect : Effects)
        {
            const FRule* Rule = Effect.MatchesTag(Kind) ? Find(Effect) : nullptr;
            if (Rule) Names.Add(Rule->Name);
        }
    }
    return FText::Join(FText::FromString(TEXT(" · ")), Names);
}
