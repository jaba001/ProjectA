#include "Game/Run/RunRobots.h"
#include "Combat/Round/CombatReport.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunNoonDuel.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace
{
    FGameplayTag RobotTag(const TCHAR* Name)
    {
        return FGameplayTag::RequestGameplayTag(FName(Name));
    }

    bool LoadRobotCatalog(TMap<FGameplayTag, RunRobots::FRule>& Rows)
    {
        FString Text;
        if (!ProjectACsv::LoadDataCatalog(TEXT("ROBOTS.csv"), Text)) return false;
        FCsvParser Parser(MoveTemp(Text));
        const auto& Lines = Parser.GetRows();
        const TCHAR* Header[] =
        {
            TEXT("역할 태그"), TEXT("이름"), TEXT("기본 몬스터"), TEXT("외형 후보"), TEXT("가격"), TEXT("최대 HP"),
            TEXT("PvE 승리 성장"), TEXT("각성 승수"), TEXT("새 몸 비용"), TEXT("심장 보호막"), TEXT("도발 반경"), TEXT("도발 시간")
        };
        if (!ProjectACsv::HasExactHeader(Lines, Header)) return false;
        for (int32 Index = 1; Index < Lines.Num(); ++Index)
        {
            const auto& Cells = Lines[Index];
            if (Cells.Num() != static_cast<int32>(UE_ARRAY_COUNT(Header))) return false;
            const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Cells[0]), false);
            if (!Tag.MatchesTag(RobotTag(TEXT("Town.Robot.Unit"))) || Rows.Contains(Tag)) return false;
            auto& Rule = Rows.Add(Tag);
            Rule.Name = FText::FromString(Cells[1]);
            Rule.Model = FName(Cells[2]);
            TArray<FString> Looks;
            FString(Cells[3]).ParseIntoArray(Looks, TEXT("|"));
            for (const auto& Name : Looks) Rule.Looks.AddUnique(FName(*Name));
            if (!Rule.Looks.Contains(Rule.Model) || Rule.Name.IsEmpty()
                || Rule.Model.IsNone() || Looks.Num() != Rule.Looks.Num()) return false;
            int32* Values[] = {&Rule.Price, &Rule.MaxHP, &Rule.Bonus, &Rule.Wins, &Rule.Rebuild, &Rule.Shield};
            for (int32 Column = 0; Column < static_cast<int32>(UE_ARRAY_COUNT(Values)); ++Column)
            {
                if (!ProjectACsv::ParseUnsignedInt(Cells[4 + Column], *Values[Column]) || !FMath::IsWithinInclusive(*Values[Column], 1, 10000)) return false;
            }
            if (!ProjectACsv::ParseUnsignedFloat(Cells[10], Rule.TauntRange) || !ProjectACsv::ParseUnsignedFloat(Cells[11], Rule.TauntSeconds)) return false;
        }
        return !Rows.IsEmpty();
    }

    const FRunRobotCore* OwnCore(const FRunRobotState& State, FGuid Owner)
    {
        return State.Cores.FindByPredicate([&](const auto& Core) { return Core.Owner == Owner; });
    }

    FName RolledModel(const FRunTargetState& State, int32 Visit)
    {
        const auto* Rule = RunRobots::Find(RobotTag(TEXT("Town.Robot.Unit.Crunch")));
        if (!Rule) return NAME_None;
        FRandomStream Stream(HashCombine(State.EncounterSeed, GetTypeHash(Visit)));
        return Rule->Looks[Stream.RandRange(0, Rule->Looks.Num() - 1)];
    }

    bool ValidBody(const FRunRobotLoadout& Body)
    {
        const auto* Rule = RunRobots::Find(Body.Role);
        return Rule && Rule->Looks.Contains(Body.Model)
            && FMath::IsWithinInclusive(Body.OwnerSlot, 0, 3)
            && FMath::IsWithinInclusive(Body.BonusHP, 0, Rule->Bonus * 1000)
            && Body.BonusHP % Rule->Bonus == 0;
    }

    void ReplaceBody(FRunRobotState& State, FGuid Owner, const FRunRobotLoadout& Body)
    {
        State.Owner = Owner;
        State.Body = Body;
        State.Body.BonusHP = 0;
        State.Body.bAwake = false;
        State.bBroken = false;
        State.Wins = 0;
        State.Awakening = 0;
    }
}

