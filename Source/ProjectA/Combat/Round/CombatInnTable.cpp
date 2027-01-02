#include "Combat/Round/CombatInnTable.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunInnCombat.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

double FCombatInnTable::Now() const
{
    return Round->SimulationTime;
}

bool FCombatInnTable::Alive(int32 Index) const
{
    return Diners.IsValidIndex(Index)
        && Round->View.Units.IsValidIndex(Index)
        && IsValid(Round->View.Units[Index].Unit)
        && Round->View.Units[Index].Unit->IsUnitAlive()
        && Round->View.Units[Index].Unit->GetAttributeSet()->GetHP() > 0.f;
}

FVector FCombatInnTable::Location(int32 Index) const
{
    return Round->View.Units[Index].Unit->GetActorLocation();
}

TArray<int32> FCombatInnTable::Near(int32 Index, FVector Center, float Radius, bool bAllies) const
{
    TArray<int32> Found;
    for (int32 Other = 0; Other < Diners.Num(); ++Other)
    {
        if (Alive(Other)
            && (Round->View.Units[Other].bEnemy == Round->View.Units[Index].bEnemy) == bAllies
            && FVector::DistSquared2D(Location(Other), Center) <= FMath::Square(Radius)) Found.Add(Other);
    }
    Found.StableSort([&](int32 A, int32 B) { return FVector::DistSquared2D(Location(A), Center) < FVector::DistSquared2D(Location(B), Center); });
    return Found;
}

void FCombatInnTable::Damage(int32 Source, int32 Target, float Amount, const TCHAR* Label, bool bReflect)
{
    if (!Alive(Target) || Amount <= 0.f) return;
    const auto Origin = bReflect ? ECombatReportOrigin::Reflect : ECombatReportOrigin::Passive;
    Round->ApplyStatusDamage(Target, Round->View.Units[Source].Unit, ProjectACombatTags::Skill_Attack_Magic, Amount, Label, nullptr, Origin);
}

void FCombatInnTable::Heal(int32 Index, int32 Target, float Amount)
{
    if (Alive(Target)) CombatItemPassives::Grant(Round->View.Units[Target], Amount, true, Round->View.Units[Index].Unit);
}

void FCombatInnTable::AddStatus(int32 Source, int32 Target, FGameplayTag Status, int32 Value)
{
    if (!Alive(Target) || Value <= 0) return;
    FCombatRoundSkill Carrier;
    CombatItemPassives::Add(Carrier, Status, Value);
    CombatItemPassives::FState Neutral;
    CombatItemPassives::LimitStatuses(Neutral, Round->Passives[Target], Round->View.Units[Target], Carrier.StatusApplications, Now());
    Round->ApplyStatusesFromHit(Target, Carrier, Source);
}

void FCombatInnTable::Start(ACombatRoundCoordinator& Owner)
{
    Round = &Owner;
    Diners.Reset();
    Round->CombatReport.InnAchievements.Reset();
    const auto* Instance = Owner.GetGameInstance();
    const URunStateSubsystem* Run = Instance ? Instance->GetSubsystem<URunStateSubsystem>() : nullptr;
    if (!Run || !Run->IsTargetRun() || Run->GetPhase() != ERunPhase::Combat) return;
    const auto& Seats = Run->GetTargetRunState().InnTable.Seats;
    if (Seats.IsEmpty()) return;
    for (int32 Index = 0; Index < Owner.View.Units.Num(); ++Index)
    {
        const auto& Unit = Owner.View.Units[Index];
        if (Unit.bEnemy || !IsValid(Unit.Unit)) continue;
        const int32 Slot = Unit.Unit->GetTacticSlot();
        const auto* Member = Run->GetPartyMembers().FindByPredicate([Slot](const FRunPartyMember& M) { return M.bCreated && M.SlotIndex == Slot; });
        const auto* Seat = Member ? Seats.Find(Member->CharacterId) : nullptr;
        if (!Seat || !Seat->Active.IsValid()) continue;
        if (Diners.IsEmpty()) Diners.SetNum(Owner.View.Units.Num());
        Configure(Index, *Seat, *Member);
    }
}

