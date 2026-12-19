#include "Game/Run/RunStateSubsystem.h"
#include "ProjectA.h"
#include "Types/ProjectARandom.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/RunSaveFormat.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunPvpMatch.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunBagItemRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunTownLayout.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/RunEncounterPoolDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/StrongObjectPtr.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Unit/UnitDataRules.h"

void URunStateSubsystem::ClearRunMemory()
{
    bCheckpointSaving = false;
    RunIdentity = FRunIdentityData();
    Participation = FRunParticipationData();
    EncounterProgress = FRunEncounterProgress();
    TargetRun = FRunTargetState();
    ValidationAssets.Reset();
    SkillShopState = FRunSkillShopState();
    ItemShopState = FRunItemShopState();
    CachedItemShopReroll.Reset();
    WeaponSkillAcquisitionVersion = 0;
    WeaponSkillRules = FRunWeaponSkillRulesState();
    GoldRewardState = FRunGoldRewardState();
    PendingGoldRewardState = FRunGoldRewardState();
    ChoiceLog = FRunChoiceLog();
    PartyMembers.Reset();
    Nodes.Reset();
    CompletedNodes.Reset();
    CurrentNodeId = CurrentEncounterId = NAME_None;
    Phase = ERunPhase::None;
    LastResult = ECombatResult::None;
    CombatReport = FCombatReport();
    CombatCheckpoint = FCombatCheckpointData();
    SaveError = FText::GetEmpty();
}

void URunStateSubsystem::ResetDevelopmentRun()
{
    if (!UDevelopmentCoopSubsystem::IsAvailable() || bManagedRun || ManagedLease) return;
    SaveSlot = ResolveCheckpointSlot(FCommandLine::Get());
    ClearRunMemory();
    PartyDefinition = nullptr;
    OnRunStateChanged.Broadcast();
}

namespace
{
    TArray<FGuid> ResolveHumanCharacters(const FRunIdentityData& Identity, const FRunParticipationData& Participation, const TArray<FRunPartyMember>& Members, bool bManaged)
    {
        TArray<FGuid> Recipients;
        FRunControlModes Modes;
        FText Error;
        if (bManaged && !URunParticipationLibrary::ResolveControlModes(Participation, Identity, Members, Modes, Error)) return {};
        const bool bSinglePlayer = !bManaged && Identity.HasSingleLocalParticipant();
        for (const FRunPartyMember& Member : Members)
        {
            if (!Member.bCreated || !Member.bHasSkillLoadout || !Member.CharacterId.IsValid() || Member.OwnerAccountId.IsEmpty() || (bSinglePlayer && !Member.bPlayerControlled)) continue;
            if (bManaged)
            {
                const EPartyControlMode* Mode = Modes.Find(Member.CharacterId);
                if (!Mode || *Mode != EPartyControlMode::Human) continue;
            }
            Recipients.Add(Member.CharacterId);
        }
        return Recipients;
    }

    bool IsValidLocalCaller(const FLocalDevelopmentCallerContext& Context)
    {
        if (!FLocalRunAuthorityStore(Context.StoreNamespace).IsValid() || Context.AccountId.Provider != TEXT("Development") || Context.AccountId.Subject.IsEmpty() || Context.AccountId.Subject.Len() > 256) return false;
        for (TCHAR Character : Context.AccountId.Subject)
        {
            if (Character < 33 || Character > 126) return false;
        }
        return true;
    }
}

URunStateSubsystem::URunStateSubsystem()
{
    SaveSlot = ResolveCheckpointSlot(FCommandLine::Get());
}

void URunStateSubsystem::Deinitialize()
{
    ClearManagedMenuTravel();
    OnRunStateChanged.Clear();
    CloseManagedRun();
    Super::Deinitialize();
}

FString URunStateSubsystem::ResolveCheckpointSlot(const TCHAR* CommandLine)
{
    FString ExplicitSlot;
    if (FParse::Value(CommandLine, TEXT("ProjectASaveSlot="), ExplicitSlot) && !ExplicitSlot.TrimStartAndEnd().IsEmpty())
    {
        return ExplicitSlot;
    }
    FName SlotId;
    if (UPartySnapshotLibrary::ParseOpponentSnapshotOverride(CommandLine, SlotId))
    {
        if (!UPartySnapshotLibrary::GetSaveSlotName(SlotId).IsEmpty())
        {
            return TEXT("ProjectA_SnapshotRun_") + SlotId.ToString();
        }
        // Invalid launch arguments must remain isolated while gameplay reports the selection error.
        // 잘못된 실행 인수도 Gameplay에서 선택 오류를 알리는 동안 일반 진행과 분리합니다.
        return TEXT("ProjectA_RejectedSnapshotRun");
    }
    return TEXT("ProjectA_Run");
}

void URunStateSubsystem::EnableCheckpointSaving(const FString& Slot)
{
    if (!Slot.IsEmpty())
    {
        SaveSlot = Slot;
        // An explicit slot is an isolated Run (development co-op, tests), which never touches a rating profile on its own.
        // 명시한 슬롯은 분리된 Run(개발 협동·테스트)이며 스스로 평점 프로필을 건드리지 않습니다.
        SetRatingProfileSlot(FString());
    }
    bCheckpointSaving = true;
}

void URunStateSubsystem::SetRatingProfileSlot(const FString& Slot)
{
    RatingSlot = Slot;
    SettledRatingProfile = FPlayerRatingProfile();
}

bool URunStateSubsystem::ReadPlayerRating(int32& OutRating, FText& OutError) const
{
    // The menu opens before a Run selects its profile. Reading it must not reset the last settlement.
    // 메뉴는 Run이 프로필을 선택하기 전에 열립니다. 조회할 때 직전 정산을 초기화하지 않습니다.
    const FString Slot = RatingSlot.IsEmpty() ? GetLocalRatingProfileSlot() : RatingSlot;
    OutError = FText::GetEmpty();
    if (Slot.IsEmpty()) return false;
    FPlayerRatingProfile Profile;
    if (!PlayerRatingProfile::Load(Slot, GetDefault<UProjectAPlayerRatingSettings>()->Rules, Profile, OutError)) return false;
    OutRating = Profile.Rating;
    return true;
}

bool URunStateSubsystem::CanRateRun() const
{
    const bool bSinglePlayer = !bManagedRun && RunIdentity.RunId.IsValid() && RunIdentity.OriginalParticipants.Num() == 1;
    return !RatingSlot.IsEmpty()
        && bSinglePlayer
        && TargetRun.PvpMatch.SchemaVersion == 1
        && !TargetRun.PvpMatch.bUnratedLegacy;
}

int32 URunStateSubsystem::GetRunRatingDelta() const
{
    TArray<FPlayerRatedMatch> Matches;
    const FRunPvpMatchState& Policy = TargetRun.PvpMatch;
    for (int32 Round = 1; Round <= Policy.Rounds.Num(); ++Round)
    {
        const ERunPvpRoundResult Result = GetPvpRoundResult(Round);
        if (Result == ERunPvpRoundResult::Pending) continue;
        FPlayerRatedMatch& Match = Matches.AddDefaulted_GetRef();
        Match.OpponentRating = Policy.Rounds[Round - 1].Rating;
        Match.bWon = Result == ERunPvpRoundResult::Won;
    }
    return GetDefault<UProjectAPlayerRatingSettings>()->Rules.GetRunDelta(Policy.Rating, Matches);
}

FRunRatingView URunStateSubsystem::GetRunRatingView() const
{
    FRunRatingView View;
    if (!CanRateRun()) return View;
    View.bRated = true;
    if (SettledRatingProfile.LastRunId != RunIdentity.RunId) return View;
    View.bSettled = true;
    // All matched rounds are final at settlement, including the PvP loss that ended the Run.
    // 정산 시 배정된 회차는 모두 끝났으며 Run을 끝낸 PvP 패배도 포함합니다.
    View.PvpLosses = TargetRun.PvpMatch.Rounds.Num() - TargetRun.GetPvpWins(CompletedNodes.Num());
    View.Before = SettledRatingProfile.LastBefore;
    View.Delta = SettledRatingProfile.LastAfter - SettledRatingProfile.LastBefore;
    return View;
}

void URunStateSubsystem::SetChoiceHistoryDirectory(const FString& Directory, const FString& Source)
{
    ChoiceHistoryDirectory = Directory;
    ChoiceHistorySource = Source;
    ExportedChoiceHistory.Reset();
}

FString URunStateSubsystem::ResolveChoiceHistoryDirectory() const
{
    if (!ChoiceHistoryDirectory.IsEmpty()) return ChoiceHistoryDirectory;
    // Isolated slots, automation tests and measurement Runs stay out of play statistics unless a directory is given.
    // 분리한 슬롯·자동화 테스트·측정 Run은 폴더를 지정하지 않는 한 플레이 통계에 섞지 않습니다.
    const bool bRealPlay = (bManagedRun || SaveSlot == TEXT("ProjectA_Run")) && !GIsAutomationTesting && !ProjectARandom::IsBalanceSimulation();
    return bRealPlay ? RunChoiceLog::GetDefaultDirectory() : FString();
}

void URunStateSubsystem::PublishChoiceHistory(const URunSaveGame& Save, const FString& Outcome)
{
    const FString Directory = ResolveChoiceHistoryDirectory();
    if (Directory.IsEmpty() || Save.ChoiceLog.SchemaVersion != RunChoiceLog::CurrentSchemaVersion) return;
    const FString Signature = FString::Printf(TEXT("%s|%d|%s"), *Save.Identity.RunId.ToString(), Save.ChoiceLog.Records.Num(), *Outcome);
    if (Signature != ExportedChoiceHistory && RunChoiceLog::Export(Save, Outcome, ChoiceHistorySource, Directory)) ExportedChoiceHistory = Signature;
}

void URunStateSubsystem::SettleRunRating()
{
    // The Run is decided at the wipe that ends it or at the result of its last battle, so that result screen already shows the applied rating.
    // Run은 끝내는 전멸이나 마지막 전투 결과에서 결정되므로 그 결과창이 이미 반영한 평점을 보여 줍니다.
    const bool bLastResult = Phase == ERunPhase::Result && !Nodes.IsEmpty() && CompletedNodes.Num() >= Nodes.Num();
    const bool bDecided = Phase == ERunPhase::Defeat || Phase == ERunPhase::Complete || bLastResult;
    if (!bDecided || !CanRateRun() || SettledRatingProfile.LastRunId == RunIdentity.RunId) return;
    FPlayerRatingProfile Profile;
    FText Error;
    if (!PlayerRatingProfile::Settle(RatingSlot, GetDefault<UProjectAPlayerRatingSettings>()->Rules, RunIdentity.RunId, GetRunRatingDelta(), Profile, Error))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunStateSubsystem] Rating settlement failed: %s"), *Error.ToString());
        return;
    }
    SettledRatingProfile = MoveTemp(Profile);
}

bool URunStateSubsystem::ValidateGoldRewardState(const URunSaveGame* Save) const
{
    const FRunGoldRewardState& Reward = Save->GoldRewardState;
    const bool bItemReward = Reward.SchemaVersion == 2;
    const bool bEmpty = Reward.NodeId.IsNone() && Reward.GoldChoices.IsEmpty() && Reward.Claims.IsEmpty() && Reward.ItemChoices.IsEmpty() && Reward.BonusGold == 0;
    if (!bItemReward
        && (!Reward.ItemChoices.IsEmpty()
            || Reward.BonusGold != 0
            || Reward.HuntRoll != INDEX_NONE)) return false;
    if (bItemReward && (Save->TargetRun.SchemaVersion != 1 || Save->WeaponSkillAcquisitionVersion != 1)) return false;
    if (Save->TargetRun.SchemaVersion == 1)
    {
        const bool bRewardPhase = Save->Phase == ERunPhase::Result || Save->Phase == ERunPhase::EncounterChoice || Save->Phase == ERunPhase::Shop || Save->Phase == ERunPhase::Map;
        const bool bPveReward = bRewardPhase && Save->Result == ECombatResult::Victory && Save->CompletedNodes.Num() % 2 != 0 && !RunPveDifficulty::IsSkipped(Save->TargetRun, Save->CompletedNodes.Num() / 2) && !Save->TargetRun.IsLostCombat(Save->CompletedNodes.Num() - 1);
        if (!bPveReward) return Reward.SchemaVersion == 0 && bEmpty;
        TArray<FRunMonsterDefinition> Roster;
        TArray<int32> GoldChoices;
        FText RewardError;
        if (!RunPveDifficulty::Resolve(Save->TargetRun, Save->CompletedNodes.Num() - 1, Roster, GoldChoices, RewardError)) return false;
        if (bItemReward)
        {
            const RunCombatRewards::FHuntEncounter Hunt{Roster, Save->TargetRun.GetGroupIndex(Save->CompletedNodes.Num() - 1) + 1};
            if (!RunCombatRewards::Validate(Reward, Save->ItemShopState, Save->WeaponSkillRules, GoldChoices, RewardError, &Hunt)) return false;
        }
        else if (Reward.SchemaVersion != 1 || Reward.GoldChoices != GoldChoices) return false;
    }
    if (Reward.SchemaVersion == 0) return bEmpty;
    if (Reward.SchemaVersion != 1 && !bItemReward) return false;
    const bool bPostVictory = Save->Phase == ERunPhase::Result || Save->Phase == ERunPhase::EncounterChoice || Save->Phase == ERunPhase::Shop || Save->Phase == ERunPhase::Complete;
    if (bEmpty) return !bPostVictory;
    const int32 ChoiceCount = bItemReward ? Reward.ItemChoices.Num() : Reward.GoldChoices.Num();
    if (Save->Result != ECombatResult::Victory || Save->CompletedNodes.IsEmpty() || Reward.NodeId != Save->CompletedNodes.Last() || Reward.NodeId != Save->CurrentNode || ChoiceCount != 3 || Reward.Claims.Num() > Save->Party.Num() || (!bPostVictory && Save->Phase != ERunPhase::Map)) return false;
    for (int32 Amount : Reward.GoldChoices)
    {
        if (Amount <= 0) return false;
    }
    TSet<FGuid> Claimed;
    const bool bManaged = FRunSaveFormat::IsManaged(Save->Version);
    const bool bSinglePlayer = !bManaged && Save->Identity.HasSingleLocalParticipant();
    for (const FRunGoldRewardClaim& Claim : Reward.Claims)
    {
        const FRunPartyMember* Member = Save->Party.FindByPredicate([&Claim](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.CharacterId == Claim.CharacterId; });
        if (!Member || !Member->bHasSkillLoadout || !Claim.CharacterId.IsValid() || Member->OwnerAccountId.IsEmpty() || (bSinglePlayer && !Member->bPlayerControlled) || Claimed.Contains(Claim.CharacterId) || Claim.ChoiceIndex < 0 || Claim.ChoiceIndex >= ChoiceCount) return false;
        if ((Claim.IsRemoved() || Claim.TransferredTo.IsValid())
            && (!bItemReward || Save->Phase == ERunPhase::Result)) return false;
        if (Claim.bItemSold && Claim.bItemDiscarded) return false;
        if (Claim.TransferredTo.IsValid())
        {
            const bool bOwnerExists = Save->Party.ContainsByPredicate([&Claim](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.CharacterId == Claim.TransferredTo; });
            if (Claim.TransferredTo == Claim.CharacterId || !bOwnerExists) return false;
        }
        Claimed.Add(Claim.CharacterId);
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
                    if (!Claim
                        || Claim->IsRemoved()
                        || Claim->GetHolderId() != Member.CharacterId
                        || !RunItemShopCatalog::IsSameDefinition(Choice, Item)) return false;
                    ++OwnedCount;
                }
            }
            if (OwnedCount != (Claim && !Claim->IsRemoved() ? 1 : 0)) return false;
        }
    }
    if (Save->Phase != ERunPhase::Result)
    {
        for (const FGuid& CharacterId : ResolveHumanCharacters(Save->Identity, Save->Participation, Save->Party, bManaged))
        {
            if (!Claimed.Contains(CharacterId)) return false;
        }
    }
    return true;
}

