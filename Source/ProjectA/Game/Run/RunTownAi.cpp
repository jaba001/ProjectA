#include "Game/Run/RunTownAi.h"

#include "Combat/Round/CombatRoundTypes.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunBagItemRules.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownShops.h"
#include "ProjectA.h"
#include "Types/ProjectACsv.h"

namespace
{
    const TCHAR* AiRulesFile = TEXT("TOWN_AI_RULES.csv");

    struct FAiRuleEntry
    {
        const TCHAR* Name;
        float RunTownAi::FRules::* Value;
    };

    const FAiRuleEntry AiRuleEntries[] =
    {
        {TEXT("HP 목표"), &RunTownAi::FRules::HPGoal},
        {TEXT("MP 목표"), &RunTownAi::FRules::MPGoal},
        {TEXT("중독 뒤 남길 HP"), &RunTownAi::FRules::PoisonReserve},
        {TEXT("주 능력치"), &RunTownAi::FRules::MainStat},
        {TEXT("민첩"), &RunTownAi::FRules::Agility},
        {TEXT("최대 HP"), &RunTownAi::FRules::MaxHP},
        {TEXT("중독 피해"), &RunTownAi::FRules::PoisonDamage},
        {TEXT("회복"), &RunTownAi::FRules::Healing},
        {TEXT("골드"), &RunTownAi::FRules::Gold},
        {TEXT("장비"), &RunTownAi::FRules::Equipment},
        {TEXT("주는 피해"), &RunTownAi::FRules::Dealt},
        {TEXT("치명타"), &RunTownAi::FRules::Critical},
        {TEXT("흡혈"), &RunTownAi::FRules::Leech},
        {TEXT("충전 단축"), &RunTownAi::FRules::Charge},
        {TEXT("이동 속도"), &RunTownAi::FRules::MoveSpeed},
        {TEXT("시작 이동 속도"), &RunTownAi::FRules::OpeningSpeed},
        {TEXT("전투 골드"), &RunTownAi::FRules::RewardGold},
        {TEXT("이자"), &RunTownAi::FRules::Interest}
    };

    TOptional<RunTownAi::FRules> LoadAiRules()
    {
        static const TCHAR* Headers[] = {TEXT("항목"), TEXT("값"), TEXT("설명")};
        FString Text;
        const bool bRead = ProjectACsv::LoadDataCatalog(AiRulesFile, Text);
        const FCsvParser Parser(MoveTemp(Text));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        if (!bRead || !ProjectACsv::HasExactHeader(Rows, Headers) || Rows.Num() != UE_ARRAY_COUNT(AiRuleEntries) + 1)
        {
            UE_LOG(LogProjectA, Error, TEXT("%s를 읽을 수 없거나 열·행 구성이 다릅니다. AI 동료는 마을에서 행동하지 않습니다."), AiRulesFile);
            return {};
        }
        RunTownAi::FRules Rules;
        for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(AiRuleEntries)); ++Index)
        {
            const TArray<const TCHAR*>& Row = Rows[Index + 1];
            // The first three entries are shares of a maximum.
            // 앞의 세 항목은 최대치에 대한 비율입니다.
            if (Row.Num() != UE_ARRAY_COUNT(Headers)
                || FCString::Strcmp(Row[0], AiRuleEntries[Index].Name) != 0
                || !ProjectACsv::ParseUnsignedFloat(Row[1], Rules.*AiRuleEntries[Index].Value)
                || (Index < 3 && Rules.*AiRuleEntries[Index].Value > 1.f))
            {
                UE_LOG(LogProjectA, Error, TEXT("%s %d행을 확인하세요. AI 동료는 마을에서 행동하지 않습니다."), AiRulesFile, Index + 2);
                return {};
            }
        }
        return Rules;
    }

    // Poison loses one stack each time it hurts, so its total is a triangular number.
    // 중독은 피해를 줄 때마다 한 중첩씩 줄어들므로 총 피해는 1부터 중첩까지의 합입니다.
    int32 AiPoisonTotal(int32 Stacks)
    {
        return Stacks * (Stacks + 1) / 2;
    }

    FString AiPercent(float Value, float Maximum)
    {
        return FString::Printf(TEXT("%d%%"), Maximum > 0.f ? FMath::RoundToInt32(Value / Maximum * 100.f) : 0);
    }
}

const RunTownAi::FRules* RunTownAi::GetRules()
{
    static const TOptional<FRules> Rules = LoadAiRules();
    return Rules.GetPtrOrNull();
}

