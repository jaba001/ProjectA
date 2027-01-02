#include "Game/Run/RunBagItemRules.h"

#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunSkillDependencies.h"

namespace
{
    bool CanReceiveItem(const FRunPartyMember& Member)
    {
        return Member.bCreated
            && Member.bHasSkillLoadout
            && Member.CharacterId.IsValid()
            && !Member.OwnerAccountId.IsEmpty()
            && FMath::IsFinite(Member.CurrentHP)
            && Member.CurrentHP > 0.f
            && Member.Equipment.Revision < MAX_int32;
    }

    // Keep the equipped weapon family and a working bow/quiver pair when comparing potential upgrades.
    // 업그레이드를 비교할 때 현재 무기 계열과 사용 가능한 활·화살통 조합을 유지합니다.
    bool FitsWeapon(const FRunItemDefinition& Old, const FRunItemDefinition& Gift)
    {
        const FGameplayTag Weapon = RunItemShopCatalog::GetWeaponTag();
        if (!Old.Tags.HasTag(Weapon)) return true;
        for (const FGameplayTag Tag : Old.Tags)
        {
            if (Tag != Weapon
                && Tag.MatchesTag(Weapon)
                && Gift.Tags.HasTag(Tag)) return true;
        }
        return false;
    }

    bool ImprovesStats(const FRunItemDefinition& Gift, const FRunItemDefinition& Old, bool bMagic)
    {
        int32 Better = 0;
        const auto Compare = [&Better](float NewValue, float OldValue)
        {
            Better += NewValue > OldValue ? 1 : NewValue < OldValue ? -1 : 0;
        };
        Compare(Gift.WeaponDamage, Old.WeaponDamage);
        Compare(Gift.MagicDamage, Old.MagicDamage);
        Compare(Gift.Armor, Old.Armor);
        Compare(Gift.Stats.MaxHP, Old.Stats.MaxHP);
        Compare(Gift.Stats.MaxHPPercent, Old.Stats.MaxHPPercent);
        Compare(Gift.Stats.Agility, Old.Stats.Agility);
        Compare(Gift.AmmoCapacity, Old.AmmoCapacity);
        if (bMagic)
        {
            Compare(Gift.Stats.Intelligence, Old.Stats.Intelligence);
            Compare(Gift.Stats.MaxMP, Old.Stats.MaxMP);
        }
        else Compare(Gift.Stats.Strength, Old.Stats.Strength);
        return Better > 0;
    }

    void RecordGift(URunSaveGame& Save, const FRunItemDefinition& Item, FGuid RecipientId)
    {
        if (FRunGoldRewardClaim* Claim = RunPersonalRules::FindItemClaim(Save, Item.ItemInstanceId)) Claim->TransferredTo = Claim->CharacterId == RecipientId ? FGuid() : RecipientId;
    }

    void Notify(TArray<FRunBagItemNotice>& Notices, FGuid SenderId, FGuid RecipientId, const FRunItemDefinition& Item, bool bReturned = false)
    {
        FRunBagItemNotice& Notice = Notices.AddDefaulted_GetRef();
        Notice.SenderId = SenderId;
        Notice.RecipientId = RecipientId;
        Notice.ItemName = Item.DisplayName.ToString();
        Notice.bReturned = bReturned;
    }

    void GiveToHuman(URunSaveGame& Save, FGuid SenderId, FRunPartyMember& Recipient, const FRunItemDefinition& Item, TArray<FRunBagItemNotice>& Notices)
    {
        Recipient.Items.Add(Item);
        ++Recipient.Equipment.Revision;
        RecordGift(Save, Item, Recipient.CharacterId);
        Notify(Notices, SenderId, Recipient.CharacterId, Item);
    }

    // Spare equipment is kept for alternate builds, offered to a human who can use it or sold at an active item shop.
    // 벗은 장비는 다른 빌드에 쓸 수 있으면 보관하고, 필요한 인간 동료에게 주거나 이용 중인 장비 상점에 판매합니다.
    bool HandleSpare(URunSaveGame& Save, FRunPartyMember& Owner, int32 Index, const FRunItemDefinition& Gift, TConstArrayView<FGuid> Humans, TArray<FRunBagItemNotice>& Notices, FText& OutError)
    {
        using namespace RunBagItemRules;
        const FRunItemDefinition Item = Owner.Items[Index];
        if (RunEquipmentRules::IsStartingOutfit(Item)
            || Item.IsFutureLoan() || Item.IsSealed()
            || HasAlternateUse(Item, Gift)
            || Owner.Equipment.Revision == MAX_int32) return true;
        for (FRunPartyMember& Ally : Save.Party)
        {
            if (!Humans.Contains(Ally.CharacterId) || !CanReceiveItem(Ally)) continue;
            FRunPartyMember Trial;
            if (!FindUpgrade(Ally, Item, Trial)) continue;
            if (!RunEquipmentRules::RemoveBagItem(Owner, Index, OutError)) return false;
            GiveToHuman(Save, Owner.CharacterId, Ally, Item, Notices);
            return true;
        }
        if (Save.EncounterProgress.IsItemShop()) SellSpare(Save, Owner, Index, Save.ItemShopState, Save.EncounterProgress);
        return true;
    }
}