const RunRobots::FRule* RunRobots::Find(FGameplayTag Role)
{
    if (!Role.IsValid()) return nullptr;
    static const auto Rules = []()
    {
        TMap<FGameplayTag, FRule> Rows;
        if (!LoadRobotCatalog(Rows))
        {
            UE_LOG(LogProjectA, Error, TEXT("ROBOTS.csv의 전투 로봇 설정을 확인하세요."));
            Rows.Reset();
        }
        return Rows;
    }();
    return Rules.Find(Role);
}

bool RunRobots::Repair(FGameplayTag Order)
{
    return Order == RobotTag(TEXT("Town.Robot.Repair"));
}

bool RunRobots::Rebuild(FGameplayTag Order)
{
    return Order == RobotTag(TEXT("Town.Robot.Rebuild"));
}

bool RunRobots::Implant(FGameplayTag Order)
{
    return Order == RobotTag(TEXT("Town.Robot.Implant"));
}

int32 RunRobots::Cost(const FRunRobotState& State, FGuid Owner, FGameplayTag Order)
{
    if (const auto* Rule = Find(Order)) return Rule->Price;
    if (Repair(Order))
    {
        const auto* Rule = Find(State.Body.Role);
        return Rule ? (Rule->Price + 1) / 2 : INDEX_NONE;
    }
    const auto* Core = OwnCore(State, Owner);
    const auto* Rule = Core ? Find(Core->Body.Role) : nullptr;
    if (!Rule) return INDEX_NONE;
    return Implant(Order) ? 0 : Rule->Rebuild;
}

bool RunRobots::Offered(const FRunRobotState& State, FGameplayTag Order)
{
    if (Repair(Order)) return State.bBroken;
    if (Rebuild(Order) || Implant(Order)) return !State.Cores.IsEmpty();
    return Find(Order) != nullptr;
}

bool RunRobots::Allowed(const FRunRobotState& State, FGuid Owner, FGameplayTag Order)
{
    if (!Offered(State, Order)) return false;
    if (Repair(Order)) return State.Owner == Owner;
    if (Implant(Order)) return OwnCore(State, Owner) && !State.Heart(Owner).IsValid();
    if (Rebuild(Order)) return OwnCore(State, Owner) != nullptr;
    return true;
}

void RunRobots::Prepare(URunSaveGame& Save, FGameplayTag Town, int32 Visit)
{
    auto& State = Save.TargetRun.TownEncounter.Robot;
    if (Town == RobotTag(TEXT("Town.Theme.Cyberpunk")) && State.ShopVisit != Visit)
    {
        State.ShopVisit = Visit;
        State.ShopModel = RolledModel(Save.TargetRun, Visit);
    }
    if (State.Awakening > 0 && Visit >= State.Awakening) State.Body.bAwake = true;
}

bool RunRobots::Apply(URunSaveGame& Save, FRunPartyMember& Member, FGameplayTag Order, FRunTownEncounterRecord& Record, int32& Gold, FText& Error)
{
    auto& State = Save.TargetRun.TownEncounter.Robot;
    const FGuid Owner = Member.CharacterId;
    Error = FText::FromString(TEXT("로봇 또는 동력핵의 상태와 주인을 다시 확인하세요."));
    if (!Allowed(State, Owner, Order) || Record.Request.Wager != 0) return false;
    const int32 Price = Cost(State, Owner, Order);
    if (Price < 0) return false;
    Gold = -Price;
    if (Member.Gold < Price)
    {
        Error = FText::FromString(TEXT("보유 골드가 부족합니다."));
        return false;
    }
    if (Repair(Order))
    {
        State.bBroken = false;
        Record.Item = FText::FromString(TEXT("로봇 수리 완료"));
        return true;
    }
    if (const auto* Rule = Find(Order))
    {
        FRunRobotLoadout Body;
        Body.Role = Order;
        Body.Model = Rule->Looks.Num() == 1 ? Rule->Model : State.ShopModel;
        Body.OwnerSlot = Member.SlotIndex;
        if (State.ShopVisit != Record.Request.Visit || !ValidBody(Body)) return false;
        ReplaceBody(State, Owner, Body);
        Record.Item = Rule->Name;
        return true;
    }
    const int32 CoreIndex = State.Cores.IndexOfByPredicate([&](const auto& Core) { return Core.Owner == Owner; });
    if (CoreIndex == INDEX_NONE) return false;
    const FRunRobotCore Core = State.Cores[CoreIndex];
    const int32 Bag = Member.Items.IndexOfByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Core.Instance && Item.Tags.HasTagExact(RunItemCatalog::GetCoreTag()); });
    if (Bag == INDEX_NONE || !RunEquipmentRules::RemoveBagItem(Member, Bag, Error)) return false;
    State.Cores.RemoveAt(CoreIndex);
    if (Implant(Order))
    {
        State.Hearts.Add(Core);
        Record.Item = FText::FromString(TEXT("주인님, 아직 작동 중이십니까?"));
    }
    else
    {
        ReplaceBody(State, Owner, Core.Body);
        Record.Item = FText::FromString(TEXT("기억을 잃은 로봇"));
    }
    return true;
}