void FCombatInnTable::Configure(int32 Index, const FRunInnSeat& Seat, const FRunPartyMember& Member)
{
    if (!Alive(Index)) return;
    auto& D = Diners[Index];
    D.Order = Seat.Active;
    D.MonsterId = Seat.MonsterId;
    auto& Unit = Round->View.Units[Index];
    const FGameplayTag Slot = RunInnCombat::WornSlot(Member, Seat.ItemId);
    if (D.Is(TEXT("Town.Guest.Ran")) || D.Is(TEXT("Town.Guest.Isol")) || D.Is(TEXT("Town.Guest.Tan")))
    {
        if (!Slot.IsValid())
        {
            D.Order = {};
            return;
        }
        if (D.Is(TEXT("Town.Guest.Tan")))
        {
            for (auto& Skill : Round->Skills)
            {
                if (Skill.Variant.UnitId == Unit.UnitId) RunInnCombat::TuneSlash(Skill, Slot, D.Order);
            }
        }
        if (D.Is(TEXT("Town.Guest.Isol")))
        {
            auto& Gear = Round->Passives[Index];
            const float Delta = D.Is(TEXT("Town.Guest.Isol.Tight")) ? 0.15f : -0.05f;
            Gear.BaseSpeed = FMath::Clamp(Gear.BaseSpeed + Delta, 0.f, 0.5f);
            if (Gear.Boost > 0.f) Gear.Boost = FMath::Clamp(Gear.Boost + Delta, 0.f, 0.5f);
        }
    }
    if (D.Use(TEXT("Town.Meal.Basic")))
    {
        D.Amount = Unit.Unit->GetAttributeSet()->GetShield();
        CombatItemPassives::Grant(Unit, 8.f);
        D.OpeningWard = FMath::Clamp(Unit.Unit->GetAttributeSet()->GetShield() - D.Amount, 0.f, 8.f);
        D.Next = 3.0;
    }
    if (D.Is(TEXT("Town.Meal.TreasureChest"))) D.Count = FMath::Clamp(Member.Gold / 10, 0, 3);
    if (D.Is(TEXT("Town.Meal.Colosseum"))) Challenge(Index);
}

void FCombatInnTable::Earn(int32 Index, int32 Target)
{
    const auto& Unit = Round->View.Units[Index];
    if (!Unit.bEnemy && Unit.Unit->GetTacticSlot() != INDEX_NONE) Round->CombatReport.InnAchievements.FindOrAdd(Unit.Unit->GetTacticSlot()) = Target;
}

void FCombatInnTable::Challenge(int32 Index)
{
    auto& D = Diners[Index];
    if (!D.Ready(TEXT("Town.Meal.Colosseum")) || !Alive(Index)) return;
    int32 Enemy = INDEX_NONE;
    for (int32 Other = 0; Other < Diners.Num(); ++Other)
    {
        if (!Alive(Other) || Round->View.Units[Other].bEnemy == Round->View.Units[Index].bEnemy) continue;
        if (Enemy != INDEX_NONE) return;
        Enemy = Other;
    }
    if (Enemy == INDEX_NONE) return;
    D.bUsed = true;
    D.Target = Enemy;
    D.Next = Now() + 3.0;
}

void FCombatInnTable::Advance()
{
    for (int32 Index = 0; Index < Diners.Num(); ++Index)
    {
        auto& D = Diners[Index];
        if (D.Order.IsValid()) TickDiner(Index);
    }
}