float RunTownAi::ScoreOption(const FRules& Rules, const FRunPartyMember& Member, const RunTownEncounters::FOption& Option, int32 SkillCount, bool bCoop)
{
    const bool bMagic = RunBagItemRules::UsesMagic(Member);
    float Score = (bMagic ? Option.Intelligence : Option.Strength) * Rules.MainStat
        + Option.Agility * Rules.Agility
        + Option.MaxHP * Rules.MaxHP
        - AiPoisonTotal(Option.Poison) * Rules.PoisonDamage
        + (Option.HealHP > 0 || Option.bRestoreMP ? Rules.Healing : 0.f)
        + Option.Gold * Rules.Gold
        + (Option.Rarities.IsEmpty() ? 0.f : Rules.Equipment);
    if (!Option.Effect.IsValid()) return Score;

    static const FGameplayTag Class = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Class"));
    const RunTownEffects::FRule* Effect = RunTownEffects::Find(Option.Effect);
    // A character whose owner left keeps the build that owner made, without new permanent classes or curses.
    // 소유자가 떠난 캐릭터는 소유자가 만든 빌드를 유지하고 영구 전직이나 저주를 새로 받지 않습니다.
    if (!Effect || Effect->LessonSkill.IsValid() || Effect->IsTeaching()
        || Option.Effect.MatchesTag(Class)
        || Member.TownGrowth.Effects.HasTagExact(Option.Effect)
        || !RunTownEffects::CanReceive(Member.TownGrowth.Effects, Option.Effect)
        || (bCoop && Option.Effect.MatchesTag(RunTownEffects::GetConstraintTag()))) return 0.f;
    // These prices threaten survival or the build's own skills.
    // 생존이나 주력 스킬을 위협하는 대가는 받지 않습니다.
    if (Effect->Taken > 0.f || Effect->DrainPerSecond > 0.f || Effect->MaxHPScale < 1.f || Effect->SealSeconds > 0.f
        || Effect->bRandomTarget || Effect->bLeechOnly || Effect->bSpotlight
        || (Effect->bNoRepeat && SkillCount < 2)) return 0.f;
    const bool bRanged = bMagic || Member.Equipment.Slots.ContainsByPredicate([&Member](const FRunEquipmentSlot& Slot) { return Member.Items[Slot.ItemIndex].Tags.HasTag(EquipmentCombatRules::CommonBowTag); });
    Score += (Effect->Dealt + (bRanged ? Effect->FarDamage : 0.f)) * Rules.Dealt
        + (bMagic ? Effect->Intelligence : Effect->Strength) * Rules.MainStat
        + Effect->Agility * Rules.Agility
        + Effect->CriticalChance * Rules.Critical
        + Effect->Leech * Rules.Leech
        + (1.f - Effect->ChargeScale) * Rules.Charge
        + Effect->MoveSpeed * Rules.MoveSpeed
        + Effect->OpeningSpeed * Rules.OpeningSpeed
        + (Effect->RewardGoldScale - 1.f) * Rules.RewardGold
        + (Effect->InterestScale - 1.f) * Rules.Interest;
    return Score;
}

// One companion's errands before a departure. Each step changes the save candidate completely or not at all.
// 동료 한 명이 출발 전에 보는 볼일입니다. 각 단계는 저장 후보를 전부 바꾸거나 전혀 바꾸지 않습니다.
struct URunStateSubsystem::FCompanionTurn
{
    const URunStateSubsystem& Run;
    URunSaveGame& Save;
    const RunTownAi::FRules& Rules;
    const int32 Index;
    const bool bCoop;
    const int32 Visit;
    // Every action in order for the log; equipment is only counted in the line shown to people.
    // 로그에는 모든 행동을 순서대로 남기고 화면에 보여 줄 한 줄에서는 장비를 개수로 묶습니다.
    TArray<FString> Actions;
    TArray<FString> Highlights;
    int32 Equipped = 0;
    int32 Purchases = 0;
    int32 Sales = 0;
    int32 SaleGold = 0;
    RunTownShops::FCost Spent;

    FString Summary() const
    {
        TArray<FString> Parts = Highlights;
        if (Equipped > 0) Parts.Add(FString::Printf(TEXT("가방 장비 %d개 장착(더 좋은 장비)"), Equipped));
        if (Purchases > 0) Parts.Add(FString::Printf(TEXT("장비 %d개 구매 -%s(빈 부위·등급 향상)"), Purchases, *RunTownShops::CostText(Spent).ToString()));
        if (Sales > 0) Parts.Add(FString::Printf(TEXT("여분 장비 %d개 판매 +%dG"), Sales, SaleGold));
        return FString::Join(Parts, TEXT(" · "));
    }

    FRunPartyMember& Member() const { return Save.Party[Index]; }
    FGameplayTag Town() const { return Save.EncounterProgress.TownTag; }

    void Act()
    {
        UseEncounters();
        EquipFromBag();
        Recover();
        // Recovered health can make a poisonous draw affordable.
        // 회복한 뒤에는 중독이 있는 뽑기를 견딜 수 있습니다.
        UseEncounters();
        EquipFromBag();
        // Spoils the worn equipment already covers pay for the next upgrade.
        // 착용 장비가 이미 대신하는 전리품은 팔아 다음 장비를 사는 데 씁니다.
        SellSpares(MAX_int32);
        BuyEquipment();
        EquipFromBag();
    }

    // The copy that improves the build most, or the highest grade when none does.
    // 빌드를 가장 많이 개선하는 사본이며 개선되는 것이 없으면 등급이 가장 높은 사본입니다.
    int32 PickSpoil(TConstArrayView<FRunItemDefinition> Items) const
    {
        TOptional<FUpgrade> Best;
        int32 Picked = 0;
        for (int32 ItemIndex = 0; ItemIndex < Items.Num(); ++ItemIndex)
        {
            FUpgrade Candidate;
            if (TryUpgrade(Member(), Items[ItemIndex], Candidate))
            {
                if (!IsBetter(Candidate, Best)) continue;
                Best = MoveTemp(Candidate);
                Picked = ItemIndex;
            }
            else if (!Best && RunBagItemRules::GetGrade(Items[ItemIndex]) > RunBagItemRules::GetGrade(Items[Picked])) Picked = ItemIndex;
        }
        return Picked;
    }

