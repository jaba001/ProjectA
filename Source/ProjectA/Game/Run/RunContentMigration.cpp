#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunSaveGame.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "DataAsset/RunEncounterPoolDataAsset.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunWeaponActives.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace
{
    #include "Game/Run/RetiredSkillContent.inl"

    // A redirect to None drops container tags but leaves the original name in standalone tag fields.
    // 빈 태그로 리디렉션하면 컨테이너에서는 사라지지만 단일 태그 필드에는 기존 이름이 남습니다.
    bool IsRetiredStatus(FGameplayTag Status)
    {
        static const FName Confused(TEXT("Status.Confused"));
        static const FName Frozen(TEXT("Status.Frozen"));
        return Status.GetTagName() == Confused || Status.GetTagName() == Frozen;
    }

    void RemoveRetiredStatus(FRunSkillBalance& Balance)
    {
        Balance.StatusApplications.RemoveAll([](const FCombatStatusApplication& Effect) { return IsRetiredStatus(Effect.Status); });
    }

    void RemoveRetiredSkillEffects(URunSaveGame& Save)
    {
        // Saved weapon copies must match the candidate's balance after migration.
        // 변환 후에도 저장된 무기 사본과 후보의 스킬 수치가 일치해야 합니다.
        const auto CleanItem = [](FRunItemDefinition& Item)
        {
            for (FRunSkillBalance& Balance : Item.GrantedSkillBalances) RemoveRetiredStatus(Balance);
        };
        for (FRunWeaponSkillCandidate& Candidate : Save.WeaponSkillRules.Candidates) RemoveRetiredStatus(Candidate.Balance);
        for (FRunItemDefinition& Item : Save.ItemShopState.Catalog) CleanItem(Item);
        for (FRunItemShopOffer& Offer : Save.ItemShopState.Offers) CleanItem(Offer.Item);
        for (FRunTownShopStock& Stock : Save.EncounterProgress.TownStocks)
        {
            for (FRunItemShopOffer& Offer : Stock.Offers) CleanItem(Offer.Item);
        }
        for (FRunPartyMember& Member : Save.Party)
        {
            for (FRunItemDefinition& Item : Member.Items) CleanItem(Item);
        }
        for (FRunItemDefinition& Item : Save.GoldRewardState.ItemChoices) CleanItem(Item);
    }

    bool RemoveRetiredControl(FCombatCheckpointUnit& Unit, TArray<FCombatCheckpointRoundPlan>& Plans)
    {
        bool bActive = false;
        const int32 Removed = Unit.Statuses.RemoveAll([&bActive](const FCombatStatusEntry& Entry)
        {
            if (!IsRetiredStatus(Entry.Status)) return false;
            bActive |= Entry.RemainingRounds == 0;
            return true;
        });
        // Release only the forced human plan. Pending effects retain their saved orders.
        // 강제로 정해진 인간의 계획만 해제합니다. 발동 전인 유닛의 저장 명령은 유지합니다.
        if (bActive
            && !Unit.bDead
            && Unit.Team == ETeam::Player
            && Unit.PartyControlMode == EPartyControlMode::Human)
        {
            for (FCombatCheckpointRoundPlan& Plan : Plans)
            {
                if (Plan.UnitId != Unit.RoundUnitId) continue;
                Plan.Command = FCombatRoundCommand();
                Plan.Command.UnitId = Plan.UnitId;
                Plan.bReady = false;
            }
        }
        return Removed > 0;
    }

    bool RestoreUnarmedFallback(TArray<FSoftObjectPath>& Skills, FText& OutError)
    {
        if (!Skills.IsEmpty()) return true;
        const FSoftObjectPath Unarmed(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack"));
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Unarmed.TryLoad());
        FCombatRoundSkill Definition;
        OutError = NSLOCTEXT("RunContentMigration", "MissingUnarmedFallback", "삭제된 스킬의 대체 비무장 공격을 불러올 수 없습니다. 원본 저장을 유지합니다.");
        if (!IsValid(Skill) || !Skill->ResolveRoundSkill(Definition, OutError)) return false;
        Skills.Add(Unarmed);
        return true;
    }
}

bool RunContentMigration::IsRemovedSkill(const FSoftObjectPath& Path)
{
    static const TSet<FSoftObjectPath> Removed = []()
    {
        TSet<FSoftObjectPath> Paths;
        for (const TCHAR* RemovedPath : RemovedSkillPaths) Paths.Add(FSoftObjectPath(RemovedPath));
        return Paths;
    }();
    return Removed.Contains(Path);
}