void FCombatInnTable::TickDiner(int32 Index)
{
    using namespace ProjectACombatTags;
    auto& D = Diners[Index];
    auto& Entry = Round->View.Units[Index];
    if (D.Steps > 0 && Now() + 0.00001 >= D.Next) Pulse(Index);
    if (!Alive(Index)) return;
    const auto& Gear = Round->Passives[Index];
    if (D.OpeningWard > 0.f && Now() >= D.Next)
    {
        auto* Stats = Entry.Unit->GetAttributeSet();
        Stats->SetShield(FMath::Max(0.f, Stats->GetShield() - D.OpeningWard));
        D.OpeningWard = 0.f;
    }
    if (D.Is(TEXT("Town.Meal.WhiteOrbit")) && D.bUsed && D.Next > 0.0 && Now() >= D.Next)
    {
        D.Next = 0.0;
        Heal(Index, Index, FMath::Min(10.f, D.Amount * 0.5f));
    }
    if (D.Is(TEXT("Town.Meal.Clockwork")) && Now() >= 3.0 && !D.bUsed)
    {
        if (!D.bRecorded)
        {
            D.bRecorded = true;
            for (const FName Id : Entry.SkillIds)
            {
                const auto* Skill = Round->FindSkill(Id, Entry.UnitId);
                if (Skill) D.StoredGauge.Add(Id, FMath::Min(Round->Charges[Index].Value, Round->GetChargeGauge(Index, *Skill)));
            }
        }
        if (Now() >= 6.0)
        {
            D.bUsed = true;
            for (auto& Pair : D.StoredGauge) Pair.Value = FMath::Max(0.f, Pair.Value - Round->Charges[Index].Value);
        }
    }
    if (Now() >= 4.0 && D.Use(TEXT("Town.Meal.Sanctuary")))
    {
        int32 Highest = 0;
        FGameplayTag Chosen;
        for (const FGameplayTag& Tag : TArray<FGameplayTag>{Status_Burning, Status_Poisoned, Status_Bleeding})
        {
            const int32 Value = CombatStatusRules::GetValue(Entry.Statuses, Tag);
            if (Value <= Highest) continue;
            Highest = Value;
            Chosen = Tag;
        }
        if (Chosen.IsValid()) CombatItemPassives::Remove(Entry, Chosen);
    }
    if (CombatItemPassives::Fraction(Entry) <= 0.5f && D.Use(TEXT("Town.Meal.Moonlight"))) D.Next = Now() + 2.0;
    if (D.Ready(TEXT("Town.Guest.Bom.Walk")) && Now() <= 5.0 && Gear.WalkTotal >= 500.f)
    {
        D.bUsed = true;
        Earn(Index);
    }
    if (D.Ready(TEXT("Town.Guest.Ran.Feet")) && Gear.WalkTotal >= 400.f)
    {
        D.bUsed = true;
        Earn(Index);
    }
    if (D.Ready(TEXT("Town.Guest.Bom.Stand")))
    {
        if (D.WalkSince != Gear.StillSince)
        {
            D.WalkSince = Gear.StillSince;
            D.Count = 0;
        }
        if (Now() - D.WalkSince >= 3.0 && D.Count >= 2)
        {
            D.bUsed = true;
            Earn(Index);
        }
    }
}

void FCombatInnTable::Pulse(int32 Index)
{
    auto& D = Diners[Index];
    --D.Steps;
    D.Next += 1.0;
    if (D.Is(TEXT("Town.Meal.WorldTree")))
    {
        for (const int32 Ally : Near(Index, D.Origin, 200.f, true)) Heal(Index, Ally, 2.f);
    }
    if (D.Is(TEXT("Town.Meal.Giant"))) Damage(Index, Index, 4.f, TEXT("한입짜리 통감자"));
    if (D.Is(TEXT("Town.Meal.Festival")))
    {
        for (const int32 Target : {D.Target, D.SecondTarget})
        {
            if (!Diners.IsValidIndex(Target) || !IsValid(Round->View.Units[Target].Unit)) continue;
            for (int32 Other : Near(Index, Location(Target), 100.f, false)) AddStatus(Index, Other, ProjectACombatTags::Status_Burning, 3);
        }
    }
    if (D.Is(TEXT("Town.Meal.WaterCity")))
    {
        for (int32 Other : Near(Index, D.Origin, 100000.f, false))
        {
            const auto* Capsule = Round->View.Units[Other].Unit->GetCapsuleComponent();
            const FVector Local = D.Forward.Rotation().UnrotateVector(Location(Other) - D.Origin);
            if (!CombatSkillVariants::Intersects(D.Area, Local, Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight())) continue;
            Damage(Index, Other, D.Amount, TEXT("연잎 새우찜"));
        }
    }
}

void FCombatInnTable::Charge(int32 Index, float Added, double Time)
{
    if (!Diners.IsValidIndex(Index) || !Diners[Index].Is(TEXT("Town.Meal.Cyberpunk"))) return;
    if (Time < 3.0) Diners[Index].AttackGauge += Added * 0.25f;
    else if (Time < 5.0) Diners[Index].AttackGauge -= Added * 0.2f;
}

float FCombatInnTable::Gauge(int32 Index, const FCombatRoundSkill& Skill, float Value) const
{
    if (!Diners.IsValidIndex(Index)) return Value;
    const auto& D = Diners[Index];
    if (D.bUsed && !D.StoredGauge.IsEmpty()) Value += D.StoredGauge.FindRef(Skill.SkillId);
    if (D.AttackGauge != 0.f && CombatItemPassives::IsAttack(Skill)) Value += D.AttackGauge;
    return FMath::Max(0.f, Value);
}

bool FCombatInnTable::Plans(int32 Index) const
{
    if (!Diners.IsValidIndex(Index)) return false;
    const auto& D = Diners[Index];
    return D.CurseUntil > Now()
        || D.Ready(TEXT("Town.Meal.MagicSchool"))
        || (D.Ready(TEXT("Town.Meal.Bamboo")) && Round->Passives[Index].WalkTotal >= 300.f);
}

