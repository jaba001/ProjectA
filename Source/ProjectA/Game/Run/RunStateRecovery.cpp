#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/World.h"
#include "Unit/UnitDataRules.h"

bool URunStateSubsystem::ConfigureRecoveryRun(URunSaveGame* Save, FText& OutError) const
{
    if (!Save || Save->TargetRun.SchemaVersion != 1) return false;
    // New Runs freeze potion values and start every character at maximum MP without combat consumables.
    // 새 Run은 물약 수치를 고정하고 전투용 소모품 없이 모든 캐릭터를 최대 MP로 시작합니다.
    FRunRecoveryState& Rules = Save->TargetRun.Recovery;
    Rules = FRunRecoveryState();
    Rules.SchemaVersion = RunRecoveryRules::PotionSchemaVersion;
    Rules.StartingQuantity = 0;
    if (!RunRecoveryRules::LoadPotionCatalog(Rules.Potions, OutError) || !RunRecoveryRules::ValidateState(Rules, OutError)) return false;
    const UPartyDefinitionDataAsset* Catalog = GetPartyCatalog();
    for (FRunPartyMember& Member : Save->Party)
    {
        Member.Consumables.Reset();
        Member.Potions.Reset();
        if (!Member.bCreated) continue;
        FProfessionDefinition Profession;
        if (!Catalog->ResolveProfession(Member.ClassId, Profession, OutError)) return false;
        Member.CurrentMP = static_cast<float>(Profession.MaxMP);
    }
    return true;
}

bool URunStateSubsystem::ValidateRecoverySave(const URunSaveGame* Save, FText& OutError) const
{
    if (!Save) return false;
    const FRunRecoveryState& Rules = Save->TargetRun.Recovery;
    if (Save->TargetRun.SchemaVersion == 0)
    {
        const FRunRecoveryState Empty;
        return FRunRecoveryState::StaticStruct()->CompareScriptStruct(&Rules, &Empty, 0) && !Save->Party.ContainsByPredicate([](const FRunPartyMember& Member) { return !Member.Consumables.IsEmpty() || !Member.Potions.IsEmpty(); });
    }
    if (!RunRecoveryRules::ValidateState(Rules, OutError)) return false;
    if (Rules.SchemaVersion == RunRecoveryRules::PotionSchemaVersion)
    {
        for (const FRunPartyMember& Member : Save->Party)
        {
            if (!Member.Consumables.IsEmpty()) return false;
            if (!Member.bCreated)
            {
                if (!Member.Potions.IsEmpty()) return false;
                continue;
            }
            if (!FMath::IsFinite(Member.CurrentMP) || Member.CurrentMP < 0.f || Member.CurrentMP > UnitDataRules::MaxStatValue || !RunRecoveryRules::ValidatePotionStacks(Rules, Member.Potions)) return false;
        }
        return true;
    }
    for (const FRunPartyMember& Member : Save->Party)
    {
        if (!Member.Potions.IsEmpty()) return false;
        if (!Member.bCreated)
        {
            if (!Member.Consumables.IsEmpty()) return false;
            continue;
        }
        if (Member.Consumables.Num() != 1 || !RunRecoveryRules::ValidateStacks(Member.Consumables, OutError)) return false;
        const FRunConsumableStack& Stack = Member.Consumables[0];
        if (Stack.ItemTag != Rules.ConsumableTag || Stack.Skill != Rules.HealingSkill) return false;
    }
    return true;
}

const FRunPartyMember* URunStateSubsystem::ResolveRecoveryActor(const FRunAccountId& AccountId, FGuid CharacterId, FText& OutError) const
{
    // Only the owner's directly controlled character may buy services or drink potions.
    // 본인이 직접 조작하는 캐릭터만 서비스를 구매하거나 물약을 마실 수 있습니다.
    const FRunPartyMember* Member = PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.bCreated && Candidate.CharacterId == CharacterId; });
    const FText Denied = FText::FromString(TEXT("본인이 직접 조작하는 캐릭터만 이용할 수 있습니다."));
    if (!Member
        || !URunIdentityLibrary::IsCharacterOwner(RunIdentity, PartyMembers, CharacterId, AccountId)
        || !FMath::IsFinite(Member->CurrentHP)
        || Member->CurrentHP < 0.f)
    {
        OutError = Denied;
        return nullptr;
    }
    if (bManagedRun)
    {
        EPartyControlMode Mode = EPartyControlMode::ServerAI;
        if (!URunParticipationLibrary::ResolveControlMode(Participation, RunIdentity, PartyMembers, CharacterId, Mode, OutError)) return nullptr;
        if (Mode == EPartyControlMode::Human) return Member;
    }
    else
    {
        int32 PlayerSlot = INDEX_NONE;
        if (!URunParticipationLibrary::ResolveStandalonePlayerSlot(PartyMembers, PlayerSlot, OutError)) return nullptr;
        if (Member->SlotIndex == PlayerSlot) return Member;
    }
    OutError = Denied;
    return nullptr;
}

