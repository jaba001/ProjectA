#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Audio/CombatAudio.h"
#include "ProjectA.h"
#include "Combat/Round/CombatReport.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "GameplayTagContainer.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunTownEffects.h"
#include "Unit/UnitBase.h"

bool UCombatEffectLibrary::ApplyDamageToUnit(AUnitBase* SourceUnit, AUnitBase* TargetUnit, TSubclassOf<UGameplayEffect> DamageEffectClass, float DamageAmount)
{
    return ApplyTaggedEffectToUnit(SourceUnit, TargetUnit, DamageEffectClass, DamageAmount, FGameplayTagContainer());
}

bool UCombatEffectLibrary::ApplyTaggedEffectToUnit(AUnitBase* SourceUnit, AUnitBase* TargetUnit, TSubclassOf<UGameplayEffect> EffectClass, float Power,
    const FGameplayTagContainer& AssetTags, const FText& Action, bool bUnattributed, const FCombatReportSource& Report, FGameplayTag WeaponSlot)
{
    if (!IsValid(SourceUnit) || !IsValid(TargetUnit) || !SourceUnit->HasAuthority() || !TargetUnit->HasAuthority() || SourceUnit->GetWorld() != TargetUnit->GetWorld() || !FMath::IsFinite(Power) || Power < 0.0f)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CombatEffectLibrary] ApplyTaggedEffectToUnit Failed | Invalid Source or Target"));
        return false;
    }

    if (!TargetUnit->IsUnitAlive())
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CombatEffectLibrary] ApplyTaggedEffectToUnit Failed | Target Dead | Target=%s"), *GetNameSafe(TargetUnit));
        return false;
    }

    UAbilitySystemComponent* SourceASC = SourceUnit->GetAbilitySystemComponent();
    UAbilitySystemComponent* TargetASC = TargetUnit->GetAbilitySystemComponent();

    if (!SourceASC || !TargetASC)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CombatEffectLibrary] ApplyTaggedEffectToUnit Failed | Invalid ASC | Source=%s | Target=%s"), *GetNameSafe(SourceUnit), *GetNameSafe(TargetUnit));
        return false;
    }

    if (!EffectClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CombatEffectLibrary] ApplyTaggedEffectToUnit Failed | EffectClass is null"));
        return false;
    }

    FGameplayEffectContextHandle EffectContext = SourceASC->MakeEffectContext();
    EffectContext.AddSourceObject(SourceUnit);

    FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(EffectClass, 1.0f, EffectContext);

    if (!SpecHandle.IsValid())
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CombatEffectLibrary] ApplyTaggedEffectToUnit Failed | Invalid SpecHandle"));
        return false;
    }

    SpecHandle.Data->AppendDynamicAssetTags(AssetTags);
    FGameplayTagContainer EffectTags;
    SpecHandle.Data->GetAllAssetTags(EffectTags);
    const bool bHeal = EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal);
    const bool bShield = EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield);
    const bool bDamage = EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage);
    if ((bHeal && bShield) || (bDamage && (bHeal || bShield)))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CombatEffectLibrary] ApplyTaggedEffectToUnit Failed | Contradictory Heal/Shield/Damage Tags | Source=%s | Target=%s"), *GetNameSafe(SourceUnit), *GetNameSafe(TargetUnit));
        return false;
    }
    if ((bHeal || bShield) && (!TargetUnit->GetAttributeSet() || TargetUnit->GetAttributeSet()->GetHP() <= 0.0f))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CombatEffectLibrary] ApplyTaggedEffectToUnit Failed | Support Target Has No HP | Target=%s"), *GetNameSafe(TargetUnit));
        return false;
    }

    // Vampires accept only leeched HP; other healing is refused silently because it is a rule, not an error.
    // 뱀파이어는 흡혈로 얻은 HP만 받으며, 다른 회복의 거절은 오류가 아닌 규칙이므로 경고하지 않습니다.
    if (bHeal && !EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal_Leech)
        && !TargetUnit->GetTownEffects().IsEmpty()
        && RunTownEffects::Combine(TargetUnit->GetTownEffects()).bLeechOnly) return false;

    // Damage retains its negative contract; positive support power follows authored effect tags.
    // 피해의 음수 계약을 유지하고 양수 지원 강도는 제작된 효과 태그를 따릅니다.
    SpecHandle.Data->SetSetByCallerMagnitude(ProjectACombatTags::Data_Damage, -Power);
    SpecHandle.Data->SetSetByCallerMagnitude(ProjectACombatTags::Data_Heal, bHeal ? Power : 0.0f);
    SpecHandle.Data->SetSetByCallerMagnitude(ProjectACombatTags::Data_Shield, bShield ? Power : 0.0f);

    const UAS_Unit* Attributes = TargetUnit->GetAttributeSet();
    const bool bRecord = Attributes
        && (Attributes->OnCombatEffectResolved.IsBound() || !Report.Id.IsNone());
    const bool bObserveHealing = bHeal
        && Attributes
        && Attributes->OnHealingResolved.IsBound();
    const float BeforeHP = bRecord || bObserveHealing ? Attributes->GetHP() : 0.f;
    const bool bObserveShield = bShield && Attributes
        && Attributes->OnShieldGranted.IsBound();
    const float BeforeShield = bRecord || bObserveShield ? Attributes->GetShield() : 0.f;
    const FActiveGameplayEffectHandle AppliedHandle = SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);

    // Instant effects have no active handle; the application result still records rejection by GAS filters.
    // 즉시 효과에는 활성 핸들이 없지만 적용 결과에는 GAS 조건에 의한 거절 여부가 기록됩니다.
    if (!AppliedHandle.WasSuccessfullyApplied())
    {
        UE_LOG(LogProjectA, Warning, TEXT("[CombatEffectLibrary] ApplyTaggedEffectToUnit Failed | Apply Result Invalid | Source=%s | Target=%s"), *GetNameSafe(SourceUnit), *GetNameSafe(TargetUnit));
        return false;
    }

    const float Healed = bObserveHealing ? FMath::Max(0.f, Attributes->GetHP() - BeforeHP) : 0.f;
    // Observe the committed GAS delta, including absorption and clamping. A nested guard grant records its own gain.
    // 보호막 흡수와 체력 제한을 반영한 GAS 확정 변화만 기록합니다. 생존 효과가 부여한 보호막은 해당 효과가 따로 기록합니다.
    if (bRecord)
    {
        FCombatReportEvent Event;
        const ECombatReportKind Kind = bHeal ? ECombatReportKind::Heal : bShield ? ECombatReportKind::Shield : ECombatReportKind::Damage;
        if (bHeal) Event.Amount = Attributes->GetHP() - BeforeHP;
        else if (bShield) Event.Amount = Attributes->GetShield() - BeforeShield;
        else
        {
            Event.Amount = FMath::Max(0.f, BeforeHP - Attributes->GetHP());
            Event.Absorbed = FMath::Max(0.f, BeforeShield - Attributes->GetShield());
            Event.bKill = BeforeHP > 0.f && Attributes->GetHP() <= 0.f;
        }
        // Sudden-death exhaustion is environment damage whoever applied it, and a basic action is the unit's basic attack.
        // 서든데스 탈진은 누가 적용하든 환경 피해이며 기본기는 유닛의 기본 공격입니다.
        FCombatReportSource Origin = Report;
        if (EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage_Exhaustion)) Origin.Origin = ECombatReportOrigin::Environment;
        else if (Origin.Origin == ECombatReportOrigin::Skill && IsBasicAction(EffectTags)) Origin.Origin = ECombatReportOrigin::BasicAttack;
        // Credited units travel in Origin and take the record without becoming the GAS instigator, so combat results stay the same.
        // 귀속 유닛은 Origin에 실려 가며 GAS 원인자가 되지 않고 기록만 가져가므로 전투 결과는 그대로입니다.
        const int32 SourceId = bUnattributed ? INDEX_NONE : SourceUnit->UnitIndex;
        CombatAudio::Resolved(SourceUnit, TargetUnit, EffectTags, WeaponSlot, Origin, Kind, Event);
        Attributes->OnCombatEffectResolved.ExecuteIfBound(SourceId, Action, Kind, Event, Origin);
    }
    if (bObserveShield && Attributes->GetShield() > BeforeShield) Attributes->OnShieldGranted.ExecuteIfBound(SourceUnit->UnitIndex, Attributes->GetShield() - BeforeShield);
    if (bObserveHealing)
    {
        const FName SkillId = Report.Origin == ECombatReportOrigin::Skill ? Report.Id : NAME_None;
        Attributes->OnHealingResolved.ExecuteIfBound(SourceUnit->UnitIndex, SkillId, Healed, FMath::Max(0.f, Power - Healed));
    }
    return true;
}

bool UCombatEffectLibrary::IsBasicAction(const FGameplayTagContainer& SkillTags)
{
    return SkillTags.HasTag(ProjectACombatTags::Skill_AI_Fallback) || SkillTags.HasTag(ProjectACombatTags::Skill_Repeatable);
}

bool UCombatEffectLibrary::ClearRoundShield(AUnitBase* Unit)
{
    if (!IsValid(Unit) || !Unit->HasAuthority() || !Unit->GetAttributeSet()) return false;
    UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
    if (!ASC) return false;
    ASC->SetNumericAttributeBase(UAS_Unit::GetShieldAttribute(), 0.0f);
    Unit->ForceNetUpdate();
    return true;
}