namespace
{
    // Item-shop stock, catalog and displayed-offer checks of a saved Run.
    // 저장된 Run의 아이템 상점 진열·카탈로그·표시 상품을 검사합니다.
    bool ValidateSaveItemShop(const URunSaveGame* Save, const FRunRouteDefinition& Route, FText& OutError)
    {
        FText ShopError;
        TArray<FGameplayTagContainer> EligibleTags;
        if (!RunItemShopCatalog::Validate(Save->ItemShopState, ShopError, &Save->WeaponSkillRules, &EligibleTags) || !RunCombatRewards::ValidateHuntRules(Save->ItemShopState, ShopError))
        {
            OutError = ShopError;
            return false;
        }
        const bool bItemShopSelected = Save->EncounterProgress.IsItemShop();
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
                const int32 Minimum = Shop.ItemStockPolicyVersion == 1 ? 1 : 5;
                int32 Matched = 0;
                for (const FGameplayTagContainer& Tags : EligibleTags)
                {
                    if (!Shop.ItemQuery.IsEmpty() && !Shop.ItemQuery.Matches(Tags)) continue;
                    if (++Matched == Minimum) break;
                }
                if (Matched < Minimum)
                {
                    OutError = FText::Format(NSLOCTEXT("RunItemShop", "EmptyProfile", "{0}의 조건에 맞는 상품이 부족합니다. 인카운터 태그와 등급 확률을 확인하세요."), Shop.DisplayName);
                    return false;
                }
            }
            if (Save->ItemShopState.Revision > 0)
            {
                const FRunEncounterOffer* ActiveShop = Save->TargetRun.EncounterPool.FindByPredicate([Save](const FRunEncounterOffer& Shop) { return Shop.EncounterId == Save->ItemShopState.ActiveEncounterId; });
                if (!ActiveShop || !ActiveShop->IsItemShop() || ActiveShop->ItemStockPolicyVersion != Save->ItemShopState.ActiveStockPolicyVersion || !FGameplayTagQuery::StaticStruct()->CompareScriptStruct(&ActiveShop->ItemQuery, &Save->ItemShopState.ActiveItemQuery, 0)) return false;
                if (bItemShopSelected && Save->EncounterProgress.SelectedEncounterId != Save->ItemShopState.ActiveEncounterId) return false;
                if (bItemShopSelected
                    && Save->ItemShopState.ActiveTownTag.IsValid()
                    && Save->EncounterProgress.TownTag != Save->ItemShopState.ActiveTownTag) return false;
            }
        }
        if (Save->ItemShopState.SchemaVersion == 1 && ((Save->EncounterProgress.SchemaVersion < 1 || Save->EncounterProgress.SchemaVersion > FRunEncounterProgress::TownSchemaVersion) || (bItemShopSelected && Save->ItemShopState.Revision <= 0) || (!Route.bRepeatEncounters && (Save->ItemShopState.Revision > 0) != bItemShopSelected))) return false;
        TSet<RunItemShopCatalog::FCatalogItemKey> DisplayedItems;
        for (const FRunItemShopOffer& Offer : Save->ItemShopState.Offers)
        {
            if (DisplayedItems.Contains(RunItemShopCatalog::GetCatalogItemKey(Offer.Item))) return false;
            DisplayedItems.Add(RunItemShopCatalog::GetCatalogItemKey(Offer.Item));
        }
        return true;
    }

    // A checkpoint accepts both the grown base HP and the equipped cap. Trying on a penalty must not cost permanent health.
    // 저장은 성장 후 기본 체력과 장착 상한을 모두 허용합니다. 체력 감소 장비를 입어 보는 것만으로 체력을 잃지 않습니다.
    float GetCheckpointHealthLimit(const URunSaveGame& Save, const FRunPartyMember& Member, FProfessionDefinition Base)
    {
        UTargetRunDefinitionDataAsset::ApplyGrowth(Save.TargetRun, Save.CompletedNodes.Num(), Base);
        const float BaseMaxHP = Base.MaxHP;
        if (!RunEquipmentRules::ApplyStatBonuses(Member, Base)) return BaseMaxHP;
        return FMath::Max(BaseMaxHP, Base.MaxHP);
    }

    // Per-member party checks count created and living members for the phase check.
    // 파티원별 검사를 수행하고 단계 검사에 쓸 생성·생존 인원을 셉니다.
    bool ValidateSaveParty(const URunSaveGame* Save, const UPartyDefinitionDataAsset& Catalog, int32& OutCreated, int32& OutLiving, FText& OutError)
    {
        const FRunWeaponSkillRulesState* FrozenWeaponRules = Save->WeaponSkillRules.SchemaVersion == 1 ? &Save->WeaponSkillRules : nullptr;
        TSet<int32> Slots;
        TSet<FGuid> OwnedItemIds;
        for (const FRunPartyMember& Member : Save->Party)
        {
            if (Member.SlotIndex < 0 || Member.SlotIndex >= 4 || Slots.Contains(Member.SlotIndex) || !FMath::IsFinite(Member.CurrentHP) || Member.CurrentHP < -1.0f || Member.Gold < 0)
            {
                return false;
            }
            Slots.Add(Member.SlotIndex);
            if (!Member.bCreated && !Member.Appearance.IsEmpty()) return false;
            if ((!Member.bCreated || !Member.bHasSkillLoadout) && (Member.Gold != 0 || !Member.Skills.IsEmpty() || !Member.Items.IsEmpty())) return false;
            if (Save->ItemShopState.SchemaVersion == 0 && !Member.Items.IsEmpty()) return false;
            FText MemberError;
            FProfessionDefinition Definition;
            if (Member.bCreated && !Catalog.ResolveProfession(Member.ClassId, Definition, MemberError))
            {
                OutError = FText::Format(NSLOCTEXT("RunCheckpoint", "SavedProfessionUnsupported", "저장된 직업 '{0}'을 현재 직업 설정으로 불러올 수 없습니다. 저장 원본을 유지합니다. {1}"),
                    FText::FromName(Member.ClassId), MemberError);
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
                    const FRunItemDefinition* CatalogItem = Save->ItemShopState.Catalog.FindByPredicate([&Item](const FRunItemDefinition& Candidate)
                    {
                        return RunItemShopCatalog::IsSameCatalogItem(Candidate, Item);
                    });
                    if (!CatalogItem || !RunItemShopCatalog::IsSameBaseDefinition(*CatalogItem, Item)) return false;
                    if (FrozenWeaponRules ? !RunWeaponSkillRules::ValidateGeneratedCopy(Item, *FrozenWeaponRules, OutError) : !RunItemShopCatalog::IsSameDefinition(*CatalogItem, Item)) return false;
                }
                if (bStarter || FrozenWeaponRules)
                {
                    if (OwnedItemIds.Contains(Item.ItemInstanceId)) return false;
                    OwnedItemIds.Add(Item.ItemInstanceId);
                }
            }
            if (Save->WeaponSkillAcquisitionVersion == 1 && Member.bCreated)
            {
                TArray<FSoftObjectPath> ExpectedSkills;
                if (Member.InnateSkills.IsEmpty() || !RunEquipmentRules::BuildEquippedSkills(Member, ExpectedSkills, OutError) || ExpectedSkills != Member.Skills) return false;
            }
            else if (!Member.InnateSkills.IsEmpty()) return false;
            if (Member.bCreated)
            {
                const bool bInitialHP = Member.CurrentHP == -1.0f && Save->Phase == ERunPhase::Map && Save->CompletedNodes.IsEmpty();
                if (Member.CharacterName.ToString().TrimStartAndEnd().IsEmpty() || (Member.CurrentHP < 0.0f && !bInitialHP))
                {
                    return false;
                }
                if (Save->TargetRun.LevelDesign.SchemaVersion == 1)
                {
                    const float MaxHP = GetCheckpointHealthLimit(*Save, Member, Definition);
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
                        || Unit.Skills.Num() != 1
                        || Unit.Skills[0] != Monster.Skill) return false;
                }
                if (EnemyIndex != Roster.Num()) return false;
            }
        }
        if ((Format.bRequiresCurrentCheckpoint && Checkpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion) || (Format.bRejectsCurrentCheckpoint && Checkpoint.SchemaVersion == UCombatCheckpointLibrary::CurrentSchemaVersion)) return false;
        if (!FRunIdentityData::StaticStruct()->CompareScriptStruct(&Save->Identity, &Checkpoint.Identity, 0) || Checkpoint.NodeId != Save->CurrentNode || Checkpoint.EncounterId != Save->CurrentEncounter)
        {
            return false;
        }
        FText CheckpointError;
        if (!UCombatCheckpointLibrary::Validate(Checkpoint, Save->Party, CheckpointError, &Save->WeaponSkillRules))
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
                    OutError = NSLOCTEXT("RunCheckpoint", "PartyHP", "전투 체크포인트와 파티의 체력이 일치하지 않습니다.");
                    return false;
                }
                // Checkpoints saved before MP (MaxMP 0) skip this check because their members did not carry MP.
                // MP 도입 이전 체크포인트(최대 MP 0)는 파티원이 MP를 저장하지 않았으므로 검사하지 않습니다.
                if (Member->CurrentMP >= 0.0f && Unit.MaxMP > 0 && Member->CurrentMP != static_cast<float>(Unit.MP))
                {
                    OutError = NSLOCTEXT("RunCheckpoint", "PartyMP", "전투 체크포인트와 파티의 MP가 일치하지 않습니다.");
                    return false;
                }
                if (Member->Consumables.Num() != Unit.Consumables.Num()) return false;
                for (int32 Index = 0; Index < Member->Consumables.Num(); ++Index)
                {
                    if (!FRunConsumableStack::StaticStruct()->CompareScriptStruct(&Member->Consumables[Index], &Unit.Consumables[Index], 0)) return false;
                }
                if (Member->bHasSkillLoadout && Member->Skills != Unit.Skills)
                {
                    OutError = NSLOCTEXT("RunCheckpoint", "PartySkills", "전투 체크포인트와 캐릭터의 습득 스킬이 일치하지 않습니다.");
                    return false;
                }
                if (!bManaged) continue;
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

bool URunStateSubsystem::ValidateSave(const URunSaveGame* Save, FText& OutError) const
{
    const FText DefaultError = NSLOCTEXT("RunCheckpoint", "InvalidSaveData", "저장 파일이 손상되었거나 현재 버전·직업 설정과 호환되지 않습니다.");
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
    if (!Save || !FRunSaveFormat::Resolve(Save->Version, Format) || Save->Party.IsEmpty() || Save->Party.Num() > 4)
    {
        return false;
    }
    // Target Runs without towns relied on the removed encounter maze and can no longer be played.
    // 마을이 없는 목표 Run은 삭제된 인카운터 미궁을 사용했으므로 더 이상 플레이할 수 없습니다.
    if (Save->TargetRun.SchemaVersion == 1 && !Save->TargetRun.IsTownRun())
    {
        OutError = NSLOCTEXT("RunCheckpoint", "RetiredMazeRun", "인카운터 미궁을 사용하던 이전 버전의 Run 저장은 더 이상 이어갈 수 없습니다. 새 게임을 시작해 주세요.");
        return false;
    }
    const FRunRouteDefinition* SavedRoute = RunProgressRules::GetRouteForNodes(Save->Nodes);
    if (!SavedRoute) return false;
    const FRunRouteDefinition& Route = *SavedRoute;
    const FRunProgressView Progress{Save->Nodes, Save->CompletedNodes, Save->CurrentNode, Save->CurrentEncounter, Save->Phase, Save->Result};
    if (!RunProgressRules::ValidateNodes(Route, Progress) || !RunProgressRules::ValidateEncounterProgress(Route, Progress, Save->EncounterProgress)) return false;
    if (!UTargetRunDefinitionDataAsset::Validate(Save->TargetRun, Progress, Save->EncounterProgress, OutError)) return false;
    if (!RunTownServices::Validate(*Save, OutError)) return false;
    if (Save->WeaponSkillAcquisitionVersion < 0 || Save->WeaponSkillAcquisitionVersion > 1 || (Save->WeaponSkillAcquisitionVersion == 1 && Save->TargetRun.SchemaVersion != 1)) return false;
    if (Save->WeaponSkillRules.SchemaVersion != Save->WeaponSkillAcquisitionVersion) return false;
    if (!ValidateSaveItemShop(Save, Route, OutError)) return false;
    if (Save->WeaponSkillAcquisitionVersion == 1 && (Save->SkillShopState.SchemaVersion != 0 || Save->TargetRun.EncounterPool.ContainsByPredicate([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag().MatchesTag(FRunEncounterOffer::GetSkillShopTag()); }))) return false;
    if (!ValidateRecoverySave(Save, OutError)) return false;
    if (Save->TargetRun.SchemaVersion == 1
        && (Format.bManaged || !Save->Identity.HasSingleLocalParticipant())) return false;
    if (Save->EncounterProgress.SchemaVersion != 0 && Save->Identity.Origin == ERunIdentityOrigin::LegacyOffline) return false;
    if (!ValidateGoldRewardState(Save))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "InvalidRewardState", "저장된 전투 보상 또는 수령 기록이 현재 진행·캐릭터 정보와 일치하지 않습니다.");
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
    const bool bManaged = Format.bManaged;
    const FRunParticipationData EmptyParticipation;
    FRunControlModes Modes;
    if (bManaged)
    {
        if (Save->Identity.Origin != ERunIdentityOrigin::LocalDevelopment || Save->Identity.SchemaVersion != URunIdentityLibrary::CurrentSchemaVersion || Save->Identity.OriginalParticipants.Num() < 2) return false;
        FText ParticipationError;
        if (!URunParticipationLibrary::ResolveControlModes(Save->Participation, Save->Identity, Save->Party, Modes, ParticipationError))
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
    if (!Format.bRequiresCombat && !(bManaged && Save->Phase == ERunPhase::Combat) && !FCombatCheckpointData::StaticStruct()->CompareScriptStruct(&Save->CombatCheckpoint, &EmptyCheckpoint, 0))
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
        OutError = NSLOCTEXT("RunCheckpoint", "MissingPartyCatalog", "저장에 필요한 파티 직업 설정이 없거나 불러올 수 없습니다.");
        return false;
    }
    int32 Created = 0;
    int32 Living = 0;
    if (!ValidateSaveParty(Save, *Catalog, Created, Living, OutError)) return false;
    if (Save->TargetRun.SchemaVersion == 1 && !RunPvpMatch::Validate(Save->TargetRun, Progress, Save->Party, OutError)) return false;
    if (Save->TargetRun.LevelDesign.SchemaVersion == 1 && Save->TargetRun.LevelDesign.PartySize != Created) return false;
    const bool bCombat = Save->Phase == ERunPhase::Combat;
    if (!RunProgressRules::ValidatePhase(Progress, Created > 0, Living > 0) || (bCombat && !Format.bSupportsCombat) || (Format.bRequiresCombat && !bCombat))
    {
        return false;
    }
    if (bCombat && !ValidateSaveCombat(Save, Format, Modes, OutError)) return false;
    bValid = true;
    OutError = FText::GetEmpty();
    return true;
}

