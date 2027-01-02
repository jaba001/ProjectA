#include "Game/Run/RunStateValidation.h"
#include "Game/Run/RunStateSubsystem.h"
#include "ProjectA.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/RunSaveFormat.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunWeaponOrders.h"
#include "Game/Run/RunMirageShop.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunPvpMatch.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownEncounters.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunEncounterPoolDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Misc/ScopeExit.h"
#include "Unit/UnitDataRules.h"

float RunStateValidation::GetCheckpointHealthLimit(const URunSaveGame& Save, const FRunPartyMember& Member, FProfessionDefinition Base)
{
    UTargetRunDefinitionDataAsset::ApplyGrowth(Save.TargetRun, Save.CompletedNodes.Num(), Base);
    const float BaseMaxHP = Base.MaxHP;
    if (!RunEquipmentRules::ApplyStatBonuses(Member, Base)) return BaseMaxHP;
    return FMath::Max(BaseMaxHP, Base.MaxHP);
}

bool RunStateValidation::IsRunDecided(const URunSaveGame& Save)
{
    const bool bLastResult = Save.Phase == ERunPhase::Result && !Save.Nodes.IsEmpty() && Save.CompletedNodes.Num() >= Save.Nodes.Num();
    return Save.Phase == ERunPhase::Defeat || Save.Phase == ERunPhase::Complete || bLastResult;
}

bool RunStateValidation::IsPendingRatingValid(const URunSaveGame& Save)
{
    const FRunRatingSettlement& Pending = Save.PendingRating;
    if (!Pending.IsPending()) return !Pending.RunId.IsValid() && Pending.Delta == 0;
    return Pending.SchemaVersion == FRunRatingSettlement::CurrentSchemaVersion
        && Pending.RunId.IsValid()
        && Pending.RunId == Save.Identity.RunId
        && Pending.Delta >= -FPlayerRatingRules::MaxRating
        && Pending.Delta <= FPlayerRatingRules::MaxRating
        && Save.Identity.OriginalParticipants.Num() == 1
        && !FRunSaveFormat::IsManaged(Save.Version)
        && IsRunDecided(Save);
}

namespace
{
    TArray<FGuid> ResolveHumanCharacters(const FRunIdentityData& Identity, const TArray<FRunPartyMember>& Members, const FRunControlModes* ManagedModes)
    {
        TArray<FGuid> Recipients;
        const bool bSinglePlayer = !ManagedModes && Identity.HasSingleLocalParticipant();
        for (const FRunPartyMember& Member : Members)
        {
            if (!Member.bCreated
                || !Member.bHasSkillLoadout
                || !Member.CharacterId.IsValid()
                || Member.OwnerAccountId.IsEmpty()
                || (bSinglePlayer
                    && !Member.bPlayerControlled)) continue;
            if (ManagedModes)
            {
                const EPartyControlMode* Mode = ManagedModes->Find(Member.CharacterId);
                if (!Mode || *Mode != EPartyControlMode::Human) continue;
            }
            Recipients.Add(Member.CharacterId);
        }
        return Recipients;
    }

