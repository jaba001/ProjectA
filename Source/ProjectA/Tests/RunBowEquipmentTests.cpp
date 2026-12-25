#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunWeaponActives.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunBowOffHandTest, "ProjectA.Run.Equipment.BowOffHand", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunBowOffHandTest::RunTest(const FString& Parameters)
{
    FText Error;
    TArray<FRunItemDefinition> Catalog;
    if (!TestTrue(TEXT("장비 목록을 읽는다"), RunItemShopCatalog::Load(Catalog, Error))) return false;
    FRunPartyMember Member;
    Member.bCreated = true;
    Member.bHasSkillLoadout = true;
    Member.CharacterId = FGuid::NewGuid();
    Member.SlotIndex = 0;
    Member.InnateSkills.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack")));
    const auto Own = [&Member, &Catalog](FName Id)
    {
        const FRunItemDefinition* Item = Catalog.FindByPredicate([Id](const FRunItemDefinition& Entry) { return Entry.ItemId == Id; });
        return Item ? Member.Items.Add(*Item) : INDEX_NONE;
    };
    const int32 Bow = Own(TEXT("Common_Bow_Scout"));
    const int32 Quiver = Own(TEXT("Common_Quiver_Pin"));
    const int32 Shield = Own(TEXT("Common_Shield_Buckler"));
    const int32 Dagger = Own(TEXT("Common_Dagger_Hide"));
    if (!TestEqual(TEXT("활, 화살통, 방패, 단검을 보유한다"), Member.Items.Num(), 4)) return false;
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    const auto Change = [&Member, &Error](int32 Item, FGameplayTag Slot)
    {
        FRunEquipmentCommand Command;
        Command.CharacterId = Member.CharacterId;
        Command.ItemIndex = Item;
        Command.TargetSlot = Slot;
        Command.ExpectedRevision = Member.Equipment.Revision;
        return RunEquipmentRules::Apply(Member, Command, Error);
    };
    // Exercise independent item copies without changing the original bow fixture.
    // 원래 활 검증 상태를 바꾸지 않고 서로 다른 장비 사본의 빠른 장착을 확인합니다.
    FRunPartyMember Trial = Member;
    const int32 Second = Trial.Items.Add(Member.Items[Dagger]);
    const int32 Third = Trial.Items.Add(Member.Items[Dagger]);
    const auto Choose = [&](int32 Index) { return RunEquipmentRules::FindQuickEquipSlot(Trial, Index, Error); };
    const auto Equip = [&](int32 Index, FGameplayTag Slot)
    {
        FRunEquipmentCommand Command;
        Command.CharacterId = Trial.CharacterId;
        Command.ExpectedRevision = Trial.Equipment.Revision;
        Command.ItemIndex = Index;
        Command.TargetSlot = Slot;
        return RunEquipmentRules::Apply(Trial, Command, Error);
    };
    TestFalse(TEXT("잘못된 사본 인덱스를 거절한다"), Choose(INDEX_NONE).IsValid());
    if (!TestTrue(TEXT("두 손이 비면 주 무기부터 장착한다"), Choose(Dagger) == Main && Equip(Dagger, Main))) return false;
    TestFalse(TEXT("착용 장비는 빠른 장착으로 해제하지 않는다"), Choose(Dagger).IsValid());
    if (!TestTrue(TEXT("두 번째 단검은 비어 있는 보조 칸에 장착한다"), Choose(Second) == Off && Equip(Second, Off))) return false;
    TestTrue(TEXT("두 손이 모두 차면 같은 교체 수에서 주 무기를 고른다"), Choose(Third) == Main);
    TestEqual(TEXT("칸 조회만으로 장비가 바뀌지 않는다"), Trial.Equipment.Revision, 2);
    if (!TestTrue(TEXT("활은 기존 두 단검을 해제한다"), Choose(Bow) == Main && Equip(Bow, Main))) return false;
    TestFalse(TEXT("활과 호환되지 않는 보조 방패는 거절한다"), Choose(Shield).IsValid());
    TestTrue(TEXT("활을 유지하며 보조 칸에 화살통을 장착한다"), Choose(Quiver) == Off);
    if (!TestTrue(TEXT("방패를 든 채 활을 장착할 수 있다"), Change(Shield, Off) && Change(Bow, Main))) return false;
    TestEqual(TEXT("활 장착과 방패 해제는 한 번에 처리한다"), Member.Equipment.Revision, 2);
    TestEqual(TEXT("방패를 가방으로 돌린다"), RunEquipmentRules::FindItemIndexAtSlot(Member, Off), INDEX_NONE);
    TestEqual(TEXT("아이템은 사라지지 않는다"), Member.Items.Num(), 4);
    TestTrue(TEXT("활의 장착 안내에 제한을 표시한다"), RunItemPresentation::EquipmentDetails(Member.Items[Bow]).ToString().Contains(TEXT("화살통만")));
    if (!TestTrue(TEXT("활과 화살통을 함께 장착한다"), Change(Quiver, Off))) return false;
    const FRunPartyMember Equipped = Member;
    const URunEquipmentCatalog& Equipment = URunEquipmentCatalog::Get();
    for (const FRunItemDefinition& Item : Catalog)
    {
        const FRunEquipmentProfile* Profile = Equipment.ResolveProfile(Item);
        if (!Profile || Equipment.GetOccupiedSlots(*Profile, Off).Num() != 1) continue;
        const int32 Index = Member.Items.Add(Item);
        TestEqual(Item.ItemId.ToString(), RunEquipmentRules::CanDrop(Member, Index, Off, Error), Item.Tags.HasTag(EquipmentCombatRules::QuiverTag));
        Member.Items.Pop();
    }
    for (int32 Index : {Shield, Dagger})
    {
        TestFalse(TEXT("드래그 미리보기에서 교체를 거절한다"), RunEquipmentRules::CanDrop(Member, Index, Off, Error));
        TestFalse(TEXT("직접 장착 명령도 거절한다"), Change(Index, Off));
        TestTrue(TEXT("화살통만 허용한다는 안내를 준다"), Error.ToString().Contains(TEXT("화살통만")));
        TestTrue(TEXT("거절 시 장착, 스킬, 변경 번호를 보존한다"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Member, &Equipped, 0));
    }
    TestTrue(TEXT("화살통을 먼저 끼워도 활 장착 시 유지한다"), Change(Bow, FGameplayTag()) && Change(Bow, Main));
    TestEqual(TEXT("보조 칸의 화살통을 유지한다"), RunEquipmentRules::FindItemIndexAtSlot(Member, Off), Quiver);
    TestTrue(TEXT("활을 벗으면 다른 보조 무기도 허용한다"), Change(Bow, FGameplayTag()) && Change(Dagger, Off));
    if (!TestTrue(TEXT("활 장착으로 단검과 단검 스킬을 해제한다"), Change(Bow, Main) && Member.Skills == Equipped.Skills)) return false;

    // Reconstruct an older bow and dagger save, including the action queued before the equipment rule changed.
    // 장비 규칙 변경 전에 활과 단검을 함께 착용하고 단검 스킬을 예약한 저장을 구성합니다.
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    FRunPartyMember& Saved = Save->Party.Add_GetRef(Member);
    FRunEquipmentSlot& OldOff = Saved.Equipment.Slots.AddDefaulted_GetRef();
    OldOff.SlotTag = Off;
    OldOff.ItemIndex = Dagger;
    if (!TestTrue(TEXT("이전 단검 스킬을 복원한다"), RunEquipmentRules::AppendIntrinsicSkills(Saved, Saved.Skills, Error))) return false;
    TestFalse(TEXT("잘못된 슬롯 조합을 직접 제출할 수 없다"), RunEquipmentRules::Validate(Saved, Error));
    FRunPartyMember Broken = Saved;
    Broken.Skills.Reset();
    TOptional<FRunPartyMember> Restored;
    TestFalse(TEXT("저장된 스킬 목록의 손상을 장비 변환으로 숨기지 않는다"), RunEquipmentRules::RestoreBowLoadout(Broken, Restored, Error));
    const auto Actions = RunWeaponActives::Preview(Saved.Items[Dagger].Tags);
    if (!TestFalse(TEXT("단검에 액티브가 있다"), Actions.IsEmpty())) return false;
    Save->CombatCheckpoint.SchemaVersion = 3;
    Save->CombatCheckpoint.PlanRevision = 1;
    FCombatCheckpointUnit& Unit = Save->CombatCheckpoint.Units.AddDefaulted_GetRef();
    Unit.Team = ETeam::Player;
    Unit.PartySlot = Saved.SlotIndex;
    Unit.RoundUnitId = 1;
    Unit.Skills = Saved.Skills;
    FCombatCheckpointRoundPlan& Plan = Save->CombatCheckpoint.RoundPlans.AddDefaulted_GetRef();
    Plan.UnitId = Plan.Command.UnitId = Unit.RoundUnitId;
    Plan.Command.SkillId = Actions[0].Tag.GetTagName();
    if (!TestTrue(TEXT("기존 장비 조합이 있는 저장을 변환한다"), RunContentMigration::RestoreBowLoadouts(*Save, Error))) return false;
    TestTrue(TEXT("활만 장착한 스킬과 전투 스킬이 일치한다"), Saved.Skills == Member.Skills && Unit.Skills == Member.Skills);
    TestTrue(TEXT("단검은 가방에 보존한다"), Saved.Items.Num() == 4 && !RunEquipmentRules::IsItemEquipped(Saved, Dagger));
    TestTrue(TEXT("사라진 단검 스킬 예약을 취소한다"), Plan.Command.SkillId.IsNone() && Save->CombatCheckpoint.PlanRevision == 2);
    TestTrue(TEXT("다시 읽어도 중복 해제하지 않는다"), RunContentMigration::RestoreBowLoadouts(*Save, Error) && Saved.Equipment.Revision == Member.Equipment.Revision + 1);
    return true;
}

#endif
