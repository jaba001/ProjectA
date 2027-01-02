#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Components/CapsuleComponent.h"
#include "Tests/ProjectATestWorld.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunWeaponActives.h"
#include "Misc/AutomationTest.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunWeaponActiveCatalogTest, "ProjectA.Run.WeaponActives.Catalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunWeaponActiveCatalogTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!RunItemCatalog::Load(Items, nullptr, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    const TSet<FName> BasicSkills =
    {
        TEXT("Skill.Active.Strike"), TEXT("Skill.Active.Twin"), TEXT("Skill.Active.Brand"), TEXT("Skill.Active.GuardHit"),
        TEXT("Skill.Active.Shot"), TEXT("Skill.Active.BowBash"), TEXT("Skill.Active.Bolt"), TEXT("Skill.Active.StaffStrike"),
        TEXT("Skill.Active.NeonPistol"), TEXT("Skill.Active.AlloyBurst"), TEXT("Skill.Active.NeonSniper")
    };
    TSet<FName> Seen;
    TSet<FName> AreaSkills;
    int32 Count = 0;
    for (const FRunItemDefinition& Item : Items)
    {
        const auto Preview = RunWeaponActives::Preview(Item.Tags);
        TArray<FSoftObjectPath> Assets;
        RunWeaponActives::CollectPresentationAssets(Item.Tags, Assets);
        const int32 AssetCount = Assets.Num();
        RunWeaponActives::CollectPresentationAssets(Item.Tags, Assets);
        TestEqual(TEXT("같은 무기 연출은 한 번만 준비"), Assets.Num(), AssetCount);
        if (Preview.IsEmpty()) continue;
        ++Count;
        const FString Id = Item.ItemId.ToString();
        for (const RunWeaponActives::FPreview& Detail : Preview)
        {
            const FString Label = Id + TEXT(" · ") + Detail.Name.ToString();
            TestTrue(*Label, !Detail.Asset.IsNull() && Assets.Contains(Detail.Asset));
            const FString Values = Detail.Values.ToString();
            const FString Description = Detail.Condition.ToString();
            TestFalse(*Label, Description.IsEmpty());
            TestTrue(*Label, Values.Contains(TEXT("\n선딜 ")) && Values.Contains(TEXT(" · 충전 ")));
            const FName SkillId = Detail.Tag.GetTagName();
            if (SkillId == TEXT("Skill.Active.Cleave")) TestTrue(*Label, Description.Contains(TEXT("140%")) && Description.Contains(TEXT("폭 +30%")));
            if (SkillId == TEXT("Skill.Active.BloodEdge")) TestTrue(*Label, Values.Contains(TEXT("출혈 3")) && Description.Contains(TEXT("+20%")));
            if (SkillId == TEXT("Skill.Active.Fire")) TestTrue(*Label, Values.Contains(TEXT("화상 4")) && Description.Contains(TEXT("35%")));
            if (SkillId == TEXT("Skill.Active.GuardHit")) TestTrue(*Label, Values.Contains(TEXT("1%당 위력 0.5")));
            if (SkillId == TEXT("Skill.Active.Ward")) TestTrue(*Label, Values.Contains(TEXT("보호막 12")));
            if (SkillId == TEXT("Skill.Active.Heal")) TestTrue(*Label, Values.Contains(TEXT("HP 회복 18")));
            if (SkillId == TEXT("Skill.Active.Venom")) TestTrue(*Label, Values.Contains(TEXT("중독 2")) && Description.Contains(TEXT("중독 1")));
        }
        FRunEquipmentVisual Main;
        Main.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
        Main.WeaponSkillAssets = Item.FixedSkills;
        Main.ItemTags = Item.Tags;
        Main.Armor = Item.Armor;
        TArray<FRunEquipmentVisual> Equipment = {Main};
        const bool bDagger = Item.Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
        for (int32 TestIndex = 0; TestIndex < (bDagger ? 2 : 1); ++TestIndex)
        {
            if (TestIndex == 1)
            {
                Equipment.Add(Main);
                Equipment[1].SlotTag = URunEquipmentCatalog::GetWeaponSlot(1);
            }
            FCombatRoundUnitView Unit;
            Unit.UnitId = 5;
            TArray<FCombatRoundSkill> Skills;
            TSet<FSoftObjectPath> Replaced;
            if (!RunWeaponActives::Append(Equipment, Unit, Skills, Replaced, Error))
            {
                AddError(Id + TEXT(" · ") + Error.ToString());
                continue;
            }
            TestTrue(*Id, !Skills.IsEmpty() && Skills.Num() == Unit.SkillIds.Num());
            bool bBasic = false;
            for (const FSoftObjectPath& Asset : Item.FixedSkills) TestTrue(*Id, Replaced.Contains(Asset));
            for (const FCombatRoundSkill& Skill : Skills)
            {
                Seen.Add(Skill.SkillId);
                const FString Label = Id + TEXT(" · ") + Skill.Name.ToString();
                TestEqual(Label + TEXT(" 기본기만 MP 소모 없음"), Skill.MPCost == 0, BasicSkills.Contains(Skill.SkillId));
                const auto* Detail = Preview.FindByPredicate([&Skill](const RunWeaponActives::FPreview& Row) { return Row.Tag.GetTagName() == Skill.SkillId; });
                if (!TestNotNull(Label, Detail)) continue;
                const FString Values = Detail->Values.ToString();
                const auto Equipped = RunWeaponActives::PreviewEquipped(Skill);
                TestTrue(Label + TEXT(" 장착한 액티브 식별"), Equipped.Tag == Detail->Tag && Equipped.Asset == Detail->Asset);
                const FString Stats = Equipped.Values.ToString();
                TestTrue(Label + TEXT(" 장착 선딜과 충전"), Stats.Contains(FString::Printf(TEXT("\n선딜 %g초 · 충전 %g초"), Skill.WindupSeconds, Skill.CooldownSeconds)));
                if (Skill.MPCost > 0) TestTrue(Label + TEXT(" MP 비용 표시"), Values.Contains(FString::Printf(TEXT("MP %d"), Skill.MPCost)));
                else TestFalse(Label + TEXT(" 무료 기본기 비용 생략"), Values.Contains(TEXT("MP ")));
                if (Skill.Kind == ECombatRoundSkillKind::Projectile && Skill.AmmoCost > 0)
                {
                    TestEqual(Id + TEXT(" 화살 기본 속도"), Skill.ProjectileSpeed, 2100.f);
                    TestTrue(Id + TEXT(" 화살 사거리 유지"), FMath::IsNearlyEqual(Skill.ProjectileSpeed * Skill.ProjectileLifetime, Skill.HitRange, 0.01f));
                }
                if (Skill.SkillId == TEXT("Skill.Active.Scatter")) TestTrue(TEXT("산개 사격의 발사 수와 탄약을 한 줄에 표시"), Stats.Contains(TEXT("\n투사체 3발 · 탄약 2발\n")));
                if (Skill.SkillId == TEXT("Skill.Active.Strike")) TestEqual(TEXT("타격 기본 충전"), Skill.CooldownSeconds, 1.f);
                if (Skill.SkillId == TEXT("Skill.Active.Bolt")) TestEqual(TEXT("마력탄 기본 속도 유지"), Skill.ProjectileSpeed, 700.f);
                if (Skill.SkillId == TEXT("Skill.Active.GuardHit"))
                {
                    TestTrue(*Id, Skill.CastMontage && Skill.CastMontage->GetFName() == TEXT("AM_ShieldBash"));
                    TestNull(TEXT("제자리 가격은 돌진하지 않는다"), Skill.ApproachAnimation.Get());
                }
                if (Skill.SkillId == TEXT("Skill.Active.Charge"))
                {
                    TestTrue(*Id, Skill.CastMontage && Skill.CastMontage->GetFName() == TEXT("AM_ShieldCharge"));
                    TestTrue(*Id, Skill.ApproachAnimation && Skill.ApproachAnimation->GetFName() == TEXT("AS_ShieldCharge_Loop"));
                    TestEqual(TEXT("방패 돌진 접근 동작 배율"), Skill.ApproachAnimationPlayRate, 0.6f);
                }
                TestTrue(*Id, CombatRoundRules::IsValidSkill(Skill));
                TestTrue(*Id, CombatSkillVariants::Find(Skills, Skill.SkillId, Unit.UnitId) == &Skill);
                TestNull(*Id, CombatSkillVariants::Find(Skills, Skill.SkillId, Unit.UnitId + 1));
                TestTrue(*Id, Skill.CooldownSeconds > 0.f && Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(Skill.SkillId)));
                const FCombatSkillFootprint Footprint = FCombatSkillFootprint::FromSkill(Skill);
                TestEqual(*Id, Footprint.IsValid(), Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Area));
                if (Footprint.IsValid())
                {
                    AreaSkills.Add(Skill.SkillId);
                    FCombatSkillVfx Visual = Skill.Vfx;
                    FVector Launch(-800.f, 0.f, 0.f);
                    CombatSkillVariants::FitVisual(Footprint, Visual, Launch, FVector::ZeroVector);
                    const auto* Binding = GetDefault<UCombatSkillVariantSettings>()->FindAreaVfx(Skill.Vfx.Niagara.ToSoftObjectPath());
                    if (!TestNotNull(*Id, Binding)) continue;
                    const FVector Scale = Visual.RelativeTransform.GetScale3D();
                    const float Radius = Visual.FloatParameters.FindRef(Binding->SizeParameter) * Binding->ReferenceRadius(Footprint.HalfExtent);
                    TestTrue(*Id, FMath::IsNearlyEqual(Radius * Scale.X, Footprint.HalfExtent.X, 0.01));
                    TestTrue(*Id, FMath::IsNearlyEqual(Visual.RelativeTransform.GetTranslation().X, static_cast<double>(Footprint.ForwardOffset)));
                    if (Footprint.AngleDegrees == 360.f) TestEqual(*Id, Scale.X, Scale.Y);
                    if (Footprint.AngleDegrees == 0.f) TestTrue(*Id, FMath::IsNearlyEqual(Radius * Scale.Y, Skill.Variant.WidthCm * 0.5, 0.01));
                }
                if (Skill.SkillId == TEXT("Skill.Active.Hex"))
                {
                    TestTrue(TEXT("뒤바뀐 길은 추가 상태 없이 마법 피해만 준다"), Skill.StatusApplications.IsEmpty() && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic));
                    TestEqual(TEXT("뒤바뀐 길 MP 비용 유지"), Skill.MPCost, 3);
                    TestEqual(TEXT("뒤바뀐 길 충전 시간"), Skill.CooldownSeconds, 1.33f);
                }
                if (Skill.SkillId == TEXT("Skill.Active.Venom"))
                {
                    const FString Expected = TestIndex == 0 ? TEXT("일반 위력 100% · 중독 2") : TEXT("손마다 일반 위력 60% · 중독 1");
                    TestTrue(TEXT("맹독 찌르기 장착 수치"), Stats.StartsWith(Expected));
                    TestEqual(TEXT("쌍수에만 양손 타격 설명"), Equipped.Condition.ToString().Contains(TEXT("양손")), TestIndex == 1);
                    TestTrue(TEXT("장비 원본에는 한 손 기준 유지"), Values.StartsWith(TEXT("일반 위력 100% · 중독 2")));
                    TestEqual(TEXT("맹독 찌르기 단검 수에 따른 손별 타격"), Skill.MeleeStrikes.Num(), TestIndex == 0 ? 0 : 2);
                    TestEqual(TEXT("손별 계수"), Skill.Variant.PowerScale, TestIndex == 0 ? 1.f : 0.6f);
                    if (TestEqual(TEXT("맹독 기본 부여"), Skill.StatusApplications.Num(), 1)) TestEqual(TEXT("한 손 중독 2, 쌍수는 절반을 올림한 1씩"), Skill.StatusApplications[0].Value, TestIndex == 0 ? 2 : 1);
                }
                if (Skill.SkillId == TEXT("Skill.Active.Echo"))
                {
                    TestTrue(TEXT("고리의 안쪽과 바깥쪽 표시"), Footprint.InnerRadiusCm == 200.f && Footprint.HalfExtent.X == 400.0);
                    TestFalse(TEXT("맥동하는 고리의 빈 중앙"), CombatSkillVariants::Intersects(Skill.Variant, FVector(199.f, 0.f, 0.f), 35.f, 80.f));
                    TestTrue(TEXT("맥동하는 고리의 타격 경계"), CombatSkillVariants::Intersects(Skill.Variant, FVector(200.f, 0.f, 0.f), 35.f, 80.f));
                }
                if (Skill.SkillId == TEXT("Skill.Active.Rain")) TestFalse(TEXT("화살비의 근접 판정 배제"), Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee));
                bBasic |= Skill.MPCost == 0 && Skill.AmmoCost == 0;
            }
            TestTrue(*Id, bBasic);
        }
    }
    TestEqual(TEXT("화살통 외 모든 무기의 액티브 제공"), Count, 218);
    TestEqual(TEXT("Every authored active has a valid weapon loadout"), Seen.Num(), 66);
    TestEqual(TEXT("원형 8종, 부채꼴 4종, 직사각형 2종"), AreaSkills.Num(), 14);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquippedActivePreviewTest, "ProjectA.Run.WeaponActives.EquippedPreview", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquippedActivePreviewTest::RunTest(const FString& Parameters)
{
    const auto Resolve = [this](FName ItemId, FName Modifier, FName SkillId)
    {
        FRunEquipmentVisual Main;
        Main.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
        Main.Armor = 100.f / 9.f;
        Main.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(Modifier));
        if (!TestTrue(TEXT("무기 태그 확인"), RunWeaponActives::AppendTags(ItemId, Main.ItemTags))) return FString();
        FCombatRoundUnitView Unit;
        Unit.UnitId = 1;
        TArray<FCombatRoundSkill> Skills;
        TSet<FSoftObjectPath> Replaced;
        FText Error;
        if (!TestTrue(TEXT("장비 변형 적용"), RunWeaponActives::Append({Main}, Unit, Skills, Replaced, Error))) return FString();
        const FCombatRoundSkill* Skill = CombatSkillVariants::Find(Skills, SkillId, Unit.UnitId);
        return TestNotNull(TEXT("장착 스킬"), Skill) ? RunWeaponActives::PreviewEquipped(*Skill).Values.ToString() : FString();
    };
    const FString Sweep = Resolve(TEXT("Weapon_Sword_Blue"), TEXT("Item.Slash.Furrow"), TEXT("Skill.Active.Sweep"));
    TestTrue(TEXT("직선 휩쓸기 위력과 범위"), Sweep.Contains(TEXT("위력 88%")) && Sweep.Contains(TEXT("길이 5m 폭 1.6m")));
    TestFalse(TEXT("기본 부채꼴 각도 제외"), Sweep.Contains(TEXT("100°")));
    const FString Shot = Resolve(TEXT("Weapon_Bow_White"), TEXT("Item.Variant.Pair"), TEXT("Skill.Active.Shot"));
    TestTrue(TEXT("추가 화살 위력과 발수"), Shot.Contains(TEXT("위력 85%")) && Shot.Contains(TEXT("투사체 2발")));
    TestTrue(TEXT("추가 화살은 탄약 소모량을 늘리지 않음"), Shot.Contains(TEXT("탄약 1발")));
    const FString Guard = Resolve(TEXT("Shield_White"), TEXT("Item.Variant.Edge"), TEXT("Skill.Active.GuardHit"));
    TestTrue(TEXT("방패 감소율과 단일 근접 보정 적용"), Guard.Contains(TEXT("일반 위력 4.6")) && Guard.Contains(TEXT("사거리 2.1m")));
    const FString Thorn = Resolve(TEXT("Shield_Thorns"), TEXT("Item.Slash.Furrow"), TEXT("Skill.Active.Thorn"));
    TestTrue(TEXT("고정 위력에도 직선 변형 적용"), Thorn.Contains(TEXT("일반 위력 13.2")) && Thorn.Contains(TEXT("길이 5m 폭 1.6m")));
    return true;
}