    // A co-op character checks only its own reward; an invalid owner checks the reward the whole party shares.
    // 협동 캐릭터는 본인 보상만 검사하며 소유 캐릭터가 없으면 파티가 공유하는 보상을 검사합니다.
    bool ValidateGoldRewardState(const URunSaveGame* Save, const FRunGoldRewardState& Reward, const FRunControlModes* ManagedModes, FGuid OwnerId = FGuid())
    {
        const bool bItemReward = Reward.HasItemChoices();
        const bool bEmpty = Reward.NodeId.IsNone()
            && Reward.GoldChoices.IsEmpty()
            && Reward.Claims.IsEmpty()
            && Reward.ItemChoices.IsEmpty()
            && Reward.BonusGold == 0;
        TArray<FGuid> Recipients = ResolveHumanCharacters(Save->Identity, Save->Party, ManagedModes);
        if (OwnerId.IsValid())
        {
            const bool bHuman = Recipients.Contains(OwnerId);
            if (Reward.SchemaVersion == 0 && bEmpty && !bHuman) return true;
            Recipients.Reset();
            if (bHuman) Recipients.Add(OwnerId);
            if (Reward.Claims.ContainsByPredicate([OwnerId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId != OwnerId; })) return false;
        }
        if (!bItemReward
            && (!Reward.ItemChoices.IsEmpty()
                || Reward.BonusGold != 0)) return false;
        if (bItemReward
            && (Save->TargetRun.SchemaVersion != 1
                || Save->WeaponSkillAcquisitionVersion != 1)) return false;
        if (Save->TargetRun.SchemaVersion == 1)
        {
            const bool bRewardPhase = Save->Phase == ERunPhase::Result
                || Save->Phase == ERunPhase::EncounterChoice
                || Save->Phase == ERunPhase::Shop
                || Save->Phase == ERunPhase::Map;
            const int32 CombatIndex = Save->CompletedNodes.Num() - 1;
            const bool bWon = bRewardPhase && Save->Result == ECombatResult::Victory;
            const bool bPveReward = bWon
                && Save->CompletedNodes.Num() % 2 != 0
                && !RunPveDifficulty::IsSkipped(Save->TargetRun, Save->CompletedNodes.Num() / 2)
                && !Save->TargetRun.IsLostCombat(CombatIndex);
            FText RewardError;
            const int32 InnTarget = RunCombatRewards::InnTarget(Save->TargetRun, OwnerId, CombatIndex);
            if (Reward.IsPlunder())
            {
                const FPartySnapshot* Opponent = Save->TargetRun.FindPvpOpponent(CombatIndex);
                if (!bWon
                    || !Opponent
                    || !RunCombatRewards::AllowsPlunder(Save->TargetRun, CombatIndex)
                    || !RunCombatRewards::ValidatePlunder(Reward, Save->ItemShopState, Save->WeaponSkillRules, *Opponent, RewardError, InnTarget)) return false;
            }
            else if (!bPveReward) return Reward.SchemaVersion == 0 && bEmpty;
            else
            {
                TArray<FRunMonsterDefinition> Roster;
                TArray<int32> GoldChoices;
                if (!RunPveDifficulty::Resolve(Save->TargetRun, CombatIndex, Roster, GoldChoices, RewardError)) return false;
                if (Reward.IsLoot())
                {
                    const RunCombatRewards::FLootEncounter Encounter{Roster, RunPveDifficulty::GetSelectedTag(Save->TargetRun, CombatIndex), InnTarget != INDEX_NONE};
                    if (!RunCombatRewards::ValidateLoot(Reward, Save->ItemShopState, Save->WeaponSkillRules, GoldChoices, Encounter, RewardError)) return false;
                }
                else if (bItemReward)
                {
                    if (!RunCombatRewards::Validate(Reward, Save->ItemShopState, Save->WeaponSkillRules, GoldChoices, RewardError)) return false;
                }
                else if (Reward.SchemaVersion != 1 || Reward.GoldChoices != GoldChoices) return false;
            }
        }
        if (Reward.SchemaVersion == 0) return bEmpty;
        if (Reward.SchemaVersion != 1 && !bItemReward) return false;
        const bool bPostVictory = Save->Phase == ERunPhase::Result
            || Save->Phase == ERunPhase::EncounterChoice
            || Save->Phase == ERunPhase::Shop
            || Save->Phase == ERunPhase::Complete;
        if (bEmpty) return !bPostVictory;
        const int32 ChoiceCount = Reward.GetChoiceCount();
        const int32 LootCount = ChoiceCount - (Reward.IsPortrait() ? 1 : 0);
        if (Reward.IsPortrait() && !Reward.Claims.IsEmpty())
        {
            if (!Reward.CanPick(Reward.Claims[0].ChoiceIndex)) return false;
            if (Reward.Claims.Num() == 2 && Reward.Claims[1].ChoiceIndex != 2) return false;
        }
        if (Save->Result != ECombatResult::Victory
            || Save->CompletedNodes.IsEmpty()
            || Reward.NodeId != Save->CompletedNodes.Last()
            || Reward.NodeId != Save->CurrentNode
            || !Reward.HasValidChoiceCount()
            || (Reward.IsLoot() ? !Reward.Claims.IsEmpty() && Reward.Claims.Num() != LootCount : Reward.Claims.Num() > Save->Party.Num())
            || (!bPostVictory
                && Save->Phase != ERunPhase::Map)) return false;
        for (int32 Amount : Reward.GoldChoices)
        {
            if (Amount <= 0) return false;
        }
        TSet<FGuid> Claimed;
        TSet<int32> LootClaims;
        const bool bSinglePlayer = !ManagedModes && Save->Identity.HasSingleLocalParticipant();
        for (const FRunGoldRewardClaim& Claim : Reward.Claims)
        {
            const FRunPartyMember* Member = Save->Party.FindByPredicate([&Claim](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.CharacterId == Claim.CharacterId; });
            if (!Member
                || !Member->bHasSkillLoadout
                || !Claim.CharacterId.IsValid()
                || Member->OwnerAccountId.IsEmpty()
                || (bSinglePlayer
                    && !Member->bPlayerControlled)
                || (Reward.IsLoot() ? LootClaims.Contains(Claim.ChoiceIndex) || Claim.CharacterId != Reward.Claims[0].CharacterId : Claimed.Contains(Claim.CharacterId))
                || Claim.ChoiceIndex < 0
                || Claim.ChoiceIndex >= ChoiceCount) return false;
            if ((Claim.IsRemoved() || Claim.TransferredTo.IsValid())
                && (!bItemReward || Save->Phase == ERunPhase::Result)) return false;
            if (Claim.bItemSold && Claim.bItemDiscarded) return false;
            if (Claim.TransferredTo.IsValid())
            {
                const bool bOwnerExists = Save->Party.ContainsByPredicate([&Claim](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.CharacterId == Claim.TransferredTo; });
                if (Claim.TransferredTo == Claim.CharacterId || !bOwnerExists) return false;
            }
            Claimed.Add(Claim.CharacterId);
            LootClaims.Add(Claim.ChoiceIndex);
        }
        if (bItemReward)
        {
            // Only the latest holder may own a claimed copy. Removed and unselected items must be absent.
            // 수령한 사본은 마지막 보유자만 가질 수 있으며 제거되거나 미선택인 사본은 남을 수 없습니다.
            for (int32 Index = 0; Index < Reward.ItemChoices.Num(); ++Index)
            {
                const FRunItemDefinition& Choice = Reward.ItemChoices[Index];
                const FRunGoldRewardClaim* Claim = Reward.Claims.FindByPredicate([Index](const FRunGoldRewardClaim& Entry) { return Entry.ChoiceIndex == Index; });
                int32 OwnedCount = 0;
                for (const FRunPartyMember& Member : Save->Party)
                {
                    for (const FRunItemDefinition& Item : Member.Items)
                    {
                        if (Item.ItemInstanceId != Choice.ItemInstanceId) continue;
                        FRunItemDefinition ClaimedCopy = Item;
                        ClaimedCopy.Inscription = {};
                        ClaimedCopy.Upgrade = {};
                        ClaimedCopy.LakeMetal = {};
                        ClaimedCopy.Woven = {};
                        if (!Claim
                            || Claim->IsRemoved()
                            || Claim->GetHolderId() != Member.CharacterId
                            || !RunItemShopCatalog::IsSameDefinition(Choice, ClaimedCopy)) return false;
                        ++OwnedCount;
                    }
                }
                if (OwnedCount != (Claim && !Claim->IsRemoved() ? 1 : 0)) return false;
            }
        }
        if (Save->Phase != ERunPhase::Result)
        {
            for (const FGuid& CharacterId : Recipients)
            {
                if (!Claimed.Contains(CharacterId)) return false;
            }
        }
        return true;
    }