int32 FCombatInnTable::Cost(int32 Index, int32 Original) const
{
    if (!Diners.IsValidIndex(Index) || Original <= 0) return Original;
    const auto& D = Diners[Index];
    return Original + (D.CurseUntil > Now() ? 1 : 0) - (D.Ready(TEXT("Town.Meal.MagicSchool")) ? 1 : 0);
}

bool FCombatInnTable::Allows(int32 Source, int32 Target, bool bPreferred, bool bApproach) const
{
    if (!Diners.IsValidIndex(Source) || !Diners.IsValidIndex(Target)
        || Round->View.Units[Source].bEnemy == Round->View.Units[Target].bEnemy) return true;
    const auto& D = Diners[Source];
    if (!bApproach && D.InkUntil > Now() && FVector::DistSquared2D(Location(Source), Location(Target)) > 90000.0) return false;
    if (!bPreferred) return true;
    if (D.SecondTarget != INDEX_NONE && D.Is(TEXT("Town.Meal.Capital"))) return Target == D.SecondTarget;
    return !Diners[Target].Is(TEXT("Town.Meal.Moonlight")) || Diners[Target].Next <= Now();
}

void FCombatInnTable::Prepare(int32 Index, FCombatRoundSkill& Skill, bool bConsume)
{
    if (!Diners.IsValidIndex(Index)
        || !Diners[Index].Ready(TEXT("Town.Meal.Bamboo"))
        || Round->Passives[Index].WalkTotal < 300.f
        || !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) return;
    Skill.HitRange += 100.f;
    if (Skill.Variant.LengthCm > 0.f) Skill.Variant.LengthCm += 100.f;
    if (Skill.bUseEffectCollision && !Skill.Variant.Shape.IsValid())
    {
        Skill.EffectHalfExtent.X += 50.f;
        Skill.EffectOffset.X += 50.f;
    }
    if (bConsume) Diners[Index].bUsed = true;
}

void FCombatInnTable::Cast(int32 Index, const FCombatRoundSkill& Skill, int32 CostMP, bool bPaid)
{
    if (!Diners.IsValidIndex(Index)) return;
    auto& D = Diners[Index];
    D.SpentMP = CostMP;
    if (bPaid)
    {
        D.CurseUntil = 0.0;
        D.Use(TEXT("Town.Meal.MagicSchool"));
    }
    if (CostMP > 0 && D.Ready(TEXT("Town.Meal.Caravan")))
    {
        if (D.FirstSpell.IsNone()) D.FirstSpell = Skill.SkillId;
        else if (D.FirstSpell != Skill.SkillId)
        {
            D.bUsed = true;
            auto* Actor = Round->View.Units[Index].Unit.Get();
            Actor->SetCurrentMP(FMath::Min(Actor->GetMaxMP(), Actor->GetCurrentMP() + FMath::Min(CostMP, 2)));
        }
    }
    D.AttackGauge = 0.f;
    if (D.bUsed) D.StoredGauge.Reset();
    if (!CombatItemPassives::IsAttack(Skill)) return;
    if (D.Is(TEXT("Town.Meal.Capital"))) D.SecondTarget = INDEX_NONE;
    if (D.Ready(TEXT("Town.Meal.Festival")) || D.Ready(TEXT("Town.Guest.Sori.Two"))) D.Target = INDEX_NONE;
    D.FirstDamage.Reset();
    if (Round->Passives[Index].AttackCount == 4)
    {
        if (D.Use(TEXT("Town.Meal.WorldTree")))
        {
            D.Origin = Location(Index);
            D.Next = Now() + 1.0;
            D.Steps = 3;
        }
        if (D.Use(TEXT("Town.Guest.Ran.Hands"))) Earn(Index);
    }
}

