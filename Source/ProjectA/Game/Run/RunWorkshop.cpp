#include "Game/Run/RunWorkshop.h"
#include "Game/Run/RunBagItemRules.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace
{
    const FName PendingChoice(TEXT("Workshop_Pending"));

    const FRunItemDefinition* FindBase(const URunSaveGame& Save, FName Id)
    {
        return Save.ItemShopState.Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
    }

    bool IsGradeAllowed(int32 Grade, bool bForge)
    {
        return FMath::IsWithinInclusive(Grade, 0, bForge ? 2 : 3);
    }

    bool Draw(const URunSaveGame& Save, FGameplayTag Town, const TArray<FName>& Materials, bool bForge, FRandomStream Random, TArray<FName>& Result)
    {
        if (Materials.Num() != (bForge ? 3 : 1)) return false;
        int32 Grade = INDEX_NONE;
        for (FName Id : Materials)
        {
            const FRunItemDefinition* Item = FindBase(Save, Id);
            if (!Item || !Item->Tags.HasTag(RunItemCatalog::GetEquipmentTag())) return false;
            const int32 Rank = RunWorkshop::Rank(*Item);
            if (!IsGradeAllowed(Rank, bForge) || (Grade != INDEX_NONE && Grade != Rank)) return false;
            Grade = Rank;
        }
        int32 Count = 1;
        if (bForge)
        {
            const int32 Roll = Random.RandRange(0, 99);
            if (Roll >= 95 && Grade < 2) Grade += 2;
            else
            {
                ++Grade;
                if (Roll >= 75) Count = 3;
            }
        }

        static const TArray<FGameplayTag> Groups =
        {
            RunItemShopCatalog::GetWeaponTag(), RunItemCatalog::GetHeadTag(), FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body")),
            FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Hands")), RunItemCatalog::GetFeetTag(), FGameplayTag::RequestGameplayTag(TEXT("Item.Accessory"))
        };
        TArray<FGameplayTagWeightedCandidate> Candidates;
        TArray<FName> Ids;
        TArray<int32> Slots;
        TArray<int32> Sizes;
        Sizes.Init(0, Groups.Num());
        for (const FRunItemDefinition& Item : Save.ItemShopState.Catalog)
        {
            if (Item.ItemId.IsNone() || RunWorkshop::Rank(Item) != Grade
                || (!bForge && Item.ItemId == Materials[0])
                || !RunItemShopCatalog::MatchesStockSource(Item, Town)
                || Item.Tags.HasTag(RunItemCatalog::GetDrawSuspendedTag())
                || !RunWeaponSkillRules::CanGenerate(Item, Save.WeaponSkillRules)) continue;
            const int32 Slot = Groups.IndexOfByPredicate([&](FGameplayTag Tag) { return Item.Tags.HasTag(Tag); });
            if (Slot == INDEX_NONE) continue;
            Candidates.AddDefaulted_GetRef().Tags = Item.Tags;
            Ids.Add(Item.ItemId);
            Slots.Add(Slot);
            ++Sizes[Slot];
        }
        // Each available slot contributes one total weight, even after a previous draw removed an item from it.
        // 먼저 뽑힌 상품을 제외한 뒤에도 후보가 남은 부위별로 총 가중치가 1이 되게 합니다.
        for (int32 Pick = 0; Pick < Count; ++Pick)
        {
            for (int32 Index = 0; Index < Candidates.Num(); ++Index) Candidates[Index].BaseWeight = 1.f / Sizes[Slots[Index]];
            TArray<int32> Selected;
            if (!GameplayTagCandidateSelection::Select(Candidates, FGameplayTagQuery(), 1, false, Random, Selected) || Selected.Num() != 1) return false;
            const int32 Index = Selected[0];
            Result.Add(Ids[Index]);
            --Sizes[Slots[Index]];
            Candidates.RemoveAt(Index);
            Ids.RemoveAt(Index);
            Slots.RemoveAt(Index);
        }
        return true;
    }

    bool Give(URunSaveGame& Save, FRunPartyMember& Buyer, FRunTownEncounterRecord& Record, FName Id, FText& OutError)
    {
        const FRunItemDefinition* Base = FindBase(Save, Id);
        if (!Base || !Record.WorkshopChoices.Contains(Id)
            || Buyer.Equipment.Revision == MAX_int32) return false;
        const uint32 Seed = HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Record.Request.CharacterId));
        FRandomStream Random(static_cast<int32>(HashCombine(Seed, GetTypeHash(Record.Request.ExpectedUses))));
        FRunItemDefinition Reward;
        if (!RunWeaponSkillRules::Generate(*Base, Save.WeaponSkillRules, Random, Reward, OutError)) return false;
        // Keep the same item identity across a retry and a replay of the saved order.
        // 재시도와 저장된 주문의 재검증에서 같은 장비를 식별합니다.
        Reward.ItemInstanceId = FGuid::Combine(Save.Identity.RunId, Record.Request.RequestId);
        Reward.bSaleLocked = Record.bWorkshopSaleLocked;
        Record.OptionId = Id;
        Record.Item = Reward.DisplayName;
        Buyer.Items.Add(MoveTemp(Reward));
        ++Buyer.Equipment.Revision;
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Record.Request.EncounterId, Buyer.CharacterId, Id, Record.WorkshopChoices);
        OutError = FText::GetEmpty();
        return true;
    }

    bool IsChoiceFor(const FRunTownEncounterCommand& Choice, const FRunTownEncounterRecord& Record)
    {
        const auto& Order = Record.Request;
        return Choice.WorkshopId == Order.RequestId && Choice.CharacterId == Order.CharacterId
            && Choice.TargetId == Order.CharacterId && Choice.Visit == Order.Visit
            && Choice.EncounterId == Order.EncounterId && Choice.ExpectedUses == Order.ExpectedUses + 1
            && Choice.Materials.IsEmpty() && Choice.EquipmentRevision == INDEX_NONE
            && !Choice.PartnerId.IsValid() && Choice.Wager == 0
            && Record.WorkshopChoices.Num() == 3 && Record.WorkshopChoices.Contains(Choice.OptionId);
    }
}