    // Item-shop stock, catalog and displayed-offer checks of a saved Run.
    // 저장된 Run의 아이템 상점 진열·카탈로그·표시 상품을 검사합니다.
    bool ValidateSaveItemShop(const URunSaveGame* Save, const FRunRouteDefinition& Route, RunItemShopCatalog::FCatalogIndex& OutIndex, FText& OutError)
    {
        FText ShopError;
        TArray<FGameplayTagContainer> EligibleTags;
        if (!RunItemShopCatalog::Validate(Save->ItemShopState, ShopError, &Save->WeaponSkillRules, &EligibleTags, &OutIndex)
            || !RunWeaponOrders::Validate(Save->ItemShopState, Save->WeaponSkillRules, OutIndex, Save->CompletedNodes.Num(), ShopError)
            || !RunMirageShop::Validate(*Save, OutIndex, ShopError)
            || !RunCombatRewards::ValidateDropRules(Save->ItemShopState, ShopError))
        {
            OutError = ShopError;
            return false;
        }
        const bool bItemShopSelected = Save->EncounterProgress.IsItemShop();
        const FRunItemShopState& Items = Save->ItemShopState;
        if (!Items.TownRarities.IsEmpty())
        {
            const FRunEncounterProgress& Progress = Save->EncounterProgress;
            const FGameplayTag VisitTag = RunTownLayout::GetVisitTag(RunTownServices::VisitNumber(Progress.AfterCompletedNodeCount));
            const FRunItemRarityProbabilityState* Probabilities = RunItemRarityProbabilities::FindStockProbabilities(Items, VisitTag, Progress.TownTag);
            if (!Progress.IsTownVisit() || !Probabilities) return false;
            if (bItemShopSelected && Items.ActiveVisitTag != VisitTag) return false;
            for (const FRunTownShopStock& Stock : Progress.TownStocks)
            {
                for (const FRunItemShopOffer& Offer : Stock.Offers)
                {
                    if (!RunItemRarityProbabilities::AllowsRarity(*Probabilities, Offer.Item.CatalogRarityTag)) return false;
                }
            }
        }
        if (Save->ItemShopState.SelectionVersion != Save->TargetRun.EncounterSelectionVersion) return false;
        if (Save->ItemShopState.SelectionVersion == 1)
        {
            if (Save->WeaponSkillAcquisitionVersion != 1 || Save->ItemShopState.RarityProbabilities.SchemaVersion != 1) return false;
            // Resolve the frozen catalog once for all selectable shops in this save.
            // 저장 검증 한 번에 선택 가능한 모든 상점이 같은 고정 카탈로그 판정 결과를 공유합니다.
            for (const FRunEncounterOffer& Shop : Save->TargetRun.EncounterPool)
            {
                if (!Shop.IsItemShop()
                    || Shop.GroupWeight <= 0.0f
                    || Shop.VariantWeight <= 0.0f) continue;
                FGameplayTagContainer ShopTags(Shop.GetResolvedTag());
                ShopTags.AddTag(Shop.SelectionGroupTag);
                if (!Save->TargetRun.EncounterQuery.IsEmpty() && !Save->TargetRun.EncounterQuery.Matches(ShopTags)) continue;
                const int32 Minimum = Shop.ItemStockPolicyVersion == 1 ? 1 : RunItemShopCatalog::OfferCount;
                int32 Matched = 0;
                for (const FGameplayTagContainer& Tags : EligibleTags)
                {
                    if (!Shop.ItemQuery.IsEmpty() && !Shop.ItemQuery.Matches(Tags)) continue;
                    if (++Matched == Minimum) break;
                }
                if (Matched < Minimum)
                {
                    OutError = FText::Format(FText::FromString(TEXT("{0}의 조건에 맞는 상품이 부족합니다. 인카운터 태그와 등급 확률을 확인하세요.")), Shop.DisplayName);
                    return false;
                }
            }
            if (Save->ItemShopState.Revision > 0)
            {
                const FName ActiveId = Save->ItemShopState.ActiveEncounterId;
                const FRunEncounterOffer* ActiveShop = Save->TargetRun.EncounterPool.FindByPredicate([ActiveId](const FRunEncounterOffer& Shop) { return Shop.EncounterId == ActiveId; });
                if (!ActiveShop
                    || !ActiveShop->IsItemShop()
                    || ActiveShop->ItemStockPolicyVersion != Save->ItemShopState.ActiveStockPolicyVersion
                    || !FGameplayTagQuery::StaticStruct()->CompareScriptStruct(&ActiveShop->ItemQuery, &Save->ItemShopState.ActiveItemQuery, 0)) return false;
                if (bItemShopSelected && Save->EncounterProgress.SelectedEncounterId != Save->ItemShopState.ActiveEncounterId) return false;
                if (bItemShopSelected
                    && Save->ItemShopState.ActiveTownTag.IsValid()
                    && Save->EncounterProgress.TownTag != Save->ItemShopState.ActiveTownTag) return false;
            }
        }
        if (Save->ItemShopState.SchemaVersion == 1
            && ((Save->EncounterProgress.SchemaVersion < 1
                    || Save->EncounterProgress.SchemaVersion > FRunEncounterProgress::TownSchemaVersion)
                || (bItemShopSelected
                    && Save->ItemShopState.Revision <= 0)
                || (!Route.bRepeatEncounters
                    && (Save->ItemShopState.Revision > 0) != bItemShopSelected))) return false;
        // Current stock already enforces uniqueness. Legacy rolls may repeat outside save validation.
        // 현행 진열은 중복 확인을 마쳤습니다. 이전 추첨 방식은 저장할 때만 중복을 제한합니다.
        if (Save->ItemShopState.SelectionVersion == 1) return true;
        TSet<RunItemShopCatalog::FCatalogItemKey> DisplayedItems;
        for (const FRunItemShopOffer& Offer : Save->ItemShopState.Offers)
        {
            bool bDuplicate = false;
            DisplayedItems.Add(RunItemShopCatalog::GetCatalogItemKey(Offer.Item), &bDuplicate);
            if (bDuplicate) return false;
        }
        return true;
    }