    static FString ItemName(const FRunItemDefinition& Item)
    {
        return Item.DisplayName.ToString().Replace(TEXT("_"), TEXT(" "));
    }

private:
    void Highlight(const FString& Action)
    {
        Actions.Add(Action);
        Highlights.Add(Action);
    }

    struct FUpgrade
    {
        FRunPartyMember Result;
        TArray<FGuid> Replaced;
        FRunItemDefinition Item;
        int32 Gain = 0;
        int32 Cost = 0;
        // Shop offer, or none for equipment already in the bag.
        // 상점 상품이며 가방에 있던 장비면 비어 있습니다.
        FName ShopId;
        FName OfferId;
    };

    struct FInnPlan
    {
        FRunPartyMember Result;
        TArray<ETownService> Services;
        int32 Cost = 0;
    };

    TArray<FCombatRoundSkill> CollectSkills() const
    {
        TArray<FRunEquipmentVisual> Equipment;
        TArray<FCombatRoundSkill> Skills;
        TMap<FName, FSoftObjectPath> Assets;
        FText Error;
        if (!RunEquipmentRules::BuildVisuals(Member(), Equipment, Error, false) || !RunSkillPriority::Collect(Member(), Equipment, Skills, Assets, Error))
        {
            UE_LOG(LogProjectA, Warning, TEXT("[TownAi] %s의 스킬을 읽지 못했습니다. %s"), *Member().CharacterName.ToString(), *Error.ToString());
            Skills.Reset();
        }
        return Skills;
    }

    float Score(const RunTownEncounters::FEncounter& Encounter, const RunTownEncounters::FOption*& OutOption, int32 SkillCount) const
    {
        using namespace RunTownEncounters;
        OutOption = nullptr;
        float Best = 0.f;
        if (Encounter.Mode == EMode::Choose)
        {
            for (const FOption& Option : Encounter.Options)
            {
                const float Value = RunTownAi::ScoreOption(Rules, Member(), Option, SkillCount, bCoop);
                if (Value <= Best) continue;
                Best = Value;
                OutOption = &Option;
            }
            return Best;
        }
        int32 WorstPoison = 0;
        for (const FOption& Option : Encounter.Options)
        {
            Best += Encounter.GetChance(Option) * RunTownAi::ScoreOption(Rules, Member(), Option, SkillCount, bCoop);
            WorstPoison = FMath::Max(WorstPoison, Option.Poison);
        }
        if (WorstPoison == 0) return Best;
        FProfessionDefinition Stats;
        FText Error;
        const int32 Damage = AiPoisonTotal(Member().TownGrowth.OpeningPoison + WorstPoison);
        return Run.ResolveMemberProfession(Member(), Stats, Error) && Member().CurrentHP - Damage >= Stats.MaxHP * Rules.PoisonReserve ? Best : 0.f;
    }

    void UseEncounters()
    {
        using namespace RunTownEncounters;
        const FGameplayTagContainer Situation = MakeSituation(Save.TargetRun, Town(), Save.CompletedNodes.Num());
        TSet<FName> Failed;
        while (true)
        {
            const int32 SkillCount = CollectSkills().Num();
            const FEncounter* Chosen = nullptr;
            const FOption* ChosenOption = nullptr;
            float Best = 0.f;
            for (const FEncounter* Encounter : FindInTown(Town()))
            {
                // Party encounters are left to people, who may still pick a companion as the target. Companions never gamble.
                // 파티가 함께 쓰는 사건은 인간에게 맡기며 인간이 동료를 대상으로 고를 수는 있습니다. 동료는 내기를 하지 않습니다.
                if (Encounter->bPartyTarget || Encounter->bPairTarget
                    || Encounter->Mode == EMode::Wager || Encounter->Mode == EMode::Mirage
                    || Encounter->Mode == EMode::Spring
                    || Encounter->Mode == EMode::Exchange || Encounter->Mode == EMode::Forge
                    || Failed.Contains(Encounter->Id)
                    || GetRemaining(Save.TargetRun.TownEncounter, *Encounter, Member().CharacterId, Visit) < 1
                    || !MeetsTiming(*Encounter, Situation)
                    || !Encounter->StoryId.IsNone() || !IsOffered(*Encounter, Situation, Save.Party, Save.TargetRun.TownEncounter, Visit)
                    || !CanTarget(*Encounter, Member())) continue;
                const FOption* Option = nullptr;
                const float Value = Score(*Encounter, Option, SkillCount);
                if (Value <= Best) continue;
                Best = Value;
                Chosen = Encounter;
                ChosenOption = Option;
            }
            if (!Chosen) return;
            FRunTownEncounterCommand Command;
            Command.RequestId = FGuid::NewGuid();
            Command.EncounterId = Chosen->Id;
            Command.CharacterId = Command.TargetId = Member().CharacterId;
            Command.Visit = Visit;
            if (ChosenOption) Command.OptionId = ChosenOption->Id;
            Command.ExpectedUses = GetUses(Save.TargetRun.TownEncounter, *Chosen, Command.CharacterId, Visit);
            const FRunPartyMember Before = Member();
            FText Error;
            if (!Run.ApplyTownEncounter(Save, Before.OwnerAccountId, Command, Error))
            {
                Member() = Before;
                Failed.Add(Chosen->Id);
                UE_LOG(LogProjectA, Warning, TEXT("[TownAi] %s이(가) %s 사건을 이용하지 못했습니다. %s"), *Before.CharacterName.ToString(), *Chosen->Id.ToString(), *Error.ToString());
                continue;
            }
            const FRunTownEncounterRecord& Record = Save.TargetRun.TownEncounter.Records.Last();
            const FOption* Result = Chosen->FindOption(Record.OptionId);
            Highlight(FString::Printf(TEXT("%s: %s(%s)"), *Chosen->Name.ToString(), *Result->Name.ToString(), *(Record.Item.IsEmpty() ? Result->Description : Record.Item).ToString()));
        }
    }

