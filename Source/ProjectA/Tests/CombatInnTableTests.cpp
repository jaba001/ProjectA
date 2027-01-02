#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunInnCombat.h"
#include "Game/Run/RunInnTypes.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunStateSubsystem.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatInnTableTest, "ProjectA.Combat.InnTable.MealsAndContracts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatInnTableTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!World) return false;
    FCombatRoundSkill Melee;
    FCombatRoundSkill Shot;
    FCombatRoundSkill Magic;
    FCombatRoundSkill Heal;
    auto* Round = World->SpawnActor<ACombatRoundCoordinator>();
    if (!TestNotNull(TEXT("여관 전투 조정자"), Round)) return false;
    Round->View.Phase = ECombatRoundPhase::Resolving;
    Round->bAutoBattle = true;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AUnitBase* Actor = World->SpawnActor<AUnitBase>(FVector(Index * 300.f, 0.f, 100.f), FRotator::ZeroRotator, Args);
        if (!TestNotNull(TEXT("여관 시험 유닛"), Actor)) return false;
        Actor->UnitIndex = Index + 1;
        Actor->SetTacticSlots(Index, INDEX_NONE);
        Actor->SetTeam(Index % 2 == 0 ? ETeam::Player : ETeam::Enemy);
        UAbilitySystemComponent* ASC = Actor->GetAbilitySystemComponent();
        ASC->InitAbilityActorInfo(Actor, Actor);
        ASC->AddAttributeSetSubobject(Actor->GetAttributeSet());
        if (!TestTrue(TEXT("기본 능력치 설정"), Actor->ConfigureProfession(100.f, 10, {}))) return false;
        auto& Entry = Round->View.Units.AddDefaulted_GetRef();
        Entry.Unit = Actor;
        Entry.UnitId = Actor->UnitIndex;
        Entry.bEnemy = Index % 2 != 0;
        Entry.HP = 100.f;
        Round->Actions.AddDefaulted_GetRef().OriginalLocation = Actor->GetActorLocation();
        Round->RegisterReportUnit(Index);
    }
    Round->ResetAutoBattleRuntime();
    Melee.SkillId = TEXT("Skill.Active.Strike");
    Melee.Power = 20.f;
    Melee.EffectTags.AddTag(Skill_Attack_Melee);
    Melee.EffectTags.AddTag(Skill_Effect_Damage);
    Melee.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Melee.SkillId));
    Shot.SkillId = TEXT("Skill.Active.Shot");
    Shot.Kind = ECombatRoundSkillKind::Projectile;
    Shot.Power = 20.f;
    Shot.AmmoCost = 1;
    Shot.EffectTags.AddTag(Skill_Shape_Projectile);
    Shot.EffectTags.AddTag(Skill_Effect_Damage);
    Shot.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Shot.SkillId));
    Magic.SkillId = TEXT("Skill.Active.Bolt");
    Magic.Power = 20.f;
    Magic.MPCost = 3;
    Magic.EffectTags.AddTag(Skill_Attack_Magic);
    Magic.EffectTags.AddTag(Skill_Effect_Damage);
    Magic.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Magic.SkillId));
    Heal.SkillId = TEXT("Heal");
    Heal.TargetRule = ESkillTargetRule::AllyUnit;
    Heal.Power = 10.f;
    Heal.EffectTags.AddTag(Skill_Effect_Heal);
    auto& Inn = Round->Inn;
    auto& Units = Round->View.Units;
    auto& Wins = Round->CombatReport.InnAchievements;
    auto& T = Round->SimulationTime;
    auto& Gear = Round->Passives[0];
    FRunPartyMember Member;
    Member.Gold = 31;
    const auto Stats = [&](int32 Index) { return Units[Index].Unit->GetAttributeSet(); };
    const auto HP = [&](int32 Index, float Value)
    {
        Stats(Index)->SetHP(Value);
        Units[Index].HP = Value;
    };
    const auto Status = [&](int32 Index, FGameplayTag Kind) { return CombatStatusRules::GetValue(Units[Index].Statuses, Kind); };
    TSet<FGameplayTag> Tested;
    const auto Serve = [&](const TCHAR* Name, int32 Wearer = 0)
    {
        T = 0.;
        Wins.Reset();
        Inn.Diners.Reset();
        Inn.Diners.SetNum(4);
        Round->Knockbacks.Reset();
        for (int32 Index = 0; Index < 4; ++Index)
        {
            Round->Passives[Index] = CombatItemPassives::FState();
            Round->ClearStatuses(Index);
            Round->ChillStacks[Index].Reset();
            Units[Index].Unit->SetActorLocation(Round->Actions[Index].OriginalLocation);
            Units[Index].Unit->NaturalArmor = 0.f;
            Stats(Index)->SetShield(0.f);
            HP(Index, 100.f);
        }
        FRunInnSeat Seat;
        Seat.Active = FGameplayTag::RequestGameplayTag(Name);
        Seat.MonsterId = TEXT("Wolf");
        if (!Member.Items.IsEmpty()) Seat.ItemId = Member.Items[0].ItemInstanceId;
        if (Seat.Active.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Meal")))) Tested.Add(Seat.Active);
        Inn.Configure(Wearer, Seat, Member);
    };
    const auto Strike = [&](int32 Source, int32 Target, const FCombatRoundSkill& Skill)
    {
        const float Before = Stats(Target)->GetHP();
        HP(Target, FMath::Max(0.f, Before - Skill.Power));
        Inn.Impact(Source, Target, Skill, Before, 0.f, true);
    };
    const auto Advance = [&](double Time)
    {
        T = Time;
        Inn.Advance();
    };
    Serve(TEXT("Town.Meal.Basic"));
    TestEqual(TEXT("기본 식사 시작 보호막"), Stats(0)->GetShield(), 8.f);
    Stats(0)->SetShield(4.f);
    Inn.ShieldBreak(0, 4.f);
    Stats(0)->SetShield(9.f);
    Advance(2.99);
    TestEqual(TEXT("3초 전까지 유지"), Stats(0)->GetShield(), 9.f);
    Advance(3.);
    TestEqual(TEXT("다른 보호막 5는 유지"), Stats(0)->GetShield(), 5.f);

    for (const TCHAR* Meal : {TEXT("Town.Meal.Volcano"), TEXT("Town.Meal.Volcano.DragonBones")})
    {
        Serve(Meal);
        Round->ApplyHit(Units[0].Unit, Units[1].Unit, Melee);
        TestEqual(TEXT("실제 첫 직격 화상"), Status(1, Status_Burning), 3);
        TestTrue(TEXT("첫 감소만 건너뜀"), Inn.HoldBurn(1) && !Inn.HoldBurn(1));
    }

    Serve(TEXT("Town.Meal.Mushroom"));
    Strike(0, 1, Melee);
    TestEqual(TEXT("첫 적 중독"), Status(1, Status_Poisoned), 2);
    Units[3].Unit->SetActorLocation(FVector(490.f, 0.f, 100.f));
    HP(1, 0.f);
    Inn.Death(1, 0);
    TestEqual(TEXT("가까운 적에게 남은 중독 전이"), Status(3, Status_Poisoned), 2);

    Serve(TEXT("Town.Meal.DesertOasis"));
    TestTrue(TEXT("처음 걸린 냉각 또는 기절만 무효"), !Inn.Stops(0, Status_Burning) && Inn.Stops(0, Status_Chilled)
        && !Inn.Stops(0, Status_Stunned));

    Serve(TEXT("Town.Meal.DwarfMine"));
    Units[0].Unit->NaturalArmor = 29.f;
    Strike(1, 0, Magic);
    TestEqual(TEXT("마법 타격은 방어력 감소 제외"), Inn.ArmorPenalty(1), 0.f);
    Strike(1, 0, Melee);
    TestEqual(TEXT("물리 타격 시 방어력 5당 1"), Inn.ArmorPenalty(1), 5.f);
    T = 4.;
    TestEqual(TEXT("방어력 감소 만료"), Inn.ArmorPenalty(1), 0.f);

    Serve(TEXT("Town.Meal.PirateHarbor"));
    Strike(1, 0, Shot);
    TestTrue(TEXT("첫 사격자 끌어당김"), Inn.Diners[0].bUsed && Round->Knockbacks.Contains(Units[1].UnitId));

    Serve(TEXT("Town.Meal.Witch"));
    Strike(0, 1, Melee);
    TestEqual(TEXT("저주 중 무료 기술 유지"), Inn.Cost(1, 0), 0);
    TestEqual(TEXT("저주 중 첫 유료 기술"), Inn.Cost(1, 3), 4);
    Inn.Cast(1, Magic, 4, true);
    TestEqual(TEXT("이후 정상 비용"), Inn.Cost(1, 3), 3);

    Serve(TEXT("Town.Meal.SkyIsland"));
    TestTrue(TEXT("추가 관통 한 번"), Inn.CanPierce(0) && Inn.Pierce(0)
        && !Inn.Pierce(0));

    Serve(TEXT("Town.Meal.WorldTree"));
    HP(0, 80.f);
    Gear.AttackCount = 4;
    Inn.Cast(0, Melee, 0, false);
    for (int32 Second = 1; Second <= 4; ++Second) Advance(Second);
    TestEqual(TEXT("네 번째 공격 뒤 매초 2씩 3회 회복"), Stats(0)->GetHP(), 86.f);

    Serve(TEXT("Town.Meal.CherryBlossom"));
    Units[1].Unit->SetActorLocation(FVector(150.f, 0.f, 100.f));
    Inn.ShieldBreak(0, 5.f);
    Inn.ShieldBreak(0, 5.f);
    TestEqual(TEXT("첫 보호막 소진 때만 근처 적에게 피해"), Stats(1)->GetHP(), 96.f);

    Serve(TEXT("Town.Meal.Bamboo"));
    FCombatRoundSkill Longer = Melee;
    Gear.WalkTotal = 299.f;
    Inn.Prepare(0, Longer, true);
    TestEqual(TEXT("3m 이동 전 사거리 유지"), Longer.HitRange, Melee.HitRange);
    Gear.WalkTotal = 300.f;
    Inn.Prepare(0, Longer, true);
    Inn.Prepare(0, Longer, true);
    TestEqual(TEXT("3m 이동 후 한 번 1m 연장"), Longer.HitRange, Melee.HitRange + 100.f);

    Serve(TEXT("Town.Meal.Glacier"));
    FCombatRoundSkill Frost = Magic;
    CombatItemPassives::Add(Frost, Status_Chilled, 2);
    Round->ApplyStatusesFromHit(1, Frost, 0);
    if (!TestTrue(TEXT("냉각 만료 예약"), !Round->ChillStacks[1].IsEmpty())) return false;
    T = Round->ChillStacks[1].Last().ExpireTime;
    Inn.ExpireChill(1);
    TestEqual(TEXT("냉각 수치에 따른 만료 피해"), Stats(1)->GetHP(), 94.f);

    Serve(TEXT("Town.Meal.SaltLake"));
    Strike(0, 1, Melee);
    float Ward = 16.f;
    Inn.Ward(1, Ward);
    Inn.Ward(1, Ward);
    TestEqual(TEXT("다음 보호막 한 번만 12 감소"), Ward, 4.f);

    Serve(TEXT("Town.Meal.GoblinJunk"));
    Units[0].Unit->SetCurrentMP(0);
    Inn.Cast(0, Magic, 3, true);
    Round->Actions[0].PendingAmmoCost = 1;
    Inn.Settled(0);
    Inn.Settled(0);
    TestTrue(TEXT("빗나간 행동의 마나 한 번 반환 및 탄약 소모 취소"), Units[0].Unit->GetCurrentMP() == 3 && Round->Actions[0].PendingAmmoCost == 0);

    Serve(TEXT("Town.Meal.OrcTribe"));
    float Power = 20.f;
    Inn.Modify(0, 1, Melee, Power);
    HP(0, 49.f);
    Inn.Modify(0, 1, Melee, Power);
    Inn.Modify(0, 1, Melee, Power);
    TestEqual(TEXT("상대 현재 HP가 더 높을 때 차이의 10% 한 번"), Power, 25.f);

    Serve(TEXT("Town.Meal.Skeleton"));
    Units[3].Unit->SetActorLocation(FVector(490.f, 0.f, 100.f));
    HP(1, 0.f);
    Inn.Death(1, 0);
    TestTrue(TEXT("첫 사망 근처 적 이동 정지"), Inn.BlocksWalk(3));
    T = 1.;
    TestFalse(TEXT("1초 뒤 이동 재개"), Inn.BlocksWalk(3));

    Serve(TEXT("Town.Meal.Giant"));
    Power = 19.f;
    Inn.Guard(1, 0, Melee, Power);
    TestEqual(TEXT("20 미만은 즉시 피해"), Power, 19.f);
    Power = 20.f;
    Inn.Guard(1, 0, Melee, Power);
    TestEqual(TEXT("20 이상 12 지연"), Power, 8.f);
    for (int32 Second = 1; Second <= 4; ++Second) Advance(Second);
    TestEqual(TEXT("지연 피해는 매초 4씩 세 번"), Stats(0)->GetHP(), 88.f);

    Serve(TEXT("Town.Meal.Crystal"));
    Strike(1, 0, Magic);
    Strike(1, 0, Magic);
    TestEqual(TEXT("처음 받은 마법 피해만 절반 반사"), Stats(1)->GetHP(), 90.f);

    Serve(TEXT("Town.Meal.MagicSchool"));
    TestEqual(TEXT("첫 마나 기술 1 감소"), Inn.Cost(0, 1), 0);
    Inn.Cast(0, Magic, 0, true);
    TestEqual(TEXT("비용이 0이 되어도 다음에는 정상 비용"), Inn.Cost(0, 1), 1);

    Serve(TEXT("Town.Meal.Clockwork"));
    Magic.CooldownSeconds = 3.f;
    Round->Skills.Add(Magic);
    Units[0].SkillIds.Add(Magic.SkillId);
    Round->Charges[0].Value = 2.f;
    Advance(3.);
    Round->Charges[0].Value = 1.f;
    Advance(6.);
    TestEqual(TEXT("3초 때의 충전량 복구"), Inn.Gauge(0, Magic, 1.f), 2.f);
    Inn.Cast(0, Magic, 3, true);
    TestEqual(TEXT("다음 시전 후 충전량 복구 종료"), Inn.Gauge(0, Magic, 1.f), 1.f);

    Serve(TEXT("Town.Meal.Moonlight"));
    HP(0, 50.f);
    Advance(1.);
    TestFalse(TEXT("절반 HP부터 적이 다른 대상 우선"), Inn.Allows(1, 0, true, false));
    TestTrue(TEXT("대체 대상 없으면 공격 허용"), Inn.Allows(1, 0, false, false));
    Advance(3.);
    TestTrue(TEXT("2초 뒤 우선순위 회복"), Inn.Allows(1, 0, true, false));

    Serve(TEXT("Town.Meal.Vampire"));
    HP(0, 60.f);
    for (int32 Index = 0; Index < 3; ++Index) Strike(0, 1, Melee);
    TestEqual(TEXT("직격마다 최대 5, 두 번만 흡혈"), Stats(0)->GetHP(), 70.f);

    Serve(TEXT("Town.Meal.Spider"));
    Strike(0, 1, Melee);
    TestFalse(TEXT("거리 3m에서는 회피 가능"), Inn.BlocksEvade(1));
    Strike(0, 3, Shot);
    TestTrue(TEXT("거리 3m 초과 첫 타격은 회피 봉쇄"), Inn.BlocksEvade(3));
    T = 3.;
    TestFalse(TEXT("3초 뒤 회피 가능"), Inn.BlocksEvade(3));

    for (const TCHAR* Meal : {TEXT("Town.Meal.Abyss"), TEXT("Town.Meal.Abyss.Atlantis")})
    {
        Serve(Meal);
        Strike(3, 0, Shot);
        TestFalse(TEXT("먹물에 맞으면 먼 적에게 공격 불가"), Inn.Allows(3, 0, false, false));
        TestTrue(TEXT("먼 적에게 접근은 가능"), Inn.Allows(3, 0, false, true));
        T = 3.;
        TestTrue(TEXT("먹물 만료"), Inn.Allows(3, 0, false, false));
    }

    Serve(TEXT("Town.Meal.WaterCity"));
    FCombatRoundSkill Ground = Magic;
    Ground.Kind = ECombatRoundSkillKind::GroundAttack;
    Ground.HitRange = 200.f;
    Inn.Released(0, Ground, Units[1].Unit->GetActorLocation());
    Advance(0.99);
    TestEqual(TEXT("1초 전에는 추가 피해 없음"), Stats(1)->GetHP(), 100.f);
    Advance(1.);
    TestEqual(TEXT("첫 지면 기술의 같은 위치에 30% 추가 피해"), Stats(1)->GetHP(), 94.f);

    Serve(TEXT("Town.Meal.KnightFortress"));
    Units[2].Unit->SetActorLocation(FVector(170.f, 0.f, 100.f));
    HP(0, 4.f);
    Power = 20.f;
    Inn.Guard(1, 2, Melee, Power);
    TestEqual(TEXT("가까운 아군 피해 3 분담"), Power, 17.f);
    TestEqual(TEXT("건빵 분담자는 최소 1 HP 유지"), Stats(0)->GetHP(), 1.f);

    Serve(TEXT("Town.Meal.Caravan"));
    Units[0].Unit->SetCurrentMP(0);
    Inn.Cast(0, Magic, 3, true);
    Inn.Cast(0, Magic, 3, true);
    TestEqual(TEXT("같은 기술 반복은 미발동"), Units[0].Unit->GetCurrentMP(), 0);
    Inn.Cast(0, Heal, 3, true);
    TestEqual(TEXT("다른 기술 사용 시 2 MP 반환"), Units[0].Unit->GetCurrentMP(), 2);

    Serve(TEXT("Town.Meal.ThiefAlley"));
    HP(1, 4.f);
    Strike(0, 1, Melee);
    Power = 20.f;
    Inn.Modify(0, 3, Melee, Power);
    Inn.Modify(0, 3, Melee, Power);
    TestEqual(TEXT("초과 피해는 다음 적에게 최대 10 한 번"), Power, 30.f);

    Serve(TEXT("Town.Meal.Festival"));
    Strike(0, 1, Melee);
    Strike(0, 3, Melee);
    Advance(1.);
    TestTrue(TEXT("두 적에게 한 번씩 폭발"), Status(1, Status_Burning) == 3 && Status(3, Status_Burning) == 3);

    Serve(TEXT("Town.Meal.Capital"));
    Inn.Impact(0, 2, Heal, 90.f, 0.f, false);
    Strike(2, 1, Melee);
    TestFalse(TEXT("지원 대상이 공격한 적을 우선"), Inn.Allows(0, 3, true, false));
    Inn.Cast(0, Melee, 0, false);
    TestTrue(TEXT("다음 공격 뒤 우선순위 복귀"), Inn.Allows(0, 3, true, false));

    Serve(TEXT("Town.Meal.TreasureChest"));
    Power = 20.f;
    Inn.Guard(1, 0, Magic, Power);
    for (int32 Index = 0; Index < 4; ++Index) Inn.Guard(1, 0, Melee, Power);
    TestEqual(TEXT("31G일 때 물리 피해 세 번만 4 감소"), Power, 8.f);

    for (const TCHAR* Meal : {TEXT("Town.Meal.Colosseum"), TEXT("Town.Meal.Colosseum.Outlaw")})
    {
        Serve(Meal);
        HP(3, 0.f);
        Inn.Death(3, 0);
        Power = 20.f;
        Inn.Modify(1, 0, Melee, Power);
        TestEqual(TEXT("적 하나만 남으면 받는 피해도 20% 증가"), Power, 24.f);
        T = 3.;
        Inn.Modify(0, 1, Melee, Power);
        TestEqual(TEXT("3초 후 종료"), Power, 24.f);
    }

    Serve(TEXT("Town.Meal.Circus"));
    Strike(0, 1, Melee);
    Power = 20.f;
    Inn.Modify(0, 1, Melee, Power);
    TestEqual(TEXT("같은 행동에서 같은 적 재타격 시 최대 9"), Power, 29.f);

    Serve(TEXT("Town.Meal.Sanctuary"));
    FCombatRoundSkill Dots = Magic;
    CombatItemPassives::Add(Dots, Status_Burning, 2);
    CombatItemPassives::Add(Dots, Status_Poisoned, 4);
    Round->ApplyStatusesFromHit(0, Dots, 1);
    Advance(4.);
    TestTrue(TEXT("4초에 가장 큰 지속 피해 상태만 해제"), Status(0, Status_Burning) == 2 && Status(0, Status_Poisoned) == 0);

    Serve(TEXT("Town.Meal.MageTower"));
    TestTrue(TEXT("첫 감전 방전만 추가 전이"), Inn.ExtendShock(0) && !Inn.ExtendShock(0));

    for (const TCHAR* Meal : {TEXT("Town.Meal.Cyberpunk"), TEXT("Town.Meal.Cyberpunk.Steam")})
    {
        Serve(Meal);
        Inn.Charge(0, 20.f, 1.);
        TestEqual(TEXT("공격 충전 25% 증가"), Inn.Gauge(0, Melee, 20.f), 25.f);
        TestEqual(TEXT("도움 기술은 증가 제외"), Inn.Gauge(0, Heal, 20.f), 20.f);
        Inn.Cast(0, Melee, 0, false);
        Inn.Charge(0, 20.f, 3.);
        TestEqual(TEXT("3초부터 20% 감소"), Inn.Gauge(0, Melee, 20.f), 16.f);
    }

    Serve(TEXT("Town.Meal.WhiteOrbit"));
    Inn.Stun(0, 1.);
    Strike(1, 0, Melee);
    Advance(1.);
    TestEqual(TEXT("첫 기절이 끝날 때 받은 피해 절반 회복"), Stats(0)->GetHP(), 90.f);
    TestEqual(TEXT("모든 마을 요리 효과 시험"), Tested.Num(), 41);

    Serve(TEXT("Town.Guest.Sori.Two"));
    Strike(0, 1, Melee);
    Inn.Cast(0, Melee, 0, false);
    Strike(0, 3, Melee);
    TestTrue(TEXT("서로 다른 행동의 두 적은 미달성"), Wins.IsEmpty());
    Strike(0, 1, Melee);
    TestTrue(TEXT("한 행동에서 두 적"), Wins.Contains(0));
    Serve(TEXT("Town.Guest.Sori.Three"));
    for (int32 Index = 0; Index < 3; ++Index) Strike(0, 1, Melee);
    TestTrue(TEXT("같은 적 세 번"), Wins.Contains(0));

    Serve(TEXT("Town.Guest.Bom.Walk"));
    Gear.WalkTotal = 500.f;
    Advance(5.);
    TestTrue(TEXT("5초까지 5m 걸음"), Wins.Contains(0));
    Serve(TEXT("Town.Guest.Bom.Stand"));
    Strike(0, 1, Melee);
    Strike(0, 1, Melee);
    Advance(2.99);
    TestTrue(TEXT("정지 3초 미만은 미달성"), Wins.IsEmpty());
    Advance(3.);
    TestTrue(TEXT("3초 서서 두 번 타격"), Wins.Contains(0));

    Round->CombatReport.Units[1].MonsterId = TEXT("Wolf");
    Round->CombatReport.Units[3].MonsterId = TEXT("Orc");
    Serve(TEXT("Town.Guest.Dam.First"));
    Strike(0, 3, Melee);
    Strike(0, 1, Melee);
    TestTrue(TEXT("첫 붓질에서 다른 종을 맞혔으면 실패"), Wins.IsEmpty());
    Serve(TEXT("Town.Guest.Dam.First"));
    Strike(0, 1, Melee);
    TestEqual(TEXT("첫 붓질의 몬스터 기록"), Wins.FindRef(0), 1);
    Serve(TEXT("Town.Guest.Dam.Last"));
    HP(1, 5.f);
    Strike(0, 1, Melee);
    TestEqual(TEXT("마지막 붓질 직접 처치"), Wins.FindRef(0), 1);

    Serve(TEXT("Town.Guest.Jin.Vanguard"));
    Strike(0, 3, Melee);
    Inn.Death(1, 0);
    TestTrue(TEXT("먼저 맞힌 적이 아닌 경우 미달성"), Wins.IsEmpty());
    Inn.Death(3, 0);
    TestEqual(TEXT("처음 타격한 상대 슬롯 기록"), Wins.FindRef(0), 3);
    Serve(TEXT("Town.Guest.Jin.Revenge"));
    Inn.Impact(1, 0, Melee, 100.f, 5.f, true);
    Strike(3, 0, Melee);
    Inn.Death(3, 0);
    TestEqual(TEXT("보호막을 넘어 처음 HP를 깎은 상대 기록"), Wins.FindRef(0), 3);

    const auto Tag = [](const TCHAR* Value) { return FGameplayTag::RequestGameplayTag(Value); };
    const FGameplayTag Slot = URunEquipmentCatalog::GetWeaponSlot(0);
    FCombatRoundSkill Fan = Melee;
    Fan.DamageWeaponSlot = Slot;
    Fan.Variant.Shape = Tag(TEXT("Skill.Shape.Slash.Fan"));
    Fan.EffectTags.AddTag(Fan.Variant.Shape);
    Fan.Variant.LengthCm = 200.f;
    Fan.Variant.AngleDegrees = 90.f;
    FCombatRoundSkill Sharp = Fan;
    TestFalse(TEXT("다른 손의 참격은 변경하지 않음"), RunInnCombat::TuneSlash(Fan, URunEquipmentCatalog::GetWeaponSlot(1), Tag(TEXT("Town.Guest.Tan.Wide"))));
    TestTrue(TEXT("넓게 벼리기"), RunInnCombat::TuneSlash(Fan, Slot, Tag(TEXT("Town.Guest.Tan.Wide"))));
    TestTrue(TEXT("각도 40도 증가와 길이 15% 감소"), Fan.Variant.AngleDegrees == 130.f && FMath::IsNearlyEqual(Fan.Variant.LengthCm, 170.f));
    TestTrue(TEXT("날카롭게 벼리기"), RunInnCombat::TuneSlash(Sharp, Slot, Tag(TEXT("Town.Guest.Tan.Sharp"))));
    TestTrue(TEXT("각도 25도 감소와 위력 15% 증가"), Sharp.Variant.AngleDegrees == 65.f && FMath::IsNearlyEqual(Sharp.Variant.PowerScale, 1.15f));

    Member.Items.SetNum(2);
    Member.Items[0].ItemInstanceId = FGuid::NewGuid();
    Member.Items[1].ItemInstanceId = FGuid::NewGuid();
    FRunEquipmentSlot& Anchor = Member.Equipment.Slots.AddDefaulted_GetRef();
    Anchor.ItemIndex = 0;
    Anchor.SlotTag = Tag(TEXT("Equipment.Slot.Accessory"));
    Serve(TEXT("Town.Guest.Ran.Hands"));
    Gear.AttackCount = 4;
    Inn.Cast(0, Melee, 0, false);
    TestTrue(TEXT("네 번째 공격으로 손 본뜨기 달성"), Wins.Contains(0));
    Serve(TEXT("Town.Guest.Ran.Feet"));
    Gear.WalkTotal = 400.f;
    Advance(1.);
    TestTrue(TEXT("4m 이동으로 발 본뜨기 달성"), Wins.Contains(0));
    Serve(TEXT("Town.Guest.Isol.Loose"));
    TestEqual(TEXT("느슨한 매듭 회피 거리 75cm 증가"), Inn.EvadeDistance(0, 100.f), 175.f);
    Serve(TEXT("Town.Guest.Isol.Tight"));
    TestTrue(TEXT("단단한 매듭 회피 불가"), Inn.BlocksEvade(0));

    FRunInnSeat Seat;
    Seat.ItemId = Member.Items[0].ItemInstanceId;
    Seat.OtherItemId = Member.Items[1].ItemInstanceId;
    for (auto& Item : Member.Items) Item.Tags.AddTag(Tag(TEXT("Item.Accessory.Ring")));
    const FGameplayTag From = Tag(TEXT("Item.Passive.AllyShield"));
    const FGameplayTag To = Tag(TEXT("Item.Passive.ControlGuard"));
    Member.Items[0].Tags.AddTag(From);
    Member.Items[1].Tags.AddTag(To);
    Member.Items[0].Armor = 2;
    Member.Items[1].Armor = 8;
    FRunPartyMember Trial;
    Seat.Active = Tag(TEXT("Town.Guest.Eunha.Passive"));
    if (!TestTrue(TEXT("가방 장신구의 고유 효과만 빌림"), RunInnCombat::AccessoryLoadout(Member, &Seat, Trial))) return false;
    TestTrue(TEXT("장착품 수치 보존과 고유 효과 교체"), Trial.Items[0].Armor == 2 && Trial.Items[0].Tags.HasTag(To)
        && !Trial.Items[0].Tags.HasTag(From));
    Seat.Active = Tag(TEXT("Town.Guest.Eunha.Base"));
    if (!TestTrue(TEXT("가방 장신구의 수치만 빌림"), RunInnCombat::AccessoryLoadout(Member, &Seat, Trial))) return false;
    TestTrue(TEXT("장착품 고유 효과와 모든 원본 보존"), Trial.Items[0].Armor == 8 && Trial.Items[0].Tags.HasTag(From)
        && Member.Items[0].Armor == 2 && Member.Items[0].Tags.HasTag(From));
    Round->ResetAutoBattleRuntime();
    TestTrue(TEXT("다음 전투에 식탁 효과와 약속 실적 잔류 없음"), Inn.Diners.IsEmpty() && Wins.IsEmpty());
    return true;
}

#endif