int32 RunBagItemRules::GetGrade(const FRunItemDefinition& Item)
{
    static const TArray<FGameplayTag> Grades =
    {
        RunItemShopCatalog::ResolveRarityTag(TEXT("흰색")), RunItemShopCatalog::ResolveRarityTag(TEXT("초록색")), RunItemShopCatalog::ResolveRarityTag(TEXT("파란색")),
        RunItemShopCatalog::ResolveRarityTag(TEXT("보라색")), RunItemShopCatalog::ResolveRarityTag(TEXT("주황색"))
    };
    return Grades.IndexOfByKey(Item.RarityTag.IsValid() ? Item.RarityTag : Item.CatalogRarityTag);
}

bool RunBagItemRules::UsesMagic(const FRunPartyMember& Member)
{
    return Member.Equipment.Slots.ContainsByPredicate([&Member](const FRunEquipmentSlot& Slot)
    {
        const FRunItemDefinition& Item = Member.Items[Slot.ItemIndex];
        return EquipmentCombatRules::IsDamageWeapon(Item.Tags) && Item.MagicDamage > Item.WeaponDamage;
    });
}

// Try the real equip command so occupancy, skill grants and two-handed conflicts agree with manual equipment.
// 실제 장착 명령을 적용해 슬롯 점유, 부여 스킬, 양손 장비 충돌을 수동 장착과 똑같이 판정합니다.
bool RunBagItemRules::FindUpgrade(const FRunPartyMember& Member, const FRunItemDefinition& Gift, FRunPartyMember& Result)
{
    const FRunEquipmentProfile* Profile = URunEquipmentCatalog::Get().ResolveProfile(Gift);
    if (!Profile) return false;
    const bool bMagic = UsesMagic(Member);
    int32 LowestReplacedGrade = MAX_int32;
    for (const FGameplayTag Slot : Profile->AllowedSlots)
    {
        FRunPartyMember Trial = Member;
        FRunEquipmentCommand Equip;
        Equip.CharacterId = Member.CharacterId;
        Equip.ItemIndex = Trial.Items.Add(Gift);
        Equip.ExpectedRevision = Member.Equipment.Revision;
        Equip.TargetSlot = Slot;
        FText Error;
        if (!RunEquipmentRules::Apply(Trial, Equip, Error)) continue;
        FGameplayTagContainer Equipped;
        for (const FRunEquipmentSlot& Entry : Trial.Equipment.Slots) Equipped.AppendTags(Trial.Items[Entry.ItemIndex].Tags);
        if (Equipped.HasTag(EquipmentCombatRules::CommonBowTag) != Equipped.HasTag(EquipmentCombatRules::QuiverTag)) continue;
        if (!RunSkillDependencies::EvaluateEquipped(Trial, Equip.ItemIndex).bCompatible) continue;
        int32 ReplacedGrade = INDEX_NONE;
        bool bImproves = true;
        for (const FRunEquipmentSlot& Entry : Member.Equipment.Slots)
        {
            if (RunEquipmentRules::IsItemEquipped(Trial, Entry.ItemIndex)) continue;
            const FRunItemDefinition& Old = Member.Items[Entry.ItemIndex];
            ReplacedGrade = FMath::Max(ReplacedGrade, GetGrade(Old));
            if (!FitsWeapon(Old, Gift)
                || GetGrade(Gift) < GetGrade(Old)
                || (GetGrade(Gift) == GetGrade(Old) && !ImprovesStats(Gift, Old, bMagic)
                    && RunSkillDependencies::EvaluateEquipped(Member, Entry.ItemIndex).bCompatible))
            {
                bImproves = false;
                break;
            }
        }
        if (!bImproves || ReplacedGrade >= LowestReplacedGrade) continue;
        if (!RunSkillDependencies::DescribeLoss(Member, Trial).IsEmpty()) continue;
        LowestReplacedGrade = ReplacedGrade;
        Result = MoveTemp(Trial);
    }
    return LowestReplacedGrade != MAX_int32;
}

bool RunBagItemRules::HasAlternateUse(const FRunItemDefinition& Item, const FRunItemDefinition& Upgrade)
{
    static const FGameplayTag Passive = FGameplayTag::RequestGameplayTag(TEXT("Item.Passive"), false);
    for (const FGameplayTag Tag : Item.Tags)
    {
        if (Tag.MatchesTag(Passive) && !Upgrade.Tags.HasTag(Tag)) return true;
    }
    for (const FSoftObjectPath& Skill : Item.GrantedSkills)
    {
        if (!Upgrade.GrantedSkills.Contains(Skill)) return true;
    }
    return !Item.AiRules.IsEmpty() && Item.AiRules != Upgrade.AiRules;
}

