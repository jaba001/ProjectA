#include "Combat/Round/CombatMiddleEvents.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownServices.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "ProjectA.h"
#include "Unit/UnitBase.h"

namespace
{
    FGameplayTag BattleChoice(const TCHAR* Name)
    {
        return FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Middle.")) + Name)));
    }
}

bool FCombatMiddleEvents::Has(int32 Index, const TCHAR* Name) const
{
    return Units.IsValidIndex(Index) && Units[Index].Tags.HasTag(BattleChoice(Name));
}

bool FCombatMiddleEvents::Spend(int32 Index, const TCHAR* Name)
{
    return Has(Index, Name) && Units[Index].Tags.RemoveTag(BattleChoice(Name));
}

void FCombatMiddleEvents::Recruit(ACombatRoundCoordinator& Battle, URunStateSubsystem& Run, const FRunTargetState& State, int32 Combat)
{
    if (Combat % 2 != 0 || RunCompanions::IsTrial(State, Combat)
        || State.TownEncounter.Middle.IsEmpty()) return;
    const int32 Visit = RunTownServices::VisitNumber(Combat);
    const auto& Roster = Battle.View.Units;
    int32 Count[2] = {};
    FVector Sides[] = {FVector::ZeroVector, FVector::ZeroVector};
    for (const auto& Unit : Roster)
    {
        if (!IsValid(Unit.Unit) || Unit.CompanionTag.IsValid()) continue;
        const int32 Side = Unit.bEnemy ? 1 : 0;
        Sides[Side] += Unit.Unit->GetActorLocation();
        ++Count[Side];
    }
    if (!Count[0] || !Count[1]) return;
    Sides[0] /= Count[0];
    Sides[1] /= Count[1];
    Center = (Sides[0] + Sides[1]) * 0.5;
    Axis = (Sides[1] - Sides[0]).GetSafeNormal2D();
    for (const auto& Play : State.TownEncounter.Middle)
    {
        if (Play.bSettled || Play.Visit != Visit || !Play.bFinished) continue;
        const auto* Member = Run.GetPartyMembers().FindByPredicate([&](const auto& Entry) { return Entry.CharacterId == Play.Owner; });
        if (!Member) continue;
        const int32 Index = Roster.IndexOfByPredicate([&](const auto& Entry)
        {
            return !Entry.bEnemy && !Entry.CompanionTag.IsValid()
                && IsValid(Entry.Unit) && Entry.Unit->GetTacticSlot() == Member->SlotIndex;
        });
        if (Index == INDEX_NONE) continue;
        Round = &Battle;
        Units.SetNum(Roster.Num());
        Units[Index].Tags.AddTag(Play.Choice);
        if (Play.Choice == BattleChoice(TEXT("Scar.Mark"))) Units[Index].Bounty = Play.Subject;
        if (Play.Choice == BattleChoice(TEXT("Portrait.Body")))
        {
            if (FCombatCompanions::SpawnShadow(Battle, Index, Play.Choice))
            {
                bDecoy = true;
                Battle.Companions.bHasCompanions = true;
                Units.SetNum(Roster.Num());
            }
            else UE_LOG(LogProjectA, Warning, TEXT("살아 있는 초상화의 미끼를 만들 수 없습니다."));
        }
    }
}

void FCombatMiddleEvents::Start()
{
    if (!Round || Units.IsEmpty()) return;
    Units.SetNum(Round->View.Units.Num());
    float Shared = 0.f;
    float Ally = 0.f;
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        if (Has(Index, TEXT("Day.Here"))) Light = -1;
        if (Has(Index, TEXT("Day.There"))) Light = 1;
        bWall |= Has(Index, TEXT("Stone.Wall"));
        bRoad |= Has(Index, TEXT("Stone.Road"));
        bFullMoon |= Has(Index, TEXT("Moon.Full"));
        bDarkMoon |= Has(Index, TEXT("Moon.Dark"));
        bMarch |= Has(Index, TEXT("Drum.Skin"));
        if (Has(Index, TEXT("Drum.Wood"))) Shared = 15.f;
        if (Has(Index, TEXT("Chain.Light"))) Ally += 12.f;
        if (Has(Index, TEXT("Chain.Heavy"))) Ally += 24.f;
    }
    for (auto& Entry : Round->View.Units)
    {
        const float Amount = Shared + (Entry.bEnemy ? 0.f : Ally);
        if (Amount > 0.f) CombatItemPassives::Grant(Entry, Amount);
    }
    if (bWall || bRoad)
    {
        const TCHAR* Path = bWall ? TEXT("/Game/User_JeHoon/Blueprint/Environment/TownReveals/BP_GiantStoneWall.BP_GiantStoneWall_C")
            : TEXT("/Game/User_JeHoon/Blueprint/Environment/TownReveals/BP_GiantStoneRoad.BP_GiantStoneRoad_C");
        UClass* Visual = FSoftClassPath(Path).TryLoadClass<AActor>();
        FVector Location = Center;
        Location.Z -= Round->View.Units[0].Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        if (Visual) Stone = Round->GetWorld()->SpawnActor<AActor>(Visual, Location, Axis.Rotation());
        if (Stone.IsValid()) Stone->SetReplicates(true);
        else UE_LOG(LogProjectA, Warning, TEXT("거인의 징검다리 연출을 불러올 수 없습니다. %s"), Path);
    }
    Advance();
}

