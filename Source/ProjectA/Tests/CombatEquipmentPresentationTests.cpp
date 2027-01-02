#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GAS/Attribute/AS_Unit.h"
#include "Game/Run/RunItemAiRules.h"
#include "NiagaraSystem.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatEquipmentPresentationTest, "ProjectA.Combat.Equipment.MotionPresentation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatEquipmentPresentationTest::RunTest(const FString& Parameters)
{
    const UProjectAAutoBattleSettings& Settings = *GetDefault<UProjectAAutoBattleSettings>();
    UAnimSequence* Roll = Settings.RollAnimation.LoadSynchronous();
    if (!TestNotNull(TEXT("구르기 애니메이션"), Roll)) return false;
    TestNotNull(TEXT("점멸 출발·도착 이펙트"), Settings.BlinkEffect.LoadSynchronous());
    TestTrue(TEXT("점멸 상대 변환 유효"), Settings.BlinkTransform.IsValid());
    UClass* AnimClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"));
    if (!TestNotNull(TEXT("플레이어 애니메이션 블루프린트"), AnimClass)) return false;
    const float OriginalRate = Roll->RateScale;
    for (const bool bMoon : {false, true})
    {
        const FName Effect = bMoon ? TEXT("MoonRoll") : TEXT("Roll");
        const TCHAR* BodyPath = bMoon
            ? TEXT("/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Quinn/SK_Quinn.SK_Quinn")
            : TEXT("/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Manny/SK_Manny.SK_Manny");
        USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, BodyPath);
        if (!TestNotNull(TEXT("착용자 메시"), Body)) return false;
        ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
        if (!TestNotNull(TEXT("신발 연출 월드"), World.Get())) return false;
        ACombatRoundCoordinator* Round = World->SpawnActor<ACombatRoundCoordinator>();
        if (!TestNotNull(TEXT("전투 조정자"), Round)) return false;
        Round->bAutoBattle = true;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            AUnitBase* Unit = World->SpawnActor<AUnitBase>(FVector(Index * 400.f, 0.f, 100.f), FRotator::ZeroRotator);
            if (!TestNotNull(TEXT("전투 유닛"), Unit)) return false;
            Unit->GetAttributeSet()->InitMaxHP(100.f);
            FCombatRoundUnitView& Entry = Round->View.Units.AddDefaulted_GetRef();
            Entry.Unit = Unit;
            Entry.UnitId = Index + 1;
            Entry.bEnemy = Index != 0;
            Entry.HP = 100.f;
            Round->Passives.AddDefaulted();
            Round->Actions.AddDefaulted_GetRef().OriginalLocation = Unit->GetActorLocation();
        }
        AUnitBase* Hero = Round->View.Units[0].Unit;
        const FVector Start = Hero->GetActorLocation();
        Hero->GetMesh()->SetSkeletalMeshAsset(Body);
        Hero->GetMesh()->SetAnimInstanceClass(AnimClass);
        // Actor dispatch skips the real multicast until the test world initializes its actors.
        // 테스트 월드의 액터가 초기화되어야 실제 멀티캐스트가 실행됩니다.
        World->InitializeActorsForPlay(FURL(), false);
        Hero->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        UAnimInstance* Anim = Hero->GetMesh()->GetAnimInstance();
        if (!TestNotNull(TEXT("실제 착용자 애니메이션 인스턴스"), Anim)) return false;
        CombatItemPassives::FState& State = Round->Passives[0];
        State.Equip(FGameplayTagContainer(RunItemPassives::Effect(Effect)));
        State.Tags.AddTag(RunItemAiTags::MoveRetreat);
        Round->View.Units[0].HP = 20.f;
        TestTrue(TEXT("구르기 장착 중 위기 후퇴"), Round->TryEquipmentMove(0, nullptr));
        TestFalse(TEXT("위기 후퇴에는 신발 연출 없음"), Anim->IsPlayingSlotAnimation(Roll, TEXT("DefaultSlot")));
        State = CombatItemPassives::FState();
        State.LastPosition = Start;
        State.Equip(FGameplayTagContainer(RunItemPassives::Effect(Effect)));
        Round->View.Units[0].HP = 100.f;
        TestFalse(TEXT("근접 공격 전에는 이동 거부"), Round->TryEquipmentMove(0, nullptr));
        TestFalse(TEXT("거부된 이동에는 연출 없음"), Anim->IsPlayingSlotAnimation(Roll, TEXT("DefaultSlot")));
        State.bAfterMelee = true;
        State.LastTarget = 2;
        TestTrue(TEXT("근접 공격 후 신발 이동 승인"), Round->TryEquipmentMove(0, nullptr));
        UAnimMontage* Montage = nullptr;
        if (!TestTrue(TEXT("구르기 슬롯 재생"), Anim->IsPlayingSlotAnimation(Roll, TEXT("DefaultSlot"), Montage))) return false;
        const FAnimMontageInstance* Instance = Anim->GetActiveInstanceForMontage(Montage);
        TestTrue(TEXT("루트 이동 차단"), Instance && Instance->IsRootMotionDisabled());
        TestEqual(TEXT("서버의 신발 이동 시간에 맞춰 재생"), Montage->GetPlayLength() / Anim->Montage_GetPlayRate(Montage), static_cast<float>(State.MoveEnd - Round->SimulationTime), 0.001f);
        TestTrue(TEXT("애니메이션이 즉시 위치를 변경하지 않음"), Start.Equals(Hero->GetActorLocation()));
        TestEqual(TEXT("원본 애니메이션 재생 속도 유지"), Roll->RateScale, OriginalRate);
        Round->TryEquipmentMove(0, nullptr);
        TestTrue(TEXT("진행 중에 같은 연출을 다시 시작하지 않음"), Anim->GetCurrentActiveMontage() == Montage);
        Hero->GetMesh()->TickAnimation(0.05f, false);
        Instance = Anim->GetActiveInstanceForMontage(Montage);
        TestTrue(TEXT("구르기 프레임 진행"), Instance && Instance->GetPosition() > 0.f);
        TestTrue(TEXT("애니메이션만 진행해도 서버 위치 유지"), Start.Equals(Hero->GetActorLocation()));
        const FVector Goal = State.Destination;
        for (int32 Step = 0; Step < 40 && State.bMoving; ++Step)
        {
            Round->SimulationTime += 0.01;
            Round->UpdateEquipment(0, 0.01f);
        }
        TestTrue(TEXT("서버 이동이 승인된 착지점에서 종료"), !State.bMoving && Hero->GetActorLocation().Equals(Goal, 2.f));
    }
    return true;
}

#endif