void FCombatInnTable::Released(int32 Index, const FCombatRoundSkill& Skill, FVector Aim)
{
    if (!Diners.IsValidIndex(Index) || Skill.Kind != ECombatRoundSkillKind::GroundAttack
        || !CombatItemPassives::IsAttack(Skill)
        || !Diners[Index].Use(TEXT("Town.Meal.WaterCity"))) return;
    auto& D = Diners[Index];
    D.Area = Skill.Variant;
    D.Origin = Aim;
    D.Forward = (Aim - Location(Index)).GetSafeNormal2D();
    if (!D.Area.Shape.IsValid())
    {
        D.Area.Shape = FGameplayTag::RequestGameplayTag(TEXT("Skill.Shape.Area.Circle"));
        D.Area.LengthCm = Skill.HitRange;
    }
    FCombatRoundSkill Base = Skill;
    auto* Actor = Round->View.Units[Index].Unit.Get();
    if (Actor->CharacterEquipment && Actor->CharacterEquipment->HasEquipmentLoadout()) CombatSkillExecution::ResolveEquippedPower(Actor->CharacterEquipment->GetEquipment(), Base);
    const auto& StatTags = Skill.Variant.UnitId == INDEX_NONE ? Skill.EffectTags : Skill.Variant.OriginalTags;
    D.Amount = (Base.Power + Actor->GetAttackStatBonus(StatTags)) * Base.Variant.PowerScale * 0.3f;
    D.Steps = 1;
    D.Next = Now() + 1.0;
}

void FCombatInnTable::Settled(int32 Index)
{
    if (!Alive(Index) || !Diners[Index].Ready(TEXT("Town.Meal.GoblinJunk")) || !Round->Passives[Index].Contacts.IsEmpty()) return;
    auto& D = Diners[Index];
    auto& Action = Round->Actions[Index];
    if (D.SpentMP <= 0 && Action.PendingAmmoCost <= 0) return;
    D.bUsed = true;
    auto* Unit = Round->View.Units[Index].Unit.Get();
    Unit->SetCurrentMP(FMath::Min(Unit->GetMaxMP(), Unit->GetCurrentMP() + D.SpentMP));
    Action.PendingAmmoCost = 0;
}

void FCombatInnTable::Modify(int32 Source, int32 Target, const FCombatRoundSkill& Skill, float& Power)
{
    if (!Diners.IsValidIndex(Source) || !Diners.IsValidIndex(Target)) return;
    auto& A = Diners[Source];
    auto& B = Diners[Target];
    const float Gap = Round->View.Units[Target].HP - Round->View.Units[Source].HP;
    if (Gap > 0.f && A.Use(TEXT("Town.Meal.OrcTribe"))) Power += FMath::Min(10.f, FMath::FloorToFloat(Gap * 0.1f));
    if (A.Is(TEXT("Town.Meal.ThiefAlley")) && A.bUsed && A.Target != Target)
    {
        Power += A.Amount;
        A.Amount = 0.f;
    }
    if (A.Ready(TEXT("Town.Meal.Circus")) && A.FirstDamage.Contains(Target))
    {
        A.bUsed = true;
        Power += FMath::Min(9.f, A.FirstDamage.FindRef(Target) * 0.5f);
    }
    if (A.Is(TEXT("Town.Meal.Colosseum")) && A.Target == Target && Now() < A.Next) Power *= 1.2f;
    if (B.Is(TEXT("Town.Meal.Colosseum")) && B.Target == Source && Now() < B.Next) Power *= 1.2f;
}

void FCombatInnTable::Guard(int32 Source, int32 Target, const FCombatRoundSkill& Skill, float& Power)
{
    if (!Diners.IsValidIndex(Source) || !Diners.IsValidIndex(Target) || Power <= 0.f) return;
    auto& D = Diners[Target];
    if (D.Count > 0 && D.Is(TEXT("Town.Meal.TreasureChest")) && CombatSkillExecution::IsPhysical(Skill.EffectTags))
    {
        --D.Count;
        Power = FMath::Max(0.f, Power - 4.f);
    }
    if (Power >= 20.f && D.Use(TEXT("Town.Meal.Giant")))
    {
        Power -= 12.f;
        D.Steps = 3;
        D.Next = Now() + 1.0;
    }
    for (int32 Other = 0; Other < Diners.Num() && Power > 0.f; ++Other)
    {
        if (Target == Other || !Alive(Other)
            || !Diners[Other].Ready(TEXT("Town.Meal.KnightFortress"))
            || Round->View.Units[Other].bEnemy != Round->View.Units[Target].bEnemy
            || FVector::DistSquared2D(Location(Other), Location(Target)) > 40000.0) continue;
        const float Taken = FMath::Min3(8.f, Power, Round->View.Units[Other].HP - 1.f);
        if (Taken <= 0.f) continue;
        Diners[Other].bUsed = true;
        Power -= Taken;
        Round->CombatReport.RecordLink(Other, Target, ECombatLinkKind::SharedDamage, Taken);
        Damage(Source, Other, Taken, TEXT("초소의 단단한 건빵"));
    }
}

