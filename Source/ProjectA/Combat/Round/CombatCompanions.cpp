#include "Combat/Round/CombatCompanions.h"
#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunRobots.h"
#include "Game/Run/RunNoonDuel.h"
#include "Game/Run/RunStateSubsystem.h"
#include "GAS/CombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "GAS/Attribute/AS_Unit.h"
#include "ProjectA.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

namespace
{
    constexpr double ShadowDeadline = 15.0;

    FGameplayTag ObeyContract()
    {
        static const auto Tag = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Shadow.Obey"));
        return Tag;
    }

    FGameplayTag RebelContract()
    {
        static const auto Tag = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Shadow.Rebel"));
        return Tag;
    }
}

AUnitBase* FCombatCompanions::Spawn(ACombatRoundCoordinator& Round, const AUnitBase& Leader, UClass* UnitClass)
{
    const FVector Center = Leader.GetActorLocation();
    const float Radius = Leader.GetCapsuleComponent()->GetScaledCapsuleRadius();
    FVector Best = Center;
    double BestGap = -1.;
    for (int32 Step = 0; Step < 8; ++Step)
    {
        const FVector Point = Center + Leader.GetActorRightVector().RotateAngleAxis(45.f * Step, FVector::UpVector) * (2.f * Radius + 10.f);
        double Gap = MAX_dbl;
        for (const auto& Unit : Round.View.Units)
        {
            if (IsValid(Unit.Unit)) Gap = FMath::Min(Gap, FVector::Dist2D(Point, Unit.Unit->GetActorLocation()) - Unit.Unit->GetCapsuleComponent()->GetScaledCapsuleRadius());
        }
        if (Gap <= BestGap) continue;
        Best = Point;
        BestGap = Gap;
        if (Gap >= Radius) break;
    }
    FActorSpawnParameters Params;
    Params.Owner = &Round;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AUnitBase* Body = Round.GetWorld()->SpawnActor<AUnitBase>(UnitClass, Best, Leader.GetActorRotation(), Params);
    if (!Body) return nullptr;
    auto* ASC = Body->GetAbilitySystemComponent();
    ASC->InitAbilityActorInfo(Body, Body);
    if (!ASC->GetSet<UAS_Unit>()) ASC->AddAttributeSetSubobject(Body->GetAttributeSet());
    Body->SetTeam(Leader.GetTeam());
    Body->GetCharacterMovement()->StopMovementImmediately();
    Body->GetCharacterMovement()->DisableMovement();
    Body->GetCharacterMovement()->SetComponentTickEnabled(false);
    Body->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    Body->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Body->HealingItemCount = 0;
    Body->Consumables.Reset();
    Body->SetTacticSlots(INDEX_NONE, INDEX_NONE);
    return Body;
}

void FCombatCompanions::Join(ACombatRoundCoordinator& Round, int32 Owner, AUnitBase& Body, FGameplayTag CompanionTag, FCombatRoundUnitView& Member)
{
    Member.Unit = &Body;
    Member.CompanionOf = Round.View.Units[Owner].UnitId;
    Member.CompanionTag = CompanionTag;
    Member.bEnemy = Body.GetTeam() == ETeam::Enemy;
    Member.Speed = Body.GetCombatSpeed();
    Member.HP = Body.GetAttributeSet()->GetHP();
    Member.HomeCoord = Round.View.Units[Owner].HomeCoord;
    Member.Command = CombatRoundRules::MakeIdleCommand(Member);
    Member.bReady = true;
    Member.ActionPhase = ECombatRoundActionPhase::Waiting;
    Body.UnitIndex = Member.UnitId;
    Body.ForceNetUpdate();
    const int32 Index = Round.View.Units.Add(MoveTemp(Member));
    Round.Actions.AddDefaulted_GetRef().OriginalLocation = Body.GetActorLocation();
    Round.RegisterReportUnit(Index);
}

