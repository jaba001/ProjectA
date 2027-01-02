#include "Game/Run/RunTownMiddleEvents.h"
#include "Combat/Round/CombatReport.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWorkshop.h"

namespace
{
    using FEvent = RunTownEncounters::FEncounter;
    using FChoice = RunTownEncounters::FOption;

    FGameplayTag MiddleTag(const TCHAR* Path)
    {
        return FGameplayTag::RequestGameplayTag(FName(Path));
    }

    bool Is(FGameplayTag Tag, const TCHAR* Key)
    {
        return Tag.MatchesTag(MiddleTag(*(FString(TEXT("Town.Middle.")) + Key)));
    }

    struct FAction
    {
        const FChoice* Rule = nullptr;
        FRunRitualOption View;
        int32 Value = 0;
        int32 Index = INDEX_NONE;
        FName Subject;
    };

    const FRunMiddlePlay* Current(const FRunTownEncounterState& Town, FName Event, FGuid Owner, int32 Visit)
    {
        return Town.Middle.FindByPredicate([&](const auto& Row) { return Row.Owner == Owner && Row.Event == Event && Row.Visit == Visit; });
    }

    const FRunMiddleStock* History(const FRunTownEncounterState& Town, FGuid Owner, int32 Visit, FName Shop)
    {
        return Town.PreviousStocks.FindByPredicate([&](const auto& Row) { return Row.Owner == Owner && Row.Visit == Visit && Row.Shop == Shop; });
    }

    bool Eligible(const FRunPartyMember& Member, int32 Index)
    {
        if (!Member.Items.IsValidIndex(Index) || RunEquipmentRules::IsItemEquipped(Member, Index)) return false;
        const auto& Item = Member.Items[Index];
        return Item.ItemInstanceId.IsValid() && !Item.IsSealed()
            && !Item.bSaleLocked && !Item.Woven.IsValid()
            && !Item.IsFutureLoan() && !RunEquipmentRules::IsStartingOutfit(Item)
            && Item.Tags.HasTag(RunItemCatalog::GetEquipmentTag()) && !Item.Tags.HasTag(RunItemCatalog::GetTrophyTag())
            && RunWorkshop::Rank(Item) >= 0;
    }

    FAction& Add(TArray<FAction>& Choices, const FChoice& Rule, const FString& Key = {}, const FString& Name = {}, const FString& Detail = {}, const FString& Result = {})
    {
        auto& Action = Choices.AddDefaulted_GetRef();
        Action.Rule = &Rule;
        Action.View.Id = Key.IsEmpty() ? Rule.Id : FName(*(Rule.Id.ToString() + TEXT("_") + Key));
        Action.View.Name = Name.IsEmpty() ? Rule.Name : FText::FromString(Name);
        Action.View.Detail = Detail.IsEmpty() ? Rule.Description : FText::FromString(Detail);
        Action.View.Result = FText::FromString(Result);
        return Action;
    }

    bool Question(const FRunTargetState& Target, int32 Visit, int32 Step, FString& Out)
    {
        const TCHAR* Skill[] = {TEXT("불덩이"), TEXT("고드름 탄환"), TEXT("번개탄")};
        const TCHAR* Element[] = {TEXT("화염"), TEXT("냉기"), TEXT("번개")};
        FRandomStream Seed(HashCombine(Target.EncounterSeed, GetTypeHash(Visit * 8 + Step)));
        const int32 Index = Seed.RandRange(0, 2);
        const bool bCorrect = Seed.RandRange(0, 1) == 1;
        const int32 Answer = bCorrect ? Index : (Index + Seed.RandRange(1, 2)) % 3;
        Out = FString::Printf(TEXT("시범 %s · 답안 %s"), Skill[Index], Element[Answer]);
        return bCorrect;
    }

    TArray<FGuid> StockIds(const FRunTownShopStock& Shop)
    {
        TArray<FGuid> Ids;
        for (const auto& Offer : Shop.Offers) Ids.Add(Offer.bSold ? FGuid() : Offer.Item.ItemInstanceId);
        return Ids;
    }