void FCombatMiddleEvents::Cleanup()
{
    if (Stone.IsValid()) Stone->Destroy();
    *this = FCombatMiddleEvents();
}

void FCombatMiddleEvents::Advance()
{
    if (!Round) return;
    const auto& Roster = Round->View.Units;
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        const auto& Entry = Roster[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        const FVector Position = Entry.Unit->GetActorLocation();
        const double Now = Round->SimulationTime;
        if (Light)
        {
            const double Side = FVector::DotProduct(Position - Center, Axis);
            Round->Passives[Index].SunlightLeech = Light * Side >= 0. ? 0.f : 1.5f;
        }
        if (Has(Index, TEXT("Chain.Heavy")) && Entry.Unit->GetAttributeSet()->GetShield() <= 0.f) Spend(Index, TEXT("Chain.Heavy"));
        if (!Has(Index, TEXT("Circle"))) continue;
        const auto& StartPosition = Round->Actions[Index].OriginalLocation;
        if (FVector::DistSquared2D(StartPosition, Position) > 90000. && Spend(Index, TEXT("Circle.In"))) Units[Index].RushUntil = Now + 3.;
        if (!Has(Index, TEXT("Circle.Out"))) continue;
        for (int32 Other = 0; Other < Roster.Num(); ++Other)
        {
            const auto& Rival = Roster[Other];
            if (!Rival.bEnemy || !IsValid(Rival.Unit) || !Rival.Unit->IsUnitAlive()
                || FVector::DistSquared2D(StartPosition, Rival.Unit->GetActorLocation()) > 90000.) continue;
            Units[Other].RootUntil = Now + 2.;
            Spend(Index, TEXT("Circle.Out"));
            break;
        }
    }
}

bool FCombatMiddleEvents::Decoy(int32 Index) const
{
    return bDecoy && Round && Round->View.Units[Index].CompanionTag == BattleChoice(TEXT("Portrait.Body"));
}

bool FCombatMiddleEvents::Allows(int32 Index, int32 Target) const
{
    if (!bDecoy || !Round->View.Units.IsValidIndex(Target)
        || !Round->View.Units[Index].bEnemy || Round->View.Units[Target].bEnemy) return true;
    if (Decoy(Target)) return true;
    for (const auto& Entry : Round->View.Units)
    {
        if (Entry.CompanionTag == BattleChoice(TEXT("Portrait.Body")) && IsValid(Entry.Unit)
            && Entry.Unit->IsUnitAlive()) return false;
    }
    return true;
}

bool FCombatMiddleEvents::Blocked(int32 Index) const
{
    return Units.IsValidIndex(Index) && (Units[Index].RootUntil > Round->SimulationTime || Has(Index, TEXT("Chain")));
}

float FCombatMiddleEvents::Speed(int32 Index) const
{
    if (!Units.IsValidIndex(Index)) return 1.f;
    const bool bOnStone = bRoad && FVector::DistSquared2D(Center, Round->View.Units[Index].Unit->GetActorLocation()) <= 40000.;
    return (bOnStone ? 1.4f : 1.f) * (Units[Index].RushUntil > Round->SimulationTime ? 1.5f : 1.f);
}

float FCombatMiddleEvents::ActionSpeed(int32 Index) const
{
    return bMarch && Units.IsValidIndex(Index) && !Units[Index].bLanded ? 1.25f : 1.f;
}

float FCombatMiddleEvents::Charge(int32 Index, float Seconds) const
{
    if (!Units.IsValidIndex(Index)) return Seconds;
    const auto& User = Units[Index];
    if (Has(Index, TEXT("Reach.Long"))) Seconds *= 1.2f;
    else if (Has(Index, TEXT("Reach.Short"))) Seconds *= 0.8f;
    if (User.Casts == 0)
    {
        if (Has(Index, TEXT("Spring.Forward"))) Seconds *= 0.65f;
        if (Has(Index, TEXT("Wind.Early"))) Seconds *= 0.5f;
        if (Has(Index, TEXT("Wind.Late"))) Seconds *= 1.5f;
    }
    if (User.Casts == 1 && Has(Index, TEXT("Wind.Early"))) Seconds += User.SavedSeconds;
    return Seconds + User.ChargePenalty;
}