bool RunBagItemRules::SellSpare(URunSaveGame& Save, FRunPartyMember& Owner, int32 Index, FRunItemShopState& Shop, const FRunEncounterProgress& Encounter)
{
    if (!Owner.Items.IsValidIndex(Index)) return false;
    const FRunItemDefinition Item = Owner.Items[Index];
    FRunItemSaleCommand Sale;
    Sale.CharacterId = Owner.CharacterId;
    Sale.ItemIndex = Index;
    Sale.Asset = Item.Asset;
    Sale.ItemInstanceId = Item.ItemInstanceId;
    Sale.ExpectedEquipmentRevision = Owner.Equipment.Revision;
    Sale.ExpectedShopRevision = Shop.Revision;
    Sale.EncounterId = Encounter.SelectedEncounterId;
    const int32 Before = Owner.Gold;
    FText Error;
    if (!RunItemSaleRules::Apply(Owner, Shop, Encounter, Sale, Error)) return false;
    if (FRunGoldRewardClaim* Claim = RunPersonalRules::FindItemClaim(Save, Item.ItemInstanceId)) Claim->bItemSold = true;
    RunChoiceLog::Add(Save, ERunChoiceKind::Sale, Sale.EncounterId, Sale.CharacterId, RunChoiceLog::ItemKey(Item), {}, Owner.Gold - Before);
    return true;
}

bool RunBagItemRules::Apply(URunSaveGame& Save, const FRunBagItemCommand& Command, TConstArrayView<FGuid> HumanCharacters, TArray<FRunBagItemNotice>& Notices, FText& OutError)
{
    FRunPartyMember* Sender = Save.Party.FindByPredicate([&Command](const FRunPartyMember& Member) { return Member.CharacterId == Command.CharacterId; });
    OutError = FText::FromString(TEXT("가방이 변경되었거나 사용할 수 없는 아이템입니다."));
    if (!Sender
        || !CanReceiveItem(*Sender)
        || !HumanCharacters.Contains(Sender->CharacterId)
        || Sender->Equipment.Revision != Command.ExpectedRevision) return false;
    int32 Index = Command.ItemIndex;
    if (Command.ItemInstanceId.IsValid())
    {
        Index = Sender->Items.IndexOfByPredicate([&Command](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Command.ItemInstanceId; });
        if (Command.ItemIndex != INDEX_NONE && Index != Command.ItemIndex) return false;
    }
    else if (Save.WeaponSkillAcquisitionVersion != 0) return false;
    if (!Sender->Items.IsValidIndex(Index)
        || Sender->Items[Index].ItemInstanceId != Command.ItemInstanceId
        || RunEquipmentRules::IsItemEquipped(*Sender, Index)
        || RunEquipmentRules::IsStartingOutfit(Sender->Items[Index])
        || Sender->Items[Index].IsFutureLoan() || Sender->Items[Index].IsSealed()
        || Sender->Items[Index].Tags.HasTagExact(RunItemCatalog::GetCoreTag())
        || !RunItemShopCatalog::ValidateItem(Sender->Items[Index])) return false;
    if (!Command.RecipientId.IsValid())
    {
        if (!RunEquipmentRules::RemoveBagItem(*Sender, Index, OutError)) return false;
        if (FRunGoldRewardClaim* Claim = RunPersonalRules::FindItemClaim(Save, Command.ItemInstanceId)) Claim->bItemDiscarded = true;
        return true;
    }
    FRunPartyMember* Recipient = Save.Party.FindByPredicate([&Command](const FRunPartyMember& Member) { return Member.CharacterId == Command.RecipientId; });
    OutError = FText::FromString(TEXT("다른 생존 파티원에게만 전달할 수 있습니다."));
    if (!Recipient
        || Recipient == Sender
        || !CanReceiveItem(*Recipient)) return false;
    const FRunItemDefinition Gift = Sender->Items[Index];
    if (HumanCharacters.Contains(Recipient->CharacterId))
    {
        if (!RunEquipmentRules::RemoveBagItem(*Sender, Index, OutError)) return false;
        GiveToHuman(Save, Sender->CharacterId, *Recipient, Gift, Notices);
        return true;
    }
    FRunPartyMember Equipped;
    if (!FindUpgrade(*Recipient, Gift, Equipped))
    {
        // Invalidate the submitted command but leave the exact returned copy in its original position.
        // 제출된 명령은 무효화하고 돌려준 사본은 원래 위치에 그대로 둡니다.
        ++Sender->Equipment.Revision;
        Notify(Notices, Recipient->CharacterId, Sender->CharacterId, Gift, true);
        OutError = FText::GetEmpty();
        return true;
    }
    if (!RunEquipmentRules::RemoveBagItem(*Sender, Index, OutError)) return false;
    TArray<int32> Replaced;
    for (const FRunEquipmentSlot& Slot : Recipient->Equipment.Slots)
    {
        if (!RunEquipmentRules::IsItemEquipped(Equipped, Slot.ItemIndex)) Replaced.Add(Slot.ItemIndex);
    }
    *Recipient = MoveTemp(Equipped);
    RecordGift(Save, Gift, Recipient->CharacterId);
    Replaced.Sort(TGreater<int32>());
    for (const int32 OldIndex : Replaced)
    {
        if (!HandleSpare(Save, *Recipient, OldIndex, Gift, HumanCharacters, Notices, OutError)) return false;
    }
    return true;
}
