#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "GAS/CombatGameplayTags.h"

namespace CombatSkillVariantTests
{
    TArray<FRunEquipmentVisual> Equipment(std::initializer_list<const TCHAR*> Names)
    {
        TArray<FRunEquipmentVisual> Result;
        for (const TCHAR* Tag : Names) Result.AddDefaulted_GetRef().ItemTags.AddTag(FGameplayTag::RequestGameplayTag(FName(Tag)));
        return Result;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatSlashVariantTest, "ProjectA.Combat.Round.Variants.Slash", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatSlashVariantTest::RunTest(const FString& Parameters)
{
    using CombatSkillVariantTests::Equipment;
    const FSoftObjectPath Asset(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/DrGame/SlashHitVFX/DA_DrGame_SlashHitVFX_Slash_CurvedSword.DA_DrGame_SlashHitVFX_Slash_CurvedSword"));
    FCombatRoundSkill Source;
    Source.SkillId = TEXT("Sweep");
    Source.MPCost = 3;
    Source.CooldownSeconds = 1.f;
    const auto Resolve = [this, &Asset, &Source](std::initializer_list<const TCHAR*> Names)
    {
        TArray<FRunEquipmentVisual> Gear = Equipment(Names);
        Gear.Append(Equipment({TEXT("Item.Active.Sweep")}));
        FCombatRoundSkill Skill = Source;
        TestTrue(TEXT("장검의 원본 액션 매핑"), CombatSkillVariants::Resolve(Skill, Asset, Gear, 2));
        TestEqual(TEXT("참격 변형 후에도 원본의 MP 비용 유지"), Skill.MPCost, Source.MPCost);
        TestTrue(TEXT("원본과 실행 식별자 유지"), Skill.SkillId == Source.SkillId && CombatRoundRules::IsValidSkill(Skill));
        TestFalse(TEXT("같은 옵션 중복 적용 방지"), CombatSkillVariants::Resolve(Skill, Asset, Gear, 2));
        return Skill;
    };
    const auto Check = [this](const FCombatRoundSkill& Skill, float Cm, float Angle, float Width, float Scale, float Charge, int32 Minimum)
    {
        TestTrue(TEXT("길이"), FMath::IsNearlyEqual(Skill.Variant.LengthCm, Cm, 0.001f));
        TestTrue(TEXT("전체각"), FMath::IsNearlyEqual(Skill.Variant.AngleDegrees, Angle, 0.001f));
        TestTrue(TEXT("전체 폭"), FMath::IsNearlyEqual(Skill.Variant.WidthCm, Width, 0.001f));
        TestTrue(TEXT("최종 배율"), FMath::IsNearlyEqual(Skill.Variant.PowerScale, Scale, 0.0001f));
        TestTrue(TEXT("충전"), FMath::IsNearlyEqual(Skill.CooldownSeconds, Charge, 0.001f));
        TestEqual(TEXT("최소 적 수"), Skill.Variant.MinimumTargets, Minimum);
    };
    const FCombatRoundSkill Basic = Resolve({});
    Check(Basic, 250.f, 100.f, 0.f, 0.8f, 1.17f, 2);
    Check(Resolve({TEXT("Item.Slash.WideBlade"), TEXT("Item.Slash.Reach")}), 220.f, 175.f, 0.f, 0.6336f, 1.17f, 2);
    Check(Resolve({TEXT("Item.Slash.LongBlade"), TEXT("Item.Slash.FangSeal")}), 350.f, 39.f, 0.f, 1.12f, 1.17f, 1);
    Check(Resolve({TEXT("Item.Slash.LongBlade"), TEXT("Item.Slash.Counterweight")}), 420.f, 65.f, 0.f, 0.96f, 1.97f, 2);
    const FCombatRoundSkill Circle = Resolve({TEXT("Item.Slash.Mill"), TEXT("Item.Slash.Counterweight"), TEXT("Item.Slash.Reach")});
    Check(Circle, 300.f, 360.f, 0.f, 0.6336f, 1.97f, 2);
    const FCombatRoundSkill Line = Resolve({TEXT("Item.Slash.Furrow"), TEXT("Item.Slash.Reach")});
    Check(Line, 500.f, 0.f, 160.f, 0.88f, 1.17f, 2);
    const FCombatRoundSkill Wind = Resolve({TEXT("Item.Slash.WindEdge"), TEXT("Item.Slash.Counterweight"), TEXT("Item.Slash.FangSeal")});
    Check(Wind, 500.f, 0.f, 24.f, 0.64f, 1.17f, 2);
    TestTrue(TEXT("검기는 원본 힘 산식 사용"), Wind.Variant.OriginalTags.HasTag(ProjectACombatTags::Skill_Attack_Melee));
    TestFalse(TEXT("검기는 근접 반격에서 제외"), Wind.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee));
    TestEqual(TEXT("검기 관통"), Wind.Variant.PierceCount, 1);
    const TArray<FCombatRoundSkill> Catalog = { Source, Basic };
    TestTrue(TEXT("공유 스킬 격리"), CombatSkillVariants::Find(Catalog, Source.SkillId, 1) == &Catalog[0]);
    TestTrue(TEXT("장착자 고유 판정"), CombatSkillVariants::Find(Catalog, Source.SkillId, 2) == &Catalog[1]);
    using CombatSkillVariants::Intersects;
    TestTrue(TEXT("캡슐 끝과 바깥 원호가 닿음"), Intersects(Basic.Variant, FVector(280, 0, 0), 30.f, 80.f));
    TestFalse(TEXT("부채꼴 후방 제외"), Intersects(Basic.Variant, FVector(-100, 0, 0), 30.f, 80.f));
    TestFalse(TEXT("부채꼴 측면 제외"), Intersects(Basic.Variant, FVector(55, 175, 0), 30.f, 80.f));
    TestTrue(TEXT("회전 베기 후방 포함"), Intersects(Circle.Variant, FVector(-290, 0, 0), 30.f, 80.f));
    TestFalse(TEXT("수직 분리"), Intersects(Circle.Variant, FVector(0, 0, 220), 30.f, 80.f));
    TestTrue(TEXT("직선 폭 경계"), Intersects(Line.Variant, FVector(500, 110, 0), 30.f, 80.f));
    TestFalse(TEXT("직선 모서리 바깥"), Intersects(Line.Variant, FVector(530, 110, 0), 30.f, 80.f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatProjectileVariantTest, "ProjectA.Combat.Round.Variants.Projectile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatProjectileVariantTest::RunTest(const FString& Parameters)
{
    const auto MakeShot = [](std::initializer_list<const TCHAR*> Tags)
    {
        FCombatRoundSkill Skill;
        Skill.SkillId = TEXT("Shot");
        Skill.Kind = ECombatRoundSkillKind::Projectile;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Projectile);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
        Skill.AmmoCost = 2;
        CombatSkillVariants::ApplyModifiers(Skill, CombatSkillVariantTests::Equipment(Tags), 2);
        return Skill;
    };
    const auto Multiple = MakeShot({TEXT("Item.Variant.Pair"), TEXT("Item.Variant.Volley"), TEXT("Item.Variant.Fan")});
    TestEqual(TEXT("장비 추가탄 2발 상한"), Multiple.Variant.ProjectileCount, 3);
    TestEqual(TEXT("추가 탄약 비용 없음"), Multiple.AmmoCost, 2);
    const auto Converted = MakeShot({TEXT("Item.Variant.Pierce"), TEXT("Item.Variant.Reed"), TEXT("Item.Variant.Branch")});
    TestEqual(TEXT("전환 후 관통 제거"), Converted.Variant.PierceCount, 0);
    TestEqual(TEXT("전환 후 연쇄 2회"), Converted.Variant.ChainCount, 2);
    // The thrown-blade option reaches only physical projectiles that spend no ammunition.
    // 던지는 칼날 옵션은 탄약을 쓰지 않는 물리 투사체에만 적용됩니다.
    const auto MakeThrow = [](FGameplayTag Kind, int32 Ammo)
    {
        FCombatRoundSkill Skill;
        Skill.Kind = ECombatRoundSkillKind::Projectile;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Projectile);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
        Skill.EffectTags.AddTag(Kind);
        Skill.AmmoCost = Ammo;
        CombatSkillVariants::ApplyModifiers(Skill, CombatSkillVariantTests::Equipment({TEXT("Item.Variant.Silk")}), 2);
        return Skill;
    };
    const FCombatRoundSkill Blade = MakeThrow(ProjectACombatTags::Skill_Element_Physical, 0);
    TestEqual(TEXT("던지는 칼날 관통 +1"), Blade.Variant.PierceCount, 1);
    TestFalse(TEXT("관통하는 칼날은 주 대상만 맞히지 않음"), Blade.bTargetOnly);
    TestEqual(TEXT("화살은 칼날 관통 제외"), MakeThrow(ProjectACombatTags::Skill_Element_Physical, 1).Variant.PierceCount, 0);
    TestEqual(TEXT("마법 투사체는 칼날 관통 제외"), MakeThrow(ProjectACombatTags::Skill_Attack_Magic, 0).Variant.PierceCount, 0);
    const auto Area = MakeShot({TEXT("Item.Variant.VolleyArc"), TEXT("Item.Variant.Pair"), TEXT("Item.Variant.Monsoon"), TEXT("Item.Slash.Reach")});
    TestTrue(TEXT("탄약 지점 공격 유효"), CombatRoundRules::IsValidSkill(Area));
    TestTrue(TEXT("지대 전환 후 최종 범위"), Area.Variant.bPersistentArea && FMath::IsNearlyEqual(Area.Variant.LengthCm, 225.f));
    TestTrue(TEXT("직사 감산 제외"), FMath::IsNearlyEqual(Area.Variant.PowerScale, 0.495f, 0.0001f));
    TestEqual(TEXT("직사 추가탄 제외"), Area.Variant.ProjectileCount, 1);
    FCombatRoundSkill Fire;
    Fire.Kind = ECombatRoundSkillKind::Projectile;
    Fire.Approach = ECombatRoundApproach::None;
    Fire.MPCost = 2;
    Fire.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Magic);
    Fire.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
    Fire.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Projectile);
    const auto Robe = CombatSkillVariantTests::Equipment({TEXT("Item.Variant.VolleyArc"), TEXT("Item.Variant.StarRobe")});
    FCombatRoundSkill Free = Fire;
    Free.MPCost = 0;
    CombatSkillVariants::ApplyModifiers(Fire, Robe, 1);
    CombatSkillVariants::ApplyModifiers(Free, Robe, 2);
    TestTrue(TEXT("MP를 쓰는 곡사만 반경 20% 증가"), FMath::IsNearlyEqual(Fire.Variant.LengthCm, 216.f, 0.001f));
    TestTrue(TEXT("무료 곡사 반경 유지"), FMath::IsNearlyEqual(Free.Variant.LengthCm, 180.f, 0.001f));
    return true;
}

#endif
