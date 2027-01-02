#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunStateValidation.h"
#include "Game/Run/RunTownMiddleEvents.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunTownEarlyEvents.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunTownFair.h"
#include "Game/Run/RunWeaponOrders.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunPersonalScope.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunBagItemRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunEncounterPoolDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"

bool URunStateSubsystem::CanShowItemShopReroll() const
{
    if (Phase != ERunPhase::Shop || !EncounterProgress.IsItemShop()) return false;
    if (ActivePersonalId.IsValid())
    {
        const TPair<int32, bool>* Cached = CachedPersonalRerolls.Find(ActivePersonalId);
        if (!Cached || Cached->Key != ItemShopState.Revision) Cached = &CachedPersonalRerolls.Add(ActivePersonalId, {ItemShopState.Revision, RunItemShopCatalog::CanReroll(ItemShopState, WeaponSkillRules.SchemaVersion == 1 ? &WeaponSkillRules : nullptr)});
        return Cached->Value;
    }
    // Cache only the button state for this published stock. The server checks every actual reroll separately.
    // 확정된 진열의 버튼 상태만 재사용하고 실제 갱신은 서버에서 요청마다 다시 검증합니다.
    if (!CachedItemShopReroll.IsSet())
    {
        const FRunWeaponSkillRulesState* Rules = WeaponSkillRules.SchemaVersion == 1 ? &WeaponSkillRules : nullptr;
        CachedItemShopReroll = RunItemShopCatalog::CanReroll(ItemShopState, Rules);
    }
    return CachedItemShopReroll.GetValue();
}

void URunStateSubsystem::StashTownShopStock(URunSaveGame& Save)
{
    FRunEncounterProgress& Progress = Save.EncounterProgress;
    const FRunEncounterOffer* Selected = Progress.FindSelectedOffer();
    if (!Selected || !Selected->IsItemShop()
        || Save.ItemShopState.ActiveEncounterId != Selected->EncounterId
        || Save.ItemShopState.Revision <= 0) return;
    const FName EncounterId = Selected->EncounterId;
    FRunTownShopStock* Stock = Progress.TownStocks.FindByPredicate([EncounterId](const FRunTownShopStock& Entry) { return Entry.EncounterId == EncounterId; });
    if (!Stock)
    {
        Stock = &Progress.TownStocks.AddDefaulted_GetRef();
        Stock->EncounterId = EncounterId;
    }
    Stock->Offers = Save.ItemShopState.Offers;
    Stock->RerollPrice = Save.ItemShopState.RerollPrice;
}

bool URunStateSubsystem::OpenTownShopStock(URunSaveGame& Save, const FRunEncounterOffer& Offer, FText& OutError)
{
    FRunItemShopState& Shop = Save.ItemShopState;
    if (Shop.Revision == MAX_int32)
    {
        OutError = NSLOCTEXT("RunItemShop", "ShopRevisionOverflow", "상점 갱신 횟수가 한도에 도달해 상점을 열 수 없습니다.");
        return false;
    }
    const int32 Visit = RunTownServices::VisitNumber(Save.EncounterProgress.AfterCompletedNodeCount);
    const FGameplayTag VisitTag = Shop.TownRarities.IsEmpty() ? FGameplayTag() : RunTownLayout::GetVisitTag(Visit);
    if (const FRunTownShopStock* Stock = Save.EncounterProgress.FindTownStock(Offer.EncounterId))
    {
        // Reopen the stock this visit already showed; a fresh revision rejects requests aimed at another building.
        // 이번 방문에서 보여준 진열을 다시 열며 새 revision으로 다른 건물을 향한 요청을 거절합니다.
        Shop.Offers = Stock->Offers;
        Shop.RerollPrice = Stock->RerollPrice;
        Shop.ActiveEncounterId = Offer.EncounterId;
        Shop.ActiveTownTag = Save.EncounterProgress.TownTag;
        Shop.ActiveVisitTag = VisitTag;
        Shop.ActiveItemQuery = Offer.ItemQuery;
        Shop.ActiveStockPolicyVersion = Offer.ItemStockPolicyVersion;
        Shop.Revision = FMath::Max(Shop.Revision, 0) + 1;
        return true;
    }
    const FRunWeaponSkillRulesState* FrozenWeaponRules = Save.WeaponSkillRules.SchemaVersion == 1 ? &Save.WeaponSkillRules : nullptr;
    return RunItemShopCatalog::BeginVisit(Shop, Offer.EncounterId, Offer.ItemQuery, Offer.ItemStockPolicyVersion, OutError, FrozenWeaponRules, Save.EncounterProgress.TownTag, VisitTag);
}

