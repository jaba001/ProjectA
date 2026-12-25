#include "Game/Run/RunTownEncounters.h"

#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "ProjectA.h"
#include "Types/GameplayTagCandidateSelection.h"
#include "Types/ProjectACsv.h"
#include "Types/ProjectARandom.h"

namespace
{
    using namespace RunTownEncounters;

    constexpr const TCHAR* EncountersFile = TEXT("TOWN_ENCOUNTERS.csv");
    constexpr const TCHAR* OptionsFile = TEXT("TOWN_ENCOUNTER_OPTIONS.csv");
    constexpr int32 DiceFaces = 6;

    struct FEncounterTable
    {
        TMap<FGameplayTag, FEncounter> Towns;

        FEncounterTable()
        {
            LoadEncounters();
            LoadOptions();
            for (auto It = Towns.CreateIterator(); It; ++It)
            {
                if (!It->Value.Options.IsEmpty()) continue;
                UE_LOG(LogProjectA, Error, TEXT("마을 인카운터의 선택지가 없습니다. %s"), *It->Key.ToString());
                It.RemoveCurrent();
            }
        }

        void LoadEncounters()
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(EncountersFile, Text))
            {
                UE_LOG(LogProjectA, Error, TEXT("마을 인카운터 표를 읽을 수 없습니다."));
                return;
            }
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] = {TEXT("마을 태그"), TEXT("이름"), TEXT("방식"), TEXT("방문당 횟수"), TEXT("대상"), TEXT("실행 문구"), TEXT("확인 문구"), TEXT("안내")};
            if (!ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("%s의 열 이름과 순서를 확인하세요."), EncountersFile);
                return;
            }
            const TMap<FString, EMode> Modes = {{TEXT("선택"), EMode::Choose}, {TEXT("뽑기"), EMode::Draw}, {TEXT("내기"), EMode::Wager}};
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                const bool bColumns = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers));
                const EMode* Mode = bColumns ? Modes.Find(Row[2]) : nullptr;
                FEncounter Encounter;
                if (bColumns) Encounter.TownTag = FGameplayTag::RequestGameplayTag(FName(Row[0]), false);
                if (!Mode || !Encounter.TownTag.IsValid()
                    || Towns.Contains(Encounter.TownTag)
                    || !ProjectACsv::ParseUnsignedInt(Row[3], Encounter.Uses) || Encounter.Uses < 1
                    || (FCString::Strcmp(Row[4], TEXT("본인")) != 0 && FCString::Strcmp(Row[4], TEXT("파티")) != 0 && FCString::Strcmp(Row[4], TEXT("두 명")) != 0))
                {
                    UE_LOG(LogProjectA, Error, TEXT("%s %d행을 확인하세요."), EncountersFile, Index + 1);
                    continue;
                }
                Encounter.Name = FText::FromString(Row[1]);
                Encounter.Mode = *Mode;
                Encounter.bPairTarget = FCString::Strcmp(Row[4], TEXT("두 명")) == 0;
                Encounter.bPartyTarget = Encounter.bPairTarget || FCString::Strcmp(Row[4], TEXT("파티")) == 0;
                Encounter.ActionLabel = FText::FromString(Row[5]);
                Encounter.ConfirmLabel = FText::FromString(Row[6]);
                Encounter.Guide = FText::FromString(Row[7]);
                Towns.Add(Encounter.TownTag, MoveTemp(Encounter));
            }
        }

        static bool ParseInteger(const TCHAR* Text, int32& OutValue)
        {
            float Value = 0.f;
            if (!ProjectACsv::ParseDecimalFloat(Text, Value) || Value != FMath::RoundToFloat(Value) || FMath::Abs(Value) > 1000000.f) return false;
            OutValue = FMath::RoundToInt32(Value);
            return true;
        }

        void LoadOptions()
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(OptionsFile, Text))
            {
                UE_LOG(LogProjectA, Error, TEXT("마을 인카운터 선택지 표를 읽을 수 없습니다."));
                return;
            }
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("선택지 ID"), TEXT("마을 태그"), TEXT("이름"), TEXT("설명"), TEXT("가중치"), TEXT("힘"), TEXT("민첩"), TEXT("지능"),
                TEXT("최대 HP"), TEXT("중독"), TEXT("HP 회복"), TEXT("MP 전부 회복"), TEXT("골드"), TEXT("장비 등급"), TEXT("효과 태그"), TEXT("당첨 눈")
            };
            if (!ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("%s의 열 이름과 순서를 확인하세요."), OptionsFile);
                return;
            }
            TSet<FName> Seen;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                FOption Option;
                int32 RestoreMP = 0;
                FEncounter* Encounter = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers)) ? Towns.Find(FGameplayTag::RequestGameplayTag(FName(Row[1]), false)) : nullptr;
                bool bValid = Encounter != nullptr;
                if (bValid)
                {
                    Option.Id = FName(Row[0]);
                    int32* Values[] = {&Option.Strength, &Option.Agility, &Option.Intelligence, &Option.MaxHP, &Option.Poison, &Option.HealHP, &RestoreMP, &Option.Gold};
                    bValid = !Option.Id.IsNone() && !Seen.Contains(Option.Id) && ProjectACsv::ParseUnsignedFloat(Row[4], Option.Weight) && Option.Weight > 0.f;
                    for (int32 Column = 0; bValid && Column < static_cast<int32>(UE_ARRAY_COUNT(Values)); ++Column) bValid = ParseInteger(Row[Column + 5], *Values[Column]);
                    bValid = bValid && Option.Poison >= 0 && Option.HealHP >= 0 && Option.Gold >= 0;
                }
                if (bValid)
                {
                    TArray<FString> Parts;
                    FString(Row[13]).ParseIntoArray(Parts, TEXT("|"));
                    for (const FString& Part : Parts)
                    {
                        const FGameplayTag Rarity = RunItemShopCatalog::ResolveRarityTag(*Part);
                        bValid &= Rarity.IsValid();
                        Option.Rarities.Add(Rarity);
                    }
                    if (*Row[14])
                    {
                        Option.Effect = FGameplayTag::RequestGameplayTag(FName(Row[14]), false);
                        bValid &= RunTownEffects::Find(Option.Effect) != nullptr;
                    }
                    FString(Row[15]).ParseIntoArray(Parts, TEXT("|"));
                    for (const FString& Part : Parts)
                    {
                        int32 Face = 0;
                        bValid &= ProjectACsv::ParseUnsignedInt(Part, Face) && FMath::IsWithinInclusive(Face, 1, DiceFaces) && !Option.WinningFaces.Contains(Face);
                        Option.WinningFaces.Add(Face);
                    }
                    bValid &= (Encounter->Mode == EMode::Wager) != Option.WinningFaces.IsEmpty();
                    // Only a tie that acts in combat may be offered to two characters.
                    // 전투에서 이어지는 효과만 두 명에게 줄 수 있습니다.
                    if (bValid) bValid = Encounter->bPairTarget == (Option.Effect.IsValid() && RunTownEffects::Find(Option.Effect)->BondSpeed > 0.f);
                }
                if (!bValid)
                {
                    UE_LOG(LogProjectA, Error, TEXT("%s %d행을 확인하세요."), OptionsFile, Index + 1);
                    continue;
                }
                Option.Name = FText::FromString(Row[2]);
                Option.Description = FText::FromString(Row[3]);
                Option.bRestoreMP = RestoreMP != 0;
                Seen.Add(Option.Id);
                Encounter->Options.Add(MoveTemp(Option));
            }
        }
    };

    FRandomStream MakeUseStream(const URunSaveGame& Save, const FRunTownEncounterCommand& Command)
    {
        // The same use of the same Run always draws the same result, even after a failed write or a reload.
        // 같은 Run의 같은 회차는 저장 실패나 이어하기 뒤에도 항상 같은 결과를 뽑습니다.
        uint32 Seed = HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Command.CharacterId));
        Seed = HashCombine(Seed, HashCombine(GetTypeHash(Command.Visit), GetTypeHash(Command.ExpectedUses)));
        return FRandomStream(static_cast<int32>(HashCombine(Seed, GetTypeHash(Save.TargetRun.EncounterSeed))));
    }

    const FOption* DrawOption(const FEncounter& Encounter, FRandomStream& Random)
    {
        TArray<FGameplayTagWeightedCandidate> Candidates;
        for (const FOption& Option : Encounter.Options) Candidates.AddDefaulted_GetRef().BaseWeight = Option.Weight;
        TArray<int32> Picks;
        return GameplayTagCandidateSelection::Select(Candidates, FGameplayTagQuery(), 1, false, Random, Picks) && Picks.Num() == 1 ? &Encounter.Options[Picks[0]] : nullptr;
    }

    bool GrantEquipment(URunSaveGame& Save, FRunPartyMember& Member, const TArray<FGameplayTag>& Rarities, FRandomStream& Random, FText& OutName, FText& OutError)
    {
        OutError = FText::FromString(TEXT("장비를 넣을 가방 정보를 확인할 수 없습니다."));
        if (Member.Equipment.Revision == MAX_int32) return false;
        FGameplayTagContainer Required;
        Required.AddTag(RunItemCatalog::GetCommonTag());
        Required.AddTag(RunItemCatalog::GetEquipmentTag());
        Required.AddTag(Rarities[Random.RandRange(0, Rarities.Num() - 1)]);
        const FRunItemShopState& Shop = Save.ItemShopState;
        // Pick inside the drawn rarity, so the shop's rarity odds never reweight this reward.
        // 이미 정한 등급 안에서만 골라 상점의 등급 확률이 이 보상을 다시 바꾸지 않게 합니다.
        TArray<FGameplayTagWeightedCandidate> Candidates;
        for (const FRunItemDefinition& Item : Shop.Catalog)
        {
            FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
            Candidate.Tags = Item.Tags;
            Candidate.Tags.AddTag(Item.CatalogRarityTag);
            if (!RunWeaponSkillRules::CanGenerate(Item, Save.WeaponSkillRules)) Candidate.BaseWeight = 0.f;
        }
        TArray<int32> Picks;
        FRunItemDefinition Reward;
        OutError = FText::FromString(TEXT("지급할 장비를 찾을 수 없습니다."));
        if (!GameplayTagCandidateSelection::Select(Candidates, FGameplayTagQuery::MakeQuery_MatchAllTags(Required), 1, false, Random, Picks) || Picks.Num() != 1) return false;
        if (!RunWeaponSkillRules::Generate(Shop.Catalog[Picks[0]], Save.WeaponSkillRules, Random, Reward, OutError)) return false;
        OutName = Reward.DisplayName;
        Member.Items.Add(MoveTemp(Reward));
        ++Member.Equipment.Revision;
        return true;
    }

    bool AddGold(FRunPartyMember& Member, int32 Amount, FRunTownEncounterGuest& Guest, FText& OutError)
    {
        OutError = FText::FromString(TEXT("보유 골드가 최대값을 넘어 이용할 수 없습니다."));
        if (Amount > 0 && Member.Gold > MAX_int32 - Amount) return false;
        Member.Gold += Amount;
        Guest.LastGold += Amount;
        return true;
    }
}