bool RunContentMigration::IsRemovedSkillId(FName SkillId)
{
    static const TSet<FName> Removed = []()
    {
        TSet<FName> Ids;
        for (const TCHAR* RemovedId : RemovedSkillIds) Ids.Add(FName(RemovedId));
        return Ids;
    }();
    return Removed.Contains(SkillId);
}

bool RunContentMigration::RemoveDeletedSkillIds(TArray<FName>& SkillIds)
{
    if (SkillIds.RemoveAll([](FName Id) { return IsRemovedSkillId(Id); }) == 0) return false;
    // A retired-only snapshot retains its member through the existing catalog's unarmed attack alias.
    // 폐기된 스킬만 가진 Snapshot 구성원은 기존 카탈로그의 비무장 공격 별칭으로 유지합니다.
    if (SkillIds.IsEmpty()) SkillIds.Add(TEXT("DefaultAttack"));
    return true;
}

void RunContentMigration::RemoveTownSpecialtyOffers(URunSaveGame& Save)
{
    if (!Save.ItemShopState.TownRarities.IsEmpty()) return;
    // Only trim the extra slots appended for this town. The last active shop may belong to an earlier town.
    // 해당 마을에서 끝에 추가한 진열만 뺍니다. 마지막으로 연 상점은 이전 마을에 속할 수 있습니다.
    const auto TrimStock = [](TArray<FRunItemShopOffer>& Offers, FGameplayTag Town)
    {
        while (!Offers.IsEmpty())
        {
            const FGameplayTagContainer& Tags = Offers.Last().Item.Tags;
            if (!Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag()) || !Tags.HasTagExact(Town)) break;
            Offers.Pop(EAllowShrinking::No);
        }
    };
    FRunItemShopState& Shop = Save.ItemShopState;
    if (Shop.Revision > 0 && Shop.ActiveTownTag.IsValid())
    {
        const int32 PreviousCount = Shop.Offers.Num();
        TrimStock(Shop.Offers, Shop.ActiveTownTag);
        if (Shop.Offers.Num() != PreviousCount && Shop.Revision < MAX_int32) ++Shop.Revision;
    }
    for (FRunTownShopStock& Stock : Save.EncounterProgress.TownStocks) TrimStock(Stock.Offers, Save.EncounterProgress.TownTag);
}

void RunContentMigration::DropUnarmedBesideWeapons(URunSaveGame& Save)
{
    if (Save.WeaponSkillAcquisitionVersion != 1) return;
    for (FRunPartyMember& Member : Save.Party)
    {
        if (!Member.bCreated || Member.InnateSkills.IsEmpty()) continue;
        TArray<FSoftObjectPath> Expected;
        FText Ignored;
        if (!RunEquipmentRules::BuildEquippedSkills(Member, Expected, Ignored) || Expected == Member.Skills) continue;
        // Only the exact older form changes; any other mismatch is left for save validation to reject.
        // 정확히 이전 형식인 경우만 바꾸며 그 밖의 불일치는 저장 검증이 거절하도록 둡니다.
        TArray<FSoftObjectPath> WithoutInnate = Member.Skills;
        WithoutInnate.RemoveAll([&Member](const FSoftObjectPath& Path) { return Member.InnateSkills.Contains(Path); });
        if (WithoutInnate == Expected) Member.Skills = MoveTemp(Expected);
    }
}

static TSet<FName> CollectLoadoutSkillIds(const FRunPartyMember& Member)
{
    TSet<FName> Ids;
    for (const FSoftObjectPath& Path : Member.Skills)
    {
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
        FCombatRoundSkill Definition;
        FText Error;
        if (Skill && Skill->ResolveRoundSkill(Definition, Error)) Ids.Add(Definition.SkillId);
    }
    for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
    {
        // A damaged save can point a slot outside the bag; such a slot contributes no active skill instead of reading past the array.
        // 손상된 저장은 슬롯이 가방 범위를 벗어날 수 있으므로 배열 밖을 읽지 않고 해당 슬롯의 액티브를 제외합니다.
        if (!Member.Items.IsValidIndex(Slot.ItemIndex)) continue;
        for (const auto& Active : RunWeaponActives::Preview(Member.Items[Slot.ItemIndex].Tags)) Ids.Add(Active.Tag.GetTagName());
    }
    return Ids;
}

