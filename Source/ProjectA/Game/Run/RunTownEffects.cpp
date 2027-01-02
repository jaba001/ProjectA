#include "Game/Run/RunTownEffects.h"

#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTypes.h"
#include "NativeGameplayTags.h"
#include "ProjectA.h"
#include "Types/ProjectACsv.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffect, "Town.Effect");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffectClass, "Town.Effect.Class");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffectConstraint, "Town.Effect.Constraint");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffectTeaching, "Town.Effect.Teaching");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffectSoul, "Town.Effect.Soul.Skill");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEffectLesson, "Town.Effect.Lesson");

namespace
{
    constexpr int32 MaximumEffects = 64;
    constexpr int32 MaximumGrowth = 1000000;

    bool ParseTags(const TCHAR* Cell, FGameplayTagContainer& Out)
    {
        TArray<FString> Names;
        FString(Cell).ParseIntoArray(Names, TEXT("|"));
        for (const FString& Name : Names)
        {
            const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Name), false);
            if (!Tag.IsValid()) return false;
            Out.AddTag(Tag);
        }
        return true;
    }

    template <typename T>
    bool ParseName(const TCHAR* Cell, std::initializer_list<TPair<const TCHAR*, T>> Names, T& Out)
    {
        for (const TPair<const TCHAR*, T>& Entry : Names)
        {
            if (FCString::Strcmp(Cell, Entry.Key) != 0) continue;
            Out = Entry.Value;
            return true;
        }
        return false;
    }

    // "Name=0.5" sets a number and "Name=#RRGGBB" sets a color.
    // "이름=0.5"는 숫자를, "이름=#RRGGBB"는 색을 지정합니다.
    bool ParseSkin(const TCHAR* Cell, RunTownEffects::FRule& Rule)
    {
        TArray<FString> Entries;
        FString(Cell).ParseIntoArray(Entries, TEXT("|"));
        for (const FString& Entry : Entries)
        {
            FString Name, Value;
            if (!Entry.Split(TEXT("="), &Name, &Value) || Name.IsEmpty()) return false;
            if (Value.StartsWith(TEXT("#"))) Rule.SkinColors.Add(FName(*Name), FLinearColor(FColor::FromHex(Value)));
            else if (!ProjectACsv::ParseDecimalFloat(*Value, Rule.SkinValues.Add(FName(*Name)))) return false;
        }
        return true;
    }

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
                TEXT("전투 골드 배율"), TEXT("리롤 배율"), TEXT("이자 배율"), TEXT("이자 한도 해제"), TEXT("무작위 대상"), TEXT("같은 스킬 연속 금지"), TEXT("수업 스킬"), TEXT("가르침 충전(초)")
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
                static_assert(UE_ARRAY_COUNT(Values) + 6 == UE_ARRAY_COUNT(Headers));
                bool bValid = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers));
                if (bValid) Rule.Tag = FGameplayTag::RequestGameplayTag(FName(Row[0]), false);
                if (bValid) bValid = ProjectACsv::ParseUnsignedFloat(Row.Last(), Rule.TeachingCooldown);
                if (bValid && *Row[25])
                {
                    if (Rule.TeachingCooldown > 0.f)
                    {
                        Rule.TeachingAsset = FSoftObjectPath(Row[25]);
                        bValid = Rule.TeachingAsset.IsValid();
                    }
                    else
                    {
                        FGameplayTag& Active = Rule.Tag.MatchesTag(TAG_TownEffectTeaching) ? Rule.TeachingActive
                            : Rule.Tag.MatchesTag(TAG_TownEffectSoul) ? Rule.SoulSkill : Rule.LessonSkill;
                        Active = FGameplayTag::RequestGameplayTag(FName(Row[25]), false);
                        bValid = Active.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active")));
                    }
                }
                for (int32 Column = 0; bValid && Column < static_cast<int32>(UE_ARRAY_COUNT(Values)); ++Column) bValid = ProjectACsv::ParseDecimalFloat(Row[Column + 4], *Values[Column]);
                if (!bValid || !Rule.Tag.MatchesTag(TAG_TownEffect)
                    || Rule.Tag.MatchesTag(TAG_TownEffectTeaching) != Rule.IsTeaching()
                    || (Rule.TeachingCooldown > 0.f && Rule.TeachingAsset.IsNull())
                    || Rule.Tag.MatchesTag(TAG_TownEffectSoul) != Rule.SoulSkill.IsValid()
                    || Rule.Tag.MatchesTag(TAG_TownEffectLesson) != Rule.LessonSkill.IsValid()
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
            LoadClasses();
            LoadConstraints();
        }

        void LoadClasses()
        {
            using namespace RunTownEffects;
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(TEXT("TOWN_CLASSES.csv"), Text))
            {
                UE_LOG(LogProjectA, Error, TEXT("마을 전직 표를 읽을 수 없습니다."));
                return;
            }
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("효과 태그"), TEXT("능력치 전환"), TEXT("면역 상태"), TEXT("허용 무기"), TEXT("금지 장비"), TEXT("MP 무료 무기"), TEXT("함께 불가"),
                TEXT("부여 스킬"), TEXT("변신 스킬"), TEXT("외형 방식"), TEXT("외형 메시"), TEXT("변신 메시"), TEXT("숨길 재질"), TEXT("힘"), TEXT("능력치 배율"), TEXT("초당 HP 회복"),
                TEXT("화염 피해 배율"), TEXT("흡혈로만 회복"), TEXT("시작 봉인(초)"), TEXT("근접 직접 피해"), TEXT("방어도"), TEXT("행동 속도"), TEXT("은신(초)"),
                TEXT("기습 배율"), TEXT("스킬 위력 배율"), TEXT("맨손 피해"), TEXT("맨손 구간 증가"), TEXT("변신 HP 비율"), TEXT("변신 힘"), TEXT("변신 민첩"),
                TEXT("외형 우선순위"), TEXT("외형 크기"), TEXT("피부 재질 값")
            };
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("TOWN_CLASSES.csv의 열 이름과 순서 또는 데이터 행을 확인하세요."));
                return;
            }
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                const bool bComplete = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers));
                FRule* Rule = bComplete ? Rules.Find(FGameplayTag::RequestGameplayTag(FName(Row[0]), false)) : nullptr;
                float LeechOnly = 0.f;
                bool bValid = Rule != nullptr;
                if (bValid)
                {
                    float* Values[] =
                    {
                        &Rule->Strength, &Rule->StatScale, &Rule->RegenPerSecond, &Rule->FireScale, &LeechOnly, &Rule->SealSeconds, &Rule->MeleeDealt,
                        &Rule->Armor, &Rule->ActionSpeed, &Rule->StealthSeconds, &Rule->AmbushScale, &Rule->SkillPower, &Rule->FistDamage,
                        &Rule->FistGrowth, &Rule->FormHP, &Rule->FormStrength, &Rule->FormAgility, &Rule->LookPriority, &Rule->LookScale
                    };
                    static_assert(UE_ARRAY_COUNT(Values) + 14 == UE_ARRAY_COUNT(Headers));
                    for (int32 Column = 0; bValid && Column < static_cast<int32>(UE_ARRAY_COUNT(Values)); ++Column) bValid = ProjectACsv::ParseDecimalFloat(Row[Column + 13], *Values[Column]);
                    FGameplayTagContainer Free;
                    bValid = bValid
                        && ParseName<EStatShift>(Row[1], {{TEXT(""), EStatShift::None}, {TEXT("지능→힘"), EStatShift::ToStrength}, {TEXT("힘→지능"), EStatShift::ToIntelligence}}, Rule->Shift)
                        && ParseName<ELook>(Row[9], {{TEXT(""), ELook::None}, {TEXT("전신"), ELook::FullBody}, {TEXT("얼굴 유지"), ELook::KeepFace}, {TEXT("장비 표시"), ELook::KeepGear}, {TEXT("덧붙임"), ELook::Attached}}, Rule->Look)
                        && ParseTags(Row[2], Rule->Immunities)
                        && ParseTags(Row[3], Rule->AllowedWeapons)
                        && ParseTags(Row[4], Rule->BlockedItems)
                        && ParseTags(Row[5], Free) && Free.Num() < 2
                        && ParseTags(Row[6], Rule->Exclusive)
                        && ParseSkin(Row[32], *Rule);
                    if (!Free.IsEmpty()) Rule->FreeWeapon = Free.First();
                    Rule->Skill = FSoftObjectPath(Row[7]);
                    Rule->FormSkill = FSoftObjectPath(Row[8]);
                    TArray<FString> Names;
                    FString(Row[10]).ParseIntoArray(Names, TEXT("|"));
                    for (const FString& Name : Names) Rule->LookMeshes.Add(FSoftObjectPath(Name));
                    FString(Row[12]).ParseIntoArray(Names, TEXT("|"));
                    for (const FString& Name : Names) Rule->HiddenMaterials.Add(FName(*Name));
                    Rule->FormMesh = FSoftObjectPath(Row[11]);
                    Rule->bLeechOnly = LeechOnly != 0.f;
                    bValid = bValid && Rule->StatScale > 0.f && Rule->FireScale >= 0.f
                        && Rule->ActionSpeed > 0.f && Rule->LookScale > 0.f
                        && (Rule->Look == ELook::None) == Rule->LookMeshes.IsEmpty()
                        && (Rule->FormHP > 0.f) == !Rule->FormSkill.IsNull();
                }
                if (!bValid) UE_LOG(LogProjectA, Error, TEXT("TOWN_CLASSES.csv %d행을 확인하세요."), Index + 1);
            }
        }

        void LoadConstraints()
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(TEXT("TOWN_CONSTRAINTS.csv"), Text))
            {
                UE_LOG(LogProjectA, Error, TEXT("마을 제약 표를 읽을 수 없습니다."));
                return;
            }
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("효과 태그"), TEXT("파티에 한 명"), TEXT("함께 행동 속도"), TEXT("남은 기절(초)"), TEXT("남은 직접 피해"), TEXT("시선 집중"),
                TEXT("폭죽 위력"), TEXT("폭죽 반경(m)"), TEXT("연속 시간(초)"), TEXT("연속 위력"), TEXT("연속 반경(m)"), TEXT("모두 기절(초)")
            };
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("TOWN_CONSTRAINTS.csv의 열 이름과 순서 또는 데이터 행을 확인하세요."));
                return;
            }
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                RunTownEffects::FRule* Rule = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers)) ? Rules.Find(FGameplayTag::RequestGameplayTag(FName(Row[0]), false)) : nullptr;
                float OnePerParty = 0.f;
                float Spotlight = 0.f;
                bool bValid = Rule != nullptr;
                if (bValid)
                {
                    float* Values[] =
                    {
                        &OnePerParty, &Rule->BondSpeed, &Rule->GriefStunSeconds, &Rule->GriefDealt, &Spotlight, &Rule->FireworkPower,
                        &Rule->FireworkCm, &Rule->ChainSeconds, &Rule->ChainPower, &Rule->ChainCm, &Rule->FinaleStunSeconds
                    };
                    static_assert(UE_ARRAY_COUNT(Values) + 1 == UE_ARRAY_COUNT(Headers));
                    for (int32 Column = 0; bValid && Column < static_cast<int32>(UE_ARRAY_COUNT(Values)); ++Column) bValid = ProjectACsv::ParseUnsignedFloat(Row[Column + 1], *Values[Column]);
                    Rule->bOnePerParty = OnePerParty != 0.f;
                    Rule->bSpotlight = Spotlight != 0.f;
                    Rule->FireworkCm *= 100.f;
                    Rule->ChainCm *= 100.f;
                }
                if (!bValid) UE_LOG(LogProjectA, Error, TEXT("TOWN_CONSTRAINTS.csv %d행을 확인하세요."), Index + 1);
            }
        }
    };

    int32 ScaleGold(int32 Amount, float Scale)
    {
        return static_cast<int32>(FMath::Min<int64>(MAX_int32, FMath::RoundToInt64(static_cast<double>(Amount) * Scale)));
    }

    const FEffectTable& GetTable()
    {
        static const FEffectTable Table;
        return Table;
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
    return GetTable().Rules.Find(Effect);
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
        if (Rule->Shift != EStatShift::None) Total.Shift = Rule->Shift;
        Total.Immunities.AppendTags(Rule->Immunities);
        Total.AllowedWeapons.AppendTags(Rule->AllowedWeapons);
        Total.BlockedItems.AppendTags(Rule->BlockedItems);
        if (Rule->FreeWeapon.IsValid()) Total.FreeWeapon = Rule->FreeWeapon;
        Total.Exclusive.AppendTags(Rule->Exclusive);
        if (Rule->IsTeaching())
        {
            Total.TeachingActive = Rule->TeachingActive;
            Total.TeachingAsset = Rule->TeachingAsset;
            Total.TeachingCooldown = Rule->TeachingCooldown;
        }
        if (!Rule->Skill.IsNull()) Total.Skill = Rule->Skill;
        Total.Strength += Rule->Strength;
        Total.StatScale *= Rule->StatScale;
        Total.RegenPerSecond += Rule->RegenPerSecond;
        Total.FireScale *= Rule->FireScale;
        Total.bLeechOnly |= Rule->bLeechOnly;
        Total.SealSeconds = FMath::Max(Total.SealSeconds, Rule->SealSeconds);
        Total.MeleeDealt += Rule->MeleeDealt;
        Total.Armor += Rule->Armor;
        Total.ActionSpeed *= Rule->ActionSpeed;
        Total.StealthSeconds = FMath::Max(Total.StealthSeconds, Rule->StealthSeconds);
        Total.AmbushScale *= Rule->AmbushScale;
        Total.SkillPower *= Rule->SkillPower;
        Total.FistDamage += Rule->FistDamage;
        Total.FistGrowth += Rule->FistGrowth;
        if (Rule->FormHP > 0.f)
        {
            Total.FormHP = Rule->FormHP;
            Total.FormSkill = Rule->FormSkill;
            Total.FormMesh = Rule->FormMesh;
            Total.FormStrength += Rule->FormStrength;
            Total.FormAgility += Rule->FormAgility;
        }
        Total.bOnePerParty |= Rule->bOnePerParty;
        Total.BondSpeed += Rule->BondSpeed;
        Total.GriefStunSeconds = FMath::Max(Total.GriefStunSeconds, Rule->GriefStunSeconds);
        Total.GriefDealt += Rule->GriefDealt;
        Total.bSpotlight |= Rule->bSpotlight;
        Total.FireworkPower += Rule->FireworkPower;
        Total.FireworkCm = FMath::Max(Total.FireworkCm, Rule->FireworkCm);
        Total.ChainSeconds = FMath::Max(Total.ChainSeconds, Rule->ChainSeconds);
        Total.ChainPower += Rule->ChainPower;
        Total.ChainCm = FMath::Max(Total.ChainCm, Rule->ChainCm);
        Total.FinaleStunSeconds = FMath::Max(Total.FinaleStunSeconds, Rule->FinaleStunSeconds);
        Total.SkinValues.Append(Rule->SkinValues);
        Total.SkinColors.Append(Rule->SkinColors);
        if (Rule->Look != ELook::None && Rule->Look != ELook::Attached && Rule->LookPriority > Total.LookPriority)
        {
            Total.Look = Rule->Look;
            Total.LookMeshes = Rule->LookMeshes;
            Total.HiddenMaterials = Rule->HiddenMaterials;
            Total.LookPriority = Rule->LookPriority;
            Total.LookScale = Rule->LookScale;
        }
    }
    return Total;
}

