#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Combat/CombatPlanningRefreshState.h"
#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/MainMenu/CharacterPartyDraft.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PresentationTestBlocked, "ProjectA.Test.Presentation.Blocked");

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterPartyDraftTest, "ProjectA.UI.PartyDraft.CapacityAndOwnership", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCharacterPartyDraftTest::RunTest(const FString& Parameters)
{
    FCharacterPartyDraft Draft;
    const TArray<FName> ExpandedCatalogue = { TEXT("Warrior"), TEXT("Mage"), TEXT("Archer"), TEXT("Rogue"), TEXT("AdditionalProfession") };
    Draft.Reset(ExpandedCatalogue, false);
    TestEqual(TEXT("Adding a profession keeps the fixed party capacity."), Draft.ExportParty().Num(), 4);
    TestFalse(TEXT("An uncreated slot cannot receive direct control."), Draft.SelectControlled(0));
    TestTrue(TEXT("The extra profession is available within an existing party slot."), Draft.SetClass(3, ExpandedCatalogue.Last()) && Draft.Create(3));
    TestEqual(TEXT("The selected extra profession survives export."), Draft.ExportParty()[3].ClassId, ExpandedCatalogue.Last());
    TestTrue(TEXT("The final party slot remains controllable."), Draft.SelectControlled(3));
    TestTrue(TEXT("A second created member can replace direct control."), Draft.Create(0) && Draft.SelectControlled(0));
    TestEqual(TEXT("Only one exported member receives direct control."), Draft.ExportParty().FilterByPredicate([](const FRunPartyMember& Member) { return Member.bPlayerControlled; }).Num(), 1);
    Draft.SetName(0, FText::FromString(TEXT("Draft name")));
    TestTrue(TEXT("Deleting the selected member clears its control selection."), Draft.Clear(0) && Draft.GetControlledSlot() == INDEX_NONE);
    TestTrue(TEXT("Deletion removes the name while preserving the remaining companion."), Draft.GetSlot(0)->CharacterName.IsEmpty() && Draft.IsCreated(3));
    TestFalse(TEXT("A fifth slot cannot be created by a larger profession catalogue."), Draft.Create(4));
    Draft.Reset({ TEXT("OnlyProfession") }, false);
    TestEqual(TEXT("A smaller catalogue also preserves four party slots."), Draft.ExportParty().Num(), 4);
    TestTrue(TEXT("Reopening starts a clean draft with valid defaults in every slot."), Draft.ExportParty().ContainsByPredicate([](const FRunPartyMember& Member) { return Member.SlotIndex == 3 && Member.ClassId == TEXT("OnlyProfession") && !Member.bCreated && Member.CharacterName.IsEmpty(); }));
    Draft.Reset({}, true);
    TestFalse(TEXT("An empty catalogue cannot create a character without a profession."), Draft.Create(0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartyStartStatusTest, "ProjectA.UI.PartyDraft.FourMemberOpponentNotice", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartyStartStatusTest::RunTest(const FString& Parameters)
{
    const FString Notice = TEXT("4인 기준");
    for (int32 PartySize = 1; PartySize < FCharacterPartyDraft::Capacity; ++PartySize)
    {
        const FString Status = UCharacterCreationWidget::MakeStartStatus(0, PartySize).ToString();
        TestTrue(FString::Printf(TEXT("%d명으로 출발하기 전에 상대가 4인 기준임을 알린다"), PartySize), Status.Contains(Notice) && Status.Contains(FString::Printf(TEXT("%d명"), PartySize)));
        TestTrue(TEXT("직접 조작할 캐릭터도 함께 안내한다"), Status.Contains(TEXT("1번 캐릭터")));
    }
    TestFalse(TEXT("네 명이 모이면 인원 안내를 숨긴다"), UCharacterCreationWidget::MakeStartStatus(0, FCharacterPartyDraft::Capacity).ToString().Contains(Notice));
    TestFalse(TEXT("캐릭터를 만들기 전에는 인원 안내를 숨긴다"), UCharacterCreationWidget::MakeStartStatus(INDEX_NONE, 0).ToString().Contains(Notice));
    TestTrue(TEXT("조작할 캐릭터를 고르기 전에도 인원을 안내한다"), UCharacterCreationWidget::MakeStartStatus(INDEX_NONE, 2).ToString().Contains(Notice));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatPlanningObservationTest, "ProjectA.UI.Planning.IndependentReplicationInvalidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatPlanningObservationTest::RunTest(const FString& Parameters)
{
    FCombatPlanningRefreshState Displayed;
    Displayed.View.CombatId = FGuid::NewGuid();
    Displayed.View.Phase = ECombatRoundPhase::Planning;
    Displayed.View.PlanRevision = 7;
    Displayed.View.Units.AddDefaulted_GetRef().SkillIds.Add(TEXT("DelayedSkill"));
    Displayed.Units.AddDefaulted_GetRef().bAlive = true;
    Displayed.bActivated = true;
    Displayed.bInputEnabled = true;
    Displayed.OwnerSlot = 1;
    TestTrue(TEXT("An unchanged planning observation reuses the displayed result."), Displayed == FCombatPlanningRefreshState(Displayed));

    // Independent replication can change query inputs without advancing PlanRevision.
    // 독립적인 복제는 PlanRevision 증가 없이도 조회 입력을 변경할 수 있습니다.
    FCombatPlanningRefreshState Incoming = Displayed;
    Incoming.Skills.AddDefaulted_GetRef().SkillId = TEXT("DelayedSkill");
    TestFalse(TEXT("A skill catalogue arriving after unit skill IDs invalidates the display."), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.Units[0].MP = 3;
    TestFalse(TEXT("계획 버전이 같아도 복제된 MP가 바뀌면 스킬 사용 가능 여부를 갱신"), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.Units[0].MaxMP = 40;
    TestFalse(TEXT("현재 MP가 같아도 최대 MP가 바뀌면 파티 카드를 갱신한다"), Displayed == Incoming);
    FCombatRoundView Round = Displayed.View;
    Round.Phase = ECombatRoundPhase::Resolving;
    Round.Units[0].SkillCooldowns.Add(2.f);
    FCombatPlanningRefreshState Auto;
    Auto.CaptureView(Round, true);
    Round.ElapsedSeconds += 0.1f;
    Incoming = Auto;
    Incoming.CaptureView(Round, true);
    TestTrue(TEXT("자동 전투 시각만 흐르면 같은 표시를 유지한다"), Auto == Incoming);
    TestTrue(TEXT("표시 갱신이 원본 전투 시간을 바꾸지 않는다"), Round.ElapsedSeconds > 0.f);
    Round.Units[0].SkillCooldowns[0] -= 0.1f;
    Incoming.CaptureView(Round, true);
    TestFalse(TEXT("같은 행동 중 남은 쿨타임이 줄어들면 표시를 갱신한다"), Auto == Incoming);
    Incoming = Displayed;
    Incoming.Units[0].Tags.AddTag(TAG_PresentationTestBlocked);
    TestFalse(TEXT("A GAS tag change invalidates allowed skills even at the same plan revision."), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.Units[0].BlockedAbilityTags.AddTag(TAG_PresentationTestBlocked);
    TestFalse(TEXT("Ability block tags invalidate skill eligibility independently of owned tags."), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.Units[0].bAlive = false;
    TestFalse(TEXT("Death arriving before the round view invalidates input eligibility."), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.Units[0].Location = FVector(102.5, 35.0, 90.0);
    TestFalse(TEXT("계획 버전이 같아도 현재 위치가 바뀌면 사거리와 전열 보호를 갱신"), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.TargetLocation = FVector::ZeroVector;
    TestFalse(TEXT("월드 원점 지정과 대상 미지정을 구분"), Displayed == Incoming);
    FCombatPlanningRefreshState MovedAim = Incoming;
    MovedAim.TargetLocation = FVector(51.5, -107.5, 95.0);
    TestFalse(TEXT("지면 조준점을 옮기면 대상 정보를 갱신"), Incoming == MovedAim);
    Incoming = Displayed;
    Incoming.bAutoBattle = true;
    TestFalse(TEXT("자동 전투 여부만 바뀌어도 수동 계획 패널을 갱신한다"), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.bRequestPending = true;
    TestFalse(TEXT("A pending request disables commands without requiring a new server revision."), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.SelectedTarget = 9;
    TestFalse(TEXT("A new target invalidates the skill eligibility view."), Displayed == Incoming);
    Incoming = Displayed;
    Incoming.bActivated = false;
    TestFalse(TEXT("같은 라운드에서도 화면 비활성화 시 입력 가능 여부를 갱신"), Displayed == Incoming);
    return true;
}

#endif