URunSaveGame* URunStateSubsystem::CreateSaveData(const FCombatCheckpointData* PendingCheckpoint) const
{
    URunSaveGame* Save = NewObject<URunSaveGame>();
    Save->Version = FRunSaveFormat::Select(bManagedRun, RunIdentity.Origin, Phase);
    Save->Identity = RunIdentity;
    Save->Participation = Participation;
    Save->EncounterProgress = EncounterProgress;
    Save->TargetRun = TargetRun;
    Save->SkillShopState = SkillShopState;
    Save->ItemShopState = ItemShopState;
    Save->WeaponSkillAcquisitionVersion = WeaponSkillAcquisitionVersion;
    Save->WeaponSkillRules = WeaponSkillRules;
    Save->GoldRewardState = GoldRewardState;
    Save->ChoiceLog = ChoiceLog;
    Save->Party = PartyMembers;
    Save->Nodes = Nodes;
    Save->CompletedNodes = CompletedNodes;
    Save->CurrentNode = CurrentNodeId;
    Save->CurrentEncounter = CurrentEncounterId;
    Save->Phase = Phase;
    Save->Result = LastResult;
    Save->CombatReport = CombatReport;
    Save->Catalog = FSoftObjectPath(PartyDefinition);
    if (Phase == ERunPhase::Combat) Save->CombatCheckpoint = PendingCheckpoint ? *PendingCheckpoint : CombatCheckpoint;
    return Save;
}

bool URunStateSubsystem::WriteSaveData(URunSaveGame* Save, FText& OutError, ESavePolicy Policy)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(ProjectA_RunSave);
    const double Started = FPlatformTime::Seconds();
    if (!ValidateSave(Save, OutError)) return false;
    const double Validated = FPlatformTime::Seconds();
    // Keep full checkpoint validation while the measurement commandlet publishes only in memory.
    // 측정 commandlet은 전체 체크포인트 검증을 유지하며 메모리에만 게시합니다.
    if (ProjectARandom::IsBalanceSimulation()) return !bManagedRun;
    // Validation resolves soft references synchronously; report it apart from the storage write on every exit.
    // 검증은 소프트 참조를 동기 해석하므로 모든 종료 경로에서 저장 기록과 구분해 남깁니다.
    ON_SCOPE_EXIT
    {
        UE_LOG(LogProjectA, Log, TEXT("[Perf] Run save Phase=%d Validate=%.1fms Write=%.1fms / Run 저장 검증·기록 시간"), static_cast<int32>(Save->Phase), (Validated - Started) * 1000.0, (FPlatformTime::Seconds() - Validated) * 1000.0);
    };
    if (!bManagedRun)
    {
        // An unmanaged Run must never persist a managed envelope; report it instead of failing silently.
        // 비관리 Run은 관리 형식을 저장하지 않으며 조용히 실패하지 않고 이유를 알립니다.
        if (FRunSaveFormat::IsManaged(Save->Version))
        {
            UE_LOG(LogProjectA, Warning, TEXT("[RunState] Unmanaged Run attempted to write a managed save format (version %d)."), Save->Version);
            OutError = NSLOCTEXT("RunCheckpoint", "ManagedLease", "현재 관리 Run Host의 유효한 실행 lease가 있어야 저장할 수 있습니다.");
            return false;
        }
        // Editor serialization generates new text keys on every pass, so use the regular write path there.
        // 에디터에서는 직렬화할 때마다 새 텍스트 키를 만들므로 일반 쓰기 경로를 사용합니다.
        if (Policy == ESavePolicy::ConfirmAutoStart && !GIsEditor
            && HasCombatCheckpoint())
        {
            // Auto battle starts ready. Only reuse a byte-identical, already durable boundary.
            // 자동 전투는 전원 준비 상태로 시작합니다. 이미 확정한 저장 전체가 바이트 단위로 같을 때만 재사용합니다.
            const int64 NextRevision = Save->CombatCheckpoint.Revision;
            Save->CombatCheckpoint.Revision = CombatCheckpoint.Revision;
            if (FRunCheckpointStorage::MatchesSavedBytes(Save, SaveSlot))
            {
                UE_LOG(LogProjectA, Log, TEXT("[Perf] AutoStartCheckpoint ReusedRevision=%lld / 자동 전투 시작 저장 일치"), CombatCheckpoint.Revision);
                return true;
            }
            Save->CombatCheckpoint.Revision = NextRevision;
        }
        return FRunCheckpointStorage::Save(Save, SaveSlot, OutError);
    }
    if (!FRunSaveFormat::IsManaged(Save->Version) || !HasManagedLease() || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&Save->Identity, &RunIdentity, 0) || !FRunParticipationData::StaticStruct()->CompareScriptStruct(&Save->Participation, &Participation, 0))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedLease", "현재 관리 Run Host의 유효한 실행 lease가 있어야 저장할 수 있습니다.");
        return false;
    }
    TArray<uint8> Payload;
    if (!UGameplayStatics::SaveGameToMemory(Save, Payload))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedSerialize", "관리 Run을 저장 데이터로 변환하지 못했습니다.");
        return false;
    }
    FRunAuthorityRecordData Record;
    if (FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).Commit(*ManagedLease, ManagedStamp.Revision, Payload, Record, OutError) != ERunAuthorityResult::Success) return false;
    ManagedStamp = Record.Stamp;
    return true;
}

bool URunStateSubsystem::SaveCheckpoint(FText& OutError)
{
    if (Phase == ERunPhase::Combat)
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ExplicitBoundary", "전투는 준비 계획과 상태를 함께 검증한 명시적 체크포인트로만 저장할 수 있습니다.");
        SaveError = OutError;
        return false;
    }
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    if (!WriteSaveData(Save.Get(), OutError))
    {
        SaveError = OutError;
        return false;
    }
    SaveError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::CommitSaveCandidate(URunSaveGame* Save, FText& OutError, ESavePolicy Policy)
{
    if (Phase == ERunPhase::Combat
        && (Save->Phase == ERunPhase::Result || Save->Phase == ERunPhase::Map)
        && !RunPvpMatch::UpgradeOpponents(*Save, OutError)) return false;
    // Phase changes choose their envelope before validation; noncombat boundaries never retain a combat payload.
    // 단계 변경은 검증 전에 저장 형식을 선택하며 비전투 경계에 전투 본문을 남기지 않습니다.
    Save->Version = FRunSaveFormat::Select(bManagedRun, Save->Identity.Origin, Save->Phase);
    if (Save->Phase != ERunPhase::Combat) Save->CombatCheckpoint = FCombatCheckpointData();
    if (Save->Phase != ERunPhase::Result && Save->Phase != ERunPhase::Defeat) Save->CombatReport = FCombatReport();
    // Memory-only Runs preserve the difficulty selection boundary.
    // 메모리 전용 Run도 난이도 선택 경계를 유지합니다.
    const FRunProgressView Progress{Save->Nodes, Save->CompletedNodes, Save->CurrentNode, Save->CurrentEncounter, Save->Phase, Save->Result};
    const bool bWriteCheckpoint = bCheckpointSaving || Policy != ESavePolicy::FollowRun;
    if (!bWriteCheckpoint && !RunPveDifficulty::Validate(Save->TargetRun, Progress, OutError))
    {
        SaveError = OutError;
        return false;
    }
    // Preserve memory-only runs while publishing persistent mutations only after validation and writing succeed.
    // 메모리 전용 Run의 동작을 유지하며 영속 변경은 검증과 저장이 성공한 뒤에만 공개합니다.
    if (bWriteCheckpoint && !WriteSaveData(Save, OutError, Policy))
    {
        SaveError = OutError;
        return false;
    }
    bCheckpointSaving = bWriteCheckpoint;
    ApplySaveData(Save, Save->Phase != ERunPhase::Combat);
    SettleRunRating();
    PublishChoiceHistory(*Save, RunChoiceLog::ResolveOutcome(*Save));
    SaveError = FText::GetEmpty();
    OutError = FText::GetEmpty();
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::CommitCombatCheckpoint(const FCombatCheckpointData& Checkpoint, FText& OutError, bool bConfirmAutoStart)
{
    OutError = NSLOCTEXT("RunCheckpoint", "PlanningBoundary", "현재 전투의 유효한 준비 계획과 저장 권한이 필요합니다. 저장 실패 시 준비 완료를 확정하지 않습니다.");
    SaveError = OutError;
    if (!bCheckpointSaving || !CanMutateManagedRun() || Phase != ERunPhase::Combat || LastResult != ECombatResult::None || Checkpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion || Checkpoint.NodeId != CurrentNodeId || Checkpoint.EncounterId != CurrentEncounterId || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&RunIdentity, &Checkpoint.Identity, 0)) return false;
    if (Checkpoint.Revision != CombatCheckpoint.Revision + 1 || (HasCombatCheckpoint() && Checkpoint.AttemptId != CombatCheckpoint.AttemptId)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData(&Checkpoint));
    for (FRunPartyMember& Member : Save->Party)
    {
        if (!Member.bCreated) continue;
        const FCombatCheckpointUnit* Unit = Checkpoint.Units.FindByPredicate([&Member](const FCombatCheckpointUnit& Entry) { return Entry.Team == ETeam::Player && Entry.PartySlot == Member.SlotIndex; });
        if (Unit)
        {
            Member.CurrentHP = Unit->HP;
            if (Member.CurrentMP >= 0.0f && Unit->MaxMP > 0) Member.CurrentMP = static_cast<float>(Unit->MP);
            Member.Consumables = Unit->Consumables;
        }
    }
    return CommitSaveCandidate(Save.Get(), OutError, bConfirmAutoStart ? ESavePolicy::ConfirmAutoStart : ESavePolicy::RequireWrite);
}

bool URunStateSubsystem::ValidateCheckpointHost(const FRunAccountId& AccountId, FText& OutError) const
{
    OutError = NSLOCTEXT("RunCheckpoint", "Host", "기존 Host만 이 전투 체크포인트를 복구할 수 있습니다.");
    const bool bLegacyOffline = RunIdentity.Origin == ERunIdentityOrigin::LegacyOffline;
    const bool bValidCaller = bLegacyOffline ? AccountId.IsEmpty() && GetWorld() && GetWorld()->GetNetMode() == NM_Standalone : !AccountId.IsEmpty() && AccountId == RunIdentity.HostAccountId;
    if (!HasCombatCheckpoint() || !bValidCaller || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&RunIdentity, &CombatCheckpoint.Identity, 0))
    {
        return false;
    }
    if (!URunIdentityLibrary::ValidateIdentity(RunIdentity, PartyMembers, OutError))
    {
        return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::CanContinueSavedRun(FText& OutError) const
{
    return ReadContinuableSave(false, OutError).IsValid();
}

bool URunStateSubsystem::HasCheckpointFile() const
{
    return FRunCheckpointStorage::IsSafeSlotName(SaveSlot) && FPaths::FileExists(FRunCheckpointStorage::GetSlotPath(SaveSlot));
}

bool URunStateSubsystem::CanContinueStandaloneSavedRun(FText& OutError) const
{
    return ReadContinuableSave(true, OutError).IsValid();
}

TStrongObjectPtr<URunSaveGame> URunStateSubsystem::ReadContinuableSave(bool bStandaloneOnly, FText& OutError, FString* OutToken) const
{
    if (OutToken) OutToken->Reset();
    if (bManagedRun || ManagedLease)
    {
        OutError = FText::FromString(TEXT("현재 관리 세션을 먼저 닫아야 다른 진행을 불러올 수 있습니다."));
        return nullptr;
    }
    FString Token;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(SaveSlot, OutError, OutToken ? &Token : nullptr)));
    if (!Save)
    {
        if (OutError.IsEmpty()) OutError = FText::FromString(TEXT("이 파일은 여정 저장 파일이 아닙니다."));
        return nullptr;
    }
    if (!ValidateSave(Save.Get(), OutError)) return nullptr;
    if (Save->Phase == ERunPhase::Combat && Save->CombatCheckpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion)
    {
        OutError = NSLOCTEXT("RunCheckpoint", "RetiredCombatSave", "기존 순차 턴 전투 저장은 준비 계획 체크포인트로 복구할 수 없습니다. 기존 저장 파일은 보존됩니다.");
        return nullptr;
    }
    if (FRunSaveFormat::IsManaged(Save->Version))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedResumeRequired", "관리 Run은 기준 저장소에서 실행 lease를 획득하는 명시적 재개를 사용해야 합니다.");
        return nullptr;
    }
    if (Save->Phase == ERunPhase::Defeat || Save->Phase == ERunPhase::Complete)
    {
        OutError = NSLOCTEXT("RunStateSubsystemText", "M_F114E5FC", "종료된 진행입니다. 새 게임을 시작해 주세요.");
        return nullptr;
    }
    if (bStandaloneOnly && !Save->Identity.IsStandaloneIdentity())
    {
        OutError = NSLOCTEXT("RunCheckpoint", "SessionRequired", "계정 연결 또는 협동 세션이 필요한 저장입니다. 현재 싱글플레이 이어하기 대신 기존 Host와 원래 참가자가 연결된 세션에서 복원해야 합니다.");
        return nullptr;
    }
    if (OutToken) *OutToken = MoveTemp(Token);
    return Save;
}

bool URunStateSubsystem::LoadCheckpoint(FText& OutError)
{
    return LoadCheckpointInternal(false, OutError);
}

bool URunStateSubsystem::LoadStandaloneCheckpoint(FText& OutError)
{
    return LoadCheckpointInternal(true, OutError);
}

bool URunStateSubsystem::GetStandaloneSurrenderToken(FString& OutToken, FText& OutError) const
{
    return ReadSurrenderCandidate(OutToken, OutError).IsValid();
}

TStrongObjectPtr<URunSaveGame> URunStateSubsystem::ReadSurrenderCandidate(FString& OutToken, FText& OutError) const
{
    OutToken.Reset();
    if (bManagedRun
        || ManagedLease
        || (GetWorld() && GetWorld()->GetNetMode() != NM_Standalone))
    {
        OutError = NSLOCTEXT("RunSurrender", "Session", "현재 싱글플레이 메뉴에서 이어갈 수 있는 진행만 포기할 수 있습니다.");
        return nullptr;
    }
    if ((Phase != ERunPhase::None || !PartyMembers.IsEmpty())
        && !RunIdentity.IsStandaloneIdentity())
    {
        OutError = NSLOCTEXT("RunSurrender", "ActiveIdentity", "협동 또는 계정 세션의 진행은 싱글플레이 메뉴에서 포기할 수 없습니다.");
        return nullptr;
    }
    return ReadContinuableSave(true, OutError, &OutToken);
}