    void Market(TArray<FAction>& Actions, const FChoice& Option, const FRunMiddlePlay* Play, const FRunTargetState& Target,
        const FRunEncounterProgress& Progress, const FRunPartyMember& Member, int32 Visit)
    {
        const auto Tag = Option.Middle;
        const bool bClock = Is(Tag, TEXT("Case"));
        if (Play)
        {
            if (Is(Tag, TEXT("Case.Keep")) || Is(Tag, TEXT("Swap.Keep"))) Add(Actions, Option);
            if (!Is(Tag, TEXT("Case.Replace")) && !Is(Tag, TEXT("Swap.Replace"))) return;
            const auto* Stock = Progress.FindTownStock(Play->Subject);
            if (Stock && StockIds(*Stock) == Play->PreviousIds) Add(Actions, Option);
            return;
        }
        for (const auto& Shop : Progress.TownStocks)
        {
            if (Shop.Offers.IsEmpty()) continue;
            const auto* Offer = Progress.Offers.FindByPredicate([&](const auto& Row) { return Row.EncounterId == Shop.EncounterId; });
            if (!Offer || !Offer->IsItemShop()) continue;
            if (Is(Tag, TEXT("Case.Preview")) || Is(Tag, TEXT("Swap.Preview")))
            {
                auto& Action = Add(Actions, Option, Shop.Offers[0].Item.ItemInstanceId.ToString(), Option.Name.ToString(), Shop.Offers[0].Item.DisplayName.ToString() + TEXT(" 외 진열"), TEXT("미리 보기"));
                Action.Subject = Shop.EncounterId;
                continue;
            }
            if (!Is(Tag, TEXT("Case.Buy")) && !Is(Tag, TEXT("Swap.Buy"))) continue;
            const auto* Old = History(Target.TownEncounter, Member.CharacterId, Visit, Shop.EncounterId);
            if (bClock && !Old) continue;
            const auto& Rows = bClock ? Old->Offers : Shop.Offers;
            int32 Minimum = MAX_int32;
            int32 Maximum = 0;
            for (const auto& Row : Rows)
            {
                if (Row.bSold) continue;
                const int32 Price = RunTownShops::Price(Row.Item, Progress.TownTag);
                Minimum = FMath::Min(Minimum, Price);
                Maximum = FMath::Max(Maximum, Price);
            }
            for (int32 Index = 0; Index < Rows.Num(); ++Index)
            {
                const auto& Product = Rows[Index];
                if (Product.bSold) continue;
                const int32 Price = RunTownShops::Price(Product.Item, Progress.TownTag);
                if (!bClock && (Price != Maximum || Price == Minimum)) continue;
                const int32 Cost = bClock ? Price + 1 : Minimum;
                auto& Action = Add(Actions, Option, Product.Item.ItemInstanceId.ToString(), Product.Item.DisplayName.ToString(), Option.Description.ToString(), FString::Printf(TEXT("%dG"), Cost));
                Action.Value = Cost;
                Action.Index = Index;
                Action.Subject = Shop.EncounterId;
            }
        }
    }

    TArray<FAction> List(const FRunTargetState& Target, const FRunEncounterProgress& Progress, const FEvent& Event, const FRunPartyMember& Member, int32 Visit)
    {
        const auto* Play = Current(Target.TownEncounter, Event.Id, Member.CharacterId, Visit);
        TArray<FAction> Actions;
        if (RunTownMiddleEvents::Finished(Target.TownEncounter, Event, Member.CharacterId, Visit)) return Actions;
        for (const auto& Option : Event.Options)
        {
            const auto Tag = Option.Middle;
            if (Is(Tag, TEXT("Credit")) || Is(Tag, TEXT("Pawn.Loan")) || Is(Tag, TEXT("Well.Lower")))
            {
                if (Play) continue;
                for (int32 Index = 0; Index < Member.Items.Num(); ++Index)
                {
                    if (!Eligible(Member, Index)) continue;
                    const auto& Item = Member.Items[Index];
                    const bool bLoan = Is(Tag, TEXT("Pawn"));
                    if (bLoan && !Item.Tags.HasTag(MiddleTag(TEXT("Item.Armor")))) continue;
                    const int32 Gold = 2 + RunWorkshop::Rank(Item);
                    const FString Note = bLoan ? FString::Printf(TEXT("+%dG · 회수 %dG"), Gold, Gold + 1) : Option.Name.ToString();
                    auto& Action = Add(Actions, Option, Item.ItemInstanceId.ToString(), Item.DisplayName.ToString(), Option.Description.ToString(), Note);
                    Action.Index = Index;
                    Action.Value = Gold;
                }
            }
            else if (Is(Tag, TEXT("Pawn")) || Is(Tag, TEXT("Well")))
            {
                if (!Play || (Play->Value && Is(Tag, TEXT("Well.Deep")))) continue;
                const FString Note = Is(Tag, TEXT("Pawn.Return")) ? FString::Printf(TEXT("%dG"), Play->Value + 1) : Play->Held.DisplayName.ToString();
                Add(Actions, Option, {}, {}, {}, Note);
            }
            else if (Is(Tag, TEXT("Swap")) || Is(Tag, TEXT("Case"))) Market(Actions, Option, Play, Target, Progress, Member, Visit);
            else if (Is(Tag, TEXT("Scar")))
            {
                TArray<FRunPveDifficultyOffer> Board;
                FText Error;
                TSet<FName> Seen;
                if (RunPveDifficulty::BuildOffers(Target, (Visit - 1) * 2, Board, Error))
                {
                    for (const auto& Difficulty : Board)
                    {
                        for (const auto& Enemy : Difficulty.EnemyRoster)
                        {
                            if (Seen.Contains(Enemy.MonsterId)) continue;
                            Seen.Add(Enemy.MonsterId);
                            Add(Actions, Option, Enemy.MonsterId.ToString(), Enemy.DisplayName.ToString(),
                                TEXT("받는 피해 +20% · 승리 시 처치당 2G"), Difficulty.DisplayName.ToString()).Subject = Enemy.MonsterId;
                        }
                    }
                }
            }
            else if (Is(Tag, TEXT("Exam")))
            {
                const int32 Count = Play ? Play->Value : 0;
                if (Is(Tag, TEXT("Exam.Cash")))
                {
                    if (Count > 0) Add(Actions, Option, {}, {}, {}, FString::Printf(TEXT("%dG"), 1 << (Count - 1)));
                    continue;
                }
                FString QuestionText;
                Question(Target, Visit, Count, QuestionText);
                Add(Actions, Option, {}, {}, QuestionText, FString::Printf(TEXT("정답 %dG"), 1 << Count));
            }
            else if (Is(Tag, TEXT("Stars")))
            {
                const int32 Position = Play ? Play->Steps.Last() : 0;
                if (Is(Tag, TEXT("Stars.Stop")))
                {
                    if (Position == 1) Add(Actions, Option);
                    continue;
                }
                const TCHAR* Names[] = {TEXT("달"), TEXT("가까운 섬"), TEXT("파도"), TEXT("등대"), TEXT("고래")};
                for (int32 Next = 0; Next < 5; ++Next)
                {
                    const int32 Distance = FMath::Abs(Next - Position);
                    if (Distance != 1 && Distance != 4 && !(Position + Next == 4 && Distance == 2)) continue;
                    const FString Step = FString::Printf(TEXT("%s → %s"), Names[Position], Names[Next]);
                    Add(Actions, Option, FString::FromInt(Next), Step, TEXT("같은 길을 되짚으면 실패합니다.")).Value = Next;
                }
            }
            else if (Is(Tag, TEXT("Thread")))
            {
                if (Play && (Play->Choice == Tag || Is(Tag, TEXT("Thread.Center")))) continue;
                Add(Actions, Option);
            }
            else Add(Actions, Option);
        }
        return Actions;
    }