bool URunStateSubsystem::PurchaseRecoveryOffer(const FRunAccountId& BuyerAccountId, FGuid CharacterId, FName OfferId, FText& OutError, int32 ExpectedRevision)
{
    OutError = NSLOCTEXT("RunStateRecoveryText", "M_19AFF7F8", "현재 회복 서비스를 구매할 수 없습니다.");
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun()
        || bManagedResumePending
        || !IsTargetRun()
        || Phase != ERunPhase::Shop
        || EncounterProgress.bCompleted) return false;
    const FRunEncounterOffer* Selected = EncounterProgress.FindSelectedOffer();
    const FRunRecoveryState& Rules = TargetRun.Recovery;
    if (!Selected
        || !Selected->IsService()
        || Rules.Revision <= 0
        || Rules.Revision == MAX_int32
        || ExpectedRevision != Rules.Revision
        || !RunRecoveryRules::ValidateState(Rules, OutError)) return false;
    const FGameplayTag Service = Selected->GetResolvedTag();
    const bool bConsumable = Service.MatchesTag(FRunEncounterOffer::GetConsumableShopTag());
    const bool bRevival = Service.MatchesTag(FRunEncounterOffer::GetRevivalTag());
    const bool bRecovery = Service.MatchesTag(FRunEncounterOffer::GetRecoveryTag());
    const bool bPotionShop = bConsumable && Rules.SchemaVersion == RunRecoveryRules::PotionSchemaVersion;
    const FRunPotionDefinition* Potion = bPotionShop ? RunRecoveryRules::FindPotion(Rules, OfferId) : nullptr;
    if ((!bConsumable && !bRevival && !bRecovery)
        || (bPotionShop ? !Potion : OfferId != Service.GetTagName()))
    {
        OutError = FText::FromString(TEXT("현재 상점에서 판매하지 않는 상품입니다."));
        return false;
    }
    const FRunPartyMember* Member = ResolveRecoveryActor(BuyerAccountId, CharacterId, OutError);
    if (!Member) return false;
    FProfessionDefinition Profession;
    if (!ResolveMemberProfession(*Member, Profession, OutError)) return false;
    // Profession lookup clears the error on success, so restore the generic rejection for the remaining checks.
    // 직업 조회가 성공하면 오류를 비우므로 남은 검사를 위해 일반 거절 메시지를 복원합니다.
    OutError = NSLOCTEXT("RunStateRecoveryText", "M_19AFF7F8", "현재 회복 서비스를 구매할 수 없습니다.");
    const int32 Price = Potion ? Potion->Price : bConsumable ? Rules.ConsumablePrice : bRevival ? Rules.RevivalPrice : Rules.RecoveryPrice;
    if (Member->Gold < Price)
    {
        OutError = NSLOCTEXT("RunSkillShop", "InsufficientGold", "골드가 부족합니다.");
        return false;
    }
    if ((bRevival ? Member->CurrentHP != 0.f : Member->CurrentHP <= 0.f) || (bRecovery && Member->CurrentHP >= Profession.MaxHP)) return false;
    const bool bRestoresHP = bRecovery || (Potion && Potion->ItemTag != RunRecoveryRules::GetManaPotionTag());
    if (bRestoresHP && !RunTownEffects::CanRestoreHP(*Member))
    {
        OutError = FText::FromString(TEXT("뱀파이어는 흡혈로만 HP를 회복합니다."));
        return false;
    }
    if (Potion)
    {
        const FRunPotionStack* Owned = Member->Potions.FindByPredicate([Potion](const FRunPotionStack& Stack) { return Stack.PotionId == Potion->PotionId; });
        if (Owned ? Owned->Quantity >= RunRecoveryRules::MaximumQuantity : Member->Potions.Num() >= RunRecoveryRules::MaximumPotionTypes) return false;
    }
    else if (bConsumable)
    {
        const FRunConsumableStack* Owned = Member->Consumables.FindByPredicate([&Rules](const FRunConsumableStack& Stack) { return Stack.ItemTag == Rules.ConsumableTag && Stack.Skill == Rules.HealingSkill; });
        if (!Owned || Owned->Quantity >= RunRecoveryRules::MaximumQuantity) return false;
    }
    // Persist the complete candidate first, so rejected writes and repeated revisions change nothing.
    // 완성된 후보를 먼저 저장하여 저장 실패와 중복 revision 요청이 상태를 바꾸지 않도록 합니다.
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* Purchased = Save->Party.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
    if (!Purchased) return false;
    Purchased->Gold -= Price;
    if (Potion)
    {
        FRunPotionStack* Stack = Purchased->Potions.FindByPredicate([Potion](const FRunPotionStack& Candidate) { return Candidate.PotionId == Potion->PotionId; });
        if (!Stack)
        {
            Stack = &Purchased->Potions.AddDefaulted_GetRef();
            Stack->PotionId = Potion->PotionId;
        }
        ++Stack->Quantity;
    }
    else if (bConsumable)
    {
        FRunConsumableStack* Stack = Purchased->Consumables.FindByPredicate([&Rules](const FRunConsumableStack& Candidate) { return Candidate.ItemTag == Rules.ConsumableTag && Candidate.Skill == Rules.HealingSkill; });
        if (!Stack) return false;
        ++Stack->Quantity;
    }
    else Purchased->CurrentHP = bRevival ? Profession.MaxHP * Rules.RevivalFraction : FMath::Min(Profession.MaxHP, Purchased->CurrentHP + Rules.RecoveryHP);
    RunChoiceLog::Add(*Save, ERunChoiceKind::Service, Selected->EncounterId, CharacterId, OfferId, {}, -Price);
    ++Save->TargetRun.Recovery.Revision;
    if (!CommitSaveCandidate(Save.Get(), OutError)) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::CanUsePotions() const
{
    // Potions are bag items used only between combats.
    // 물약은 전투 사이에만 가방에서 사용합니다.
    return IsTargetRun() && TargetRun.Recovery.SchemaVersion == RunRecoveryRules::PotionSchemaVersion && (Phase == ERunPhase::Map || Phase == ERunPhase::EncounterChoice || Phase == ERunPhase::Shop);
}