bool URunStateSubsystem::SurrenderStandaloneSavedRun(const FString& ExpectedToken, FText& OutError)
{
    FString CurrentToken;
    TStrongObjectPtr<URunSaveGame> Surrendered = ReadSurrenderCandidate(CurrentToken, OutError);
    if (!Surrendered) return false;
    if (ExpectedToken.IsEmpty() || CurrentToken != ExpectedToken)
    {
        OutError = NSLOCTEXT("RunSurrender", "Changed", "확인 후 저장이 변경되었습니다. 최신 진행을 확인한 뒤 다시 포기해 주세요.");
        return false;
    }
    // Publish history from the validated snapshot only after the storage layer confirms and deletes the same bytes.
    // 저장소가 같은 파일 내용을 확인하고 삭제한 뒤에만 검증한 진행으로 포기 기록을 남깁니다.
    if (!FRunCheckpointStorage::DeleteIfUnchanged(SaveSlot, ExpectedToken, OutError)) return false;
    PublishChoiceHistory(*Surrendered, TEXT("Surrendered"));
    // Publish cleared memory only after the confirmed file is deleted, preventing automatic save resurrection.
    // 확인한 파일이 삭제된 뒤에만 메모리 초기화를 공개하여 자동 저장으로 진행이 되살아나지 않게 합니다.
    ClearRunMemory();
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::LoadCheckpointInternal(bool bStandaloneOnly, FText& OutError)
{
    TStrongObjectPtr<URunSaveGame> Save = ReadContinuableSave(bStandaloneOnly, OutError);
    if (!Save) return false;
    if (Save->TargetRun.LevelDesign.SchemaVersion == 1
        && (Save->TargetRun.LevelDesign.SnapshotMirrorVersion < 2 || !Save->TargetRun.LevelDesign.bFixedPartyBalance))
    {
        if (!RunPvpMatch::UpgradeOpponents(*Save, OutError) || !ValidateSave(Save.Get(), OutError)) return false;
    }
    ApplySaveData(Save.Get());
    // A Run saved on its last result is already decided; settling is idempotent, so this only fills in a settlement the profile missed.
    // 마지막 결과에서 저장한 Run은 이미 결정됐으며 정산은 한 번만 반영되므로 프로필이 놓친 정산만 채웁니다.
    SettleRunRating();
    SaveError = FText::GetEmpty();
    bCheckpointSaving = true;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::CanShowItemShopReroll() const
{
    if (Phase != ERunPhase::Shop || !EncounterProgress.IsItemShop()) return false;
    // Cache only the button state for this published stock. The server checks every actual reroll separately.
    // 확정된 진열의 버튼 상태만 재사용하고 실제 갱신은 서버에서 요청마다 다시 검증합니다.
    if (!CachedItemShopReroll.IsSet())
    {
        const FRunWeaponSkillRulesState* Rules = WeaponSkillRules.SchemaVersion == 1 ? &WeaponSkillRules : nullptr;
        CachedItemShopReroll = RunItemShopCatalog::CanReroll(ItemShopState, Rules);
    }
    return CachedItemShopReroll.GetValue();
}

void URunStateSubsystem::ApplySaveData(const URunSaveGame* Save, bool bResetPendingReward)
{
    const bool bRunChanged = RunIdentity.RunId != Save->Identity.RunId;
    RunIdentity = Save->Identity;
    Participation = Save->Participation;
    EncounterProgress = Save->EncounterProgress;
    TargetRun = Save->TargetRun;
    SkillShopState = Save->SkillShopState;
    ItemShopState = Save->ItemShopState;
    CachedItemShopReroll.Reset();
    WeaponSkillAcquisitionVersion = Save->WeaponSkillAcquisitionVersion;
    WeaponSkillRules = Save->WeaponSkillRules;
    GoldRewardState = Save->GoldRewardState;
    ChoiceLog = Save->ChoiceLog;
    if (bResetPendingReward) PendingGoldRewardState = FRunGoldRewardState();
    bManagedRun = FRunSaveFormat::IsManaged(Save->Version);
    PartyMembers = Save->Party;
    // Upgrade only ordinary single-player selection in memory; the next normal save retains it.
    // 일반 싱글플레이 선택만 메모리에서 보완하며 다음 정상 저장에 유지합니다.
    if (!bManagedRun && RunIdentity.HasSingleLocalParticipant())
    {
        int32 PlayerSlot = INDEX_NONE;
        FText SelectionError;
        if (URunParticipationLibrary::ResolveStandalonePlayerSlot(PartyMembers, PlayerSlot, SelectionError))
        {
            for (FRunPartyMember& Member : PartyMembers) Member.bPlayerControlled = Member.bCreated && Member.SlotIndex == PlayerSlot;
        }
    }
    Nodes = Save->Nodes;
    CompletedNodes = Save->CompletedNodes;
    CurrentNodeId = Save->CurrentNode;
    CurrentEncounterId = Save->CurrentEncounter;
    Phase = Save->Phase;
    LastResult = Save->Result;
    CombatReport = Save->CombatReport;
    CombatCheckpoint = Save->CombatCheckpoint;
    PartyDefinition = Cast<UPartyDefinitionDataAsset>(Save->Catalog.ResolveObject());
    if (!IsTargetRun()
        || Phase == ERunPhase::Defeat
        || Phase == ERunPhase::Complete) ValidationAssets.Reset();
    else if (bRunChanged || ValidationAssets.IsEmpty()) RetainValidationAssets();
}

void URunStateSubsystem::RetainValidationAssets()
{
    // Keep only definitions already resolved by save validation across map travel. Every save still validates the original paths.
    // 맵 이동 시 저장 검증에서 이미 읽은 정의만 유지합니다. 저장할 때마다 원래 경로를 다시 검증합니다.
    ValidationAssets.Reset();
    const auto Retain = [this](const FSoftObjectPath& Path)
    {
        if (UObject* Asset = Path.ResolveObject()) ValidationAssets.AddUnique(Asset);
    };
    Retain(TargetRun.OpponentCatalog);
    for (const FTargetRunGroup& Group : TargetRun.Groups)
    {
        for (const FSoftClassPath& Class : Group.EnemyClasses) Retain(Class);
        for (const FRunMonsterDefinition& Monster : Group.EnemyRoster) Retain(Monster.Skill);
    }
    for (const FRunWeaponSkillCandidate& Candidate : WeaponSkillRules.Candidates) Retain(Candidate.Skill);
    // Equipped skills granted by item tags can fall outside the weapon roll pool.
    // 아이템 태그로 부여한 장착 스킬은 무기 추첨 후보에 없을 수 있습니다.
    for (const FRunPartyMember& Member : PartyMembers)
    {
        for (const FSoftObjectPath& Skill : Member.Skills) Retain(Skill);
    }
}

bool URunStateSubsystem::ConfigureLocalDevelopmentCaller(const FLocalDevelopmentCallerContext& Context, FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "CallerContext", "유효한 개발용 호출자 문맥이 필요하며 같은 GameInstance에서 계정이나 저장소를 변경할 수 없습니다.");
    if (!IsValidLocalCaller(Context)) return false;
    if (bHasLocalCallerContext && (LocalCallerContext.StoreNamespace != Context.StoreNamespace.ToLower() || LocalCallerContext.AccountId != Context.AccountId)) return false;
    LocalCallerContext = Context;
    LocalCallerContext.StoreNamespace = Context.StoreNamespace.ToLower();
    bHasLocalCallerContext = true;
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::HasManagedLease() const
{
    return bManagedRun && bHasLocalCallerContext && ManagedLease && ManagedLease->IsValid() && ManagedLease->GetStamp() == ManagedStamp && ManagedStamp.RunId == RunIdentity.RunId && ManagedStamp.HostEpoch == RunIdentity.HostEpoch && LocalCallerContext.AccountId == RunIdentity.HostAccountId;
}

bool URunStateSubsystem::CanMutateManagedRun() const { return !bManagedRun || HasManagedLease(); }

const UPartyDefinitionDataAsset* URunStateSubsystem::GetPartyCatalog() const
{
    return PartyDefinition ? PartyDefinition.Get() : GetDefault<UPartyDefinitionDataAsset>();
}

const URunEncounterPoolDataAsset* URunStateSubsystem::GetEncounterPool() const
{
    return PartyDefinition && PartyDefinition->RunEncounterPool ? PartyDefinition->RunEncounterPool.Get() : GetDefault<URunEncounterPoolDataAsset>();
}

URunSaveGame* URunStateSubsystem::CreateInitialSaveData(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError) const
{
    URunSaveGame* Save = NewObject<URunSaveGame>();
    const URunEncounterPoolDataAsset* Pool = GetEncounterPool();
    if (!Pool->BuildFixedOffers(Save->EncounterProgress.Offers, OutError)) return nullptr;
    if (!Pool->BuildSkillShop(Save->SkillShopState, OutError)) return nullptr;
    if (!RunItemShopCatalog::Load(Save->ItemShopState.Catalog, OutError)) return nullptr;
    if (!RunCombatRewards::LoadHuntRules(Save->ItemShopState, OutError)) return nullptr;
    Save->ItemShopState.SchemaVersion = 1;
    if (!Pool->ValidateGoldRewardRange(OutError)) return nullptr;
    Save->GoldRewardState.SchemaVersion = 1;
    Save->EncounterProgress.SchemaVersion = 1;
    Save->Identity = Identity;
    Save->Party = Members;
    if (Identity.HasSingleLocalParticipant())
    {
        int32 PlayerSlot = INDEX_NONE;
        if (!URunParticipationLibrary::ResolveStandalonePlayerSlot(Save->Party, PlayerSlot, OutError)) return nullptr;
        for (FRunPartyMember& Member : Save->Party) Member.bPlayerControlled = Member.bCreated && Member.SlotIndex == PlayerSlot;
    }
    Save->Party.Sort([](const FRunPartyMember& Left, const FRunPartyMember& Right) { return Left.SlotIndex < Right.SlotIndex; });
    const UPartyDefinitionDataAsset* Catalog = GetPartyCatalog();
    for (FRunPartyMember& Member : Save->Party)
    {
        if (!Member.bCreated && !Member.Appearance.IsEmpty())
        {
            OutError = NSLOCTEXT("RunCheckpoint", "EmptySlotAppearance", "빈 캐릭터 슬롯에 의상을 저장할 수 없습니다.");
            return nullptr;
        }
        Member.CurrentHP = -1.0f;
        Member.Gold = 0;
        Member.bHasSkillLoadout = Member.bCreated;
        Member.Skills.Reset();
        Member.InnateSkills.Reset();
        Member.Items.Reset();
        Member.Equipment = FRunEquipmentState();
        Member.Consumables.Reset();
        if (Member.bCreated)
        {
            TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
            if (!Catalog->ValidateMemberAppearance(Member, OutError)) return nullptr;
            // A new run starts in the body's base layers. Owned gear is restored separately when a save is loaded.
            // 새 여정은 체형의 기본 복장으로 시작하고, 저장된 보유 장비는 불러오기 경로에서 복원합니다.
            Member.Appearance.OutfitId = NAME_None;
            if (!Catalog->ResolveStartingSkills(Member.ClassId, Skills, OutError)) return nullptr;
            for (USkillDefinitionDataAsset* Skill : Skills) Member.Skills.Add(FSoftObjectPath(Skill));
            RunEquipmentRules::InitializeStartingEquipment(Member, Save->ItemShopState.Catalog);
            const bool bSinglePlayer = Identity.HasSingleLocalParticipant();
            if (!bSinglePlayer || Member.bPlayerControlled) Member.Gold = Pool->StartingGold;
        }
    }
    Save->Nodes = RunProgressRules::GetPrototypeRoute().Nodes;
    Save->Phase = ERunPhase::Map;
    Save->Catalog = FSoftObjectPath(PartyDefinition);
    return Save;
}

bool URunStateSubsystem::CreateManagedRun(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "CreateContext", "관리 Run은 고정된 개발용 최초 Host가 번호를 가진 원래 참가자 2~4명으로 새로 생성해야 합니다.");
    if (!bHasLocalCallerContext || bManagedRun || ManagedLease || Phase == ERunPhase::Combat || Phase == ERunPhase::Preparing || Identity.Origin != ERunIdentityOrigin::LocalDevelopment || Identity.SchemaVersion != URunIdentityLibrary::CurrentSchemaVersion || Identity.HostEpoch != 1 || Identity.HostAccountId != LocalCallerContext.AccountId || Identity.OriginalParticipants.Num() < 2 || Identity.OriginalParticipants.Num() > 4 || Identity.RunId == RunIdentity.RunId) return false;
    if (!URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateInitialSaveData(Members, Identity, OutError));
    if (!Save) return false;
    Save->Version = FRunSaveFormat::Select(true, Identity.Origin, Save->Phase);
    for (const FRunParticipantData& Participant : Identity.OriginalParticipants)
    {
        Save->Participation.HumanParticipants.Add(Participant.AccountId);
    }
    RunChoiceLog::Begin(*Save);
    if (!ValidateSave(Save.Get(), OutError)) return false;
    TArray<uint8> Payload;
    if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Payload))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedSerialize", "관리 Run을 저장 데이터로 변환하지 못했습니다.");
        return false;
    }
    TUniquePtr<FLocalRunAuthorityLease> Lease;
    FRunAuthorityRecordData Record;
    if (FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).Create(Identity.RunId, Identity.HostEpoch, Payload, Lease, Record, OutError) != ERunAuthorityResult::Success) return false;
    ApplySaveData(Save.Get());
    ManagedLease = MoveTemp(Lease);
    ManagedStamp = Record.Stamp;
    ManagedResumeTarget = Identity.RunId;
    bManagedResumePending = false;
    bCheckpointSaving = true;
    SaveError = FText::GetEmpty();
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ReadManagedSave(FGuid RunId, FRunAuthorityRecordData& OutRecord, TStrongObjectPtr<URunSaveGame>& OutSave, FText& OutError) const
{
    OutError = NSLOCTEXT("ManagedRun", "ReadContext", "관리 Run을 조회하려면 원래 참가자로 배정된 개발용 호출자 문맥이 필요합니다.");
    if (!bHasLocalCallerContext || !RunId.IsValid()) return false;
    FRunAuthorityRecordData Record;
    if (FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).Read(RunId, Record, OutError) != ERunAuthorityResult::Success) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Record.Payload)));
    if (Save && !RunContentMigration::RemoveDeletedSkills(*Save, OutError)) return false;
    if (Save && !RunContentMigration::RestoreBowLoadouts(*Save, OutError)) return false;
    if (!Save || Save->GetClass() != URunSaveGame::StaticClass() || !FRunSaveFormat::IsManaged(Save->Version) || !ValidateSave(Save.Get(), OutError))
    {
        OutError = NSLOCTEXT("ManagedRun", "InvalidPayload", "기준 저장소 본문이 유효한 개발용 v4 관리 Run이 아닙니다.");
        return false;
    }
    if (Record.Stamp.RunId != Save->Identity.RunId || Record.Stamp.HostEpoch != Save->Identity.HostEpoch || !URunIdentityLibrary::IsOriginalParticipant(Save->Identity, LocalCallerContext.AccountId))
    {
        OutError = NSLOCTEXT("ManagedRun", "RecordIdentity", "기준 저장의 Run·Host 세대 또는 조회자의 원래 참가 기록이 일치하지 않습니다.");
        return false;
    }
    OutSave = MoveTemp(Save);
    OutRecord = MoveTemp(Record);
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::ReadManagedRun(FGuid RunId, FManagedRunPreview& OutPreview, FText& OutError) const
{
    FRunAuthorityRecordData Record;
    TStrongObjectPtr<URunSaveGame> Save;
    if (!ReadManagedSave(RunId, Record, Save, OutError)) return false;
    FManagedRunPreview Preview;
    Preview.Stamp = Record.Stamp;
    Preview.Identity = Save->Identity;
    Preview.Participation = Save->Participation;
    Preview.Phase = Save->Phase;
    Preview.bHasCombatCheckpoint = Save->CombatCheckpoint.Revision > 0;
    Preview.CompletedNodeCount = Save->CompletedNodes.Num();
    Preview.TotalNodeCount = Save->Nodes.Num();
    OutPreview = MoveTemp(Preview);
    return true;
}

