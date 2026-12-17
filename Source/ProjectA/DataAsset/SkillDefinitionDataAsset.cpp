#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Animation/AnimMontage.h"
#include "GAS/Ability/GA_AttackBase.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Unit/UnitDataRules.h"

float USkillDefinitionDataAsset::GetAreaRadiusCm() const
{
    if (AreaRadiusCm != 0.f) return AreaRadiusCm;
    // Convert old serialized radii to their original physical reach, independent of the arena's tile spacing.
    // 기존 저장 반경의 실제 도달 거리를 유지하며 전장의 타일 간격과 무관하게 변환합니다.
    if (AreaRadius < 0) return -1.f;
    return FMath::Max(150.f, static_cast<float>(AreaRadius) * 200.f);
}

bool USkillDefinitionDataAsset::ResolveRoundSkill(FCombatRoundSkill& OutSkill, FText& OutError) const
{
    OutSkill = FCombatRoundSkill();
    OutError = FText::GetEmpty();
    const auto Fail = [this, &OutError](const FText& Reason)
    {
        OutError = FText::Format(NSLOCTEXT("SkillRound", "AssetError", "{0}: {1}"), FText::FromString(GetPathName()), Reason);
        return false;
    };
    const FPrimaryAssetId AssetId = GetPrimaryAssetId();
    if (!AssetId.IsValid()) return Fail(NSLOCTEXT("SkillRound", "MissingId", "A valid primary asset ID is required. / 유효한 기본 에셋 식별자가 필요합니다."));

    FCombatRoundSkill Skill = RoundDefinition;
    const UGA_AttackBase* Attack = nullptr;
    if (AbilityClass && AbilityClass->IsChildOf(UGA_AttackBase::StaticClass())) Attack = AbilityClass->GetDefaultObject<UGA_AttackBase>();
    if (!bUseRoundDefinition)
    {
        const bool bSupportedArea = AreaType == ESkillAreaType::Single || AreaType == ESkillAreaType::AroundTarget || (AreaType == ESkillAreaType::TargetAndSides && bMoveToTarget);
        const bool bSupportedTarget = TargetRule == ESkillTargetRule::EnemyUnit || (TargetRule == ESkillTargetRule::EnemyTile && AreaType == ESkillAreaType::AroundTarget);
        const float RadiusCm = GetAreaRadiusCm();
        if (!bSupportedTarget
            || !bSupportedArea
            || !FMath::IsFinite(RadiusCm)
            || RadiusCm <= 0.f
            || !UnitDataRules::IsValidMPCost(MPCost))
        {
            return Fail(NSLOCTEXT("SkillRound", "ExplicitProfileRequired", "Automatic migration supports EnemyUnit with Single, AroundTarget or approaching TargetAndSides, or EnemyTile with AroundTarget, a nonnegative radius and an MP cost of 0 to 100. Enable bUseRoundDefinition and author RoundDefinition for other semantics. / 자동 이행은 EnemyUnit의 Single·AroundTarget·접근형 TargetAndSides 또는 EnemyTile의 AroundTarget, 0 이상의 반경과 0~100 MP 비용만 지원합니다. 그 외 의미는 bUseRoundDefinition을 켜고 RoundDefinition을 직접 작성하세요."));
        }
        if (!Attack)
        {
            return Fail(NSLOCTEXT("SkillRound", "ExplicitAbilityProfileRequired", "Automatic migration requires an attack derived from UGA_AttackBase. Custom abilities need an explicit RoundDefinition. / 자동 이행에는 UGA_AttackBase를 상속한 공격이 필요합니다. 사용자 어빌리티는 RoundDefinition을 직접 작성하세요."));
        }

        // Reuse authored damage and optional presentation without activating the legacy ability.
        // 기존 어빌리티를 활성화하지 않고 작성된 피해 수치와 선택적 표현을 재사용합니다.
        Skill = FCombatRoundSkill();
        Skill.TargetRule = TargetRule;
        Skill.MPCost = MPCost;
        Skill.Power = Attack->GetAuthoredDamageAmount();
        Skill.Kind = bMoveToTarget ? ECombatRoundSkillKind::Melee : ECombatRoundSkillKind::Projectile;
        Skill.Approach = bMoveToTarget ? ECombatRoundApproach::Unit : ECombatRoundApproach::None;
        Skill.TargetLoss = ECombatRoundTargetLoss::NearestEnemy;
        Skill.bTargetOnly = false;
        Skill.MeleeArea = AreaType == ESkillAreaType::TargetAndSides ? ESkillAreaType::TargetAndSides : ESkillAreaType::Single;
        if (AreaType == ESkillAreaType::AroundTarget)
        {
            Skill.Kind = ECombatRoundSkillKind::GroundAttack;
            Skill.Approach = bMoveToTarget ? ECombatRoundApproach::Tile : ECombatRoundApproach::None;
            Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
            Skill.HitRange = RadiusCm;
        }
        // Legacy profiles have no authored tags; an approaching unit attack migrates as a melee attack.
        // 이전 프로필에는 작성 태그가 없으므로 대상에게 접근하는 유닛 공격은 근접 공격으로 이행합니다.
        if (Skill.Kind == ECombatRoundSkillKind::Melee) Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    }
    if (!Skill.CastMontage && Attack) Skill.CastMontage = Attack->GetAuthoredAttackMontage();
    if (Attack) Attack->ExportRoundEffectContract(Skill);
    Skill.SkillId = FName(*AssetId.ToString());
    Skill.Name = SkillName;
    if (GetDefault<UEquipmentCombatRules>()->BasicWeaponAttacks.Contains(FSoftObjectPath(this))) Skill.bUseEquippedWeaponDamage = true;
    if (!CombatRoundRules::IsSupportedEffectDuration(Skill)) return Fail(NSLOCTEXT("SkillRound", "UnsupportedEffectDuration", "Unsupported effect duration: round checkpoints support only Instant effects. / 지원하지 않는 효과 지속시간: 현재 라운드 체크포인트는 Instant 효과만 지원합니다."));
    if (!CombatRoundRules::IsValidSkill(Skill)) return Fail(NSLOCTEXT("SkillRound", "InvalidProfile", "RoundDefinition contains invalid timing, power, range, cost or approach settings. / RoundDefinition의 시간·위력·범위·비용·접근 설정이 유효하지 않습니다."));
    // Apply the shared pre-release retarget rule to existing assets without changing their saved profiles or fixed ground attacks.
    // 기존 저장 프로필과 고정 지점 공격을 변경하지 않고 발동 전 공통 재선택 규칙을 기존 에셋에도 적용합니다.
    if ((Skill.Kind == ECombatRoundSkillKind::Melee || Skill.Kind == ECombatRoundSkillKind::Projectile) && Skill.TargetRule == ESkillTargetRule::EnemyUnit) Skill.TargetLoss = ECombatRoundTargetLoss::NearestEnemy;
    OutSkill = MoveTemp(Skill);
    return true;
}

FText USkillDefinitionDataAsset::GetTargetCoverageText() const
{
    FCombatRoundSkill Skill;
    FText Error;
    return ResolveRoundSkill(Skill, Error) ? CombatRoundRules::TargetCoverageText(Skill) : FText::GetEmpty();
}

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult USkillDefinitionDataAsset::IsDataValid(FDataValidationContext& Context) const
{
    const EDataValidationResult ParentResult = Super::IsDataValid(Context);
    FCombatRoundSkill Skill;
    FText Error;
    if (!ResolveRoundSkill(Skill, Error))
    {
        Context.AddError(Error);
        return EDataValidationResult::Invalid;
    }
    return ParentResult == EDataValidationResult::Invalid ? ParentResult : EDataValidationResult::Valid;
}
#endif
