#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TodoReviewWindowPlacement.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor.h"
#include "Game/GameModes/CombatDebugGameMode.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "Unit/UnitBase.h"
#include "UObject/StrongObjectPtr.h"

namespace CombatSkillHastePIE
{
    // One auto battle action start observed in PIE.
    // PIE에서 관측한 자동 전투 행동 시작 한 건입니다.
    struct FStart
    {
        double SimSeconds = 0.0;
        double WorldSeconds = 0.0;
        float Speed = 0.f;
        float Scale = 1.f;
        FName SkillId;
    };

    struct FTrack
    {
        FString Name;
        bool bEnemy = false;
        float LastStart = -1.f;
        TArray<FStart> Starts;
        FString Montage;
        float PlayRate = 0.f;
        float PlayRateError = 0.f;
    };

    double Median(TArray<double> Values)
    {
        Values.Sort();
        return Values.IsEmpty() ? 0.0 : Values[Values.Num() / 2];
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatSkillHastePIETest, "ProjectA.Combat.SkillHastePIE", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatSkillHastePIETest::RunTest(const FString& Parameters)
{
    using namespace CombatSkillHastePIE;
    if (!TestFalse(TEXT("기존 PIE 세션이 없어야 한다"), GEditor->IsPlaySessionInProgress())) return false;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings(NewObject<ULevelEditorPlaySettings>());
    Settings->SetPlayNetMode(PIE_Standalone);
    Settings->SetPlayNumberOfClients(1);
    Settings->SetRunUnderOneProcess(true);
    Settings->bLaunchSeparateServer = false;
    if (!TodoReviewWindowPlacement::Configure(this, Settings.Get())) return false;
    FRequestPlaySessionParams Params;
    Params.EditorPlaySettings = Settings.Get();
    Params.SessionDestination = EPlaySessionDestinationType::InProcess;
    Params.WorldType = EPlaySessionWorldType::PlayInEditor;
    Params.bAllowOnlineSubsystem = false;
    Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Development/DebugCombat");
    GEditor->RequestPlaySession(Params);

    // Every profession fights one durable enemy with its real Blueprint, animation instance and montages; only the agility differs between them.
    // 모든 직업이 실제 Blueprint·애니메이션 인스턴스·몽타주로 죽지 않는 적 하나와 싸우며 직업 간 차이는 민첩뿐입니다.
    auto Measure = [this, Settings, bStarted = false, Tracks = TMap<int32, FTrack>()]() mutable
    {
        constexpr int32 RequiredStarts = 7;
        UWorld* World = GEditor->PlayWorld;
        ACombatDebugGameMode* Mode = World ? World->GetAuthGameMode<ACombatDebugGameMode>() : nullptr;
        ACombatManager* Combat = Mode ? Mode->GetCombatManager() : nullptr;
        ACombatRoundCoordinator* Round = Combat ? Combat->GetRoundCoordinator() : nullptr;
        APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
        if (!Round || !Controller) return false;
        FText Error;
        if (!bStarted)
        {
            if (Round->GetView().Phase != ECombatRoundPhase::Planning || Round->GetView().Units.Num() != 2) return false;
            TArray<FName> ClassIds;
            TArray<FText> ClassNames;
            Mode->GetDebugSpawnOptions(false, ClassIds, ClassNames);
            for (const FName ClassId : ClassIds)
            {
                int32 UnitId = INDEX_NONE;
                if (ClassId != TEXT("Warrior") && !TestTrue(FString::Printf(TEXT("디버그 %s 추가 %s"), *ClassId.ToString(), *Error.ToString()), Mode->SpawnDebugUnit(Controller, false, ClassId, UnitId, Error))) return true;
            }
            TArray<int32> UnitIds;
            for (const FCombatRoundUnitView& Entry : Round->GetView().Units) UnitIds.Add(Entry.UnitId);
            for (const int32 UnitId : UnitIds)
            {
                if (!TestTrue(TEXT("측정 중 아무도 쓰러지지 않게 체력 설정 ") + Error.ToString(), Round->SetDebugUnitHealth(Controller, UnitId, 100000.f, 100000.f, Error))) return true;
            }
            if (!TestTrue(TEXT("자동 전투 시작 ") + Error.ToString(), Round->SetDebugAutoBattle(Controller, true, Error))) return true;
            bStarted = true;
            return false;
        }
        bool bEnough = true;
        for (const FCombatRoundUnitView& Entry : Round->GetView().Units)
        {
            if (!Entry.Unit) continue;
            FTrack& Track = Tracks.FindOrAdd(Entry.UnitId);
            if (Track.Name.IsEmpty())
            {
                Track.Name = Entry.Unit->RuntimeCharacterName.IsEmpty() ? Entry.Unit->GetName() : Entry.Unit->RuntimeCharacterName.ToString();
                Track.bEnemy = Entry.bEnemy;
            }
            if (!Entry.Command.SkillId.IsNone() && Entry.StartDelay != Track.LastStart)
            {
                Track.LastStart = Entry.StartDelay;
                Track.Starts.Add({Entry.StartDelay, World->GetTimeSeconds(), Entry.Speed, Entry.ActionTimeScale, Entry.Command.SkillId});
            }
            // A montage without a release section is not fitted to the windup, so its play rate is exactly the inverse of the scale.
            // 발동 섹션이 없는 몽타주는 선딜에 맞추지 않으므로 재생 속도가 정확히 배율의 역수입니다.
            UAnimInstance* Anim = Entry.ActionPhase == ECombatRoundActionPhase::Casting && Entry.Unit->GetMesh() ? Entry.Unit->GetMesh()->GetAnimInstance() : nullptr;
            UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
            if (Montage && Montage->GetSectionIndex(AUnitBase::SpellReleaseSection) == INDEX_NONE)
            {
                Track.Montage = Montage->GetName();
                Track.PlayRate = Anim->Montage_GetPlayRate(Montage);
                Track.PlayRateError = FMath::Max(Track.PlayRateError, FMath::Abs(Track.PlayRate - 1.f / Entry.ActionTimeScale));
            }
            bEnough &= Entry.bEnemy || Track.Starts.Num() >= RequiredStarts;
        }
        if (!bEnough) return false;

        // Compare units that share one skill: the same authored cycle must shrink by each unit's own scale.
        // 같은 스킬을 쓰는 유닛끼리 비교합니다. 작성된 주기가 같으므로 유닛마다 자기 배율만큼 줄어야 합니다.
        struct FCycle
        {
            FString Name;
            float Scale = 1.f;
            double Interval = 0.0;
        };
        TMap<FName, TArray<FCycle>> Cycles;
        for (const TPair<int32, FTrack>& Pair : Tracks)
        {
            const FTrack& Track = Pair.Value;
            if (Track.Starts.Num() < 3) continue;
            TArray<double> Sim;
            TArray<double> Real;
            bool bSameAction = true;
            const FStart& Last = Track.Starts.Last();
            // The first interval contains the opening approach walk, so cycles are measured from the second action on.
            // 첫 간격에는 전투 시작 접근 이동이 들어 있으므로 주기는 두 번째 행동부터 잽니다.
            for (int32 Index = 2; Index < Track.Starts.Num(); ++Index)
            {
                Sim.Add(Track.Starts[Index].SimSeconds - Track.Starts[Index - 1].SimSeconds);
                Real.Add(Track.Starts[Index].WorldSeconds - Track.Starts[Index - 1].WorldSeconds);
                bSameAction &= Track.Starts[Index].SkillId == Last.SkillId && Track.Starts[Index].Scale == Last.Scale;
            }
            for (const FStart& Start : Track.Starts) TestEqual(Track.Name + TEXT(": 행동 시작 시 배율 = 10 ÷ 틱 충전"), Start.Scale, CombatRoundRules::SkillTimeScale(Start.Speed), 0.0001f);
            const FCombatRoundSkill* Skill = Round->FindSkill(Last.SkillId, Pair.Key);
            if (!TestNotNull(Track.Name + TEXT(": 사용한 스킬 확인"), Skill)) continue;
            const double Interval = Median(Sim);
            AddInfo(FString::Printf(TEXT("%s%s: 속도 %g, 배율 %.3f, 스킬 %s 기본 충전 %.2f초, 행동 %d회, 행동 간격 중앙값 %.3f초(실시간 %.3f초), 간격 ÷ 배율 %.3f초, 몽타주 %s 재생 속도 %.3f"),
                Track.bEnemy ? TEXT("[적] ") : TEXT(""), *Track.Name, Last.Speed, Last.Scale, *Last.SkillId.ToString(), Skill->CooldownSeconds, Track.Starts.Num(), Interval, Median(Real), Interval / Last.Scale,
                Track.Montage.IsEmpty() ? TEXT("-") : *Track.Montage, Track.PlayRate));
            if (!Track.Montage.IsEmpty()) TestTrue(Track.Name + TEXT(": 몽타주 재생 속도 = 1 / 배율"), Track.PlayRateError <= 0.001f);
            if (Track.bEnemy) continue;
            // An ally fills the authored charge × its scale on average; the fixed tick phase and one carried tick can shorten one interval by up to two ticks.
            // 아군은 평균적으로 작성된 충전 × 배율만큼 충전하며 고정된 틱 위상과 이월된 한 틱이 한 간격을 최대 두 틱까지 줄일 수 있습니다.
            for (const double Value : Sim) TestTrue(Track.Name + TEXT(": 충전 시간보다 두 틱 넘게 빨리 행동하지 않음"), Value >= Skill->CooldownSeconds * Last.Scale - 2 * CombatRoundRules::ChargeTickSeconds - 0.02);
            if (bSameAction) Cycles.FindOrAdd(Last.SkillId).Add({Track.Name, Last.Scale, Interval});
        }
        bool bCompared = false;
        for (TPair<FName, TArray<FCycle>>& Pair : Cycles)
        {
            TArray<FCycle>& Group = Pair.Value;
            Group.Sort([](const FCycle& A, const FCycle& B) { return A.Scale < B.Scale; });
            if (Group.Num() < 2 || Group[0].Scale == Group.Last().Scale) continue;
            bCompared = true;
            const FCycle& Fast = Group[0];
            const FCycle& Slow = Group.Last();
            TestTrue(FString::Printf(TEXT("%s: 민첩이 높은 %s(%.3f초)가 %s(%.3f초)보다 자주 행동"), *Pair.Key.ToString(), *Fast.Name, Fast.Interval, *Slow.Name, Slow.Interval), Fast.Interval < Slow.Interval);
            for (const FCycle& Cycle : Group)
            {
                // Charge fills on whole ticks, so each unit's interval can sit a tick away from the authored cycle.
                // 충전은 틱 단위로 차므로 유닛마다 간격이 작성된 주기에서 한 틱만큼 벗어날 수 있습니다.
                const double TickSlack = CombatRoundRules::ChargeTickSeconds / Cycle.Scale + CombatRoundRules::ChargeTickSeconds / Slow.Scale;
                TestTrue(FString::Printf(TEXT("%s: %s의 간격 ÷ 배율(%.3f초)이 %s(%.3f초)와 5%% + 유닛별 한 틱 이내"), *Pair.Key.ToString(), *Cycle.Name, Cycle.Interval / Cycle.Scale, *Slow.Name, Slow.Interval / Slow.Scale),
                    FMath::IsNearlyEqual(Cycle.Interval / Cycle.Scale, Slow.Interval / Slow.Scale, 0.05 * Slow.Interval / Slow.Scale + TickSlack));
            }
        }
        TestTrue(TEXT("민첩이 다른 유닛이 같은 스킬로 행동 간격을 비교"), bCompared);
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand(MoveTemp(Measure), [this]() { AddError(TEXT("스킬 가속 PIE 측정 시간 초과")); return true; }, 90.f));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