bool FCombatCompanions::SpawnShadow(ACombatRoundCoordinator& Round, int32 Owner, FGameplayTag Tag)
{
    const FCombatRoundUnitView& Parent = Round.View.Units[Owner];
    const AUnitBase* Source = Parent.Unit;
    AUnitBase* Body = Spawn(Round, *Source, Source->GetClass());
    if (!Body) return false;
    const auto* Stats = Source->GetAttributeSet();
    const UCharacterAppearanceComponent* Look = Source->CharacterAppearance;
    const UCharacterEquipmentComponent* Gear = Source->CharacterEquipment;
    if (!Body->ConfigureProfession(Stats->GetMaxHP(), Source->GetMaxMP(), Source->GetEquippedSkillDataAssets(), Stats->GetSpeed(), Stats->GetStrength(), Stats->GetIntelligence())
        || (Look && Look->AppearanceCatalog && !Body->CharacterAppearance->SetAppearance(Look->AppearanceCatalog, Look->Selection))
        || (Gear && Gear->HasEquipmentLoadout() && !Body->CharacterEquipment->SetEquipment(true, Gear->GetEquipment())))
    {
        Body->Destroy();
        return false;
    }
    FGameplayTagContainer Effects = Source->GetTownEffects();
    Effects.RemoveTag(Tag);
    Effects.RemoveTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Constraint.Love")));
    const bool bPortrait = Tag == FGameplayTag::RequestGameplayTag(TEXT("Town.Middle.Portrait.Body"));
    if (bPortrait) Effects.Reset();
    Body->SetTownEffects(Effects);
    Body->SetShadowBody(!bPortrait);
    Body->SetCurrentMP(Source->GetCurrentMP());
    Body->SetSkillPriority(Source->GetSkillPriority());
    Body->NaturalArmor = Source->NaturalArmor;
    Body->RuntimeCharacterName = FText::FromString(Source->RuntimeCharacterName.ToString() + (bPortrait ? TEXT("의 초상화") : TEXT("의 그림자")));

    // Freeze private skill variants under the new ID. Shared skills already have a single definition.
    // 개인별 변형은 분신의 ID에 연결합니다. 공통 스킬 정의는 기존 것을 사용합니다.
    FCombatRoundUnitView Member;
    Member.UnitId = 1;
    for (const auto& Entry : Round.View.Units) Member.UnitId = FMath::Max(Member.UnitId, Entry.UnitId + 1);
    Member.Ammo = Parent.Ammo;
    for (const FName Id : Parent.SkillIds)
    {
        const auto* Skill = Round.FindSkill(Id, Parent.UnitId);
        if (!Skill || RunRecoveryRules::IsConsumable(*Skill)) continue;
        Member.SkillIds.Add(Id);
        if (Skill->Variant.UnitId == INDEX_NONE) continue;
        FCombatRoundSkill Copy = *Skill;
        Copy.Variant.UnitId = Member.UnitId;
        Round.Skills.Add(MoveTemp(Copy));
    }
    Join(Round, Owner, *Body, Tag, Member);
    return true;
}

void FCombatCompanions::Start(ACombatRoundCoordinator& Round)
{
    bHasCompanions = false;
    bShadowPending = false;
    Mercenary = INDEX_NONE;
    AvengerSlot = INDEX_NONE;
    Nemesis = NAME_None;
    bDrumming = false;
    BeatEnds = 0.;
    Round.CombatReport.Mercenary = FGameplayTag();
    Round.CombatReport.bFreedCompanion = false;
    Round.CombatReport.Robot = FGameplayTag();
    Round.CombatReport.bRobotBroken = false;
    Round.CombatReport.bRobotSacrificed = false;
    Robots.Reset();
    HeartShields.Reset();
    Round.CombatReport.bMercenaryFell = false;
    Round.CombatReport.MercenaryKiller = NAME_None;
    const int32 OriginalCount = Round.View.Units.Num();
    for (int32 Index = 0; Index < OriginalCount; ++Index)
    {
        const auto& Entry = Round.View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()
            || Entry.CompanionTag.IsValid()) continue;
        const auto& Effects = Entry.Unit->GetTownEffects();
        if (Effects.HasTagExact(ObeyContract())) bShadowPending = true;
        if (!Effects.HasTagExact(RebelContract())) continue;
        const int32 Leader = Entry.UnitId;
        if (!Round.View.Units.ContainsByPredicate([Leader](const auto& Other) { return Other.CompanionOf == Leader && Other.CompanionTag == RebelContract(); })
            && !SpawnShadow(Round, Index, RebelContract()))
        {
            UE_LOG(LogProjectA, Error, TEXT("[Companions] %d번 캐릭터의 반역 분신을 생성하지 못했습니다."), Leader);
            continue;
        }
        bHasCompanions = true;
        bShadowPending = true;
    }
    Recruit(Round);
}