const FRunPartyMember* URunStateSubsystem::ResolveInventoryActor(const FRunAccountId& AccountId, FGuid CharacterId, FText& InOutError) const
{
    if (MissingTownAccounts.Contains(AccountId)) return nullptr;
    const FRunPartyMember* Member = PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.CharacterId == CharacterId; });
    if (!Member || !Member->bHasSkillLoadout
        || !FMath::IsFinite(Member->CurrentHP)
        || Member->CurrentHP <= 0.f
        || !URunIdentityLibrary::IsCharacterOwner(RunIdentity, PartyMembers, CharacterId, AccountId)) return nullptr;
    if (!HasParticipationRoster()) return RunIdentity.HasSingleLocalParticipant() && !Member->bPlayerControlled ? nullptr : Member;

    // A valid AI mode is still a denial. Preserve the action-specific message when validation succeeds.
    // AI 전환 상태도 유효한 조작 모드이므로 검증 성공 시 요청별 거절 문구를 유지합니다.
    EPartyControlMode Mode = EPartyControlMode::ServerAI;
    FText ControlError;
    if (!URunParticipationLibrary::ResolveControlMode(Participation, RunIdentity, PartyMembers, CharacterId, Mode, ControlError))
    {
        InOutError = ControlError;
        return nullptr;
    }
    return Mode == EPartyControlMode::Human ? Member : nullptr;
}

bool URunStateSubsystem::PurchaseShopOffer(const FRunAccountId& BuyerAccountId, FGuid CharacterId, FName OfferId, FText& OutError, int32 ExpectedShopRevision)
{
    TArray<FRunBagItemNotice> Notices;
    return PurchaseShopOffer(BuyerAccountId, {CharacterId, OfferId, ExpectedShopRevision, FGuid()}, Notices, OutError);
}

