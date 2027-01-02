#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Texture2D.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunFirearms.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunWeaponActives.h"
#include "Misc/AutomationTest.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

namespace FirearmTests
{
    bool Arrange(UWorld* World, FCombatRoundView& View)
    {
        for (int32 Index = 0; Index < 4; ++Index)
        {
            FCombatRoundUnitView& Unit = View.Units.AddDefaulted_GetRef();
            Unit.UnitId = Index + 1;
            Unit.bEnemy = Index > 0;
            Unit.Unit = World->SpawnActor<AUnitBase>(FVector(250 * Index, 0, 100), FRotator::ZeroRotator);
            if (!Unit.Unit) return false;
            Unit.Unit->SetTeam(Index ? ETeam::Enemy : ETeam::Player);
            Unit.Unit->UnitIndex = Unit.UnitId;
            auto* Capsule = Unit.Unit->GetCapsuleComponent();
            Capsule->SetCollisionObjectType(ECC_Pawn);
            Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
            auto* ASC = Unit.Unit->GetAbilitySystemComponent();
            ASC->InitAbilityActorInfo(Unit.Unit, Unit.Unit);
            ASC->AddAttributeSetSubobject(Unit.Unit->GetAttributeSet());
            Unit.HP = Index ? 100.f : 50.f;
            Unit.Unit->GetAttributeSet()->InitMaxHP(100.f);
            Unit.Unit->GetAttributeSet()->InitHP(Unit.HP);
        }
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeonFirearmTest, "ProjectA.Run.WeaponActives.Firearms", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeonFirearmTest::RunTest(const FString& Parameters)
{
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    FCombatRoundView Battle;
    if (!World.Get() || !FirearmTests::Arrange(World.Get(), Battle)) return false;
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!TestTrue(TEXT("총기 카탈로그"), RunItemCatalog::Load(Items, nullptr, Error))) return false;
    int32 Tested = 0;
    for (const auto& Item : Items)
    {
        if (!Item.Tags.HasTag(RunFirearms::WeaponTag())) continue;
        const FString Name = Item.DisplayName.ToString();
        const auto* Rule = RunFirearms::ByItem(Item.ItemId);
        if (!TestNotNull(Name + TEXT(" 탄창 설정"), Rule)) return false;
        TestTrue(Name + TEXT(" 네온 시티 특산"), Item.Tags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Cyberpunk"))));
        TestNotNull(Name + TEXT(" 사격 동작"), Cast<UAnimSequence>(Rule->FireAnimation.TryLoad()));
        TestNotNull(Name + TEXT(" 재장전 동작"), Cast<UAnimSequence>(Rule->ReloadAnimation.TryLoad()));
        TestNotNull(Name + TEXT(" 아이콘"), Cast<UTexture2D>(Rule->Icon.TryLoad()));
        for (const TCHAR* ClassName : {TEXT("Town.Effect.Class.Knight"), TEXT("Town.Effect.Class.Assassin")})
        {
            FGameplayTagContainer Effects;
            Effects.AddTag(FGameplayTag::RequestGameplayTag(FName(ClassName)));
            TestFalse(Name + TEXT(" 무기 제한 전직은 사용 불가"), RunTownEffects::Combine(Effects).AllowsItem(Item.Tags));
        }
        FRunEquipmentVisual Gun;
        Gun.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
        Gun.WeaponSkillAssets = Item.FixedSkills;
        Gun.ItemTags = Item.Tags;
        Gun.WeaponDamage = Item.WeaponDamage;
        FCombatRoundUnitView& Shooter = Battle.Units[0];
        Shooter.SkillIds.Reset();
        TSet<FSoftObjectPath> Paths;
        CombatPlanValidation::FState State;
        if (!RunWeaponActives::Append({Gun}, Shooter, State.Skills, Paths, Error) || State.Skills.Num() != 1)
        {
            AddError(Name + TEXT(" 총기 기본기 구성 실패 ") + Error.ToString());
            return false;
        }
        auto& Skill = State.Skills[0];
        TestTrue(Name + TEXT(" MP와 화살통 불필요"), !Skill.MPCost && !Skill.AmmoCost);
        TestTrue(Name + TEXT(" 일반 피해"), Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Element_Physical) && Skill.bUseEquippedWeaponDamage);
        TestEqual(Name + TEXT(" 힘·지능 미반영"), Shooter.Unit->GetAttackStatBonus(Skill.EffectTags), 0.f);
        const bool bScope = RunFirearms::PrefersFarthest(Skill.EffectTags);
        const bool bBurst = Rule->Shots == 3;
        TestEqual(Name + TEXT(" 탄창 용량"), Rule->Capacity, bScope ? 3 : bBurst ? 12 : 6);
        TestEqual(Name + TEXT(" 사거리"), Skill.HitRange, bScope ? 1400.f : 800.f);
        TestEqual(Name + TEXT(" 충전 시간"), Skill.CooldownSeconds, bScope ? 3.f : bBurst ? 1.5f : 1.f);
        TestTrue(Name + TEXT(" 발당 계수"), FMath::IsNearlyEqual(Skill.Variant.PowerScale, bScope ? 2.f : bBurst ? 0.45f : 1.f));
        bool bWait = false;
        const auto Command = CombatAIPlanning::ChooseAutoCommand(Battle, State, 0, FCombatAutoChoiceContext(), [](const FCombatRoundCommand&) { return true; }, bWait);
        TestEqual(Name + TEXT(" 공격 대상 결정"), Command.TargetUnitId, Battle.Units[bScope ? 3 : 1].UnitId);
        RunFirearms::FMagazine Magazine;
        TestTrue(Name + TEXT(" 재장전 전 첫 발과 저격 근접 불이익"), FMath::IsNearlyEqual(Magazine.DamageScale(*Rule, Battle.Units, 0), bScope ? 0.5f : 1.f));
        const int32 Uses = Rule->Capacity / Rule->Shots;
        for (int32 Index = 0; Index < Uses; ++Index) TestTrue(Name + TEXT(" 탄창 소모"), Magazine.Fire(*Rule, Rule->Shots, Index, 1.f));
        const double Start = Magazine.ReloadStart;
        TestEqual(Name + TEXT(" 탄창 소진"), Magazine.Remaining, 0);
        TestFalse(Name + TEXT(" 재장전 중 발사 불가"), Magazine.Fire(*Rule, Rule->Shots, Start + 1.99, 1.f));
        TestFalse(Name + TEXT(" 재장전 완료"), Magazine.Reloading(Start + 2.01));
        TestEqual(Name + TEXT(" 탄창 보충"), Magazine.Remaining, Rule->Capacity);
        TestTrue(Name + TEXT(" 권총만 첫 발 강화"), FMath::IsNearlyEqual(Magazine.Bonus, !bScope && !bBurst ? 0.5f : 0.f));
        TestTrue(Name + TEXT(" 다음 발 발사"), Magazine.Fire(*Rule, Rule->Shots, Start + 3., 1.f));
        TestEqual(Name + TEXT(" 첫 발 강화 소비"), Magazine.Bonus, 0.f);
        CombatSkillExecution::FReleaseContext Context;
        Context.Source = Shooter.Unit;
        Context.Owner = Shooter.Unit;
        Context.Target = Battle.Units[bScope ? 2 : 1].Unit;
        Context.AimLocation = Context.Target->GetActorLocation();
        TArray<ACombatRoundProjectile*> Bullets;
        TArray<int32> Hits;
        const auto Register = [&](ACombatRoundProjectile* Bullet)
        {
            Bullets.Add(Bullet);
            Bullet->OnImpact.AddLambda([&Hits](AUnitBase*, AUnitBase* Victim, float) { Hits.Add(Victim->UnitIndex); });
        };
        if (!TestTrue(Name + TEXT(" 실제 발사"), CombatSkillExecution::Release(Context, Battle.Units, Skill, [](AUnitBase*) {}, Register).bSucceeded)) return false;
        TestEqual(Name + TEXT(" 투사체 개수"), Bullets.Num(), Rule->Shots);
        for (int32 Tick = 0; Tick < 80; ++Tick)
        {
            for (auto* Bullet : Bullets) if (IsValid(Bullet) && !Bullet->HasResolved()) Bullet->AdvanceProjectile(0.01f);
            if (bBurst && Tick == 9) TestEqual(TEXT("동시 산탄 대신 첫 발만 적중"), Hits.Num(), 1);
        }
        if (bScope) TestTrue(TEXT("지정한 적부터 뒤의 한 명까지만 관통"), Hits == TArray<int32>{3, 4});
        else if (bBurst) TestTrue(TEXT("같은 대상에게 세 발 적중"), Hits == TArray<int32>{2, 2, 2});
        else TestTrue(TEXT("권총 단발"), Hits == TArray<int32>{2});
        TMap<int32, int32> Contacts;
        for (const int32 TargetId : Hits) ++Contacts.FindOrAdd(TargetId);
        Magazine.Settle(*Rule, Rule->Shots, Contacts);
        TestTrue(Name + TEXT(" 연발 세 발 적중 시에만 다음 연발 강화"), FMath::IsNearlyEqual(Magazine.Bonus, bBurst ? 0.2f : 0.f));
        if (bBurst)
        {
            TestTrue(TEXT("연발 성공 시 다음 사격 120%"), FMath::IsNearlyEqual(Magazine.DamageScale(*Rule, Battle.Units, 0), 1.2f));
            TestTrue(TEXT("강화 연발 발사"), Magazine.Fire(*Rule, Rule->Shots, Start + 5., 1.f));
            TestEqual(TEXT("강화는 한 연발로 소진"), Magazine.Bonus, 0.f);
            Magazine.Settle(*Rule, Rule->Shots, {{2,2},{3,1}});
            TestEqual(TEXT("두 적에게 나뉘면 강화 없음"), Magazine.Bonus, 0.f);
        }
        ++Tested;
    }
    TestEqual(TEXT("네온 시티 총기 세 종류"), Tested, 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTrialTrophyTest, "ProjectA.Run.Reward.Items.TrialTrophies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTrialTrophyTest::RunTest(const FString& Parameters)
{
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    FCombatRoundView Battle;
    if (!World.Get() || !FirearmTests::Arrange(World.Get(), Battle)) return false;
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!RunItemCatalog::Load(Items, nullptr, Error)) return false;
    TArray<CombatItemPassives::FState> Gear;
    Gear.SetNum(Battle.Units.Num());
    int32 Found = 0;
    for (const auto& Item : Items)
    {
        if (Item.Tags.HasTagExact(RunItemCatalog::GetCoreTag()))
        {
            TestTrue(TEXT("동력핵은 판매 금지"), RunItemSaleRules::GetPrice(Item) == 0 && !RunItemSaleRules::GetLockReason(Item).IsEmpty());
            FRunPartyMember Owner;
            Owner.Items.Add(Item);
            TestFalse(TEXT("동력핵은 장착 불가"), RunEquipmentRules::FindQuickEquipSlot(Owner, 0, Error).IsValid());
            ++Found;
        }
        if (!Item.Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Trial")))) continue;
        ++Found;
        Gear[0].Equip(Item.Tags);
    }
    TestEqual(TEXT("동력핵과 시련 장비"), Found, 4);
    CombatItemPassives::TrialKill(Gear, Battle, 0, 1);
    TestEqual(TEXT("용의 눈 처치 회복"), Battle.Units[0].Unit->GetAttributeSet()->GetHP(), 70.f);
    for (int32 Kill = 0; Kill < 6; ++Kill) CombatItemPassives::TrialKill(Gear, Battle, 0, 1);
    TestEqual(TEXT("혼 최대 5개"), Gear[0].Souls, 5);
    FCombatRoundSkill Hit;
    Hit.Power = 100.f;
    CombatItemPassives::AdjustHit(Gear[0], Gear[1], Battle.Units[0], Battle.Units[1], Hit, 0., true, false);
    TestTrue(TEXT("처치 누적 직접 피해 50%"), FMath::IsNearlyEqual(Hit.Power, 150.f));
    TestTrue(TEXT("잿불 송곳니 화상 8"), Hit.StatusApplications.ContainsByPredicate([](const auto& App) { return App.Status == ProjectACombatTags::Status_Burning && App.Value == 8; }));
    CombatItemPassives::MitigatePhysicalHit({}, &Gear[0], Battle.Units[0], Hit, 0., 0.f, 0.f);
    TestTrue(TEXT("흑요석 용린갑 물리 피해 20% 감소"), FMath::IsNearlyEqual(Hit.Power, 120.f));
    CombatItemPassives::LimitTrialDamage(Gear[0], Hit.Power);
    TestEqual(TEXT("흑요석 용린갑 직접 피해 상한"), Hit.Power, 30.f);
    return true;
}

#endif