    bool Reward(const URunSaveGame& Save, FRandomStream& Stream, bool bAccessory, FRunItemDefinition& Item, FText& Error)
    {
        TArray<const FRunItemDefinition*> Pool;
        for (const auto& Candidate : Save.ItemShopState.Catalog)
        {
            if (!Candidate.Tags.HasTag(RunItemCatalog::GetCommonTag())
                || !Candidate.Tags.HasTag(RunItemCatalog::GetEquipmentTag())
                || Candidate.Tags.HasTag(RunItemCatalog::GetDrawSuspendedTag())
                || (bAccessory && !Candidate.Tags.HasTag(MiddleTag(TEXT("Item.Accessory"))))
                || !RunWeaponSkillRules::CanGenerate(Candidate, Save.WeaponSkillRules)) continue;
            Pool.Add(&Candidate);
        }
        if (Pool.IsEmpty()) return false;
        return RunWeaponSkillRules::Generate(*Pool[Stream.RandRange(0, Pool.Num() - 1)], Save.WeaponSkillRules, Stream, Item, Error);
    }

    bool Give(FRunPartyMember& Member, const FRunItemDefinition& Item)
    {
        if (!Item.ItemInstanceId.IsValid() || Member.Equipment.Revision == MAX_int32
            || Member.Items.ContainsByPredicate([&](const auto& Entry) { return Entry.ItemInstanceId == Item.ItemInstanceId; })) return false;
        Member.Items.Add(Item);
        ++Member.Equipment.Revision;
        return true;
    }

