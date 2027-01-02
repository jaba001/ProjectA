#include "Game/Run/RunGeneralEvents.h"

#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"

namespace RunGeneralEvents
{
    using RunTownEncounters::EMode;

    static FGameplayTag Tag(const TCHAR* Path)
    {
        return FGameplayTag::RequestGameplayTag(Path);
    }

    bool Handles(EMode Mode)
    {
        return Mode == EMode::LakeWeapon || Mode == EMode::GiantFeast
            || Mode == EMode::Weave;
    }

    bool Finished(const FRunTownEncounterState& State, FName Encounter, FGuid Character, int32 Visit)
    {
        return State.Records.ContainsByPredicate([&](const auto& Record)
        {
            return Record.Request.EncounterId == Encounter && Record.Request.CharacterId == Character
                && Record.Request.Visit == Visit && (Record.bFailedChoice || Record.OptionId == TEXT("Stop"));
        });
    }

    static int32 ItemIndex(const FRunPartyMember& Member, FGuid Id)
    {
        return Member.Items.IndexOfByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Id; });
    }

    bool Eligible(const FRunPartyMember& Member, int32 Index, bool bLake)
    {
        if (!Member.Items.IsValidIndex(Index)) return false;
        const auto& Item = Member.Items[Index];
        if (!Item.ItemInstanceId.IsValid() || Item.Woven.IsValid()
            || Item.IsFutureLoan() || Item.IsSealed() || RunEquipmentRules::IsStartingOutfit(Item)) return false;
        if (!bLake) return Item.Tags.HasTag(RunItemCatalog::GetEquipmentTag());
        return Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag()) && !RunEquipmentRules::IsItemEquipped(Member, Index)
            && !Item.bSaleLocked && !Item.LakeMetal.IsValid() && Item.Price > 0;
    }

    FGameplayTag Weave(const FRunItemDefinition& A, const FRunItemDefinition& B)
    {
        if (A.ItemInstanceId == B.ItemInstanceId) return {};
        const auto Pair = [&](FGameplayTag Left, FGameplayTag Right)
        {
            return (A.Tags.HasTag(Left) && B.Tags.HasTag(Right)) || (B.Tags.HasTag(Left) && A.Tags.HasTag(Right));
        };
        if (Pair(RunItemShopCatalog::GetWeaponTag(), Tag(TEXT("Item.Armor.Hands")))) return Tag(TEXT("Town.Effect.Web.Damage"));
        if (Pair(Tag(TEXT("Item.Armor.Body")), Tag(TEXT("Item.Armor.Feet")))) return Tag(TEXT("Town.Effect.Web.Shield"));
        if (Pair(Tag(TEXT("Item.Armor.Head")), Tag(TEXT("Item.Accessory")))) return Tag(TEXT("Town.Effect.Web.Charge"));
        return {};
    }

    FText Plate(int32 Eaten)
    {
        static const TCHAR* Rewards[] =
        {
            TEXT("HP 20 회복 · 결손이 없으면 다음 PvE 첫 부상 때 사용"), TEXT("최대 HP +10"), TEXT("힘 +2"),
            TEXT("다음 PvE 시작 보호막 10"), TEXT("다음 PvE 직격 +10%")
        };
        return FText::FromString(Rewards[FMath::Clamp(Eaten, 0, 4)]);
    }

    static FGameplayTag Metal(FName Choice)
    {
        if (Choice == TEXT("Gold")) return Tag(TEXT("Item.Lake.Gold"));
        if (Choice == TEXT("Silver")) return Tag(TEXT("Item.Lake.Silver"));
        return {};
    }

    static bool Failed(const FRunTownEncounterCommand& Order, EMode Mode, FRandomStream Random)
    {
        if (Mode == EMode::LakeWeapon) return Order.OptionId != TEXT("Original") && Random.RandRange(0, 9) < 4;
        return Mode == EMode::GiantFeast && Order.OptionId == TEXT("Eat")
            && Random.RandRange(0, 9) < Order.ExpectedUses;
    }

    static bool Eat(URunSaveGame& Save, FRunPartyMember& Member, FRunTownEncounterRecord& Record, FText& Error)
    {
        const int32 Eaten = Record.Request.ExpectedUses;
        if (Record.OptionId == TEXT("Stop"))
        {
            Record.Item = FText::FromString(TEXT("여기서 식사를 마쳤습니다."));
            return Eaten > 0;
        }
        if (Record.OptionId != TEXT("Eat")) return false;
        if (Record.bFailedChoice)
        {
            Record.Item = FText::FromString(TEXT("체했습니다. 다음 PvE 이동·공격 속도 -20%"));
            return true;
        }
        Record.Item = Plate(Eaten);
        if (Eaten < 2)
        {
            const auto* Catalog = Cast<UPartyDefinitionDataAsset>(Save.Catalog.TryLoad());
            FProfessionDefinition Profession;
            if (!Catalog || !URunStateSubsystem::ResolveProfessionAt(*Catalog, Save.TargetRun, Save.CompletedNodes.Num(), Member, Profession, Error)) return false;
            const float Max = RunTownEffects::RecoveryLimit(Member, Profession.MaxHP);
            if (Eaten == 0)
            {
                Record.bSavedFood = Member.CurrentHP >= Max || !RunTownEffects::CanRestoreHP(Member);
                if (!Record.bSavedFood) Member.CurrentHP = FMath::Min(Max, Member.CurrentHP + 20.f);
                Record.Item = FText::FromString(Record.bSavedFood ? TEXT("음식을 챙겼습니다. 다음 PvE 첫 부상 때 사용합니다.") : TEXT("첫 접시로 HP를 회복했습니다."));
            }
            else
            {
                Member.TownGrowth.MaxHP += 10;
                if (!URunStateSubsystem::ResolveProfessionAt(*Catalog, Save.TargetRun, Save.CompletedNodes.Num(), Member, Profession, Error)) return false;
                Member.CurrentHP += RunTownEffects::RecoveryLimit(Member, Profession.MaxHP) - Max;
            }
        }
        if (Eaten == 2) Member.TownGrowth.Strength += 2;
        return true;
    }

    bool Apply(URunSaveGame& Save, FRunPartyMember& Member, const FRunTownEncounterCommand& Order, EMode Mode, FRandomStream Random, FText& Error)
    {
        Error = FText::FromString(TEXT("선택 조건이 달라졌습니다. 장비와 비용을 확인하세요."));
        if (Order.TargetId != Member.CharacterId || Order.CharacterId != Order.TargetId
            || Order.Wager || Order.WorkshopId.IsValid()) return false;
        FRunTownEncounterRecord Record;
        Record.Request = Order;
        Record.OptionId = Order.OptionId;
        Record.bFailedChoice = Failed(Order, Mode, Random);
        if (Mode == EMode::GiantFeast)
        {
            if (!Order.Materials.IsEmpty() || Order.EquipmentRevision != INDEX_NONE
                || !Eat(Save, Member, Record, Error)) return false;
        }
        else
        {
            const bool bLake = Mode == EMode::LakeWeapon;
            if (Member.Equipment.Revision != Order.EquipmentRevision || Member.Equipment.Revision == MAX_int32
                || Order.Materials.Num() != (bLake ? 1 : 2)) return false;
            for (const FGuid& Id : Order.Materials)
            {
                const int32 Index = ItemIndex(Member, Id);
                if (!Eligible(Member, Index, bLake) || RunInnTable::Locked(Save.TargetRun.InnTable, Member.CharacterId, Id)) return false;
                Record.WorkshopInputs.Add(Member.Items[Index].ItemId);
            }
            const int32 Index = ItemIndex(Member, Order.Materials[0]);
            auto& Item = Member.Items[Index];
            if (!bLake)
            {
                auto& Other = Member.Items[ItemIndex(Member, Order.Materials[1])];
                const auto Link = Weave(Item, Other);
                const auto* Rule = RunTownEffects::Find(Link);
                if (!Rule || Order.OptionId != Link.GetTagName() || Member.Gold < 2) return false;
                Item.Woven = Other.Woven = Link;
                Record.Item = Rule->Blessing;
                Record.Gold = -2;
                ++Member.Equipment.Revision;
            }
            else if (Order.OptionId == TEXT("Original"))
            {
                if (Member.Gold == MAX_int32) return false;
                Record.Item = FText::FromString(TEXT("정직하게 원래 무기를 돌려받았습니다. +1G"));
                Record.Gold = 1;
            }
            else
            {
                const auto Finish = Metal(Order.OptionId);
                if (!Finish.IsValid()) return false;
                if (Record.bFailedChoice)
                {
                    Record.Item = FText::Format(FText::FromString(TEXT("거짓말을 들켰습니다. {0} 소실")), Item.DisplayName);
                    if (!RunEquipmentRules::RemoveBagItem(Member, Index, Error)) return false;
                    if (auto* Claim = RunPersonalRules::FindItemClaim(Save, Order.Materials[0])) Claim->bItemDiscarded = true;
                }
                else
                {
                    Item.LakeMetal = Finish;
                    ++Member.Equipment.Revision;
                    Record.Item = FText::FromString(Order.OptionId == TEXT("Gold") ? TEXT("황금 무기 · 판매가 +3G") : TEXT("은빛 무기 · 첫 직격 +10%"));
                }
            }
            Member.Gold += Record.Gold;
        }
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Order.EncounterId, Member.CharacterId, Order.OptionId, {}, Record.Gold);
        Save.TargetRun.TownEncounter.Records.Add(MoveTemp(Record));
        Error = FText::GetEmpty();
        return true;
    }

    bool ValidReceipt(const FRunTownEncounterRecord& Record, EMode Mode, FRandomStream Random)
    {
        const auto& Order = Record.Request;
        if (Order.CharacterId != Order.TargetId || Order.Wager || Order.WorkshopId.IsValid()
            || Order.PartnerId.IsValid() || Order.PairOfferId.IsValid() || Order.bWithdrawPair
            || Order.OptionId != Record.OptionId || Record.bFailedChoice != Failed(Order, Mode, Random)
            || !Record.WorkshopChoices.IsEmpty() || Record.WorkshopClaim.RequestId.IsValid()
            || (Mode != EMode::Weave && Record.bWebBroken)) return false;
        if (Mode == EMode::GiantFeast)
        {
            return Order.Materials.IsEmpty() && Order.EquipmentRevision == INDEX_NONE && Record.Gold == 0
                && Record.WorkshopInputs.IsEmpty() && (!Record.bSavedFood || Order.ExpectedUses == 0)
                && (Order.OptionId == TEXT("Eat") || (Order.ExpectedUses > 0 && Order.OptionId == TEXT("Stop")));
        }
        if (Record.bSavedFood || Order.EquipmentRevision < 0 || Order.EquipmentRevision == MAX_int32
            || Order.Materials.Num() != Record.WorkshopInputs.Num() || Order.Materials.IsEmpty() || !Order.Materials[0].IsValid()) return false;
        if (Mode == EMode::LakeWeapon)
        {
            const bool bHonest = Order.OptionId == TEXT("Original");
            return Order.Materials.Num() == 1 && Record.Gold == (bHonest ? 1 : 0)
                && (bHonest || Metal(Order.OptionId).IsValid());
        }
        const FGameplayTag Effect = FGameplayTag::RequestGameplayTag(Order.OptionId, false);
        return Record.Gold == -2 && Order.Materials.Num() == 2
            && Order.Materials[1].IsValid() && Order.Materials[0] != Order.Materials[1]
            && Effect.MatchesTag(Tag(TEXT("Town.Effect.Web"))) && RunTownEffects::Find(Effect);
    }

    static bool NextQuest(const URunSaveGame& Save, int32 Visit)
    {
        const int32 End = Save.CompletedNodes.Num();
        if (End % 2 || Visit < 1 || Visit > End / 2 + 1) return false;
        for (int32 Index = (Visit - 1) * 2; Index < End; Index += 2)
        {
            if (RunPveDifficulty::GetSelectedTag(Save.TargetRun, Index) != RunPveDifficulty::GetSkippedTag()) return false;
        }
        return true;
    }

    static FGameplayTag DishEffect(const FRunTownEncounterRecord& Record)
    {
        if (Record.bFailedChoice) return Tag(TEXT("Town.Effect.Feast.Slow"));
        if (Record.OptionId != TEXT("Eat")) return {};
        if (Record.bSavedFood) return Tag(TEXT("Town.Effect.Feast.Food"));
        if (Record.Request.ExpectedUses == 3) return Tag(TEXT("Town.Effect.Feast.Shield"));
        if (Record.Request.ExpectedUses == 4) return Tag(TEXT("Town.Effect.Feast.Damage"));
        return {};
    }

    struct FBonuses
    {
        FGameplayTagContainer Effects;
        TMap<FGuid, FGameplayTag> Links;
    };

    static bool Collect(const URunSaveGame& Save, const FRunPartyMember& Member, FBonuses& Result)
    {
        for (const auto& Record : Save.TargetRun.TownEncounter.Records)
        {
            const auto& Order = Record.Request;
            if (Order.CharacterId != Member.CharacterId) continue;
            const auto* Event = RunTownEncounters::Find(Order.EncounterId);
            if (!Event) continue;
            if (Event->Mode == EMode::GiantFeast && NextQuest(Save, Order.Visit))
            {
                const auto Effect = DishEffect(Record);
                if (Effect.IsValid()) Result.Effects.AddTag(Effect);
            }
            if (Event->Mode != EMode::Weave || Record.bWebBroken) continue;
            if (Order.Materials.Num() != 2 || Record.WorkshopInputs.Num() != 2) return false;
            const int32 A = ItemIndex(Member, Order.Materials[0]);
            const int32 B = ItemIndex(Member, Order.Materials[1]);
            if (A == INDEX_NONE || B == INDEX_NONE
                || Result.Links.Contains(Order.Materials[0]) || Result.Links.Contains(Order.Materials[1])) return false;
            const auto Link = Weave(Member.Items[A], Member.Items[B]);
            if (!Link.IsValid() || Link.GetTagName() != Order.OptionId
                || Member.Items[A].ItemId != Record.WorkshopInputs[0] || Member.Items[B].ItemId != Record.WorkshopInputs[1]) return false;
            Result.Links.Add(Order.Materials[0], Link);
            Result.Links.Add(Order.Materials[1], Link);
            if (RunEquipmentRules::IsItemEquipped(Member, A) && RunEquipmentRules::IsItemEquipped(Member, B)) Result.Effects.AddTag(Link);
        }
        return true;
    }

    static FGameplayTagContainer Active(const FRunPartyMember& Member)
    {
        FGameplayTagContainer Roots(Tag(TEXT("Town.Effect.Web")));
        Roots.AddTag(Tag(TEXT("Town.Effect.Feast")));
        return Member.TownGrowth.Effects.Filter(Roots);
    }

    void Prepare(URunSaveGame& Save)
    {
        // A sale, trade or sacrifice ends the pair permanently. Simply putting an item away keeps the thread.
        // 판매·양도·소모하면 연결은 끝납니다. 가방에 넣어 두기만 한 장비는 다시 착용할 수 있습니다.
        for (auto& Record : Save.TargetRun.TownEncounter.Records)
        {
            const auto& Order = Record.Request;
            if (Record.bWebBroken || Order.Materials.Num() != 2) continue;
            const auto* Event = RunTownEncounters::Find(Order.EncounterId);
            if (!Event || Event->Mode != EMode::Weave) continue;
            const auto* Owner = Save.Party.FindByPredicate([&](const auto& Member) { return Member.CharacterId == Order.CharacterId; });
            Record.bWebBroken = !Owner || ItemIndex(*Owner, Order.Materials[0]) == INDEX_NONE
                || ItemIndex(*Owner, Order.Materials[1]) == INDEX_NONE;
        }
        for (auto& Member : Save.Party)
        {
            if (!Member.bCreated) continue;
            FBonuses Expected;
            if (!Collect(Save, Member, Expected)) continue;
            Member.TownGrowth.Effects.RemoveTags(Active(Member));
            Member.TownGrowth.Effects.AppendTags(Expected.Effects);
            for (auto& Item : Member.Items) Item.Woven = Expected.Links.FindRef(Item.ItemInstanceId);
        }
    }

    bool Validate(const URunSaveGame& Save)
    {
        TMap<FGuid, FGameplayTag> Metals;
        TMap<FGuid, FName> Bases;
        TSet<FGuid> Lost;
        for (const auto& Record : Save.TargetRun.TownEncounter.Records)
        {
            const auto* Event = RunTownEncounters::Find(Record.Request.EncounterId);
            if (!Event || Event->Mode != EMode::LakeWeapon) continue;
            if (Record.Request.Materials.Num() != 1 || Record.WorkshopInputs.Num() != 1) return false;
            const auto Id = Record.Request.Materials[0];
            if (Metals.Contains(Id) || Lost.Contains(Id)) return false;
            if (Record.bFailedChoice) Lost.Add(Id);
            else if (Record.OptionId != TEXT("Original"))
            {
                Metals.Add(Id, Metal(Record.OptionId));
                Bases.Add(Id, Record.WorkshopInputs[0]);
            }
        }
        for (const auto& Member : Save.Party)
        {
            FBonuses Expected;
            if (!Collect(Save, Member, Expected) || Active(Member) != Expected.Effects) return false;
            for (const auto& Item : Member.Items)
            {
                const auto Id = Item.ItemInstanceId;
                if (Lost.Contains(Id) || Item.LakeMetal != Metals.FindRef(Id)
                    || Item.Woven != Expected.Links.FindRef(Id)) return false;
                if (Item.LakeMetal.IsValid() && (Item.ItemId != Bases.FindRef(Id) || !Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag()))) return false;
            }
        }
        return true;
    }
}