bool RunContentMigration::RestoreBowLoadouts(URunSaveGame& Save, FText& OutError)
{
    FCombatCheckpointData& Checkpoint = Save.CombatCheckpoint;
    for (FRunPartyMember& Member : Save.Party)
    {
        TOptional<FRunPartyMember> Restored;
        if (!RunEquipmentRules::RestoreBowLoadout(Member, Restored, OutError)) return false;
        if (!Restored.IsSet()) continue;
        FRunPartyMember& Candidate = Restored.GetValue();
        // Keep the checkpoint consistent and cancel only a skill lost with the off-hand item.
        // 전투 저장과 장비 구성을 일치시키고 해제된 보조 장비로 인해 사라진 스킬 예약만 취소합니다.
        for (FCombatCheckpointUnit& Unit : Checkpoint.Units)
        {
            if (Unit.Team != ETeam::Player || Unit.PartySlot != Member.SlotIndex) continue;
            OutError = FText::FromString(TEXT("전투 저장의 활 장비와 스킬 구성을 갱신할 수 없습니다."));
            if (Unit.Skills != Member.Skills) return false;
            if (Unit.Skills != Candidate.Skills)
            {
                Unit.Skills = Candidate.Skills;
                const USkillDefinitionDataAsset* First = Unit.Skills.IsEmpty() ? nullptr : Cast<USkillDefinitionDataAsset>(Unit.Skills[0].TryLoad());
                Unit.DefaultAttackAbility = First ? FSoftObjectPath(First->AbilityClass.Get()) : FSoftObjectPath();
            }
            for (FCombatCheckpointRoundPlan& Plan : Checkpoint.RoundPlans)
            {
                if (Plan.UnitId != Unit.RoundUnitId || Plan.Command.SkillId.IsNone()) continue;
                if (!CollectLoadoutSkillIds(Member).Contains(Plan.Command.SkillId) || CollectLoadoutSkillIds(Candidate).Contains(Plan.Command.SkillId)) continue;
                if (Checkpoint.PlanRevision < 1 || Checkpoint.PlanRevision >= MAX_int32 - 1) return false;
                Plan.Command = FCombatRoundCommand();
                Plan.Command.UnitId = Plan.UnitId;
                if (!Unit.bDead && Unit.PartyControlMode == EPartyControlMode::Human) Plan.bReady = false;
                ++Checkpoint.PlanRevision;
            }
        }
        Member = MoveTemp(Candidate);
    }
    OutError = FText::GetEmpty();
    return true;
}