static bool SpawnWeaponActiveUnits(UWorld* World, FCombatRoundView& View, TConstArrayView<FVector> Locations)
{
    View.Units.SetNum(Locations.Num());
    for (int32 Index = 0; Index < Locations.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        Entry.UnitId = Index + 1;
        Entry.bEnemy = Index != 0;
        Entry.Unit = World->SpawnActor<AUnitBase>(Locations[Index], FRotator::ZeroRotator);
        if (!Entry.Unit) return false;
        Entry.Unit->SetTeam(Entry.bEnemy ? ETeam::Enemy : ETeam::Player);
        Entry.Unit->UnitIndex = Entry.UnitId;
        Entry.Unit->GetCapsuleComponent()->SetCollisionObjectType(ECC_Pawn);
        Entry.Unit->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Entry.Unit->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
        UAbilitySystemComponent* ASC = Entry.Unit->GetAbilitySystemComponent();
        ASC->InitAbilityActorInfo(Entry.Unit, Entry.Unit);
        ASC->AddAttributeSetSubobject(Entry.Unit->GetAttributeSet());
        Entry.HP = Entry.bEnemy ? 100.f : 50.f;
        Entry.Unit->GetAttributeSet()->InitMaxHP(100.f);
        Entry.Unit->GetAttributeSet()->InitHP(Entry.HP);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunHexReturnTest, "ProjectA.Run.WeaponActives.HexReturn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunHexReturnTest::RunTest(const FString& Parameters)
{
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("뒤바뀐 길 판정 월드"), World.Get())) return false;
    FCombatRoundView View;
    const FVector Locations[] = {{0, 0, 100}, {700, 0, 100}, {350, 170, 100}, {170, 270, 100}};
    if (!TestTrue(TEXT("시전자와 적 셋 배치"), SpawnWeaponActiveUnits(World.Get(), View, Locations))) return false;
    FCombatRoundUnitView& Caster = View.Units[0];
    FRunEquipmentVisual Staff;
    Staff.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
    if (!TestTrue(TEXT("거꾸로 선 왕 태그"), RunWeaponActives::AppendTags(TEXT("Common_Staff_Jester"), Staff.ItemTags))) return false;
    CombatPlanValidation::FState State;
    TSet<FSoftObjectPath> Replaced;
    FText Error;
    if (!TestTrue(TEXT("거꾸로 선 왕 액티브"), RunWeaponActives::Append({Staff}, Caster, State.Skills, Replaced, Error))) return false;
    const FCombatRoundSkill* Hex = CombatSkillVariants::Find(State.Skills, TEXT("Skill.Active.Hex"), Caster.UnitId);
    if (!TestNotNull(TEXT("뒤바뀐 길"), Hex)) return false;
    const FName BoltId(TEXT("Skill.Active.Bolt"));
    FCombatAutoChoiceContext Context;
    const auto Choose = [&](const FCombatRoundView& Battle, bool bAllowBolt)
    {
        bool bWaiting = false;
        const auto Legal = [&](const FCombatRoundCommand& Command) { return bAllowBolt || Command.SkillId != BoltId; };
        return CombatAIPlanning::ChooseAutoCommand(Battle, State, 0, Context, Legal, bWaiting).SkillId;
    };
    FCombatRoundView Duel;
    Duel.Units = {Caster, View.Units[1]};
    TestEqual(TEXT("다른 적이 있으면 뒤바뀐 길 유지"), Choose(View, true), Hex->SkillId);
    TestEqual(TEXT("적 하나면 마력탄 우선"), Choose(Duel, true), BoltId);
    TestEqual(TEXT("마력탄이 불가능하면 뒤바뀐 길 허용"), Choose(Duel, false), Hex->SkillId);
    FRunSkillPriority Priority;
    Priority.Mode = ERunSkillMode::Priority;
    Priority.Order = {Hex->SkillId, BoltId};
    Context.SkillPriority = &Priority;
    TestEqual(TEXT("직접 지정한 뒤바뀐 길 우선순위 유지"), Choose(Duel, true), Hex->SkillId);

    CombatSkillExecution::FReleaseContext Release;
    Release.Owner = Caster.Unit;
    Release.Source = Caster.Unit;
    Release.Target = View.Units[1].Unit;
    TArray<int32> Hits;
    ACombatRoundProjectile* Outgoing = nullptr;
    ACombatRoundProjectile* Returning = nullptr;
    const auto Track = [&](AUnitBase*, AUnitBase* Target, float)
    {
        TestEqual(TEXT("두 번째 적중만 귀환 판정"), ACombatRoundProjectile::IsReportingReturnHit(), Hits.Num() == 1);
        Hits.Add(Target->UnitIndex);
    };
    const auto Register = [&](ACombatRoundProjectile* Shot)
    {
        Outgoing = Shot;
        Shot->OnImpact.AddLambda(Track);
        Shot->OnBranch.AddLambda([&](ACombatRoundProjectile* Child)
        {
            TestNull(TEXT("시전당 귀환 한 번"), Returning);
            Returning = Child;
            Child->OnImpact.AddLambda(Track);
        });
    };
    Release.AimLocation = FVector(0, -700, 100);
    if (!TestTrue(TEXT("빗나가는 발사"), CombatSkillExecution::Release(Release, View.Units, *Hex, [](AUnitBase*) {}, Register).bSucceeded)) return false;
    Outgoing->AdvanceProjectile(5.f);
    TestTrue(TEXT("빗나가면 적중과 귀환 없음"), Hits.IsEmpty() && !Returning);
    Release.AimLocation = Release.Target->GetActorLocation();
    if (!TestTrue(TEXT("뒤바뀐 길 발사"), CombatSkillExecution::Release(Release, View.Units, *Hex, [](AUnitBase*) {}, Register).bSucceeded)) return false;
    // Move the caster after launch, then put the first victim ahead of both other enemies on the new return path.
    // 발사 뒤 시전자를 이동하고 바뀐 귀환 경로의 두 적보다 앞에 첫 피격자를 다시 놓습니다.
    Caster.Unit->SetActorLocation(FVector(0, 360, 100));
    Outgoing->AdvanceProjectile(5.f);
    TestTrue(TEXT("나갈 때 첫 적 하나만 적중"), Hits == TArray<int32>{2});
    if (!TestNotNull(TEXT("첫 적중에서 귀환 시작"), Returning)) return false;
    Release.Target->SetActorLocation(FVector(500, 80, 100));
    Returning->AdvanceProjectile(5.f);
    TestTrue(TEXT("첫 적은 건너뛰고 귀환 경로의 다른 적 한 명만 추가 적중"), Hits == TArray<int32>{2, 3});
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunWeaponActiveHitTest, "ProjectA.Run.WeaponActives.HitAndCosts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunWeaponActiveHitTest::RunTest(const FString& Parameters)
{
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("액티브 판정 월드"), World.Get())) return false;
    FCombatRoundView View;
    const FVector Locations[] = {{0, 0, 100}, {125, 0, 100}};
    if (!TestTrue(TEXT("전투 대상"), SpawnWeaponActiveUnits(World.Get(), View, Locations))) return false;
    FCombatRoundUnitView& Caster = View.Units[0];
    FCombatRoundUnitView& Target = View.Units[1];
    FRunEquipmentVisual Weapon;
    Weapon.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
    Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
    if (!TestTrue(TEXT("정찰 단검 태그"), RunWeaponActives::AppendTags(TEXT("Common_Dagger_Open"), Weapon.ItemTags))) return false;
    TSet<FSoftObjectPath> Replaced;
    TArray<FCombatRoundSkill> Skills;
    FText Error;
    if (!TestTrue(TEXT("한 손 단검 액티브"), RunWeaponActives::Append({Weapon}, Caster, Skills, Replaced, Error))) return false;
    TestFalse(TEXT("단검 한 자루로는 이중타격 불가"), Caster.SkillIds.Contains(TEXT("Skill.Active.Twin")));
    const FCombatRoundSkill* Extract = CombatSkillVariants::Find(Skills, TEXT("Skill.Active.Extract"), Caster.UnitId);
    if (!TestNotNull(TEXT("독 뽑기"), Extract)) return false;
    TestEqual(TEXT("독 뽑기 충전"), Extract->CooldownSeconds, 1.1f);
    TestFalse(TEXT("중독 필요"), RunWeaponActives::MeetsTargetRule(View, 0, 1, *Extract));
    CombatStatusRules::AddValueStatus(Target.Statuses, ProjectACombatTags::Status_Poisoned, 3, CombatStatusRules::FTuning());
    TestTrue(TEXT("중독 조건 성립"), RunWeaponActives::MeetsTargetRule(View, 0, 1, *Extract));
    FCombatRoundSkill Hit = *Extract;
    Hit.Power = 10.f;
    RunWeaponActives::PrepareHit(View, Caster.Unit, Target, Hit);
    if (!TestTrue(TEXT("GAS 직접 피해"), CombatSkillExecution::ApplyEffect(Caster.Unit, Target.Unit, Hit))) return false;
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, Hit);
    TestEqual(TEXT("중독 3 소모 시 기본 10과 추가 13 피해"), Target.Unit->GetAttributeSet()->GetHP(), 77.f);
    TestEqual(TEXT("중독 3 소모 시 4 회복"), Caster.Unit->GetAttributeSet()->GetHP(), 54.f);
    TestFalse(TEXT("소모한 중독 재사용 금지"), RunWeaponActives::MeetsTargetRule(View, 0, 1, Hit));
    CombatStatusRules::AddValueStatus(Target.Statuses, ProjectACombatTags::Status_Poisoned, 1, CombatStatusRules::FTuning());
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, Hit);
    TestEqual(TEXT("적중 전에 중독이 1만 남으면 독 뽑기가 소모하지 않음"), CombatStatusRules::GetValue(Target.Statuses, ProjectACombatTags::Status_Poisoned), 1);
    FRunEquipmentVisual Staff;
    Staff.SlotTag = Weapon.SlotTag;
    if (!TestTrue(TEXT("독샘 스태프 태그"), RunWeaponActives::AppendTags(TEXT("Common_Staff_VenomBloom"), Staff.ItemTags))) return false;
    if (!TestTrue(TEXT("포자 구름 액티브"), RunWeaponActives::Append({Staff}, Caster, Skills, Replaced, Error))) return false;
    const FCombatRoundSkill* Drain = CombatSkillVariants::Find(Skills, TEXT("Skill.Active.Drain"), Caster.UnitId);
    if (!TestNotNull(TEXT("독액 증류"), Drain)) return false;
    CombatStatusRules::AddValueStatus(Target.Statuses, ProjectACombatTags::Status_Poisoned, 3, CombatStatusRules::FTuning());
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, *Drain);
    TestEqual(TEXT("주변 대상의 중독 4 보존"), CombatStatusRules::GetValue(Target.Statuses, ProjectACombatTags::Status_Poisoned), 4);
    TestEqual(TEXT("중독 부족 시 회복 없음"), Caster.Unit->GetAttributeSet()->GetHP(), 54.f);
    CombatStatusRules::AddValueStatus(Target.Statuses, ProjectACombatTags::Status_Poisoned, 1, CombatStatusRules::FTuning());
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, *Drain);
    TestEqual(TEXT("중독 5 전부 소모"), CombatStatusRules::GetValue(Target.Statuses, ProjectACombatTags::Status_Poisoned), 0);
    TestEqual(TEXT("중독을 소모한 경우만 14 회복"), Caster.Unit->GetAttributeSet()->GetHP(), 68.f);
    const FCombatRoundSkill* Cloud = CombatSkillVariants::Find(Skills, TEXT("Skill.Active.Spore"), Caster.UnitId);
    if (!TestNotNull(TEXT("포자 구름"), Cloud)) return false;
    ACombatSkillEffectActor* Area = World->SpawnActor<ACombatSkillEffectActor>();
    if (!TestNotNull(TEXT("지속 범위"), Area)) return false;
    int32 Pulses = 0;
    Area->OnImpact.AddLambda([&Pulses](AUnitBase*, AUnitBase*, float) { ++Pulses; });
    Area->InitializeEffect(Caster.Unit, Target.Unit, Target.Unit->GetActorLocation(), *Cloud, View.Units);
    Area->AdvanceEffect(0.5f);
    TestEqual(TEXT("첫 구간 중복 타격 금지"), Pulses, 1);
    Area->AdvanceEffect(1.6f);
    TestEqual(TEXT("1초와 2초의 두 타격 보존"), Pulses, 3);
    Area->AdvanceEffect(1.f);
    TestEqual(TEXT("3초 만료 시 추가 타격 금지"), Pulses, 3);
    TestTrue(TEXT("구름 만료"), Area->HasResolved());
    FRunEquipmentVisual Seam;
    Seam.SlotTag = Weapon.SlotTag;
    Seam.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
    if (!TestTrue(TEXT("이음새 태그"), RunWeaponActives::AppendTags(TEXT("Common_Dagger_Seam"), Seam.ItemTags))) return false;
    if (!TestTrue(TEXT("실밥 뜯기 액티브"), RunWeaponActives::Append({Seam}, Caster, Skills, Replaced, Error))) return false;
    const FCombatRoundSkill* Unpick = CombatSkillVariants::Find(Skills, TEXT("Skill.Active.Unpick"), Caster.UnitId);
    if (!TestNotNull(TEXT("실밥 뜯기"), Unpick)) return false;
    Hit = *Unpick;
    Hit.EffectTags.RemoveTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Unpick")));
    Hit.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Strike")));
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, Hit);
    Hit.DamageWeaponSlot = URunEquipmentCatalog::GetWeaponSlot(1);
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, Hit);
    TestFalse(TEXT("다른 손은 약화 횟수 제외"), RunWeaponActives::MeetsTargetRule(View, 0, 1, *Unpick));
    Hit.DamageWeaponSlot = Seam.SlotTag;
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, Hit);
    TestTrue(TEXT("같은 손 2회 적중 시 방어 약화"), RunWeaponActives::MeetsTargetRule(View, 0, 1, *Unpick));
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, *Unpick);
    RunWeaponActives::AfterHit(View, Caster.Unit, Target, *Unpick);
    TestEqual(TEXT("같은 약화 2초 연장은 한 번만 적용"), Target.ArmorWeakenedUntil, View.ElapsedSeconds + 7.f);
    View.ElapsedSeconds += 7.f;
    TestFalse(TEXT("약화 만료 시 실밥 뜯기 불가"), RunWeaponActives::MeetsTargetRule(View, 0, 1, *Unpick));
    return true;
}

#endif