bool URunStateSubsystem::PurchaseShopOffer(const FRunAccountId& BuyerAccountId, const FRunShopPurchaseCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError)
{
    OutNotices.Reset();
    const FGuid CharacterId = Command.CharacterId;
    const FName OfferId = Command.OfferId;
    const int32 ExpectedShopRevision = Command.ExpectedShopRevision;
    const FPersonalScope Personal(*this, CharacterId);
    OutError = NSLOCTEXT("RunSkillShop", "Unavailable", "현재 상점에서 구매할 수 없습니다.");
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun()
        || bManagedResumePending
        || Phase != ERunPhase::Shop
        || EncounterProgress.bCompleted
        || EncounterProgress.SelectedEncounterId.IsNone()) return false;
    const bool bItemShop = EncounterProgress.IsItemShop();
    const bool bItemReroll = bItemShop && OfferId == FRunItemShopState::GetRerollOfferId();
    if (Command.RecipientId.IsValid()
        && (!bItemShop || bItemReroll))
    {
        OutError = FText::FromString(TEXT("동료에게 전달할 장비를 선택해 주세요."));
        return false;
    }
    const FRunEncounterOffer* Selected = EncounterProgress.FindSelectedOffer();
    if (Selected && Selected->IsService()) return PurchaseRecoveryOffer(BuyerAccountId, CharacterId, OfferId, OutError, ExpectedShopRevision);
    const bool bSkillReroll = !bItemShop && OfferId == FRunSkillShopState::GetRerollOfferId();
    const bool bRecovery = !bItemShop && OfferId == FRunSkillShopState::GetRecoveryOfferId();
    int32 Price = 0;
    int32 ItemIndex = INDEX_NONE;
    bool bOrder = false;
    bool bExtra = false;
    const auto* Seat = TargetRun.InnTable.Seats.Find(CharacterId);
    const FRunSkillShopOffer* Offer = nullptr;
    if (bItemShop)
    {
        OutError = NSLOCTEXT("RunItemShop", "ChangedStock", "상점 상품이 변경되었거나 구매할 수 없습니다. 최신 목록에서 다시 선택하세요.");
        if (ItemShopState.SchemaVersion != 1 || ItemShopState.Revision <= 0
            || ItemShopState.Revision == MAX_int32
            || ExpectedShopRevision != ItemShopState.Revision) return false;
        if (bItemReroll) Price = ItemShopState.RerollPrice;
        else
        {
            const auto Matches = [OfferId](const FRunItemShopOffer& Candidate) { return Candidate.OfferId == OfferId; };
            ItemIndex = ItemShopState.Offers.IndexOfByPredicate(Matches);
            if (ItemIndex == INDEX_NONE && Seat && Seat->ExtraShop == EncounterProgress.SelectedEncounterId)
            {
                ItemIndex = Seat->ExtraStock.IndexOfByPredicate(Matches);
                bExtra = ItemIndex != INDEX_NONE;
            }
            if (ItemIndex == INDEX_NONE)
            {
                // Other buyers keep their personal revision. Always check the party's sale on the server as well.
                // 다른 구매자의 개인 진열 번호는 그대로이므로 서버에서 파티 주문 마감 여부도 확인합니다.
                if (!RunWeaponOrders::IsOpen(EncounterProgress) || RunWeaponOrders::IsComplete(ItemShopState)) return false;
                ItemIndex = ItemShopState.PartyOrders.IndexOfByPredicate(Matches);
                if (ItemIndex == INDEX_NONE) return false;
                bOrder = true;
            }
            const FRunItemShopOffer& Product = bExtra ? Seat->ExtraStock[ItemIndex] : bOrder ? ItemShopState.PartyOrders[ItemIndex] : ItemShopState.Offers[ItemIndex];
            if (Product.bSold) return false;
            const FRunItemDefinition& Item = Product.Item;
            if (!bOrder)
            {
                const FRunItemRarityProbabilityState* Probabilities = RunItemRarityProbabilities::FindStockProbabilities(ItemShopState, ItemShopState.ActiveVisitTag, ItemShopState.ActiveTownTag);
                if (!Probabilities || !RunItemRarityProbabilities::AllowsRarity(*Probabilities, Item.CatalogRarityTag)
                    || !RunItemShopCatalog::MatchesStockSource(Item, ItemShopState.GetSpecialtyTown())) return false;
            }
            if (!URunEquipmentCatalog::Get().ResolveProfile(Item))
            {
                OutError = NSLOCTEXT("RunItemShop", "UnsupportedPurchase", "장착할 수 없는 상품은 더 이상 판매하지 않습니다. 리롤하거나 상점을 나가세요.");
                return false;
            }
            Price = bOrder ? RunWeaponOrders::Price : RunTownShops::Price(Item, ItemShopState.ActiveTownTag);
        }
    }
    else
    {
        if (UsesWeaponSkills() || SkillShopState.SchemaVersion != 1) return false;
        if (SkillShopState.Revision > 0)
        {
            OutError = NSLOCTEXT("RunSkillShop", "ChangedStock", "스킬 상점이 변경되었습니다. 최신 목록에서 다시 선택하세요.");
            if (SkillShopState.Revision == MAX_int32 || ExpectedShopRevision != SkillShopState.Revision) return false;
        }
        if (bSkillReroll)
        {
            if (URunEncounterPoolDataAsset::GetSkillShopOfferCount(SkillShopState) <= 0
                || SkillShopState.Revision <= 0
                || SkillShopState.RerollPrice == MAX_int32) return false;
            Price = SkillShopState.RerollPrice;
        }
        else if (bRecovery) Price = SkillShopState.Recovery.Price;
        else
        {
            Offer = SkillShopState.Offers.FindByPredicate([OfferId](const FRunSkillShopOffer& Candidate) { return Candidate.OfferId == OfferId; });
            if (!Offer) return false;
            Price = Offer->Price;
        }
    }
    if (Price <= 0) return false;
    OutError = NSLOCTEXT("RunSkillShop", "OwnCharacterOnly", "본인이 직접 조작하는 생존 캐릭터만 구매할 수 있습니다.");
    const FRunPartyMember* Member = ResolveInventoryActor(BuyerAccountId, CharacterId, OutError);
    if (!Member) return false;
    float RecoveredHP = Member->CurrentHP;
    if (bItemReroll || bSkillReroll) Price = RunTownEffects::RerollPrice(Member, Price, bItemReroll);
    if (bItemShop && Selected && !bOrder
        && !RunTownFair::Shop(*Member, Selected->GetResolvedTag(), bItemReroll, Price))
    {
        OutError = FText::FromString(TEXT("이번 방문에는 계약 때문에 해당 거래를 할 수 없습니다."));
        return false;
    }
    if (bRecovery)
    {
        FProfessionDefinition Profession;
        if (!ResolveMemberProfession(*Member, Profession, OutError)) return false;
        const float Limit = RunTownEffects::RecoveryLimit(*Member, Profession.MaxHP);
        if (Member->CurrentHP >= Limit)
        {
            OutError = Member->PaidHP > 0 ? FText::FromString(TEXT("체력으로 낸 HP만큼 낮아진 회복 상한까지 이미 회복했습니다.")) : NSLOCTEXT("RunSkillShop", "AlreadyFullHP", "HP가 이미 가득 차 있습니다.");
            return false;
        }
        if (!RunTownEffects::CanRestoreHP(*Member))
        {
            OutError = FText::FromString(TEXT("뱀파이어는 흡혈로만 HP를 회복합니다."));
            return false;
        }
        RecoveredHP = Limit;
    }
    else if (Offer)
    {
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Offer->Skill.TryLoad());
        FCombatRoundSkill Definition;
        OutError = NSLOCTEXT("RunSkillShop", "InvalidSkill", "구매할 스킬 데이터가 유효하지 않습니다.");
        if (!IsValid(Skill) || !Skill->ResolveRoundSkill(Definition, OutError)) return false;
        for (const FSoftObjectPath& OwnedPath : Member->Skills)
        {
            const USkillDefinitionDataAsset* Owned = Cast<USkillDefinitionDataAsset>(OwnedPath.TryLoad());
            FCombatRoundSkill OwnedDefinition;
            if (!IsValid(Owned) || !Owned->ResolveRoundSkill(OwnedDefinition, OutError)) return false;
            if (OwnedDefinition.SkillId == Definition.SkillId)
            {
                OutError = NSLOCTEXT("RunSkillShop", "AlreadyOwned", "이미 습득한 스킬입니다.");
                return false;
            }
        }
    }
    const bool bCoupon = bItemShop && !bItemReroll && !bOrder
        && Selected && Seat && Seat->bCoupon
        && !Command.RecipientId.IsValid() && RunInnTable::FamilyShop(Seat->Chosen, Selected->GetResolvedTag());
    const int32 Discount = bCoupon ? FMath::Min(Price, 2) : 0;
    const RunTownShops::FCost Cost = RunTownShops::GetCost(bItemShop && !bOrder ? ItemShopState.ActiveTownTag : FGameplayTag(), Price - Discount);
    if (!RunTownShops::CanPay(*Member, Cost))
    {
        OutError = FText::FromString(Cost.HP > 0 ? TEXT("체력이 부족합니다. 내고 나서 HP가 1 이상 남아야 합니다.") : TEXT("골드가 부족합니다."));
        return false;
    }
    // Commit the balance and purchase effect together before publishing either change.
    // 잔액과 구매 효과를 함께 저장한 뒤 두 변경을 공개합니다.
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* PurchasedMember = Save->Party.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
    if (!PurchasedMember) return false;
    RunTownShops::Pay(*PurchasedMember, Cost);
    Price = Cost.Gold;
    // Log new stock for rerolls and the stock before a sale for purchases.
    // 리롤은 새 진열을 제시하며 구매는 그 시점에 아직 팔던 상품과 견줍니다.
    const FName ShopId = EncounterProgress.SelectedEncounterId;
    auto* SavedSeat = Save->TargetRun.InnTable.Seats.Find(CharacterId);
    if (bItemShop && Selected && SavedSeat) RunInnTable::Trade(*SavedSeat, Selected->GetResolvedTag(), ShopId, bItemReroll, Discount);
    if (bItemReroll)
    {
        const FRunWeaponSkillRulesState* FrozenWeaponRules = Save->WeaponSkillRules.SchemaVersion == 1 ? &Save->WeaponSkillRules : nullptr;
        if (!Selected || !RunTownFair::SpendGuildReroll(*PurchasedMember, Selected->GetResolvedTag())) PurchasedMember->bFreeTownReroll = false;
        RunTownMiddleEvents::Remember(*Save, *PurchasedMember);
        if (!RunTownEarlyEvents::Reroll(*Save, CharacterId, FrozenWeaponRules, OutError)) return false;
        RunChoiceLog::Add(*Save, ERunChoiceKind::Reroll, ShopId, CharacterId, NAME_None, RunChoiceLog::ItemStock(Save->ItemShopState.Offers), -Price);
    }
    else if (bSkillReroll)
    {
        if (!URunEncounterPoolDataAsset::RollSkillShop(Save->SkillShopState, false, OutError)) return false;
        RunChoiceLog::Add(*Save, ERunChoiceKind::Reroll, ShopId, CharacterId, NAME_None, RunChoiceLog::SkillStock(Save->SkillShopState.Offers), -Price);
    }
    else if (bItemShop)
    {
        FRunItemShopOffer& PurchasedOffer = bExtra ? SavedSeat->ExtraStock[ItemIndex] : bOrder ? Save->ItemShopState.PartyOrders[ItemIndex] : Save->ItemShopState.Offers[ItemIndex];
        const int32 PurchasedIndex = PurchasedMember->Items.Add(RunTownShops::MakePurchase(PurchasedOffer.Item, Cost));
        PurchasedOffer.bSold = true;
        ++Save->ItemShopState.Revision;
        const auto& Stock = bExtra ? Seat->ExtraStock : bOrder ? ItemShopState.PartyOrders : ItemShopState.Offers;
        const FName Context = bOrder ? FName(TEXT("PartyWeaponOrder")) : ShopId;
        RunChoiceLog::Add(*Save, ERunChoiceKind::Purchase, Context, CharacterId, RunChoiceLog::ItemKey(PurchasedOffer.Item), RunChoiceLog::ItemStock(Stock), -Price);
        if (Command.RecipientId.IsValid())
        {
            // Transfer only the copy just bought in this candidate. Publish the payment and delivery in a single write.
            // 이번에 구매한 사본만 전달하고 결제와 전달을 한 번의 저장으로 확정합니다.
            FRunBagItemCommand Gift;
            Gift.CharacterId = CharacterId;
            Gift.ItemInstanceId = PurchasedMember->Items[PurchasedIndex].ItemInstanceId;
            Gift.ItemIndex = PurchasedIndex;
            Gift.RecipientId = Command.RecipientId;
            Gift.ExpectedRevision = PurchasedMember->Equipment.Revision;
            return CommitBagItem(*Save, Gift, OutNotices, OutError);
        }
    }
    else
    {
        if (Save->SkillShopState.Revision > 0) ++Save->SkillShopState.Revision;
        if (bRecovery)
        {
            PurchasedMember->CurrentHP = RecoveredHP;
            RunChoiceLog::Add(*Save, ERunChoiceKind::Service, ShopId, CharacterId, OfferId, {}, -Price);
        }
        else
        {
            PurchasedMember->Skills.Add(Offer->Skill);
            RunChoiceLog::Add(*Save, ERunChoiceKind::Purchase, ShopId, CharacterId, RunChoiceLog::SkillKey(Offer->Skill), RunChoiceLog::SkillStock(SkillShopState.Offers), -Price);
        }
    }
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::CanChangeEquipment(const FRunAccountId& AccountId, FGuid CharacterId, FText& OutError) const
{
    OutError = FText::FromString(TEXT("장비는 마을이나 상점 선택 화면에서 변경할 수 있습니다."));
    const bool bInventoryPhase = Phase == ERunPhase::Shop || Phase == ERunPhase::EncounterChoice;
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun()
        || bManagedResumePending
        || !bInventoryPhase
        || EncounterProgress.bCompleted) return false;
    OutError = NSLOCTEXT("RunEquipment", "OwnerOnly", "본인이 직접 조작하는 생존 캐릭터의 장비만 변경할 수 있습니다.");
    if (!ResolveInventoryActor(AccountId, CharacterId, OutError)) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::ValidateEquipmentChange(const URunSaveGame& Save, FRunPartyMember& Member, bool bLoadMeshes, FText& OutError) const
{
    if (Save.TargetRun.LevelDesign.SchemaVersion == 1)
    {
        const UPartyDefinitionDataAsset* Catalog = GetPartyCatalog();
        FProfessionDefinition Base;
        if (!Catalog || !Catalog->ResolveProfession(Member.ClassId, Base, OutError)) return false;
        Member.CurrentHP = FMath::Min(Member.CurrentHP, RunStateValidation::GetCheckpointHealthLimit(Save, Member, Base));
    }
    TArray<FRunEquipmentVisual> Visuals;
    return RunEquipmentRules::BuildVisuals(Member, Visuals, OutError, bLoadMeshes);
}

