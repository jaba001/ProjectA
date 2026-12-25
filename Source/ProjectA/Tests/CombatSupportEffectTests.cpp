#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Tests/ProjectATestWorld.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "GAS/Effect/GE_Heal.h"
#include "GAS/Effect/GE_Shield.h"
#include "Game/Run/RunItemPassives.h"
#include "Unit/PlayerUnit.h"
#include <limits>

namespace CombatSupportEffectTests
{
    struct FScopedWorld
    {
        ProjectATests::FTestWorld World = ProjectATests::CreateWorld();

        APlayerUnit* SpawnUnit()
        {
            if (!World) return nullptr;
            FActorSpawnParameters Parameters;
            Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            APlayerUnit* Unit = World->SpawnActor<APlayerUnit>(FVector::ZeroVector, FRotator::ZeroRotator, Parameters);
            if (!Unit) return nullptr;
            Unit->GetAbilitySystemComponent()->InitAbilityActorInfo(Unit, Unit);
            Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
            Unit->GetAttributeSet()->InitMaxHP(100.0f);
            Unit->GetAttributeSet()->InitHP(100.0f);
            return Unit;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatKillingHitLaunchTest, "ProjectA.Combat.Effects.KillingHitLaunch", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatKillingHitLaunchTest::RunTest(const FString& Parameters)
{
    CombatSupportEffectTests::FScopedWorld Scope;
    APlayerUnit* Source = Scope.SpawnUnit();
    if (!TestNotNull(TEXT("공격자"), Source)) return false;
    Source->SetActorLocation(FVector(-200.f, 0.f, 0.f));

    // Every victim has one HP left. The killing hit, including overkill, must determine the launch.
    // 모든 대상의 남은 체력은 1로 같으며 초과 피해를 포함한 마지막 타격으로 발사 속도가 달라져야 합니다.
    struct FHit
    {
        float MaxHP;
        float Damage;
        float Shield;
        double ExpectedScale;
    };
    const FHit Hits[] = {{100.f, 10.f, 0.f, 1.0 / 3.0}, {100.f, 50.f, 0.f, 1.0}, {200.f, 50.f, 0.f, 2.0 / 3.0}, {200.f, 120.f, 20.f, 1.0}, {100.f, 200.f, 0.f, 1.6}};
    for (const FHit& Hit : Hits)
    {
        APlayerUnit* Target = Scope.SpawnUnit();
        if (!TestNotNull(TEXT("피격자"), Target)) return false;
        Target->GetAttributeSet()->SetMaxHP(Hit.MaxHP);
        Target->GetAttributeSet()->SetHP(1.f);
        Target->GetAttributeSet()->SetShield(Hit.Shield);
        if (!TestTrue(TEXT("마지막 피해 적용"), UCombatEffectLibrary::ApplyDamageToUnit(Source, Target, UGE_Damage::StaticClass(), Hit.Damage))) return false;
        TestFalse(TEXT("사망 확정"), Target->IsUnitAlive());
        const FVector Expected(Target->DeathLaunchHorizontalSpeed * Hit.ExpectedScale, 0.f, Target->DeathLaunchUpSpeed);
        TestTrue(FString::Printf(TEXT("최대 체력 %.0f, 피해 %.0f, 보호막 %.0f의 사망 속도"), Hit.MaxHP, Hit.Damage, Hit.Shield), Target->DeathImpulse.Equals(Expected, 0.001));
    }
    APlayerUnit* Restored = Scope.SpawnUnit();
    if (!TestNotNull(TEXT("저장 복구 대상"), Restored)) return false;
    Restored->Die(Source);
    TestTrue(TEXT("피해 정보가 없으면 기본 발사 속도 유지"), Restored->DeathImpulse.Equals(FVector(Restored->DeathLaunchHorizontalSpeed, 0.f, Restored->DeathLaunchUpSpeed)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatLethalEquipmentTest, "ProjectA.Combat.Effects.LethalSecondaryDamage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatLethalEquipmentTest::RunTest(const FString& Parameters)
{
    for (const bool bGuard : {false, true})
    {
        CombatSupportEffectTests::FScopedWorld Scope;
        APlayerUnit* Source = Scope.SpawnUnit();
        APlayerUnit* Target = Scope.SpawnUnit();
        if (!TestNotNull(TEXT("공격자"), Source) || !TestNotNull(TEXT("방어자"), Target)) return false;
        ACombatRoundCoordinator* Coordinator = Scope.World->SpawnActor<ACombatRoundCoordinator>();
        if (!TestNotNull(TEXT("전투 조정자"), Coordinator)) return false;
        Coordinator->bAutoBattle = true;
        Coordinator->View.Phase = ECombatRoundPhase::Resolving;
        FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
        Entry.Unit = Target;
        Entry.UnitId = 1;
        Entry.HP = 100.f;
        Coordinator->ResetAutoBattleRuntime();
        FGameplayTagContainer Tags;
        RunItemPassives::AppendTags(TEXT("Armor_Chest_Orange_Phoenix"), Tags);
        if (bGuard) RunItemPassives::AppendTags(TEXT("Drop_Golem_Accessory"), Tags);
        CombatItemPassives::FState& Defense = Coordinator->Passives[0];
        Defense.Equip(Tags);
        UAS_Unit* Attributes = Target->GetAttributeSet();
        CombatItemPassives::Grant(Entry, 20.f);
        const auto Damage = [Source, Target](float Amount) { return UCombatEffectLibrary::ApplyDamageToUnit(Source, Target, UGE_Damage::StaticClass(), Amount); };
        if (!TestTrue(TEXT("보호막을 뺀 피해만 반영"), Damage(30.f) && Attributes->GetHP() == 90.f)) return false;
        TestFalse(TEXT("치명적이지 않은 피해는 생존 효과를 소모하지 않는다"), Defense.bSpentLife);
        CombatItemPassives::Grant(Entry, 10.f);
        if (!TestTrue(TEXT("체력과 보호막의 합만큼 부가 피해 적용"), Damage(100.f))) return false;
        TestTrue(TEXT("치명상 방지는 한 번만 발동한다"), Defense.bSpentLife && Target->IsUnitAlive());
        TestEqual(TEXT("불사조는 체력 1, 골렘은 기존 체력 유지"), Attributes->GetHP(), bGuard ? 90.f : 1.f);
        TestEqual(TEXT("골렘은 기존 보호막을 보존하고 25를 더한다"), Attributes->GetShield(), bGuard ? 35.f : 0.f);
        TestTrue(TEXT("두 효과를 함께 장착해도 다음 치명타로 사망한다"), Damage(200.f) && !Target->IsUnitAlive());
        Coordinator->CleanupUnits();
        TestFalse(TEXT("전투 종료 시 생존 판정 연결 해제"), Attributes->OnLethalDamage.IsBound());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatStatusDamageOrderTest, "ProjectA.Combat.Effects.LethalBurnBeforePoison", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatStatusDamageOrderTest::RunTest(const FString& Parameters)
{
    CombatSupportEffectTests::FScopedWorld Scope;
    if (!Scope.World) return false;
    ACombatRoundCoordinator* Coordinator = Scope.World->SpawnActor<ACombatRoundCoordinator>();
    if (!TestNotNull(TEXT("전투 조정자"), Coordinator)) return false;
    Coordinator->bAutoBattle = true;
    Coordinator->View.Phase = ECombatRoundPhase::Resolving;
    for (const int32 Burn : {200, 10})
    {
        APlayerUnit* Target = Scope.SpawnUnit();
        if (!TestNotNull(TEXT("화상과 중독에 걸릴 대상"), Target)) return false;
        FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
        Entry.Unit = Target;
        Entry.UnitId = Coordinator->View.Units.Num();
        Entry.HP = 100.f;
        CombatStatusRules::AddValueStatus(Entry.Statuses, ProjectACombatTags::Status_Burning, Burn, Coordinator->StatusTuning);
        CombatStatusRules::AddValueStatus(Entry.Statuses, ProjectACombatTags::Status_Poisoned, 1, Coordinator->StatusTuning);
        CombatStatusRules::SyncOwnedTags(Target, Entry.Statuses);
    }
    Coordinator->ResetAutoBattleRuntime();
    for (CombatItemPassives::FState& Defense : Coordinator->Passives) Defense.KeepPoisonUntil = 1000.0;
    Coordinator->ApplyRoundEndStatuses();
    const FCombatRoundUnitView& Dead = Coordinator->View.Units[0];
    const FCombatRoundUnitView& Survivor = Coordinator->View.Units[1];
    TestFalse(TEXT("첫 대상은 화상으로 사망한다"), Dead.Unit->IsUnitAlive());
    TestTrue(TEXT("사망 후 같은 펄스의 중독 유지 효과가 상태를 되살리지 않는다"), Dead.Statuses.IsEmpty());
    TestFalse(TEXT("사망한 대상의 중독 태그도 해제한다"), Dead.Unit->GetAbilitySystemComponent()->HasMatchingGameplayTag(ProjectACombatTags::Status_Poisoned));
    TestEqual(TEXT("다음 대상은 화상과 중독 피해를 차례로 받는다"), Survivor.HP, 89.f);
    TestEqual(TEXT("생존한 대상에게만 중독이 유지된다"), CombatStatusRules::GetValue(Survivor.Statuses, ProjectACombatTags::Status_Poisoned), 1);
    TestTrue(TEXT("생존한 대상의 중독 태그도 유지한다"), Survivor.Unit->GetAbilitySystemComponent()->HasMatchingGameplayTag(ProjectACombatTags::Status_Poisoned));
    Coordinator->CleanupUnits();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatSupportEffectLifecycleTest, "ProjectA.Combat.Effects.HealAndRoundShield", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatSupportEffectLifecycleTest::RunTest(const FString& Parameters)
{
    CombatSupportEffectTests::FScopedWorld Scope;
    APlayerUnit* Source = Scope.SpawnUnit();
    APlayerUnit* Target = Scope.SpawnUnit();
    if (!TestNotNull(TEXT("Source exists"), Source) || !TestNotNull(TEXT("Target exists"), Target)) return false;
    UAS_Unit* Attributes = Target->GetAttributeSet();
    UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent();
    const FGameplayTagContainer HealTags(ProjectACombatTags::Skill_Effect_Heal);
    const FGameplayTagContainer ShieldTags(ProjectACombatTags::Skill_Effect_Shield);
    FCombatReport Report;
    Report.Units.SetNum(2);
    Source->UnitIndex = 1;
    Attributes->OnCombatEffectResolved.BindLambda([&Report](int32 SourceId, const FText& Name, ECombatReportKind Kind, const FCombatReportEvent& Event, const FCombatReportSource& Origin)
    {
        Report.Record(SourceId - 1, 1, Name.ToString(), Kind, Event, Origin.Origin, Origin.Id);
    });
    Attributes->SetHP(50.0f);
    TestTrue(TEXT("Positive heal power applies through GAS"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Heal::StaticClass(), 30.0f, HealTags));
    TestEqual(TEXT("Healing restores immediate HP"), Attributes->GetHP(), 80.0f);
    TestTrue(TEXT("An overheal is accepted and clamped"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Heal::StaticClass(), 50.0f, HealTags));
    TestEqual(TEXT("Healing never exceeds MaxHP"), Attributes->GetHP(), 100.0f);
    TestTrue(TEXT("Positive shield power applies through GAS"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Shield::StaticClass(), 40.0f, ShieldTags));
    TestEqual(TEXT("Shield is stored separately from HP"), Attributes->GetShield(), 40.0f);
    TestTrue(TEXT("A fully absorbed hit still resolves"), UCombatEffectLibrary::ApplyDamageToUnit(Source, Target, UGE_Damage::StaticClass(), 25.0f));
    TestEqual(TEXT("Shield absorbs HP damage first"), Attributes->GetHP(), 100.0f);
    TestEqual(TEXT("Absorption consumes only the blocked damage"), Attributes->GetShield(), 15.0f);
    TestTrue(TEXT("A hit can exceed the remaining shield"), UCombatEffectLibrary::ApplyDamageToUnit(Source, Target, UGE_Damage::StaticClass(), 20.0f));
    TestEqual(TEXT("Only unabsorbed damage reaches HP"), Attributes->GetHP(), 95.0f);
    TestEqual(TEXT("Shield cannot become negative"), Attributes->GetShield(), 0.0f);
    TestTrue(TEXT("Shield can be granted again"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Shield::StaticClass(), 30.0f, ShieldTags));
    TestTrue(TEXT("Recasting adds new shield power"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Shield::StaticClass(), 10.0f, ShieldTags));
    TestEqual(TEXT("Recasting preserves existing shield and adds new power"), Attributes->GetShield(), 40.0f);
    TestTrue(TEXT("Repeated recasting adds the same power again"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Shield::StaticClass(), 10.0f, ShieldTags));
    TestEqual(TEXT("Repeated casts accumulate shield power"), Attributes->GetShield(), 50.0f);
    TestTrue(TEXT("Damage consumes the accumulated shield"), UCombatEffectLibrary::ApplyDamageToUnit(Source, Target, UGE_Damage::StaticClass(), 35.0f));
    TestEqual(TEXT("Absorption retains only the unconsumed shield"), Attributes->GetShield(), 15.0f);
    TestTrue(TEXT("Shield can be recast after partial absorption"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Shield::StaticClass(), 15.0f, ShieldTags));
    TestEqual(TEXT("Recasting after damage adds power to the remaining shield"), Attributes->GetShield(), 30.0f);
    TestEqual(TEXT("Stacked shield absorption preserves HP"), Attributes->GetHP(), 95.0f);
    TargetASC->GameplayEffectApplicationQueries.Add(FGameplayEffectApplicationQuery::CreateLambda([](const FActiveGameplayEffectsContainer&, const FGameplayEffectSpec&) { return false; }));
    TestFalse(TEXT("GAS rejection occurs before shield consumption"), UCombatEffectLibrary::ApplyDamageToUnit(Source, Target, UGE_Damage::StaticClass(), 50.0f));
    TestEqual(TEXT("Rejected damage preserves the shield"), Attributes->GetShield(), 30.0f);
    TargetASC->GameplayEffectApplicationQueries.Reset();
    TestTrue(TEXT("Round cleanup explicitly clears shield"), UCombatEffectLibrary::ClearRoundShield(Target));
    TestEqual(TEXT("Planning boundaries hold no shield state"), Attributes->GetShield(), 0.0f);
    TestEqual(TEXT("Clearing the shield does not modify HP"), Attributes->GetHP(), 95.0f);
    TestFalse(TEXT("Negative support power is rejected"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Heal::StaticClass(), -10.0f, HealTags));
    TestFalse(TEXT("Nonfinite support power is rejected"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Shield::StaticClass(), std::numeric_limits<float>::quiet_NaN(), ShieldTags));
    FGameplayTagContainer ConflictingTags = HealTags;
    ConflictingTags.AddTag(ProjectACombatTags::Skill_Effect_Shield);
    TestFalse(TEXT("Contradictory heal and shield tags are rejected"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Heal::StaticClass(), 10.0f, ConflictingTags));
    TestFalse(TEXT("A damage effect cannot silently execute as healing"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Damage::StaticClass(), 10.0f, HealTags));
    TestEqual(TEXT("Rejected effect contracts preserve HP"), Attributes->GetHP(), 95.0f);
    TestTrue(TEXT("Unshielded lethal damage applies"), UCombatEffectLibrary::ApplyDamageToUnit(Source, Target, UGE_Damage::StaticClass(), 200.0f));
    TestFalse(TEXT("Lethal damage resolves unit death"), Target->IsUnitAlive());
    TestFalse(TEXT("Healing cannot revive a dead unit"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Heal::StaticClass(), 100.0f, HealTags));
    TestEqual(TEXT("Dead HP remains zero"), Attributes->GetHP(), 0.0f);
    Attributes->OnCombatEffectResolved.Unbind();
    const TArray<FCombatReportTotals> Totals = Report.Totals();
    TestEqual(TEXT("초과 피해를 빼고 실제 체력 감소량을 기록한다"), Totals[0].Dealt, 100.f);
    TestEqual(TEXT("받은 피해는 가한 피해와 일치한다"), Totals[1].Taken, Totals[0].Dealt);
    TestEqual(TEXT("흡수량에서 라운드 종료와 거절된 공격을 제외한다"), Totals[1].Absorbed, 75.f);
    TestEqual(TEXT("최대 체력을 넘긴 회복은 기록하지 않는다"), Totals[0].Healing, 50.f);
    TestEqual(TEXT("반복 부여한 보호막 제공량"), Totals[0].Shield, 105.f);
    TestEqual(TEXT("처치 횟수"), Totals[0].Kills, 1);
    if (!TestEqual(TEXT("피해와 두 종류의 지원을 각각 합산한다"), Report.Lines.Num(), 3)) return false;
    TestEqual(TEXT("보호막에 완전히 막힌 타격도 집계한다"), Report.Lines[2].Count, 4);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatReportHistoryTest, "ProjectA.Combat.Report.History", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatReportHistoryTest::RunTest(const FString& Parameters)
{
    FCombatReport Report;
    Report.Units.SetNum(2);
    FCombatReportEvent Event;
    Event.Amount = 2.f;
    for (int32 Index = 0; Index < FCombatReport::MaxEvents + 3; ++Index)
    {
        Event.Seconds = Index;
        Report.Record(0, 1, TEXT("강타"), ECombatReportKind::Damage, Event);
    }
    Report.Record(INDEX_NONE, 1, TEXT("화상"), ECombatReportKind::Damage, Event);
    if (!TestEqual(TEXT("시간순 기록 상한"), Report.Events.Num(), FCombatReport::MaxEvents)) return false;
    TestEqual(TEXT("가장 오래된 기록부터 교체한다"), Report.Events[0].Seconds, 4.f);
    TestEqual(TEXT("전체 합계에 초기 공격도 포함한다"), Report.Totals()[0].Dealt, (FCombatReport::MaxEvents + 3) * 2.f);
    TestEqual(TEXT("지속 피해도 받은 피해에 포함한다"), Report.Totals()[1].Taken, (FCombatReport::MaxEvents + 4) * 2.f);
    TestEqual(TEXT("원인자가 없는 효과를 자해로 집계하지 않는다"), Report.Totals()[1].Dealt, 0.f);
    return true;
}

#endif
