#include "Game/Run/RunTownServices.h"

#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunWeaponSkillRules.h"

namespace
{
    bool GrantStarterKits(URunSaveGame& Save, FText& OutError)
    {
        FGameplayTagContainer Required;
        Required.AddTag(RunItemCatalog::GetCommonTag());
        Required.AddTag(RunItemCatalog::GetEquipmentTag());
        Required.AddTag(RunItemShopCatalog::ResolveRarityTag(TEXT("흰색")));
        const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchAllTags(Required);
        const FRunItemShopState& Shop = Save.ItemShopState;
        for (FRunPartyMember& Member : Save.Party)
        {
            if (!Member.bCreated) continue;
            OutError = FText::FromString(TEXT("파티원의 장비 정보를 확인할 수 없습니다."));
            if (Member.Equipment.Revision == MAX_int32 || !RunEquipmentRules::Validate(Member, OutError)) return false;

            // Independent streams preserve the same picks after a failed checkpoint write.
            // 저장 실패 후에도 같은 장비를 받도록 캐릭터마다 독립적인 난수열을 사용합니다.
            const uint32 Seed = HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Member.CharacterId));
            FRandomStream Random(static_cast<int32>(Seed));
            TArray<int32> Picks;
            if (!RunItemRarityProbabilities::Select(Shop.Catalog, Shop.RarityProbabilities, Query, RunTownServices::StarterItemCount, true,
                Random, Picks, OutError, &Save.WeaponSkillRules, true)) return false;
            for (const int32 Pick : Picks)
            {
                FRunItemDefinition Reward;
                if (!RunWeaponSkillRules::Generate(Shop.Catalog[Pick], Save.WeaponSkillRules, Random, Reward, OutError)) return false;
                Member.Items.Add(MoveTemp(Reward));
            }
            ++Member.Equipment.Revision;
        }
        Save.TargetRun.bStarterKitClaimed = true;
        return true;
    }
}

int32 RunTownServices::Price(ETownService Service, int32 Visit)
{
    if (Visit < 1 || Visit > FRunTargetState::MaxRouteNodeCount / 2) return 0;
    switch (Service)
    {
        case ETownService::Rest:
        case ETownService::Meditation: return Visit;
        case ETownService::Treatment: return 5 * Visit;
        default: return 0;
    }
}

RunTownServices::FRecovery RunTownServices::Recovery(ETownService Service, const FRunPartyMember& Member, float MaxHP, float MaxMP)
{
    const float MissingHP = FMath::Max(0.f, MaxHP - Member.CurrentHP);
    const float MissingMP = FMath::Max(0.f, MaxMP - Member.CurrentMP);
    switch (Service)
    {
        case ETownService::Rest: return {FMath::Min(MissingHP, MaxHP * 0.1f), FMath::Min(MissingMP, MaxMP * 0.1f)};
        case ETownService::Meditation: return {0.f, MissingMP};
        case ETownService::Treatment: return {MissingHP, 0.f};
        default: return {};
    }
}

bool RunTownServices::Validate(const URunSaveGame& Save, FText& OutError)
{
    const FRunTargetState& State = Save.TargetRun;
    if (!State.bStarterKitClaimed && State.InnVisit == 0
        && State.InnGuests.IsEmpty()) return true;
    OutError = FText::FromString(TEXT("저장한 마을 시설 이용 기록이 올바르지 않습니다."));
    if (!State.IsTownRun() || State.InnVisit < 0
        || State.InnVisit > VisitNumber(Save.CompletedNodes.Num())
        || (State.InnVisit == 0) != State.InnGuests.IsEmpty()
        || State.InnGuests.Num() > Save.Party.Num()) return false;
    TSet<FGuid> Seen;
    for (const FGuid& Id : State.InnGuests)
    {
        if (!Id.IsValid() || Seen.Contains(Id)
            || !Save.Party.ContainsByPredicate([Id](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == Id; })) return false;
        Seen.Add(Id);
    }
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::UseTownService(const FRunAccountId& AccountId, const FRunTownServiceCommand& Command, FText& OutError)
{
    const int32 Visit = RunTownServices::VisitNumber(CompletedNodes.Num());
    OutError = FText::FromString(TEXT("현재 마을에서만 이용할 수 있습니다."));
    if (!IsTargetRun() || Phase != ERunPhase::EncounterChoice
        || !EncounterProgress.IsTownVisit() || Command.Visit != Visit
        || Command.TownTag != EncounterProgress.TownTag
        || !RunTownLayout::MatchesVisit(TargetRun, CompletedNodes.Num(), EncounterProgress)) return false;
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    if (Command.Service == ETownService::StarterKit)
    {
        OutError = FText::FromString(TEXT("첫 마을의 촌장에게만 받을 수 있습니다."));
        if (Visit != 1 || Command.TownTag != RunTownLayout::GetBasicTownTag()) return false;
        OutError = FText::FromString(TEXT("초보자 지원 세트를 이미 받았습니다."));
        if (TargetRun.bStarterKitClaimed) return false;
        TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
        if (!GrantStarterKits(*Save, OutError)) return false;
        return CommitSaveCandidate(Save.Get(), OutError);
    }

    OutError = FText::FromString(TEXT("이 마을에서는 이미 여관을 이용했습니다."));
    if (TargetRun.HasUsedInn(Command.CharacterId, Visit)) return false;
    const int32 Cost = RunTownServices::Price(Command.Service, Visit);
    const int32 Index = PartyMembers.IndexOfByPredicate([&Command](const FRunPartyMember& Member) { return Member.CharacterId == Command.CharacterId; });
    OutError = FText::FromString(TEXT("여관을 이용할 수 없습니다."));
    if (Cost <= 0 || Index == INDEX_NONE) return false;
    const FRunPartyMember& Guest = PartyMembers[Index];
    if (!FMath::IsFinite(Guest.CurrentMP) || Guest.CurrentMP < 0.f) return false;
    FProfessionDefinition Profession;
    if (!ResolveMemberProfession(Guest, Profession, OutError)) return false;
    const auto Amount = RunTownServices::Recovery(Command.Service, Guest, Profession.MaxHP, Profession.MaxMP);
    OutError = FText::FromString(TEXT("회복할 수 있는 생명력이나 마나가 없습니다."));
    if (!Amount.HasEffect()) return false;
    OutError = FText::FromString(TEXT("골드가 부족합니다."));
    if (Guest.Gold < Cost) return false;

    // Charge the guest and record the visit in the same checkpoint as the healing.
    // 같은 체크포인트에 이용자의 결제와 회복, 여관 이용 기록을 함께 저장합니다.
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember& Updated = Save->Party[Index];
    Updated.Gold -= Cost;
    if (Amount.HP > 0.f) Updated.CurrentHP = FMath::Min(Guest.CurrentHP + Amount.HP, Profession.MaxHP);
    if (Amount.MP > 0.f) Updated.CurrentMP = FMath::Min(Guest.CurrentMP + Amount.MP, static_cast<float>(Profession.MaxMP));
    if (Save->TargetRun.InnVisit != Visit) Save->TargetRun.InnGuests.Reset();
    Save->TargetRun.InnVisit = Visit;
    Save->TargetRun.InnGuests.Add(Command.CharacterId);
    return CommitSaveCandidate(Save.Get(), OutError);
}
