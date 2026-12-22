#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GAS/Attribute/AS_Unit.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunWeaponActives.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatKnockbackTest, "ProjectA.Combat.Knockback.BowBashPushesSurvivor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatKnockbackTest::RunTest(const FString& Parameters)
{
    // Resolve the shipped bow actives so the pushed distance follows the catalog row.
    // 밀려나는 거리가 목록의 행을 따르도록 실제 활 액티브를 해석합니다.
    FRunEquipmentVisual Bow;
    Bow.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
    if (!TestTrue(TEXT("물푸레나무 활 태그"), RunWeaponActives::AppendTags(TEXT("Weapon_Bow_White"), Bow.ItemTags))) return false;
    FCombatRoundUnitView Wielder;
    Wielder.UnitId = 1;
    TArray<FCombatRoundSkill> Skills;
    TSet<FSoftObjectPath> Replaced;
    FText Error;
    if (!TestTrue(TEXT("활 액티브"), RunWeaponActives::Append({Bow}, Wielder, Skills, Replaced, Error))) return false;
    const FCombatRoundSkill* Bash = CombatSkillVariants::Find(Skills, TEXT("Skill.Active.BowBash"), Wielder.UnitId);
    const FCombatRoundSkill* Shot = CombatSkillVariants::Find(Skills, TEXT("Skill.Active.Shot"), Wielder.UnitId);
    if (!TestNotNull(TEXT("활몸 치기"), Bash) || !TestNotNull(TEXT("사격"), Shot)) return false;
    TestEqual(TEXT("활몸 치기는 1m 밀어냄"), Bash->KnockbackCm, 100.f);
    TestEqual(TEXT("사격은 밀어내지 않음"), Shot->KnockbackCm, 0.f);
    TestTrue(TEXT("장착 미리보기에 넉백 표시"), RunWeaponActives::PreviewEquipped(*Bash).Values.ToString().Contains(TEXT("넉백 1m")));
    TestFalse(TEXT("넉백이 없으면 표시 생략"), RunWeaponActives::PreviewEquipped(*Shot).Values.ToString().Contains(TEXT("넉백")));

    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("넉백 판정용 월드"), World.Get())) return false;
    ACombatRoundCoordinator* Coordinator = World->SpawnActor<ACombatRoundCoordinator>();
    if (!TestNotNull(TEXT("서버 조정자"), Coordinator)) return false;
    Coordinator->bAutoBattle = true;
    Coordinator->View.Phase = ECombatRoundPhase::Resolving;
    const FVector Origin(0.f, 0.f, 100.f);
    const auto Spawn = [&](const FVector& Position, bool bEnemy) -> AUnitBase*
    {
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AUnitBase* Unit = World->SpawnActor<AUnitBase>(Position, FRotator::ZeroRotator, Args);
        if (!Unit) return nullptr;
        Unit->SetTeam(bEnemy ? ETeam::Enemy : ETeam::Player);
        UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
        ASC->InitAbilityActorInfo(Unit, Unit);
        ASC->AddAttributeSetSubobject(Unit->GetAttributeSet());
        Unit->GetAttributeSet()->InitMaxHP(100.f);
        Unit->GetAttributeSet()->InitHP(100.f);
        FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
        Entry.UnitId = Coordinator->View.Units.Num();
        Entry.Unit = Unit;
        Entry.HP = 100.f;
        Entry.bEnemy = bEnemy;
        Unit->UnitIndex = Entry.UnitId;
        Coordinator->Actions.AddDefaulted_GetRef().OriginalLocation = Position;
        return Unit;
    };
    AUnitBase* Hero = Spawn(Origin, false);
    AUnitBase* Foe = Spawn(Origin + FVector(120.f, 0.f, 0.f), true);
    if (!TestTrue(TEXT("공격자와 피격자"), Hero && Foe)) return false;
    Coordinator->ResetAutoBattleRuntime();
    const auto Advance = [&](int32 Steps)
    {
        for (int32 Step = 0; Step < Steps; ++Step)
        {
            Coordinator->SimulationTime += 0.01;
            Coordinator->AdvanceKnockbacks(0.01f);
        }
    };

    // The hit resolves at the impact position, then the fixed step slides the survivor away from the attacker.
    // 피격은 맞은 위치에서 처리하고 이후 고정 스텝이 생존한 대상을 공격자 반대편으로 미끄러뜨립니다.
    FCombatRoundSkill Hit = *Bash;
    Hit.Power = 20.f;
    const FVector Start = Foe->GetActorLocation();
    Coordinator->SimulationTime = 1.0;
    Coordinator->View.ElapsedSeconds = 1.f;
    Coordinator->ApplyHit(Hero, Foe, Hit);
    TestTrue(TEXT("활몸 치기 피해 적용"), Foe->GetAttributeSet()->GetHP() < 100.f);
    TestTrue(TEXT("피격 즉시 순간이동하지 않음"), Coordinator->Knockbacks.Contains(2) && Foe->GetActorLocation().Equals(Start));
    TestFalse(TEXT("밀려나는 동안 보행 불가"), Coordinator->MoveUnitToward(1, Origin, 300.f, 0.01f));
    TestTrue(TEXT("보행 시도는 위치를 바꾸지 않음"), Foe->GetActorLocation().Equals(Start));
    Advance(10);
    TestEqual(TEXT("감속하므로 절반 시간에 75cm 이동"), static_cast<float>(Foe->GetActorLocation().X - Start.X), 75.f, 1.f);
    Advance(15);
    TestTrue(TEXT("공격자 반대편으로 1m 이동 후 정지"), Coordinator->Knockbacks.IsEmpty() && Foe->GetActorLocation().Equals(Start + FVector(100.f, 0.f, 0.f), 0.5f));
    const CombatItemPassives::FState& Pushed = Coordinator->Passives[1];
    TestTrue(TEXT("밀려남은 도보 거리에서 제외"), Pushed.Walked == 0.f
        && Pushed.Distance == 0.f
        && Pushed.WalkTotal == 0.f);
    TestTrue(TEXT("밀려남도 이동 시각은 갱신"), Coordinator->View.Units[1].LastMovementSeconds > 1.f);
    Coordinator->MoveUnitToward(1, Start, 300.f, 0.1f);
    TestTrue(TEXT("정지한 뒤에는 다시 보행"), Foe->GetActorLocation().X < Start.X + 90.0);

    FCombatRoundSkill Plain = Hit;
    Plain.KnockbackCm = 0.f;
    const FVector Held = Foe->GetActorLocation();
    Coordinator->ApplyHit(Hero, Foe, Plain);
    Advance(25);
    TestTrue(TEXT("넉백이 없는 스킬은 밀어내지 않음"), Coordinator->Knockbacks.IsEmpty() && Foe->GetActorLocation().Equals(Held));

    // A wall 30cm behind the target cuts the slide short.
    // 대상 뒤 30cm에 있는 벽은 미끄러짐을 중간에 멈춥니다.
    Foe->SetActorLocation(Start);
    Foe->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    AActor* Wall = World->SpawnActor<AActor>();
    UBoxComponent* Box = Wall ? NewObject<UBoxComponent>(Wall) : nullptr;
    if (!TestNotNull(TEXT("벽"), Box)) return false;
    Wall->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(10.f, 300.f, 300.f));
    Box->SetCollisionObjectType(ECC_WorldStatic);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->RegisterComponent();
    Wall->SetActorLocation(Start + FVector(Foe->GetCapsuleComponent()->GetScaledCapsuleRadius() + 40.f, 0.f, 0.f));
    Coordinator->ApplyHit(Hero, Foe, Hit);
    Advance(25);
    TestTrue(TEXT("벽에 닿으면 정지"), Coordinator->Knockbacks.IsEmpty() && FMath::IsNearlyEqual(Foe->GetActorLocation().X, Start.X + 30.0, 2.0));

    Wall->Destroy();
    Foe->SetActorLocation(Start);
    Foe->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), 1.f);
    Coordinator->View.Units[1].HP = 1.f;
    Coordinator->ApplyHit(Hero, Foe, Hit);
    TestTrue(TEXT("처치한 대상은 밀어내지 않음"), !Foe->IsUnitAlive() && Coordinator->Knockbacks.IsEmpty());
    Coordinator->CleanupUnits();
    return true;
}

#endif