float RunTownEncounters::FEncounter::GetChance(const FOption& Option) const
{
    float Total = 0.f;
    for (const FOption& Entry : Options) Total += Entry.Weight;
    return Total > 0.f ? Option.Weight / Total : 0.f;
}

const RunTownEncounters::FEncounter* RunTownEncounters::Find(FGameplayTag TownTag)
{
    static const FEncounterTable Table;
    return Table.Towns.Find(TownTag);
}

bool RunTownEncounters::IsSite(const FRunEncounterOffer& Offer)
{
    return Offer.GetResolvedTag().MatchesTag(FRunEncounterOffer::GetConsumableShopTag());
}

const RunTownEncounters::FEncounter* RunTownEncounters::FindAt(FGameplayTag TownTag, const FRunEncounterOffer& Offer)
{
    return IsSite(Offer) ? Find(TownTag) : nullptr;
}

int32 RunTownEncounters::GetUses(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit)
{
    if (State.Visit != Visit) return 0;
    if (!Encounter.bPartyTarget)
    {
        const FRunTownEncounterGuest* Guest = State.Guests.Find(CharacterId);
        return Guest ? Guest->Uses : 0;
    }
    int32 Total = 0;
    for (const auto& Guest : State.Guests) Total += Guest.Value.Uses;
    return Total;
}