bool RunContentMigration::RemoveDeletedSkills(URunSaveGame& Save, FText& OutError)
{
    RemoveRetiredSkillEffects(Save);
    for (FRunPartyMember& Member : Save.Party)
    {
        const int32 Removed = Member.Skills.RemoveAll([](const FSoftObjectPath& Path) { return IsRemovedSkill(Path); });
        if (Removed > 0 && Member.bHasSkillLoadout && !RestoreUnarmedFallback(Member.Skills, OutError)) return false;
    }
    FCombatCheckpointData& Checkpoint = Save.CombatCheckpoint;
    bool bCheckpointChanged = false;
    for (FCombatCheckpointUnit& Unit : Checkpoint.Units)
    {
        bCheckpointChanged |= RemoveRetiredControl(Unit, Checkpoint.RoundPlans);
        if (Unit.Skills.RemoveAll([](const FSoftObjectPath& Path) { return IsRemovedSkill(Path); }) == 0) continue;
        if (!RestoreUnarmedFallback(Unit.Skills, OutError)) return false;
        bCheckpointChanged = true;
        // Refresh default metadata after removing its skill; shared ability assets remain available.
        // 스킬 제거 후 기본 메타데이터를 갱신하며 공유 Ability 에셋은 유지합니다.
        const USkillDefinitionDataAsset* First = Unit.Skills.IsEmpty() ? nullptr : Cast<USkillDefinitionDataAsset>(Unit.Skills[0].TryLoad());
        Unit.DefaultAttackAbility = First ? FSoftObjectPath(First->AbilityClass.Get()) : FSoftObjectPath();
    }
    for (FPartySnapshotMember& Member : Checkpoint.OpponentSnapshot.Members) bCheckpointChanged |= RemoveDeletedSkillIds(Member.SkillIds);
    for (FCombatCheckpointRoundPlan& Plan : Checkpoint.RoundPlans)
    {
        if (!IsRemovedSkillId(Plan.Command.SkillId)) continue;
        // Cancel only the deleted skill reservation before any cost is paid, preserving independent movement.
        // 비용 차감 전에 삭제 스킬 예약만 취소하며 독립된 이동 예약은 보존합니다.
        Plan.Command = FCombatRoundCommand();
        Plan.Command.UnitId = Plan.UnitId;
        const FCombatCheckpointUnit* Unit = Checkpoint.Units.FindByPredicate([&Plan](const FCombatCheckpointUnit& Saved) { return Saved.RoundUnitId == Plan.UnitId; });
        if (Unit && !Unit->bDead && Unit->Team == ETeam::Player && Unit->PartyControlMode == EPartyControlMode::Human) Plan.bReady = false;
        bCheckpointChanged = true;
    }
    if (bCheckpointChanged && Checkpoint.SchemaVersion == 3)
    {
        OutError = NSLOCTEXT("RunContentMigration", "PlanRevision", "저장된 전투 준비 계획을 갱신할 수 없습니다. 원본 저장을 유지합니다.");
        if (Checkpoint.PlanRevision < 1 || Checkpoint.PlanRevision >= MAX_int32 - 1) return false;
        ++Checkpoint.PlanRevision;
    }
    FRunSkillShopState& Shop = Save.SkillShopState;
    const bool bHadCatalog = !Shop.Catalog.IsEmpty();
    const int32 RemovedOffers = Shop.Offers.RemoveAll([](const FRunSkillShopOffer& Offer) { return IsRemovedSkill(Offer.Skill); });
    const int32 RemovedCandidates = Shop.Catalog.RemoveAll([](const FRunSkillShopOffer& Offer) { return IsRemovedSkill(Offer.Skill); });
    if (RemovedOffers > 0 || RemovedCandidates > 0)
    {
        OutError = NSLOCTEXT("RunContentMigration", "ShopRepair", "삭제된 스킬 상품을 현재 상점 후보로 교체할 수 없습니다. 원본 저장을 유지합니다.");
        if (Shop.SchemaVersion != 1) return false;
    }
    if (bHadCatalog && (RemovedOffers > 0 || RemovedCandidates > 0))
    {
        if (Shop.Revision <= 0 || Shop.Revision == MAX_int32) return false;
        if (RemovedOffers > 0)
        {
            const int32 ReplacementCount = URunEncounterPoolDataAsset::GetSkillShopOfferCount(Shop) - Shop.Offers.Num();
            if (ReplacementCount < 0) return false;
            TArray<FGameplayTagWeightedCandidate> Candidates;
            for (const FRunSkillShopOffer& Offer : Shop.Catalog)
            {
                FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
                Candidate.Tags = Offer.Tags;
                Candidate.BaseWeight = Shop.Offers.ContainsByPredicate([&Offer](const FRunSkillShopOffer& Existing) { return Existing.Skill == Offer.Skill; }) ? 0.0f : Offer.BaseWeight;
            }
            // The same original save selects the same replacement without charging or rerolling retained offers.
            // 같은 원본 저장은 비용 차감이나 남은 상품 리롤 없이 동일한 대체 상품을 선택합니다.
            FRandomStream Random(static_cast<int32>(HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Shop.Revision))));
            TArray<int32> Selected;
            if (ReplacementCount > 0 && !GameplayTagCandidateSelection::Select(Candidates, Shop.Query, ReplacementCount, false, Random, Selected)) return false;
            for (int32 Index : Selected)
            {
                FRunSkillShopOffer Offer = Shop.Catalog[Index];
                Offer.OfferId = FName(*FString::Printf(TEXT("SkillMigration_%s_%d_%d"), *Save.Identity.RunId.ToString(EGuidFormats::Digits), Shop.Revision, Index));
                if (Shop.Offers.ContainsByPredicate([&Offer](const FRunSkillShopOffer& Existing) { return Existing.OfferId == Offer.OfferId; })) return false;
                Shop.Offers.Add(MoveTemp(Offer));
            }
        }
        ++Shop.Revision;
    }
    OutError = FText::GetEmpty();
    return true;
}