    bool TryUpgrade(const FRunPartyMember& Owner, const FRunItemDefinition& Item, FUpgrade& Out) const
    {
        if (!RunBagItemRules::FindUpgrade(Owner, Item, Out.Result)) return false;
        int32 Previous = INDEX_NONE;
        for (const FRunEquipmentSlot& Slot : Owner.Equipment.Slots)
        {
            if (RunEquipmentRules::IsItemEquipped(Out.Result, Slot.ItemIndex)) continue;
            Previous = FMath::Max(Previous, RunBagItemRules::GetGrade(Owner.Items[Slot.ItemIndex]));
            Out.Replaced.AddUnique(Owner.Items[Slot.ItemIndex].ItemInstanceId);
        }
        Out.Item = Item;
        Out.Gain = RunBagItemRules::GetGrade(Item) - Previous;
        FText Error;
        return Run.ValidateEquipmentChange(Save, Out.Result, false, Error);
    }

    static bool IsBetter(const FUpgrade& Candidate, const TOptional<FUpgrade>& Best)
    {
        if (!Best || Candidate.Gain != Best->Gain) return !Best || Candidate.Gain > Best->Gain;
        if (Candidate.Cost != Best->Cost) return Candidate.Cost < Best->Cost;
        // At the same grade and price, take the piece that would replace the other one.
        // 등급과 가격이 같으면 상대 장비를 대신할 수 있는 쪽을 고릅니다.
        FRunPartyMember Unused;
        return RunBagItemRules::FindUpgrade(Best->Result, Candidate.Item, Unused);
    }

    static FString Reason(const FUpgrade& Upgrade)
    {
        if (Upgrade.Replaced.IsEmpty()) return TEXT("빈 부위");
        return Upgrade.Gain > 0 ? FString::Printf(TEXT("등급 +%d"), Upgrade.Gain) : TEXT("능력치 향상");
    }

    void EquipFromBag()
    {
        // Every swap raises a grade or a stat, so the bag size bounds the number of swaps that matter.
        // 교체할 때마다 등급이나 능력치가 오르므로 의미 있는 교체 횟수는 가방 크기를 넘지 않습니다.
        for (int32 Left = Member().Items.Num(); Left > 0; --Left)
        {
            TOptional<FUpgrade> Best;
            FString Name;
            for (int32 ItemIndex = 0; ItemIndex < Member().Items.Num(); ++ItemIndex)
            {
                if (RunEquipmentRules::IsItemEquipped(Member(), ItemIndex) || RunEquipmentRules::IsStartingOutfit(Member().Items[ItemIndex])) continue;
                FRunPartyMember Owner = Member();
                const FRunItemDefinition Item = Owner.Items[ItemIndex];
                FText Error;
                FUpgrade Candidate;
                if (!RunEquipmentRules::RemoveBagItem(Owner, ItemIndex, Error) || !TryUpgrade(Owner, Item, Candidate) || !IsBetter(Candidate, Best)) continue;
                Name = ItemName(Item);
                Best = MoveTemp(Candidate);
            }
            if (!Best) return;
            Actions.Add(FString::Printf(TEXT("%s 장착(%s)"), *Name, *Reason(*Best)));
            ++Equipped;
            Member() = MoveTemp(Best->Result);
        }
    }

    bool OpenShop(const FRunEncounterOffer& Offer)
    {
        FText Error;
        const bool bFirst = !Save.EncounterProgress.FindTownStock(Offer.EncounterId);
        Save.EncounterProgress.SelectedEncounterId = Offer.EncounterId;
        if (!OpenTownShopStock(Save, Offer, Error))
        {
            Save.EncounterProgress.SelectedEncounterId = NAME_None;
            UE_LOG(LogProjectA, Warning, TEXT("[TownAi] %s 상점을 열지 못했습니다. %s"), *Offer.EncounterId.ToString(), *Error.ToString());
            return false;
        }
        StashTownShopStock(Save);
        if (bFirst) RunChoiceLog::Add(Save, ERunChoiceKind::Stock, Offer.EncounterId, Member().CharacterId, NAME_None, RunChoiceLog::ItemStock(Save.ItemShopState.Offers));
        return true;
    }