    // Per-member party checks count created and living members for the phase check.
    // 파티원별 검사를 수행하고 단계 검사에 쓸 생성·생존 인원을 셉니다.
    bool ValidateSaveParty(const URunSaveGame* Save, const UPartyDefinitionDataAsset& Catalog, const RunItemShopCatalog::FCatalogIndex& ItemIndex,
        int32& OutCreated, int32& OutLiving, FText& OutError)
    {
        const FRunWeaponSkillRulesState* FrozenWeaponRules = Save->WeaponSkillRules.SchemaVersion == 1 ? &Save->WeaponSkillRules : nullptr;
        if (Save->Party.ContainsByPredicate([](const FRunPartyMember& Member) { return Member.bFreeTownReroll; }))
        {
            // Both sides of the town quest refer to the same previous PvP.
            // 같은 마을의 퀘스트 전후에는 직전 PvP가 같습니다.
            const int32 PreviousPvp = Save->CompletedNodes.Num() / 2 * 2 - 1;
            if (!FrozenWeaponRules
                || !Save->TargetRun.IsTownRun()
                || !RunCombatRewards::GrantsFreeReroll(Save->TargetRun, PreviousPvp, Save->ItemShopState)) return false;
        }
        bool OccupiedSlots[4] = {};
        TSet<FGuid> OwnedItemIds;
        for (const FRunPartyMember& Member : Save->Party)
        {
            if (Member.SlotIndex < 0
                || Member.SlotIndex >= static_cast<int32>(UE_ARRAY_COUNT(OccupiedSlots))
                || OccupiedSlots[Member.SlotIndex]
                || !Member.SkillPriority.IsValid()
                || !FMath::IsFinite(Member.CurrentHP)
                || Member.CurrentHP < -1.0f
                || Member.Gold < 0)
            {
                return false;
            }
            OccupiedSlots[Member.SlotIndex] = true;
            // Keep a dead ally's identity for revival, but reject self references and foreign characters.
            // 사망한 동료는 부활에 대비해 유지하고 자기 자신과 파티 밖 캐릭터는 거절합니다.
            const FGuid AllyId = Member.Equipment.TacticAllyId;
            if (AllyId.IsValid()
                && (!Member.bCreated
                    || AllyId == Member.CharacterId
                    || !Save->Party.ContainsByPredicate([AllyId](const FRunPartyMember& Other) { return Other.bCreated && Other.CharacterId == AllyId; }))) return false;
            // HP is paid only in towns, and every saved combat boundary has cleared the healing limit it leaves.
            // HP는 마을에서만 내며 전투 중이거나 전투가 끝난 저장에는 그로 인한 회복 상한이 남지 않습니다.
            if (Member.PaidHP < 0 || Member.PaidHP > UnitDataRules::MaxStatValue) return false;
            if (Member.PaidHP > 0
                && (!Member.bCreated
                    || !Save->TargetRun.IsTownRun()
                    || Save->Phase == ERunPhase::Combat
                    || Save->Phase == ERunPhase::Result
                    || Save->Phase == ERunPhase::Defeat)) return false;
            if (!Member.bCreated
                && (!Member.Appearance.IsEmpty() || Member.bFreeTownReroll)) return false;
            if ((!Member.bCreated
                    || !Member.bHasSkillLoadout)
                && (Member.Gold != 0
                    || !Member.Skills.IsEmpty()
                    || !Member.Items.IsEmpty())) return false;
            if (Save->ItemShopState.SchemaVersion == 0 && !Member.Items.IsEmpty()) return false;
            FText MemberError;
            FProfessionDefinition Definition;
            if (Member.bCreated && !Catalog.ResolveProfession(Member.ClassId, Definition, MemberError))
            {
                OutError = FText::Format(FText::FromString(TEXT("저장된 직업 '{0}'을 현재 직업 설정으로 불러올 수 없습니다. 저장 원본을 유지합니다. {1}")), FText::FromName(Member.ClassId), MemberError);
                return false;
            }
            if (!RunEquipmentRules::Validate(Member, MemberError) || !RunEquipmentRules::ValidateStartingOutfit(Member, MemberError))
            {
                if (!MemberError.IsEmpty()) OutError = MemberError;
                return false;
            }
            for (const FRunItemDefinition& Item : Member.Items)
            {
                const bool bStarter = RunEquipmentRules::IsStartingOutfit(Item);
                if (!bStarter)
                {
                    const int32 Index = ItemIndex.Find(Item);
                    if (!Save->ItemShopState.Catalog.IsValidIndex(Index)) return false;
                    const FRunItemDefinition& CatalogItem = Save->ItemShopState.Catalog[Index];
                    // Reconcile inscriptions against their town receipts separately from the frozen catalog.
                    // 각인은 고정된 원본과 별도로 마을의 이용 내역과 대조합니다.
                    TOptional<FRunItemDefinition> Clean;
                    if (Item.AmmoSpent != 0)
                    {
                        const int32 Capacity = RunEquipmentRules::GetQuiverCapacity(Item);
                        if (!Save->TargetRun.IsTownRun()
                            || Capacity >= CombatRoundRules::MaximumAmmo
                            || !FMath::IsWithinInclusive(Item.AmmoSpent, 1, Capacity)) return false;
                        Clean.Emplace(Item).AmmoSpent = 0;
                    }
                    if (Item.bSaleLocked)
                    {
                        if (!Save->TargetRun.IsTownRun()) return false;
                        if (!Clean.IsSet()) Clean.Emplace(Item);
                        Clean->bSaleLocked = false;
                    }
                    if (Item.Upgrade.IsValid())
                    {
                        if (!Save->TargetRun.IsTownRun()) return false;
                        if (!Clean.IsSet()) Clean.Emplace(Item);
                        Clean->Upgrade = {};
                    }
                    if (Item.Inscription.IsValid())
                    {
                        if (!Save->TargetRun.IsTownRun()) return false;
                        if (!Clean.IsSet()) Clean.Emplace(Item);
                        Clean->Inscription = {};
                    }
                    if (Item.LakeMetal.IsValid() || Item.Woven.IsValid())
                    {
                        if (!Save->TargetRun.IsTownRun()) return false;
                        if (!Clean.IsSet()) Clean.Emplace(Item);
                        Clean->LakeMetal = {};
                        Clean->Woven = {};
                    }
                    if (Item.FutureWinsNeeded != INDEX_NONE)
                    {
                        if (!Save->TargetRun.IsTownRun() || !FMath::IsWithinInclusive(Item.FutureWinsNeeded, 0, 3)) return false;
                        if (!Clean.IsSet()) Clean.Emplace(Item);
                        Clean->FutureWinsNeeded = INDEX_NONE;
                    }
                    const FRunItemDefinition& Original = Clean.IsSet() ? Clean.GetValue() : Item;
                    if (!RunItemShopCatalog::IsSameBaseDefinition(CatalogItem, Original)) return false;
                    if (FrozenWeaponRules)
                    {
                        if (!RunWeaponSkillRules::ValidateGeneratedCopy(Item, *FrozenWeaponRules, OutError)) return false;
                    }
                    else if (!RunItemShopCatalog::IsSameDefinition(CatalogItem, Original)) return false;
                }
                if (bStarter || FrozenWeaponRules)
                {
                    bool bDuplicate = false;
                    OwnedItemIds.Add(Item.ItemInstanceId, &bDuplicate);
                    if (bDuplicate) return false;
                }
            }
            if (Save->WeaponSkillAcquisitionVersion == 1 && Member.bCreated)
            {
                TArray<FSoftObjectPath> ExpectedSkills;
                if (Member.InnateSkills.IsEmpty()
                    || !RunEquipmentRules::BuildEquippedSkills(Member, ExpectedSkills, OutError)
                    || ExpectedSkills != Member.Skills) return false;
            }
            else if (!Member.InnateSkills.IsEmpty()) return false;
            if (Member.bCreated)
            {
                const bool bInitialHP = Member.CurrentHP == -1.0f
                    && Save->Phase == ERunPhase::Map
                    && Save->CompletedNodes.IsEmpty();
                if (Member.CharacterName.ToString().TrimStartAndEnd().IsEmpty()
                    || (Member.CurrentHP < 0.0f
                        && !bInitialHP))
                {
                    return false;
                }
                if (Save->TargetRun.LevelDesign.SchemaVersion == 1)
                {
                    const float MaxHP = RunStateValidation::GetCheckpointHealthLimit(*Save, Member, Definition);
                    if (!UnitDataRules::IsValidHealth(MaxHP, Member.CurrentHP)) return false;
                }
                if (!Definition.ValidateAppearance(Member.Appearance, MemberError))
                {
                    if (!MemberError.IsEmpty()) OutError = MemberError;
                    return false;
                }
                TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
                FText SkillsError;
                if (!Definition.ResolveMemberSkills(Member, Skills, SkillsError))
                {
                    OutError = SkillsError;
                    return false;
                }
                if (Save->SkillShopState.SchemaVersion == 1 && !Member.bHasSkillLoadout) return false;
                ++OutCreated;
                OutLiving += Member.CurrentHP != 0.0f ? 1 : 0;
            }
        }
        return true;
    }