bool RunRobots::Settle(URunSaveGame& Save, const FCombatReport* Report, bool bWin, FText& Error)
{
    auto& State = Save.TargetRun.TownEncounter.Robot;
    const int32 Index = Save.CompletedNodes.Num();
    if (!State.Deployed() || RunNoonDuel::Participant(Save.TargetRun, Index).IsValid()) return true;
    Error = FText::FromString(TEXT("출전한 로봇의 소유자 또는 전투 결과를 확인할 수 없습니다."));
    const auto* Rule = Find(State.Body.Role);
    if (!Rule || !Report || Report->Robot != State.Body.Role
        || (Report->bRobotSacrificed && (!State.Body.bAwake || !Report->bRobotBroken))) return false;
    if (Report->bRobotSacrificed)
    {
        auto* Member = Save.Party.FindByPredicate([&](const auto& Entry) { return Entry.CharacterId == State.Owner; });
        const auto* Gift = Save.ItemShopState.Catalog.FindByPredicate([](const auto& Item) { return Item.Tags.HasTagExact(RunItemCatalog::GetCoreTag()); });
        FRandomStream Stream(HashCombine(GetTypeHash(State.Owner), GetTypeHash(Save.CurrentNode)));
        FRunItemDefinition Item;
        if (!Member || !Gift || Member->Equipment.Revision == MAX_int32
            || !RunWeaponSkillRules::Generate(*Gift, Save.WeaponSkillRules, Stream, Item, Error)) return false;
        auto& Core = State.Cores.AddDefaulted_GetRef();
        Core.Owner = State.Owner;
        Core.Body = State.Body;
        Core.Instance = Item.ItemInstanceId;
        ++Member->Equipment.Revision;
        Member->Items.Add(MoveTemp(Item));
        ReplaceBody(State, FGuid(), FRunRobotLoadout());
        Error = FText::GetEmpty();
        return true;
    }
    if (bWin && Index % 2 == 0) State.Body.BonusHP += Rule->Bonus;
    State.bBroken = Report->bRobotBroken;
    if (!State.Body.bAwake)
    {
        if (State.bBroken)
        {
            State.Wins = 0;
            State.Awakening = 0;
        }
        else if (bWin && State.Wins < Rule->Wins && ++State.Wins == Rule->Wins) State.Awakening = RunTownServices::VisitNumber(Index) + 1;
    }
    Error = FText::GetEmpty();
    return true;
}

bool RunRobots::ValidateSnapshot(const FPartySnapshot& Snapshot)
{
    for (const auto& Member : Snapshot.Members)
    {
        if (Member.RobotHeart.IsValid() && (!Find(Member.RobotHeart)
            || !Member.TownEffects.HasTagExact(RobotTag(TEXT("Town.Effect.Class.Cyborg"))))) return false;
    }
    const auto& Body = Snapshot.Robot;
    if (!Body.Role.IsValid()) return Body.Matches(FRunRobotLoadout());
    return ValidBody(Body) && Snapshot.Members.ContainsByPredicate([&](const auto& Member) { return Member.FormationSlot == Body.OwnerSlot; });
}

bool RunRobots::ValidateMirror(const FRunRobotState& State, const FPartySnapshot& Snapshot, TConstArrayView<FRunPartyMember> Party)
{
    FRunRobotLoadout Expected;
    for (const auto& Copy : Snapshot.Members)
    {
        const auto* Member = Party.FindByPredicate([&](const auto& Entry) { return Entry.SlotIndex == Copy.GetMirrorSourceSlot(); });
        if (!Member || Copy.RobotHeart != State.Heart(Member->CharacterId)) return false;
        if (!Expected.Role.IsValid() && State.Deployed() && State.Owner == Member->CharacterId)
        {
            Expected = State.Body;
            Expected.OwnerSlot = Copy.FormationSlot;
        }
    }
    return Snapshot.Robot.Matches(Expected);
}