RunTownEncounters::FStats RunTownEncounters::Preview(const FRunPartyMember& Member, const FOption& Option, const FStats& Current)
{
    FStats Result = Current;
    const FRunItemStatBonus Worn = RunEquipmentRules::StatBonuses(Member);
    const float Percent = FMath::Max(0.1f, 1.f + Worn.MaxHPPercent / 100.f);
    float LostMP = 0.f;
    if (Option.Effect.IsValid())
    {
        // Equipment the new class cannot wear takes its bonuses along to the bag.
        // 새 전직이 착용할 수 없는 장비는 능력치 보너스와 함께 가방으로 옮겨집니다.
        FRunPartyMember After = Member;
        After.TownGrowth.Effects.AddTag(Option.Effect);
        FText Error;
        if (RunEquipmentRules::StowDisallowed(After, Error))
        {
            const FRunItemStatBonus Kept = RunEquipmentRules::StatBonuses(After);
            const RunTownEffects::FRule Town = RunTownEffects::Combine(Member.TownGrowth.Effects);
            const float KeptPercent = FMath::Max(0.1f, 1.f + Kept.MaxHPPercent / 100.f);
            Result.MaxHP = (Current.MaxHP / Town.MaxHPScale / Percent - Worn.MaxHP + Kept.MaxHP) * KeptPercent * Town.MaxHPScale;
            Result.Strength += (Kept.Strength - Worn.Strength) * Town.StatScale;
            Result.Agility += (Kept.Agility - Worn.Agility) * Town.StatScale;
            Result.Intelligence += (Kept.Intelligence - Worn.Intelligence) * Town.StatScale;
            LostMP = Worn.MaxMP - Kept.MaxMP;
        }
    }
    Result.MaxHP = FMath::RoundToFloat(Result.MaxHP + Option.MaxHP * Percent * RunTownEffects::Combine(Member.TownGrowth.Effects).MaxHPScale);
    Result.Strength = FMath::Max(0.f, Result.Strength + Option.Strength);
    Result.Agility = FMath::Max(1.f, Result.Agility + Option.Agility);
    if (Option.Intelligence != 0) Result.Intelligence = FMath::Max(FMath::Min(1.f, Current.Intelligence), Current.Intelligence + Option.Intelligence);
    if (Option.Effect.IsValid() && !Member.TownGrowth.Effects.HasTagExact(Option.Effect)) RunTownEffects::ApplyFinalStats(FGameplayTagContainer(Option.Effect), Result.MaxHP, Result.Strength, Result.Agility, Result.Intelligence);
    Result.HP = Current.MaxHP > 0.f && Option.MaxHP == 0 ? Current.HP * Result.MaxHP / Current.MaxHP : Current.HP + Result.MaxHP - Current.MaxHP;
    Result.MaxMP = FMath::Max(0.f, Current.MaxMP - LostMP + RunRecoveryRules::GetMaxMPValue(Result.Intelligence) - RunRecoveryRules::GetMaxMPValue(Current.Intelligence));
    return Result;
}