    // An equipped item of the same slot already covers everything this one offers.
    // 같은 부위에 장착한 장비가 이 장비의 쓰임을 이미 모두 대신합니다.
    bool IsSpare(int32 ItemIndex) const
    {
        const FRunItemDefinition& Item = Member().Items[ItemIndex];
        if (RunEquipmentRules::IsItemEquipped(Member(), ItemIndex) || !RunItemSaleRules::GetLockReason(Item).IsEmpty()) return false;
        const FRunEquipmentProfile* Profile = URunEquipmentCatalog::Get().ResolveProfile(Item);
        return Profile && Member().Equipment.Slots.ContainsByPredicate([&](const FRunEquipmentSlot& Slot)
        {
            const FRunItemDefinition& Worn = Member().Items[Slot.ItemIndex];
            return Profile->AllowedSlots.HasTagExact(Slot.SlotTag)
                && RunBagItemRules::GetGrade(Worn) >= RunBagItemRules::GetGrade(Item)
                && !RunBagItemRules::HasAlternateUse(Item, Worn);
        });
    }

    // Sell until the purse holds this much gold; Only limits the sale to these copies.
    // 골드가 이만큼 모일 때까지 팔며 Only가 있으면 그 사본만 팝니다.
    void SellSpares(int32 GoldGoal, const TArray<FGuid>* Only = nullptr)
    {
        const FRunEncounterOffer* Shop = Save.EncounterProgress.Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsItemShop(); });
        bool bOpen = false;
        for (int32 ItemIndex = Member().Items.Num() - 1; Shop && ItemIndex >= 0 && Member().Gold < GoldGoal; --ItemIndex)
        {
            if ((Only && !Only->Contains(Member().Items[ItemIndex].ItemInstanceId)) || !IsSpare(ItemIndex)) continue;
            if (!bOpen && !OpenShop(*Shop)) return;
            bOpen = true;
            const FString Name = ItemName(Member().Items[ItemIndex]);
            const int32 Before = Member().Gold;
            if (!RunBagItemRules::SellSpare(Save, Member(), ItemIndex, Save.ItemShopState, Save.EncounterProgress)) continue;
            Actions.Add(FString::Printf(TEXT("%s 판매 +%dG(여분 장비)"), *Name, Member().Gold - Before));
            ++Sales;
            SaleGold += Member().Gold - Before;
        }
        Save.EncounterProgress.SelectedEncounterId = NAME_None;
    }

    void Recover()
    {
        FProfessionDefinition Stats;
        FText Error;
        if (!Run.ResolveMemberProfession(Member(), Stats, Error))
        {
            UE_LOG(LogProjectA, Warning, TEXT("[TownAi] 회복에 필요한 능력치를 읽지 못했습니다. %s"), *Error.ToString());
            return;
        }
        const bool bUsesMP = CollectSkills().ContainsByPredicate([](const FCombatRoundSkill& Skill) { return Skill.MPCost > 0; });
        // HP already traded for equipment cannot be healed back, so the goal stops at that limit.
        // 장비와 바꾼 HP는 다음 전투 전까지 회복할 수 없으므로 목표도 그 상한에서 멈춥니다.
        const float HPLimit = RunTownEffects::RecoveryLimit(Member(), Stats.MaxHP);
        const float HPGoal = RunTownEffects::CanRestoreHP(Member()) ? FMath::Min(Stats.MaxHP * Rules.HPGoal, HPLimit) : 0.f;
        const float MPGoal = bUsesMP ? Stats.MaxMP * Rules.MPGoal : 0.f;
        const float HPBefore = Member().CurrentHP;
        const float MPBefore = Member().CurrentMP;
        const auto Describe = [&]
        {
            FString Text;
            if (Member().CurrentHP > HPBefore) Text += FString::Printf(TEXT("HP %s→%s"), *AiPercent(HPBefore, Stats.MaxHP), *AiPercent(Member().CurrentHP, Stats.MaxHP));
            if (Member().CurrentMP > MPBefore) Text += FString::Printf(TEXT("%sMP %s→%s"), Text.IsEmpty() ? TEXT("") : TEXT(", "), *AiPercent(MPBefore, Stats.MaxMP), *AiPercent(Member().CurrentMP, Stats.MaxMP));
            return Text;
        };
        if (RunTownServices::IsHotSpring(Town()))
        {
            // Only the free first bath helps; later baths trade health for fire power.
            // 무료인 첫 입욕만 회복이며 이후 입욕은 체력을 화염 피해로 바꿉니다.
            const bool bHurt = (HPGoal > 0.f && HPBefore < HPLimit) || MPBefore < Stats.MaxMP;
            if (!bHurt || Save.TargetRun.BathCount(Member().CharacterId, Visit) > 0) return;
            FRunTownServiceCommand Bath;
            Bath.CharacterId = Member().CharacterId;
            Bath.TownTag = Town();
            Bath.Visit = Visit;
            Bath.Service = ETownService::HotSpring;
            if (RunTownServices::TakeBath(Save, Index, Stats, Bath, Error)) Highlight(FString::Printf(TEXT("온천 입욕 무료(%s)"), *Describe()));
            return;
        }
        if (HPBefore >= HPGoal && MPBefore >= MPGoal) return;

        TArray<FInnPlan> Plans;
        for (int32 Treatments = 0; Treatments <= 1; ++Treatments)
        {
            for (int32 Meditations = 0; Meditations <= 1; ++Meditations)
            {
                for (int32 Rests = 0; Rests <= 3; ++Rests)
                {
                    FInnPlan Plan;
                    for (int32 Count = 0; Count < Treatments; ++Count) Plan.Services.Add(ETownService::Treatment);
                    for (int32 Count = 0; Count < Meditations; ++Count) Plan.Services.Add(ETownService::Meditation);
                    for (int32 Count = 0; Count < Rests; ++Count) Plan.Services.Add(ETownService::Rest);
                    Plan.Result = Member();
                    Plan.Result.Gold = MAX_int32;
                    bool bUseful = !Plan.Services.IsEmpty();
                    for (const ETownService Service : Plan.Services) bUseful = bUseful && RunTownServices::UseInn(Plan.Result, Service, Stats, Error);
                    Plan.Cost = MAX_int32 - Plan.Result.Gold;
                    if (bUseful) Plans.Add(MoveTemp(Plan));
                }
            }
        }
        // How much of both goals a plan fills; health counts first because a companion with one HP must not fight.
        // 계획이 두 목표를 채우는 정도이며 HP가 1인 동료를 내보내지 않도록 체력을 먼저 봅니다.
        const auto Fill = [HPGoal, MPGoal](const FRunPartyMember& Guest)
        {
            return TPair<float, float>(FMath::Min(Guest.CurrentHP, HPGoal), FMath::Min(Guest.CurrentMP, MPGoal));
        };
        const auto FindPlan = [&](int32 Budget)
        {
            const FInnPlan* Best = nullptr;
            for (const FInnPlan& Plan : Plans)
            {
                if (Plan.Cost > Budget || !(Fill(Plan.Result) > Fill(Member()))) continue;
                const bool bFills = !Best || Fill(Plan.Result) > Fill(Best->Result);
                const bool bTied = Best && Fill(Plan.Result) == Fill(Best->Result);
                const bool bMore = bTied && Plan.Cost == Best->Cost && Plan.Result.CurrentHP + Plan.Result.CurrentMP > Best->Result.CurrentHP + Best->Result.CurrentMP;
                if (bFills || (bTied && Plan.Cost < Best->Cost) || bMore) Best = &Plan;
            }
            return Best;
        };
        const FInnPlan* Wanted = FindPlan(MAX_int32);
        if (Wanted && Member().Gold < Wanted->Cost) SellSpares(Wanted->Cost);
        const FInnPlan* Plan = FindPlan(Member().Gold);
        if (!Plan)
        {
            if (Wanted) Highlight(TEXT("회복 못 함(골드 부족)"));
            return;
        }
        FString Names;
        for (const ETownService Service : Plan->Services)
        {
            if (!RunTownServices::UseInn(Member(), Service, Stats, Error)) break;
            Names += (Names.IsEmpty() ? TEXT("") : TEXT("+")) + RunTownServices::FindInn(Service)->Name;
        }
        Highlight(FString::Printf(TEXT("여관 %s %dG(%s)"), *Names, Plan->Cost, *Describe()));
    }

    void BuyEquipment()
    {
        TArray<FRunEncounterOffer> Shops = Save.EncounterProgress.Offers.FilterByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsItemShop(); });
        Shops.RemoveAll([this](const FRunEncounterOffer& Shop) { return !OpenShop(Shop); });
        while (true)
        {
            FProfessionDefinition Stats;
            FText Error;
            if (!Run.ResolveMemberProfession(Member(), Stats, Error)) break;
            TOptional<FUpgrade> Best;
            for (const FRunEncounterOffer& Shop : Shops)
            {
                for (const FRunItemShopOffer& Offer : Save.EncounterProgress.FindTownStock(Shop.EncounterId)->Offers)
                {
                    const RunTownShops::FCost Cost = RunTownShops::GetCost(Town(), RunTownShops::Price(Offer.Item, Town()));
                    // Where health is the currency, only the part above the goal is spent.
                    // 체력으로 사는 마을에서는 목표를 넘는 체력만 씁니다.
                    if (Offer.bSold || !RunTownShops::CanPay(Member(), Cost)
                        || (Cost.HP > 0 && Member().CurrentHP - Cost.HP < Stats.MaxHP * Rules.HPGoal)) continue;
                    FRunPartyMember Buyer = Member();
                    RunTownShops::Pay(Buyer, Cost);
                    FUpgrade Candidate;
                    Candidate.Cost = Cost.Gold + Cost.HP;
                    // Swapping within one grade wastes gold that the next visit or its interest could use.
                    // 같은 등급끼리 바꾸면 다음 방문이나 이자에 쓸 골드를 낭비하므로 사지 않습니다.
                    if (!TryUpgrade(Buyer, RunTownShops::MakePurchase(Offer.Item, Cost), Candidate) || Candidate.Gain <= 0 || !IsBetter(Candidate, Best)) continue;
                    Candidate.ShopId = Shop.EncounterId;
                    Candidate.OfferId = Offer.OfferId;
                    Best = MoveTemp(Candidate);
                }
            }
            if (!Best || !OpenShop(*Shops.FindByPredicate([&Best](const FRunEncounterOffer& Shop) { return Shop.EncounterId == Best->ShopId; }))) break;
            const TArray<FName> Offered = RunChoiceLog::ItemStock(Save.ItemShopState.Offers);
            FRunItemShopOffer& Bought = *Save.ItemShopState.Offers.FindByPredicate([&Best](const FRunItemShopOffer& Offer) { return Offer.OfferId == Best->OfferId; });
            const RunTownShops::FCost Cost = RunTownShops::GetCost(Town(), RunTownShops::Price(Bought.Item, Town()));
            Bought.bSold = true;
            RunChoiceLog::Add(Save, ERunChoiceKind::Purchase, Best->ShopId, Member().CharacterId, RunChoiceLog::ItemKey(Bought.Item), Offered, -Cost.Gold);
            Actions.Add(FString::Printf(TEXT("%s 구매 %s(%s)"), *ItemName(Bought.Item), *RunTownShops::CostText(Cost).ToString(), *Reason(*Best)));
            ++Purchases;
            Spent.Gold += Cost.Gold;
            Spent.HP += Cost.HP;
            StashTownShopStock(Save);
            Member() = MoveTemp(Best->Result);
            // The gold of the old piece can pay for the next one.
            // 벗은 장비를 판 골드로 다음 장비를 살 수 있습니다.
            SellSpares(MAX_int32, &Best->Replaced);
        }
        Save.EncounterProgress.SelectedEncounterId = NAME_None;
    }
};