bool URunStateSubsystem::SetManagedResumeTarget(FGuid RunId, FText& OutError)
{
    FManagedRunPreview Preview;
    if (!ReadManagedRun(RunId, Preview, OutError)) return false;
    if (bManagedRun && RunId != RunIdentity.RunId)
    {
        OutError = NSLOCTEXT("ManagedRun", "ActiveTarget", "활성 관리 Run을 닫기 전에는 재개 대상을 바꿀 수 없습니다.");
        return false;
    }
    ManagedResumeTarget = RunId;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ResumeManagedRun(const FRunAuthorityStamp& ExpectedStamp, const TArray<FRunAccountId>& HumanParticipants, FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "ResumeContext", "이전 실행을 닫고 최신 확정 기록으로 명시적으로 재개해야 합니다.");
    if (!bHasLocalCallerContext || bManagedRun || ManagedLease || Phase == ERunPhase::Combat || Phase == ERunPhase::Preparing || !ExpectedStamp.IsValid() || ExpectedStamp.HostEpoch == MAX_int32 || ExpectedStamp.Revision == MAX_int64) return false;
    FRunAuthorityRecordData Previous;
    TStrongObjectPtr<URunSaveGame> Save;
    if (!ReadManagedSave(ExpectedStamp.RunId, Previous, Save, OutError)) return false;
    if (Previous.Stamp != ExpectedStamp || Save->Phase == ERunPhase::Complete || Save->Phase == ERunPhase::Defeat)
    {
        OutError = NSLOCTEXT("ManagedRun", "StaleOrEnded", "기록이 변경되었거나 종료된 Run입니다. 최신 기록을 다시 확인해 주세요.");
        return false;
    }
    // Reject old combat payloads before changing participants, Host epochs, leases or stored bytes.
    // 참가자·Host 세대·lease·저장 바이트를 바꾸기 전에 기존 전투 본문을 거절합니다.
    if (Save->Phase == ERunPhase::Combat && Save->CombatCheckpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion)
    {
        OutError = NSLOCTEXT("ManagedRun", "RetiredCombatSave", "기존 순차 턴 관리 전투는 준비 계획 체크포인트로 재개할 수 없습니다. 기준 저장과 실행 권한은 변경하지 않습니다.");
        return false;
    }
    FRunParticipationData NextParticipation;
    NextParticipation.HumanParticipants = HumanParticipants;
    FRunIdentityData NextIdentity = Save->Identity;
    NextIdentity.HostAccountId = LocalCallerContext.AccountId;
    ++NextIdentity.HostEpoch;
    if (!URunParticipationLibrary::ValidateTransition(Save->Participation, Save->Identity, NextParticipation, NextIdentity, Save->Party, OutError)) return false;
    Save->Identity = NextIdentity;
    Save->Participation = NextParticipation;
    if (Save->Phase == ERunPhase::Combat)
    {
        FRunControlModes Modes;
        if (!URunParticipationLibrary::ResolveControlModes(NextParticipation, NextIdentity, Save->Party, Modes, OutError)) return false;
        Save->CombatCheckpoint.Identity = NextIdentity;
        for (FCombatCheckpointUnit& Unit : Save->CombatCheckpoint.Units)
        {
            if (Unit.Team != ETeam::Player) continue;
            const EPartyControlMode* Mode = Modes.Find(Unit.CharacterId);
            if (!Mode)
            {
                OutError = FText::FromString(TEXT("원래 파티에 없는 캐릭터의 조작 상태를 조회할 수 없습니다."));
                return false;
            }
            Unit.PartyControlMode = *Mode;
            if (Unit.PartyControlMode == EPartyControlMode::ServerAI)
            {
                FCombatCheckpointRoundPlan* Plan = Save->CombatCheckpoint.RoundPlans.FindByPredicate([&Unit](const FCombatCheckpointRoundPlan& Entry) { return Entry.UnitId == Unit.RoundUnitId; });
                if (!Plan) return false;
                Plan->bReady = true;
            }
        }
    }
    if (!ValidateSave(Save.Get(), OutError)) return false;
    TArray<uint8> Payload;
    if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Payload))
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedSerialize", "관리 Run을 저장 데이터로 변환하지 못했습니다.");
        return false;
    }
    TUniquePtr<FLocalRunAuthorityLease> Lease;
    FRunAuthorityRecordData Record;
    if (FLocalRunAuthorityStore(LocalCallerContext.StoreNamespace).Acquire(ExpectedStamp, NextIdentity.HostEpoch, Payload, Lease, Record, OutError) != ERunAuthorityResult::Success) return false;
    ApplySaveData(Save.Get());
    ManagedLease = MoveTemp(Lease);
    ManagedStamp = Record.Stamp;
    ManagedResumeTarget = ExpectedStamp.RunId;
    bManagedResumePending = true;
    bCheckpointSaving = true;
    SaveError = FText::GetEmpty();
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::ConfirmManagedResumeStarted(FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "ConfirmLease", "재개를 확정하려면 현재 Host의 실행 lease가 필요합니다.");
    if (!HasManagedLease()) return false;
    ClearManagedMenuTravel();
    const bool bWasPending = bManagedResumePending;
    bManagedResumePending = false;
    OutError = FText::GetEmpty();
    if (bWasPending) OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::BeginManagedMenuTravel(FText& OutError)
{
    OutError = NSLOCTEXT("ManagedRun", "TravelContext", "현재 GameInstance의 대기 중인 관리 Run만 메뉴에서 이동할 수 있습니다.");
    UGameInstance* Instance = GetGameInstance();
    const FWorldContext* Context = Instance ? Instance->GetWorldContext() : nullptr;
    UEngine* Engine = Instance ? Instance->GetEngine() : nullptr;
    if (!bManagedResumePending || !HasManagedLease() || !Engine || !Context || Context->OwningGameInstance != Instance || !Context->World() || Context->World()->GetNetMode() != NM_Standalone) return false;
    ClearManagedMenuTravel();
    ManagedTravelSessionId = ManagedStamp.SessionId;
    ManagedTravelContextHandle = Context->ContextHandle;
    ManagedTravelEngine = Engine;
    ManagedTravelFailureHandle = Engine->OnTravelFailure().AddUObject(this, &URunStateSubsystem::HandleManagedTravelFailure);
    OutError = FText::GetEmpty();
    return true;
}

void URunStateSubsystem::ClearManagedMenuTravel()
{
    if (ManagedTravelEngine.IsValid() && ManagedTravelFailureHandle.IsValid()) ManagedTravelEngine->OnTravelFailure().Remove(ManagedTravelFailureHandle);
    ManagedTravelFailureHandle.Reset();
    ManagedTravelEngine.Reset();
    ManagedTravelSessionId.Invalidate();
    ManagedTravelContextHandle = NAME_None;
}

void URunStateSubsystem::HandleManagedTravelFailure(UWorld* World, ETravelFailure::Type, const FString&)
{
    UGameInstance* Instance = GetGameInstance();
    const FWorldContext* Context = Instance ? Instance->GetWorldContext() : nullptr;
    if (!bManagedResumePending || !HasManagedLease() || !ManagedTravelSessionId.IsValid() || ManagedTravelSessionId != ManagedStamp.SessionId || !IsValid(World) || World->GetGameInstance() != Instance || !Context || Context->ContextHandle != ManagedTravelContextHandle || Context->World() != World) return;
    // Travel may already have replaced the menu controller; keep the committed Host and AI record for retry.
    // 이동이 메뉴 컨트롤러를 이미 교체했을 수 있으므로 확정된 Host와 AI 기록을 재시도용으로 유지합니다.
    CloseManagedRun();
}

void URunStateSubsystem::CloseManagedRun()
{
    ClearManagedMenuTravel();
    if (!bManagedRun && !ManagedLease) return;
    ManagedLease.Reset();
    ManagedStamp = FRunAuthorityStamp();
    bManagedRun = false;
    bManagedResumePending = false;
    ClearRunMemory();
    OnRunStateChanged.Broadcast();
}

bool URunStateSubsystem::InitializeRun(const TArray<FRunPartyMember>& Members, FText& OutError)
{
    return InitializeStandaloneRun(Members, false, OutError);
}

bool URunStateSubsystem::InitializeTargetRun(const TArray<FRunPartyMember>& Members, FText& OutError)
{
    return InitializeStandaloneRun(Members, true, OutError);
}

bool URunStateSubsystem::StartSavedStandaloneRun(const TArray<FRunPartyMember>& Members, bool bTarget, FText& OutError)
{
    // The menu must not replace the last rating result when the new checkpoint fails.
    // 새 게임의 첫 저장이 실패하면 메뉴에서 이전 평점 결과를 유지합니다.
    const FString PreviousSlot = RatingSlot;
    const FPlayerRatingProfile PreviousProfile = SettledRatingProfile;
    UseLocalRatingProfile();
    if (InitializeStandaloneRun(Members, bTarget, OutError, true)) return true;
    RatingSlot = PreviousSlot;
    SettledRatingProfile = PreviousProfile;
    return false;
}

bool URunStateSubsystem::InitializeStandaloneRun(const TArray<FRunPartyMember>& Members, bool bTarget, FText& OutError, bool bRequirePersistence)
{
    if (bTarget && GetWorld()
        && GetWorld()->GetNetMode() != NM_Standalone)
    {
        OutError = FText::FromString(TEXT("상대 파티와의 대결은 현재 싱글플레이에서만 시작할 수 있습니다."));
        return false;
    }
    int32 PlayerSlot = INDEX_NONE;
    if (!URunParticipationLibrary::ResolveStandalonePlayerSlot(Members, PlayerSlot, OutError)) return false;
    // Standalone runs use a per-run development identity until an authenticated provider is integrated.
    // 인증 공급자 연동 전까지 싱글플레이는 Run마다 별도의 개발용 식별자를 사용합니다.
    FRunIdentityData Identity;
    Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
    Identity.Origin = ERunIdentityOrigin::LocalDevelopment;
    Identity.RunId = ProjectARandom::NewRunGuid();
    Identity.HostEpoch = 1;
    FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
    Participant.JoinOrdinal = 1;
    Participant.AccountId.Provider = TEXT("Development");
    Participant.AccountId.Subject = ProjectARandom::NewRunGuid().ToString(EGuidFormats::Digits);
    Identity.HostAccountId = Participant.AccountId;
    TArray<FRunPartyMember> OwnedMembers = Members;
    for (FRunPartyMember& Member : OwnedMembers)
    {
        Member.bPlayerControlled = Member.bCreated && Member.SlotIndex == PlayerSlot;
        Member.CharacterId = Member.bCreated ? ProjectARandom::NewRunGuid() : FGuid();
        Member.OwnerAccountId = Member.bCreated ? Participant.AccountId : FRunAccountId();
    }
    return InitializeIdentifiedRun(OwnedMembers, Identity, bTarget, OutError, bRequirePersistence);
}

bool URunStateSubsystem::InitializeRunWithIdentity(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError)
{
    return InitializeIdentifiedRun(Members, Identity, false, OutError);
}

bool URunStateSubsystem::InitializeIdentifiedRun(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, bool bTarget, FText& OutError, bool bRequirePersistence)
{
    OutError = FText::GetEmpty();
    if (bManagedRun || ManagedLease)
    {
        OutError = NSLOCTEXT("RunCheckpoint", "ManagedActive", "현재 관리 세션을 먼저 닫아야 다른 진행을 불러올 수 있습니다.");
        return false;
    }
    TSet<int32> UsedSlots;
    int32 CreatedCount = 0;

    if (Members.Num() > 4)
    {
        OutError = FText::FromString(TEXT("파티는 최대 4명까지 구성할 수 있습니다."));
        return false;
    }

    for (const FRunPartyMember& Member : Members)
    {
        if (Member.SlotIndex < 0 || Member.SlotIndex >= 4
            || UsedSlots.Contains(Member.SlotIndex))
        {
            OutError = FText::FromString(TEXT("파티원마다 0~3번 중 서로 다른 칸을 지정해 주세요."));
            return false;
        }

        UsedSlots.Add(Member.SlotIndex);

        if (Member.bCreated)
        {
            if (Member.ClassId.IsNone() || Member.CharacterName.ToString().TrimStartAndEnd().IsEmpty())
            {
                OutError = FText::FromString(TEXT("생성한 캐릭터의 이름과 직업을 확인해 주세요."));
                return false;
            }

            ++CreatedCount;
        }
    }

    if (CreatedCount == 0)
    {
        OutError = FText::FromString(TEXT("캐릭터를 한 명 이상 생성해 주세요."));
        return false;
    }

    if (Identity.Origin == ERunIdentityOrigin::LegacyOffline)
    {
        OutError = NSLOCTEXT("RunStateSubsystemText", "M_72278B32", "새 진행에는 Run·참가자·캐릭터 식별 정보가 필요합니다.");
        return false;
    }
    if (!URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, OutError))
    {
        return false;
    }
    if (RunIdentity.RunId.IsValid() && RunIdentity.RunId == Identity.RunId)
    {
        OutError = NSLOCTEXT("RunStateSubsystemText", "M_3BB61A0B", "현재 Run의 참가자와 소유권을 새 게임 생성으로 교체할 수 없습니다. 복원은 이어하기를 사용해 주세요.");
        return false;
    }

    TStrongObjectPtr<URunSaveGame> Save(CreateInitialSaveData(Members, Identity, OutError));
    if (!Save) return false;
    if (bTarget)
    {
        if (!ConfigureTargetRun(Save.Get(), OutError)) return false;
        // Persistent starts validate the entire candidate in WriteSaveData, including the initial choices.
        // 영속 저장은 초기 선택 기록까지 완성한 뒤 WriteSaveData에서 전체를 검증합니다.
        if (!bCheckpointSaving && !bRequirePersistence
            && !ValidateSave(Save.Get(), OutError)) return false;
    }
    // Start the log after the Run froze its catalogs and generated the starting items.
    // Run이 카탈로그를 고정하고 시작 아이템을 생성한 뒤에 기록을 시작합니다.
    RunChoiceLog::Begin(*Save);
    return CommitSaveCandidate(Save.Get(), OutError, bRequirePersistence ? ESavePolicy::RequireWrite : ESavePolicy::FollowRun);
}

bool URunStateSubsystem::CanStartNode(FName NodeId) const
{
    if (!CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::Map || !Nodes.IsValidIndex(CompletedNodes.Num()))
    {
        return false;
    }

    return Nodes[CompletedNodes.Num()].NodeId == NodeId && !CompletedNodes.Contains(NodeId);
}

bool URunStateSubsystem::BeginEncounter(FName NodeId, FGameplayTag DifficultyTag)
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanStartNode(NodeId))
    {
        return false;
    }

    const FRunNodeDefinition& Node = Nodes[CompletedNodes.Num()];
    const bool bDifficultyChoice = TargetRun.PveDifficulty.SchemaVersion == 1 && CompletedNodes.Num() % 2 == 0;
    FRunTargetState Candidate = TargetRun;
    SaveError = NSLOCTEXT("RunPveDifficulty", "RequiredChoice", "표시된 PvE 난이도 하·중·상 중 하나를 선택해 주세요.");
    if (bDifficultyChoice)
    {
        if (Candidate.PveDifficulty.SelectedTags.Num() != CompletedNodes.Num() / 2 || !Candidate.PveDifficulty.Rules.ContainsByPredicate([DifficultyTag](const FRunPveDifficultyRule& Rule) { return Rule.DifficultyTag == DifficultyTag; })) return false;
        Candidate.PveDifficulty.SelectedTags.Add(DifficultyTag);
    }
    else if (DifficultyTag.IsValid()) return false;
    const FRunProgressView Progress{Nodes, CompletedNodes, Node.NodeId, Node.EncounterId, ERunPhase::Preparing, ECombatResult::None};
    if (!RunPveDifficulty::Validate(Candidate, Progress, SaveError)) return false;
    // Commit the selection together with preparation only after every choice check succeeds.
    // 모든 선택 검사가 성공한 뒤 준비 상태와 난이도를 함께 확정합니다.
    TargetRun = MoveTemp(Candidate);
    GoldRewardState = FRunGoldRewardState();
    if (!IsTargetRun() && SkillShopState.SchemaVersion == 1) GoldRewardState.SchemaVersion = 1;
    PendingGoldRewardState = FRunGoldRewardState();
    CurrentNodeId = Node.NodeId;
    CurrentEncounterId = Node.EncounterId;
    CombatCheckpoint = FCombatCheckpointData();
    LastResult = ECombatResult::None;
    CombatReport = FCombatReport();
    Phase = ERunPhase::Preparing;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::MarkCombatStarted()
{
    if (!CanMutateManagedRun() || Phase != ERunPhase::Preparing)
    {
        return false;
    }

    Phase = ERunPhase::Combat;
    OnRunStateChanged.Broadcast();
    return true;
}