void RunTownEffects::ApplyFinalStats(const FGameplayTagContainer& Effects, float& MaxHP, float& Strength, float& Agility, float& Intelligence)
{
    if (Effects.IsEmpty()) return;
    const FRule Total = Combine(Effects);
    if (Total.MaxHPScale != 1.f) MaxHP = FMath::Max(1.f, FMath::RoundToFloat(MaxHP * Total.MaxHPScale));
    // A penalty stops at one but never raises a stat that was already lower.
    // 감소 효과는 1에서 멈추며 원래 더 낮았던 능력치를 올리지는 않습니다.
    if (Total.Agility != 0.f) Agility = FMath::Max(FMath::Min(1.f, Agility), Agility + Total.Agility);
    if (Total.Intelligence != 0.f) Intelligence = FMath::Max(FMath::Min(1.f, Intelligence), Intelligence + Total.Intelligence);
    Strength = FMath::Max(0.f, Strength + Total.Strength);
    if (Total.Shift != EStatShift::None)
    {
        float& From = Total.Shift == EStatShift::ToStrength ? Intelligence : Strength;
        float& To = Total.Shift == EStatShift::ToStrength ? Strength : Intelligence;
        To += From;
        From = 0.f;
    }
    // The scale comes last, so it also covers every change from other towns.
    // 배율은 마지막에 곱해 다른 마을의 증감까지 모두 포함합니다.
    for (float* Stat : {&Strength, &Agility, &Intelligence}) *Stat *= Total.StatScale;
}