void FCombatMiddleEvents::ModifyRange(int32 Index, FCombatRoundSkill& Skill) const
{
    if (!Has(Index, TEXT("Reach")) || !CombatItemPassives::IsAttack(Skill)) return;
    const float Scale = Has(Index, TEXT("Reach.Long")) ? 1.25f : 0.8f;
    Skill.HitRange *= Scale;
    Skill.Variant.LengthCm *= Scale;
    Skill.EffectHalfExtent.X *= Scale;
    Skill.EffectOffset.X *= Scale;
}

bool FCombatMiddleEvents::Interrupt(int32 Index, const FCombatRoundSkill& Skill)
{
    if (!Round || !Round->View.Units[Index].bEnemy || !CombatItemPassives::IsAttack(Skill)) return false;
    const bool bNear = Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee);
    for (int32 Owner = 0; Owner < Units.Num(); ++Owner)
    {
        if (!Spend(Owner, bNear ? TEXT("Bell.Near") : TEXT("Bell.Far"))) continue;
        if (bNear) Units[Index].RootUntil = Round->SimulationTime + 2.;
        else
        {
            Round->Charges[Index].Value = 0.f;
            Round->ActionBlockedUntil[Index] = FMath::Max(Round->ActionBlockedUntil[Index], Round->SimulationTime + 1.);
        }
        return !bNear;
    }
    return false;
}

void FCombatMiddleEvents::Cast(int32 Index, const FCombatRoundSkill& Skill, float Gauge, int32 MP)
{
    if (!Units.IsValidIndex(Index)) return;
    auto& User = Units[Index];
    User.ChargePenalty = 0.f;
    ++User.Casts;
    if (User.Casts == 1)
    {
        User.SavedSeconds = Gauge / CombatRoundRules::ChargeGaugePerSecond;
        if (Has(Index, TEXT("Wind.Late"))) Round->Charges[Index].Value = CombatRoundRules::ChargeGaugePerSecond * 60.f;
    }
    User.bBoostAttack = false;
    if (CombatItemPassives::IsAttack(Skill))
    {
        ++User.Attacks;
        User.bBoostAttack = (User.Attacks == 1 && bFullMoon) || (User.Attacks % 3 == 0 && Has(Index, TEXT("Band.March")));
    }
    if (MP <= 0) return;
    auto& Entry = Round->View.Units[Index];
    if (Spend(Index, TEXT("Scroll.Ink"))) Entry.Unit->SetCurrentMP(FMath::Min(Entry.Unit->GetMaxMP(), Entry.Unit->GetCurrentMP() + MP));
    else if (Spend(Index, TEXT("Scroll.Shield"))) CombatItemPassives::Grant(Entry, MP);
}

void FCombatMiddleEvents::Damage(int32 Source, int32 Target, float& Amount) const
{
    if (!Units.IsValidIndex(Source) || !Units.IsValidIndex(Target) || Source == Target) return;
    const auto& Victim = Units[Target];
    if (Units[Source].bBoostAttack) Amount *= 1.3f;
    if (bDarkMoon && Victim.Hits == 0) Amount *= 0.7f;
    if (Victim.Hits % 3 == 2 && Has(Target, TEXT("Band.Dirge"))) Amount *= 0.7f;
    if (!Victim.Bounty.IsNone() && Round->CombatReport.Units.IsValidIndex(Source)
        && Round->CombatReport.Units[Source].MonsterId == Victim.Bounty) Amount *= 1.2f;
}

void FCombatMiddleEvents::Impact(int32 Source, int32 Target, float Lost)
{
    if (!Units.IsValidIndex(Source) || !Units.IsValidIndex(Target) || Lost <= 0.f
        || Source == Target) return;
    ++Units[Target].Hits;
    Units[Source].bLanded = true;
    Spend(Target, TEXT("Chain.Light"));
    if (Spend(Target, TEXT("Spring.Reverse"))) Units[Source].ChargePenalty = 1.f;
    if (Spend(Target, TEXT("Portrait.Bust")))
    {
        Round->ApplyStatusDamage(Source, Round->View.Units[Target].Unit, ProjectACombatTags::Skill_Attack_Magic, Lost * 0.5f, TEXT("살아 있는 흉상"), nullptr, ECombatReportOrigin::Reflect);
    }
}
