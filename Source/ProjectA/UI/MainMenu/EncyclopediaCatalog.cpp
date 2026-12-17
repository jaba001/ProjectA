#include "UI/MainMenu/EncyclopediaCatalog.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatStatusRules.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunSkillBalance.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/TargetRunTypes.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/ProjectALocalization.h"

namespace
{
    FText Join(const TArray<FText>& Parts)
    {
        return FText::Join(FText::AsCultureInvariant(TEXT("\n\n")), Parts);
    }

    FEncyclopediaEntry& Add(TArray<FEncyclopediaEntry>& Entries, EEncyclopediaCategory Category, const FText& Title, const FText& Body)
    {
        return Entries.Add_GetRef({Category, Title, Body, {}});
    }

    void AddError(TArray<FEncyclopediaEntry>& Entries, EEncyclopediaCategory Category, const FText& Reason)
    {
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "DataError", "일부 정보를 불러올 수 없습니다"), Reason);
    }

    FText ProfileName(FName Id)
    {
        const TMap<FName, FText> Names = {{TEXT("Dagger"), NSLOCTEXT("Encyclopedia", "Dagger", "단검")}, {TEXT("Shield"), NSLOCTEXT("Encyclopedia", "Shield", "방패")}, {TEXT("Bow"), NSLOCTEXT("Encyclopedia", "Bow", "활")}, {TEXT("CommonBow"), NSLOCTEXT("Encyclopedia", "Bow", "활")}, {TEXT("Quiver"), NSLOCTEXT("Encyclopedia", "QuiverProfile", "화살통")},
            {TEXT("OneHandedSword"), NSLOCTEXT("Encyclopedia", "OneHandedSword", "한손검")}, {TEXT("TwoHandedSword"), NSLOCTEXT("Encyclopedia", "TwoHandedSword", "양손검")}, {TEXT("DesignTwoHandedSword"), NSLOCTEXT("Encyclopedia", "TwoHandedSword", "양손검")}, {TEXT("StartingStaff"), NSLOCTEXT("Encyclopedia", "Staff", "지팡이")}, {TEXT("DesignStaff"), NSLOCTEXT("Encyclopedia", "DesignStaff", "스태프(양손)")},
            {TEXT("DesignTowerShield"), NSLOCTEXT("Encyclopedia", "TowerShield", "대형 방패(양손)")}, {TEXT("BodyArmor"), NSLOCTEXT("Encyclopedia", "BodyArmorType", "갑옷")}, {TEXT("HandArmor"), NSLOCTEXT("Encyclopedia", "HandArmorType", "장갑")}, {TEXT("HeadArmor"), NSLOCTEXT("Encyclopedia", "HeadArmorType", "투구")}, {TEXT("FootArmor"), NSLOCTEXT("Encyclopedia", "FootArmorType", "신발")}, {TEXT("Accessory"), NSLOCTEXT("Encyclopedia", "AccessoryType", "액세서리")}};
        const FText* Name = Names.Find(Id);
        return Name ? *Name : FText::FromName(Id);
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
        bool bHasFreeze = false;
        bool bHasConfusion = false;
        for (const FCombatStatusApplication& Application : Skill.StatusApplications)
        {
            bHasStun |= Application.Status == ProjectACombatTags::Status_Stunned;
            bHasFreeze |= Application.Status == ProjectACombatTags::Status_Frozen;
            bHasConfusion |= Application.Status == ProjectACombatTags::Status_Confused;
            if (Application.Status != ProjectACombatTags::Status_Stunned && Application.Status != ProjectACombatTags::Status_Frozen && Application.Status != ProjectACombatTags::Status_Confused) Statuses.Add({Application.Status, Application.Value, 0});
        }
        TArray<FText> StatusNames;
        const FText Persistent = CombatStatusRules::Summary(Statuses);
        if (!Persistent.IsEmpty()) StatusNames.Add(Persistent);
        if (bHasStun) StatusNames.Add(NSLOCTEXT("Encyclopedia", "Stun", "스턴"));
        if (bHasFreeze) StatusNames.Add(NSLOCTEXT("Encyclopedia", "Freeze", "빙결"));
        if (bHasConfusion) StatusNames.Add(NSLOCTEXT("Encyclopedia", "Confusion", "혼란"));
        Parts.Add(StatusNames.IsEmpty() ? NSLOCTEXT("Encyclopedia", "NoStatus", "부여 상태이상: 없음. 스킬의 이름이나 연출만으로 상태이상이 생기지는 않습니다.") : FText::Format(NSLOCTEXT("Encyclopedia", "SkillStatuses", "적중 시 부여 상태이상: {0}\n자세한 처리 방식은 상태이상 탭을 확인하세요."), FText::Join(FText::AsCultureInvariant(TEXT(" · ")), StatusNames)));
        return Join(Parts);
    }

    bool ReadMonsterRows(TArray<TArray<FString>>& OutRows)
    {
        FString Csv;
        if (!ProjectACsv::LoadDataCatalog(TEXT("MONSTER_STATS.csv"), Csv)) return false;
        const FCsvParser Parser(MoveTemp(Csv));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        const TConstArrayView<const TCHAR*> Headers = RunLevelDesign::GetMonsterStatsHeaders();
        if (!ProjectACsv::HasExactHeader(Rows, Headers)) return false;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            if (Rows[Index].Num() != Headers.Num()) return false;
            TArray<FString>& Copy = OutRows.AddDefaulted_GetRef();
            for (const TCHAR* Cell : Rows[Index]) Copy.Add(Cell);
        }
        return true;
    }

    void AddStatuses(TArray<FEncyclopediaEntry>& Entries)
    {
        const EEncyclopediaCategory Category = EEncyclopediaCategory::Statuses;
        const CombatStatusRules::FTuning Tuning = CombatStatusRules::FTuning::FromSettings();
        // Pulse and stun seconds come from the auto-battle settings combat reads, so the text cannot drift from the battle.
        // 펄스와 스턴 시간은 전투가 읽는 자동 전투 설정에서 가져오므로 문구가 실제 전투와 어긋나지 않습니다.
        const UProjectAAutoBattleSettings* AutoBattle = GetDefault<UProjectAAutoBattleSettings>();
        const float PulseSeconds = AutoBattle->GetStatusPulseSeconds();
        const FText Pulse = FText::AsNumber(PulseSeconds);
        const FText BurnFormula = FText::AsCultureInvariant(Tuning.BurnDecay == ECombatBurnDecay::HalfFloor ? TEXT("floor(B / 2)") : TEXT("max(0, floor(B / 2) - 1)"));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "StatusRules", "상태이상의 공통 규칙"), Join({
            FText::Format(NSLOCTEXT("Encyclopedia", "StatusRulesPulse", "상태이상은 전투가 시작된 뒤 {0}초마다 오는 상태 펄스에서 처리합니다. 펄스마다 화상·중독 피해를 주고, 지속시간을 줄이고, 예약된 빙결·혼란을 시작하고, 냉각을 속도에 반영합니다. 펄스는 전투 시간에 맞춰 일정하게 오므로 상태를 부여한 직후에 올 수도 있습니다. 스턴만 펄스를 기다리지 않고 적중 즉시 적용됩니다."), Pulse),
            NSLOCTEXT("Encyclopedia", "StatusRulesStack", "화상·중독·출혈·냉각·감전은 다시 적중하면 수치를 더합니다. 출혈·냉각·감전은 남은 지속시간도 갱신합니다. 빙결·혼란은 발동 전에 겹쳐 맞아도 펄스 1회 분량만 예약됩니다. 발동 중에 다시 맞으면 풀리지 않고 펄스 1회 분량 더 이어집니다."),
            NSLOCTEXT("Encyclopedia", "StatusRulesDamage", "상태 피해는 장비의 물리 피해 감소를 받지 않으며 보호막을 먼저 소모합니다. 사망하거나 전투가 끝나면 상태를 제거합니다. 현재 별도의 정화 행동은 없습니다."),
            NSLOCTEXT("Encyclopedia", "StatusRulesSource", "상태이상은 스킬에 실제로 설정된 부여 정보가 있어야 발생합니다. 각 스킬 항목에서 부여 여부와 수치를 확인하세요.")}));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Burn", "화상"), FText::Format(NSLOCTEXT("Encyclopedia", "BurnBody", "상태 펄스마다 현재 화상 B만큼 피해를 줍니다. 이후 B를 감소시키고, 0이면 제거합니다. 같은 펄스에서는 화상을 먼저 처리하고 중독을 처리합니다.\n\n피해 = B\n다음 화상 = {0}\n\n예: 화상 10은 첫 펄스에 10의 피해를 주고, 다음 수치는 {1}입니다."), BurnFormula, FText::AsNumber(CombatStatusRules::NextBurn(10, Tuning.BurnDecay))));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Poison", "중독"), NSLOCTEXT("Encyclopedia", "PoisonBody", "상태 펄스마다 화상 다음에 현재 중독 P만큼 피해를 줍니다. 이후 수치를 1 줄이고, 0이면 제거합니다.\n\n피해 = P\n다음 중독 = max(0, P - 1)\n\n예: 중독 3은 추가 부여가 없으면 펄스마다 3 → 2 → 1의 피해를 줍니다."));
        // A duration of N boundaries survives N pulses and is removed by the next one, the (N + 1)th after the hit.
        // 지속시간 N은 펄스 N회를 넘기고 그다음, 곧 부여 후 (N + 1)번째 펄스에 제거됩니다.
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Bleed", "출혈"), FText::Format(NSLOCTEXT("Encyclopedia", "BleedBody", "출혈 상태를 표시합니다. 부여한 뒤 {0}번째 상태 펄스에 사라집니다. 현재는 추가 피해를 주지 않습니다."), FText::AsNumber(Tuning.BleedingRounds + 1)));
        // Compute the chill example with the combat rule so the text cannot drift from combat.
        // 냉각 예시는 전투 규칙으로 계산해 실제 전투와 어긋나지 않게 합니다.
        TArray<FCombatStatusEntry> ChillExample;
        ChillExample.Add({ProjectACombatTags::Status_Chilled, 3, 0});
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Chill", "냉각"), FText::Format(NSLOCTEXT("Encyclopedia", "ChillBody", "다음 상태 펄스부터 펄스 {0}회({1}초) 동안 속도를 낮춥니다. 전투에서 속도는 근접 스킬의 접근 이동에만 쓰이므로, 냉각된 대상은 근접 공격이 늦게 닿아 다음 행동도 늦어집니다. 스킬 충전 시간은 바뀌지 않습니다.\n\n적용 속도 = min(기본 속도, max({2}, 기본 속도 - 냉각 수치 × {3}))\n기본 속도가 최소값보다 낮아도 속도를 올리지는 않습니다.\n예: 기본 속도 10, 냉각 3이면 속도는 {4}입니다."), FText::AsNumber(Tuning.ChillRounds), FText::AsNumber(Tuning.ChillRounds * PulseSeconds), FText::AsNumber(Tuning.MinimumChilledSpeed), FText::AsNumber(Tuning.ChillSpeedPerPoint), FText::AsNumber(CombatStatusRules::ChilledSpeed(10.f, ChillExample, Tuning))));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Freeze", "빙결"), FText::Format(NSLOCTEXT("Encyclopedia", "FreezeBody", "적중하면 다음 상태 펄스부터 그다음 펄스까지 {0}초 동안 새 행동을 시작하지 못합니다. 이미 접근·시전 중인 행동은 끝까지 진행하며 스킬 충전도 계속됩니다. 적중한 순간 막 시작하려던 행동이 있으면 예약하는 대신 그 행동을 취소합니다. 발동 전에 겹쳐 맞아도 봉쇄는 펄스 1회 분량만 예약됩니다. 빙결 중에 다시 맞으면 풀리지 않고, 다음 상태 펄스에서 끝나는 대신 그다음 펄스까지 {0}초 더 이어집니다. 다음 펄스가 오기 전에 여러 번 맞아도 연장은 1회뿐이며, 연장된 동안 또 맞으면 같은 방식으로 다시 이어집니다."), Pulse));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Stun", "스턴"), FText::Format(NSLOCTEXT("Encyclopedia", "StunBody", "적중한 순간부터 {0}초 동안 새 행동을 시작하지 못합니다. 이미 접근·시전 중인 행동은 끝까지 진행하며 스킬 충전도 계속됩니다. 적중한 순간 막 시작하려던 행동은 취소합니다. 스턴 중에 다시 맞으면 그 시점부터 {0}초로 갱신하며 시간을 더하지는 않습니다."), FText::AsNumber(AutoBattle->GetStunSeconds())));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Confusion", "혼란"), FText::Format(NSLOCTEXT("Encyclopedia", "ConfusionBody", "적중하면 다음 상태 펄스부터 그다음 펄스까지 {0}초 동안 혼란에 빠집니다. 혼란 중에 시작하는 행동은 충전이 끝난 사용 가능한 스킬과 그 스킬의 유효 대상을 무작위로 고릅니다. 고를 수 있는 스킬이나 대상이 없으면 기다립니다. 빙결과 겹치면 행동하지 못한 채 혼란도 함께 지나갑니다. 발동 전에 겹쳐 맞아도 펄스 1회 분량만 예약됩니다. 혼란 중에 다시 맞으면 풀리지 않고, 다음 상태 펄스에서 끝나는 대신 그다음 펄스까지 {0}초 더 이어집니다. 다음 펄스가 오기 전에 여러 번 맞아도 연장은 1회뿐이며, 연장된 동안 또 맞으면 같은 방식으로 다시 이어집니다."), Pulse));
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
            FText::Format(NSLOCTEXT("Encyclopedia", "StatsSpeed", "속도는 민첩 능력치입니다. 전투는 자동으로 진행되어 속도로 행동 순서를 정하지 않으며, 속도는 근접 스킬의 접근 이동만 빠르게 합니다. 근접 스킬은 속도 10이면 스킬에 정해진 이동 속도의 {0}%, 속도 20이면 {1}%, 속도 30이면 {2}%로 움직입니다. 행동 간격은 스킬의 충전 시간이 정하며 행동 시각 공식 항목에서 설명합니다."), MovePercent(10.f), MovePercent(20.f), MovePercent(30.f)),
            FText::Format(NSLOCTEXT("Encyclopedia", "StatsMana", "MP는 스킬을 쓰기 시작할 때 그 스킬의 MP 비용만큼 줄어들고 전투 중에는 회복되지 않습니다. MP가 모자란 스킬은 쓸 수 없어 AI가 다른 스킬이나 기본 타격을 씁니다. 캐릭터의 최대 MP는 지능 × {0}에 장비의 최대 MP 보너스를 더한 값이며, 남은 MP는 다음 전투로 이어집니다. 스킬별 MP 비용은 스킬 탭에서 확인하세요."), FText::AsNumber(RunRecoveryRules::MPPerIntelligence))}));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Damage", "피해와 보호막 공식"), Join({
            NSLOCTEXT("Encyclopedia", "DamagePower", "직접 피해 D는 스킬의 위력에서 시작합니다. 무기 피해를 쓰는 스킬(무기의 기본 타격 등)은 위력 대신 장착 무기의 물리 피해를 쓰고, 마법 스킬은 장착한 장비에 마법 피해가 있으면 위력 대신 그중 가장 높은 값을 씁니다. 여기에 근접 스킬은 힘을, 마법 스킬은 지능을 1점당 1씩 더합니다."),
            NSLOCTEXT("Encyclopedia", "DamageReduction", "마법·속성 피해가 아닌 물리 피해는 대상이 장착한 장비의 물리 피해 감소 합계(최대 90%)만큼 줄어듭니다. 치명타와 확률 명중식은 없으며 실제로 적중한 대상에게만 적용합니다."),
            NSLOCTEXT("Encyclopedia", "DamageFormula", "D = (위력 또는 장비 피해 + 힘·지능 보너스) × (1 - 물리 피해 감소)\n물리 피해 감소는 물리 피해에만 곱합니다.\n\n보호막 흡수 = min(현재 보호막, D)\n남은 보호막 = max(0, 현재 보호막 - D)\n남은 HP = max(0, 현재 HP - max(0, D - 현재 보호막))"),
            NSLOCTEXT("Encyclopedia", "DamageShield", "예: HP 100, 보호막 15에서 피해 25를 받으면 보호막 0, HP 90입니다. 보호막은 다시 받으면 더해지며, 모두 소모되거나 전투가 끝날 때까지 유지됩니다.")}));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Healing", "회복 공식"), NSLOCTEXT("Encyclopedia", "HealingBody", "회복 스킬은 살아 있는 대상에 위력만큼 HP를 더하고 최대 HP에서 제한합니다. 사망자를 회복 스킬로 살릴 수는 없습니다.\n\n회복 후 HP = min(최대 HP, 현재 HP + 회복 위력)\n실제 회복량 = min(회복 위력, 최대 HP - 현재 HP)\n\n예: 최대 HP 100, 현재 HP 90, 회복 25이면 HP 100이며 실제 회복량은 10입니다."));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Timing", "행동 시각 공식"), NSLOCTEXT("Encyclopedia", "TimingBody", "전투가 시작되면 캐릭터의 모든 스킬이 동시에 충전됩니다(충전 5초 스킬은 5초에 완충). 어떤 스킬이든 쓰면 그 캐릭터의 충전이 전부 0이 됩니다. AI는 다친 아군이 있으면 회복·보호막을, 아니면 충전이 가장 긴 공격 스킬을 기다려 씁니다.\n\n발동 시각 = 행동 시작 + 접근 시간 + 선딜\n\n민첩은 근접 스킬의 접근 이동 속도를 높입니다. 투사체나 효과의 판정 대기가 있으면 실제 적중은 발동 이후입니다."));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "ChainFormula", "연쇄 피해와 투사체"), NSLOCTEXT("Encyclopedia", "ChainFormulaBody", "연쇄 최대 대상 수에는 처음 맞은 대상도 포함합니다. 각 도약의 피해 배율은 누적 적용합니다. 거리와 도약 간격은 스킬별 정보를 확인하세요.\n\n도약 k의 피해 = 기본 위력 × 도약 배율^k (첫 대상 k = 0)\n예: 위력 40, 배율 0.5이면 40 → 20 → 10입니다.\n\n고정 속도의 투사체 예상 이동 시간 = 이동 거리 / 투사체 속도\n이 값은 예상치이며 실제 이동·충돌·대상 위치에 따라 적중 시점이 달라집니다."));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "Selection", "장비 부여 스킬의 선택 확률"), NSLOCTEXT("Encyclopedia", "SelectionBody", "장비 종류의 태그 조건, 장비 등급의 스킬 조건, 양수 가중치를 만족한 후보만 부여할 수 있습니다. 새 Run은 적격 후보가 남은 스킬 등급을 먼저 뽑고, 그 등급 안에서 후보를 뽑습니다. 아래 식은 콘텐츠 선택 확률이며 전투 명중 확률이 아닙니다.\n\n등급 확률 = 해당 등급 가중치 / 적격 후보가 남은 등급 가중치 합\n등급 내 후보 확률 = 후보 기본 가중치 / 같은 등급 적격 후보의 기본 가중치 합\n최종 후보 확률 = 등급 확률 × 등급 내 후보 확률\n\n예: 등급 확률 50%, 같은 등급의 후보 가중치 1과 3이면 최종 확률은 12.5%와 37.5%입니다. 중복 없이 여러 개를 부여할 때는 이미 뽑은 후보를 제외하고 다시 계산합니다. 기존 밸런스 버전 0은 등급 추첨 없이 적격 후보의 기본 가중치를 사용합니다."));
        Add(Entries, Category, NSLOCTEXT("Encyclopedia", "PveFormula", "PvE 난이도와 보상 공식"), NSLOCTEXT("Encyclopedia", "PveFormulaBody", "새 Run은 묶음·난이도별 기준 HP를 사용하며 편성에서 가장 높은 기본 HP를 기준으로 나머지 몬스터의 비율을 유지합니다.\n\n최고 체력 몬스터 HP = 해당 묶음·난이도의 기준 HP\n나머지 HP = ceil(기준 HP × 기본 HP / 편성 내 최고 기본 HP)\n속도 = 기본 속도 × 난이도 속도 배율\n골드 = max(1, round(기본 보상 골드 × 난이도 골드 배율))\n\n예: 기본 HP 200과 100인 편성의 기준 HP가 150이면 각각 150과 75입니다. 이전 저장의 곡선 버전 0은 기존 HP 배율을 유지합니다. 상태 피해·감소 공식은 상태이상 탭에 있습니다."));
    }
}