void FCombatInnTable::Contract(int32 Source, int32 Target, float Lost)
{
    auto& A = Diners[Source];
    auto& B = Diners[Target];
    if (A.Ready(TEXT("Town.Guest.Sori.Three")) && ++A.Hits.FindOrAdd(Target) >= 3)
    {
        A.bUsed = true;
        Earn(Source);
    }
    if (A.Ready(TEXT("Town.Guest.Sori.Two")))
    {
        if (A.Target == INDEX_NONE) A.Target = Target;
        else if (A.Target != Target)
        {
            A.bUsed = true;
            Earn(Source);
        }
    }
    if (A.Ready(TEXT("Town.Guest.Bom.Stand")))
    {
        const double Still = Round->Passives[Source].StillSince;
        if (A.WalkSince != Still) A.Count = 0;
        A.WalkSince = Still;
        if (++A.Count >= 2 && Now() - Still >= 3.0)
        {
            A.bUsed = true;
            Earn(Source);
        }
    }
    if (A.Use(TEXT("Town.Guest.Dam.First")) && Round->CombatReport.Units.IsValidIndex(Target)
        && Round->CombatReport.Units[Target].MonsterId == A.MonsterId) Earn(Source, Target);
    if (A.Is(TEXT("Town.Guest.Jin.Vanguard")) && A.Target == INDEX_NONE) A.Target = Target;
    if (B.Is(TEXT("Town.Guest.Jin.Revenge")) && B.Target == INDEX_NONE && Lost > 0.f) B.Target = Source;
}

void FCombatInnTable::Impact(int32 Source, int32 Target, const FCombatRoundSkill& Skill, float Health, float Shield, bool bDirect)
{
    using namespace ProjectACombatTags;
    if (!Diners.IsValidIndex(Source) || !Diners.IsValidIndex(Target)) return;
    auto& A = Diners[Source];
    auto& B = Diners[Target];
    auto& Attacker = Round->View.Units[Source];
    auto& Recipient = Round->View.Units[Target];
    const auto* Stats = Recipient.Unit->GetAttributeSet();
    const float Lost = FMath::Max(0.f, Health - Stats->GetHP());
    const float Actual = Lost + FMath::Max(0.f, Shield - Stats->GetShield());
    if (!bDirect)
    {
        if (Source != Target && Attacker.bEnemy == Recipient.bEnemy
            && (Stats->GetHP() > Health || Stats->GetShield() > Shield)
            && A.Use(TEXT("Town.Meal.Capital")))
        {
            A.Target = Target;
            A.Next = Now() + 4.0;
        }
        return;
    }
    if (Attacker.bEnemy == Recipient.bEnemy) return;
    Contract(Source, Target, Lost);
    if (A.Ready(TEXT("Town.Meal.Circus"))) A.FirstDamage.Add(Target, Actual);
    if (Actual > 0.f && A.Ready(TEXT("Town.Meal.Vampire")))
    {
        CombatItemPassives::Leech(Round->Passives[Source], Attacker, FMath::Min(5.f, Actual * 0.3f), Now());
        if (++A.Count >= 2) A.bUsed = true;
    }
    if (!Alive(Target))
    {
        if (A.Use(TEXT("Town.Meal.ThiefAlley")))
        {
            A.Amount = FMath::Clamp(Skill.Power - Health - Shield, 0.f, 10.f);
            A.Target = Target;
        }
        if (A.Is(TEXT("Town.Guest.Dam.Last")) && Round->CombatReport.Units.IsValidIndex(Target)
            && Round->CombatReport.Units[Target].MonsterId == A.MonsterId) Earn(Source, Target);
    }
    if (A.Ready(TEXT("Town.Meal.Festival")))
    {
        if (A.Target == INDEX_NONE) A.Target = Target;
        else if (A.Target != Target)
        {
            A.SecondTarget = Target;
            A.bUsed = true;
            A.Next = Now() + 1.0;
            A.Steps = 1;
        }
    }
    for (auto& Other : Diners)
    {
        if (Other.Target != Source || Now() >= Other.Next || !Other.Is(TEXT("Town.Meal.Capital"))) continue;
        Other.Target = INDEX_NONE;
        Other.SecondTarget = Target;
    }
    if (A.Use(TEXT("Town.Meal.Volcano")))
    {
        const int32 Before = CombatStatusRules::GetValue(Recipient.Statuses, Status_Burning);
        AddStatus(Source, Target, Status_Burning, 3);
        if (CombatStatusRules::GetValue(Recipient.Statuses, Status_Burning) > Before) B.bHoldBurn = true;
    }
    if (A.Use(TEXT("Town.Meal.Mushroom")))
    {
        AddStatus(Source, Target, Status_Poisoned, 2);
        A.Target = Target;
    }
    if (A.Use(TEXT("Town.Meal.Witch"))) B.CurseUntil = Now() + 4.0;
    if (A.Use(TEXT("Town.Meal.SaltLake"))) B.SaltUntil = Now() + 4.0;
    if (FVector::DistSquared2D(Location(Source), Location(Target)) > 90000.0 && A.Use(TEXT("Town.Meal.Spider"))) B.WebUntil = Now() + 3.0;
    if (B.Is(TEXT("Town.Meal.WhiteOrbit")) && Now() < B.Next) B.Amount += Lost;
    if (Actual > 0.f && B.Use(TEXT("Town.Meal.Abyss"))) A.InkUntil = Now() + 3.0;
    if (CombatSkillExecution::IsPhysical(Skill.EffectTags) && B.Use(TEXT("Town.Meal.DwarfMine")))
    {
        float Armor = Recipient.Unit->NaturalArmor;
        if (Round->TownRules.IsValidIndex(Target)) Armor += Round->TownRules[Target].Armor;
        if (Recipient.Unit->CharacterEquipment)
        {
            for (const auto& Gear : Recipient.Unit->CharacterEquipment->GetEquipment()) Armor += Gear.Armor;
        }
        A.ArmorLoss = FMath::Clamp(FMath::FloorToFloat(Armor / 5.f), 0.f, 12.f);
        A.ArmorUntil = Now() + 4.0;
    }
    if (CombatItemPassives::IsShot(Skill) && Alive(Source) && B.Use(TEXT("Town.Meal.PirateHarbor")))
    {
        const float Distance = FMath::Min(150.f, static_cast<float>(FVector::Dist2D(Location(Source), Location(Target))));
        Round->StartKnockback(Source, Recipient.Unit, Distance);
        if (auto* Slide = Round->Knockbacks.Find(Attacker.UnitId)) Slide->Direction *= -1.f;
    }
    if (Actual > 0.f && Skill.EffectTags.HasTag(Skill_Attack_Magic) && B.Use(TEXT("Town.Meal.Crystal"))) Damage(Target, Source, FMath::Min(10.f, Actual * 0.5f), TEXT("자수정 설탕과자"), true);
}