bool RunTownEffects::FRule::AllowsItem(const FGameplayTagContainer& ItemTags) const
{
    if (ItemTags.HasAny(BlockedItems)) return false;
    return AllowedWeapons.IsEmpty() || !ItemTags.HasTag(RunItemShopCatalog::GetWeaponTag()) || ItemTags.HasAny(AllowedWeapons);
}

bool RunTownEffects::CanReceive(const FGameplayTagContainer& Effects, FGameplayTag Effect)
{
    if (Effect.MatchesTag(TAG_TownEffectLesson) && Effects.HasTag(TAG_TownEffectLesson)) return false;
    const FRule* Rule = Find(Effect);
    return Rule && !Effects.HasTagExact(Effect) && !Effects.HasAnyExact(Rule->Exclusive) && !Combine(Effects).Exclusive.HasTagExact(Effect);
}

const RunTownEffects::FRule* RunTownEffects::Teaching(const FGameplayTagContainer& Effects)
{
    for (const FGameplayTag& Effect : Effects) if (Effect.MatchesTag(TAG_TownEffectTeaching)) return Find(Effect);
    return nullptr;
}

FGameplayTag RunTownEffects::Soul(const FGameplayTagContainer& Effects)
{
    for (const FGameplayTag& Effect : Effects)
    {
        if (!Effect.MatchesTag(TAG_TownEffectSoul)) continue;
        if (const FRule* Rule = Find(Effect)) return Rule->SoulSkill;
    }
    return {};
}