bool RunRobots::Validate(const URunSaveGame& Save)
{
    const auto& Town = Save.TargetRun.TownEncounter;
    const auto& State = Town.Robot;
    const int32 Visit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
    const auto FindMember = [&](FGuid Owner)
    {
        return Save.Party.FindByPredicate([&](const auto& Member) { return Member.bCreated && Member.CharacterId == Owner; });
    };
    const auto HasModel = [&](FName Model)
    {
        return Save.TargetRun.LevelDesign.Catalog.ContainsByPredicate([&](const auto& Entry) { return Entry.MonsterId == Model; });
    };
    if (!FMath::IsWithinInclusive(State.ShopVisit, 0, Visit)
        || (State.ShopVisit > 0 ? State.ShopModel != RolledModel(Save.TargetRun, State.ShopVisit) : !State.ShopModel.IsNone())) return false;
    int32 Purchases = 0;
    TSet<FGuid> Implants;
    const FRunTownEncounterRecord* Latest = nullptr;
    for (const auto& Record : Town.Records)
    {
        const auto* Event = RunTownEncounters::Find(Record.Request.EncounterId);
        if (!Event || Event->Options.IsEmpty() || !Event->Options[0].Robot.IsValid()) continue;
        const auto* Choice = Event->FindOption(Record.OptionId);
        if (!Choice || Record.Request.OptionId != Record.OptionId
            || Record.Request.ExpectedUses != 0 || !FindMember(Record.Request.CharacterId)
            || Record.Request.Wager != 0 || Record.Gold > 0) return false;
        if (const auto* Rule = Find(Choice->Robot))
        {
            if (Record.Gold != -Rule->Price) return false;
            Latest = &Record;
            ++Purchases;
        }
        else if (Implant(Choice->Robot))
        {
            if (Record.Gold || Implants.Contains(Record.Request.CharacterId)) return false;
            Implants.Add(Record.Request.CharacterId);
        }
        else if (Rebuild(Choice->Robot)) Latest = &Record;
    }
    if (State.Body.Role.IsValid())
    {
        const auto* Member = FindMember(State.Owner);
        const auto* Rule = Find(State.Body.Role);
        if (!Latest || Latest->Request.CharacterId != State.Owner || !Rule
            || !Member || State.Body.OwnerSlot != Member->SlotIndex
            || !ValidBody(State.Body) || !HasModel(State.Body.Model)
            || !FMath::IsWithinInclusive(State.Wins, 0, Rule->Wins)
            || !FMath::IsWithinInclusive(State.Awakening, 0, Visit + 1)
            || (State.Wins == Rule->Wins) != (State.Awakening > 0)
            || (State.Body.bAwake && (State.Awakening <= 0 || State.Awakening > Visit))
            || (!State.Body.bAwake && State.bBroken && State.Wins != 0)) return false;
        const auto Role = RunTownEncounters::Find(Latest->Request.EncounterId)->FindOption(Latest->OptionId)->Robot;
        if (Rebuild(Role))
        {
            if (Latest->Gold != -Rule->Rebuild) return false;
        }
        else if (Role != State.Body.Role || (Rule->Looks.Num() > 1 && RolledModel(Save.TargetRun, Latest->Request.Visit) != State.Body.Model)) return false;
    }
    else if (State.Owner.IsValid() || !State.Body.Matches(FRunRobotLoadout())
        || State.bBroken || State.Wins != 0 || State.Awakening != 0) return false;
    if (Purchases < State.Hearts.Num() + State.Cores.Num() + (State.Body.Role.IsValid() ? 1 : 0)
        || Implants.Num() != State.Hearts.Num()) return false;
    TSet<FGuid> Instances;
    for (const auto& Core : State.Hearts)
    {
        const auto* Member = FindMember(Core.Owner);
        if (!Member || !Implants.Remove(Core.Owner)
            || !Core.Body.bAwake || !ValidBody(Core.Body) || Member->SlotIndex != Core.Body.OwnerSlot
            || !Member->TownGrowth.Effects.HasTagExact(RobotTag(TEXT("Town.Effect.Class.Cyborg")))
            || !Core.Instance.IsValid() || Instances.Contains(Core.Instance)) return false;
        Instances.Add(Core.Instance);
    }
    int32 Count = 0;
    for (const auto& Member : Save.Party)
    {
        for (const auto& Item : Member.Items)
        {
            if (!Item.Tags.HasTagExact(RunItemCatalog::GetCoreTag())) continue;
            const auto* Core = State.Cores.FindByPredicate([&](const auto& Entry) { return Entry.Instance == Item.ItemInstanceId; });
            if (!Core || Core->Owner != Member.CharacterId || Core->Body.OwnerSlot != Member.SlotIndex
                || !ValidBody(Core->Body) || !Core->Body.bAwake
                || !Core->Instance.IsValid() || Instances.Contains(Core->Instance)) return false;
            Instances.Add(Core->Instance);
            ++Count;
        }
    }
    return Count == State.Cores.Num();
}