void URunStateSubsystem::ActTownCompanions(URunSaveGame& Save, TArray<FRunCompanionReport>& OutReports) const
{
    OutReports.Reset();
    const TArray<FGuid> Humans = GetHumanLoadoutCharacterIds();
    if (!IsTargetRun() || !UsesWeaponSkills() || !Save.EncounterProgress.IsTownVisit() || Humans.IsEmpty()) return;
    const bool bCompanions = Save.Party.ContainsByPredicate([&Humans](const FRunPartyMember& Member) { return Member.bCreated && !Humans.Contains(Member.CharacterId); });
    const RunTownAi::FRules* Rules = bCompanions ? RunTownAi::GetRules() : nullptr;
    if (!Rules) return;

    // Companions trade through the same shop code, so the people's open shop and stock step aside until they finish.
    // 동료도 같은 상점 코드를 쓰므로 인간이 보던 상점과 진열은 동료가 끝날 때까지 따로 보관합니다.
    const FRunItemShopState SharedShop = Save.ItemShopState;
    const FRunEncounterProgress SharedProgress = Save.EncounterProgress;
    for (int32 Index = 0; Index < Save.Party.Num(); ++Index)
    {
        const FRunPartyMember& Member = Save.Party[Index];
        if (!Member.bCreated || Humans.Contains(Member.CharacterId) || !Member.bHasSkillLoadout || !(Member.CurrentHP > 0.f)) continue;
        const FGuid CharacterId = Member.CharacterId;
        FRunPersonalState* State = Save.PersonalStates.FindByPredicate([&CharacterId](const FRunPersonalState& Entry) { return Entry.CharacterId == CharacterId; });
        Save.EncounterProgress.SelectedEncounterId = NAME_None;
        Save.EncounterProgress.bCompleted = false;
        Save.EncounterProgress.TownStocks = State ? State->Stocks : TArray<FRunTownShopStock>();
        FCompanionTurn Turn{*this, Save, *Rules, Index, RunPersonalRules::Uses(Save.Identity, Save.TargetRun), RunTownServices::VisitNumber(Save.CompletedNodes.Num())};
        Turn.Act();
        if (!State)
        {
            State = &Save.PersonalStates.AddDefaulted_GetRef();
            State->CharacterId = CharacterId;
        }
        State->Stocks = MoveTemp(Save.EncounterProgress.TownStocks);
        if (Turn.Actions.IsEmpty()) continue;
        FRunCompanionReport& Report = OutReports.AddDefaulted_GetRef();
        Report.CharacterId = CharacterId;
        const FString Name = Save.Party[Index].CharacterName.ToString();
        Report.Text = FText::FromString(FString::Printf(TEXT("%s - %s"), *Name, *Turn.Summary()));
        UE_LOG(LogProjectA, Log, TEXT("[TownAi] %s - %s"), *Name, *FString::Join(Turn.Actions, TEXT(" · ")));
    }
    // Pick after every companion finishes shopping so the final helmets and HP decide the assignment.
    // 모든 동료가 장보기를 마친 뒤 최종 투구와 HP를 기준으로 대상을 선택합니다.
    for (FRunPartyMember& Member : Save.Party)
    {
        if (!Member.bCreated
            || Humans.Contains(Member.CharacterId)
            || !Member.bHasSkillLoadout
            || Member.CurrentHP <= 0.f
            || Member.Equipment.Revision == MAX_int32) continue;
        const FGuid Ally = RunItemAiRules::ChooseCompanionAlly(Member, Save.Party);
        if (Ally == Member.Equipment.TacticAllyId) continue;
        Member.Equipment.TacticAllyId = Ally;
        ++Member.Equipment.Revision;
    }
    Save.ItemShopState = SharedShop;
    Save.EncounterProgress = SharedProgress;
}

