#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusRules.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunWeaponActives.h"
#include "Misc/AutomationTest.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"
#include "UI/Gameplay/RunItemPresentation.h"

namespace EquipmentChannelTests
{
    using namespace ProjectACombatTags;

    FRunEquipmentVisual& Add(TArray<FRunEquipmentVisual>& Gear, FGameplayTag Slot, FGameplayTag Tag, float Physical, float Magic)
    {
        FRunEquipmentVisual& Item = Gear.AddDefaulted_GetRef();
        Item.SlotTag = Slot;
        if (Tag.IsValid()) Item.ItemTags.AddTag(Tag);
        Item.WeaponDamage = Physical;
        Item.MagicDamage = Magic;
        return Item;
    }

    int32 Applied(const FCombatRoundSkill& Hit, FGameplayTag Status)
    {
        const FCombatStatusApplication* Entry = Hit.StatusApplications.FindByPredicate([Status](const FCombatStatusApplication& Other) { return Other.Status == Status; });
        return Entry ? Entry->Value : 0;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentChannelPowerTest, "ProjectA.Combat.Equipment.ChannelPower", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentChannelPowerTest::RunTest(const FString& Parameters)
{
    using namespace EquipmentChannelTests;
    using namespace EquipmentCombatRules;
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    const FGameplayTag Ring = FGameplayTag::RequestGameplayTag(TEXT("Item.Accessory.Ring"));
    const FGameplayTag Weapon = RunItemShopCatalog::GetWeaponTag();

    // A sword and a dagger in the hands, a design ring, and an older armor entry that only carries the unused default physical value.
    // 양손의 검과 단검, 기획 반지, 그리고 쓰지 않는 기본 물리 수치만 가진 이전 방어구 항목입니다.
    TArray<FRunEquipmentVisual> Gear;
    Add(Gear, Main, Weapon, 100.f, 0.f).StatusPower = {{Status_Burning, 50.f}, {Status_Shocked, 50.f}};
    Add(Gear, Off, Weapon, 40.f, 0.f).StatusPower = {{Status_Burning, 10.f}, {Status_Bleeding, 7.f}};
    Add(Gear, Ring, RunItemCatalog::GetEquipmentTag(), 6.f, 4.f).StatusPower = {{Status_Burning, 5.f}, {Status_Poisoned, 3.f}};
    Add(Gear, FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body")), FGameplayTag(), 10.f, 0.f);

    TestEqual(TEXT("주 손 스킬: 주 손 무기와 나머지 장비의 물리 합산"), ChannelPower(Gear, Main, Skill_Element_Physical), 106.f);
    TestEqual(TEXT("보조 손 스킬: 다른 손 무기는 제외"), ChannelPower(Gear, Off, Skill_Element_Physical), 46.f);
    TestEqual(TEXT("손을 지정하지 않으면 양손 평균에 나머지 장비 합산"), ChannelPower(Gear, FGameplayTag(), Skill_Element_Physical), 76.f);
    TestEqual(TEXT("마법 피해도 장비 전체 합산"), ChannelPower(Gear, FGameplayTag(), Skill_Attack_Magic), 4.f);
    TestEqual(TEXT("화상: 주 손 무기와 반지"), ChannelPower(Gear, Main, Status_Burning), 55.f);
    TestEqual(TEXT("화상: 보조 손 무기와 반지"), ChannelPower(Gear, Off, Status_Burning), 15.f);
    TestEqual(TEXT("화상: 양손 평균과 반지"), ChannelPower(Gear, FGameplayTag(), Status_Burning), 35.f);
    TestEqual(TEXT("냉각은 장비 수치 채널이 아님"), ChannelPower(Gear, Main, Status_Chilled), 0.f);
    float Damage = 0.f;
    TestTrue(TEXT("무기 피해는 장비 전체의 물리 합계"), ResolveDamage(Gear, Main, Damage) && Damage == 106.f);
    const TArray<FRunEquipmentVisual> Unarmed = {Gear[2]};
    TestFalse(TEXT("피해 무기가 없으면 다른 장비의 물리 수치만으로 공격하지 않음"), ResolveDamage(Unarmed, FGameplayTag(), Damage));

    // 80% power: burn 55 x 0.8 = 44 joins the skill's own 5, poison 3 x 0.8 rounds to 2, and the other hand's bleeding stays out.
    // 위력 80%: 화상 55 x 0.8 = 44가 스킬 고정 5에 더해지고, 중독 3 x 0.8은 2로 반올림되며, 다른 손의 출혈은 빠집니다.
    FCombatRoundSkill Hit;
    Hit.DamageWeaponSlot = Main;
    Hit.Variant.PowerScale = 0.8f;
    Hit.StatusApplications.Add({Status_Burning, 5});
    FCombatRoundSkill Plain = Hit;
    AddStatusPower(Gear, Plain);
    TestEqual(TEXT("기본 배율: 화상"), Applied(Plain, Status_Burning), 49);
    TestEqual(TEXT("기본 배율: 중독 반올림"), Applied(Plain, Status_Poisoned), 2);
    TestEqual(TEXT("기본 배율: 감전"), Applied(Plain, Status_Shocked), 40);
    TestEqual(TEXT("다른 손 무기의 출혈은 제외"), Applied(Plain, Status_Bleeding), 0);
    TestEqual(TEXT("스킬 고정 상태와 같은 항목으로 합침"), Plain.StatusApplications.Num(), 3);

    // A skill row can emphasize one status and block another while the rest keep following the power.
    // 스킬 행은 한 상태를 강조하고 다른 상태를 막을 수 있으며, 나머지는 위력을 따릅니다.
    FCombatRoundSkill Tuned = Hit;
    TestTrue(TEXT("상태 배율 열 해석"), RunWeaponActives::ParseStatusScales(TEXT("Status.Burning=200;Status.Shocked=0"), 80.f, Tuned.EquipmentStatusScales));
    TestTrue(TEXT("배율은 위력 80%에 대한 비율로 저장"), Tuned.EquipmentStatusScales.Num() == 2 && FMath::IsNearlyEqual(Tuned.EquipmentStatusScales[0].Scale, 2.5f));
    AddStatusPower(Gear, Tuned);
    TestEqual(TEXT("화상 200%: 55 x 2 + 고정 5"), Applied(Tuned, Status_Burning), 115);
    TestEqual(TEXT("감전 0%는 부여하지 않음"), Applied(Tuned, Status_Shocked), 0);
    TestEqual(TEXT("배율을 적지 않은 중독은 위력을 따름"), Applied(Tuned, Status_Poisoned), 2);

    // A later power modifier carries over to an overridden status, and any positive amount applies at least 1.
    // 이후의 위력 보정은 배율을 바꾼 상태에도 반영되며, 0보다 큰 수치는 최소 1을 부여합니다.
    FCombatRoundSkill Boosted = Tuned;
    Boosted.StatusApplications = Hit.StatusApplications;
    Boosted.Variant.PowerScale = 0.96f;
    AddStatusPower(Gear, Boosted);
    TestEqual(TEXT("위력 20% 증가는 화상 배율에도 반영"), Applied(Boosted, Status_Burning), 137);
    FCombatRoundSkill Weak = Hit;
    Weak.StatusApplications.Reset();
    Weak.Variant.PowerScale = 0.1f;
    AddStatusPower(Gear, Weak);
    TestEqual(TEXT("0.3은 최소 1"), Applied(Weak, Status_Poisoned), 1);
    TestEqual(TEXT("5.5는 6으로 반올림"), Applied(Weak, Status_Burning), 6);

    TArray<FCombatStatusScale> Scales;
    TestTrue(TEXT("빈 열은 배율 없음"), RunWeaponActives::ParseStatusScales(TEXT(""), 100.f, Scales) && Scales.IsEmpty());
    TestTrue(TEXT("중독·출혈은 0 또는 50~150"), RunWeaponActives::ParseStatusScales(TEXT("Status.Poisoned=0;Status.Bleeding=150"), 100.f, Scales));
    for (const TCHAR* Invalid : {TEXT("Status.Poisoned=200"), TEXT("Status.Bleeding=40"), TEXT("Status.Chilled=100"), TEXT("Status.Stunned=100"), TEXT("Status.Burning"),
        TEXT("Status.Burning=1001"), TEXT("Status.Burning=100;Status.Burning=50"), TEXT("Status.Burning=100;"), TEXT("Skill.Element.Physical=100")})
    {
        Scales.Reset();
        TestFalse(*FString::Printf(TEXT("잘못된 상태 배율 거부: %s"), Invalid), RunWeaponActives::ParseStatusScales(Invalid, 100.f, Scales));
    }

    // A shipped bow shot validates the scales and shows the loadout's status total on its equipped card.
    // 실제 활 사격으로 배율 검증과 장착 카드의 장비 상태 합계 표시를 확인합니다.
    FRunEquipmentVisual Bow;
    Bow.SlotTag = Main;
    Bow.ItemTags.AddTag(EquipmentCombatRules::CommonBowTag);
    if (!TestTrue(TEXT("물푸레나무 활 태그"), RunWeaponActives::AppendTags(TEXT("Weapon_Bow_White"), Bow.ItemTags))) return false;
    Bow.StatusPower = {{Status_Burning, 10.f}};
    const TArray<FRunEquipmentVisual> Archer = {Bow, Gear[2]};
    FCombatRoundUnitView Wielder;
    Wielder.UnitId = 1;
    TArray<FCombatRoundSkill> Skills;
    TSet<FSoftObjectPath> Replaced;
    FText Error;
    if (!TestTrue(TEXT("활 액티브"), RunWeaponActives::Append(Archer, Wielder, Skills, Replaced, Error))) return false;
    const FCombatRoundSkill* Found = CombatSkillVariants::Find(Skills, TEXT("Skill.Active.Shot"), Wielder.UnitId);
    if (!TestNotNull(TEXT("사격"), Found)) return false;
    FCombatRoundSkill Shot = *Found;
    const int32 Burn = FMath::Max(1, FMath::RoundToInt32(15.f * Shot.Variant.PowerScale));
    const FString Card = RunWeaponActives::PreviewEquipped(Shot, &Archer).Values.ToString();
    TestTrue(TEXT("장착 카드에 활과 반지의 화상 합계 표시"), Card.Contains(FString::Printf(TEXT("화상 %d"), Burn)) && Card.Contains(TEXT("중독")));
    TestFalse(TEXT("장비를 넘기지 않으면 스킬 고정 상태만 표시"), RunWeaponActives::PreviewEquipped(Shot).Values.ToString().Contains(TEXT("화상")));
    TestTrue(TEXT("배율이 없는 스킬은 유효"), CombatRoundRules::IsValidSkill(Shot));
    FCombatStatusScale Scale;
    Scale.Status = Status_Burning;
    Scale.Scale = 2.f;
    Shot.EquipmentStatusScales = {Scale};
    TestTrue(TEXT("화상 배율을 가진 스킬은 유효"), CombatRoundRules::IsValidSkill(Shot));
    Shot.EquipmentStatusScales.Add(Scale);
    TestFalse(TEXT("같은 상태의 배율 중복은 거부"), CombatRoundRules::IsValidSkill(Shot));
    Shot.EquipmentStatusScales.SetNum(1);
    Shot.EquipmentStatusScales[0].Scale = 101.f;
    TestFalse(TEXT("범위를 벗어난 배율은 거부"), CombatRoundRules::IsValidSkill(Shot));
    Shot.EquipmentStatusScales[0].Scale = 1.f;
    Shot.EquipmentStatusScales[0].Status = Status_Chilled;
    TestFalse(TEXT("장비 수치가 없는 상태의 배율은 거부"), CombatRoundRules::IsValidSkill(Shot));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemStatusColumnTest, "ProjectA.Run.Shop.ItemStatusColumns", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemStatusColumnTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    FString Csv;
    if (!TestTrue(TEXT("아이템 기획 표 읽기"), ProjectACsv::LoadDataCatalog(TEXT("ITEM_DESIGN_DRAFT.csv"), Csv))) return false;
    const FCsvParser Parser(MoveTemp(Csv));
    const auto& Rows = Parser.GetRows();
    const auto Column = [&Rows](const TCHAR* Header) { return Rows[0].IndexOfByPredicate([Header](const TCHAR* Name) { return FCString::Strcmp(Name, Header) == 0; }); };
    const int32 Source = Rows.IndexOfByPredicate([](const TArray<const TCHAR*>& Row) { return FCString::Strcmp(Row[0], TEXT("Armor_Chest_White")) == 0; });
    const int32 Physical = Column(TEXT("일반 피해"));
    const int32 Burn = Column(TEXT("화상"));
    const int32 Poison = Column(TEXT("중독"));
    const int32 Shock = Column(TEXT("감전"));
    if (!TestTrue(TEXT("누비 갑옷 행과 수치 열"), Source != INDEX_NONE && Physical != INDEX_NONE && Burn != INDEX_NONE && Poison == Burn + 1 && Shock == Burn + 3)) return false;
    const auto MakeRow = [](const TArray<const TCHAR*>& Fields)
    {
        return FString::JoinBy(Fields, TEXT(","), [](const TCHAR* Field)
        {
            return TEXT("\"") + FString(Field).Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");
        });
    };
    TArray<const TCHAR*> Row = Rows[Source];
    Row[Physical] = TEXT("4");
    Row[Burn] = TEXT("6");
    Row[Shock] = TEXT("12");
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!TestTrue(TEXT("방어구의 물리·상태 수치 읽기"), RunItemCatalog::LoadFromString(MakeRow(Rows[0]) + TEXT("\n") + MakeRow(Row), Items, nullptr, Error) && Items.Num() == 1))
    {
        AddError(Error.ToString());
        return false;
    }
    const FRunItemDefinition& Item = Items[0];
    TestTrue(TEXT("상태 수치는 0이 아닌 열만 저장"), Item.StatusPower.Num() == 2
        && Item.StatusPower[0].Status == Status_Burning && Item.StatusPower[0].Value == 6.f
        && Item.StatusPower[1].Status == Status_Shocked && Item.StatusPower[1].Value == 12.f);
    TestTrue(TEXT("수치를 가진 아이템은 판매 검증 통과"), Item.WeaponDamage == 4.f && RunItemShopCatalog::ValidateItem(Item));
    const FString Stats = RunItemPresentation::DesignStats(Item).ToString();
    TestTrue(TEXT("툴팁에 방어구의 물리 피해와 상태 수치 표시"), Stats.Contains(TEXT("일반 피해 4")) && Stats.Contains(TEXT("화상 6")) && Stats.Contains(TEXT("감전 12")));
    FRunItemDefinition Chilled = Item;
    Chilled.StatusPower.Add({Status_Chilled, 3.f});
    TestFalse(TEXT("냉각 수치를 가진 저장 아이템은 거부"), RunItemShopCatalog::ValidateItem(Chilled));
    for (const TCHAR* Invalid : {TEXT("1.5"), TEXT("-1"), TEXT("10000")})
    {
        Row[Poison] = Invalid;
        TestFalse(*FString::Printf(TEXT("잘못된 상태 수치 거부: %s"), Invalid), RunItemCatalog::LoadFromString(MakeRow(Rows[0]) + TEXT("\n") + MakeRow(Row), Items, nullptr, Error));
        TestTrue(TEXT("상태 수치 오류를 알림"), Error.ToString().Contains(TEXT("화상·중독·출혈·감전")));
    }
    return true;
}

#endif