bool RunTownEncounters::Validate(const URunSaveGame& Save, FText& OutError)
{
    OutError = FText::FromString(TEXT("저장한 마을 인카운터 기록이 올바르지 않습니다."));
    const FRunTownEncounterState& State = Save.TargetRun.TownEncounter;
    for (const FRunPartyMember& Member : Save.Party)
    {
        if (!RunTownEffects::Validate(Member.TownGrowth)) return false;
        const FRunTownGrowth Empty;
        const bool bEmpty = !Member.TownGrowth.HasStats() && Member.TownGrowth.OpeningPoison == 0 && Member.TownGrowth.Effects.IsEmpty() && Member.TownGrowth.Bond == 0;
        if (!bEmpty && (!Member.bCreated || !Save.TargetRun.IsTownRun())) return false;
        int32 Tied = 0;
        for (const FRunPartyMember& Other : Save.Party) Tied += Other.TownGrowth.Bond == Member.TownGrowth.Bond ? 1 : 0;
        if (Member.TownGrowth.Bond != 0 && Tied != 2) return false;
    }
    if ((State.Visit == 0) != State.Guests.IsEmpty()) return false;
    if (State.Visit != 0
        && (!Save.TargetRun.IsTownRun()
            || State.Visit < 0
            || State.Visit > RunTownServices::VisitNumber(Save.CompletedNodes.Num()))) return false;
    for (const auto& [Id, Guest] : State.Guests)
    {
        if (!Id.IsValid() || Guest.Uses < 1
            || Guest.LastOption.IsNone()
            || !FMath::IsWithinInclusive(Guest.LastRoll, 0, DiceFaces)
            || !Save.Party.ContainsByPredicate([Id](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == Id; })) return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::UseTownEncounter(const FRunAccountId& AccountId, const FRunTownEncounterCommand& Command, FText& OutError)
{
    using namespace RunTownEncounters;
    const int32 Visit = RunTownServices::VisitNumber(CompletedNodes.Num());
    OutError = FText::FromString(TEXT("현재 마을에서만 이용할 수 있습니다."));
    if (!IsTargetRun() || Phase != ERunPhase::EncounterChoice
        || !EncounterProgress.IsTownVisit() || Command.Visit != Visit
        || Command.TownTag != EncounterProgress.TownTag
        || !RunTownLayout::MatchesVisit(TargetRun, CompletedNodes.Num(), EncounterProgress)) return false;
    const FEncounter* Encounter = Find(Command.TownTag);
    if (!Encounter || !CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;

    const int32 Used = GetUses(TargetRun.TownEncounter, *Encounter, Command.CharacterId, Visit);
    OutError = FText::FromString(TEXT("이 마을에서는 더 이용할 수 없습니다."));
    if (Used >= Encounter->Uses) return false;
    OutError = FText::FromString(TEXT("이용 기록이 바뀌었습니다. 다시 확인해 주세요."));
    if (Used != Command.ExpectedUses) return false;

    const FGuid TargetId = Encounter->bPartyTarget ? Command.TargetId : Command.CharacterId;
    const int32 Index = PartyMembers.IndexOfByPredicate([&TargetId](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == TargetId; });
    OutError = FText::FromString(TEXT("본인의 생존 캐릭터만 고를 수 있습니다."));
    if (Index == INDEX_NONE || PartyMembers[Index].OwnerAccountId != AccountId || PartyMembers[Index].CurrentHP == 0.f) return false;

    int32 PartnerIndex = INDEX_NONE;
    if (Encounter->bPairTarget)
    {
        PartnerIndex = PartyMembers.IndexOfByPredicate([&Command](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == Command.PartnerId; });
        OutError = FText::FromString(TEXT("살아 있는 본인 캐릭터 중 서로 다른 두 명을 골라야 합니다."));
        if (PartnerIndex == INDEX_NONE || PartnerIndex == Index
            || PartyMembers[PartnerIndex].OwnerAccountId != AccountId
            || PartyMembers[PartnerIndex].CurrentHP == 0.f) return false;
    }

    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    FRunPartyMember& Member = Save->Party[Index];
    FRandomStream Random = MakeUseStream(*Save, Command);
    const FOption* Option = Encounter->Mode == EMode::Draw ? DrawOption(*Encounter, Random) : Encounter->FindOption(Command.OptionId);
    OutError = FText::FromString(TEXT("고를 수 없는 선택지입니다."));
    if (!Option) return false;
    OutError = FText::FromString(TEXT("이미 가진 효과는 다시 받을 수 없습니다."));
    if (Option->Effect.IsValid() && Member.TownGrowth.Effects.HasTagExact(Option->Effect)) return false;
    OutError = FText::FromString(TEXT("이미 가진 전직과 함께 가질 수 없습니다."));
    if (Option->Effect.IsValid() && !RunTownEffects::CanReceive(Member.TownGrowth.Effects, Option->Effect)) return false;
    if (Option->Effect.IsValid() && RunTownEffects::Find(Option->Effect)->bOnePerParty)
    {
        OutError = FText::FromString(TEXT("파티에 이미 이 효과를 가진 캐릭터가 있습니다."));
        if (Save->Party.ContainsByPredicate([Option](const FRunPartyMember& Other) { return Other.TownGrowth.Effects.HasTagExact(Option->Effect); })) return false;
    }

    FRunTownEncounterState& State = Save->TargetRun.TownEncounter;
    if (State.Visit != Visit) State.Guests.Reset();
    State.Visit = Visit;
    if (PartnerIndex != INDEX_NONE)
    {
        FRunPartyMember& Partner = Save->Party[PartnerIndex];
        OutError = FText::FromString(TEXT("이미 다른 사람과 이어져 있습니다."));
        if (!RunTownEffects::CanReceive(Partner.TownGrowth.Effects, Option->Effect)) return false;
        Partner.TownGrowth.Effects.AddTag(Option->Effect);
        Partner.TownGrowth.Zone = Visit;
        Partner.TownGrowth.Bond = Member.TownGrowth.Bond = Visit;
    }
    FRunTownEncounterGuest& Guest = State.Guests.FindOrAdd(Command.CharacterId);
    ++Guest.Uses;
    Guest.LastOption = Option->Id;
    Guest.LastRoll = 0;
    Guest.LastGold = 0;
    Guest.LastItem = FText::GetEmpty();

    if (Encounter->Mode == EMode::Wager)
    {
        OutError = FText::FromString(TEXT("1G부터 보유 골드까지만 걸 수 있습니다."));
        if (Command.Wager < 1 || Command.Wager > Member.Gold) return false;
        // Every throw uses fresh entropy. Neither the wager nor earlier results change the odds.
        // 던질 때마다 새 난수를 쓰며 거는 금액이나 이전 결과는 확률에 영향을 주지 않습니다.
        Guest.LastRoll = FRandomStream(ProjectARandom::NewSeed()).RandRange(1, DiceFaces);
        if (!AddGold(Member, Option->WinningFaces.Contains(Guest.LastRoll) ? Command.Wager : -Command.Wager, Guest, OutError)) return false;
    }

    FProfessionDefinition Before;
    if (!ResolveMemberProfession(Member, Before, OutError)) return false;
    FRunTownGrowth& Growth = Member.TownGrowth;
    Growth.Strength += Option->Strength;
    Growth.Agility += Option->Agility;
    Growth.Intelligence += Option->Intelligence;
    Growth.MaxHP += Option->MaxHP;
    Growth.OpeningPoison += Option->Poison;
    if (Option->Effect.IsValid())
    {
        Growth.Effects.AddTag(Option->Effect);
        Growth.Zone = Visit;
        if (!RunEquipmentRules::StowDisallowed(Member, OutError)) return false;
    }
    FProfessionDefinition After;
    if (!RunTownEffects::Validate(Growth) || !ResolveMemberProfession(Member, After, OutError))
    {
        OutError = FText::FromString(TEXT("능력치가 한도를 벗어나 이용할 수 없습니다."));
        return false;
    }
    if (Member.CurrentHP > 0.f)
    {
        // Flat growth fills the added health; a multiplier keeps the current health ratio.
        // 고정 증가는 늘어난 만큼 현재 HP도 채우고 배율 효과는 현재 HP 비율을 유지합니다.
        const float HP = Option->MaxHP != 0 ? Member.CurrentHP + After.MaxHP - Before.MaxHP : Member.CurrentHP * After.MaxHP / Before.MaxHP;
        Member.CurrentHP = FMath::Clamp(HP, 1.f, After.MaxHP);
    }
    if (Member.CurrentMP > After.MaxMP) Member.CurrentMP = static_cast<float>(After.MaxMP);

    int32 Gold = Option->Gold;
    if (Option->HealHP > 0 || Option->bRestoreMP)
    {
        const float HP = Option->HealHP > 0 && RunTownEffects::CanRestoreHP(Member) ? FMath::Min<float>(Option->HealHP, After.MaxHP - Member.CurrentHP) : 0.f;
        const float MP = Option->bRestoreMP ? After.MaxMP - Member.CurrentMP : 0.f;
        if (HP <= 0.f && MP <= 0.f) Gold += UnusedRecoveryGold;
        if (HP > 0.f) Member.CurrentHP += HP;
        if (MP > 0.f) Member.CurrentMP += MP;
    }
    if (Gold > 0 && !AddGold(Member, Gold, Guest, OutError)) return false;
    if (!Option->Rarities.IsEmpty() && !GrantEquipment(*Save, Member, Option->Rarities, Random, Guest.LastItem, OutError)) return false;

    TArray<FName> Offered;
    for (const FOption& Entry : Encounter->Options) Offered.Add(Entry.Id);
    RunChoiceLog::Add(*Save, ERunChoiceKind::Service, Command.TownTag.GetTagName(), TargetId, Option->Id, MoveTemp(Offered), Guest.LastGold);
    return CommitSaveCandidate(Save.Get(), OutError);
}