void URunStateSubsystem::SettleCompanionSpoils(URunSaveGame& Save) const
{
    const int32 CombatIndex = Save.CompletedNodes.Num() - 1;
    const TArray<FGuid> Humans = GetHumanLoadoutCharacterIds();
    if (CombatIndex < 0 || !UsesWeaponSkills() || !UsesPersonalSpoils() || Humans.IsEmpty() || Save.TargetRun.IsLostCombat(CombatIndex)) return;
    const bool bQuest = CombatIndex % 2 == 0;
    const FPartySnapshot* Opponent = !bQuest && RunCombatRewards::AllowsPlunder(Save.TargetRun, CombatIndex) ? Save.TargetRun.FindPvpOpponent(CombatIndex) : nullptr;
    if (!bQuest && !Opponent) return;
    TArray<FRunMonsterDefinition> Roster;
    TArray<int32> GoldChoices;
    FText Error;
    if (bQuest && !RunPveDifficulty::Resolve(Save.TargetRun, CombatIndex, Roster, GoldChoices, Error))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[TownAi] 동료의 퀘스트 보상 규칙을 읽지 못했습니다. %s"), *Error.ToString());
        return;
    }
    const RunCombatRewards::FLootEncounter Encounter{Roster, RunPveDifficulty::GetSelectedTag(Save.TargetRun, CombatIndex)};
    const FName NodeId = Save.CompletedNodes.Last();
    // Picking a copy compares only grades and stats, so it works without the value table.
    // 사본을 고를 때는 등급과 능력치만 비교하므로 가치 표가 없어도 됩니다.
    const RunTownAi::FRules Unweighted;
    for (int32 Index = 0; Index < Save.Party.Num(); ++Index)
    {
        FRunPartyMember& Member = Save.Party[Index];
        if (!Member.bCreated || !Member.bHasSkillLoadout || Humans.Contains(Member.CharacterId)) continue;
        FRunPersonalState* State = Save.PersonalStates.FindByPredicate([&Member](const FRunPersonalState& Entry) { return Entry.CharacterId == Member.CharacterId; });
        // A character whose owner left on the result screen keeps the offer already drawn, and nothing more once it was claimed.
        // 결과 화면에서 소유자가 떠난 캐릭터는 이미 뽑은 보상을 그대로 받고, 수령을 마쳤다면 더 받지 않습니다.
        const bool bSavedOffer = State && State->Reward.NodeId == NodeId && State->Reward.HasItemChoices();
        if (bSavedOffer && !State->Reward.Claims.IsEmpty()) continue;
        FRunGoldRewardState Reward;
        if (bSavedOffer) Reward = State->Reward;
        else
        {
            // The draw depends only on the Run, the battle and the character, so retrying a failed save cannot change it.
            // Run·전투·캐릭터로만 뽑으므로 저장에 실패해 다시 시도해도 결과가 바뀌지 않습니다.
            uint32 Seed = HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Member.CharacterId));
            Seed = HashCombine(Seed, FCrc::StrCrc32(*NodeId.ToString().ToLower()));
            FRandomStream Random(static_cast<int32>(HashCombine(Seed, GetTypeHash(Save.TargetRun.EncounterSeed))));
            const bool bBuilt = bQuest
                ? RunCombatRewards::BuildLoot(NodeId, Save.ItemShopState, Save.WeaponSkillRules, GoldChoices, Encounter, Random, Reward, Error)
                    || RunCombatRewards::Build(NodeId, Save.ItemShopState, Save.WeaponSkillRules, GoldChoices, Random, Reward, Error)
                : RunCombatRewards::BuildPlunder(NodeId, Save.ItemShopState, Save.WeaponSkillRules, *Opponent, Random, Reward, Error);
            if (!bBuilt)
            {
                UE_LOG(LogProjectA, Warning, TEXT("[TownAi] %s의 전투 보상을 만들지 못했습니다. %s"), *Member.CharacterName.ToString(), *Error.ToString());
                continue;
            }
        }
        // A mirrored party leaves nothing to take.
        // 자기 파티의 복제 상대에게서는 약탈할 것이 없습니다.
        if (Reward.ItemChoices.IsEmpty()) continue;

        const bool bTakeAll = Reward.IsLoot();
        const FCompanionTurn Turn{*this, Save, Unweighted, Index, RunPersonalRules::Uses(Save.Identity, Save.TargetRun), 0};
        const int32 Picked = bTakeAll ? 0 : Turn.PickSpoil(Reward.ItemChoices);
        const int32 Gold = Reward.IsPlunder() ? 0 : FMath::Min(RunTownEffects::RewardGold(&Member, Reward.BonusGold), MAX_int32 - Member.Gold);
        const TArray<FName> Choices = RunChoiceLog::RewardChoices(Reward);
        TArray<FString> Names;
        Member.Gold += Gold;
        for (int32 Choice = Picked; Choice < (bTakeAll ? Choices.Num() : Picked + 1); ++Choice)
        {
            Member.Items.Add(Reward.ItemChoices[Choice]);
            Names.Add(FCompanionTurn::ItemName(Reward.ItemChoices[Choice]));
            if (bSavedOffer)
            {
                FRunGoldRewardClaim& Claim = State->Reward.Claims.AddDefaulted_GetRef();
                Claim.CharacterId = Member.CharacterId;
                Claim.ChoiceIndex = Choice;
            }
            RunChoiceLog::Add(Save, ERunChoiceKind::Reward, NodeId, Member.CharacterId, Choices[Choice], bTakeAll ? TArray<FName>{Choices[Choice]} : Choices, Choice == Picked ? Gold : 0);
        }
        UE_LOG(LogProjectA, Log, TEXT("[TownAi] %s - %s %s +%dG"), *Member.CharacterName.ToString(), bQuest ? TEXT("전리품") : TEXT("약탈"), *FString::Join(Names, TEXT(", ")), Gold);
    }
}
