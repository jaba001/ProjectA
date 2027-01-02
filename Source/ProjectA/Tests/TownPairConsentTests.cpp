#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/RunRewardTestHelpers.h"
#include "UObject/StrongObjectPtr.h"

namespace TownPairConsentTests
{
    struct FParty
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        const FString Slot = TEXT("TownPair_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        TArray<FRunPartyMember> Members;
        FText Error;

        ~FParty()
        {
            FRunCheckpointStorage::ClearFailuresForTesting();
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
        }

        const FRunTownEncounterState& State() const { return Run->GetTargetRunState().TownEncounter; }
        const FRunAccountId& Account(int32 Index) const { return Members[Index].OwnerAccountId; }
        FGuid Id(int32 Index) const { return Members[Index].CharacterId; }
        bool Use(int32 Index, const FRunTownEncounterCommand& Request) { return Run->UseTownEncounter(Account(Index), Request, Error); }
        bool Reload() { return Run->LoadCheckpoint(Error); }
        TStrongObjectPtr<URunSaveGame> Stored() { return TStrongObjectPtr<URunSaveGame>(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error))); }

        bool Start()
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            if (!Run->PartyDefinition) return false;
            Run->EnableCheckpointSaving(Slot);
            FRunIdentityData Identity;
            Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
            Identity.Origin = ERunIdentityOrigin::LocalDevelopment;
            Identity.HostEpoch = 1;
            Identity.RunId = FGuid::NewGuid();
            for (int32 Index = 0; Index < 4; ++Index)
            {
                auto& Owner = Identity.OriginalParticipants.AddDefaulted_GetRef();
                Owner.JoinOrdinal = Index + 1;
                Owner.AccountId.Provider = TEXT("Development");
                Owner.AccountId.Subject = FGuid::NewGuid().ToString(EGuidFormats::Digits);
                auto& Member = Members.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.CharacterId = FGuid::NewGuid();
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("여행자 %d"), Index + 1));
                Member.ClassId = TEXT("Archer");
                Member.OwnerAccountId = Owner.AccountId;
                Member.bCreated = true;
            }
            Identity.HostAccountId = Account(0);
            if (!Run->InitializeRunWithIdentity(Members, Identity, Error, true)) return false;
            auto Save = Stored();
            if (!Save) return false;
            const FGameplayTag Cherry = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.CherryBlossom"));
            for (int32 Seed = 1; Seed < 4096; ++Seed)
            {
                Save->TargetRun.EncounterSeed = Seed;
                const auto* Town = RunTownLayout::SelectTown(Save->TargetRun, 2);
                if (!Town || Town->TownTag != Cherry) continue;
                if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, 0, 0, Save->EncounterProgress.Offers)
                    || !RunTownLayout::ApplyVisit(Save->TargetRun, 0, Save->EncounterProgress)) return false;
                Save->TargetRun.TownEncounter.Draws.Reset();
                RunTownEncounters::PrepareDraw(*Save);
                return FRunCheckpointStorage::Save(Save.Get(), Slot, Error) && Reload();
            }
            return false;
        }

        bool VisitCherry()
        {
            for (const auto& Member : Members)
            {
                if (!Run->VoteQuest(Member.OwnerAccountId, RunPveDifficulty::GetSkippedTag(), Error)) return false;
            }
            if (!Run->ApplyQuestDecision()) return false;
            const FName Node = Run->GetNodes()[1].NodeId;
            if (!Run->BeginEncounter(Node) || !Run->MarkCombatStarted()
                || !Run->CompleteEncounter(ECombatResult::Victory)) return false;
            for (const auto& Member : Members)
            {
                if (Run->FindPersonalState(Member.CharacterId)->Reward.SchemaVersion == 0) continue;
                if (!Run->SelectGoldReward(Member.OwnerAccountId, Member.CharacterId, Node, 0, Error)) return false;
            }
            return RunRewardTests::ContinueWithFirstTown(*Run) && Run->GetEncounterProgress().TownTag == FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.CherryBlossom"));
        }

        FRunTownEncounterCommand Offer(int32 A, int32 B, FName Event = TEXT("Cherry_Bond"), FName Option = TEXT("Constraint_Love")) const
        {
            FRunTownEncounterCommand Result;
            Result.RequestId = FGuid::NewGuid();
            Result.EncounterId = Event;
            Result.OptionId = Option;
            Result.CharacterId = Result.TargetId = Id(A);
            Result.PartnerId = Id(B);
            Result.Visit = RunTownServices::VisitNumber(Run->GetCompletedNodes().Num());
            return Result;
        }

        static FRunTownEncounterCommand Reply(FRunTownEncounterCommand Request, bool bWithdraw = false)
        {
            Request.PairOfferId = Request.RequestId;
            Request.RequestId = FGuid::NewGuid();
            Request.bWithdrawPair = bWithdraw;
            if (!bWithdraw) Swap(Request.CharacterId, Request.PartnerId);
            Request.TargetId = Request.CharacterId;
            return Request;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownPairBondTest, "ProjectA.Run.TownEncounters.PairConsent.Bond", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownPairBondTest::RunTest(const FString& Parameters)
{
    using TownPairConsentTests::FParty;
    FParty Party;
    if (!TestTrue(TEXT("네 명이 벚꽃 마을에 도착"), Party.Start() && Party.VisitCherry())) return false;
    const auto First = Party.Offer(0, 1);
    TestFalse(TEXT("방장도 타인의 제안을 대신할 수 없음"), Party.Use(0, Party.Offer(1, 2)));
    TestFalse(TEXT("자기 자신에게 제안할 수 없음"), Party.Use(0, Party.Offer(0, 0)));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("제안 저장 실패"), Party.Use(0, First));
    TestTrue(TEXT("저장 실패 시 제안은 보이지 않음"), Party.State().PairConsents.IsEmpty());
    if (!TestTrue(TEXT("본인이 제안하면 재접속 뒤에도 대기"), Party.Use(0, First) && Party.Reload())) return false;
    TestTrue(TEXT("첫 요청 재전송은 같은 제안 한 건"), Party.Use(0, First) && Party.State().PairConsents.Num() == 1);
    TestTrue(TEXT("한 명의 동의만으로 이용하거나 연결하지 않음"), Party.State().Records.IsEmpty() && Party.Run->GetPartyMembers()[0].TownGrowth.Bond == 0);
    const auto Shared = FGameplayViewState::FromRun(Party.Run.Get(), FText::GetEmpty());
    const auto* Buyer = Shared.ResourceViews.FindByPredicate([&](const auto& Item) { return Item.CharacterId == Party.Id(1); });
    if (!TestNotNull(TEXT("수신자 화면"), Buyer)) return false;
    const auto* Event = Buyer->Encounters.FindByPredicate([](const auto& Item) { return Item.EncounterId == TEXT("Cherry_Bond"); });
    if (!TestNotNull(TEXT("붉은 실 화면"), Event)) return false;
    const auto* Row = Event->Pairs.FindByPredicate([&](const auto& Pair) { return Pair.PartnerId == Party.Id(0); });
    TestTrue(TEXT("상대 행에 받은 제안과 동의 가능 횟수 표시"), Row && Row->bIncoming
        && Row->OfferId == First.RequestId && Row->Remaining == 1);
    const auto Old = FParty::Reply(First);
    TestFalse(TEXT("방장이 자기 제안에 대신 동의할 수 없음"), Party.Use(0, Old));
    auto Impostor = Old;
    Impostor.CharacterId = Impostor.TargetId = Party.Id(2);
    TestFalse(TEXT("세 번째 소유자의 수락 거절"), Party.Use(2, Impostor));
    const auto Withdraw = FParty::Reply(First, true);
    TestTrue(TEXT("제안자는 철회할 수 있음"), Party.Use(0, Withdraw) && Party.Use(0, Withdraw));
    const auto New = Party.Offer(0, 1);
    if (!TestTrue(TEXT("다시 제안"), Party.Use(0, New))) return false;
    TestFalse(TEXT("지난 제안의 확인 화면으로 새 제안 수락 거절"), Party.Use(1, Old));
    const auto Answer = FParty::Reply(New);
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("최종 저장 실패"), Party.Use(1, Answer));
    TestTrue(TEXT("최종 저장 실패 시 두 사람 모두 효과 없음"), Party.Run->GetPartyMembers()[0].TownGrowth.Bond == 0 && Party.Run->GetPartyMembers()[1].TownGrowth.Bond == 0);
    if (!TestTrue(TEXT("두 사람 동의 후 저장 및 이어하기"), Party.Use(1, Answer) && Party.Reload())) return false;
    const auto& Team = Party.Run->GetPartyMembers();
    TestTrue(TEXT("같은 두 명만 연결됨"), Team[0].TownGrowth.Bond == 2 && Team[1].TownGrowth.Bond == 2
        && Team[2].TownGrowth.Bond == 0 && Team[3].TownGrowth.Bond == 0);
    TestTrue(TEXT("두 요청을 다시 보내도 결과 한 건"), Party.Use(0, New) && Party.Use(1, Answer)
        && Party.State().Records.Num() == 1);
    TestFalse(TEXT("벚꽃 마을은 방문당 한 쌍"), Party.Use(2, Party.Offer(2, 3)));
    auto Invalid = Party.Stored();
    if (!TestNotNull(TEXT("확정 저장"), Invalid.Get())) return false;
    Invalid->TargetRun.TownEncounter.PairConsents.Reset();
    TestFalse(TEXT("효과만 남기고 동의 내역을 제거한 저장은 거절"), RunTownEncounters::Validate(*Invalid, Party.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownPairStoryTest, "ProjectA.Run.TownEncounters.PairConsent.Story", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownPairStoryTest::RunTest(const FString& Parameters)
{
    using TownPairConsentTests::FParty;
    using namespace RunTownEncounters;
    FString Events = TEXT("사건 ID,종류,마을 태그,등장 구간,이용 시점,전투 조건,이름,방식,방문당 횟수,Run당 횟수,대상,택일 그룹,대상 조건,파티 조건,서로 다른 파티원 조건,인연 조건,실행 문구,확인 문구,안내\n");
    Events += TEXT("Pair_Start,Town.Encounter.Kind.Wandering,Town.Theme.Basic,,,,함께 걷기,선택,1,1,두 명,,,,,,제안,함께할까요?,시험\n");
    Events += TEXT("Pair_End,Town.Encounter.Kind.Linked,Town.Theme.CherryBlossom,,,,다시 만나기,선택,1,1,두 명,,,,,,재회,다시 만날까요?,시험\n");
    FString Options = TEXT("선택지 ID,사건 ID,이름,설명,가중치,힘,민첩,지능,최대 HP,중독,HP 회복,MP 전부 회복,골드,장비 등급,효과 태그,당첨 눈\n");
    Options += TEXT("Pair_Yes,Pair_Start,첫 길,함께 걷기,1,0,0,0,0,0,0,0,0,,,\n");
    Options += TEXT("Pair_Other,Pair_Start,다른 길,다른 길,1,0,0,0,0,0,0,0,0,,,\n");
    Options += TEXT("Pair_Again,Pair_End,재회,다시 만나기,1,0,0,0,0,0,0,0,0,,,\n");
    FString Stories = TEXT("사건 ID,이야기 ID,단계,추첨 가중치,이전 선택,정체 후보,요구 정체,동행 선택\n");
    Stories += TEXT("Pair_Start,Path,1,1,,,,\nPair_End,Path,2,0,Pair_Yes,,,\n");
    const FScopedTestTables Tables(Events, Options, Stories);
    FParty Party;
    if (!TestTrue(TEXT("네 명의 유랑 사건 시작"), Party.Start())) return false;
    const auto First = Party.Offer(0, 1, TEXT("Pair_Start"), TEXT("Pair_Yes"));
    if (!TestTrue(TEXT("첫 쌍 제안"), Party.Use(0, First))) return false;
    auto Different = FParty::Reply(First);
    Different.OptionId = TEXT("Pair_Other");
    TestFalse(TEXT("같은 쌍이라도 서로 다른 선택지는 거절"), Party.Use(1, Different));
    if (!TestTrue(TEXT("첫 쌍 동의"), Party.Use(1, FParty::Reply(First)))) return false;
    const auto Second = Party.Offer(0, 2, TEXT("Pair_Start"), TEXT("Pair_Yes"));
    if (!TestTrue(TEXT("같은 사람이라도 다른 쌍은 독립 이용"), Party.Use(0, Second) && Party.Use(2, FParty::Reply(Second)))) return false;
    const auto* Start = Find(TEXT("Pair_Start"));
    if (!TestNotNull(TEXT("시험 시작 사건"), Start)) return false;
    TestEqual(TEXT("쌍의 순서를 바꿔도 이용 한 번"), GetUses(Party.State(), *Start, Party.Id(0), 1, Party.Id(1)), 1);
    TestEqual(TEXT("다른 두 사람은 아직 미사용"), GetUses(Party.State(), *Start, Party.Id(1), 1, Party.Id(2)), 0);
    TestFalse(TEXT("순서만 바꾼 재사용 거절"), Party.Use(1, Party.Offer(1, 0, TEXT("Pair_Start"), TEXT("Pair_Yes"))));
    if (!TestTrue(TEXT("연계 마을 도착과 이어하기"), Party.VisitCherry() && Party.Reload())) return false;
    TestFalse(TEXT("함께 첫 선택을 하지 않은 두 명은 재회 불가"), Party.Use(1, Party.Offer(1, 2, TEXT("Pair_End"), TEXT("Pair_Again"))));
    const auto Last = Party.Offer(1, 0, TEXT("Pair_End"), TEXT("Pair_Again"));
    if (!TestTrue(TEXT("두 번째 사람이 먼저 제안해도 같은 이야기를 잇는다"), Party.Use(1, Last) && Party.Use(0, FParty::Reply(Last)))) return false;
    if (!TestTrue(TEXT("당사자별 기록 복원"), Party.Reload() && Party.State().Stories.Num() == 2)) return false;
    TestTrue(TEXT("첫 쌍만 완료하고 두 번째 쌍은 재회 전"), Party.State().Stories[0].End == ERunTownStoryEnd::Completed
        && Party.State().Stories[1].End == ERunTownStoryEnd::None);
    const auto Pending = Party.Offer(0, 2, TEXT("Pair_End"), TEXT("Pair_Again"));
    if (!TestTrue(TEXT("다른 쌍이 제안"), Party.Use(0, Pending))) return false;
    if (!TestTrue(TEXT("상대가 이탈하여 방장이 AI로 전환"), Party.Run->SuspendTownFor(Party.Account(2))
        && Party.Run->ConvertMissingToAI(Party.Account(0), Party.Account(2), Party.Error))) return false;
    TestTrue(TEXT("미응답 동의는 만료됨"), !Party.State().PairConsents.ContainsByPredicate([&](const auto& Entry) { return Entry.Proposal.RequestId == Pending.RequestId; }));
    if (!TestTrue(TEXT("마을 재개"), Party.Run->ResumeTown(Party.Account(0)))) return false;
    TestFalse(TEXT("AI의 이름으로 지연 동의 거절"), Party.Use(2, FParty::Reply(Pending)));
    return true;
}

#endif
