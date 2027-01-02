#include "Game/Encounter/EncounterPresentationAssets.h"

#include "Combat/Round/CombatStatusSettings.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunFirearms.h"
#include "Game/Run/RunNoonDuel.h"
#include "Game/Run/RunRobots.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunWeaponActives.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"

namespace EncounterPresentationAssets
{
    void BeginArenaTransition()
    {
#if PLATFORM_WINDOWS && WITH_EDITOR
        if (GIsEditor || !FApp::CanEverRender()
            || !FParse::Param(FCommandLine::Get(), TEXT("game"))) return;
        // Keep draw submission serial only while the Windows standalone preview swaps scenes and shows its first portraits.
        // 윈도우 독립 실행에서 장면이 바뀌고 첫 초상화가 표시되는 동안만 렌더링 명령을 순서대로 제출합니다.
        static const FName Transition(TEXT("ProjectA.ArenaTransition"));
        bool bChanged = false;
        const TCHAR* Keys[] = {TEXT("r.ParallelBasePass"), TEXT("r.ParallelPrePass"), TEXT("r.ParallelTranslucency"), TEXT("r.ParallelShadows"), TEXT("r.ParallelVelocity")};
        for (const TCHAR* Key : Keys)
        {
            auto* Setting = IConsoleManager::Get().FindConsoleVariable(Key);
            if (!Setting || !Setting->GetInt()
                || (Setting->GetFlags() & ECVF_SetByMask) != ECVF_SetByConstructor) continue;
            Setting->Set(0, ECVF_SetByPluginLowPriority, Transition);
            bChanged = true;
        }
        if (!bChanged) return;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Frames = 12](float) mutable
        {
            if (--Frames > 0) return true;
            IConsoleManager::Get().UnsetAllConsoleVariablesWithTag(Transition, ECVF_SetByPluginLowPriority);
            return false;
        }));
#endif
    }

    void Equipment(const FGameplayTagContainer& Tags, TArray<FSoftObjectPath>& Paths)
    {
        if (Tags.HasTag(RunFirearms::WeaponTag()))
        {
            for (const auto Tag : Tags)
            {
                const auto* Gun = RunFirearms::Find(Tag.GetTagName());
                if (!Gun) continue;
                Paths.AddUnique(Gun->FireAnimation);
                Paths.AddUnique(Gun->ReloadAnimation);
            }
        }
        static const auto Roll = FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.Roll"));
        static const auto Moon = FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.MoonRoll"));
        static const auto Blink = FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.Blink"));
        if (Tags.HasTagExact(Roll) || Tags.HasTagExact(Moon))
        {
            const auto Path = GetDefault<UProjectAAutoBattleSettings>()->RollAnimation.ToSoftObjectPath();
            if (!Path.IsNull()) Paths.AddUnique(Path);
        }
        if (Tags.HasTagExact(Blink))
        {
            const auto Path = GetDefault<UProjectAAutoBattleSettings>()->BlinkEffect.ToSoftObjectPath();
            if (!Path.IsNull()) Paths.AddUnique(Path);
        }
    }

    void Collect(const URunStateSubsystem& Run, TArray<FSoftObjectPath>& Paths)
    {
        if (!Run.IsTargetRun()) return;
        const auto& State = Run.GetTargetRunState();
        const int32 Combat = Run.GetCompletedNodes().Num();
        for (const auto& Member : Run.GetPartyMembers())
        {
            if (!Member.bCreated || Member.CurrentHP == 0.f) continue;
            for (const auto& Slot : Member.Equipment.Slots)
            {
                if (Member.Items.IsValidIndex(Slot.ItemIndex)) Equipment(Member.Items[Slot.ItemIndex].Tags, Paths);
            }
            if (Member.TownGrowth.Effects.IsEmpty()) continue;
            FGameplayTagContainer Actions;
            for (const auto Tag : Member.TownGrowth.Effects)
            {
                const auto* Rule = RunTownEffects::Find(Tag);
                if (!Rule) continue;
                for (const auto& Action : {Rule->LessonSkill, Rule->SoulSkill, Rule->TeachingActive}) if (Action.IsValid()) Actions.AddTag(Action);
                for (const auto& Asset : {Rule->TeachingAsset, Rule->Skill, Rule->FormSkill, Rule->FormMesh}) if (!Asset.IsNull()) Paths.AddUnique(Asset);
            }
            if (!Actions.IsEmpty()) RunWeaponActives::CollectPresentationAssets(Actions, Paths);
        }

        // Stream only the participating ally's model and skills. Optional assets must not invalidate the required enemy roster.
        // 참가할 동반자의 모델과 기술만 미리 읽습니다. 선택 연출의 누락으로 필수 적 편성을 무효화하지 않습니다.
        if (RunNoonDuel::Participant(State, Combat).IsValid()) return;
        const auto AddSkills = [&Paths](const FRunMonsterDefinition& Model)
        {
            for (const auto& Path : Model.SkillPaths()) if (!Path.IsNull()) Paths.AddUnique(Path);
        };
        const auto Robot = [&](const FRunRobotLoadout& Body)
        {
            const auto* Rule = RunRobots::Find(Body.Role);
            if (!Rule) return;
            for (const auto& Model : State.LevelDesign.Catalog)
            {
                if (Model.MonsterId == Body.Model && !Model.UnitClass.IsNull()) Paths.AddUnique(Model.UnitClass);
                if (Model.MonsterId == Rule->Model) AddSkills(Model);
            }
        };
        const auto& Events = State.TownEncounter;
        if (Events.Robot.Deployed()) Robot(Events.Robot.Body);
        if (const auto* Opponent = State.FindPvpOpponent(Combat))
        {
            if (Opponent->Robot.Role.IsValid()) Robot(Opponent->Robot);
        }
        if (Combat % 2 != 0 || RunCompanions::IsTrial(State, Combat)
            || State.Gladiators.IsOpen(Combat)) return;
        const auto Ally = [&](FGameplayTag Role)
        {
            const auto* Rule = RunCompanions::Find(Role);
            const auto* Model = Rule ? RunCompanions::Resolve(State, *Rule) : nullptr;
            if (!Model) return;
            if (!Model->UnitClass.IsNull()) Paths.AddUnique(Model->UnitClass);
            AddSkills(*Model);
        };
        if (Events.Orc.Active()) Ally(Events.Orc.Role);
        if (Events.Crate.CompanionFights > 0) Ally(Events.Crate.Contents);
    }
}