void FCombatInnTable::Death(int32 Target, int32 Killer)
{
    if (!Diners.IsValidIndex(Target)) return;
    if (Diners.IsValidIndex(Killer) && Diners[Killer].Target == Target && Diners[Killer].Is(TEXT("Town.Guest.Jin")))
    {
        const int32 Opponent = Round->View.Units[Target].Unit->GetTacticSlot();
        if (Opponent != INDEX_NONE) Earn(Killer, Opponent);
    }
    for (int32 Other = 0; Other < Diners.Num(); ++Other)
    {
        if (Other == Target) continue;
        auto& D = Diners[Other];
        Challenge(Other);
        if (D.Target == Target && D.Is(TEXT("Town.Meal.Mushroom")))
        {
            D.Target = INDEX_NONE;
            const int32 Poison = CombatStatusRules::GetValue(Round->View.Units[Target].Statuses, ProjectACombatTags::Status_Poisoned);
            const auto Nearby = Near(Other, Location(Target), 300.f, false);
            if (!Nearby.IsEmpty()) AddStatus(Other, Nearby[0], ProjectACombatTags::Status_Poisoned, FMath::Min(Poison, 6));
        }
        if (Alive(Other) && D.Use(TEXT("Town.Meal.Skeleton")))
        {
            const auto Enemies = Near(Other, Location(Target), 200.f, false);
            if (!Enemies.IsEmpty()) Diners[Enemies[0]].RootUntil = Now() + 1.0;
        }
    }
}

void FCombatInnTable::ShieldBreak(int32 Index, float Absorbed)
{
    if (!Alive(Index) || Absorbed <= 0.f) return;
    auto& D = Diners[Index];
    if (D.OpeningWard > 0.f)
    {
        const float Before = FMath::Min(D.Amount, Absorbed);
        D.Amount -= Before;
        D.OpeningWard = FMath::Max(0.f, D.OpeningWard - (Absorbed - Before));
    }
    if (Round->View.Units[Index].Unit->GetAttributeSet()->GetShield() > 0.f || !D.Use(TEXT("Town.Meal.CherryBlossom"))) return;
    const auto Targets = Near(Index, Location(Index), 200.f, false);
    for (int32 Other = 0; Other < FMath::Min(3, Targets.Num()); ++Other) Damage(Index, Targets[Other], 4.f, TEXT("겹벚꽃 찹쌀떡"));
}