bool URunStateSubsystem::ChangeEquipment(const FRunAccountId& AccountId, const FRunEquipmentCommand& Command, FText& OutError)
{
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* Member = Save->Party.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; });
    if (!Member || !RunEquipmentRules::Apply(*Member, Command, OutError)) return false;
    if (!ValidateEquipmentChange(*Save, *Member, true, OutError)) return false;
    // Commit the complete loadout before publishing the new equipment to UI or future combat actors.
    // UI 또는 다음 전투 액터에 공개하기 전에 전체 장착 구성을 먼저 저장합니다.
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::ChangeTacticAlly(const FRunAccountId& AccountId, const FRunTacticAllyCommand& Command, FText& OutError)
{
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    OutError = FText::FromString(TEXT("마을에서 현재 장비를 확인하고 전술 대상을 다시 선택해 주세요."));
    if (!EncounterProgress.IsTownVisit()) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* Member = Save->Party.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; });
    if (!Member
        || Member->Equipment.Revision != Command.ExpectedRevision
        || Member->Equipment.Revision == MAX_int32
        || Member->Equipment.TacticAllyId == Command.AllyId) return false;
    Member->Equipment.TacticAllyId = Command.AllyId;
    if (Command.AllyId.IsValid() && RunItemAiRules::ResolveAllySlot(*Member, Save->Party) == INDEX_NONE)
    {
        OutError = FText::FromString(TEXT("동료 전술이 있는 투구를 쓰고 자신을 제외한 생존 동료를 선택해 주세요."));
        return false;
    }
    ++Member->Equipment.Revision;
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::ChangeSkillPriority(const FRunAccountId& AccountId, const FRunSkillCommand& Command, FText& OutError)
{
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* Member = Save->Party.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; });
    if (!Member || !RunSkillPriority::Apply(*Member, Command, OutError)) return false;
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::ChangeBagItem(const FRunAccountId& AccountId, const FRunBagItemCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError)
{
    const FPersonalScope Personal(*this, Command.CharacterId);
    OutNotices.Reset();
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    return CommitBagItem(*Save, Command, OutNotices, OutError);
}