FGameplayTag RunTownEffects::Lesson(const FGameplayTagContainer& Effects)
{
    for (const FGameplayTag& Effect : Effects)
    {
        if (!Effect.MatchesTag(TAG_TownEffectLesson)) continue;
        if (const FRule* Rule = Find(Effect)) return Rule->LessonSkill;
    }
    return FGameplayTag();
}

bool RunTownEffects::CanRestoreHP(const FRunPartyMember& Member)
{
    return !Combine(Member.TownGrowth.Effects).bLeechOnly;
}

float RunTownEffects::RecoveryLimit(const FRunPartyMember& Member, float MaxHP)
{
    return FMath::Max(1.f, MaxHP - Member.PaidHP);
}

void RunTownEffects::CollectAssets(TArray<FSoftObjectPath>& OutAssets)
{
    for (const auto& Entry : GetTable().Rules)
    {
        const FRule& Rule = Entry.Value;
        for (const FSoftObjectPath& Mesh : Rule.LookMeshes) OutAssets.AddUnique(Mesh);
        for (const FSoftObjectPath& Path : {Rule.Skill, Rule.FormSkill, Rule.FormMesh, Rule.TeachingAsset}) if (!Path.IsNull()) OutAssets.AddUnique(Path);
    }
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

int32 RunTownEffects::RerollPrice(const FRunPartyMember* Member, int32 Price, bool bItemShop)
{
    if (bItemShop && Member
        && Member->bFreeTownReroll && Price > 0) return 0;
    return Member ? ScaleGold(Price, Combine(Member->TownGrowth.Effects).RerollScale) : Price;
}

bool RunTownEffects::ValidateTags(const FGameplayTagContainer& Effects)
{
    if (Effects.Num() > MaximumEffects) return false;
    bool bLearned = false;
    bool bTeaching = false;
    bool bSoul = false;
    for (const FGameplayTag& Effect : Effects)
    {
        if (!Effect.MatchesTag(TAG_TownEffect)) return false;
        if (const FRule* Rule = Find(Effect); Rule && Effects.HasAnyExact(Rule->Exclusive)) return false;
        if (Effect.MatchesTag(TAG_TownEffectSoul))
        {
            if (bSoul || !Find(Effect)) return false;
            bSoul = true;
        }
        if (Effect.MatchesTag(TAG_TownEffectTeaching))
        {
            if (bTeaching || !Find(Effect)) return false;
            bTeaching = true;
        }
        if (!Effect.MatchesTag(TAG_TownEffectLesson)) continue;
        if (bLearned || !Find(Effect)) return false;
        bLearned = true;
    }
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
        && FMath::IsWithinInclusive(Growth.Zone, 0, MaximumGrowth)
        && FMath::IsWithinInclusive(Growth.Bond, 0, MaximumGrowth)
        && ValidateTags(Growth.Effects);
}

FText RunTownEffects::DescribeTransformations(const FGameplayTagContainer& Effects)
{
    const auto Names = [&Effects](FGameplayTag Kind)
    {
        TArray<FText> Found;
        for (const FGameplayTag& Effect : Effects)
        {
            const FRule* Rule = Effect.MatchesTag(Kind) ? Find(Effect) : nullptr;
            if (Rule) Found.Add(Rule->Name);
        }
        return FText::Join(FText::FromString(TEXT(" · ")), Found);
    };
    // Class changes come first; constraints beside them carry their own label.
    // 전직을 먼저 적고 함께 가진 제약은 이름을 붙여 구분합니다.
    const FText Shadow = Names(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Shadow")));
    const FText ClassName = Names(TAG_TownEffectClass);
    const FText Classes = Shadow.IsEmpty() ? ClassName : ClassName.IsEmpty() ? Shadow : FText::Format(FText::FromString(TEXT("{0} · {1}")), ClassName, Shadow);
    const FText Constraints = Names(TAG_TownEffectConstraint);
    if (Classes.IsEmpty()) return Constraints;
    return Constraints.IsEmpty() ? Classes : FText::Format(FText::FromString(TEXT("{0}  |  제약 {1}")), Classes, Constraints);
}