bool FCombatCompanions::Echo(const AUnitBase* Unit, const FCombatRoundSkill& Skill)
{
    return IsValid(Unit) && Unit->IsUnitAlive()
        && Unit->GetTownEffects().HasTagExact(ObeyContract())
        && CombatSkillExecution::IsDirectDamage(Skill);
}

int32 FCombatCompanions::Countdown(const FCombatRoundUnitView& Entry, double Time) const
{
    if (!bShadowPending || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) return 0;
    if (Entry.CompanionTag != RebelContract() && !Entry.Unit->GetTownEffects().HasTagExact(ObeyContract())) return 0;
    return FMath::Max(0, FMath::CeilToInt32(ShadowDeadline - Time - 0.00001));
}

void FCombatCompanions::Turn(ACombatRoundCoordinator& Round, int32 Index)
{
    auto& Entry = Round.View.Units[Index];
    Entry.bTurned = true;
    Entry.bEnemy = !Entry.bEnemy;
    Entry.Unit->SetTeam(Entry.bEnemy ? ETeam::Enemy : ETeam::Player);
    Entry.Unit->SetTacticSlots(INDEX_NONE, INDEX_NONE);
    Round.AutoChoiceMemory[Index] = FCombatAutoChoiceMemory();
    Round.CombatReport.Units[Index].bEnemy = Entry.bEnemy;
    if (!CombatRoundRules::IsTerminal(Entry.ActionPhase)) Round.FinishAction(Index, true, FText::FromString(TEXT("그림자 반역")));
    Entry.Command = CombatRoundRules::MakeIdleCommand(Entry);
    for (int32 Other = 0; Other < Round.View.Units.Num(); ++Other)
    {
        if (Other == Index || Round.Actions[Other].EffectiveTargetUnitId != Entry.UnitId) continue;
        auto& Acting = Round.View.Units[Other];
        if (!CombatRoundRules::IsTerminal(Acting.ActionPhase) && !Round.Actions[Other].bReleased) Round.FinishAction(Other, true, FText::FromString(TEXT("대상 진영 변경")));
    }
}

void FCombatCompanions::Swallow(ACombatRoundCoordinator& Round, int32 Index)
{
    auto& Entry = Round.View.Units[Index];
    auto* Stats = Entry.Unit->GetAttributeSet();
    FCombatReportEvent Event;
    Event.Amount = Stats->GetHP();
    Event.Seconds = static_cast<float>(Round.SimulationTime);
    Event.Round = Round.View.RoundNumber;
    Event.bKill = true;
    Round.CombatReport.Record(INDEX_NONE, Index, TEXT("그림자 계약"), ECombatReportKind::Damage, Event, ECombatReportOrigin::Environment, ObeyContract().GetTagName());
    // Contract death bypasses incoming damage and lethal-prevention hooks, including any remaining shield.
    // 계약 사망은 일반 피격·치명상 방지 판정을 거치지 않으며 보호막도 막지 못합니다.
    Stats->SetHP(0.f);
    Stats->SetShield(0.f);
    Entry.HP = 0.f;
    Entry.Unit->Die();
    Round.RecordTownKill(Index, INDEX_NONE);
    Round.Inn.Death(Index, INDEX_NONE);
    Round.ResolveStatusDeath(Index);
}