bool URunStateSubsystem::CommitBagItem(URunSaveGame& Save, const FRunBagItemCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError)
{
    OutError = FText::FromString(TEXT("여관에 맡긴 장비는 옮길 수 없습니다."));
    if (RunInnTable::Locked(Save.TargetRun.InnTable, Command.CharacterId, Command.ItemInstanceId)) return false;
    const TArray<FGuid> Humans = GetHumanLoadoutCharacterIds();
    TArray<FRunBagItemNotice> Pending;
    if (!RunBagItemRules::Apply(Save, Command, Humans, Pending, OutError)) return false;
    if (Command.RecipientId.IsValid() && !Humans.Contains(Command.RecipientId))
    {
        FRunPartyMember* Member = Save.Party.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.RecipientId; });
        if (!Member || !ValidateEquipmentChange(Save, *Member, false, OutError)) return false;
    }
    if (!CommitSaveCandidate(&Save, OutError)) return false;
    OutNotices = MoveTemp(Pending);
    return true;
}

bool URunStateSubsystem::CanSellItem(const FRunAccountId& AccountId, const FRunItemSaleCommand& Command, FText& OutError) const
{
    // The scope restores the shared values before this read-only check returns.
    // 읽기 전용 검사가 끝나기 전에 공용 값을 원래대로 복구합니다.
    const FPersonalScope Personal(const_cast<URunStateSubsystem&>(*this), Command.CharacterId);
    OutError = NSLOCTEXT("RunItemSale", "Unavailable", "현재 아이템을 판매할 수 없습니다.");
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun()
        || bManagedResumePending
        || Phase != ERunPhase::Shop) return false;
    OutError = NSLOCTEXT("RunItemSale", "LivingOwnerOnly", "본인이 직접 조작하는 생존 캐릭터의 보유품만 판매할 수 있습니다.");
    const FRunPartyMember* Member = ResolveInventoryActor(AccountId, Command.CharacterId, OutError);
    if (!Member) return false;
    OutError = FText::FromString(TEXT("여관에 맡긴 장비는 판매할 수 없습니다."));
    if (RunInnTable::Locked(TargetRun.InnTable, Command.CharacterId, Command.ItemInstanceId)) return false;
    return RunItemSaleRules::Validate(*Member, ItemShopState, EncounterProgress, Command, OutError);
}