FSoftObjectPath EncyclopediaCatalog::DefaultPartyPath()
{
    return FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
}

void EncyclopediaCatalog::GetSkillPaths(TArray<FSoftObjectPath>& OutPaths)
{
    OutPaths.Reset();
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
        if (!RunContentMigration::IsRemovedSkill(Path)) OutPaths.AddUnique(Path);
    }
    OutPaths.Sort([](const FSoftObjectPath& Left, const FSoftObjectPath& Right) { return Left.ToString() < Right.ToString(); });
}

FText EncyclopediaCatalog::CategoryName(EEncyclopediaCategory Category)
{
    switch (Category)
    {
    case EEncyclopediaCategory::Equipment: return NSLOCTEXT("Encyclopedia", "EquipmentTab", "장비");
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
            {TEXT("Item.Weapon.StaffWand"), NSLOCTEXT("Encyclopedia", "StaffWandType", "지팡이·완드")},
            {TEXT("Item.Weapon.Spellbook"), NSLOCTEXT("Encyclopedia", "SpellbookType", "마법서")},
            {TEXT("Item.Weapon.Shield"), NSLOCTEXT("Encyclopedia", "Shield", "방패")},
            {TEXT("Item.Weapon.Gauntlet"), NSLOCTEXT("Encyclopedia", "GauntletType", "건틀릿")},
            {TEXT("Item.Weapon.Firearm"), NSLOCTEXT("Encyclopedia", "FirearmType", "총기")},
            {TEXT("Item.Weapon.Thrown"), NSLOCTEXT("Encyclopedia", "ThrownType", "투척 무기")},
            {TEXT("Item.Weapon.Explosive"), NSLOCTEXT("Encyclopedia", "ExplosiveType", "폭발물")},
            {TEXT("Item.Weapon.ArrowBolt"), NSLOCTEXT("Encyclopedia", "ArrowBoltType", "화살·볼트")},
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
        for (const TPair<FName, FText>& Type : WornTypes) AddGroup(Type.Value, {FGameplayTag::RequestGameplayTag(Type.Key, false)});
    }
    else
    {
        AddGroup(NSLOCTEXT("Encyclopedia", "MeleeType", "근접·참격"), {FGameplayTag::RequestGameplayTag(TEXT("Attack.Close"), false), ProjectACombatTags::Skill_Shape_Slash});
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
    Add(OutEntries, EEncyclopediaCategory::Equipment, NSLOCTEXT("Encyclopedia", "EquipmentGuide", "장비 종류와 장착"), NSLOCTEXT("Encyclopedia", "EquipmentGuideBody", "아이템 기획 카탈로그의 무기·방어구·액세서리를 안내합니다. 양손 장비는 주 무기와 보조 무기 슬롯을 함께 사용하며 방패는 보조 무기에 장착합니다. 장착 스킬은 해당 장비를 장착한 동안 사용할 수 있습니다.\n\n현재 전투에 적용되는 값: 물리·마법 피해, 물리 피해 감소(합계 최대 90%), 최대 HP·힘·민첩·지능·최대 MP 보너스, 장착 스킬, 화살통 탄약.\n\n각 장비의 '효과'에 적힌 고유 효과(흡혈·반사·조건부 보너스 등)는 기획 문구이며 전투 반영은 순차적으로 적용할 예정입니다."));
    TArray<FRunItemDefinition> Items;
    if (RunItemShopCatalog::Load(Items, ErrorText))
    {
        for (const FRunEquipmentProfile& Profile : URunEquipmentCatalog::Get().Profiles)
        {
            TArray<FText> Members;
            FText Description;
            FGameplayTagContainer MemberTags;
            for (const FRunItemDefinition& Item : Items)
            {
                if (URunEquipmentCatalog::Get().ResolveProfile(Item) != &Profile) continue;
                Members.Add(RunItemPresentation::Name(Item, Rules.Rarities));
                MemberTags.AppendTags(Item.Tags);
                // A type entry shows only profile-wide slot text; per-item weapon damage stays on each item entry.
                // 종류 항목은 프로필 공통 장착 문구만 보여 주며 아이템별 무기 피해량은 각 아이템 항목에 둡니다.
                if (Description.IsEmpty()) Description = RunItemPresentation::EquipmentSlotDescription(Item);
            }
            if (!Members.IsEmpty()) Add(OutEntries, EEncyclopediaCategory::Equipment, FText::Format(NSLOCTEXT("Encyclopedia", "EquipmentType", "종류: {0}"), ProfileName(Profile.ProfileId)), Join({Description, FText::Join(FText::AsCultureInvariant(TEXT("\n")), Members)})).Tags = MemberTags;
        }
        for (const FRunItemDefinition& Item : Items)
        {
            // Design items show their authored numbers, skills, effect and drawback in reading order.
            // 기획 아이템은 작성된 수치·스킬·효과·단점을 읽는 순서대로 보여 줍니다.
            if (const FRunItemDesignEntry* Design = RunItemCatalog::FindEntry(Item.ItemId))
            {
                TArray<FText> Sections;
                Sections.Add(FText::Format(NSLOCTEXT("Encyclopedia", "DesignHeader", "{0} · {1} · {2} {3}\n가격 {4} G · 획득 {5}"), FText::FromString(Design->Rarity), FText::FromString(Design->EquipmentType), FText::FromString(Design->Slot), FText::FromString(Design->Hands), FText::AsNumber(Design->Price), FText::FromString(Design->Acquisition)));
                Sections.Add(RunItemPresentation::DesignStats(Item));
                TArray<FText> SkillNames;
                for (const FSoftObjectPath& Path : EquipmentCombatRules::GetIntrinsicSkills(Item.Tags))
                {
                    if (!Item.FixedSkills.Contains(Path)) SkillNames.Add(FText::Format(NSLOCTEXT("Encyclopedia", "IntrinsicSkill", "• [기본] {0}"), RunItemPresentation::SkillName(Cast<USkillDefinitionDataAsset>(Path.TryLoad()))));
                }
                for (const FSoftObjectPath& Path : Item.FixedSkills) SkillNames.Add(FText::Format(NSLOCTEXT("Encyclopedia", "FixedSkill", "• {0}"), RunItemPresentation::SkillName(Cast<USkillDefinitionDataAsset>(Path.TryLoad()))));
                const FText DesignedSkills = Design->Skills.IsEmpty() || Design->Skills == TEXT("-") ? FText::GetEmpty() : FText::Format(NSLOCTEXT("Encyclopedia", "DesignedSkills", "\n기획 스킬: {0}"), FText::FromString(Design->Skills));
                Sections.Add(FText::Format(NSLOCTEXT("Encyclopedia", "DesignSkills", "■ 장착 스킬\n{0}{1}"), SkillNames.IsEmpty() ? NSLOCTEXT("Encyclopedia", "NoDesignSkills", "• 없음") : FText::Join(FText::AsCultureInvariant(TEXT("\n")), SkillNames), DesignedSkills));
                if (!Design->Effect.IsEmpty()) Sections.Add(FText::Format(NSLOCTEXT("Encyclopedia", "DesignEffect", "■ 효과\n{0}"), FText::FromString(Design->Effect)));
                if (!Design->Drawback.IsEmpty() && Design->Drawback != TEXT("-")) Sections.Add(FText::Format(NSLOCTEXT("Encyclopedia", "DesignDrawback", "■ 단점\n{0}"), FText::FromString(Design->Drawback)));
                TArray<FText> Traits;
                if (!Design->Element.IsEmpty() && Design->Element != TEXT("-")) Traits.Add(FText::Format(NSLOCTEXT("Encyclopedia", "DesignElement", "속성 {0}"), FText::FromString(Design->Element)));
                if (!Design->Status.IsEmpty() && Design->Status != TEXT("-")) Traits.Add(FText::Format(NSLOCTEXT("Encyclopedia", "DesignStatus", "상태이상 {0}"), FText::FromString(Design->Status)));
                if (!Design->BuildAxis.IsEmpty() && Design->BuildAxis != TEXT("-")) Traits.Add(FText::Format(NSLOCTEXT("Encyclopedia", "DesignBuild", "빌드 {0}"), FText::FromString(Design->BuildAxis)));
                if (!Traits.IsEmpty()) Sections.Add(FText::Join(FText::AsCultureInvariant(TEXT(" · ")), Traits));
                Sections.Add(RunItemPresentation::EquipmentDescription(Item));
                Add(OutEntries, EEncyclopediaCategory::Equipment, Item.DisplayName, Join(Sections)).Tags = Item.Tags;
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
            Add(OutEntries, EEncyclopediaCategory::Equipment, RunItemPresentation::Name(Item, Rules.Rarities), Join({FText::Format(NSLOCTEXT("Encyclopedia", "EquipmentStats", "가격 {0} G · 등급 {1}"), FText::AsNumber(Item.Price), Grade), RunItemPresentation::EquipmentDescription(Item), FText::Format(NSLOCTEXT("Encyclopedia", "Candidates", "부여 가능 스킬\n{0}"), SkillList)})).Tags = Item.Tags;
        }
    }
    else AddError(OutEntries, EEncyclopediaCategory::Equipment, ErrorText);
    bool bSkillLoadFailed = false;
    for (const FSoftObjectPath& Path : SkillPaths)
    {
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.ResolveObject());
        if (Skill && !RunContentMigration::IsRemovedSkillId(Skill->SkillId))
        {
            FCombatRoundSkill Definition;
            FText ClassificationError;
            const bool bResolved = Skill->ResolveRoundSkill(Definition, ClassificationError);
            Add(OutEntries, EEncyclopediaCategory::Skills, RunItemPresentation::SkillName(Skill), SkillDetails(Path, Rules, bRulesLoaded)).Tags = bResolved ? Definition.EffectTags : Skill->RoundDefinition.EffectTags;
        }
        else
        {
            // Log each unreadable skill so developers can see which asset failed.
            // 어떤 스킬 애셋이 실패했는지 개발자가 알 수 있도록 각각 로그로 남깁니다.
            UE_LOG(LogProjectA, Warning, TEXT("[EncyclopediaCatalog] Skill definition could not be read: %s"), *Path.ToString());
            bSkillLoadFailed = true;
        }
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
        Add(OutEntries, EEncyclopediaCategory::Professions, NSLOCTEXT("Encyclopedia", "StartingLoadout", "새 캐릭터의 시작 스킬"), NSLOCTEXT("Encyclopedia", "StartingLoadoutBody", "직업 상세는 직업 전투 클래스의 기본 능력과 스킬을 설명합니다. 새 Run에서 만든 캐릭터는 공통 맨손 스킬로 시작하며, 실제 스킬은 습득하거나 장비를 장착하여 늘립니다. 직업의 기본 전투 클래스 장착과 새 Run의 시작 장착은 구분합니다."));
    }
    else AddError(OutEntries, EEncyclopediaCategory::Professions, NSLOCTEXT("Encyclopedia", "PartyMissing", "직업 정의를 읽지 못했습니다. 콘텐츠 설치 상태를 확인해 주세요."));
    AddStatuses(OutEntries);
    AddFormulas(OutEntries);
    // The win goal and life count come from the Run rules so this entry cannot drift from them.
    // 목표 승수와 목숨 수는 Run 규칙에서 가져오므로 이 항목이 규칙과 어긋나지 않습니다.
    Add(OutEntries, EEncyclopediaCategory::Run, NSLOCTEXT("Encyclopedia", "RunFlow", "모험의 진행과 저장"), Join({
        FText::Format(NSLOCTEXT("Encyclopedia", "RunFlowRoute", "기본 Run은 마을과 전투를 오가는 {0}묶음으로 시작하며 Snapshot PvP에서 {0}승을 거두면 끝납니다. 묶음마다 마을의 퀘스트 NPC에게 몬스터 토벌(PvE)을 받아 퀘스트 게시판의 세 난이도 중 하나를 골라 싸우고, 같은 마을로 돌아와 정비한 뒤 출발 지점에서 Snapshot PvP 전투로 떠납니다."), FText::AsNumber(FRunTargetState::PvpWinGoal)),
        NSLOCTEXT("Encyclopedia", "RunFlowQuest", "PvE에서 이기면 파티원이 성장하고 생존자가 HP를 회복하며 아이템 세 개 중 하나와 골드를 받습니다. 퀘스트를 받지 않고 출발하면 그 PvE를 전투·보상·성장 없이 건너뛰고 바로 PvP로 갑니다. Snapshot PvP 전투에는 보상이 없습니다. 마을과 상점 진열은 PvP 전투를 치른 뒤에 바뀌며 퀘스트를 다녀오는 동안에는 그대로 유지됩니다."),
        FText::Format(NSLOCTEXT("Encyclopedia", "RunFlowLives", "기본 목숨은 {0}개입니다. 전멸하면 목숨 1개를 잃고 전원이 최대 HP·MP로 부활합니다. 이때 진 PvE는 보상과 성장 없이, 진 PvP는 승수 없이 넘어가며 진 PvP마다 마지막 묶음을 반복하는 추가 구간이 경로 끝에 하나 생깁니다. 목숨이 없을 때 전멸하면 Run이 끝납니다. 남은 목숨과 PvP 승수는 보유 골드 아래에 표시됩니다."), FText::AsNumber(FRunTargetState::BaseLives)),
        NSLOCTEXT("Encyclopedia", "RunFlowCombat", "전투는 자동으로 진행되며 파티원과 적 모두 AI가 행동합니다. 마을에서는 상점 건물과 퀘스트 NPC, 출발 지점을 선택해 이용합니다."),
        NSLOCTEXT("Encyclopedia", "RunFlowSave", "이어하기는 저장된 진행과 생성 결과를 복원합니다. 전투 도중에 종료하면 그 전투를 처음부터 다시 합니다.")}));
    Add(OutEntries, EEncyclopediaCategory::Run, NSLOCTEXT("Encyclopedia", "Shops", "장비·스킬 상점"), NSLOCTEXT("Encyclopedia", "ShopsBody", "장비 상점에서는 가격과 장착 위치, 부여 스킬을 확인하고 골드로 구매합니다. 기본 상점은 5개 상품을 진열하고 전문 상점은 조건에 맞는 상품을 최대 5개 진열합니다. 재추첨은 화면에 표시된 비용을 지불하며 기존 구매를 되돌리지 않습니다.\n\n새 기본 Run에서는 장비에 부여된 스킬을 사용하며 스킬 상점을 제시하지 않습니다. 이전 Run·명시적인 시험 구성·개발 협동의 스킬 상점은 후보를 선택해 스킬을 습득하는 기존 방식을 유지합니다. 실제 방문의 상품·가격·부여 스킬·비용은 방문 화면에 표시된 저장 결과가 기준입니다."));
    Add(OutEntries, EEncyclopediaCategory::Run, NSLOCTEXT("Encyclopedia", "Recovery", "회복·부활·소모품"), NSLOCTEXT("Encyclopedia", "RecoveryBody", "회복은 살아 있는 파티원의 HP를 보충하고 부활은 사망한 파티원을 되살립니다. 비용과 회복량은 해당 방문의 화면에서 확인합니다.\n\n회복 소모품은 수량을 따로 보관하며, 스킬로 회복할 때 실제 행동 비용과 수량을 함께 확인합니다. 소모품을 무제한 보유 스킬과 같은 것으로 취급하지 않습니다. 회복 공식과 최대 HP 제한은 전투·공식 탭을 확인하세요."));
    FRunItemRarityProbabilityState ItemProbabilities;
    if (RunItemRarityProbabilities::Load(ItemProbabilities, ErrorText))
    {
        TArray<FText> Probabilities;
        for (const FRunItemRarityProbability& Probability : ItemProbabilities.Entries)
        {
            const FRunWeaponRarityRule* Rarity = Rules.Rarities.FindByPredicate([&Probability](const FRunWeaponRarityRule& Entry) { return Entry.RarityTag == Probability.RarityTag; });
            const FText Name = Rarity ? RunItemPresentation::RarityName(*Rarity) : FText::FromName(Probability.RarityTag.GetTagName());
            Probabilities.Add(FText::Format(NSLOCTEXT("Encyclopedia", "GradeProbability", "{0}: {1}%"), Name, FText::AsNumber(Probability.ProbabilityBasisPoints / 100.f)));
        }
        Add(OutEntries, EEncyclopediaCategory::Run, NSLOCTEXT("Encyclopedia", "ItemProbabilities", "아이템 등급 확률"), Join({FText::Join(FText::AsCultureInvariant(TEXT("\n")), Probabilities), NSLOCTEXT("Encyclopedia", "ItemProbabilitiesBody", "먼저 등급을 뽑고 해당 등급의 적격 아이템을 균등하게 뽑습니다. 해당 방문에서 후보가 없는 등급은 제외하고 남은 등급의 가중치 비율을 사용합니다. 중복을 허용하지 않는 진열에서는 이미 뽑은 아이템을 다음 추첨에서 제외합니다.\n\n실제 등급 확률 = 해당 등급의 기본 확률 / 후보가 남은 등급의 기본 확률 합") }));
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
            for (int32 Index = 0; Index < Rule.ReferenceHPByGroup.Num(); ++Index) Health.Add(FText::Format(NSLOCTEXT("Encyclopedia", "GroupHealth", "묶음 {0}: 기준 HP {1}"), FText::AsNumber(Index + 1), FText::AsNumber(Rule.ReferenceHPByGroup[Index])));
            Add(OutEntries, EEncyclopediaCategory::Run, FText::Format(NSLOCTEXT("Encyclopedia", "DifficultyTitle", "PvE 난이도: {0}"), ProjectALocalization::Content(TEXT("Difficulty.") + Rule.DifficultyTag.ToString() + TEXT(".Name"), Rule.DisplayName)), Join({FText::Format(NSLOCTEXT("Encyclopedia", "DifficultyScales", "속도 ×{0} · 골드 ×{1}\n이전 HP 곡선 버전 0의 HP 배율 ×{2}"), FText::AsNumber(Rule.SpeedScale), FText::AsNumber(Rule.GoldScale), FText::AsNumber(Rule.HPScale)), FText::Join(FText::AsCultureInvariant(TEXT("\n")), Health)}));
        }
    }
    else AddError(OutEntries, EEncyclopediaCategory::Run, ErrorText);
    TArray<TArray<FString>> Monsters;
    if (ReadMonsterRows(Monsters))
    {
        for (const TArray<FString>& Row : Monsters)
        {
            const FSoftObjectPath SkillPath(Row[RunLevelDesign::MonsterStatsColumn::Skill]);
            Add(OutEntries, EEncyclopediaCategory::Monsters, ProjectALocalization::AssetName(FSoftObjectPath(Row[RunLevelDesign::MonsterStatsColumn::UnitClass]), FText::FromString(Row[RunLevelDesign::MonsterStatsColumn::Name])), Join({FText::Format(NSLOCTEXT("Encyclopedia", "MonsterStatsMP", "기본 HP {0} · 속도 {1}\n최대 MP {2} · 이동거리 {3}타일\n실제 PvE HP·속도는 묶음과 선택한 난이도에 따라 달라집니다."), FText::AsCultureInvariant(Row[RunLevelDesign::MonsterStatsColumn::MaxHP]), FText::AsCultureInvariant(Row[RunLevelDesign::MonsterStatsColumn::Speed]), FText::AsCultureInvariant(Row[RunLevelDesign::MonsterStatsColumn::MaxMP]), FText::AsCultureInvariant(Row[RunLevelDesign::MonsterStatsColumn::MoveRange])), SkillDetails(SkillPath, Rules, bRulesLoaded)}));
        }
    }
    else AddError(OutEntries, EEncyclopediaCategory::Monsters, NSLOCTEXT("Encyclopedia", "MonsterDataError", "몬스터 카탈로그의 파일 또는 열 구성을 읽지 못했습니다."));
}