void FCombatCompanions::Advance(ACombatRoundCoordinator& Round)
{
    if (Mercenary != INDEX_NONE) UpdateDrum(Round);
    if (!bShadowPending || Round.SimulationTime + 0.00001 < ShadowDeadline) return;
    bShadowPending = false;
    if (Round.GetSurvivalResult() != ECombatResult::None) return;
    for (int32 Index = 0; Index < Round.View.Units.Num(); ++Index)
    {
        const auto& Entry = Round.View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        if (Entry.CompanionTag == RebelContract()) Turn(Round, Index);
        else if (Entry.Unit->GetTownEffects().HasTagExact(ObeyContract())) Swallow(Round, Index);
    }
    Round.ResolveTownDeaths();
}

bool FCombatCompanions::JoinMonster(ACombatRoundCoordinator& Round, URunStateSubsystem* Run, const FRunTargetState& State,
    FGameplayTag Role, int32 SummonerSlot, FText& Error, const FRunRobotLoadout* Binding, bool bEnemy)
{
    const auto* Robot = Binding ? RunRobots::Find(Role) : nullptr;
    const auto* Rule = RunCompanions::Find(Role);
    const auto* Model = Rule ? RunCompanions::Resolve(State, *Rule) : nullptr;
    const auto* Appearance = Model;
    if (Robot)
    {
        Model = State.LevelDesign.Catalog.FindByPredicate([&](const auto& Entry) { return Entry.MonsterId == Robot->Model; });
        Appearance = State.LevelDesign.Catalog.FindByPredicate([&](const auto& Entry) { return Entry.MonsterId == Binding->Model; });
    }
    Error = FText::FromString(TEXT("동반자 역할 또는 몬스터 정보가 없습니다."));
    if (!Model || !Appearance) return false;
    int32 Leader = INDEX_NONE;
    int32 Members = 0;
    float Health = 0.f;
    int32 Id = 1;
    for (int32 Index = 0; Index < Round.View.Units.Num(); ++Index)
    {
        const auto& Entry = Round.View.Units[Index];
        Id = FMath::Max(Id, Entry.UnitId + 1);
        if (Entry.bEnemy != bEnemy || Entry.CompanionTag.IsValid()
            || !IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        if (Leader == INDEX_NONE || Entry.Unit->GetTacticSlot() == SummonerSlot) Leader = Index;
        Health += Entry.Unit->GetAttributeSet()->GetMaxHP();
        ++Members;
    }
    UClass* UnitClass = Appearance->UnitClass.TryLoadClass<AUnitBase>();
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
    if (Leader == INDEX_NONE || !UnitClass || !Model->ResolveSkills(Skills, Error)) return false;
    float MaxHP = Model->MaxHP;
    if (Robot) MaxHP = Robot->MaxHP + Binding->BonusHP;
    else if (Rule && Rule->HealthScale > 0.f) MaxHP = FMath::Max(1.f, FMath::RoundToFloat(Health * Rule->HealthScale / Members));
    AUnitBase* Body = Spawn(Round, *Round.View.Units[Leader].Unit, UnitClass);
    if (!Body) return false;
    FCombatRoundUnitView Member;
    Member.UnitId = Id;
    const float DefaultCooldown = FMath::Clamp(GetDefault<UProjectAAutoBattleSettings>()->DefaultSkillCooldownSeconds, 0.1f, 60.f);
    const auto Unarmed = GetDefault<UPartyDefinitionDataAsset>()->UnarmedStartingSkill.ToSoftObjectPath();
    const int32 Before = Round.Skills.Num();
    TArray<TObjectPtr<UObject>> Visuals;
    if (!Body->ConfigureProfession(MaxHP, Model->MaxMP, Skills, Model->Speed, Model->Strength, Model->Intelligence)
        || !Round.AppendUnitSkills(Body, Run, Unarmed, DefaultCooldown, Member, Error)
        || !CombatSkillPresentation::Prepare(Round.GetWorld(), Round.Skills, Visuals, Error))
    {
        Round.Skills.SetNum(Before);
        Body->Destroy();
        return false;
    }
    Round.PreparedSkillVisualAssets = MoveTemp(Visuals);
    Body->SetCurrentMP(0);
    Body->NaturalArmor = Model->Armor;
    if (Robot) Body->RuntimeCharacterName = Robot->Name;
    else Body->RuntimeCharacterName = Rule && Rule->IsHire() ? Model->DisplayName : FText::FromString(TEXT("봉인에서 풀려난 기사"));
    Join(Round, Leader, *Body, Role, Member);
    const int32 Joined = Round.View.Units.Num() - 1;
    Round.CombatReport.Units[Joined].MonsterId = Model->MonsterId;
    if (Robot)
    {
        auto& Active = Robots.AddDefaulted_GetRef();
        Active.Owner = Round.View.Units[Leader].Unit->GetTacticSlot() == SummonerSlot ? Leader : INDEX_NONE;
        Active.Body = Joined;
        Active.bAwake = Binding->bAwake;
        Active.bEnemy = bEnemy;
        if (!bEnemy) Round.CombatReport.Robot = Role;
    }
    else if (Rule && Rule->IsHire())
    {
        Mercenary = Joined;
        Round.CombatReport.Mercenary = Role;
        NextBeat = Rule->Period;
    }
    else Round.CombatReport.bFreedCompanion = true;
    bHasCompanions = true;
    Error = FText::GetEmpty();
    return true;
}

void FCombatCompanions::Recruit(ACombatRoundCoordinator& Round)
{
    auto* Instance = Round.GetGameInstance();
    auto* Run = Instance ? Instance->GetSubsystem<URunStateSubsystem>() : nullptr;
    if (!Run || !Run->IsTargetRun()
        || Run->GetPhase() != ERunPhase::Combat) return;
    const auto& State = Run->GetTargetRunState();
    const int32 Combat = Run->GetCompletedNodes().Num();
    RecruitRobots(Round, *Run, State, Combat);
    Round.MiddleEvents.Recruit(Round, *Run, State, Combat);
    if (Combat % 2 != 0 || RunCompanions::IsTrial(State, Combat)
        || State.Gladiators.IsOpen(Combat)) return;
    const auto& Hire = State.TownEncounter.Orc;
    const auto& Crate = State.TownEncounter.Crate;
    for (const auto& Member : Run->GetPartyMembers())
    {
        FText Error;
        if (Member.CharacterId == Hire.Employer)
        {
            AvengerSlot = Member.SlotIndex;
            Nemesis = Hire.Nemesis;
            if (Hire.Active() && !JoinMonster(Round, Run, State, Hire.Role, Member.SlotIndex, Error))
            {
                UE_LOG(LogProjectA, Error, TEXT("오크 용병 참가 실패 · %s"), *Error.ToString());
            }
        }
        if (Member.CharacterId == Crate.OwnerId && Crate.CompanionFights > 0
            && !JoinMonster(Round, Run, State, Crate.Contents, Member.SlotIndex, Error))
        {
            UE_LOG(LogProjectA, Error, TEXT("봉인된 동료 참가 실패 · %s"), *Error.ToString());
        }
    }
}

void FCombatCompanions::UpdateDrum(ACombatRoundCoordinator& Round)
{
    const auto* Rule = RunCompanions::Find(Round.CombatReport.Mercenary);
    if (!Rule || Rule->Period <= 0) return;
    const double Time = Round.SimulationTime + 0.00001;
    const auto& Unit = Round.View.Units[Mercenary];
    if (Time >= NextBeat && IsValid(Unit.Unit) && Unit.Unit->IsUnitAlive())
    {
        BeatEnds = NextBeat + Rule->Duration;
        NextBeat += Rule->Period;
        Round.CombatReport.RecordUse(Mercenary, Rule->Monster, TEXT("전쟁 북"));
    }
    const bool bBoost = Time < BeatEnds;
    if (bBoost == bDrumming) return;
    bDrumming = bBoost;
    for (auto& Entry : Round.View.Units)
    {
        if (Entry.bEnemy || Entry.CompanionTag.IsValid()) continue;
        Entry.Speed += bBoost ? Rule->Speed : -Rule->Speed;
    }
}

void FCombatCompanions::Finish(ACombatRoundCoordinator& Round) const
{
    for (const auto& Active : Robots)
    {
        if (Active.bEnemy || !Round.View.Units.IsValidIndex(Active.Body)) continue;
        const auto& Body = Round.View.Units[Active.Body];
        Round.CombatReport.bRobotBroken = !IsValid(Body.Unit) || !Body.Unit->IsUnitAlive();
    }
    if (!Round.View.Units.IsValidIndex(Mercenary)) return;
    const auto& Unit = Round.View.Units[Mercenary];
    auto& Report = Round.CombatReport;
    Report.bMercenaryFell = !IsValid(Unit.Unit) || !Unit.Unit->IsUnitAlive();
    if (!Report.bMercenaryFell || !Round.TownStates.IsValidIndex(Mercenary)) return;
    const int32 Killer = Round.TownStates[Mercenary].Killer;
    if (Report.Units.IsValidIndex(Killer) && Report.Units[Killer].bEnemy) Report.MercenaryKiller = Report.Units[Killer].MonsterId;
}

void FCombatCompanions::Damage(const ACombatRoundCoordinator& Round, int32 Source, int32 Target, bool bPhysical, float& Power) const
{
    const auto& A = Round.View.Units[Source];
    const auto& B = Round.View.Units[Target];
    if (!Nemesis.IsNone() && !A.bEnemy && B.bEnemy
        && A.Unit->GetTacticSlot() == AvengerSlot
        && Round.CombatReport.Units.IsValidIndex(Target)
        && Round.CombatReport.Units[Target].MonsterId == Nemesis) Power *= 2.f;
    if (!bPhysical) return;
    static const auto Shoulder = FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Orc.Shoulder"), false);
    if (!Round.Passives[Target].Tags.HasTagExact(Shoulder)) return;
    const float Missing = FMath::Clamp(1.f - CombatItemPassives::Fraction(B), 0.f, 1.f);
    Power *= 1.f - FMath::FloorToFloat(Missing * 10.f + 0.00001f) * 0.04f;
}

void FCombatCompanions::Hammer(ACombatRoundCoordinator& Round, int32 Source, int32 Target)
{
    static const auto Tag = FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Orc.Hammer"), false);
    if (!Round.Passives[Source].Tags.HasTagExact(Tag)
        || Round.View.Units[Source].bEnemy == Round.View.Units[Target].bEnemy
        || Round.TownRandom.RandRange(0, 99) >= 10) return;
    FCombatRoundSkill Carrier;
    CombatItemPassives::Add(Carrier, ProjectACombatTags::Status_Stunned, 1);
    TGuardValue<float> Duration(Round.StunSeconds, 1.f);
    Round.ApplyStatusesFromHit(Target, Carrier, Source);
}

float FCombatCompanions::OpeningDrum(const ACombatRoundCoordinator& Round, int32 Index)
{
    if (Round.SimulationTime >= 8.0 || !Round.View.Units.IsValidIndex(Index)) return 1.f;
    static const auto Tag = FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Orc.Drum"), false);
    for (int32 Other = 0; Other < Round.Passives.Num(); ++Other)
    {
        if (Round.View.Units[Other].bEnemy == Round.View.Units[Index].bEnemy && Round.Passives[Other].Tags.HasTagExact(Tag)) return 1.2f;
    }
    return 1.f;
}

void FCombatCompanions::Cleanup(ACombatRoundCoordinator& Round)
{
    for (const auto& Entry : Round.View.Units)
    {
        if (Entry.CompanionTag.IsValid() && IsValid(Entry.Unit)) Entry.Unit->Destroy();
    }
    bShadowPending = false;
    bHasCompanions = false;
}