int32 RunWorkshop::Rank(const FRunItemDefinition& Item)
{
    return RunBagItemRules::GetGrade(Item);
}

bool RunWorkshop::CanOffer(const FRunPartyMember& Member, int32 Index, bool bForge)
{
    if (!Member.Items.IsValidIndex(Index) || RunEquipmentRules::IsItemEquipped(Member, Index)) return false;
    const FRunItemDefinition& Item = Member.Items[Index];
    return Item.ItemInstanceId.IsValid() && !Item.ItemId.IsNone()
        && !Item.IsFutureLoan() && !Item.IsSealed()
        && !Item.Tags.HasTag(RunItemCatalog::GetTrophyTag())
        && !RunEquipmentRules::IsStartingOutfit(Item) && IsGradeAllowed(Rank(Item), bForge)
        && Item.Tags.HasTag(RunItemCatalog::GetEquipmentTag());
}

bool RunWorkshop::IsPending(const FRunTownEncounterRecord& Record)
{
    return Record.WorkshopChoices.Num() == 3 && Record.OptionId == PendingChoice;
}

bool RunWorkshop::Apply(URunSaveGame& Save, FRunPartyMember& Buyer, const FRunTownEncounterCommand& Command, bool bForge, FRandomStream Random, FText& OutError)
{
    OutError = FText::FromString(TEXT("선택한 장비나 제작 기록이 바뀌었습니다. 다시 선택하세요."));
    if (Command.TargetId != Buyer.CharacterId || Command.PartnerId.IsValid()
        || Command.Wager != 0) return false;
    TArray<FRunTownEncounterRecord>& History = Save.TargetRun.TownEncounter.Records;
    FRunTownEncounterRecord* Pending = History.FindByPredicate([&](const FRunTownEncounterRecord& Entry)
    {
        return Entry.Request.CharacterId == Buyer.CharacterId && IsPending(Entry);
    });
    if (Pending)
    {
        if (!bForge || !IsChoiceFor(Command, *Pending)) return false;
        Pending->WorkshopClaim = Command;
        return Give(Save, Buyer, *Pending, Command.OptionId, OutError);
    }
    if (Command.Materials.Num() != (bForge ? 3 : 1)
        || Command.EquipmentRevision != Buyer.Equipment.Revision
        || Buyer.Equipment.Revision >= MAX_int32 - Command.Materials.Num()
        || !Command.OptionId.IsNone() || Command.WorkshopId.IsValid()) return false;
    FRunTownEncounterRecord Record;
    Record.Request = Command;
    TSet<FGuid> Seen;
    for (const FGuid& Id : Command.Materials)
    {
        if (RunInnTable::Locked(Save.TargetRun.InnTable, Buyer.CharacterId, Id))
        {
            OutError = FText::FromString(TEXT("여관에 맡긴 장비는 교환이나 합성 재료로 쓸 수 없습니다."));
            return false;
        }
        const int32 Index = Buyer.Items.IndexOfByPredicate([&](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Id; });
        if (Seen.Contains(Id) || !CanOffer(Buyer, Index, bForge)) return false;
        Seen.Add(Id);
        if (Buyer.Items[Index].bSaleLocked) Record.WorkshopLockedInputs |= 1u << Record.WorkshopInputs.Num();
        Record.WorkshopInputs.Add(Buyer.Items[Index].ItemId);
    }
    Record.bWorkshopSaleLocked = Record.WorkshopLockedInputs != 0;
    OutError = FText::FromString(TEXT("재료의 등급과 교환 가능한 장비를 확인하세요."));
    if (!Draw(Save, Save.EncounterProgress.TownTag, Record.WorkshopInputs, bForge, Random, Record.WorkshopChoices)) return false;

    // Use the normal discard transaction so transferred quest rewards also close their original claim.
    // 양도받은 퀘스트 보상도 원래 수령 기록에 처분을 남기도록 가방의 버리기 거래를 사용합니다.
    TArray<FRunBagItemNotice> Notices;
    const TArray<FGuid> Owners = {Buyer.CharacterId};
    for (const FGuid& Id : Command.Materials)
    {
        FRunBagItemCommand Drop;
        Drop.CharacterId = Buyer.CharacterId;
        Drop.ItemInstanceId = Id;
        Drop.ExpectedRevision = Buyer.Equipment.Revision;
        if (!RunBagItemRules::Apply(Save, Drop, Owners, Notices, OutError)) return false;
    }
    Record.OptionId = PendingChoice;
    if (Record.WorkshopChoices.Num() == 1 && !Give(Save, Buyer, Record, Record.WorkshopChoices[0], OutError)) return false;
    History.Add(MoveTemp(Record));
    OutError = FText::GetEmpty();
    return true;
}