bool FCombatInnTable::Stops(int32 Index, FGameplayTag Tag)
{
    return Diners.IsValidIndex(Index)
        && (Tag == ProjectACombatTags::Status_Chilled || Tag == ProjectACombatTags::Status_Stunned)
        && Diners[Index].Use(TEXT("Town.Meal.DesertOasis"));
}

void FCombatInnTable::Stun(int32 Index, double Until)
{
    if (Diners.IsValidIndex(Index) && Diners[Index].Use(TEXT("Town.Meal.WhiteOrbit"))) Diners[Index].Next = Until;
}

void FCombatInnTable::Chill(int32 Index, int32 Source, int32 Previous)
{
    if (!Diners.IsValidIndex(Source) || !Round->ChillStacks.IsValidIndex(Index)
        || Round->ChillStacks[Index].Num() <= Previous
        || !Diners[Source].Use(TEXT("Town.Meal.Glacier"))) return;
    Round->ChillStacks[Index].Last().DessertSource = Source;
}

void FCombatInnTable::ExpireChill(int32 Index)
{
    if (!Alive(Index)) return;
    const auto& Stacks = Round->ChillStacks[Index];
    int32 Remaining = CombatStatusRules::GetValue(Round->View.Units[Index].Statuses, ProjectACombatTags::Status_Chilled);
    // Status consumption removes the oldest points first. Only the unspent part can expire naturally.
    // 상태 소모는 오래된 수치부터 제거합니다. 소모되지 않고 남은 양의 자연 만료만 판정합니다.
    for (int32 StackIndex = Stacks.Num() - 1; StackIndex >= 0 && Remaining > 0; --StackIndex)
    {
        const auto& Stack = Stacks[StackIndex];
        const int32 Points = FMath::Min(Remaining, Stack.Value);
        Remaining -= Points;
        if (Stack.DessertSource == INDEX_NONE || Stack.ExpireTime > Now() + 0.00001) continue;
        Damage(Stack.DessertSource, Index, FMath::Min(12.f, 3.f * Points), TEXT("서리꽃 셔벗"));
        if (!Alive(Index)) return;
    }
}

bool FCombatInnTable::HoldBurn(int32 Index)
{
    if (!Diners.IsValidIndex(Index) || !Diners[Index].bHoldBurn) return false;
    Diners[Index].bHoldBurn = false;
    return true;
}

void FCombatInnTable::Ward(int32 Index, float& Amount)
{
    if (!Diners.IsValidIndex(Index) || Diners[Index].SaltUntil <= Now() || Amount <= 0.f) return;
    Diners[Index].SaltUntil = 0.0;
    Amount = FMath::Max(0.f, Amount - 12.f);
}

bool FCombatInnTable::ExtendShock(int32 Index)
{
    return Diners.IsValidIndex(Index) && Diners[Index].Use(TEXT("Town.Meal.MageTower"));
}

bool FCombatInnTable::CanPierce(int32 Index) const
{
    return Diners.IsValidIndex(Index) && Diners[Index].Ready(TEXT("Town.Meal.SkyIsland"));
}

bool FCombatInnTable::Pierce(int32 Index)
{
    return Diners.IsValidIndex(Index) && Diners[Index].Use(TEXT("Town.Meal.SkyIsland"));
}

bool FCombatInnTable::BlocksWalk(int32 Index) const
{
    return Diners.IsValidIndex(Index) && Diners[Index].RootUntil > Now();
}

bool FCombatInnTable::BlocksEvade(int32 Index) const
{
    return Diners.IsValidIndex(Index)
        && (Diners[Index].WebUntil > Now() || Diners[Index].Is(TEXT("Town.Guest.Isol.Tight")));
}

float FCombatInnTable::EvadeDistance(int32 Index, float Range) const
{
    return Diners.IsValidIndex(Index) && Diners[Index].Is(TEXT("Town.Guest.Isol.Loose")) ? Range + 75.f : Range;
}

float FCombatInnTable::ArmorPenalty(int32 Index) const
{
    return Diners.IsValidIndex(Index) && Diners[Index].ArmorUntil > Now() ? Diners[Index].ArmorLoss : 0.f;
}