    // Combat-checkpoint checks: frozen enemy roster and player HP/MP/consumables/skills/control mode.
    // 전투 체크포인트 검사: 고정 적 편성과 아군 HP/MP/소모품/스킬/조작 방식을 대조합니다.
    bool ValidateSaveCombat(const URunSaveGame* Save, const FRunSaveFormat& Format, const FRunControlModes& Modes, FText& OutError)
    {
        const bool bManaged = Format.bManaged;
        const FCombatCheckpointData& Checkpoint = Save->CombatCheckpoint;
        if (Save->TargetRun.SchemaVersion == 1)
        {
            const bool bSnapshot = Save->CompletedNodes.Num() % 2 != 0;
            if (Checkpoint.bHasOpponentSnapshot != bSnapshot) return false;
            if (!bSnapshot
                && Save->TargetRun.LevelDesign.QuestVersion >= 2
                && !Checkpoint.bWorldPveEnemies) return false;
            if (bSnapshot)
            {
                // The checkpoint must fight exactly the opponent this Run recorded for the battle.
                // 체크포인트는 이 Run이 해당 전투의 상대로 기록한 Snapshot과 정확히 같은 상대와 싸워야 합니다.
                const FPartySnapshot* Opponent = Save->TargetRun.FindPvpOpponent(Save->CompletedNodes.Num());
                if (!Opponent || Checkpoint.OpponentCatalog != Save->TargetRun.OpponentCatalog) return false;
                if (!FPartySnapshot::StaticStruct()->CompareScriptStruct(&Checkpoint.OpponentSnapshot, Opponent, 0)) return false;
                // Snapshot opponents take armor only from their equipment.
                // Snapshot 상대의 방어도는 장비에서만 나옵니다.
                if (Checkpoint.Units.ContainsByPredicate([](const FCombatCheckpointUnit& Unit) { return Unit.NaturalArmor != 0.f; })) return false;
            }
            if (!bSnapshot && Save->TargetRun.LevelDesign.SchemaVersion == 1)
            {
                // Match immutable enemy values to the frozen roster while preserving live combat costs and damage.
                // 전투 중 비용과 피해를 유지하며 적의 불변 값을 고정 편성과 대조합니다.
                TArray<FRunMonsterDefinition> Roster;
                TArray<int32> GoldChoices;
                if (!RunPveDifficulty::Resolve(Save->TargetRun, Save->CompletedNodes.Num(), Roster, GoldChoices, OutError)) return false;
                int32 EnemyIndex = 0;
                for (const FCombatCheckpointUnit& Unit : Checkpoint.Units)
                {
                    if (Unit.Team != ETeam::Enemy) continue;
                    if (!Roster.IsValidIndex(EnemyIndex)) return false;
                    const FRunMonsterDefinition& Monster = Roster[EnemyIndex++];
                    if (Unit.UnitClass != Monster.UnitClass
                        || Unit.MaxHP != Monster.MaxHP
                        || Unit.MaxMP != Monster.MaxMP
                        || Unit.Speed != Monster.Speed
                        || Unit.Strength != Monster.Strength
                        || Unit.Intelligence != Monster.Intelligence
                        || Unit.NaturalArmor != Monster.Armor
                        || Unit.Skills != Monster.SkillPaths()) return false;
                }
                if (EnemyIndex != Roster.Num()) return false;
            }
        }
        if ((Format.bRequiresCurrentCheckpoint
                && Checkpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion)
            || (Format.bRejectsCurrentCheckpoint
                && Checkpoint.SchemaVersion == UCombatCheckpointLibrary::CurrentSchemaVersion)) return false;
        if (!FRunIdentityData::StaticStruct()->CompareScriptStruct(&Save->Identity, &Checkpoint.Identity, 0)
            || Checkpoint.NodeId != Save->CurrentNode
            || Checkpoint.EncounterId != Save->CurrentEncounter)
        {
            return false;
        }
        FText CheckpointError;
        const FGuid Duelist = RunNoonDuel::Participant(Save->TargetRun, Save->CompletedNodes.Num());
        if (!UCombatCheckpointLibrary::Validate(Checkpoint, Save->Party, CheckpointError, &Save->WeaponSkillRules, nullptr, Duelist))
        {
            if (!CheckpointError.IsEmpty()) OutError = CheckpointError;
            return false;
        }
        for (const FCombatCheckpointUnit& Unit : Checkpoint.Units)
        {
            if (Unit.Team == ETeam::Player)
            {
                const FRunPartyMember* Member = Save->Party.FindByPredicate([&Unit](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Unit.PartySlot; });
                if (!Member || Member->CurrentHP != Unit.HP)
                {
                    OutError = FText::FromString(TEXT("전투 체크포인트와 파티의 체력이 일치하지 않습니다."));
                    return false;
                }
                // Checkpoints saved before MP (MaxMP 0) skip this check because their members did not carry MP.
                // MP 도입 이전 체크포인트(최대 MP 0)는 파티원이 MP를 저장하지 않았으므로 검사하지 않습니다.
                if (Member->CurrentMP >= 0.0f
                    && Unit.MaxMP > 0
                    && Member->CurrentMP != static_cast<float>(Unit.MP))
                {
                    OutError = FText::FromString(TEXT("전투 체크포인트와 파티의 MP가 일치하지 않습니다."));
                    return false;
                }
                if (Member->Consumables.Num() != Unit.Consumables.Num()) return false;
                for (int32 Index = 0; Index < Member->Consumables.Num(); ++Index)
                {
                    if (!FRunConsumableStack::StaticStruct()->CompareScriptStruct(&Member->Consumables[Index], &Unit.Consumables[Index], 0)) return false;
                }
                if (Member->bHasSkillLoadout && Member->Skills != Unit.Skills)
                {
                    OutError = FText::FromString(TEXT("전투 체크포인트와 캐릭터의 습득 스킬이 일치하지 않습니다."));
                    return false;
                }
                if (!bManaged && Modes.IsEmpty()) continue;
                const EPartyControlMode* ExpectedMode = Modes.Find(Unit.CharacterId);
                if (!ExpectedMode || Unit.PartyControlMode != *ExpectedMode)
                {
                    OutError = FText::FromString(TEXT("저장된 전투 조작 방식이 현재 협동 참가 상태와 일치하지 않습니다."));
                    return false;
                }
            }
        }
        return true;
    }
}

