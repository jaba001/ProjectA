#include "UI/MainMenu/EncyclopediaCatalog.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatStatusRules.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunSkillBalance.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/TargetRunTypes.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "NativeGameplayTags.h"
#include "ProjectA.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/ProjectALocalization.h"

namespace
{
    // Classify linked skills in the encyclopedia without changing their combat tags.
    // 전투 태그는 그대로 두고 도감에서 몬스터와 연결된 스킬만 분류합니다.
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EncyclopediaMonsterSkill, "Encyclopedia.Skill.Monster");

    FText Join(const TArray<FText>& Parts)
    {
        return FText::Join(FText::AsCultureInvariant(TEXT("\n\n")), Parts);
    }

    FEncyclopediaEntry& Add(TArray<FEncyclopediaEntry>& Entries, EEncyclopediaCategory Category, const FText& Title, const FText& Body)
    {
        FEncyclopediaEntry& Entry = Entries.AddDefaulted_GetRef();
        Entry.Category = Category;
        Entry.Title = Title;
        Entry.Body = Body;
        return Entry;
    }

    void AddError(TArray<FEncyclopediaEntry>& Entries, EEncyclopediaCategory Category, const FText& Reason)
    {
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "DataError", "일부 정보를 불러올 수 없습니다"), Reason);
    }

    bool HasVisual(const FCombatRoundSkill& Skill)
    {
        return !Skill.Vfx.Niagara.IsNull() || !Skill.Vfx.Cascade.IsNull()
            || !Skill.ImpactVfx.Niagara.IsNull() || !Skill.ImpactVfx.Cascade.IsNull()
            || !Skill.ProjectileMesh.IsNull();
    }

    void Connect(TArray<FEncyclopediaEntry>& Entries, int32 First, int32 Second)
    {
        Entries[First].Related.AddUnique(Second);
        Entries[Second].Related.AddUnique(First);
    }

    FText SkillDetails(const FSoftObjectPath& Path, const FRunWeaponSkillRulesState& Rules, bool bRulesLoaded)
    {
        const USkillDefinitionDataAsset* Definition = Cast<USkillDefinitionDataAsset>(Path.ResolveObject());
        FCombatRoundSkill Skill;
        FText ErrorText;
        if (!Definition || !Definition->ResolveRoundSkill(Skill, ErrorText)) return ErrorText.IsEmpty() ? NSLOCTEXT("RunItem", "MissingSkill", "스킬 정보를 불러올 수 없습니다.") : ErrorText;
        const FRunWeaponSkillCandidate* Candidate = Rules.Candidates.FindByPredicate([&Path](const FRunWeaponSkillCandidate& Entry) { return Entry.Skill == Path; });
        if (Candidate && !bRulesLoaded) return NSLOCTEXT("Encyclopedia", "MissingTuning", "현재 스킬 수치 규칙을 읽지 못했습니다. 이 스킬의 수치는 표시하지 않습니다.");
        FRunItemDefinition Preview;
        Preview.GenerationVersion = 1;
        Preview.GrantedSkills.Add(Path);
        if (Candidate && Rules.BalanceVersion == 1)
        {
            if (!RunSkillBalance::Apply(Candidate->Balance, Skill, ErrorText)) return ErrorText;
            Preview.SkillBalanceVersion = 1;
            Preview.GrantedSkillBalances.Add(Candidate->Balance);
        }
        TArray<FText> Parts;
        const FText Description = RunItemPresentation::SkillDescription(Definition);
        if (!Description.IsEmpty()) Parts.Add(Description);
        const TArray<RunItemPresentation::FItemSkillDetails> Details = RunItemPresentation::SkillDetails(Preview);
        if (!Details.IsEmpty())
        {
            Parts.Add(Details[0].Name);
            Parts.Add(Details[0].Stats);
            Parts.Add(Details[0].Description);
        }
        if (Skill.Kind == ECombatRoundSkillKind::Projectile && !Skill.bUseEffectCollision) Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "ProjectileStats", "투사체 속도 {0} cm/s · 판정 반경 {1} cm · 최대 유지 {2}초"), FText::AsNumber(Skill.ProjectileSpeed), FText::AsNumber(Skill.ProjectileRadius), FText::AsNumber(Skill.ProjectileLifetime)));
        if (Skill.Kind == ECombatRoundSkillKind::Melee && !Skill.bUseEffectCollision)
        {
            if (Skill.bUseWeaponTrace) Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "WeaponTraceStats", "무기 궤적 판정 · 반경 {0} cm"), FText::AsNumber(Skill.WeaponTraceRadius)));
            else if (Skill.bUseMeleeAreaCollision) Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "MeleeAreaStats", "근접 범위 반크기 X {0} / Y {1} / Z {2} cm"), FText::AsNumber(Skill.MeleeAreaHalfExtent.X), FText::AsNumber(Skill.MeleeAreaHalfExtent.Y), FText::AsNumber(Skill.MeleeAreaHalfExtent.Z)));
            else
            {
                const float Radius = FMath::Min(Skill.MeleeRadius, Skill.HitRange * 0.5f);
                Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "MeleeStats", "근접 유효 거리 {0} cm · 판정 반경 {1} cm"), FText::AsNumber(Skill.HitRange), FText::AsNumber(Radius)));
                if (Skill.MeleeArea == ESkillAreaType::TargetAndSides)
                {
                    Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "SideSweepWidth", "조준점에서 공격 방향에 수직으로 좌우 각각 {0}m 타격"), FText::AsNumber(Skill.MeleeAreaHalfExtent.Y / 100.0)));
                }
            }
        }
        if (Skill.Kind == ECombatRoundSkillKind::GroundAttack && !Skill.bUseEffectCollision) Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "GroundStats", "지면 판정 반경 {0} cm"), FText::AsNumber(Skill.HitRange)));
        if (Skill.bUseEffectCollision)
        {
            if (Skill.bEffectSphere) Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "SphereStats", "효과 판정 대기 {0}초 · 효과 판정 지속 {1}초\n구형 판정 반경 {2} cm"), FText::AsNumber(Skill.EffectHitDelaySeconds), FText::AsNumber(Skill.EffectDuration), FText::AsNumber(Skill.EffectHalfExtent.X)));
            else Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "EffectStats", "효과 판정 대기 {0}초 · 효과 판정 지속 {1}초\n판정 영역 반크기 X {2} / Y {3} / Z {4} cm"), FText::AsNumber(Skill.EffectHitDelaySeconds), FText::AsNumber(Skill.EffectDuration), FText::AsNumber(Skill.EffectHalfExtent.X), FText::AsNumber(Skill.EffectHalfExtent.Y), FText::AsNumber(Skill.EffectHalfExtent.Z)));
        }
        if (CombatRoundRules::UsesChain(Skill)) Parts.Add(FText::Format(NSLOCTEXT("Encyclopedia", "ChainStats", "연쇄 최대 {0}대상 · 도약 거리 {1} cm · 도약 간격 {2}초 · 도약마다 피해 ×{3}"), FText::AsNumber(Skill.Chain.MaxTargets), FText::AsNumber(Skill.Chain.JumpDistance), FText::AsNumber(Skill.Chain.JumpIntervalSeconds), FText::AsNumber(Skill.Chain.DamageMultiplierPerJump)));
        TArray<FCombatStatusEntry> Statuses;
        bool bHasStun = false;
        for (const FCombatStatusApplication& Application : Skill.StatusApplications)
        {
            if (Application.Status == ProjectACombatTags::Status_Stunned) bHasStun = true;
            else Statuses.Add({Application.Status, Application.Value, 0});
        }
        TArray<FText> StatusNames;
        const FText Persistent = CombatStatusRules::Summary(Statuses);
        if (!Persistent.IsEmpty()) StatusNames.Add(Persistent);
        if (bHasStun) StatusNames.Add(NSLOCTEXT("Encyclopedia", "Stun", "스턴"));
        Parts.Add(StatusNames.IsEmpty() ? NSLOCTEXT("Encyclopedia", "NoStatus", "부여 상태이상: 없음. 스킬의 이름이나 연출만으로 상태이상이 생기지는 않습니다.") : FText::Format(NSLOCTEXT("Encyclopedia", "SkillStatuses", "적중 시 부여 상태이상: {0}\n자세한 처리 방식은 상태이상 탭을 확인하세요."), FText::Join(FText::AsCultureInvariant(TEXT(" · ")), StatusNames)));
        return Join(Parts);
    }

    // Format the skill time scale with the combat rule so the examples cannot drift from combat.
    // 스킬 시간 배율 예시를 전투 규칙으로 계산해 실제 전투와 어긋나지 않게 합니다.
    FText SkillTimeScaleText(float Speed)
    {
        FNumberFormattingOptions Options;
        Options.MinimumFractionalDigits = 3;
        Options.MaximumFractionalDigits = 3;
        return FText::AsNumber(CombatRoundRules::SkillTimeScale(Speed), &Options);
    }

    void AddStatuses(TArray<FEncyclopediaEntry>& Entries)
    {
        const EEncyclopediaCategory Category = EEncyclopediaCategory::Statuses;
        const CombatStatusRules::FTuning Tuning = CombatStatusRules::FTuning::FromSettings();
        // Use the same timing settings as combat.
        // 전투에서 사용하는 시간 설정을 그대로 표시합니다.
        const UProjectAAutoBattleSettings* AutoBattle = GetDefault<UProjectAAutoBattleSettings>();
        const FText DamageInterval = FText::AsNumber(AutoBattle->GetStatusDamageIntervalSeconds());
        const FText Pulse = FText::AsNumber(AutoBattle->GetStatusPulseSeconds());
        const FText BurnFormula = FText::AsCultureInvariant(Tuning.BurnDecay == ECombatBurnDecay::HalfFloor ? TEXT("floor(B / 2)") : TEXT("max(0, floor(B / 2) - 1)"));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "StatusRules", "상태이상의 공통 규칙"), Join({
            FText::Format(FText::FromString(TEXT("전투 시작부터 {0}초마다 화상과 중독 피해를 차례로 주고 수치를 줄입니다. 피해 시점은 전투 시간을 따르므로 상태를 부여한 직후에 피해를 줄 수도 있습니다.")), DamageInterval),
            FText::Format(FText::FromString(TEXT("{0}초마다 상태 펄스가 발생해 출혈과 감전의 지속시간을 줄입니다. 냉각과 스턴은 적중 즉시 적용됩니다.")), Pulse),
            FText::FromString(TEXT("화상·중독·출혈·냉각·감전은 다시 적중하면 수치를 더합니다. 출혈·감전은 남은 지속시간도 갱신하며, 냉각은 건 만큼 따로 풀립니다. 장비 스킬이나 장비 효과가 관여하면 스턴을 다시 걸 수 있는 시점에 제한이 있습니다.")),
            NSLOCTEXT("Encyclopedia", "StatusRulesDamage", "상태 피해는 방어도를 무시하며 보호막을 먼저 소모합니다. 사망하거나 전투가 끝나면 상태를 제거합니다. 현재 별도의 정화 행동은 없습니다."),
            FText::FromString(TEXT("상태이상은 스킬과 장비 효과로 부여할 수 있습니다. 각 스킬과 장비의 설명에서 조건과 수치를 확인하세요."))}));
        const FText BurnBody = FText::Format(FText::FromString(TEXT("{0}초마다 현재 화상 B만큼 피해를 준 뒤 수치를 줄입니다. 0이 되면 사라집니다.\n\n피해 = B\n다음 화상 = {1}\n\n")
            TEXT("화상 10은 처음에 피해를 10 주고 {2}가 남습니다.")), DamageInterval, BurnFormula, FText::AsNumber(CombatStatusRules::NextBurn(10, Tuning.BurnDecay)));
        Add(Entries, Category, FText::FromString(TEXT("화상")), BurnBody);
        const FText PoisonBody = FText::Format(FText::FromString(TEXT("{0}초마다 화상 다음에 현재 중독 P만큼 피해를 준 뒤 수치를 1 줄입니다. 0이 되면 사라집니다.\n\n")
            TEXT("피해 = P\n다음 중독 = max(0, P - 1)\n\n중독 3은 추가 부여가 없으면 3 → 2 → 1의 피해를 줍니다.")), DamageInterval);
        Add(Entries, Category, FText::FromString(TEXT("중독")), PoisonBody);
        // A duration of N boundaries survives N pulses and is removed by the next one, the (N + 1)th after the hit.
        // 지속시간 N은 펄스 N회를 넘기고 그다음, 곧 부여 후 (N + 1)번째 펄스에 제거됩니다.
        const FText BleedBody = FText::Format(FText::FromString(TEXT("출혈 상태에서 공격 스킬을 시작할 때마다 현재 출혈 수치만큼 피해를 받습니다. 회복이나 보호막을 쓸 때는 출혈 피해를 받지 않습니다.\n\n")
            TEXT("출혈 피해를 받을 때마다 출혈이 1씩 줄어듭니다. 출혈을 유지하는 장비 효과가 발동하면 수치가 줄지 않습니다.\n\n")
            TEXT("출혈이 0이 되면 즉시 사라집니다. 수치가 더 이상 바뀌지 않으면 {0}번째 상태 펄스에 사라집니다.")), FText::AsNumber(Tuning.BleedingRounds + 1));
        Add(Entries, Category, FText::FromString(TEXT("출혈")), BleedBody);
        // Compute the chill example with the combat rule so the text cannot drift from combat.
        // 냉각 예시는 전투 규칙으로 계산해 실제 전투와 어긋나지 않게 합니다.
        TArray<FCombatStatusEntry> ChillExample;
        ChillExample.Add({ProjectACombatTags::Status_Chilled, 3, 0});
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Chill", "냉각"), FText::Format(FText::FromString(TEXT("적중 즉시 {0}초 동안 냉각 수치만큼 속도를 낮춥니다. 다시 걸리면 수치를 더하지만 먼저 걸린 냉각의 시간은 늘어나지 않고, 각각 {0}초 뒤에 풀립니다.\n\n속도가 낮아지면 근접 스킬의 접근 이동이 느려지고 틱마다 얻는 스킬 충전이 줄어, 근접·원거리·마법 스킬 모두 충전과 시전이 길어집니다. 이미 쌓인 충전과 이미 시작한 행동의 시전 시간은 바뀌지 않습니다.\n\n적용 속도 = min(기본 속도, max({1}, 기본 속도 - 냉각 수치 × {2}))\n기본 속도가 최소값보다 낮아도 속도를 올리지는 않습니다.\n예: 기본 속도 10, 냉각 3이면 속도는 {3}이고 스킬 시간 배율은 {4}에서 {5}가 됩니다. 배율은 행동 시각 공식 항목에서 설명합니다.")), FText::AsNumber(Tuning.ChillSeconds), FText::AsNumber(Tuning.MinimumChilledSpeed), FText::AsNumber(Tuning.ChillSpeedPerPoint), FText::AsNumber(CombatStatusRules::ChilledSpeed(10.f, ChillExample, Tuning)), SkillTimeScaleText(10.f), SkillTimeScaleText(CombatStatusRules::ChilledSpeed(10.f, ChillExample, Tuning))));
        const FText StunProtection = FText::Format(FText::FromString(TEXT("장비 스킬이나 장비 효과가 관여하면 스턴이 적중한 뒤 {0}초 동안 다시 스턴을 걸 수 없습니다.")),
            FText::AsNumber(AutoBattle->GetStunSeconds() + CombatItemPassives::ControlRecoverySeconds));
        Add(Entries, Category, FText::FromString(TEXT("스턴")), Join({
            FText::Format(FText::FromString(TEXT("적중 즉시 막 시작하려던 행동을 취소하고 {0}초 동안 새 행동을 막습니다. 이미 시작한 접근·시전과 스킬 충전은 계속됩니다. ")
                TEXT("스턴이 다시 적용되면 그때부터 {0}초로 갱신합니다.")), FText::AsNumber(AutoBattle->GetStunSeconds())), StunProtection}));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Shock", "감전"), FText::Format(
            NSLOCTEXT("Encyclopedia", "ShockBody", "{0}번째 상태 펄스 전에 직접 피해를 받으면 감전이 소모됩니다. 피격 순간 대상과 그 중심에서 수평 반경 {1}m 이내인 같은 팀 유닛에게 감전 수치만큼 번개 피해를 한 번씩 줍니다. 회복·보호막·감전 피해로는 발동하지 않습니다."),
            FText::AsNumber(Tuning.ShockRounds + 1), FText::AsNumber(CombatStatusRules::ShockRadiusCm / 100.0)));
    }

    void AddFormulas(TArray<FEncyclopediaEntry>& Entries)
    {
        const EEncyclopediaCategory Category = EEncyclopediaCategory::Formulas;
        // Compute the melee movement examples with the combat rule so the text cannot drift from combat.
        // 근접 이동 예시는 전투 규칙으로 계산해 실제 전투와 어긋나지 않게 합니다.
        FCombatRoundSkill MeleeExample;
        MeleeExample.Kind = ECombatRoundSkillKind::Melee;
        const auto MovePercent = [&MeleeExample](float Speed) { return FText::AsNumber(FMath::RoundToInt(100.f * CombatRoundRules::AttackMoveSpeed(MeleeExample, Speed) / MeleeExample.MoveSpeed)); };
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "StatsMP", "HP · 속도 · MP"), Join({
            NSLOCTEXT("Encyclopedia", "StatsHealth", "HP가 0이 되면 사망합니다. 최대 HP는 회복의 상한입니다."),
            FText::Format(NSLOCTEXT("Encyclopedia", "StatsSpeed", "속도는 민첩 능력치입니다. 전투는 자동으로 진행되어 속도로 행동 순서를 정하지 않습니다. 속도는 근접 스킬의 접근 이동을 빠르게 하고, 틱마다 얻는 스킬 충전을 늘려 모든 스킬의 충전과 시전을 줄입니다. 근접 스킬은 속도 10이면 스킬에 정해진 이동 속도의 {0}%, 속도 20이면 {1}%, 속도 30이면 {2}%로 움직입니다. 스킬 충전은 행동 시각 공식 항목에서 설명합니다."), MovePercent(10.f), MovePercent(20.f), MovePercent(30.f)),
            FText::Format(NSLOCTEXT("Encyclopedia", "StatsMana", "MP는 스킬을 쓰기 시작할 때 그 스킬의 MP 비용만큼 줄어들고 전투 중에는 회복되지 않습니다. MP가 모자란 스킬은 쓸 수 없어 AI가 다른 스킬이나 기본 타격을 씁니다. 캐릭터의 최대 MP는 지능 × {0}에 장비의 최대 MP 보너스를 더한 값이며, 남은 MP는 다음 전투로 이어집니다. 스킬별 MP 비용은 스킬 탭에서 확인하세요."), FText::AsNumber(RunRecoveryRules::MPPerIntelligence))}));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Damage", "피해와 보호막 공식"), Join({
            NSLOCTEXT("Encyclopedia", "DamagePower", "직접 피해 D는 스킬의 위력에서 시작합니다. 무기 피해를 쓰는 스킬(무기의 기본 타격 등)은 위력 대신 그 스킬이 쓰는 손의 무기와 나머지 장비의 일반 피해 합계를 쓰고, 마법 스킬은 장착한 장비에 마법 피해가 있으면 위력 대신 그 합계를 씁니다. 여기에 근접 스킬은 힘을, 마법 스킬은 지능을 1점당 1씩 더한 뒤 무기 액티브의 위력 배율을 곱합니다. 장비의 화상·중독·출혈·감전 수치도 같은 방식으로 합산하며, 직접 적중에 위력 배율을 곱한 만큼(반올림, 최소 1) 스킬의 상태 부여량에 더합니다. 한 번의 시전이 같은 대상을 여러 번 맞히면 상태는 첫 적중에만 겁니다."),
            NSLOCTEXT("Encyclopedia", "DamageReduction", "직접 피해는 일반 피해와 마법 피해로 나뉩니다. 속성 없는 근접·사격·방패 공격은 일반 피해이며 대상의 방어도 합계만큼 줄어듭니다. 마법·속성 피해는 방어도를 무시합니다. 방어도에는 상한이 없습니다. 치명타와 확률 명중식은 없으며 실제로 적중한 대상에게만 적용합니다."),
            NSLOCTEXT("Encyclopedia", "DamageFormula", "D = (위력 또는 장비 피해 합계 + 힘·지능 보너스) × 위력 배율 × 방어도 배율\n방어도 배율 = 100 ÷ (100 + 방어도). 방어도가 음수면 2 - 100 ÷ (100 - 방어도)\n부여 상태량 = 스킬 고정 수치 + 장비 상태 수치 합계 × 위력 배율\n방어도 배율은 일반 피해에만 곱합니다.\n\n보호막 흡수 = min(현재 보호막, D)\n남은 보호막 = max(0, 현재 보호막 - D)\n남은 HP = max(0, 현재 HP - max(0, D - 현재 보호막))"),
            NSLOCTEXT("Encyclopedia", "DamageShield", "예: HP 100, 보호막 15에서 피해 25를 받으면 보호막 0, HP 90입니다. 보호막은 다시 받으면 더해지며, 모두 소모되거나 전투가 끝날 때까지 유지됩니다.")}));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Healing", "회복 공식"), NSLOCTEXT("Encyclopedia", "HealingBody", "회복 스킬은 살아 있는 대상에 위력만큼 HP를 더하고 최대 HP에서 제한합니다. 사망자를 회복 스킬로 살릴 수는 없습니다.\n\n회복 후 HP = min(최대 HP, 현재 HP + 회복 위력)\n실제 회복량 = min(회복 위력, 최대 HP - 현재 HP)\n\n예: 최대 HP 100, 현재 HP 90, 회복 25이면 HP 100이며 실제 회복량은 10입니다."));
        const FText SupportThreshold = FText::AsNumber(CombatAIPlanning::AllyDangerRatio * 100.f);
        const FText Timing = FText::Format(FText::FromString(TEXT("스킬은 동시에 충전됩니다. 하나를 쓰면 그 캐릭터의 모든 스킬이 다시 충전을 시작합니다.\n\n")
            TEXT("기본적으로 아군의 HP가 {0}% 이하면 회복이나 보호막을 우선합니다. 동료 보호 성향은 아군이 조금이라도 다치면 지원을 우선합니다. ")
            TEXT("지원할 필요가 없으면 보통 충전 시간이 가장 긴 공격을 기다립니다. 투구의 전술에 따라 우선순위가 달라질 수 있습니다.\n\n")
            TEXT("스킬 게이지 = 충전(초) × {1}\n틱 충전 = max({2}, 속도(민첩 - 냉각) × {3})\n{4}초마다 틱 충전만큼 충전이 쌓이고, 쌓인 충전이 스킬 게이지 이상이면 그 스킬을 쓸 수 있습니다. ")
            TEXT("스킬을 쓰면 그 게이지만큼 충전을 쓰며 남은 충전은 한 틱분까지 다음 충전으로 넘어갑니다. 충전은 틱마다 그 시점의 속도를 따르므로 속도가 바뀌어도 이미 쌓인 충전은 그대로입니다.\n\n")
            TEXT("스킬 시간 배율 = {5} ÷ 틱 충전\n발동 시각 = 행동 시작 + 접근 시간 + 선딜 × 배율\n\n")
            TEXT("속도 5는 배율 {6}, 7은 {7}, 10은 {8}입니다. 틱 충전에는 상한이 없습니다. 아군과 적 모두 적용합니다. ")
            TEXT("배율은 행동을 시작할 때의 속도로 정해지며 시전 동작, 근접 판정 시각, 후딜에 적용합니다.\n\n")
            TEXT("장비 패시브의 내부 쿨타임, 이동·투사체 속도, 발동 후 효과의 지연과 지속, 스턴 시간, MP·탄약 비용은 바뀌지 않습니다. ")
            TEXT("민첩이 높을수록 근접 공격을 위해 빠르게 접근합니다. 투사체는 발동 후 대상에 닿을 때 적중합니다.")),
            SupportThreshold, FText::AsNumber(CombatRoundRules::ChargeGaugePerSecond), FText::AsNumber(CombatRoundRules::MinimumChargePerTick), FText::AsNumber(GetDefault<UProjectAAutoBattleSettings>()->GetChargePerAgility()),
            FText::AsNumber(CombatRoundRules::ChargeTickSeconds), FText::AsNumber(CombatRoundRules::ChargeGaugePerSecond * CombatRoundRules::ChargeTickSeconds), SkillTimeScaleText(5.f), SkillTimeScaleText(7.f), SkillTimeScaleText(10.f));
        Add(Entries, Category, FText::FromString(TEXT("행동 시각 공식")), Timing);
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "ChainFormula", "연쇄 피해와 투사체"), NSLOCTEXT("Encyclopedia", "ChainFormulaBody", "연쇄 최대 대상 수에는 처음 맞은 대상도 포함합니다. 각 도약의 피해 배율은 누적 적용합니다. 거리와 도약 간격은 스킬별 정보를 확인하세요.\n\n도약 k의 피해 = 기본 위력 × 도약 배율^k (첫 대상 k = 0)\n예: 위력 40, 배율 0.5이면 40 → 20 → 10입니다.\n\n고정 속도의 투사체 예상 이동 시간 = 이동 거리 / 투사체 속도\n이 값은 예상치이며 실제 이동·충돌·대상 위치에 따라 적중 시점이 달라집니다."));
        Add(Entries, Category, FText::FromString(TEXT("장비 부여 스킬의 선택 확률")), FText::FromString(
            TEXT("스킬을 추첨하는 장비는 종류·등급 조건에 맞고 가중치가 양수인 스킬만 후보가 됩니다. 먼저 등급을 뽑은 뒤 그 안에서 스킬을 뽑습니다. 미리 정해진 액티브와 전투 명중 판정에는 이 확률을 쓰지 않습니다.\n\n")
            TEXT("등급 확률 = 해당 등급 가중치 ÷ 후보가 남은 등급의 가중치 합\n등급 내 후보 확률 = 후보 가중치 ÷ 같은 등급 후보의 가중치 합\n최종 확률 = 등급 확률 × 등급 내 후보 확률\n\n")
            TEXT("등급 확률이 50%이고 두 후보의 가중치가 1과 3이면 최종 확률은 각각 12.5%와 37.5%입니다. 중복 없이 여러 개를 뽑을 때는 이미 뽑은 후보를 제외하고 다시 계산합니다.")));
        const FText PveFormula = FText::FromString(TEXT("파티 인원과 관계없이 적 편성·체력·공격력은 4인 기준입니다. 하·중은 기준 HP의 두 배를 반올림해 종별 기본 HP에 비례하여 나눕니다.\n")
            TEXT("상은 가장 튼튼한 적에게 기준 HP를 주고, 다른 종은 기본 HP 비율에 따라 올림합니다.\n")
            TEXT("무리는 종별 HP를 개체끼리 나누고, 단독 강적은 편성 전체의 HP를 갖습니다.\n\n")
            TEXT("적 속도 = 기본 속도 × 난이도 속도 배율\n골드 = 기본 보상에 난이도 골드 배율을 곱해 반올림한 값으로, 최소 1입니다."));
        Add(Entries, Category, FText::FromString(TEXT("PvE 난이도와 보상 공식")), PveFormula);
    }
}