bool URunStateSubsystem::CompleteEncounter(ECombatResult Result)
{
    return CompleteEncounter(Result, {});
}

bool URunStateSubsystem::CompleteEncounter(ECombatResult Result, const TMap<int32, float>& FinalPartyHP)
{
    return CompleteEncounter(Result, FinalPartyHP, {});
}

bool URunStateSubsystem::CompleteEncounter(ECombatResult Result, const TMap<int32, float>& FinalPartyHP, const TMap<int32, TArray<FRunConsumableStack>>& FinalConsumables,
    const TMap<int32, float>* FinalPartyMP, const FCombatReport* Report)
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || Phase != ERunPhase::Combat || (Result != ECombatResult::Victory && Result != ECombatResult::Defeat))
    {
        return false;
    }

    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    for (const TPair<int32, float>& Entry : FinalPartyHP)
    {
        FRunPartyMember* Member = Save->Party.FindByPredicate([&Entry](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Entry.Key; });
        if (!Member || !FMath::IsFinite(Entry.Value) || Entry.Value < 0.0f)
        {
            SaveError = NSLOCTEXT("RunCheckpoint", "FinalPartyHP", "전투 결과의 캐릭터 슬롯 또는 최종 체력이 유효하지 않습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        Member->CurrentHP = Entry.Value;
    }
    // Only Runs that track MP keep the battle's remaining MP; older Runs stay untracked.
    // MP를 추적하는 Run만 전투 후 남은 MP를 유지하며 이전 Run은 추적하지 않습니다.
    if (FinalPartyMP)
    {
        for (const TPair<int32, float>& Entry : *FinalPartyMP)
        {
            FRunPartyMember* Member = Save->Party.FindByPredicate([&Entry](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Entry.Key; });
            if (!Member || !FMath::IsFinite(Entry.Value) || Entry.Value < 0.0f)
            {
                SaveError = NSLOCTEXT("RunCheckpoint", "FinalPartyMP", "전투 결과의 캐릭터 슬롯 또는 최종 MP가 유효하지 않습니다. 기존 파티와 저장을 유지합니다.");
                return false;
            }
            if (Member->CurrentMP >= 0.0f) Member->CurrentMP = Entry.Value;
        }
    }
    for (const TPair<int32, TArray<FRunConsumableStack>>& Entry : FinalConsumables)
    {
        FRunPartyMember* Member = Save->Party.FindByPredicate([&Entry](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Entry.Key; });
        if (!Member)
        {
            SaveError = NSLOCTEXT("RunCheckpoint", "FinalConsumables", "전투 결과의 소모품 캐릭터 슬롯이 유효하지 않습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        Member->Consumables = Entry.Value;
    }
    if (!ValidateRecoverySave(Save.Get(), SaveError)) return false;
    if (Result == ECombatResult::Victory && Save->TargetRun.LevelDesign.SchemaVersion == 1 && CompletedNodes.Num() % 2 == 0)
    {
        // Apply rest inside the unpublished result only after checking both saved and final HP against the old cap.
        // 이전 상한으로 저장 체력과 최종 체력을 확인한 뒤 미공개 결과 안에서만 휴식 회복을 적용합니다.
        const int32 GroupIndex = Save->TargetRun.GetGroupIndex(CompletedNodes.Num());
        const UPartyDefinitionDataAsset* Catalog = Cast<UPartyDefinitionDataAsset>(Save->Catalog.TryLoad());
        if (!Catalog || !Save->TargetRun.LevelDesign.Rules.IsValidIndex(GroupIndex))
        {
            SaveError = NSLOCTEXT("RunLevelDesign", "RestRuleMissing", "휴식 회복 규칙 또는 파티 카탈로그를 찾을 수 없습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        const float RestHP = Save->TargetRun.LevelDesign.Rules[GroupIndex].RestHP;
        if (!UnitDataRules::IsValidAttribute(RestHP))
        {
            SaveError = NSLOCTEXT("RunLevelDesign", "RestInvalidAmount", "휴식 회복량이 유효하지 않습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        for (FRunPartyMember& Member : Save->Party)
        {
            if (!Member.bCreated) continue;
            const FRunPartyMember* Previous = PartyMembers.FindByPredicate([&Member](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.SlotIndex == Member.SlotIndex; });
            FProfessionDefinition Profession;
            if (!Previous)
            {
                SaveError = NSLOCTEXT("RunLevelDesign", "RestMissingMember", "휴식 회복 대상 캐릭터를 현재 파티에서 찾을 수 없습니다. 기존 파티와 저장을 유지합니다.");
                return false;
            }
            if (!Catalog->ResolveProfession(Member.ClassId, Profession, SaveError)) return false;
            const float CurrentMaxHP = GetCheckpointHealthLimit(*Save, Member, Profession);
            if (!UnitDataRules::IsValidHealth(CurrentMaxHP, Previous->CurrentHP) || !UnitDataRules::IsValidHealth(CurrentMaxHP, Member.CurrentHP))
            {
                SaveError = NSLOCTEXT("RunLevelDesign", "RestInvalidHP", "휴식 회복 전 체력이 현재 최대 체력을 벗어났습니다. 기존 파티와 저장을 유지합니다.");
                return false;
            }
            // Rest heals up to the grown equipped maximum and never lowers HP that is already above it.
            // 휴식은 성장 후 장착 최대치까지 회복하며 이미 그보다 높은 체력을 낮추지 않습니다.
            if (!ResolveProfessionAt(*Catalog, Save->TargetRun, Save->CompletedNodes.Num() + 1, Member, Profession, SaveError)) return false;
            if (Member.CurrentHP > 0.0f) Member.CurrentHP = FMath::Max(Member.CurrentHP, FMath::Min(Profession.MaxHP, Member.CurrentHP + RestHP));
        }
    }
    if (Result == ECombatResult::Victory && IsTargetRun())
    {
        Save->GoldRewardState = FRunGoldRewardState();
        if (CompletedNodes.Num() % 2 == 0)
        {
            TArray<FRunMonsterDefinition> Roster;
            TArray<int32> GoldChoices;
            if (!RunPveDifficulty::Resolve(TargetRun, CompletedNodes.Num(), Roster, GoldChoices, SaveError)) return false;
            if (UsesWeaponSkills())
            {
                if (PendingGoldRewardState.NodeId != CurrentNodeId || PendingGoldRewardState.SchemaVersion != 2)
                {
                    FRandomStream RewardRandom(ProjectARandom::NewSeed());
                    const RunCombatRewards::FHuntEncounter Hunt{Roster, TargetRun.GetGroupIndex(CompletedNodes.Num()) + 1};
                    if (!RunCombatRewards::Build(CurrentNodeId, ItemShopState, WeaponSkillRules, GoldChoices, RewardRandom, PendingGoldRewardState, SaveError, &Hunt)) return false;
                }
                Save->GoldRewardState = PendingGoldRewardState;
            }
            else
            {
                Save->GoldRewardState.SchemaVersion = 1;
                Save->GoldRewardState.NodeId = CurrentNodeId;
                Save->GoldRewardState.GoldChoices = MoveTemp(GoldChoices);
            }
        }
    }
    else if (Result == ECombatResult::Victory && (GoldRewardState.SchemaVersion == 1 || SkillShopState.SchemaVersion == 1))
    {
        if (PendingGoldRewardState.NodeId != CurrentNodeId)
        {
            const URunEncounterPoolDataAsset* Pool = GetEncounterPool();
            if (!Pool->BuildGoldRewards(CurrentNodeId, PendingGoldRewardState, SaveError)) return false;
        }
        Save->GoldRewardState = PendingGoldRewardState;
    }
    Save->Result = Result;
    if (Report) Save->CombatReport = *Report;

    const bool bRevive = Result == ECombatResult::Defeat && IsTargetRun() && Save->TargetRun.GetLivesRemaining() > 0;
    if (bRevive)
    {
        // A wipe with a life left passes this combat without reward and revives everyone at full HP and MP.
        // 목숨이 남은 전멸은 보상 없이 이 전투를 넘기고 전원을 최대 HP·MP로 부활시킵니다.
        const int32 CombatIndex = CompletedNodes.Num();
        const UPartyDefinitionDataAsset* Catalog = Cast<UPartyDefinitionDataAsset>(Save->Catalog.TryLoad());
        if (!Catalog)
        {
            SaveError = NSLOCTEXT("RunLives", "CatalogMissing", "부활에 필요한 파티 카탈로그를 찾을 수 없습니다. 기존 파티와 저장을 유지합니다.");
            return false;
        }
        // A lost PvP passes like a lost PvE, so the party moves on to the next town and tier without a win.
        // 진 PvP도 진 PvE처럼 넘기므로 파티는 승수 없이 다음 마을·다음 구간으로 갑니다.
        Save->TargetRun.LostCombats.Add(CombatIndex);
        // The win it missed is still owed, so a lost PvP adds one more tier to the end of the route.
        // 놓친 승리는 여전히 필요하므로 진 PvP는 경로 끝에 구간 하나를 더합니다.
        ExtendTargetRoute(*Save);
        Save->GoldRewardState = FRunGoldRewardState();
        for (FRunPartyMember& Member : Save->Party)
        {
            if (!Member.bCreated) continue;
            FProfessionDefinition Profession;
            if (!ResolveProfessionAt(*Catalog, Save->TargetRun, CombatIndex + 1, Member, Profession, SaveError)) return false;
            Member.CurrentHP = Profession.MaxHP;
            if (Member.CurrentMP >= 0.0f) Member.CurrentMP = static_cast<float>(Profession.MaxMP);
        }
        Save->Result = ECombatResult::Victory;
    }
    const FRunPveDifficultyState& Difficulty = Save->TargetRun.PveDifficulty;
    const bool bChoseDifficulty = Difficulty.SchemaVersion == 1 && CompletedNodes.Num() % 2 == 0 && !Difficulty.SelectedTags.IsEmpty();
    const FName CombatOutcome = Result == ECombatResult::Victory ? FName(TEXT("Victory")) : bRevive ? FName(TEXT("Revived")) : FName(TEXT("Defeat"));
    const FName PickedDifficulty = bChoseDifficulty ? Difficulty.SelectedTags.Last().GetTagName() : NAME_None;
    const TArray<FName> OfferedDifficulties = bChoseDifficulty ? RunChoiceLog::DifficultyChoices(Difficulty, Save->TargetRun.IsTownRun()) : TArray<FName>();
    RunChoiceLog::Add(*Save, ERunChoiceKind::Combat, CurrentEncounterId, FGuid(), PickedDifficulty, OfferedDifficulties, 0, CombatOutcome);
    if (Result == ECombatResult::Victory || bRevive)
    {
        Save->CompletedNodes.AddUnique(CurrentNodeId);
        Save->Phase = ERunPhase::Result;
    }
    else
    {
        Save->Phase = ERunPhase::Defeat;
    }

    // Failed publication preserves combat and the unpublished roll for an identical retry.
    // 공개 실패 시 동일한 재시도를 위해 전투와 미공개 추첨 결과를 유지합니다.
    return CommitSaveCandidate(Save.Get(), SaveError);
}

bool URunStateSubsystem::AbortEncounter()
{
    if (!CanMutateManagedRun() || HasCombatCheckpoint() || (Phase != ERunPhase::Preparing && (Phase != ERunPhase::Combat || LastResult != ECombatResult::None)))
    {
        return false;
    }

    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    if (Save->TargetRun.PveDifficulty.SchemaVersion == 1 && Save->CompletedNodes.Num() % 2 == 0)
    {
        if (Save->TargetRun.PveDifficulty.SelectedTags.Num() != Save->CompletedNodes.Num() / 2 + 1) return false;
        Save->TargetRun.PveDifficulty.SelectedTags.Pop();
    }
    Save->CurrentNode = NAME_None;
    Save->CurrentEncounter = NAME_None;
    Save->Phase = ERunPhase::Map;
    return CommitSaveCandidate(Save.Get(), SaveError);
}

TArray<FGuid> URunStateSubsystem::GetGoldRewardRecipientIds() const
{
    if ((GoldRewardState.SchemaVersion != 1 && GoldRewardState.SchemaVersion != 2) || GoldRewardState.NodeId.IsNone()) return {};
    return ResolveHumanCharacters(RunIdentity, Participation, PartyMembers, bManagedRun);
}

bool URunStateSubsystem::CanContinueAfterRewards() const
{
    if (Phase != ERunPhase::Result || LastResult != ECombatResult::Victory) return false;
    if (GoldRewardState.SchemaVersion == 0) return true;
    const int32 ChoiceCount = GoldRewardState.SchemaVersion == 2 ? GoldRewardState.ItemChoices.Num() : GoldRewardState.GoldChoices.Num();
    if ((GoldRewardState.SchemaVersion != 1 && GoldRewardState.SchemaVersion != 2) || GoldRewardState.NodeId != CurrentNodeId || ChoiceCount != 3) return false;
    for (const FGuid& CharacterId : GetGoldRewardRecipientIds())
    {
        if (!GoldRewardState.Claims.ContainsByPredicate([CharacterId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == CharacterId; })) return false;
    }
    return true;
}

bool URunStateSubsystem::SelectGoldReward(const FRunAccountId& AccountId, FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex, FText& OutError)
{
    OutError = NSLOCTEXT("RunGoldReward", "Unavailable", "현재 전투 보상을 선택할 수 없습니다.");
    const bool bItemReward = GoldRewardState.SchemaVersion == 2;
    const bool bValidChoice = bItemReward ? GoldRewardState.ItemChoices.IsValidIndex(ChoiceIndex) : GoldRewardState.GoldChoices.IsValidIndex(ChoiceIndex);
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::Result || LastResult != ECombatResult::Victory || (GoldRewardState.SchemaVersion != 1 && !bItemReward) || ExpectedNodeId != CurrentNodeId || GoldRewardState.NodeId != ExpectedNodeId || !bValidChoice) return false;
    OutError = NSLOCTEXT("RunGoldReward", "OwnCharacterOnly", "본인이 직접 조작하는 캐릭터의 보상만 선택할 수 있습니다.");
    if (!GetGoldRewardRecipientIds().Contains(CharacterId) || !URunIdentityLibrary::IsCharacterOwner(RunIdentity, PartyMembers, CharacterId, AccountId)) return false;
    OutError = NSLOCTEXT("RunGoldReward", "AlreadyClaimed", "이 캐릭터는 전투 보상을 이미 받았습니다.");
    if (GoldRewardState.Claims.ContainsByPredicate([CharacterId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == CharacterId; })) return false;
    const FRunPartyMember* Member = PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
    const int32 Amount = bItemReward ? GoldRewardState.BonusGold : GoldRewardState.GoldChoices[ChoiceIndex];
    OutError = NSLOCTEXT("RunGoldReward", "GoldOverflow", "보유 골드가 최대값을 초과하여 보상을 받을 수 없습니다.");
    if (!Member || Member->Gold < 0 || Amount <= 0 || Member->Gold > MAX_int32 - Amount) return false;
    // Persist the selected copy, common bonus and receipt together before exposing the completed choice.
    // 선택 완료를 공개하기 전에 선택 사본·공통 골드·수령 내역을 한 번에 저장합니다.
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* RewardedMember = Save->Party.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
    RewardedMember->Gold += Amount;
    if (bItemReward) RewardedMember->Items.Add(GoldRewardState.ItemChoices[ChoiceIndex]);
    FRunGoldRewardClaim& Claim = Save->GoldRewardState.Claims.AddDefaulted_GetRef();
    Claim.CharacterId = CharacterId;
    Claim.ChoiceIndex = ChoiceIndex;
    const TArray<FName> Choices = RunChoiceLog::RewardChoices(GoldRewardState);
    RunChoiceLog::Add(*Save, ERunChoiceKind::Reward, ExpectedNodeId, CharacterId, Choices[ChoiceIndex], Choices, Amount);
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::ContinueRun()
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || !CanContinueAfterRewards())
    {
        return false;
    }

    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->CurrentEncounter = NAME_None;
    const FRunRouteDefinition* Route = RunProgressRules::GetRouteForNodes(Save->Nodes);
    if (!Route) return false;
    if (IsTargetRun() && Save->CompletedNodes.Num() < Save->Nodes.Num())
    {
        Save->EncounterProgress.SelectedEncounterId = NAME_None;
        Save->EncounterProgress.bCompleted = false;
        Save->EncounterProgress.AfterCompletedNodeCount = Save->CompletedNodes.Num();
        Save->EncounterProgress.VisitIndex = 0;
        if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, Save->CompletedNodes.Num(), 0, Save->EncounterProgress.Offers))
        {
            SaveError = NSLOCTEXT("RunEncounter", "MissingNextOffers", "다음 인카운터 후보를 구성할 수 없습니다.");
            return false;
        }
        if (Save->EncounterProgress.IsTownVisit() && !RunTownLayout::ApplyVisit(Save->TargetRun, Save->CompletedNodes.Num(), Save->EncounterProgress)) return false;
    }
    if (Route->bRepeatEncounters && Save->EncounterProgress.SchemaVersion == 1 && Save->CompletedNodes.Num() >= Route->EncounterAfterCompletedNodes && Save->CompletedNodes.Num() < Route->Nodes.Num())
    {
        // Reset the next visit in the same durable transaction as Continue while retaining purchased content.
        // 구매한 콘텐츠는 유지하며 Continue와 같은 저장 트랜잭션에서 다음 방문을 초기화합니다.
        Save->EncounterProgress.SelectedEncounterId = NAME_None;
        Save->EncounterProgress.bCompleted = false;
        Save->EncounterProgress.AfterCompletedNodeCount = Save->CompletedNodes.Num();
    }
    Save->Phase = RunProgressRules::GetContinuationPhase(*Route, Save->CompletedNodes.Num(), Save->EncounterProgress);
    // Revive fallen members on town arrival, after survivors have received their combat rest.
    // 생존자의 전투 휴식 회복이 끝난 뒤 마을에 도착할 때 사망한 파티원을 부활시킵니다.
    const bool bEnteringTown = Save->Phase == ERunPhase::EncounterChoice && Save->EncounterProgress.IsTownVisit();
    if (bEnteringTown && Save->Party.ContainsByPredicate([](const FRunPartyMember& Member) { return Member.bCreated && Member.CurrentHP > 0.f; }))
    {
        for (FRunPartyMember& Member : Save->Party)
        {
            if (Member.bCreated && Member.CurrentHP == 0.f) Member.CurrentHP = 1.f;
        }
    }
    return CommitSaveCandidate(Save.Get(), SaveError);
}

bool URunStateSubsystem::SelectRunEncounter(FName EncounterId)
{
    if (!CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::EncounterChoice || EncounterProgress.bCompleted || !EncounterProgress.SelectedEncounterId.IsNone()) return false;
    const FRunEncounterOffer* Offer = EncounterProgress.Offers.FindByPredicate([EncounterId](const FRunEncounterOffer& Candidate) { return Candidate.EncounterId == EncounterId; });
    if (!Offer || !(IsTargetRun() ? Offer->IsSupportedEncounter() : Offer->IsSupportedShop())) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->EncounterProgress.SelectedEncounterId = EncounterId;
    Save->Phase = ERunPhase::Shop;
    if (Offer->IsService())
    {
        if (Save->TargetRun.Recovery.Revision == MAX_int32)
        {
            SaveError = NSLOCTEXT("RunCheckpoint", "RecoveryRevisionOverflow", "회복 상점 갱신 횟수가 한도에 도달해 시설을 열 수 없습니다.");
            return false;
        }
        ++Save->TargetRun.Recovery.Revision;
    }
    const FRunWeaponSkillRulesState* FrozenWeaponRules = Save->WeaponSkillRules.SchemaVersion == 1 ? &Save->WeaponSkillRules : nullptr;
    // Reopening stock the town visit already showed is not a new offer.
    // 마을 방문에서 이미 보여 준 진열을 다시 여는 것은 새 제시가 아닙니다.
    bool bNewItemStock = false;
    if (Save->EncounterProgress.IsTownVisit() && Offer->IsItemShop() && Save->ItemShopState.SchemaVersion == 1 && Save->ItemShopState.SelectionVersion == 1)
    {
        bNewItemStock = !Save->EncounterProgress.FindTownStock(Offer->EncounterId);
        if (!OpenTownShopStock(*Save, *Offer, SaveError)) return false;
    }
    else if (Offer->IsItemShop() && Save->ItemShopState.SchemaVersion == 1)
    {
        const bool bRolled = Save->ItemShopState.SelectionVersion == 1 ? RunItemShopCatalog::BeginVisit(Save->ItemShopState, Offer->EncounterId, Offer->ItemQuery, Offer->ItemStockPolicyVersion, SaveError, FrozenWeaponRules) : RunItemShopCatalog::Roll(Save->ItemShopState, false, FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag()), SaveError, FrozenWeaponRules);
        if (!bRolled) return false;
        bNewItemStock = true;
    }
    const bool bSkillStock = !Offer->IsItemShop() && !Offer->IsService() && URunEncounterPoolDataAsset::GetSkillShopOfferCount(Save->SkillShopState) > 0;
    if (bSkillStock && !URunEncounterPoolDataAsset::RollSkillShop(Save->SkillShopState, true, SaveError)) return false;
    TArray<FName> Doors;
    for (const FRunEncounterOffer& Candidate : EncounterProgress.Offers) Doors.Add(Candidate.EncounterId);
    RunChoiceLog::Add(*Save, ERunChoiceKind::Building, EncounterProgress.TownId, FGuid(), EncounterId, MoveTemp(Doors));
    if (bNewItemStock) RunChoiceLog::Add(*Save, ERunChoiceKind::Stock, EncounterId, FGuid(), NAME_None, RunChoiceLog::ItemStock(Save->ItemShopState.Offers));
    if (bSkillStock) RunChoiceLog::Add(*Save, ERunChoiceKind::Stock, EncounterId, FGuid(), NAME_None, RunChoiceLog::SkillStock(Save->SkillShopState.Offers));
    return CommitSaveCandidate(Save.Get(), SaveError);
}

bool URunStateSubsystem::PurchaseShopOffer(const FRunAccountId& BuyerAccountId, FGuid CharacterId, FName OfferId, FText& OutError, int32 ExpectedShopRevision)
{
    OutError = NSLOCTEXT("RunSkillShop", "Unavailable", "현재 상점에서 구매할 수 없습니다.");
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::Shop || EncounterProgress.bCompleted || EncounterProgress.SelectedEncounterId.IsNone()) return false;
    const bool bItemShop = EncounterProgress.IsItemShop();
    if (const FRunEncounterOffer* Selected = EncounterProgress.FindSelectedOffer(); Selected && Selected->IsService()) return PurchaseRecoveryOffer(BuyerAccountId, CharacterId, OfferId, OutError, ExpectedShopRevision);
    if (!bItemShop && (UsesWeaponSkills() || SkillShopState.SchemaVersion != 1)) return false;
    const bool bItemReroll = bItemShop && OfferId == FRunItemShopState::GetRerollOfferId();
    const bool bSkillReroll = !bItemShop && OfferId == FRunSkillShopState::GetRerollOfferId();
    const FRunItemShopOffer* ItemOffer = bItemShop ? ItemShopState.Offers.FindByPredicate([OfferId](const FRunItemShopOffer& Candidate) { return Candidate.OfferId == OfferId; }) : nullptr;
    if (bItemShop)
    {
        OutError = NSLOCTEXT("RunItemShop", "ChangedStock", "상점 상품이 변경되었거나 구매할 수 없습니다. 최신 목록에서 다시 선택하세요.");
        if (ItemShopState.SchemaVersion != 1 || ItemShopState.Revision <= 0 || ItemShopState.Revision == MAX_int32 || ExpectedShopRevision != ItemShopState.Revision || (!bItemReroll && (!ItemOffer || ItemOffer->bSold))) return false;
        if (!bItemReroll && !URunEquipmentCatalog::Get().ResolveProfile(ItemOffer->Item))
        {
            OutError = NSLOCTEXT("RunItemShop", "UnsupportedPurchase", "장착할 수 없는 상품은 더 이상 판매하지 않습니다. 리롤하거나 상점을 나가세요.");
            return false;
        }
    }
    else if (SkillShopState.Revision > 0)
    {
        OutError = NSLOCTEXT("RunSkillShop", "ChangedStock", "스킬 상점이 변경되었습니다. 최신 목록에서 다시 선택하세요.");
        if (SkillShopState.Revision == MAX_int32 || ExpectedShopRevision != SkillShopState.Revision) return false;
    }
    if (bSkillReroll && (URunEncounterPoolDataAsset::GetSkillShopOfferCount(SkillShopState) <= 0 || SkillShopState.Revision <= 0 || SkillShopState.RerollPrice == MAX_int32)) return false;
    const bool bRecovery = !bItemShop && OfferId == FRunSkillShopState::GetRecoveryOfferId();
    const FRunSkillShopOffer* Offer = SkillShopState.Offers.FindByPredicate([OfferId](const FRunSkillShopOffer& Candidate) { return Candidate.OfferId == OfferId; });
    if (!bItemShop && !bRecovery && !bSkillReroll && !Offer) return false;
    const int32 Price = bItemShop ? (bItemReroll ? ItemShopState.RerollPrice : ItemOffer->Item.Price) : bSkillReroll ? SkillShopState.RerollPrice : bRecovery ? SkillShopState.Recovery.Price : Offer->Price;
    if (Price <= 0) return false;
    const FRunPartyMember* Member = PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.CharacterId == CharacterId; });
    OutError = NSLOCTEXT("RunSkillShop", "OwnCharacterOnly", "본인이 직접 조작하는 생존 캐릭터만 구매할 수 있습니다.");
    if (!Member || !Member->bHasSkillLoadout || !FMath::IsFinite(Member->CurrentHP) || Member->CurrentHP <= 0.0f || !URunIdentityLibrary::IsCharacterOwner(RunIdentity, PartyMembers, CharacterId, BuyerAccountId)) return false;
    if (bManagedRun)
    {
        EPartyControlMode Mode = EPartyControlMode::ServerAI;
        FText ParticipationError;
        if (!URunParticipationLibrary::ResolveControlMode(Participation, RunIdentity, PartyMembers, CharacterId, Mode, ParticipationError))
        {
            OutError = ParticipationError;
            return false;
        }
        if (Mode != EPartyControlMode::Human) return false;
    }
    else if (RunIdentity.HasSingleLocalParticipant() && !Member->bPlayerControlled)
    {
        return false;
    }
    float RecoveredHP = Member->CurrentHP;
    if (bRecovery)
    {
        FProfessionDefinition Profession;
        if (!ResolveMemberProfession(*Member, Profession, OutError)) return false;
        if (Member->CurrentHP >= Profession.MaxHP)
        {
            OutError = NSLOCTEXT("RunSkillShop", "AlreadyFullHP", "HP가 이미 가득 차 있습니다.");
            return false;
        }
        RecoveredHP = Profession.MaxHP;
    }
    else if (!bItemShop && !bSkillReroll)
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
    if (Member->Gold < Price)
    {
        OutError = NSLOCTEXT("RunSkillShop", "InsufficientGold", "골드가 부족합니다.");
        return false;
    }
    // Commit the balance and purchase effect together before publishing either change.
    // 잔액과 구매 효과를 함께 저장한 뒤 두 변경을 공개합니다.
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* PurchasedMember = Save->Party.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
    PurchasedMember->Gold -= Price;
    if (bItemReroll)
    {
        const FRunWeaponSkillRulesState* FrozenWeaponRules = Save->WeaponSkillRules.SchemaVersion == 1 ? &Save->WeaponSkillRules : nullptr;
        if (!RunItemShopCatalog::Reroll(Save->ItemShopState, OutError, FrozenWeaponRules)) return false;
    }
    else if (bSkillReroll)
    {
        if (!URunEncounterPoolDataAsset::RollSkillShop(Save->SkillShopState, false, OutError)) return false;
    }
    else if (bItemShop)
    {
        PurchasedMember->Items.Add(ItemOffer->Item);
        FRunItemShopOffer* PurchasedOffer = Save->ItemShopState.Offers.FindByPredicate([OfferId](const FRunItemShopOffer& Candidate) { return Candidate.OfferId == OfferId; });
        PurchasedOffer->bSold = true;
        ++Save->ItemShopState.Revision;
    }
    else if (bRecovery) PurchasedMember->CurrentHP = RecoveredHP;
    else PurchasedMember->Skills.Add(Offer->Skill);
    if (!bItemShop && !bSkillReroll && Save->SkillShopState.Revision > 0) ++Save->SkillShopState.Revision;
    // A reroll offers the new stock; a purchase is weighed against what was still on sale when it was made.
    // 리롤은 새 진열을 제시하며 구매는 그 시점에 아직 팔던 상품과 견줍니다.
    const FName ShopId = EncounterProgress.SelectedEncounterId;
    if (bItemReroll) RunChoiceLog::Add(*Save, ERunChoiceKind::Reroll, ShopId, CharacterId, NAME_None, RunChoiceLog::ItemStock(Save->ItemShopState.Offers), -Price);
    else if (bSkillReroll) RunChoiceLog::Add(*Save, ERunChoiceKind::Reroll, ShopId, CharacterId, NAME_None, RunChoiceLog::SkillStock(Save->SkillShopState.Offers), -Price);
    else if (bItemShop) RunChoiceLog::Add(*Save, ERunChoiceKind::Purchase, ShopId, CharacterId, RunChoiceLog::ItemKey(ItemOffer->Item), RunChoiceLog::ItemStock(ItemShopState.Offers), -Price);
    else if (bRecovery) RunChoiceLog::Add(*Save, ERunChoiceKind::Service, ShopId, CharacterId, OfferId, {}, -Price);
    else RunChoiceLog::Add(*Save, ERunChoiceKind::Purchase, ShopId, CharacterId, RunChoiceLog::SkillKey(Offer->Skill), RunChoiceLog::SkillStock(SkillShopState.Offers), -Price);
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
    const FRunPartyMember* Member = PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.CharacterId == CharacterId; });
    OutError = NSLOCTEXT("RunEquipment", "OwnerOnly", "본인이 직접 조작하는 생존 캐릭터의 장비만 변경할 수 있습니다.");
    if (!Member || !Member->bHasSkillLoadout || !FMath::IsFinite(Member->CurrentHP) || Member->CurrentHP <= 0.0f || !URunIdentityLibrary::IsCharacterOwner(RunIdentity, PartyMembers, CharacterId, AccountId)) return false;
    if (bManagedRun)
    {
        EPartyControlMode Mode = EPartyControlMode::ServerAI;
        if (!URunParticipationLibrary::ResolveControlMode(Participation, RunIdentity, PartyMembers, CharacterId, Mode, OutError) || Mode != EPartyControlMode::Human) return false;
    }
    else if (RunIdentity.HasSingleLocalParticipant() && !Member->bPlayerControlled) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::ChangeEquipment(const FRunAccountId& AccountId, const FRunEquipmentCommand& Command, FText& OutError)
{
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* Member = Save->Party.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; });
    if (!Member || !RunEquipmentRules::Apply(*Member, Command, OutError)) return false;
    if (Save->TargetRun.LevelDesign.SchemaVersion == 1)
    {
        const UPartyDefinitionDataAsset* Catalog = GetPartyCatalog();
        FProfessionDefinition Base;
        if (!Catalog || !Catalog->ResolveProfession(Member->ClassId, Base, OutError)) return false;
        Member->CurrentHP = FMath::Min(Member->CurrentHP, GetCheckpointHealthLimit(*Save, *Member, Base));
    }
    TArray<FRunEquipmentVisual> Visuals;
    if (!RunEquipmentRules::BuildVisuals(*Member, Visuals, OutError)) return false;
    // Commit the complete loadout before publishing the new equipment to UI or future combat actors.
    // UI 또는 다음 전투 액터에 공개하기 전에 전체 장착 구성을 먼저 저장합니다.
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::ChangeBagItem(const FRunAccountId& AccountId, const FRunBagItemCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError)
{
    OutNotices.Reset();
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    const TArray<FGuid> Humans = ResolveHumanCharacters(RunIdentity, Participation, PartyMembers, bManagedRun);
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    TArray<FRunBagItemNotice> Pending;
    if (!RunBagItemRules::Apply(*Save, Command, Humans, Pending, OutError)) return false;
    if (Command.RecipientId.IsValid() && !Humans.Contains(Command.RecipientId))
    {
        FRunPartyMember* Member = Save->Party.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.RecipientId; });
        if (!Member) return false;
        if (Save->TargetRun.LevelDesign.SchemaVersion == 1)
        {
            const UPartyDefinitionDataAsset* Catalog = GetPartyCatalog();
            FProfessionDefinition Base;
            if (!Catalog || !Catalog->ResolveProfession(Member->ClassId, Base, OutError)) return false;
            Member->CurrentHP = FMath::Min(Member->CurrentHP, GetCheckpointHealthLimit(*Save, *Member, Base));
        }
        TArray<FRunEquipmentVisual> Visuals;
        if (!RunEquipmentRules::BuildVisuals(*Member, Visuals, OutError, false)) return false;
    }
    if (!CommitSaveCandidate(Save.Get(), OutError)) return false;
    OutNotices = MoveTemp(Pending);
    return true;
}