bool RunWorkshop::FinishOrders(URunSaveGame& Save, FText& OutError)
{
    for (FRunTownEncounterRecord& Record : Save.TargetRun.TownEncounter.Records)
    {
        if (!IsPending(Record)) continue;
        FRunPartyMember* Buyer = Save.Party.FindByPredicate([&](const FRunPartyMember& Member) { return Member.CharacterId == Record.Request.CharacterId; });
        if (!Buyer || !Give(Save, *Buyer, Record, Record.WorkshopChoices[0], OutError)) return false;
    }
    return true;
}

bool RunWorkshop::Validate(const URunSaveGame& Save, const FRunTownEncounterRecord& Record, const RunTownEncounters::FEncounter& Event, FRandomStream Random)
{
    const FRunTownEncounterCommand& Order = Record.Request;
    const bool bForge = Event.Mode == RunTownEncounters::EMode::Forge;
    if (Order.Visit < 1 || Order.Visit > RunTownServices::VisitNumber(Save.CompletedNodes.Num())
        || Order.Materials.Num() != (bForge ? 3 : 1) || Order.Materials.Num() != Record.WorkshopInputs.Num()
        || Order.ExpectedUses < 0 || Order.ExpectedUses == MAX_int32
        || Order.EquipmentRevision >= MAX_int32 - Order.Materials.Num()
        || Record.WorkshopLockedInputs >= (1u << Order.Materials.Num())
        || Record.bWorkshopSaleLocked != (Record.WorkshopLockedInputs != 0)
        || Order.EquipmentRevision < 0 || Order.TargetId != Order.CharacterId
        || Order.WorkshopId.IsValid() || !Order.OptionId.IsNone()
        || Order.PartnerId.IsValid() || Order.Wager != 0 || Record.Gold != 0) return false;
    const FRunTownDefinition* Town = RunTownLayout::SelectTown(Save.TargetRun, (Order.Visit - 1) * 2);
    if (!Town || !Event.TownTags.HasTagExact(Town->TownTag)) return false;
    TArray<FName> Choices;
    if (!Draw(Save, Town->TownTag, Record.WorkshopInputs, bForge, Random, Choices) || Choices != Record.WorkshopChoices) return false;
    const auto& Claim = Record.WorkshopClaim;
    if (Claim.RequestId.IsValid() && (!IsChoiceFor(Claim, Record) || Claim.OptionId != Record.OptionId)) return false;
    const bool bPending = IsPending(Record);
    const FGuid ProductId = FGuid::Combine(Save.Identity.RunId, Order.RequestId);
    if (Order.Materials.Contains(ProductId)) return false;
    for (const FRunPartyMember& Member : Save.Party)
    {
        if (bPending && Member.CharacterId == Order.CharacterId && Member.Equipment.Revision == MAX_int32) return false;
        for (const FRunItemDefinition& Item : Member.Items)
        {
            if (Item.ItemInstanceId != ProductId) continue;
            if (bPending || Item.ItemId != Record.OptionId
                || Item.bSaleLocked != Record.bWorkshopSaleLocked) return false;
        }
    }
    const bool bVisiting = Order.Visit == RunTownServices::VisitNumber(Save.CompletedNodes.Num()) && !Save.EncounterProgress.bCompleted;
    if (bPending) return bForge && bVisiting && Record.Item.IsEmpty();
    if (Choices.Num() == 3 && !Claim.RequestId.IsValid())
    {
        if (bVisiting || Record.OptionId != Choices[0]) return false;
    }
    return Choices.Contains(Record.OptionId) && !Record.Item.IsEmpty();
}
