#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/RunRewardTestHelpers.h"
#include "UObject/StrongObjectPtr.h"

namespace TownStoryEndTests
{
    struct FJourney
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        TStrongObjectPtr<URunSaveGame> Start;
        const FString Slot = TEXT("TownStoryEnd_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        const FGameplayTag Orc = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.OrcTribe"));
        FText Error;

        ~FJourney()
        {
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
        }

        const FRunPartyMember& Hero() const { return Run->GetPartyMembers()[0]; }
        const FRunTownEncounterState& State() const { return Run->GetTargetRunState().TownEncounter; }
        TStrongObjectPtr<URunSaveGame> Stored() { return TStrongObjectPtr<URunSaveGame>(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error))); }
        bool Reload() { return Run->LoadStandaloneCheckpoint(Error); }
        bool Restart() { return FRunCheckpointStorage::Save(Start.Get(), Slot, Error) && Reload(); }

        bool HasStory(ERunTownStoryEnd End, int32 Stage, FName Choice, bool bCompanion) const
        {
            if (State().Stories.Num() != 1) return false;
            const FRunTownStory& Story = State().Stories[0];
            return Story.CharacterId == Hero().CharacterId && Story.StoryId == TEXT("Escape")
                && Story.End == End && Story.Stage == Stage && Story.LastChoice == Choice
                && Story.Visit == (Stage == 1 ? 1 : 5) && Story.Identity == TEXT("Heir")
                && Story.Companion == (bCompanion ? FName(TEXT("Escape")) : NAME_None);
        }

        bool Use(FName Encounter, FName Option)
        {
            FRunTownEncounterCommand Command;
            Command.RequestId = FGuid::NewGuid();
            Command.CharacterId = Command.TargetId = Hero().CharacterId;
            Command.Visit = RunTownServices::VisitNumber(Run->GetCompletedNodes().Num());
            Command.EncounterId = Encounter;
            Command.OptionId = Option;
            const FRunAccountId Owner = Hero().OwnerAccountId;
            return Run->UseTownEncounter(Owner, Command, Error);
        }

        // Find a real draw and identity whose destination can be chosen or skipped with the same starting save.
        // 같은 출발 저장에서 목적지를 고르거나 지나칠 수 있도록 실제 추첨으로 동행자와 방문 후보를 찾습니다.
        bool Begin()
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            if (!Run->PartyDefinition) return false;
            Run->EnableCheckpointSaving(Slot);
            TArray<FRunPartyMember> Party;
            for (const FName ClassId : {FName(TEXT("Mage")), FName(TEXT("Archer")), FName(TEXT("Warrior")), FName(TEXT("Rogue"))})
            {
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Party.Num() - 1;
                Member.ClassId = ClassId;
                Member.CharacterName = FText::FromName(ClassId);
                Member.bCreated = true;
                Member.bPlayerControlled = Member.SlotIndex == 0;
            }
            if (!Run->InitializeTargetRun(Party, Error)) return false;
            Start = Stored();
            if (!Start) return false;
            for (int32 Seed = 1; Seed <= 4096; ++Seed)
            {
                Start->TargetRun.EncounterSeed = Seed;
                const FRunTownDefinition* Town = RunTownLayout::SelectTown(Start->TargetRun, 8);
                if (!Town || Town->TownTag != Orc) continue;
                if (!UTargetRunDefinitionDataAsset::BuildOffers(Start->TargetRun, 0, 0, Start->EncounterProgress.Offers)
                    || !RunTownLayout::ApplyVisit(Start->TargetRun, 0, Start->EncounterProgress)) return false;
                auto& Draws = Start->TargetRun.TownEncounter.Draws;
                Draws.Reset();
                RunTownEncounters::PrepareDraw(*Start);
                if (Draws.Num() != 1 || Draws[0].EncounterId != TEXT("Wheat_Escape")) continue;
                if (!Restart() || !Use(TEXT("Wheat_Escape"), TEXT("Escape_Protect"))) return false;
                if (State().Stories.Num() == 1 && State().Stories[0].Identity == TEXT("Heir")) return true;
            }
            return false;
        }

        bool Travel(bool bAvoidOrc)
        {
            if (!Run->SkipPveQuest()) return false;
            const int32 Next = Run->GetCompletedNodes().Num();
            if (!Run->GetNodes().IsValidIndex(Next) || !Run->BeginEncounter(Run->GetNodes()[Next].NodeId)
                || !Run->MarkCombatStarted() || !Run->CompleteEncounter(ECombatResult::Victory)
                || !RunRewardTests::CollectPendingGoldRewards(Run.Get()) || !Run->ContinueRun()) return false;
            const auto& Target = Run->GetTargetRunState();
            if (!Target.IsChoosingTown()) return false;
            const auto* Choice = Target.Destinations.Last().Candidates.FindByPredicate([&](FGameplayTag Town) { return !bAvoidOrc || Town != Orc; });
            if (!Choice) return false;
            const FGameplayTag Town = *Choice;
            const FRunAccountId Owner = Hero().OwnerAccountId;
            return Run->VoteTown(Owner, Run->GetCurrentNodeId(), Town) && Run->GetEncounterProgress().TownTag == Town;
        }

        bool Wipe()
        {
            const int32 Index = Run->GetCompletedNodes().Num();
            const FGameplayTag Difficulty = Index % 2 == 0 ? RunPveDifficulty::GetMediumTag() : FGameplayTag();
            if (!Run->LeaveRunEncounter() || !Run->GetNodes().IsValidIndex(Index)
                || !Run->BeginEncounter(Run->GetNodes()[Index].NodeId, Difficulty) || !Run->MarkCombatStarted()) return false;
            TMap<int32, float> Health;
            TMap<int32, TArray<FRunConsumableStack>> Stock;
            for (const FRunPartyMember& Member : Run->GetPartyMembers())
            {
                Health.Add(Member.SlotIndex, 0.f);
                Stock.Add(Member.SlotIndex, Member.Consumables);
            }
            return Run->CompleteEncounter(ECombatResult::Defeat, Health, Stock);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownStoryEndTest, "ProjectA.Run.TownEncounters.StoryEnd", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownStoryEndTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    using EEnd = ERunTownStoryEnd;
    TownStoryEndTests::FJourney Journey;
    const auto Protect = [&]() { return Journey.Restart() && Journey.Use(TEXT("Wheat_Escape"), TEXT("Escape_Protect")); };
    const auto Travelling = [&]() { return Journey.HasStory(EEnd::None, 1, TEXT("Escape_Protect"), true); };
    if (!TestTrue(TEXT("오크 부족의 아이와 동행을 시작한다"), Journey.Begin() && Travelling())) return false;
    const int32 StartingHP = Journey.Hero().TownGrowth.MaxHP;
    auto Pending = Journey.Stored();
    if (!TestTrue(TEXT("동행 중 체크포인트"), Pending && Pending->TargetRun.TownEncounter.Stories.Num() == 1)) return false;
    if (!TestTrue(TEXT("첫 선택 직후의 동행 기록은 유효"), Validate(*Pending, Journey.Error))) return false;
    FRunTownStory& PendingStory = Pending->TargetRun.TownEncounter.Stories[0];
    PendingStory.Identity = TEXT("Royal");
    TestFalse(TEXT("다른 유효 정체로 바꾼 저장 거절"), Validate(*Pending, Journey.Error));
    PendingStory.Identity = TEXT("Heir");
    PendingStory.End = EEnd::Unrecorded;
    FinalizeStories(*Pending, true);
    TestTrue(TEXT("결말이 없는 이전 저장의 진행 중인 동행 복원"), PendingStory.End == EEnd::None && Validate(*Pending, Journey.Error));
    PendingStory.End = EEnd::Missed;
    PendingStory.Companion = NAME_None;
    FinalizeStories(*Pending, true);
    TestFalse(TEXT("목적지에 갈 기회가 남았는데 종료한 기록 거절"), Validate(*Pending, Journey.Error));
    PendingStory.End = EEnd::None;
    PendingStory.Companion = TEXT("Escape");
    const int32 Gold = Pending->Party[0].Gold;
    Pending->Phase = ERunPhase::Complete;
    FinalizeStories(*Pending);
    FinalizeStories(*Pending);
    TestTrue(TEXT("Run 완료 시 미완료 동행만 종료"), PendingStory.End == EEnd::Missed && PendingStory.Companion.IsNone());
    TestTrue(TEXT("마감을 반복해도 후속 보상 없음"), Pending->Party[0].Gold == Gold && Pending->Party[0].TownGrowth.MaxHP == StartingHP);

    // Follow the offered destination, then replay the same journey without choosing it.
    // 후보로 나온 목적지를 방문한 뒤 같은 출발 저장에서 목적지를 지나치는 경우와 비교합니다.
    for (int32 Visit = 2; Visit <= 5; ++Visit)
    {
        if (!TestTrue(*FString::Printf(TEXT("%d번째 마을로 진행"), Visit), Journey.Travel(false))) return false;
    }
    if (!TestTrue(TEXT("오크 부족에 도착해도 직접 만나기 전까지 동행"), Journey.Run->GetEncounterProgress().TownTag == Journey.Orc && Travelling())) return false;
    const int32 BeforeReward = Journey.Hero().TownGrowth.MaxHP;
    if (!TestTrue(TEXT("족장과 재회한 뒤 이어하기"), Journey.Use(TEXT("Orc_Escape"), TEXT("Escape_Heir")) && Journey.Reload())) return false;
    if (!TestTrue(TEXT("재회 선택과 정체를 남기고 동행 종료"), Journey.HasStory(EEnd::Completed, 2, TEXT("Escape_Heir"), false))) return false;
    TestFalse(TEXT("새 요청으로 후속 보상 다시 받기 거절"), Journey.Use(TEXT("Orc_Escape"), TEXT("Escape_Heir")));
    TestEqual(TEXT("최대 HP 보상은 한 번만 지급"), Journey.Hero().TownGrowth.MaxHP, BeforeReward + 12);
    auto Reunited = Journey.Stored();
    if (!TestTrue(TEXT("재회 체크포인트"), Reunited && Reunited->TargetRun.TownEncounter.Stories.Num() == 1)) return false;
    auto& History = Reunited->TargetRun.TownEncounter;
    const ERunPhase BeforeDefeat = Reunited->Phase;
    Reunited->Phase = ERunPhase::Defeat;
    FinalizeStories(*Reunited);
    TestTrue(TEXT("재회 후 패배해도 끝난 이야기와 보상 유지"), History.Stories[0].End == EEnd::Completed && Reunited->Party[0].TownGrowth.MaxHP == BeforeReward + 12);
    Reunited->Phase = BeforeDefeat;
    auto* Reunion = History.Records.FindByPredicate([](const FRunTownEncounterRecord& Record) { return Record.Request.EncounterId == TEXT("Orc_Escape"); });
    if (!TestNotNull(TEXT("재회 영수증"), Reunion)) return false;
    Reunion->Request.Visit = 2;
    History.Stories[0].Visit = 2;
    TestFalse(TEXT("오크 부족을 방문하지 않은 구간으로 재회 기록을 옮기면 거절"), Validate(*Reunited, Journey.Error));

    if (!TestTrue(TEXT("같은 출발 저장에서 다시 동행"), Protect() && Travelling())) return false;
    for (int32 Visit = 2; Visit <= 9; ++Visit)
    {
        if (!TestTrue(*FString::Printf(TEXT("오크 부족을 피해 %d번째 마을로 진행"), Visit), Journey.Travel(true))) return false;
        if (Visit == 5)
        {
            TestTrue(TEXT("오크 부족이 후보로만 등장"), Journey.Run->GetTargetRunState().Destinations.Last().Candidates.Contains(Journey.Orc));
            TestTrue(TEXT("다른 마을을 고른 뒤에도 중반 기회가 남음"), Travelling());
        }
    }
    if (!TestTrue(TEXT("중반이 끝나면 선택과 정체를 남기고 이별"), Journey.Reload() && Journey.HasStory(EEnd::Missed, 1, TEXT("Escape_Protect"), false))) return false;
    TestEqual(TEXT("목적지 미방문 시 최대 HP 보상 없음"), Journey.Hero().TownGrowth.MaxHP, StartingHP);
    const auto* FollowUp = RunTownEncounters::Find(TEXT("Orc_Escape"));
    if (!TestNotNull(TEXT("오크 부족 후속 사건"), FollowUp)) return false;
    TestEqual(TEXT("이별한 동료의 후속 선택 차단"), GetRemaining(Journey.State(), *FollowUp, Journey.Hero().CharacterId, 9), 0);
    TestFalse(TEXT("미방문 목적지의 후속 기록 없음"), Journey.State().Records.ContainsByPredicate([](const FRunTownEncounterRecord& Record)
    {
        return Record.Request.EncounterId == TEXT("Orc_Escape") || Record.Request.EncounterId == TEXT("Capital_Escape");
    }));
    auto Missed = Journey.Stored();
    if (!TestTrue(TEXT("이별 체크포인트"), Missed && Missed->TargetRun.TownEncounter.Stories.Num() == 1)) return false;
    Missed->TargetRun.TownEncounter.Stories[0].End = EEnd::None;
    Missed->TargetRun.TownEncounter.Stories[0].Companion = TEXT("Escape");
    TestFalse(TEXT("기회를 소진한 동행을 되살린 저장 거절"), Validate(*Missed, Journey.Error));

    if (!TestTrue(TEXT("같은 사건에서 신고 선택"), Journey.Restart() && Journey.Use(TEXT("Wheat_Escape"), TEXT("Escape_Report")))) return false;
    TestTrue(TEXT("신고는 첫 단계에서 정상 완료"), Journey.Reload() && Journey.HasStory(EEnd::Completed, 1, TEXT("Escape_Report"), false));
    TestEqual(TEXT("신고 보상만 지급"), Journey.Hero().Gold, Journey.Start->Party[0].Gold + 1);

    if (!TestTrue(TEXT("전멸 경로에서 다시 동행"), Protect())) return false;
    for (int32 Remaining = FRunTargetState::BaseLives - 1; Remaining > 0; --Remaining)
    {
        if (!TestTrue(TEXT("목숨이 남은 전멸은 결과 화면에서 부활"), Journey.Wipe() && Journey.Run->GetPhase() == ERunPhase::Result)) return false;
        if (!TestTrue(TEXT("부활 저장을 불러와도 동행 유지"), Journey.Reload() && Travelling())) return false;
        if (!TestTrue(TEXT("다음 전투로 진행해도 동행 유지"), RunRewardTests::ContinueWithFirstTown(*Journey.Run) && Travelling())) return false;
    }
    if (!TestTrue(TEXT("마지막 목숨을 잃으면 Run 패배"), Journey.Wipe() && Journey.Run->GetPhase() == ERunPhase::Defeat)) return false;
    TestTrue(TEXT("최종 전멸 시 보상 없이 동행 종료"), Journey.HasStory(EEnd::Defeat, 1, TEXT("Escape_Protect"), false) && Journey.Hero().TownGrowth.MaxHP == StartingHP);
    auto Defeated = Journey.Stored();
    if (!TestTrue(TEXT("패배 체크포인트"), Defeated && Defeated->TargetRun.TownEncounter.Stories.Num() == 1)) return false;
    TestTrue(TEXT("패배 사유도 저장"), Defeated->TargetRun.TownEncounter.Stories[0].End == EEnd::Defeat && Validate(*Defeated, Journey.Error));
    Defeated->TargetRun.TownEncounter.Stories[0].End = EEnd::Completed;
    TestFalse(TEXT("보호 후 패배를 정상 완료로 바꾼 저장 거절"), Validate(*Defeated, Journey.Error));

    // Force the wandering town into the last visit to isolate the draw guard from the route's normal start-only placement.
    // 첫 마을 전용인 유랑 사건의 추첨 제한을 따로 확인하도록 마지막 방문 조건에서 같은 마을을 사용합니다.
    auto& Last = *Journey.Start;
    auto& Target = Last.TargetRun;
    for (FRunTownDefinition& Town : Target.Towns)
    {
        if (Town.TownTag != Last.EncounterProgress.TownTag) Town.Weight = 0.f;
    }
    Target.TownEncounter.Draws.Reset();
    PrepareDraw(Last);
    TestFalse(TEXT("후속 마을 후보가 하나도 없으면 연속 사건을 시작하지 않는다"), Target.TownEncounter.Draws.ContainsByPredicate([](const FRunTownStoryDraw& Entry)
    {
        return !Entry.EncounterId.IsNone();
    }));
    Target.Towns = Journey.Run->GetTargetRunState().Towns;
    Target.BonusLives = FRunTargetState::MaxBonusLives;
    for (int32 Loss = 0; Loss < Target.GetMaxLives() - 1; ++Loss) Target.LostCombats.Add(2 * Loss + 1);
    Last.EncounterProgress.AfterCompletedNodeCount = Target.GetRouteNodeCount() - 2;
    Last.CompletedNodes.SetNum(Last.EncounterProgress.AfterCompletedNodeCount);
    Target.TownEncounter.Draws.Reset();
    PrepareDraw(Last);
    TestFalse(TEXT("마지막 마을에선 새 연속 사건을 추첨하지 않음"), Target.TownEncounter.Draws.ContainsByPredicate([](const FRunTownStoryDraw& Entry) { return !Entry.EncounterId.IsNone(); }));
    return true;
}

#endif