bool URunStateSubsystem::SellItem(const FRunAccountId& AccountId, const FRunItemSaleCommand& Command, FText& OutError)
{
    const FPersonalScope Personal(*this, Command.CharacterId);
    if (!CanSellItem(AccountId, Command, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* Member = Save->Party.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; });
    const FName SoldKey = Member && Member->Items.IsValidIndex(Command.ItemIndex) ? RunChoiceLog::ItemKey(Member->Items[Command.ItemIndex]) : NAME_None;
    const int32 GoldBeforeSale = Member ? Member->Gold : 0;
    if (!Member || !RunItemSaleRules::Apply(*Member, Save->ItemShopState, Save->EncounterProgress, Command, OutError)) return false;
    RunChoiceLog::Add(*Save, ERunChoiceKind::Sale, Command.EncounterId, Command.CharacterId, SoldKey, {}, Member->Gold - GoldBeforeSale);
    if (FRunGoldRewardClaim* Claim = RunPersonalRules::FindItemClaim(*Save, Command.ItemInstanceId)) Claim->bItemSold = true;
    // Publish inventory, shifted equipment indices and gold only after their single durable write succeeds.
    // 인벤토리·이동한 장비 인덱스·골드를 한 번에 저장한 뒤 성공한 경우에만 공개합니다.
    return CommitSaveCandidate(Save.Get(), OutError);
}