TArray<FGuid> URunStateSubsystem::GetHumanLoadoutCharacterIds() const
{
    FRunControlModes Modes;
    FText Error;
    if (HasParticipationRoster() && !URunParticipationLibrary::ResolveControlModes(Participation, RunIdentity, PartyMembers, Modes, Error)) return {};
    return ResolveHumanCharacters(RunIdentity, PartyMembers, HasParticipationRoster() ? &Modes : nullptr);
}

bool URunStateSubsystem::ValidateSave(const URunSaveGame* Save, FText& OutError) const
{
    const FText DefaultError = FText::FromString(TEXT("저장 파일이 손상되었거나 현재 버전·직업 설정과 호환되지 않습니다."));
    bool bValid = false;
    // Successful nested validators may clear their output before a later structural check rejects the save.
    // 하위 검증이 성공하며 오류를 비운 뒤 구조 검사에서 저장을 거절해도 실패 이유를 유지합니다.
    ON_SCOPE_EXIT
    {
        if (!bValid && OutError.IsEmpty()) OutError = DefaultError;
        if (!bValid) UE_LOG(LogProjectA, Warning, TEXT("[RunState] Run save validation rejected: %s"), *OutError.ToString());
    };
    OutError = DefaultError;
    FRunSaveFormat Format;
    if (!Save
        || !FRunSaveFormat::Resolve(Save->Version, Format)
        || Save->Party.IsEmpty()
        || Save->Party.Num() > 4)
    {
        return false;
    }
    if (!FMath::IsFinite(Save->TownSecondsLeft)) return false;
    if (!RunStateValidation::IsPendingRatingValid(*Save)) return false;
    // Target Runs without towns relied on the removed encounter maze and can no longer be played.
    // 마을이 없는 목표 Run은 삭제된 인카운터 미궁을 사용했으므로 더 이상 플레이할 수 없습니다.
    if (Save->TargetRun.SchemaVersion == 1 && !Save->TargetRun.IsTownRun())
    {
        OutError = FText::FromString(TEXT("인카운터 미궁을 사용하던 이전 버전의 Run 저장은 더 이상 이어갈 수 없습니다. 새 게임을 시작해 주세요."));
        return false;
    }
    const FRunRouteDefinition* SavedRoute = RunProgressRules::GetRouteForNodes(Save->Nodes);
    if (!SavedRoute) return false;
    const FRunRouteDefinition& Route = *SavedRoute;
    const FRunProgressView Progress{Save->Nodes, Save->CompletedNodes, Save->CurrentNode, Save->CurrentEncounter, Save->Phase, Save->Result};
    if (!RunProgressRules::ValidateNodes(Route, Progress) || !RunProgressRules::ValidateEncounterProgress(Route, Progress, Save->EncounterProgress)) return false;
    if (!UTargetRunDefinitionDataAsset::Validate(Save->TargetRun, Progress, Save->EncounterProgress, OutError)) return false;
    if (!RunTownLayout::ValidateDestinations(*Save))
    {
        OutError = FText::FromString(TEXT("저장된 마을 후보 또는 투표 정보가 올바르지 않습니다."));
        return false;
    }
    if (!RunTownServices::Validate(*Save, OutError) || !RunTownEncounters::Validate(*Save, OutError)
        || !RunGladiators::Validate(*Save, OutError)) return false;
    if (Save->WeaponSkillAcquisitionVersion < 0
        || Save->WeaponSkillAcquisitionVersion > 1
        || (Save->WeaponSkillAcquisitionVersion == 1
            && Save->TargetRun.SchemaVersion != 1)) return false;
    if (Save->WeaponSkillRules.SchemaVersion != Save->WeaponSkillAcquisitionVersion) return false;
    RunItemShopCatalog::FCatalogIndex ItemIndex;
    if (!ValidateSaveItemShop(Save, Route, ItemIndex, OutError)) return false;
    if (Save->WeaponSkillAcquisitionVersion == 1
        && (Save->SkillShopState.SchemaVersion != 0
            || Save->TargetRun.EncounterPool.ContainsByPredicate([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag().MatchesTag(FRunEncounterOffer::GetSkillShopTag()); }))) return false;
    if (!ValidateRecoverySave(Save, OutError)) return false;
    const bool bPersonal = RunPersonalRules::Uses(Save->Identity, Save->TargetRun);
    if (!RunPersonalRules::Validate(*Save, OutError)) return false;
    if (Save->EncounterProgress.SchemaVersion != 0 && Save->Identity.Origin == ERunIdentityOrigin::LegacyOffline) return false;
    // Reuse the same ownership checks for rewards and combat while retaining the order of validation errors.
    // 보상과 전투에서 소유권 검사 결과를 공유하고 기존 오류 표시 순서를 유지합니다.
    const bool bManaged = Format.bManaged;
    const bool bTownRoster = bPersonal
        && Save->Identity.Origin != ERunIdentityOrigin::LegacyOffline
        && !Save->Participation.HumanParticipants.IsEmpty();
    const bool bHasRoster = bManaged || bTownRoster;
    FRunControlModes Modes;
    FText ParticipationError;
    const bool bParticipationValid = !bHasRoster || URunParticipationLibrary::ResolveControlModes(Save->Participation, Save->Identity, Save->Party, Modes, ParticipationError);
    const FRunControlModes* Roster = bHasRoster ? &Modes : nullptr;
    bool bRewardValid = bPersonal ? Save->GoldRewardState.SchemaVersion == 0 && Save->GoldRewardState.Claims.IsEmpty() : ValidateGoldRewardState(Save, Save->GoldRewardState, Roster);
    for (const FRunPersonalState& State : Save->PersonalStates) bRewardValid = bRewardValid && ValidateGoldRewardState(Save, State.Reward, Roster, State.CharacterId);
    if (!bRewardValid)
    {
        OutError = FText::FromString(TEXT("저장된 전투 보상 또는 수령 기록이 현재 진행·캐릭터 정보와 일치하지 않습니다."));
        return false;
    }
    FText ShopError;
    if (!URunEncounterPoolDataAsset::ValidateSkillShop(Save->SkillShopState, ShopError))
    {
        OutError = ShopError;
        return false;
    }
    // Legacy saves remain offline; missing or damaged ownership must never downgrade a new save.
    // 기존 저장은 오프라인으로 유지하며 새 저장의 누락·손상된 소유권을 구버전으로 우회하지 않습니다.
    if (Format.bLegacyOffline != (Save->Identity.Origin == ERunIdentityOrigin::LegacyOffline))
    {
        return false;
    }
    const FRunParticipationData EmptyParticipation;
    if (bHasRoster)
    {
        if ((bManaged && Save->Identity.Origin != ERunIdentityOrigin::LocalDevelopment)
            || Save->Identity.SchemaVersion != URunIdentityLibrary::CurrentSchemaVersion
            || Save->Identity.OriginalParticipants.Num() < 2) return false;
        if (!bParticipationValid)
        {
            OutError = ParticipationError;
            return false;
        }
    }
    else if (!FRunParticipationData::StaticStruct()->CompareScriptStruct(&Save->Participation, &EmptyParticipation, 0))
    {
        return false;
    }
    const FCombatCheckpointData EmptyCheckpoint;
    if (!Format.bRequiresCombat
        && !(bManaged
            && Save->Phase == ERunPhase::Combat)
        && !FCombatCheckpointData::StaticStruct()->CompareScriptStruct(&Save->CombatCheckpoint, &EmptyCheckpoint, 0))
    {
        return false;
    }
    FText IdentityError;
    // Managed controls already validate the identity and every original owner.
    // 협동 조작 방식을 확정할 때 이미 신원과 모든 원래 소유자를 검증합니다.
    if (!bManaged && !URunIdentityLibrary::ValidateIdentity(Save->Identity, Save->Party, IdentityError))
    {
        OutError = IdentityError;
        return false;
    }
    if (!bManaged && Save->Identity.HasSingleLocalParticipant())
    {
        int32 PlayerSlot = INDEX_NONE;
        FText SelectionError;
        if (!URunParticipationLibrary::ResolveStandalonePlayerSlot(Save->Party, PlayerSlot, SelectionError))
        {
            OutError = SelectionError;
            return false;
        }
    }
    UPartyDefinitionDataAsset* Catalog = Cast<UPartyDefinitionDataAsset>(Save->Catalog.TryLoad());
    if (!Catalog)
    {
        OutError = FText::FromString(TEXT("저장에 필요한 파티 직업 설정이 없거나 불러올 수 없습니다."));
        return false;
    }
    int32 Created = 0;
    int32 Living = 0;
    if (!ValidateSaveParty(Save, *Catalog, ItemIndex, Created, Living, OutError)) return false;
    if (Save->TargetRun.SchemaVersion == 1 && !RunPvpMatch::Validate(Save->TargetRun, Progress, Save->Party, OutError)) return false;
    if (Save->TargetRun.LevelDesign.SchemaVersion == 1 && Save->TargetRun.LevelDesign.PartySize != Created) return false;
    const bool bCombat = Save->Phase == ERunPhase::Combat;
    if (!RunProgressRules::ValidatePhase(Progress, Created > 0, Living > 0)
        || (bCombat
            && !Format.bSupportsCombat)
        || (Format.bRequiresCombat
            && !bCombat))
    {
        return false;
    }
    if (bCombat && !ValidateSaveCombat(Save, Format, Modes, OutError)) return false;
    bValid = true;
    OutError = FText::GetEmpty();
    return true;
}