    FString Slot(const FRunItemDefinition& Item)
    {
        if (Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag())) return TEXT("무기");
        if (Item.Tags.HasTag(MiddleTag(TEXT("Item.Accessory")))) return TEXT("장신구");
        if (Item.Tags.HasTag(RunItemCatalog::GetHeadTag())) return TEXT("투구");
        if (Item.Tags.HasTag(RunItemCatalog::GetFeetTag())) return TEXT("신발");
        if (Item.Tags.HasTag(MiddleTag(TEXT("Item.Armor.Hands")))) return TEXT("장갑");
        return TEXT("갑옷");
    }

    bool ShopAction(URunSaveGame& Save, FRunPartyMember& Member, FRunMiddlePlay& State, const FAction& Action, FRandomStream& Stream, FRunTownEncounterRecord& Record, FText& Error)
    {
        auto& Progress = Save.EncounterProgress;
        const auto Tag = Action.Rule->Middle;
        if (Is(Tag, TEXT("Swap.Keep")) || Is(Tag, TEXT("Case.Keep"))) return true;
        const FName Subject = Action.Subject.IsNone() ? State.Subject : Action.Subject;
        auto* Stock = Progress.TownStocks.FindByPredicate([&](const auto& Row) { return Row.EncounterId == Subject; });
        if (!Stock) return false;
        if (Is(Tag, TEXT("Swap.Buy")) || Is(Tag, TEXT("Case.Buy")))
        {
            auto* Old = Save.TargetRun.TownEncounter.PreviousStocks.FindByPredicate([&](const auto& Row)
            {
                return Row.Owner == Member.CharacterId && Row.Visit == State.Visit && Row.Shop == Subject;
            });
            const bool bPast = Is(Tag, TEXT("Case.Buy"));
            if (bPast && !Old) return false;
            auto& StockRows = bPast ? Old->Offers : Stock->Offers;
            if (!StockRows.IsValidIndex(Action.Index) || StockRows[Action.Index].bSold) return false;
            auto& Offer = StockRows[Action.Index];
            if (!Give(Member, Offer.Item)) return false;
            Offer.bSold = true;
            Record.Item = Offer.Item.DisplayName;
            Record.Gold = -Action.Value;
            return true;
        }
        if (Is(Tag, TEXT("Swap.Preview")) || Is(Tag, TEXT("Case.Preview")))
        {
            const auto* Shop = Progress.Offers.FindByPredicate([&](const auto& Row) { return Row.EncounterId == Subject; });
            if (!Shop) return false;
            auto Trial = Save.ItemShopState;
            Trial.Offers = Stock->Offers;
            Trial.RerollPrice = Stock->RerollPrice;
            Trial.ActiveEncounterId = Shop->EncounterId;
            Trial.ActiveTownTag = Progress.TownTag;
            Trial.ActiveVisitTag = Trial.TownRarities.IsEmpty() ? FGameplayTag() : RunTownLayout::GetVisitTag(State.Visit);
            Trial.ActiveItemQuery = Shop->ItemQuery;
            Trial.ActiveStockPolicyVersion = Shop->ItemStockPolicyVersion;
            Trial.Revision = FMath::Max(1, Trial.Revision);
            if (!RunItemShopCatalog::Reroll(Trial, Error, &Save.WeaponSkillRules, &Stream)) return false;
            State.Subject = Subject;
            State.Preview = MoveTemp(Trial.Offers);
            State.PreviousIds = StockIds(*Stock);
            State.bFinished = false;
            TArray<FString> Lines;
            for (const auto& Row : State.Preview)
            {
                Lines.Add(FString::Printf(TEXT("%s %dG"), *Row.Item.DisplayName.ToString(), RunTownShops::Price(Row.Item, Progress.TownTag)));
            }
            Record.Item = FText::FromString(FString::Join(Lines, TEXT(" · ")));
            return true;
        }
        if (StockIds(*Stock) != State.PreviousIds || State.Preview.IsEmpty()) return false;
        Stock->Offers = State.Preview;
        return true;
    }

    bool Execute(URunSaveGame& Save, FRunPartyMember& Member, FRunMiddlePlay& Play, const FAction& Action, FRandomStream& Stream, FRunTownEncounterRecord& Record, FText& Error)
    {
        const FGameplayTag Tag = Action.Rule->Middle;
        Play.bFinished = true;
        Record.Item = Action.Rule->Description;
        if (Is(Tag, TEXT("Swap")) || Is(Tag, TEXT("Case"))) return ShopAction(Save, Member, Play, Action, Stream, Record, Error);
        if (Is(Tag, TEXT("Credit")) || Is(Tag, TEXT("Pawn.Loan")) || Is(Tag, TEXT("Well.Lower")))
        {
            if (!Eligible(Member, Action.Index)) return false;
            Play.Held = Member.Items[Action.Index];
            if (!RunEquipmentRules::RemoveBagItem(Member, Action.Index, Error)) return false;
            if (Is(Tag, TEXT("Credit")))
            {
                Play.Value = Member.bFreeTownReroll ? 1 : 0;
                Member.bFreeTownReroll = true;
            }
            else if (Is(Tag, TEXT("Pawn")))
            {
                Record.Gold = Play.Value = Action.Value;
                Record.Item = Play.Held.DisplayName;
                Play.bFinished = false;
            }
            else
            {
                if (!Reward(Save, Stream, false, Play.Opposite, Error)) return false;
                Play.bFinished = false;
                Record.Item = FText::FromString(TEXT("메아리 · ") + Slot(Play.Opposite));
            }
        }
        else if (Is(Tag, TEXT("Pawn.Return")) || Is(Tag, TEXT("Well.Return")))
        {
            if (!Give(Member, Play.Held)) return false;
            if (Is(Tag, TEXT("Pawn"))) Record.Gold = -Play.Value - 1;
            Record.Item = Play.Held.DisplayName;
        }
        else if (Is(Tag, TEXT("Well.Deep")))
        {
            Play.Value = 1;
            Play.bFinished = Stream.RandRange(0, 99) < 20;
            const TCHAR* Grades[] = {TEXT("흰색"), TEXT("초록색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
            const int32 Rank = RunWorkshop::Rank(Play.Opposite);
            if (!FMath::IsWithinInclusive(Rank, 0, 4)) return false;
            Record.Item = Play.bFinished ? FText::FromString(TEXT("줄이 끊어졌습니다.")) : FText::FromString(Slot(Play.Opposite) + TEXT(" · ") + Grades[Rank]);
        }
        else if (Is(Tag, TEXT("Well.Trade")))
        {
            if (!Give(Member, Play.Opposite)) return false;
            Record.Item = Play.Opposite.DisplayName;
        }
        else if (Is(Tag, TEXT("Scar")))
        {
            Play.Subject = Action.Subject;
            Record.Item = Action.View.Name;
        }
        else if (Is(Tag, TEXT("Exam")))
        {
            FString Prompt;
            const bool bMatch = Question(Save.TargetRun, Play.Visit, Play.Value, Prompt);
            if (Is(Tag, TEXT("Exam.Cash"))) Record.Gold = 1 << (Play.Value - 1);
            else if (bMatch == Is(Tag, TEXT("Exam.Yes")))
            {
                const int32 Prize = 1 << Play.Value++;
                Play.bFinished = Play.Value >= 4;
                if (Play.bFinished) Record.Gold = Prize;
                Record.Item = FText::FromString(FString::Printf(TEXT("정답 · 장학금 %dG"), Prize));
            }
            else Record.Item = FText::FromString(Prompt + TEXT(" · 오답으로 장학금을 잃었습니다."));
        }
        else if (Is(Tag, TEXT("Stars.Stop"))) Record.Gold = 2;
        else if (Is(Tag, TEXT("Stars.Step")))
        {
            if (Play.Steps.IsEmpty()) Play.Steps.Add(0);
            const int32 Here = Play.Steps.Last();
            const int32 Next = Action.Value;
            for (int32 Index = 1; Index < Play.Steps.Num(); ++Index)
            {
                const int32 A = Play.Steps[Index - 1];
                const int32 B = Play.Steps[Index];
                if ((A == Here && B == Next) || (A == Next && B == Here))
                {
                    Record.Item = FText::FromString(TEXT("같은 길을 다시 지나 별자리가 사라졌습니다."));
                    return true;
                }
            }
            Play.Steps.Add(Next);
            TArray<FString> Path;
            for (int32 Step : Play.Steps) Path.Add(FString::FromInt(Step + 1));
            Record.Item = FText::FromString(FString::Join(Path, TEXT(" → ")));
            TSet<int32> Seen;
            for (int32 Step : Play.Steps) Seen.Add(Step);
            Play.bFinished = Seen.Num() == 5 || Play.Steps.Num() >= 6;
            if (Seen.Num() == 5)
            {
                FRunItemDefinition Prize;
                if (!Reward(Save, Stream, true, Prize, Error) || !Give(Member, Prize)) return false;
                Record.Item = Prize.DisplayName;
            }
        }
        else if (Is(Tag, TEXT("Portrait")))
        {
            const int32 HP = Is(Tag, TEXT("Portrait.Body")) ? 10 : 5;
            if (Member.CurrentHP < HP + 1)
            {
                Error = FText::FromString(TEXT("초상화를 그리고 HP가 1 이상 남아야 합니다."));
                return false;
            }
            Member.CurrentHP -= HP;
        }
        else if (Is(Tag, TEXT("Thread.Center")))
        {
            FRunItemDefinition Prize;
            if (!Reward(Save, Stream, false, Prize, Error) || !Give(Member, Prize)) return false;
            Record.Item = Prize.DisplayName;
        }
        else if (Is(Tag, TEXT("Thread")))
        {
            Play.bFinished = Play.Value++ > 0;
            Record.Gold = Is(Tag, TEXT("Thread.Left")) ? 1 : 2;
        }
        return true;
    }
}

bool RunTownMiddleEvents::Handles(const FEncounter& Event)
{
    return !Event.Options.IsEmpty() && Event.Options[0].Middle.IsValid();
}

bool RunTownMiddleEvents::UsesStock(const FEncounter& Event)
{
    return Handles(Event) && (Is(Event.Options[0].Middle, TEXT("Swap")) || Is(Event.Options[0].Middle, TEXT("Case")));
}

bool RunTownMiddleEvents::Finished(const FRunTownEncounterState& State, const FEncounter& Event, FGuid Owner, int32 Visit)
{
    if (!Handles(Event)) return false;
    const auto& Effect = Event.Options[0].Middle;
    // The first accepted choice fixes the shared battlefield for everyone visiting together.
    // 함께 방문한 파티는 서버가 처음 확정한 전장 환경 한 가지만 사용합니다.
    if (Is(Effect, TEXT("Day")) || Is(Effect, TEXT("Stone"))
        || Is(Effect, TEXT("Moon")))
    {
        return State.Middle.ContainsByPredicate([&](const auto& Row) { return Row.Visit == Visit && Row.Event == Event.Id && Row.bFinished; });
    }
    const auto* Play = Current(State, Event.Id, Owner, Visit);
    return Play && (Play->bFinished || Play->bSettled);
}

void RunTownMiddleEvents::Fill(const URunStateSubsystem& Run, FRunTownEncounterView& View, const FEncounter& Event, const FRunPartyMember& Member, int32 Visit)
{
    if (View.Remaining <= 0 || View.bClosedByTiming) return;
    for (auto& Action : List(Run.GetTargetRunState(), Run.GetEncounterProgress(), Event, Member, Visit)) View.Rituals.Add(MoveTemp(Action.View));
    if (View.Rituals.IsEmpty())
    {
        const FGameplayTag Tag = Event.Options[0].Middle;
        const bool bShop = Is(Tag, TEXT("Swap")) || Is(Tag, TEXT("Case"));
        View.MiddleNotice = FText::FromString(bShop ? TEXT("먼저 장비 상점에 들러 진열을 확인하세요.") : TEXT("조건에 맞는 장비나 대상이 없습니다."));
    }
}

bool RunTownMiddleEvents::Apply(URunSaveGame& Save, FRunPartyMember& Member, const FEncounter& Event, const FRunTownEncounterCommand& Command, FRandomStream Stream, FText& Error)
{
    Error = FText::FromString(TEXT("선택지나 소지품이 바뀌었습니다. 다시 확인해 주세요."));
    if (Command.Wager || Command.WorkshopId.IsValid()
        || Command.TargetId != Member.CharacterId || !Command.Materials.IsEmpty()
        || Command.EquipmentRevision != INDEX_NONE || Command.OptionId.IsNone()) return false;
    auto& Town = Save.TargetRun.TownEncounter;
    const auto Choices = List(Save.TargetRun, Save.EncounterProgress, Event, Member, Command.Visit);
    const auto* Action = Choices.FindByPredicate([&](const auto& Entry) { return Entry.View.Id == Command.OptionId; });
    if (!Action) return false;
    auto* Play = Town.Middle.FindByPredicate([&](const auto& Entry)
    {
        return Entry.Owner == Member.CharacterId && Entry.Visit == Command.Visit && Entry.Event == Event.Id;
    });
    if (!Play)
    {
        Play = &Town.Middle.AddDefaulted_GetRef();
        Play->Owner = Member.CharacterId;
        Play->Event = Event.Id;
        Play->Visit = Command.Visit;
    }
    FRunTownEncounterRecord Record;
    Record.Request = Command;
    Record.OptionId = Action->Rule->Id;
    if (!Execute(Save, Member, *Play, *Action, Stream, Record, Error)) return false;
    Play->Choice = Action->Rule->Middle;
    if (Play->bFinished)
    {
        Play->Preview.Reset();
        Play->PreviousIds.Reset();
        if (!Is(Play->Choice, TEXT("Credit"))) Play->Held = FRunItemDefinition();
        Play->Opposite = FRunItemDefinition();
    }
    const int64 Balance = static_cast<int64>(Member.Gold) + Record.Gold;
    if (Balance < 0 || Balance > MAX_int32)
    {
        Error = FText::FromString(TEXT("필요한 골드가 부족하거나 보유 한도를 넘습니다."));
        return false;
    }
    Member.Gold = static_cast<int32>(Balance);
    TArray<FName> Offered;
    for (const auto& Row : Choices) Offered.Add(Row.View.Id);
    RunChoiceLog::Add(Save, ERunChoiceKind::Service, Event.Id, Member.CharacterId, Command.OptionId, MoveTemp(Offered), Record.Gold);
    Town.Records.Add(MoveTemp(Record));
    Error = FText::GetEmpty();
    return true;
}

void RunTownMiddleEvents::Remember(URunSaveGame& Save, FRunPartyMember& Member)
{
    const int32 Visit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
    auto& Town = Save.TargetRun.TownEncounter;
    for (auto& Play : Town.Middle)
    {
        if (Play.Owner == Member.CharacterId && Play.Visit == Visit && !Play.bSettled
            && Is(Play.Choice, TEXT("Credit")) && Play.Value == 1)
        {
            Play.Value = 0;
            Member.bFreeTownReroll = true;
        }
    }
    if (Save.CompletedNodes.Num() % 2 != 0 || Save.EncounterProgress.TownTag != MiddleTag(TEXT("Town.Theme.Clockwork"))) return;
    const auto& Stock = Save.ItemShopState;
    Town.PreviousStocks.RemoveAll([&](const auto& Entry) { return Entry.Owner == Member.CharacterId && Entry.Shop == Stock.ActiveEncounterId; });
    auto& Before = Town.PreviousStocks.AddDefaulted_GetRef();
    Before.Owner = Member.CharacterId;
    Before.Shop = Stock.ActiveEncounterId;
    Before.Visit = Visit;
    Before.Offers = Stock.Offers;
}

bool RunTownMiddleEvents::Settle(URunSaveGame& Save, bool bWin, const FCombatReport* Report, FText& Error)
{
    const int32 Combat = Save.CompletedNodes.Num();
    if (Combat % 2 != 0 || RunCompanions::IsTrial(Save.TargetRun, Combat)) return true;
    auto& Town = Save.TargetRun.TownEncounter;
    Town.PreviousStocks.Reset();
    for (auto& Play : Town.Middle)
    {
        if (Play.bSettled || Play.Visit != RunTownServices::VisitNumber(Combat)) continue;
        auto* Owner = Save.Party.FindByPredicate([&](const auto& Entry) { return Entry.CharacterId == Play.Owner; });
        if (!Owner) return false;
        if ((Is(Play.Choice, TEXT("Credit")) && bWin) || (Is(Play.Choice, TEXT("Well")) && !Play.bFinished))
        {
            if (!Give(*Owner, Play.Held))
            {
                Error = FText::FromString(TEXT("맡긴 장비를 돌려받을 수 없습니다."));
                return false;
            }
        }
        if (bWin && Report && Is(Play.Choice, TEXT("Scar")))
        {
            int32 Bounty = 0;
            TSet<int32> Killed;
            for (const auto& Line : Report->Lines)
            {
                if (Line.Kills <= 0 || !Report->Units.IsValidIndex(Line.Target) || Killed.Contains(Line.Target)) continue;
                const auto& Unit = Report->Units[Line.Target];
                if (!Unit.bEnemy || Unit.MonsterId != Play.Subject) continue;
                Bounty += 2;
                Killed.Add(Line.Target);
            }
            if (Bounty > 0 && Owner->Gold <= MAX_int32 - Bounty)
            {
                Owner->Gold += Bounty;
                RunChoiceLog::Add(Save, ERunChoiceKind::Service, Play.Event, Play.Owner, Play.Subject, {}, Bounty);
            }
        }
        Play.bSettled = true;
        Play.Held = FRunItemDefinition();
        Play.Opposite = FRunItemDefinition();
        Play.PreviousIds.Reset();
        Play.Preview.Reset();
    }
    return true;
}

bool RunTownMiddleEvents::Validate(const URunSaveGame& Save)
{
    const auto& Town = Save.TargetRun.TownEncounter;
    const int32 Visit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
    TSet<FGuid> Instances;
    const auto ValidItem = [&](const FRunItemDefinition& Item)
    {
        FText Error;
        if (Instances.Contains(Item.ItemInstanceId) || !RunWeaponSkillRules::ValidateGeneratedCopy(Item, Save.WeaponSkillRules, Error)) return false;
        if (Item.Tags.HasTag(RunItemCatalog::GetTrophyTag()) || Item.IsFutureLoan()
            || Item.IsSealed() || Item.Woven.IsValid() || Item.bSaleLocked) return false;
        const auto* Base = Save.ItemShopState.Catalog.FindByPredicate([&](const auto& Row) { return RunItemShopCatalog::IsSameCatalogItem(Row, Item); });
        if (!Base) return false;
        auto Clean = Item;
        Clean.Upgrade = {};
        Clean.Inscription = {};
        Clean.LakeMetal = {};
        Clean.AmmoSpent = 0;
        Clean.FutureWinsNeeded = INDEX_NONE;
        if (!RunItemShopCatalog::IsSameBaseDefinition(*Base, Clean)) return false;
        for (const auto& Member : Save.Party)
        {
            if (Member.Items.ContainsByPredicate([&](const auto& Row) { return Row.ItemInstanceId == Item.ItemInstanceId; })) return false;
        }
        Instances.Add(Item.ItemInstanceId);
        return true;
    };
    for (const auto& Play : Town.Middle)
    {
        const auto* Event = RunTownEncounters::Find(Play.Event);
        if (!Event || !Handles(*Event) || !FMath::IsWithinInclusive(Play.Visit, 1, Visit)
            || Current(Town, Play.Event, Play.Owner, Play.Visit) != &Play
            || (Play.Visit < Visit && !Play.bSettled)) return false;
        const auto Last = Town.Records.FindLastByPredicate([&](const auto& Row)
        {
            return Row.Request.CharacterId == Play.Owner && Row.Request.Visit == Play.Visit && Row.Request.EncounterId == Play.Event;
        });
        if (Last == INDEX_NONE) return false;
        const auto* Option = Event->FindOption(Town.Records[Last].OptionId);
        if (!Option || Option->Middle != Play.Choice) return false;
        const auto& LastOrder = Town.Records[Last].Request;
        const bool bPreview = Is(Play.Choice, TEXT("Case.Preview")) || Is(Play.Choice, TEXT("Swap.Preview"));
        const bool bPending = bPreview || Is(Play.Choice, TEXT("Pawn.Loan"))
            || Is(Play.Choice, TEXT("Well.Lower"));
        if (bPending && Play.bFinished) return false;
        const bool bMayContinue = bPending || Is(Play.Choice, TEXT("Well.Deep"))
            || Is(Play.Choice, TEXT("Exam")) || Is(Play.Choice, TEXT("Stars.Step")) || Is(Play.Choice, TEXT("Thread"));
        if (!bMayContinue && !Play.bFinished) return false;
        if (bPreview && !Play.bSettled)
        {
            const auto* Personal = Save.PersonalStates.FindByPredicate([&](const auto& Row) { return Row.CharacterId == Play.Owner; });
            const auto& Stocks = Personal ? Personal->Stocks : Save.EncounterProgress.TownStocks;
            if (Play.Subject.IsNone() || Play.Preview.IsEmpty()
                || Play.PreviousIds.IsEmpty() || !Stocks.ContainsByPredicate([&](const auto& Stock) { return Stock.EncounterId == Play.Subject; })) return false;
        }
        else if (!Play.Preview.IsEmpty() || !Play.PreviousIds.IsEmpty()) return false;
        if (Is(Play.Choice, TEXT("Thread")))
        {
            const int32 Steps = Is(Play.Choice, TEXT("Thread.Center")) ? 0 : LastOrder.ExpectedUses + 1;
            if (Play.Value != Steps || Steps > 2 || Play.bFinished != (Steps != 1)) return false;
        }
        if (Is(Play.Choice, TEXT("Credit")) && !FMath::IsWithinInclusive(Play.Value, 0, 1)) return false;
        const bool bWell = Is(Play.Choice, TEXT("Well")) && !Play.bFinished && !Play.bSettled;
        const bool bHeld = bWell || (!Play.bSettled && (Is(Play.Choice, TEXT("Credit")) || Is(Play.Choice, TEXT("Pawn.Loan"))));
        if (bHeld != Play.Held.ItemInstanceId.IsValid() || bWell != Play.Opposite.ItemInstanceId.IsValid()
            || (bHeld && !ValidItem(Play.Held)) || (bWell && !ValidItem(Play.Opposite))) return false;
        if (bHeld)
        {
            const auto* Deposit = Town.Records.FindByPredicate([&](const auto& Row)
            {
                return Row.Request.CharacterId == Play.Owner && Row.Request.Visit == Play.Visit
                    && Row.Request.EncounterId == Play.Event && Row.Request.ExpectedUses == 0;
            });
            if (!Deposit || Deposit->Request.OptionId.ToString() != Deposit->OptionId.ToString() + TEXT("_") + Play.Held.ItemInstanceId.ToString()) return false;
        }
        if (Is(Play.Choice, TEXT("Exam")))
        {
            if (!FMath::IsWithinInclusive(Play.Value, 0, 4) || LastOrder.ExpectedUses > 3) return false;
            const bool bCorrect = Play.Value == LastOrder.ExpectedUses + 1;
            if (!bCorrect && Play.Value != LastOrder.ExpectedUses) return false;
            if (Play.bFinished != (!bCorrect || Play.Value == 4)) return false;
        }
        if (Is(Play.Choice, TEXT("Pawn.Loan")) && !Play.bSettled && Play.Value != RunWorkshop::Rank(Play.Held) + 2) return false;
        if (Is(Play.Choice, TEXT("Stars")))
        {
            if (Play.Steps.IsEmpty() || Play.Steps.Num() > 6 || Play.Steps[0] != 0) return false;
            for (int32 Star : Play.Steps) if (!FMath::IsWithinInclusive(Star, 0, 4)) return false;
        }
        if (Is(Play.Choice, TEXT("Scar")) && !Save.TargetRun.LevelDesign.Catalog.ContainsByPredicate([&](const auto& Row) { return Row.MonsterId == Play.Subject; })) return false;
        for (const auto& Product : Play.Preview) if (Product.bSold || !ValidItem(Product.Item)) return false;
    }
    for (const auto& Before : Town.PreviousStocks)
    {
        if (Before.Visit != Visit || Before.Shop.IsNone() || !Before.Owner.IsValid()
            || !Save.Party.ContainsByPredicate([&](const auto& Member) { return Member.CharacterId == Before.Owner; })) return false;
        for (const auto& Product : Before.Offers) if (!Product.bSold && !ValidItem(Product.Item)) return false;
    }
    for (const auto& Record : Town.Records)
    {
        const auto& Order = Record.Request;
        const auto* Event = RunTownEncounters::Find(Order.EncounterId);
        if (!Event || !Handles(*Event)) continue;
        if (!Current(Town, Event->Id, Order.CharacterId, Order.Visit)
            || Order.EquipmentRevision != INDEX_NONE || Order.WorkshopId.IsValid()
            || Order.Wager != 0 || Order.TargetId != Order.CharacterId) return false;
        const auto* Pick = Event->FindOption(Record.OptionId);
        if (!Pick) return false;
        const auto Tag = Pick->Middle;
        const bool bDynamic = Is(Tag, TEXT("Credit")) || Is(Tag, TEXT("Well.Lower"))
            || Is(Tag, TEXT("Pawn.Loan")) || Is(Tag, TEXT("Swap.Buy")) || Is(Tag, TEXT("Case.Buy"))
            || Is(Tag, TEXT("Swap.Preview")) || Is(Tag, TEXT("Case.Preview"));
        const FString Prefix = Record.OptionId.ToString() + TEXT("_");
        if (bDynamic)
        {
            FGuid Instance;
            const FString Key = Order.OptionId.ToString();
            if (!Key.StartsWith(Prefix) || !FGuid::ParseExact(Key.Mid(Prefix.Len()), EGuidFormats::Digits, Instance)
                || !Instance.IsValid()) return false;
        }
        else if (Is(Tag, TEXT("Stars.Step")) || Is(Tag, TEXT("Scar.Mark")))
        {
            if (!Order.OptionId.ToString().StartsWith(Prefix)) return false;
        }
        else if (Order.OptionId != Record.OptionId) return false;
    }
    return true;
}