bool URunStateSubsystem::CanSellItem(const FRunAccountId& AccountId, const FRunItemSaleCommand& Command, FText& OutError) const
{
    OutError = NSLOCTEXT("RunItemSale", "Unavailable", "현재 아이템을 판매할 수 없습니다.");
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::Shop) return false;
    const FRunPartyMember* Member = PartyMembers.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.CharacterId == Command.CharacterId; });
    OutError = NSLOCTEXT("RunItemSale", "LivingOwnerOnly", "본인이 직접 조작하는 생존 캐릭터의 보유품만 판매할 수 있습니다.");
    if (!Member || !URunIdentityLibrary::IsCharacterOwner(RunIdentity, PartyMembers, Command.CharacterId, AccountId)) return false;
    if (bManagedRun)
    {
        EPartyControlMode Mode = EPartyControlMode::ServerAI;
        FText ControlError;
        if (!URunParticipationLibrary::ResolveControlMode(Participation, RunIdentity, PartyMembers, Command.CharacterId, Mode, ControlError) || Mode != EPartyControlMode::Human) return false;
    }
    else if (RunIdentity.HasSingleLocalParticipant() && !Member->bPlayerControlled) return false;
    return RunItemSaleRules::Validate(*Member, ItemShopState, EncounterProgress, Command, OutError);
}