FSoftObjectPath EncyclopediaCatalog::DefaultPartyPath()
{
    return FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
}

void EncyclopediaCatalog::GetSkillPaths(TArray<FSoftObjectPath>& OutPaths)
{
    OutPaths.Reset();
    TSet<FSoftObjectPath> Hidden;
    TArray<FRunMonsterDefinition> Monsters;
    if (RunLevelDesign::LoadMonsterCatalog(Monsters))
    {
        for (const FRunMonsterDefinition& Entry : Monsters)
        {
            if (Entry.Weight > 0.f) continue;
            for (const FSoftObjectPath& Skill : Entry.SkillPaths())
            {
                if (Skill.GetLongPackageName().Contains(TEXT("/Skills/Monsters/"))) Hidden.Add(Skill);
            }
        }
        for (const FRunMonsterDefinition& Entry : Monsters)
        {
            if (Entry.Weight > 0.f) for (const FSoftObjectPath& Skill : Entry.SkillPaths()) Hidden.Remove(Skill);
        }
    }
    FARFilter Filter;
    Filter.ClassPaths.Add(USkillDefinitionDataAsset::StaticClass()->GetClassPathName());
    Filter.PackagePaths.Add(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills"));
    Filter.bRecursiveClasses = true;
    Filter.bRecursivePaths = true;
    TArray<FAssetData> Assets;
    FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssets(Filter, Assets);
    for (const FAssetData& Asset : Assets)
    {
        const FSoftObjectPath Path = Asset.GetSoftObjectPath();
        if (!Hidden.Contains(Path) && !RunContentMigration::IsRemovedSkill(Path)) OutPaths.AddUnique(Path);
    }
    OutPaths.Sort([](const FSoftObjectPath& Left, const FSoftObjectPath& Right) { return Left.ToString() < Right.ToString(); });
}

FText EncyclopediaCatalog::StatusDescription(const FString& Name)
{
    TArray<FEncyclopediaEntry> Entries;
    AddStatuses(Entries);
    const auto* Match = Entries.FindByPredicate([&Name](const FEncyclopediaEntry& Entry) { return Entry.Title.ToString() == Name; });
    return Match ? FText::FromString(Name + TEXT("\n") + Match->Body.ToString()) : FText::GetEmpty();
}

FText EncyclopediaCatalog::CategoryName(EEncyclopediaCategory Category)
{
    switch (Category)
    {
    case EEncyclopediaCategory::Equipment: return FText::FromString(TEXT("아이템"));
    case EEncyclopediaCategory::Skills: return NSLOCTEXT("Encyclopedia", "SkillsTab", "스킬");
    case EEncyclopediaCategory::Professions: return NSLOCTEXT("Encyclopedia", "ProfessionsTab", "직업");
    case EEncyclopediaCategory::Statuses: return NSLOCTEXT("Encyclopedia", "StatusesTab", "상태이상");
    case EEncyclopediaCategory::Formulas: return NSLOCTEXT("Encyclopedia", "FormulasTab", "전투·공식");
    case EEncyclopediaCategory::Run: return NSLOCTEXT("Encyclopedia", "RunTab", "모험·상점");
    case EEncyclopediaCategory::Monsters: return NSLOCTEXT("Encyclopedia", "MonstersTab", "몬스터");
    default: return FText::GetEmpty();
    }
}

void EncyclopediaCatalog::GetSubcategories(EEncyclopediaCategory Category, const TArray<FEncyclopediaEntry>& Entries, TArray<FEncyclopediaSubcategory>& OutSubcategories)
{
    OutSubcategories.Reset();
    if (Category != EEncyclopediaCategory::Equipment && Category != EEncyclopediaCategory::Skills) return;
    OutSubcategories.Add({NSLOCTEXT("Encyclopedia", "AllTypes", "전체"), {}});
    FGameplayTagContainer ClassifiedTags;
    const auto AddGroup = [&](const FText& Label, const TArray<FGameplayTag>& Tags)
    {
        FGameplayTagContainer IncludedTags;
        for (FGameplayTag Tag : Tags)
        {
            if (Tag.IsValid()) IncludedTags.AddTag(Tag);
        }
        if (IncludedTags.IsEmpty()) return;
        ClassifiedTags.AppendTags(IncludedTags);
        const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchAnyTags(IncludedTags);
        if (Entries.ContainsByPredicate([&](const FEncyclopediaEntry& Entry) { return Entry.Category == Category && Query.Matches(Entry.Tags); })) OutSubcategories.Add({Label, Query});
    };
    if (Category == EEncyclopediaCategory::Equipment)
    {
        const TArray<TPair<FName, FText>> WeaponTypes =
        {
            {TEXT("Item.Weapon.Sword"), NSLOCTEXT("Encyclopedia", "SwordType", "검")},
            {TEXT("Item.Weapon.Dagger"), NSLOCTEXT("Encyclopedia", "Dagger", "단검")},
            {TEXT("Item.Weapon.Axe"), NSLOCTEXT("Encyclopedia", "AxeType", "도끼")},
            {TEXT("Item.Weapon.Hammer"), NSLOCTEXT("Encyclopedia", "HammerType", "망치")},
            {TEXT("Item.Weapon.MaceClub"), NSLOCTEXT("Encyclopedia", "MaceClubType", "철퇴·곤봉")},
            {TEXT("Item.Weapon.Spear"), NSLOCTEXT("Encyclopedia", "SpearType", "창")},
            {TEXT("Item.Weapon.Scythe"), NSLOCTEXT("Encyclopedia", "ScytheType", "낫")},
            {TEXT("Item.Weapon.Bow"), NSLOCTEXT("Encyclopedia", "Bow", "활")},
            {TEXT("Item.Weapon.Crossbow"), NSLOCTEXT("Encyclopedia", "CrossbowType", "석궁")},
            {TEXT("Item.Weapon.StaffWand"), FText::FromString(TEXT("스태프"))},
            {TEXT("Item.Weapon.Spellbook"), NSLOCTEXT("Encyclopedia", "SpellbookType", "마법서")},
            {TEXT("Item.Weapon.Shield"), NSLOCTEXT("Encyclopedia", "Shield", "방패")},
            {TEXT("Item.Weapon.Gauntlet"), NSLOCTEXT("Encyclopedia", "GauntletType", "건틀릿")},
            {TEXT("Item.Weapon.Firearm"), NSLOCTEXT("Encyclopedia", "FirearmType", "총기")},
            {TEXT("Item.Weapon.Thrown"), NSLOCTEXT("Encyclopedia", "ThrownType", "투척 무기")},
            {TEXT("Item.Weapon.Explosive"), NSLOCTEXT("Encyclopedia", "ExplosiveType", "폭발물")},
            {TEXT("Item.Weapon.ArrowBolt"), FText::FromString(TEXT("화살통"))},
            {TEXT("Item.Weapon.Bullet"), NSLOCTEXT("Encyclopedia", "BulletType", "탄환")},
            {TEXT("Item.Weapon.Other"), NSLOCTEXT("Encyclopedia", "OtherWeaponType", "기타 무기")}
        };
        for (const TPair<FName, FText>& Type : WeaponTypes) AddGroup(Type.Value, {FGameplayTag::RequestGameplayTag(Type.Key, false)});
        const TArray<TPair<FName, FText>> WornTypes =
        {
            {TEXT("Item.Armor.Body"), NSLOCTEXT("Encyclopedia", "BodyArmorType", "갑옷")},
            {TEXT("Item.Armor.Head"), NSLOCTEXT("Encyclopedia", "HeadArmorType", "투구")},
            {TEXT("Item.Armor.Hands"), NSLOCTEXT("Encyclopedia", "HandArmorType", "장갑")},
            {TEXT("Item.Armor.Feet"), NSLOCTEXT("Encyclopedia", "FootArmorType", "신발")},
            {TEXT("Item.Accessory.Ring"), NSLOCTEXT("Encyclopedia", "RingType", "반지")},
            {TEXT("Item.Accessory.Necklace"), NSLOCTEXT("Encyclopedia", "NecklaceType", "목걸이")},
            {TEXT("Item.Accessory.Cloak"), NSLOCTEXT("Encyclopedia", "CloakType", "망토")}
        };
        AddGroup(FText::FromString(TEXT("물약")), {FGameplayTag::RequestGameplayTag(TEXT("Item.Consumable.Potion"), false)});
        for (const TPair<FName, FText>& Type : WornTypes) AddGroup(Type.Value, {FGameplayTag::RequestGameplayTag(Type.Key, false)});
    }
    else
    {
        OutSubcategories.Add({FText::FromString(TEXT("이펙트 보기")), {}, true});
        AddGroup(FText::FromString(TEXT("무기 액티브")), {FGameplayTag::RequestGameplayTag(TEXT("Skill.Active"), false)});
        AddGroup(FText::FromString(TEXT("몬스터 스킬")), {EncyclopediaMonsterSkill});
        AddGroup(FText::FromString(TEXT("근접·참격")), {ProjectACombatTags::Skill_Attack_Melee, ProjectACombatTags::Skill_Shape_Slash, FGameplayTag::RequestGameplayTag(TEXT("Attack.Close"), false)});
        AddGroup(NSLOCTEXT("Encyclopedia", "ProjectileType", "투사체"), {ProjectACombatTags::Skill_Shape_Projectile});
        AddGroup(NSLOCTEXT("Encyclopedia", "AreaType", "범위"), {ProjectACombatTags::Skill_Shape_Area});
        AddGroup(NSLOCTEXT("Encyclopedia", "BeamType", "광선"), {ProjectACombatTags::Skill_Shape_Beam});
        AddGroup(NSLOCTEXT("Encyclopedia", "ChainType", "연쇄"), {ProjectACombatTags::Skill_Shape_Chain});
        AddGroup(NSLOCTEXT("Encyclopedia", "HealType", "회복"), {ProjectACombatTags::Skill_Effect_Heal});
        AddGroup(NSLOCTEXT("Encyclopedia", "ShieldType", "보호막"), {ProjectACombatTags::Skill_Effect_Shield});
    }
    // Preserve unclassified definitions and guidance without guessing content types from names or execution enums.
    // 이름이나 실행 enum으로 종류를 추측하지 않고 미분류 정의와 안내 항목을 보존합니다.
    const FGameplayTagQuery OtherQuery = FGameplayTagQuery::MakeQuery_MatchNoTags(ClassifiedTags);
    if (Entries.ContainsByPredicate([&](const FEncyclopediaEntry& Entry) { return Entry.Category == Category && OtherQuery.Matches(Entry.Tags); })) OutSubcategories.Add({NSLOCTEXT("Encyclopedia", "OtherTypes", "기타·안내"), OtherQuery});
}

void EncyclopediaCatalog::Build(const UPartyDefinitionDataAsset* Party, const TArray<FSoftObjectPath>& SkillPaths, TArray<FEncyclopediaEntry>& OutEntries)
{
    OutEntries.Reset();
    const URunWeaponSkillRulesDataAsset* RuleAsset = URunWeaponSkillRulesDataAsset::ResolveForParty(Party);
    FRunWeaponSkillRulesState Rules = RuleAsset->Rules;
    FText ErrorText;
    const bool bRulesLoaded = RuleAsset->BuildState(Rules, ErrorText);
    if (!bRulesLoaded)
    {
        AddError(OutEntries, EEncyclopediaCategory::Skills, ErrorText);
        AddError(OutEntries, EEncyclopediaCategory::Equipment, ErrorText);
    }
    const FText EquipmentGuide = FText::FromString(TEXT("장비를 선택하면 장착 위치와 능력치, 장착했을 때의 효과를 볼 수 있습니다. 양손 장비는 주 무기와 보조 무기 칸을 함께 씁니다. 방어도는 일반 피해만 줄입니다.\n\n")
        TEXT("액티브는 전투 AI가 조건에 맞춰 사용하는 무기 스킬입니다. 수치는 다른 장비의 보정을 받기 전 기준입니다.\n\n")
        TEXT("패시브는 조건이 맞으면 자동으로 적용되며 무기 충전과 별도로 재사용 시간을 계산합니다. 투구는 전투 AI의 우선순위를, 스킬 변형 옵션은 공격이나 지원 방식을 바꿉니다."));
    Add(OutEntries, EEncyclopediaCategory::Run, FText::FromString(TEXT("장비 종류와 장착")), EquipmentGuide);
    TMap<FGameplayTag, int32> ActionIndices;
    TArray<FRunItemDefinition> Items;
    if (RunItemShopCatalog::Load(Items, ErrorText))
    {
        for (const FRunItemDefinition& Item : Items)
        {
            if (const FRunItemDesignEntry* Design = RunItemCatalog::FindEntry(Item.ItemId))
            {
                TArray<FText> Sections = {RunItemPresentation::Description(Item)};
                if (Item.Tags.HasTag(RunItemCatalog::GetCommonTag())) Sections.Add(FText::FromString(TEXT("획득 · ") + Design->Acquisition));
                const int32 ItemIndex = OutEntries.Num();
                FEncyclopediaEntry& Page = Add(OutEntries, EEncyclopediaCategory::Equipment, RunItemPresentation::BaseName(Item), Join(Sections));
                Page.ItemIcon = Item.ItemId;
                Page.Tags = Item.Tags;
                Page.Summary = FText::FromString(FString::Printf(TEXT("%s  ·  %s  ·  %d G"), *Design->EquipmentType, *Design->Rarity, Item.Price));
                // Several distinct attacks share the same art. Only the active tag identifies their rules and weapons.
                // 서로 다른 공격이 같은 연출을 쓰므로 액티브 태그로 규칙과 사용 무기를 구분합니다.
                for (const RunWeaponActives::FPreview& Active : RunWeaponActives::Preview(Item.Tags))
                {
                    int32& Index = ActionIndices.FindOrAdd(Active.Tag, INDEX_NONE);
                    if (Index == INDEX_NONE)
                    {
                        Index = OutEntries.Num();
                        FEncyclopediaEntry& Action = Add(OutEntries, EEncyclopediaCategory::Skills, Active.Name, Join({Active.Condition, Active.Values}));
                        Action.Tags = Active.EffectTags;
                        Action.Tags.AddTag(Active.Tag);
                        Action.SkillAsset = Active.Asset;
                        Action.ActiveTag = Active.Tag;
                        Action.Summary = FText::FromString(TEXT("무기 액티브"));
                    }
                    Connect(OutEntries, ItemIndex, Index);
                }
                continue;
            }
            const FRunWeaponRarityRule* Rarity = Rules.Rarities.FindByPredicate([&Item](const FRunWeaponRarityRule& Entry) { return Entry.RarityTag == Item.CatalogRarityTag; });
            const FText Grade = Rarity ? RunItemPresentation::RarityName(*Rarity) : NSLOCTEXT("Encyclopedia", "RandomRarity", "생성 시 선택");
            TArray<FText> Skills;
            TSet<FSoftObjectPath> EligibleSkills;
            if (bRulesLoaded && RunWeaponSkillRules::CanGenerate(Item, Rules))
            {
                for (const FRunWeaponRarityRule& GradeRule : Rules.Rarities)
                {
                    if (GradeRule.BaseWeight <= 0.0f) continue;
                    if (Item.CatalogRarityTag.IsValid() && GradeRule.RarityTag != Item.CatalogRarityTag) continue;
                    for (const FRunWeaponSkillCandidate& Candidate : Rules.Candidates)
                    {
                        if (!EligibleSkills.Contains(Candidate.Skill) && RunWeaponSkillRules::IsEligibleCandidate(Candidate, Item, GradeRule, Rules))
                        {
                            EligibleSkills.Add(Candidate.Skill);
                            Skills.Add(RunItemPresentation::SkillName(Cast<USkillDefinitionDataAsset>(Candidate.Skill.ResolveObject())));
                        }
                    }
                }
            }
            const FText SkillList = !bRulesLoaded ? NSLOCTEXT("Encyclopedia", "UnavailableCandidates", "수치 규칙을 읽지 못해 후보를 표시할 수 없습니다.") : Skills.IsEmpty() ? NSLOCTEXT("Encyclopedia", "NoCandidates", "부여 가능한 스킬이 없습니다.") : FText::Join(FText::AsCultureInvariant(TEXT("\n")), Skills);
            const FText Candidates = FText::Format(FText::FromString(TEXT("부여 가능 스킬\n{0}")), SkillList);
            const FText Description = Join({RunItemPresentation::EquipmentDescription(Item), Candidates});
            FEncyclopediaEntry& Page = Add(OutEntries, EEncyclopediaCategory::Equipment, RunItemPresentation::Name(Item, Rules.Rarities), Description);
            Page.Summary = FText::Format(FText::FromString(TEXT("{0}  ·  {1} G")), Grade, FText::AsNumber(Item.Price));
            Page.Tags = Item.Tags;
            Page.ItemIcon = Item.ItemId;
        }
    }
    else AddError(OutEntries, EEncyclopediaCategory::Equipment, ErrorText);
    TArray<FRunPotionDefinition> Potions;
    if (RunRecoveryRules::LoadPotionCatalog(Potions, ErrorText))
    {
        for (const FRunPotionDefinition& Potion : Potions)
        {
            FEncyclopediaEntry& Page = Add(OutEntries, EEncyclopediaCategory::Equipment, Potion.DisplayName, RunItemPresentation::PotionEffect(Potion));
            Page.Tags.AddTag(Potion.ItemTag);
            Page.Tags.AddTag(Potion.RarityTag);
            Page.Summary = FText::FromString(FString::Printf(TEXT("물약  ·  %d G"), Potion.Price));
        }
    }
    else AddError(OutEntries, EEncyclopediaCategory::Equipment, ErrorText);
    TMap<FSoftObjectPath, int32> DefinitionIndices;
    bool bSkillLoadFailed = false;
    for (const FSoftObjectPath& Path : SkillPaths)
    {
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.ResolveObject());
        if (Skill && !RunContentMigration::IsRemovedSkillId(Skill->SkillId))
        {
            FCombatRoundSkill Definition;
            FText ClassificationError;
            const bool bResolved = Skill->ResolveRoundSkill(Definition, ClassificationError);
            DefinitionIndices.Add(Path, OutEntries.Num());
            FEncyclopediaEntry& Page = Add(OutEntries, EEncyclopediaCategory::Skills, RunItemPresentation::SkillName(Skill), SkillDetails(Path, Rules, bRulesLoaded));
            Page.Tags = bResolved ? Definition.EffectTags : Skill->RoundDefinition.EffectTags;
            Page.SkillAsset = Path;
            Page.Summary = FText::FromString(TEXT("기본 스킬 정보"));
            Page.bHasVisual = bResolved && HasVisual(Definition);
        }
        else
        {
            // Log each unreadable skill so developers can see which asset failed.
            // 어떤 스킬 애셋이 실패했는지 개발자가 알 수 있도록 각각 로그로 남깁니다.
            UE_LOG(LogProjectA, Warning, TEXT("[EncyclopediaCatalog] Skill definition could not be read: %s"), *Path.ToString());
            bSkillLoadFailed = true;
        }
    }
    for (const TPair<FGameplayTag, int32>& Pair : ActionIndices)
    {
        FEncyclopediaEntry& Action = OutEntries[Pair.Value];
        const int32* DefinitionIndex = DefinitionIndices.Find(Action.SkillAsset);
        if (DefinitionIndex) Action.bHasVisual = OutEntries[*DefinitionIndex].bHasVisual;
    }
    // Show a single error entry no matter how many skills failed.
    // 실패한 스킬 수와 상관없이 오류 항목은 하나만 표시합니다.
    if (bSkillLoadFailed) AddError(OutEntries, EEncyclopediaCategory::Skills, NSLOCTEXT("Encyclopedia", "SkillLoadFailed", "일부 스킬 정의를 읽지 못했습니다. 콘텐츠 설치 상태를 확인해 주세요."));
    if (SkillPaths.IsEmpty()) AddError(OutEntries, EEncyclopediaCategory::Skills, NSLOCTEXT("Encyclopedia", "EmptySkills", "등록된 스킬이 없습니다. 콘텐츠 설치 상태를 확인해 주세요."));
    if (Party)
    {
        for (const TPair<FName, FProfessionDefinition>& Entry : Party->Professions)
        {
            Add(OutEntries, EEncyclopediaCategory::Professions, ProjectALocalization::Content(TEXT("Profession.") + Entry.Key.ToString() + TEXT(".Name"), Entry.Value.DisplayName), Party->GetProfessionDetails(Entry.Key));
        }
        Add(OutEntries, EEncyclopediaCategory::Professions, FText::FromString(TEXT("시작 아이템과 스킬")),
            FText::FromString(TEXT("직업에 따라 시작 무기와 보조 장비가 정해집니다. 캐릭터 생성에서 고른 기본 외형은 장비 칸과 가방을 차지하지 않습니다.\n\n장착한 무기로 쓸 수 있는 스킬이 없으면 맨손으로 공격합니다.")));
    }
    else AddError(OutEntries, EEncyclopediaCategory::Professions, NSLOCTEXT("Encyclopedia", "PartyMissing", "직업 정의를 읽지 못했습니다. 콘텐츠 설치 상태를 확인해 주세요."));
    AddStatuses(OutEntries);
    AddFormulas(OutEntries);
    // The win goal and life count come from the Run rules so this entry cannot drift from them.
    // 목표 승수와 목숨 수는 Run 규칙에서 가져오므로 이 항목이 규칙과 어긋나지 않습니다.
    Add(OutEntries, EEncyclopediaCategory::Run, FText::FromString(TEXT("모험의 진행과 저장")), Join({
        FText::Format(FText::FromString(TEXT("여정은 {0}개 구간으로 시작합니다. 상대 파티와의 전투에서 {0}승을 거두면 여정에 성공합니다.")), FText::AsNumber(FRunTargetState::PvpWinGoal)),
        FText::FromString(TEXT("마을에서 퀘스트를 받고 게시판의 세 카드 중 하나를 선택하면 몬스터와 자동으로 전투합니다. 승리하면 파티원이 성장하고 생존자는 HP를 회복합니다. 장비 세 개 중 하나를 고르고 골드도 받습니다.")),
        FText::FromString(TEXT("퀘스트를 마치면 같은 마을로 돌아옵니다. 퀘스트를 받지 않고 출발하면 해당 구간의 몬스터 전투와 보상, 성장 기회를 건너뜁니다.")),
        FText::FromString(TEXT("성문으로 출발하면 상대 파티와 PvP 전투를 합니다. PvP에는 장비나 골드 보상이 없습니다. 마을과 상점 진열은 PvP가 끝난 뒤에 바뀝니다.")),
        FText::Format(FText::FromString(TEXT("시작 목숨은 {0}개입니다. 전멸하면 목숨 하나를 쓰고 전원이 최대 HP와 MP로 부활합니다. PvP에서 지면 마지막 구간을 반복하는 추가 구간이 생깁니다. ")
            TEXT("목숨이 없을 때 전멸하면 여정이 끝납니다.")), FText::AsNumber(FRunTargetState::BaseLives)),
        FText::FromString(TEXT("이어하기는 저장된 진행을 복원합니다. 전투 도중 종료하면 그 전투를 처음부터 다시 합니다."))}));
    Add(OutEntries, EEncyclopediaCategory::Run, FText::FromString(TEXT("장비 상점과 가방")), Join({
        FText::FromString(TEXT("마을 장비 상점은 공통 장비와 이 마을 특산품 중 최대 5개를 진열합니다. 골드로 다시 뽑을 때도 같은 등급 확률을 적용합니다. 주황색 장비는 마을에서 팔지 않습니다.")),
        FText::FromString(TEXT("마을에서 I 키로 가방을 열고 장비를 슬롯에 끌어 놓으세요. 가방의 장비를 우클릭하면 버리거나 생존한 파티원에게 전달할 수 있습니다. 판매는 장비 상점에서만 가능합니다."))}));
    Add(OutEntries, EEncyclopediaCategory::Run, FText::FromString(TEXT("여관·물약·부활")), Join({
        FText::FromString(TEXT("일반 여관에서 휴식은 HP와 MP 일부를, 명상은 MP 전부를, 치료는 HP 전부를 회복합니다. 직접 조작하는 캐릭터가 본인 골드로 이용하며 횟수 제한은 없습니다. 요금은 구간이 올라도 같습니다.")),
        FText::Format(FText::FromString(TEXT("온천은 무료입니다. 캐릭터마다 첫 입욕으로 HP와 MP를 모두 회복합니다. 재입욕할 때마다 최대 HP의 10%를 잃고 다음 전투에서 직접 적중할 때마다 주는 화염 피해가 {0}씩 증가합니다.")), RunTownServices::FireDamagePerStack),
        FText::FromString(TEXT("물약 상점에서 구입한 물약은 전투 밖에서 가방의 물약 탭을 열어 사용하세요. 살아 있는 자신의 캐릭터만 마실 수 있습니다.")),
        FText::FromString(TEXT("파티에 생존자가 있으면 마을에 도착할 때 사망한 파티원이 HP 1로 부활합니다. 목숨은 줄지 않고 MP는 그대로입니다."))}));
    FRunItemRarityProbabilityState ItemProbabilities;
    TArray<FRunTownShopRarity> TownRarities;
    if (RunItemRarityProbabilities::Load(ItemProbabilities, ErrorText) && RunItemRarityProbabilities::LoadTownRarities(TownRarities, ErrorText))
    {
        const auto FormatChances = [&Rules](const FRunItemRarityProbabilityState& Chances)
        {
            TArray<FString> Parts;
            for (const FRunItemRarityProbability& Entry : Chances.Entries)
            {
                if (Entry.ProbabilityBasisPoints == 0) continue;
                const FRunWeaponRarityRule* Rarity = Rules.Rarities.FindByPredicate([&Entry](const FRunWeaponRarityRule& Rule) { return Rule.RarityTag == Entry.RarityTag; });
                const FString Name = Rarity ? RunItemPresentation::RarityName(*Rarity).ToString() : Entry.RarityTag.ToString();
                Parts.Add(FString::Printf(TEXT("%s %g%%"), *Name, Entry.ProbabilityBasisPoints / 100.f));
            }
            return FString::Join(Parts, TEXT(" · "));
        };
        TArray<FString> Lines;
        for (const FRunTownShopRarity& Phase : TownRarities)
        {
            FString Range;
            if (Phase.VisitTag == RunTownLayout::GetVisitTag(1)) Range = TEXT("첫 마을");
            else if (Phase.VisitTag == RunTownLayout::GetVisitTag(2)) Range = TEXT("2~4번째 마을");
            else if (Phase.VisitTag == RunTownLayout::GetVisitTag(5)) Range = TEXT("5~7번째 마을");
            else Range = TEXT("8번째 마을부터");
            Lines.Add(Range + TEXT("  ·  ") + FormatChances(Phase.Probabilities));
        }
        Lines.Add(TEXT("일반 전투 보상  ·  ") + FormatChances(ItemProbabilities));
        const FText DrawRule = FText::FromString(TEXT("칸마다 등급을 먼저 뽑고 같은 등급의 후보 중 하나를 균등하게 뽑습니다. 이미 뽑은 장비는 같은 진열에서 제외합니다. 후보가 없는 등급은 빼고 남은 확률의 비율로 추첨합니다."));
        Add(OutEntries, EEncyclopediaCategory::Run, FText::FromString(TEXT("아이템 등급 확률")), Join({FText::FromString(FString::Join(Lines, TEXT("\n"))), DrawRule}));
    }
    else AddError(OutEntries, EEncyclopediaCategory::Run, ErrorText);
    if (bRulesLoaded && Rules.BalanceVersion == 1)
    {
        for (const FRunWeaponRarityRule& Rarity : Rules.Rarities)
        {
            TArray<FText> Weights;
            for (const FRunSkillRarityWeight& Weight : Rules.SkillRarityWeights)
            {
                if (Weight.EquipmentRarityTag == Rarity.RarityTag) Weights.Add(FText::Format(NSLOCTEXT("Encyclopedia", "GradeWeight", "스킬 {0}: 가중치 {1}"), RunSkillBalance::RarityName(Weight.SkillRarityTag), FText::AsNumber(Weight.Weight)));
            }
            Add(OutEntries, EEncyclopediaCategory::Run, FText::Format(NSLOCTEXT("Encyclopedia", "SkillWeights", "{0} 장비의 스킬 등급 가중치"), RunItemPresentation::RarityName(Rarity)), Join({FText::Join(FText::AsCultureInvariant(TEXT("\n")), Weights), FText::Format(NSLOCTEXT("Encyclopedia", "SkillCount", "장비당 부여 스킬 {0}개. 실제 후보 확률은 장비 종류·태그 조건과 후보별 기본 가중치를 함께 적용합니다. 전투·공식 탭의 선택 확률을 확인하세요."), FText::AsNumber(Rules.SkillCount))}));
        }
    }
    FRunPveDifficultyState Difficulty;
    if (RunPveDifficulty::Load(Difficulty, ErrorText))
    {
        for (const FRunPveDifficultyRule& Rule : Difficulty.Rules)
        {
            TArray<FText> Health;
            const bool bParty = Rule.UsesPartyBudget();
            const FText Scales = FText::Format(FText::FromString(TEXT("속도 ×{0} · 골드 ×{1}")), FText::AsNumber(Rule.SpeedScale), FText::AsNumber(Rule.GoldScale));
            Health.Add(Scales);
            Health.Add(FText::FromString(bParty ? TEXT("파티 인원에 관계없이 적의 총 HP와 공격 위력은 4인 기준입니다.") : TEXT("편성을 나누기 전 가장 튼튼한 적의 HP입니다.")));
            for (int32 Index = 0; Index < Rule.ReferenceHPByGroup.Num(); ++Index)
            {
                const float HP = Rule.ReferenceHPByGroup[Index];
                const FString Row = bParty ? FString::Printf(TEXT("%d구간 · 총 HP %.0f · 편성 보정 전 위력 ×%.2f"), Index + 1, HP * 2.f, Rule.DamageScaleByGroup[Index])
                    : FString::Printf(TEXT("%d구간 · 기준 HP %.0f"), Index + 1, HP);
                Health.Add(FText::FromString(Row));
            }
            const FText Title = FText::Format(FText::FromString(TEXT("PvE 난이도 {0}")), Rule.DisplayName);
            Add(OutEntries, EEncyclopediaCategory::Run, Title, FText::Join(FText::AsCultureInvariant(TEXT("\n")), Health));
        }
    }
    else AddError(OutEntries, EEncyclopediaCategory::Run, ErrorText);
    TArray<FRunMonsterDefinition> Monsters;
    if (RunLevelDesign::LoadMonsterCatalog(Monsters))
    {
        for (const FRunMonsterDefinition& Entry : Monsters)
        {
            if (Entry.Weight <= 0.f) continue;
            const TArray<FSoftObjectPath> Skills = Entry.SkillPaths();
            const FText Name = ProjectALocalization::AssetName(Entry.UnitClass, Entry.DisplayName);
            const FText Stats = FText::Format(NSLOCTEXT("Encyclopedia", "MonsterCombatStats", "기본 HP {0} · 최대 MP {2}\n힘 {3} · 민첩 {1} · 지능 {4}\n실제 PvE HP·속도는 묶음과 선택한 난이도에 따라 달라집니다."),
                FText::AsNumber(Entry.MaxHP),
                FText::AsNumber(Entry.Speed),
                FText::AsNumber(Entry.MaxMP),
                FText::AsNumber(Entry.Strength),
                FText::AsNumber(Entry.Intelligence));
            const int32 MonsterIndex = OutEntries.Num();
            TArray<FText> Details{Stats};
            if (!Entry.ExtraSkill.IsNull()) Details.Add(NSLOCTEXT("Encyclopedia", "MonsterSpellPriority", "사용 가능한 마법을 먼저 시전하고 MP가 부족하면 기본 공격을 사용합니다."));
            for (const FSoftObjectPath& Skill : Skills) Details.Add(SkillDetails(Skill, Rules, bRulesLoaded));
            FEncyclopediaEntry& Monster = Add(OutEntries, EEncyclopediaCategory::Monsters, Name, Join(Details));
            Monster.MonsterId = Entry.MonsterId;
            for (const FSoftObjectPath& SkillPath : Skills)
            {
                const int32* SkillIndex = DefinitionIndices.Find(SkillPath);
                if (!SkillIndex) continue;
                FEncyclopediaEntry& Attack = OutEntries[*SkillIndex];
                Attack.Tags.AddTag(EncyclopediaMonsterSkill);
                Attack.Summary = FText::FromString(TEXT("몬스터 스킬"));
                Attack.MonsterId = Monster.MonsterId;
                Connect(OutEntries, MonsterIndex, *SkillIndex);
            }
        }
    }
    else AddError(OutEntries, EEncyclopediaCategory::Monsters, NSLOCTEXT("Encyclopedia", "MonsterDataError", "몬스터 카탈로그의 파일 또는 열 구성을 읽지 못했습니다."));
}