bool URunStateSubsystem::UsePotion(const FRunAccountId& AccountId, FGuid CharacterId, FName PotionId, FText& OutError, int32 ExpectedRevision)
{
    OutError = NSLOCTEXT("RunStateRecoveryText", "PotionUnavailable", "지금은 물약을 사용할 수 없습니다.");
    if ((GetWorld() && GetWorld()->GetNetMode() == NM_Client)
        || !CanMutateManagedRun()
        || bManagedResumePending
        || !CanUsePotions()) return false;
    const FRunRecoveryState& Rules = TargetRun.Recovery;
    const FRunPotionDefinition* Potion = RunRecoveryRules::FindPotion(Rules, PotionId);
    if (!Potion
        || Rules.Revision == MAX_int32
        || ExpectedRevision != Rules.Revision
        || !RunRecoveryRules::ValidateState(Rules, OutError)) return false;
    const FRunPartyMember* Member = ResolveRecoveryActor(AccountId, CharacterId, OutError);
    if (!Member) return false;
    const FRunPotionStack* Owned = Member->Potions.FindByPredicate([PotionId](const FRunPotionStack& Stack) { return Stack.PotionId == PotionId; });
    if (!Owned || Owned->Quantity <= 0)
    {
        OutError = FText::FromString(TEXT("가방에 해당 물약이 없습니다."));
        return false;
    }
    if (Member->CurrentHP <= 0.f)
    {
        OutError = NSLOCTEXT("RunStateRecoveryText", "DeadPotion", "사망한 캐릭터는 물약을 사용할 수 없습니다.");
        return false;
    }
    FProfessionDefinition Profession;
    if (!ResolveMemberProfession(*Member, Profession, OutError)) return false;
    const bool bMana = Potion->ItemTag == RunRecoveryRules::GetManaPotionTag();
    if (!bMana && !RunTownEffects::CanRestoreHP(*Member))
    {
        OutError = FText::FromString(TEXT("뱀파이어는 흡혈로만 HP를 회복합니다."));
        return false;
    }
    const float MaxMP = static_cast<float>(Profession.MaxMP);
    if (bMana ? Member->CurrentMP < 0.f || Member->CurrentMP >= MaxMP : Member->CurrentHP >= Profession.MaxHP)
    {
        OutError = FText::FromString(bMana ? TEXT("MP가 가득 차 있습니다.") : TEXT("HP가 가득 차 있습니다."));
        return false;
    }
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember* User = Save->Party.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId; });
    FRunPotionStack* Stack = User ? User->Potions.FindByPredicate([PotionId](const FRunPotionStack& Candidate) { return Candidate.PotionId == PotionId; }) : nullptr;
    if (!Stack)
    {
        OutError = FText::FromString(TEXT("물약 보유 수량을 확인할 수 없습니다."));
        return false;
    }
    if (bMana) User->CurrentMP = RunRecoveryRules::ApplyPotion(*Potion, User->CurrentMP, MaxMP);
    else User->CurrentHP = RunRecoveryRules::ApplyPotion(*Potion, User->CurrentHP, Profession.MaxHP);
    if (--Stack->Quantity == 0) User->Potions.RemoveAll([PotionId](const FRunPotionStack& Candidate) { return Candidate.PotionId == PotionId; });
    ++Save->TargetRun.Recovery.Revision;
    if (!CommitSaveCandidate(Save.Get(), OutError)) return false;
    OutError = FText::GetEmpty();
    return true;
}