bool URunStateSubsystem::SellItem(const FRunAccountId& AccountId, const FRunItemSaleCommand& Command, FText& OutError)
{
    if (!CanSellItem(AccountId, Command, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* Member = Save->Party.FindByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.CharacterId == Command.CharacterId; });
    const FName SoldKey = Member && Member->Items.IsValidIndex(Command.ItemIndex) ? RunChoiceLog::ItemKey(Member->Items[Command.ItemIndex]) : NAME_None;
    const int32 GoldBeforeSale = Member ? Member->Gold : 0;
    if (!Member || !RunItemSaleRules::Apply(*Member, Save->ItemShopState, Save->EncounterProgress, Command, OutError)) return false;
    RunChoiceLog::Add(*Save, ERunChoiceKind::Sale, Command.EncounterId, Command.CharacterId, SoldKey, {}, Member->Gold - GoldBeforeSale);
    if (FRunGoldRewardClaim* Claim = Save->GoldRewardState.FindItemClaim(Command.ItemInstanceId)) Claim->bItemSold = true;
    // Publish inventory, shifted equipment indices and gold only after their single durable write succeeds.
    // 인벤토리·이동한 장비 인덱스·골드를 한 번에 저장한 뒤 성공한 경우에만 공개합니다.
    return CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::LeaveRunEncounter()
{
    if (EncounterProgress.IsTownVisit()) return LeaveTownBuilding();
    if (!CanMutateManagedRun() || bManagedResumePending || Phase != ERunPhase::Shop || EncounterProgress.bCompleted || EncounterProgress.SelectedEncounterId.IsNone()) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->EncounterProgress.bCompleted = true;
    Save->Phase = ERunPhase::Map;
    if (IsTargetRun())
    {
        Save->TargetRun.CompletedEncounterChoices.Add(Save->EncounterProgress.SelectedEncounterId);
        if (Save->EncounterProgress.VisitIndex < 2)
        {
            ++Save->EncounterProgress.VisitIndex;
            Save->EncounterProgress.SelectedEncounterId = NAME_None;
            Save->EncounterProgress.bCompleted = false;
            Save->Phase = ERunPhase::EncounterChoice;
            if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, Save->CompletedNodes.Num(), Save->EncounterProgress.VisitIndex, Save->EncounterProgress.Offers))
            {
                SaveError = NSLOCTEXT("RunEncounter", "MissingNextOffers", "다음 인카운터 후보를 구성할 수 없습니다.");
                return false;
            }
        }
    }
    if (Save->Phase == ERunPhase::Map && !AssignPvpOpponent(*Save, SaveError)) return false;
    return CommitSaveCandidate(Save.Get(), SaveError);
}

bool URunStateSubsystem::AssignPvpOpponent(URunSaveGame& Save, FText& OutError) const
{
    return RunPvpMatch::Assign(Save.TargetRun, Save.CompletedNodes.Num(), LocalSnapshotCandidates, Save.Party, *GetPartyCatalog(), OutError);
}

bool URunStateSubsystem::IsPveQuestAvailable() const
{
    // The quest is offered in the town before each PvE node while that node is still unchosen.
    // 퀘스트는 각 PvE 노드 앞 마을에서 그 노드를 아직 고르지 않았을 때만 제공합니다.
    const int32 Completed = CompletedNodes.Num();
    return IsTargetRun() && TargetRun.IsTownRun() && TargetRun.PveDifficulty.SchemaVersion == 1 && Completed % 2 == 0 && Nodes.IsValidIndex(Completed) && TargetRun.PveDifficulty.SelectedTags.Num() == Completed / 2
        && EncounterProgress.IsTownVisit() && EncounterProgress.AfterCompletedNodeCount == Completed;
}

bool URunStateSubsystem::SkipPveQuest()
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || !IsPveQuestAvailable()) return false;
    const bool bInTown = Phase == ERunPhase::EncounterChoice && !EncounterProgress.bCompleted && EncounterProgress.SelectedEncounterId.IsNone();
    const bool bOnQuestBoard = Phase == ERunPhase::Map && EncounterProgress.bCompleted;
    if (!bInTown && !bOnQuestBoard) return false;
    const int32 Completed = CompletedNodes.Num();
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunEncounterProgress& Progress = Save->EncounterProgress;
    if (bInTown)
    {
        Progress.bCompleted = true;
        Save->TargetRun.CompletedEncounterChoices.Add(Progress.TownId);
    }
    // The skipped PvE node passes without combat, reward or growth.
    // 건너뛴 PvE 노드는 전투·보상·성장 없이 지나갑니다.
    const FRunNodeDefinition& Node = Save->Nodes[Completed];
    RunChoiceLog::Add(*Save, ERunChoiceKind::QuestSkip, Node.EncounterId, FGuid(), RunPveDifficulty::GetSkippedTag().GetTagName(), RunChoiceLog::DifficultyChoices(Save->TargetRun.PveDifficulty, true));
    Save->TargetRun.PveDifficulty.SelectedTags.Add(RunPveDifficulty::GetSkippedTag());
    Save->CompletedNodes.Add(Node.NodeId);
    Save->CurrentNode = Node.NodeId;
    Save->CurrentEncounter = NAME_None;
    Save->Result = ECombatResult::Victory;
    Save->GoldRewardState = FRunGoldRewardState();
    // The party is already leaving town, so the boundary before PvP records its town as visited.
    // 파티는 이미 마을을 떠나므로 PvP 앞 경계의 마을은 방문한 것으로 기록합니다.
    Progress.SelectedEncounterId = NAME_None;
    Progress.bCompleted = false;
    Progress.AfterCompletedNodeCount = Completed + 1;
    Progress.VisitIndex = 0;
    if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, Completed + 1, 0, Progress.Offers) || (Progress.IsTownVisit() && !RunTownLayout::ApplyVisit(Save->TargetRun, Completed + 1, Progress)))
    {
        SaveError = NSLOCTEXT("RunEncounter", "MissingNextOffers", "다음 인카운터 후보를 구성할 수 없습니다.");
        return false;
    }
    Progress.bCompleted = true;
    Save->TargetRun.CompletedEncounterChoices.Add(Progress.TownId);
    Save->Phase = ERunPhase::Map;
    // Skipping the quest sets out for the PvP at once, so its opponent is matched in the same transaction.
    // 퀘스트를 건너뛰면 곧바로 PvP로 출발하므로 같은 저장 트랜잭션에서 상대를 배정합니다.
    if (!AssignPvpOpponent(*Save, SaveError) || !CommitSaveCandidate(Save.Get(), SaveError)) return false;
    PendingGoldRewardState = FRunGoldRewardState();
    return true;
}

bool URunStateSubsystem::CanReturnToTown() const
{
    return Phase == ERunPhase::Map && EncounterProgress.bCompleted && IsPveQuestAvailable() && !TargetRun.CompletedEncounterChoices.IsEmpty() && TargetRun.CompletedEncounterChoices.Last() == EncounterProgress.TownId;
}

bool URunStateSubsystem::ReturnToTown()
{
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client) || !CanMutateManagedRun() || bManagedResumePending || !CanReturnToTown()) return false;
    // Undo only the departure record; the town, its offers and kept stock stay as they were.
    // 출발 기록만 되돌리며 마을·건물 후보·보관한 진열은 그대로 둡니다.
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    Save->EncounterProgress.bCompleted = false;
    Save->TargetRun.CompletedEncounterChoices.Pop();
    // Aborting preparation clears the active node. Restore the town boundary without replaying the completed fight.
    // 준비 취소는 진행 노드를 비우므로 완료 전투를 재처리하지 않고 마을 진입 시점의 진행 상태만 복구합니다.
    if (Save->CurrentNode.IsNone() && !Save->CompletedNodes.IsEmpty())
    {
        Save->CurrentNode = Save->CompletedNodes.Last();
        Save->Result = ECombatResult::Victory;
    }
    Save->Phase = ERunPhase::EncounterChoice;
    return CommitSaveCandidate(Save.Get(), SaveError);
}

void URunStateSubsystem::StashTownShopStock(URunSaveGame& Save)
{
    FRunEncounterProgress& Progress = Save.EncounterProgress;
    const FRunEncounterOffer* Selected = Progress.FindSelectedOffer();
    if (!Selected || !Selected->IsItemShop() || Save.ItemShopState.ActiveEncounterId != Selected->EncounterId || Save.ItemShopState.Revision <= 0) return;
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
    if (const FRunTownShopStock* Stock = Save.EncounterProgress.FindTownStock(Offer.EncounterId))
    {
        // Reopen the stock this visit already showed; a fresh revision rejects requests aimed at another building.
        // 이번 방문에서 보여준 진열을 다시 열며 새 revision으로 다른 건물을 향한 요청을 거절합니다.
        Shop.Offers = Stock->Offers;
        Shop.RerollPrice = Stock->RerollPrice;
        Shop.ActiveEncounterId = Offer.EncounterId;
        Shop.ActiveTownTag = Save.EncounterProgress.TownTag;
        Shop.ActiveItemQuery = Offer.ItemQuery;
        Shop.ActiveStockPolicyVersion = Offer.ItemStockPolicyVersion;
        Shop.Revision = FMath::Max(Shop.Revision, 0) + 1;
        return true;
    }
    const FRunWeaponSkillRulesState* FrozenWeaponRules = Save.WeaponSkillRules.SchemaVersion == 1 ? &Save.WeaponSkillRules : nullptr;
    return RunItemShopCatalog::BeginVisit(Shop, Offer.EncounterId, Offer.ItemQuery, Offer.ItemStockPolicyVersion, OutError, FrozenWeaponRules, Save.EncounterProgress.TownTag);
}

bool URunStateSubsystem::LeaveTownBuilding()
{
    if (!CanMutateManagedRun() || bManagedResumePending || !IsTargetRun() || EncounterProgress.bCompleted) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunEncounterProgress& Progress = Save->EncounterProgress;
    if (Phase == ERunPhase::Shop && !Progress.SelectedEncounterId.IsNone())
    {
        // Keep the visible stock so returning to this building shows the same goods and sold marks.
        // 이 건물로 돌아왔을 때 같은 상품과 판매 표시가 보이도록 현재 진열을 보관합니다.
        StashTownShopStock(*Save);
        Progress.SelectedEncounterId = NAME_None;
        Save->Phase = ERunPhase::EncounterChoice;
        return CommitSaveCandidate(Save.Get(), SaveError);
    }
    if (Phase != ERunPhase::EncounterChoice || !Progress.SelectedEncounterId.IsNone()) return false;
    // Departure completes the visit and keeps the stock, so coming back to this town cannot reroll its shops.
    // 출발하면 방문을 완료하고 진열은 보관해 이 마을로 돌아와도 상점을 다시 뽑지 못하게 합니다.
    Progress.bCompleted = true;
    Save->TargetRun.CompletedEncounterChoices.Add(Progress.TownId);
    Save->Phase = ERunPhase::Map;
    // Leaving the town before a Snapshot battle matches its opponent, so the preview, the battle and a reload all meet the same one.
    // Snapshot 전투 앞 마을을 떠날 때 상대를 배정하므로 미리보기·전투·다시 불러오기가 모두 같은 상대를 만납니다.
    if (!AssignPvpOpponent(*Save, SaveError)) return false;
    return CommitSaveCandidate(Save.Get(), SaveError);
}

void URunStateSubsystem::UpdatePartyMemberHP(int32 SlotIndex, float CurrentHP)
{
    if (!CanMutateManagedRun() || Phase != ERunPhase::Combat || !FMath::IsFinite(CurrentHP))
    {
        return;
    }

    for (FRunPartyMember& Member : PartyMembers)
    {
        if (Member.SlotIndex == SlotIndex && Member.bCreated)
        {
            Member.CurrentHP = FMath::Max(0.0f, CurrentHP);
            return;
        }
    }
}
