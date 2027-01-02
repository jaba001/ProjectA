#include "UI/Gameplay/TownEncounterWidget.h"

#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunGeneralEvents.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunTownContracts.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/TownEncounterOption.h"

void UTownEncounterWidget::PickPoster(FName Id)
{
    SelectedPoster = Id;
    SelectedOption = NAME_None;
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::PickContract(FGuid TargetId, FName OptionId, FGuid ItemId, int32 Revision)
{
    SelectedTarget = TargetId;
    SelectedOption = OptionId;
    SelectedMaterials.Reset();
    if (ItemId.IsValid()) SelectedMaterials.Add(ItemId);
    WorkshopRevision = Revision;
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::ShowContract(const FGameplayViewState& View, const FRunPartyMember& Guest, const FRunTownEncounterView& State,
    const RunTownEncounters::FEncounter& Encounter, bool bCanUse)
{
    using RunTownEncounters::EMode;
    WagerPanel->SetVisibility(ESlateVisibility::Collapsed);
    DicePanel->SetVisibility(ESlateVisibility::Collapsed);
    Button_Use->SetIsEnabled(false);
    EncounterResult->SetText(State.Last.Item);
    GuestName->SetText(Guest.CharacterName);
    StatMana->SetText(FText::GetEmpty());
    StatStrength->SetText(FText::GetEmpty());
    StatAgility->SetText(FText::GetEmpty());
    StatIntelligence->SetText(FText::GetEmpty());
    StatEffects->SetText(FText::GetEmpty());
    int32 Rows = 0;
    bool bReady = false;
    const bool bBorrow = Encounter.Mode == EMode::Borrow;
    const bool bRepay = Encounter.Mode == EMode::Repay;
    const bool bDragon = Encounter.Mode == EMode::DragonTrial;
    const auto Choice = [&](FName Id, const FText& Name, const FText& Detail)
    {
        auto* Row = GetRow(Rows++);
        if (!Row) return;
        const bool bPicked = SelectedOption == Id;
        Row->Show(Name, Detail, FText::GetEmpty(), bPicked, bCanUse);
        Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Id);
        bReady |= bPicked;
    };
    if (Encounter.Mode == EMode::GiantFeast)
    {
        StatHealth->SetText(FText::FromString(TEXT("한 번의 식사 · 최대 5접시")));
        StatStrength->SetText(FText::FromString(TEXT("체하면 이번 접시 보상 없음")));
        StatAgility->SetText(FText::FromString(TEXT("다음 PvE 이동·공격 속도 -20%")));
        StatEffects->SetText(FText::FromString(TEXT("최대 HP·힘 증가는 계속 유지됩니다.")));
        if (State.Remaining > 0)
        {
            StatMana->SetText(FText::FromString(FString::Printf(TEXT("%d번째 접시 · 체할 확률 %d%%"), State.Uses + 1, 10 * State.Uses)));
            Choice(TEXT("Eat"), FText::FromString(State.Uses ? TEXT("더 먹는다") : TEXT("첫 접시를 먹는다")), RunGeneralEvents::Plate(State.Uses));
            if (State.Uses) Choice(TEXT("Stop"), FText::FromString(TEXT("그만 먹는다")), FText::FromString(TEXT("지금까지의 보상을 지키고 식사를 마칩니다.")));
        }
    }
    else if (Encounter.Mode == EMode::LakeWeapon || Encounter.Mode == EMode::Weave)
    {
        const bool bLake = Encounter.Mode == EMode::LakeWeapon;
        if (WorkshopOwner != Guest.CharacterId || WorkshopRevision != Guest.Equipment.Revision)
        {
            SelectedMaterials.Reset();
            SelectedOption = NAME_None;
            bConfirming = false;
        }
        WorkshopOwner = Guest.CharacterId;
        WorkshopRevision = Guest.Equipment.Revision;
        StatHealth->SetText(FText::FromString(bLake ? TEXT("가방의 무기 한 점") : TEXT("내 장비 두 점 · 직조 2G")));
        StatStrength->SetText(FText::FromString(bLake ? TEXT("원래 무기 · 정직의 보상 1G") : TEXT("무기와 장갑 · 직격 +5%")));
        StatAgility->SetText(FText::FromString(bLake ? TEXT("황금 무기 · 판매가 +3G") : TEXT("갑옷과 신발 · 시작 보호막 10")));
        StatIntelligence->SetText(FText::FromString(bLake ? TEXT("은빛 무기 · 첫 직격 +10%") : TEXT("투구와 액세서리 · 충전 시간 -5%")));
        StatEffects->SetText(FText::FromString(bLake ? TEXT("거짓말하면 40% 확률로 무기 소실") : TEXT("함께 착용해야 발동합니다.")));
        const auto* First = Guest.Items.FindByPredicate([&](const auto& Item) { return !SelectedMaterials.IsEmpty() && Item.ItemInstanceId == SelectedMaterials[0]; });
        if (First) StatMana->SetText(RunItemPresentation::BaseName(*First));
        if (bLake && First)
        {
            Choice(TEXT("Original"), FText::FromString(TEXT("원래 무기입니다")), FText::FromString(TEXT("무기와 1G를 받습니다.")));
            Choice(TEXT("Gold"), FText::FromString(TEXT("황금 무기입니다")), FText::FromString(TEXT("판매가 +3G · 소실 위험 40%")));
            Choice(TEXT("Silver"), FText::FromString(TEXT("은빛 무기입니다")), FText::FromString(TEXT("첫 직격 +10% · 소실 위험 40%")));
        }
        if (!bLake) SelectedOption = NAME_None;
        for (int32 Index = 0; Index < Guest.Items.Num(); ++Index)
        {
            if (!RunGeneralEvents::Eligible(Guest, Index, bLake)) continue;
            const auto& Gear = Guest.Items[Index];
            const bool bPicked = SelectedMaterials.Contains(Gear.ItemInstanceId);
            const auto Link = !bLake && First ? RunGeneralEvents::Weave(*First, Gear) : FGameplayTag();
            if (!bLake && First && !bPicked && !Link.IsValid()) continue;
            if (!bLake && bPicked && Link.IsValid())
            {
                SelectedOption = Link.GetTagName();
                bReady = Guest.Gold >= 2 && SelectedMaterials.Num() == 2;
                if (const auto* Rule = RunTownEffects::Find(Link)) StatEffects->SetText(Rule->Blessing);
            }
            auto* Row = GetRow(Rows++);
            if (!Row) continue;
            const bool bAllowed = bLake || bPicked || SelectedMaterials.Num() < 2;
            const FText Note = FText::FromString(bPicked ? TEXT("선택 해제") : TEXT("선택"));
            Row->Show(RunItemPresentation::BaseName(Gear), RunItemPresentation::EquipmentSlotDescription(Gear), Note, bPicked, bCanUse && bAllowed);
            Row->SetToolTipText(RunItemPresentation::Tooltip(Gear, View.ItemRarities));
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickMaterial, Gear.ItemInstanceId, !bLake);
        }
    }
    else if (Encounter.Mode == EMode::NoonDuel)
    {
        StatHealth->SetText(FText::FromString(TEXT("한 명만 출전 · 파티당 한 번")));
        StatStrength->SetText(FText::FromString(TEXT("선공은 조준을 이깁니다.")));
        StatAgility->SetText(FText::FromString(TEXT("엄폐는 선공을 이깁니다.")));
        StatIntelligence->SetText(FText::FromString(TEXT("조준은 엄폐를 이깁니다.")));
        StatEffects->SetText(FText::FromString(TEXT("첫 수에서 지면 충전 1초 지연")));
        const RunNoonDuel::FPoster* Wanted = nullptr;
        for (const auto& Poster : RunNoonDuel::Posters())
        {
            auto* Row = GetRow(Rows++);
            const auto* Likely = RunNoonDuel::FindMove(Poster.Preferred);
            if (!Row || !Likely) return;
            const bool bPicked = SelectedPoster == Poster.Monster;
            const FText Detail = FText::Format(FText::FromString(TEXT("첫 수는 {0}을 선호합니다. HP ×{1}")), Likely->Name, FText::AsNumber(Poster.Health));
            const FText Gold = FText::Format(FText::FromString(TEXT("{0}G")), FText::AsNumber(Poster.Gold));
            Row->Show(Poster.Name, Detail, Gold, bPicked, bCanUse);
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickPoster, Poster.Monster);
            if (bPicked) Wanted = &Poster;
        }
        if (Wanted)
        {
            StatMana->SetText(Wanted->Name);
            for (const auto& Move : RunNoonDuel::Moves())
            {
                auto* Row = GetRow(Rows++);
                if (!Row) return;
                const FName Id = Wanted->Choice(Move.Tag);
                const bool bPicked = SelectedOption == Id;
                Row->Show(Move.Name, Move.Hint, FText::FromString(TEXT("첫 수")), bPicked, bCanUse);
                Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Id);
                bReady |= bPicked;
            }
        }
    }
    else if (bDragon)
    {
        StatHealth->SetText(FText::FromString(TEXT("같은 구간 상 난이도 총 HP의 1.5배")));
        StatStrength->SetText(FText::FromString(TEXT("서약 · 적 공격력 +25%")));
        StatAgility->SetText(FText::FromString(TEXT("서약 승리 · 3G 추가")));
        StatIntelligence->SetText(FText::FromString(TEXT("파티당 한 번 · 호스트 선택")));
        StatEffects->SetText(FText::FromString(TEXT("패배 시 보상 없음 · 목숨 유지")));
        const auto Items = RunItemCatalog::GetPresentationItems();
        for (const auto& Rule : RunDragonTrial::Choices())
        {
            const auto* Prize = RunDragonTrial::Reward(Items, Rule.Trophy);
            if (!Prize) continue;
            for (bool bOath : {false, true})
            {
                auto* Row = GetRow(Rows++);
                if (!Row) return;
                const FName Id = Rule.Option(bOath);
                const bool bPicked = SelectedOption == Id;
                const FText Detail = FText::Format(FText::FromString(TEXT("{0} · {1}")), Rule.Danger, RunItemPresentation::BaseName(*Prize));
                Row->Show(Rule.Name, Detail, FText::FromString(bOath ? TEXT("서약 +3G") : TEXT("일반")), bPicked, bCanUse);
                Row->SetToolTipText(RunItemPresentation::Tooltip(*Prize, View.ItemRarities));
                Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Id);
                if (bPicked)
                {
                    StatMana->SetText(RunItemPresentation::BaseName(*Prize));
                    StatEffects->SetText(RunItemPresentation::EquipmentDetails(*Prize));
                    bReady = true;
                }
            }
        }
    }
    else if (bBorrow || bRepay)
    {
        StatHealth->SetText(FText::FromString(bBorrow ? TEXT("무료 · 주황색 1개 대여") : TEXT("이번 마을에서 상환")));
        StatStrength->SetText(FText::FromString(TEXT("PvP 3승 뒤 갚기")));
        StatAgility->SetText(FText::FromString(TEXT("주황색 1개 보내기")));
        StatIntelligence->SetText(FText::FromString(TEXT("미상환 시 장비 소멸")));
        StatEffects->SetText(FText::FromString(TEXT("시간의 역설 · 최대 HP -30%")));
        const auto Items = RunItemCatalog::GetPresentationItems();
        for (const auto& Offer : State.FutureOffers)
        {
            const auto* Member = View.FindCreatedMember(Offer.TargetId);
            if (!Member || Member->CurrentHP <= 0.f) continue;
            if (bBorrow)
            {
                const auto* Item = Items.FindByPredicate([&](const auto& Entry) { return Entry.ItemId == Offer.Item; });
                if (!Item) continue;
                auto* Row = GetRow(Rows++);
                if (!Row) return;
                const bool bPicked = SelectedTarget == Member->CharacterId && SelectedOption == Offer.Item;
                const FText Title = FText::Format(FText::FromString(TEXT("{0} · {1}")), Member->CharacterName, RunItemPresentation::BaseName(*Item));
                Row->Show(Title, RunItemPresentation::EquipmentSlotDescription(*Item), FText::FromString(TEXT("주황색")), bPicked, bCanUse);
                Row->SetToolTipText(RunItemPresentation::Tooltip(*Item, View.ItemRarities));
                Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickContract, Member->CharacterId, Offer.Item, FGuid(), int32(INDEX_NONE));
                if (bPicked)
                {
                    bReady = true;
                    StatMana->SetText(Title);
                }
            }
            else
            {
                for (int32 Index = 0; Index < Member->Items.Num(); ++Index)
                {
                    const auto& Item = Member->Items[Index];
                    if (!RunTownContracts::CanReturn(Item)) continue;
                    auto* Row = GetRow(Rows++);
                    if (!Row) return;
                    const bool bPicked = SelectedTarget == Member->CharacterId && SelectedMaterials.Contains(Item.ItemInstanceId)
                        && WorkshopRevision == Member->Equipment.Revision;
                    const bool bLoan = Offer.LoanId == Item.ItemInstanceId;
                    const FText Title = FText::Format(FText::FromString(TEXT("{0} · {1}")), Member->CharacterName, RunItemPresentation::BaseName(Item));
                    const FText Detail = FText::FromString(bLoan ? TEXT("빌린 장비를 돌려보냅니다.") : TEXT("대신 보내면 빌린 장비를 계속 소유합니다."));
                    const FText Note = FText::FromString(RunEquipmentRules::IsItemEquipped(*Member, Index) ? TEXT("착용 중") : TEXT("가방"));
                    Row->Show(Title, Detail, Note, bPicked, bCanUse);
                    Row->SetToolTipText(RunItemPresentation::Tooltip(Item, View.ItemRarities));
                    Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickContract, Member->CharacterId, FName(TEXT("Return")), Item.ItemInstanceId, Member->Equipment.Revision);
                    if (bPicked)
                    {
                        bReady = true;
                        StatMana->SetText(Title);
                    }
                }
            }
        }
    }
    else
    {
        const bool bTake = Encounter.Mode == EMode::Carry;
        const bool bDue = State.CrateAge == 3;
        StatHealth->SetText(FText::FromString(TEXT("봉인된 상자 · 가방 한 칸")));
        StatMana->SetText(RunTownContracts::CrateLabel(State.CrateAge));
        StatStrength->SetText(FText::FromString(TEXT("세 번째 마을에서 14G")));
        StatAgility->SetText(FText::FromString(TEXT("개봉 시 보수 포기")));
        StatEffects->SetText(FText::FromString(TEXT("판매·양도·버리기 불가")));
        const auto Add = [&](FName Id, const TCHAR* Name, const TCHAR* Detail)
        {
            auto* Row = GetRow(Rows++);
            if (!Row) return;
            const bool bPicked = SelectedOption == Id;
            Row->Show(FText::FromString(Name), FText::FromString(Detail), FText::GetEmpty(), bPicked, bCanUse);
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Id);
            bReady |= bPicked;
        };
        if (bTake) Add(TEXT("Carry"), TEXT("운반을 맡는다"), TEXT("한 파티에 한 상자만 맡을 수 있습니다."));
        else
        {
            if (bDue) Add(TEXT("Deliver"), TEXT("상단에 넘긴다"), TEXT("내용물을 보지 않고 14G를 받습니다."));
            Add(TEXT("Open"), TEXT("지금 열어 본다"), TEXT("배달 보수를 포기합니다. 미믹이면 다음 PvE에서 먼저 싸운 뒤 원래 퀘스트로 돌아옵니다."));
        }
    }
    for (int32 Index = Rows; Index < OptionList->GetChildrenCount(); ++Index) OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
    bReady &= bCanUse;
    bConfirming &= bReady;
    FText Status = FText::FromString(TEXT("원하는 항목을 고르세요."));
    if (!bCanUse && bDragon && !State.Uses) Status = FText::FromString(TEXT("현재 호스트만 퀘스트 전에 선택할 수 있습니다."));
    else if (!bCanUse) Status = FText::FromString(State.Uses ? TEXT("이번 이용을 마쳤습니다.") : TEXT("지금은 이용할 수 없습니다."));
    else if (Encounter.Mode == EMode::Weave && Guest.Gold < 2) Status = FText::FromString(TEXT("직조 비용 2G가 필요합니다."));
    else if (Encounter.Mode == EMode::NoonDuel && !bReady) Status = FText::FromString(SelectedPoster.IsNone() ? TEXT("수배서를 고르세요.") : TEXT("첫 행동을 고르세요."));
    else if (!Rows) Status = FText::FromString(TEXT("지금 선택할 수 있는 장비가 없습니다."));
    else if (bConfirming)
    {
        if (LeaveLabel) LeaveLabel->SetText(FText::FromString(TEXT("취소")));
        Status = Encounter.ConfirmLabel;
    }
    EncounterStatus->SetText(Status);
    UseLabel->SetText(bConfirming ? FText::FromString(TEXT("확정")) : Encounter.ActionLabel);
    Button_Use->SetIsEnabled(bReady);
}
