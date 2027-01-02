#include "UnitBase.h"
#include "ProjectA.h"
#include "Unit/UnitCharacterMovementComponent.h"
#include "Unit/UnitDataRules.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"

#include "Kismet/GameplayStatics.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"

#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "EngineUtils.h"
#include "Game/GameModes/CombatDebugGameMode.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunTownEffects.h"
#include "Unit/TownConstraintVisualComponent.h"
#include "Controller/UnitAIController.h"
#include "AbilitySystemComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AUnitBase::AUnitBase(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UUnitCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    PrimaryActorTick.bCanEverTick = false;

    GetCharacterMovement()->MaxWalkSpeed = 700.f;

    GetCapsuleComponent()->SetCollisionProfileName(TEXT("CombatUnit"));

    AIControllerClass = AUnitAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::Disabled;

    AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
    AttributeSet = CreateDefaultSubobject<UAS_Unit>(TEXT("AttributeSet"));
    CharacterAppearance = CreateDefaultSubobject<UCharacterAppearanceComponent>(TEXT("CharacterAppearance"));
    CharacterEquipment = CreateDefaultSubobject<UCharacterEquipmentComponent>(TEXT("CharacterEquipment"));

    AbilitySystem->SetIsReplicated(true);
    // AI-controlled units expose attributes and cues without a player-owned ASC.
    // AI가 제어하는 유닛은 플레이어 소유 ASC 없이 어트리뷰트와 큐를 전달합니다.
    AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(true);
    WeaponPresentationSkills.Add(TSoftObjectPtr<USkillDefinitionDataAsset>(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_Strike.BPDA_Strike"))));
}

UAbilitySystemComponent* AUnitBase::GetAbilitySystemComponent() const
{
    return AbilitySystem;
}

float AUnitBase::GetCombatSpeed() const
{
    const float Speed = AttributeSet ? AttributeSet->GetSpeed() : 0.0f;
    return FMath::IsFinite(Speed) ? FMath::Max(0.0f, Speed) : 0.0f;
}

void AUnitBase::BeginPlay()
{
    Super::BeginPlay();

    if (AbilitySystem)
    {
        AbilitySystem->InitAbilityActorInfo(this, this);
    }

    if (HasAuthority() && AttributeSet)
    {
        AttributeSet->InitMaxHP(InitMaxHP);
        AttributeSet->InitHP(InitMaxHP);
    }

    DefaultBattleRotation = GetActorRotation();
    if (bIsDead)
    {
        ApplyDeathPresentation();
    }
    RefreshSkillPresentation();
}

void AUnitBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(DeathRagdollTimer);
    StopRoundCastMontage();
    if (HasAuthority())
    {
        CancelCurrentAction();
        if (IsValid(CurrentTile) && CurrentTile->GetOccupyingUnit() == this)
        {
            CurrentTile->SetOccupyingUnit(nullptr);
        }
    }

    CurrentTile = nullptr;
    OnUnitDied.Clear();
    Super::EndPlay(EndPlayReason);
}

void AUnitBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AUnitBase, Team);
    DOREPLIFETIME(AUnitBase, UnitIndex);
    DOREPLIFETIME(AUnitBase, RuntimeCharacterName);
    DOREPLIFETIME(AUnitBase, TownEffects);
    DOREPLIFETIME(AUnitBase, TownBond);
    DOREPLIFETIME(AUnitBase, TownForm);
    DOREPLIFETIME(AUnitBase, bShadowBody);
    DOREPLIFETIME(AUnitBase, bTownStealth);
    DOREPLIFETIME(AUnitBase, bIsDead);
    DOREPLIFETIME(AUnitBase, DeathImpulse);
    DOREPLIFETIME(AUnitBase, CurrentTile);
    DOREPLIFETIME(AUnitBase, Consumables);
    DOREPLIFETIME(AUnitBase, DefaultAttackAbilityClass);
    DOREPLIFETIME(AUnitBase, EquippedSkillDataAssets);
    DOREPLIFETIME(AUnitBase, MaxMP);
    DOREPLIFETIME(AUnitBase, CurrentMP);
}

void AUnitBase::SetRoundMovementVelocity(const FVector& InVelocity)
{
    if (UUnitCharacterMovementComponent* Movement = Cast<UUnitCharacterMovementComponent>(GetCharacterMovement())) Movement->SetRoundMovementVelocity(IsUnitAlive() ? InVelocity : FVector::ZeroVector);
}

void AUnitBase::SetTownEffects(const FGameplayTagContainer& Effects, int32 Bond)
{
    if (!HasAuthority()) return;
    TownEffects = Effects;
    TownBond = Bond;
    // Keep the feet on the ground when the capsule changes size.
    // 캡슐 크기가 바뀌어도 발이 지면에 닿도록 높이를 맞춥니다.
    const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    OnRep_TownEffects();
    AddActorWorldOffset(FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - HalfHeight));
    ForceNetUpdate();
}

void AUnitBase::OnRep_TownEffects()
{
    const float Size = RunTownEffects::Combine(TownEffects).SizeScale;
    if (Size != 1.f) SetActorScale3D(FVector(Size));
    if (CharacterAppearance) CharacterAppearance->RefreshTownSkin();
    if (ConstraintVisual || GetNetMode() == NM_DedicatedServer || !UTownConstraintVisualComponent::IsNeeded(*this)) return;
    ConstraintVisual = NewObject<UTownConstraintVisualComponent>(this);
    ConstraintVisual->RegisterComponent();
}

void AUnitBase::SetShadowBody(bool bEnabled)
{
    if (!HasAuthority() || bShadowBody == bEnabled) return;
    bShadowBody = bEnabled;
    OnRep_TownForm();
    ForceNetUpdate();
}

void AUnitBase::SetTownForm(ETownForm Form, bool bStealth)
{
    if (!HasAuthority() || (TownForm == Form && bTownStealth == bStealth)) return;
    TownForm = Form;
    bTownStealth = bStealth;
    OnRep_TownForm();
    ForceNetUpdate();
}

void AUnitBase::OnRep_TownForm()
{
    if (CharacterEquipment) CharacterEquipment->RefreshForm();
}

void AUnitBase::OnRep_EquippedSkills()
{
    RefreshSkillPresentation();
}

void AUnitBase::RefreshSkillPresentation()
{
    TMap<FName, bool> Visibility;
    for (const TSoftObjectPtr<USkillDefinitionDataAsset>& Reference : WeaponPresentationSkills)
    {
        USkillDefinitionDataAsset* Skill = Reference.LoadSynchronous();
        FCombatRoundSkill Definition;
        FText Error;
        if (!Skill || !Skill->ResolveRoundSkill(Definition, Error) || !Definition.bUseWeaponTrace || Definition.WeaponComponentName.IsNone()) continue;
        bool& bVisible = Visibility.FindOrAdd(Definition.WeaponComponentName);
        bVisible |= EquippedSkillDataAssets.ContainsByPredicate([Skill](const USkillDefinitionDataAsset* Equipped) { return Equipped && Equipped->GetPrimaryAssetId() == Skill->GetPrimaryAssetId(); });
    }
    for (const TPair<FName, bool>& Entry : Visibility)
    {
        const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(GetClass(), Entry.Key);
        UStaticMeshComponent* Weapon = Property ? Cast<UStaticMeshComponent>(Property->GetObjectPropertyValue_InContainer(this)) : nullptr;
        // Retain the authored trace proxy while the saved item loadout supplies its visible mesh.
        // 저장된 아이템 장착이 실제 표시 메시를 제공하되 기존 판정 프록시는 유지합니다.
        if (Weapon && Weapon->GetOwner() == this) Weapon->SetVisibility(Entry.Value && (!CharacterEquipment || !CharacterEquipment->HasEquipmentLoadout()));
    }
}

const FName AUnitBase::SpellReleaseSection(TEXT("SpellRelease"));

void AUnitBase::SetRoundCastMontage(UAnimMontage* Montage, bool bImmediateStop, float WindupSeconds, float TimeScale)
{
    // Actor destruction is replicated separately; do not send cosmetic RPCs from a closing actor.
    // 액터 파괴는 별도로 복제되므로 종료 중인 액터에서 표현 RPC를 보내지 않습니다.
    if (IsActorBeingDestroyed())
    {
        StopRoundCastMontage(0.f);
        return;
    }
    if (HasAuthority()) MulticastSetRoundCastMontage(Montage, bImmediateStop, WindupSeconds, TimeScale);
}

UAnimMontage* AUnitBase::ResolveRoundCastMontage(UAnimMontage* Montage) const
{
    if (!Montage) return nullptr;
    const TObjectPtr<UAnimMontage>* Override = RoundMontageOverrides.Find(Montage);
    return Override && IsValid(Override->Get()) ? Override->Get() : Montage;
}

bool AUnitBase::HasRoundCastMontageInstance() const
{
    UAnimInstance* AnimInstance = RoundMontageAnimInstance.Get();
    const FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(RoundMontageInstanceId) : nullptr;
    return Instance && Instance->IsValid();
}

void AUnitBase::MulticastSkillFootprint_Implementation(const FCombatSkillFootprint& Footprint, FVector Origin, float Yaw, float Lifetime)
{
    Footprint.Draw(this, Origin, Yaw, Lifetime);
}

void AUnitBase::MulticastSetRoundCastMontage_Implementation(UAnimMontage* Montage, bool bImmediateStop, float WindupSeconds, float TimeScale)
{
    StopRoundCastMontage(bImmediateStop ? 0.f : 0.1f);
    if (!Montage || bIsDead) return;
    // The time scale applies only to this cast: the whole montage plays in length × scale without touching the shared asset.
    // 시간 배율은 이번 시전에만 적용하며 공유 에셋을 건드리지 않고 몽타주 전체를 길이 × 배율 동안 재생합니다.
    RoundMontageTimeScale = FMath::IsFinite(TimeScale) && TimeScale > UE_KINDA_SMALL_NUMBER ? TimeScale : 1.f;
    if (!FMath::IsFinite(Montage->GetPlayLength()) || Montage->GetPlayLength() <= 0.f || !FMath::IsFinite(Montage->RateScale) || Montage->RateScale <= 0.f)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RoundAnimation] Invalid montage duration or rate Unit=%s Montage=%s / 몽타주 길이 또는 속도가 유효하지 않아 시간 제한 대기를 사용합니다"), *GetPathName(), *GetPathNameSafe(Montage));
        return;
    }
    // Fit the lead-in to this cast, never changing the shared montage or triggering gameplay from animation.
    // 공유 몽타주를 변경하거나 애니메이션에서 판정을 실행하지 않고 이번 시전의 준비 동작만 선딜에 맞춥니다.
    const int32 Section = WindupSeconds >= 0.f && FMath::IsFinite(WindupSeconds) ? Montage->GetSectionIndex(SpellReleaseSection) : INDEX_NONE;
    const float Release = Section > 0 ? Montage->CompositeSections[Section].GetTime() : 0.f;
    if (Release > 0.f && Release < Montage->GetPlayLength()) RoundSpellReleaseTime = Release;
    if (GetNetMode() == NM_DedicatedServer) return;
    const bool bSync = RoundSpellReleaseTime > 0.f;
    const bool bInstant = bSync && WindupSeconds <= UE_KINDA_SMALL_NUMBER;
    const float PlayRate = bSync && !bInstant ? Release / (WindupSeconds * Montage->RateScale) : 1.f / RoundMontageTimeScale;
    FAlphaBlendArgs BlendIn = Montage->GetBlendInArgs();
    if (bSync) BlendIn.BlendTime = FMath::Min(BlendIn.BlendTime, WindupSeconds);
    UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
    if (!AnimInstance || AnimInstance->Montage_PlayWithBlendIn(Montage, BlendIn, PlayRate, EMontagePlayReturnType::MontageLength, bInstant ? Release : 0.f, false) <= 0.f)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RoundAnimation] Montage playback failed Unit=%s Montage=%s AnimInstance=%s / 몽타주 재생 실패: AnimBP, Skeleton, Slot 확인"), *GetPathName(), *GetPathNameSafe(Montage), *GetPathNameSafe(AnimInstance));
        return;
    }
    if (FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Montage))
    {
        // Keep movement and damage under the round simulation for the entire cosmetic instance, including blend-out.
        // 블렌드 아웃을 포함한 표현 인스턴스 전체 수명 동안 이동과 피해는 라운드 시뮬레이션이 결정합니다.
        Instance->PushDisableRootMotion();
        RoundMontageAnimInstance = AnimInstance;
        RoundMontageInstanceId = Instance->GetInstanceID();
        UE_LOG(LogProjectA, Log, TEXT("[RoundAnimation] Started Unit=%s Montage=%s / 시전 몽타주 시작"), *GetPathName(), *GetPathNameSafe(Montage));
    }
}

void AUnitBase::BeginRoundSpellRecovery(float ElapsedSeconds)
{
    if (HasAuthority() && RoundSpellReleaseTime > 0.f) MulticastBeginRoundSpellRecovery(ElapsedSeconds);
}

void AUnitBase::MulticastBeginRoundSpellRecovery_Implementation(float ElapsedSeconds)
{
    USkeletalMeshComponent* Body = HasAuthority() ? GetMesh() : nullptr;
    if (Body && RoundMontageAnimInstance.IsValid()) Body->HandleExistingParallelEvaluationTask(true, true);
    UAnimInstance* Anim = RoundMontageAnimInstance.Get();
    FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(RoundMontageInstanceId) : nullptr;
    if (!Instance || Instance->IsStopped()) return;
    // Follow the authoritative release even if a frame skipped the section transition.
    // 프레임이 섹션 전환을 건너뛰어도 서버 발동에 맞춰 남은 동작을 원래 종료 시각 안에 재생합니다.
    UAnimMontage* Montage = Instance->Montage;
    Instance->SetPosition(RoundSpellReleaseTime);
    const float Remaining = Montage->GetPlayLength() * RoundMontageTimeScale / Montage->RateScale - ElapsedSeconds;
    if (Remaining <= 2.f * Montage->BlendOut.GetBlendTime())
    {
        // Blend directly to idle when playing the entire follow-through would whip the hands back.
        // 남은 시간이 짧으면 손이 급하게 되감기지 않도록 자연 속도로 대기 자세에 섞습니다.
        Instance->SetPlayRate(1.f);
        Instance->Stop(FAlphaBlend(Montage->BlendOut, FMath::Max(0.f, Remaining)), false);
    }
    else Instance->SetPlayRate((Montage->GetPlayLength() - RoundSpellReleaseTime) / (Remaining * Montage->RateScale));
    // The server reads the hand socket immediately, before the mesh may have evaluated this frame.
    // 서버가 이번 프레임의 메시 평가 전에 손 소켓을 읽을 수 있어 시간을 진행하지 않고 발동 자세를 반영합니다.
    if (Body)
    {
        Body->TickAnimation(0.f, false);
        Body->RefreshBoneTransforms();
    }
}

void AUnitBase::SetRoundApproachAnimation(UAnimSequenceBase* Animation, float PlayRate)
{
    if (IsActorBeingDestroyed())
    {
        StopRoundApproachAnimation(0.f);
        return;
    }
    if (HasAuthority()) MulticastSetRoundApproachAnimation(Animation, PlayRate);
}

void AUnitBase::MulticastSetRoundApproachAnimation_Implementation(UAnimSequenceBase* Animation, float PlayRate)
{
    StopRoundApproachAnimation(0.1f);
    if (!Animation || bIsDead || GetNetMode() == NM_DedicatedServer || !FMath::IsFinite(PlayRate) || PlayRate <= 0.f) return;
    UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
    // A long loop count keeps the cycle running for any approach length; the cast montage stops it on arrival.
    // 긴 반복 횟수로 접근 길이와 관계없이 순환을 유지하며 도착 시 시전 몽타주가 이를 중지합니다.
    UAnimMontage* Montage = AnimInstance ? AnimInstance->PlaySlotAnimationAsDynamicMontage(Animation, TEXT("DefaultSlot"), 0.15f, 0.1f, PlayRate, 1000) : nullptr;
    FAnimMontageInstance* Instance = Montage ? AnimInstance->GetActiveInstanceForMontage(Montage) : nullptr;
    if (!Instance)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RoundAnimation] Approach animation playback failed Unit=%s Animation=%s / 접근 애니메이션 재생 실패: Skeleton, Slot 확인"), *GetPathName(), *GetPathNameSafe(Animation));
        return;
    }
    Instance->PushDisableRootMotion();
    RoundApproachAnimInstance = AnimInstance;
    RoundApproachInstanceId = Instance->GetInstanceID();
}

void AUnitBase::StopRoundApproachAnimation(float BlendOutSeconds)
{
    if (UAnimInstance* AnimInstance = RoundApproachAnimInstance.Get())
    {
        if (FAnimMontageInstance* Instance = AnimInstance->GetMontageInstanceForID(RoundApproachInstanceId))
        {
            Instance->Stop(FAlphaBlend(BlendOutSeconds));
        }
    }
    RoundApproachAnimInstance.Reset();
    RoundApproachInstanceId = INDEX_NONE;
}

void AUnitBase::StopRoundCastMontage(float BlendOutSeconds)
{
    // Every round montage stop also ends a looping approach so cancel, death and cast paths need no separate call.
    // 모든 라운드 몽타주 중지는 반복 접근도 끝내므로 취소·사망·시전 경로에 별도 호출이 필요 없습니다.
    StopRoundApproachAnimation(BlendOutSeconds);
    if (UAnimInstance* AnimInstance = RoundMontageAnimInstance.Get())
    {
        if (FAnimMontageInstance* Instance = AnimInstance->GetMontageInstanceForID(RoundMontageInstanceId))
        {
            Instance->Stop(FAlphaBlend(BlendOutSeconds));
        }
    }
    RoundMontageAnimInstance.Reset();
    RoundMontageInstanceId = INDEX_NONE;
    RoundSpellReleaseTime = 0.f;
    RoundMontageTimeScale = 1.f;
}

void AUnitBase::OnRep_Team()
{
    if (IsValid(CurrentTile))
    {
        CurrentTile->UpdateTileVisual();
    }
}

void AUnitBase::OnRep_CurrentTile(ACombatGridTile* PreviousTile)
{
    if (IsValid(PreviousTile))
    {
        PreviousTile->UpdateTileVisual();
    }
    if (IsValid(CurrentTile))
    {
        CurrentTile->UpdateTileVisual();
    }
}

void AUnitBase::SetTeam(ETeam NewTeam)
{
    if (!HasAuthority())
    {
        return;
    }

    Team = NewTeam;
    ForceNetUpdate();

    if (CurrentTile)
    {
        CurrentTile->UpdateTileVisual();
    }
}

void AUnitBase::RestoreFullMP()
{
    if (HasAuthority())
    {
        CurrentMP = MaxMP;
        ForceNetUpdate();
    }
}

bool AUnitBase::SetCurrentMP(int32 Value)
{
    if (!HasAuthority() || !UnitDataRules::IsValidMP(MaxMP, Value))
    {
        return false;
    }
    CurrentMP = Value;
    ForceNetUpdate();
    return true;
}

bool AUnitBase::HasEnoughMP(int32 Cost) const
{
    return UnitDataRules::IsValidMPCost(Cost) && CurrentMP >= Cost;
}

bool AUnitBase::ConsumeMP(int32 Cost)
{
    if (!HasAuthority() || !HasEnoughMP(Cost))
    {
        return false;
    }
    if (Cost > 0)
    {
        CurrentMP -= Cost;
        ForceNetUpdate();
    }
    return true;
}

bool AUnitBase::IsUnitAlive() const
{
    return !bIsDead;
}

bool AUnitBase::IsBusy() const
{
    if (!GetWorld()) return false;
    for (TActorIterator<ACombatRoundCoordinator> It(GetWorld()); It; ++It)
    {
        if (!It->IsRoundSessionActive()) continue;
        for (const FCombatRoundUnitView& Entry : It->GetView().Units)
        {
            if (Entry.Unit == this && IsUnitAlive()) return true;
        }
    }
    return false;
}

void AUnitBase::Die(AActor* Killer, float KillingDamage)
{
    if (!HasAuthority() || bIsDead)
    {
        return;
    }

    const float MaxHP = AttributeSet ? AttributeSet->GetMaxHP() : 0.f;
    bIsDead = true;

    CancelCurrentAction();

    // Release occupancy only on the authoritative death path.
    // 서버 사망 처리에서만 타일 점유를 해제합니다.
    if (CurrentTile)
    {
        CurrentTile->SetOccupyingUnit(nullptr);
        CurrentTile = nullptr;
    }

    // Generate the ragdoll impulse once on the server for every viewer.
    // 래그돌 충격량은 모든 관찰자에게 전달하도록 서버에서 한 번 생성합니다.
    // Launch away from the killer on the ground plane, or in a random horizontal direction without one.
    // 처치자 반대 방향 수평으로 날리고, 처치자가 없으면 무작위 수평 방향을 씁니다.
    if (DeathImpulse.IsNearlyZero())
    {
        FVector Away = IsValid(Killer) && Killer != this ? GetActorLocation() - Killer->GetActorLocation() : FVector::ZeroVector;
        Away.Z = 0.f;
        if (!Away.Normalize())
        {
            const float Angle = FMath::FRandRange(0.f, 2.f * PI);
            Away = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
        }
        // Half of max HP gives the base speed. Larger hits approach twice that speed without extending airtime.
        // 최대 체력의 절반이면 기본 속도이며 더 큰 피해는 체공 시간을 늘리지 않고 수평 속도만 두 배에 가깝게 높입니다.
        double HorizontalSpeed = DeathLaunchHorizontalSpeed;
        if (KillingDamage > 0.f
            && FMath::IsFinite(KillingDamage)
            && UnitDataRules::IsValidMaxHP(MaxHP))
        {
            const double Ratio = static_cast<double>(KillingDamage) / MaxHP;
            HorizontalSpeed *= 2.0 * Ratio / (0.5 + Ratio);
        }
        DeathImpulse = Away * HorizontalSpeed + FVector::UpVector * DeathLaunchUpSpeed;
    }
    ApplyDeathPresentation();
    ForceNetUpdate();

    ACombatManager* CombatManager = Cast<ACombatManager>(UGameplayStatics::GetActorOfClass(GetWorld(), ACombatManager::StaticClass()));

    if (CombatManager)
    {
        CombatManager->RefreshTileProtectedByFront();
    }

    OnUnitDied.Broadcast(this);
}

bool AUnitBase::ReviveForDebug(ACombatGridTile* Tile)
{
    if (!HasAuthority() || !ACombatDebugGameMode::IsDebugWorld(GetWorld()) || IsActorBeingDestroyed() || !bIsDead || Team != ETeam::Player || !bHasDebugAlivePresentation) return false;
    if (!IsValid(Tile) || Tile->GetWorld() != GetWorld() || Tile->GetTerritory() != ETileTerritory::Player || Tile->GetOccupyingUnit() || !IsValid(Tile->GetGridManager()) || Tile->GetGridManager()->GetWorld() != GetWorld() || Tile->GetGridManager()->GetTileAtCoord(Tile->GridCoord) != Tile) return false;
    USkeletalMeshComponent* UnitMesh = GetMesh();
    UCapsuleComponent* Capsule = GetCapsuleComponent();
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    if (!IsValid(UnitMesh) || !IsValid(Capsule) || !IsValid(Movement) || !IsValid(AbilitySystem) || !IsValid(AttributeSet)) return false;
    const float MaxHP = AttributeSet->GetMaxHP();
    const float CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
    const FVector Location = Tile->GetActorLocation() + FVector(0.f, 0.f, CapsuleHalfHeight);
    if (!FMath::IsFinite(MaxHP) || MaxHP <= 0.f || !FMath::IsFinite(CapsuleHalfHeight) || CapsuleHalfHeight <= 0.f || Location.ContainsNaN() || DefaultBattleRotation.ContainsNaN() || DebugAliveMeshTransform.ContainsNaN() || !UnitDataRules::IsValidMP(MaxMP, 0)) return false;

    // Stop ragdoll simulation before reconnecting the original mesh and restoring its animation state.
    // 기존 메시를 다시 연결하고 애니메이션 상태를 복원하기 전에 래그돌 시뮬레이션을 중지합니다.
    StopRoundCastMontage(0.f);
    GetWorldTimerManager().ClearTimer(DeathRagdollTimer);
    if (UnitMesh->IsAnySimulatingPhysics()) StopDeathRagdoll();
    SetActorLocationAndRotation(Location, DefaultBattleRotation, false, nullptr, ETeleportType::TeleportPhysics);
    UnitMesh->AttachToComponent(Capsule, FAttachmentTransformRules::KeepRelativeTransform);
    UnitMesh->SetRelativeTransform(DebugAliveMeshTransform, false, nullptr, ETeleportType::TeleportPhysics);
    UnitMesh->SetCollisionProfileName(DebugAliveMeshCollisionProfile);
    UnitMesh->SetCollisionObjectType(DebugAliveMeshObjectType);
    UnitMesh->SetCollisionResponseToChannels(DebugAliveMeshCollisionResponses);
    UnitMesh->SetCollisionEnabled(DebugAliveMeshCollisionEnabled);
    Capsule->SetCollisionProfileName(DebugAliveCapsuleCollisionProfile);
    Capsule->SetCollisionObjectType(DebugAliveCapsuleObjectType);
    Capsule->SetCollisionResponseToChannels(DebugAliveCapsuleCollisionResponses);
    Capsule->SetCollisionEnabled(DebugAliveCapsuleCollisionEnabled);

    // Keep round-owned movement disabled while restoring resources through the existing GAS component.
    // 라운드가 관리하는 이동 비활성 상태를 유지하며 기존 GAS 컴포넌트로 자원을 복원합니다.
    bIsDead = false;
    bDeathPresentationApplied = false;
    bHasDebugAlivePresentation = false;
    DeathImpulse = FVector::ZeroVector;
    Movement->StopMovementImmediately();
    SetRoundMovementVelocity(FVector::ZeroVector);
    AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), MaxHP);
    AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetShieldAttribute(), 0.f);
    RestoreFullMP();
    SetCurrentTile(Tile);
    UnitMesh->bPauseAnims = bDebugAliveAnimsPaused;
    UnitMesh->SetComponentTickEnabled(bDebugAliveMeshTickEnabled);
    UnitMesh->InitAnim(true);
    RefreshSkillPresentation();
    ForceNetUpdate();
    return true;
}

void AUnitBase::OnRep_Death()
{
    if (bIsDead)
    {
        ApplyDeathPresentation();
    }
}

void AUnitBase::ApplyDeathPresentation()
{
    if (bDeathPresentationApplied)
    {
        return;
    }

    if (HasAuthority() && Team == ETeam::Player && ACombatDebugGameMode::IsDebugWorld(GetWorld()))
    {
        DebugAliveMeshTransform = GetMesh()->GetRelativeTransform();
        DebugAliveMeshCollisionProfile = GetMesh()->GetCollisionProfileName();
        DebugAliveMeshObjectType = GetMesh()->GetCollisionObjectType();
        DebugAliveMeshCollisionResponses = GetMesh()->GetCollisionResponseToChannels();
        DebugAliveMeshCollisionEnabled = GetMesh()->GetCollisionEnabled();
        bDebugAliveMeshTickEnabled = GetMesh()->IsComponentTickEnabled();
        bDebugAliveAnimsPaused = GetMesh()->bPauseAnims;
        DebugAliveCapsuleCollisionProfile = GetCapsuleComponent()->GetCollisionProfileName();
        DebugAliveCapsuleObjectType = GetCapsuleComponent()->GetCollisionObjectType();
        DebugAliveCapsuleCollisionResponses = GetCapsuleComponent()->GetCollisionResponseToChannels();
        DebugAliveCapsuleCollisionEnabled = GetCapsuleComponent()->GetCollisionEnabled();
        bHasDebugAlivePresentation = true;
    }
    bDeathPresentationApplied = true;
    StopRoundCastMontage();
    GetCharacterMovement()->DisableMovement();
    SetRoundMovementVelocity(FVector::ZeroVector);
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetMesh()->bPauseAnims = true;
    // Some attack animations hide parts by scaling their bones to zero. Such bodies have no mass and break the solver, so restore their size before collision changes recompute mass.
    // 일부 공격 애니메이션은 본 크기를 0으로 줄여 파츠를 숨깁니다. 이 바디는 질량이 없어 물리 계산을 깨뜨리므로, 충돌 변경으로 질량이 다시 계산되기 전에 크기를 되돌립니다.
    constexpr double MinBodyScaleRatio = 0.1;
    const FVector MeshScale = GetMesh()->GetComponentScale();
    for (FBodyInstance* Body : GetMesh()->Bodies)
    {
        if (Body && Body->IsValidBodyInstance()
            && Body->Scale3D.GetAbsMin() < MeshScale.GetAbsMin() * MinBodyScaleRatio) Body->UpdateBodyScale(MeshScale, true);
    }
    GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
    // Keep floor and wall contacts without letting overlapping physics bodies push the corpse.
    // 바닥과 벽 충돌은 유지하고 겹친 물리 바디가 시체를 밀지 못하게 합니다.
    GetMesh()->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
    GetMesh()->SetAllBodiesSimulatePhysics(true);
    // Add the launch velocity to every body so limbs move with the pelvis instead of being dragged.
    // 팔다리가 골반에 끌려가지 않도록 모든 바디에 같은 발사 속도를 더합니다.
    GetMesh()->WakeAllRigidBodies();
    GetMesh()->SetAllPhysicsLinearVelocity(DeathImpulse, true);

    // Allow the launch arc and one second of settling even if the solver never puts every body to sleep.
    // 모든 바디가 수면 상태에 들지 않아도 발사 궤적과 착지 후 1초의 여유를 두고 멈춥니다.
    const float Gravity = -GetWorld()->GetGravityZ();
    const float FlightSeconds = Gravity > UE_KINDA_SMALL_NUMBER ? 2.f * FMath::Max(0.f, static_cast<float>(DeathImpulse.Z)) / Gravity : 0.f;
    GetWorldTimerManager().SetTimer(DeathRagdollTimer, this, &AUnitBase::StopDeathRagdoll, FlightSeconds + 1.f, false);
}

void AUnitBase::StopDeathRagdoll()
{
    USkeletalMeshComponent* UnitMesh = GetMesh();
    if (!bIsDead || !IsValid(UnitMesh)) return;

    // Keep the last post-physics pose instead of evaluating the living animation again.
    // 생전 애니메이션을 다시 평가하지 않도록 마지막 물리 계산이 반영된 자세를 고정합니다.
    UnitMesh->SetComponentTickEnabled(false);
    UnitMesh->SetAllPhysicsLinearVelocity(FVector::ZeroVector);
    UnitMesh->SetAllPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    UnitMesh->SetAllBodiesSimulatePhysics(false);
    UnitMesh->SetSimulatePhysics(false);
    UnitMesh->SetAllBodiesPhysicsBlendWeight(0.f);
    UnitMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AUnitBase::CancelCurrentAction()
{
    if (!HasAuthority())
    {
        return;
    }
    SetRoundCastMontage(nullptr);
    if (AAIController* AI = Cast<AAIController>(GetController()))
    {
        AI->StopMovement();
    }
    GetCharacterMovement()->StopMovementImmediately();
    SetRoundMovementVelocity(FVector::ZeroVector);
    if (AbilitySystem)
    {
        AbilitySystem->CancelAllAbilities();
    }
}

void AUnitBase::SetCurrentTile(ACombatGridTile* NewTile)
{
    if (!HasAuthority())
    {
        return;
    }

    if (!NewTile || CurrentTile == NewTile)
        return;

    if (CurrentTile)
    {
        CurrentTile->SetOccupyingUnit(nullptr);
    }

    CurrentTile = NewTile;
    ForceNetUpdate();

    CurrentTile->SetOccupyingUnit(this);

    ACombatManager* CombatManager = Cast<ACombatManager>(UGameplayStatics::GetActorOfClass(GetWorld(), ACombatManager::StaticClass()));

    if (CombatManager)
    {
        CombatManager->RefreshTileProtectedByFront();
    }
}

float AUnitBase::GetAttackStatBonus(const FGameplayTagContainer& SkillTags) const
{
    if (!AttributeSet) return 0.0f;
    if (SkillTags.HasTagExact(ProjectACombatTags::Skill_Town_Lesson)) return FMath::Max(AttributeSet->GetStrength(), AttributeSet->GetIntelligence());
    float Bonus = 0.0f;
    if (SkillTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) Bonus += AttributeSet->GetStrength();
    if (SkillTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)) Bonus += AttributeSet->GetIntelligence();
    return FMath::IsFinite(Bonus) ? FMath::Max(0.0f, Bonus) : 0.0f;
}

bool AUnitBase::ConfigureProfession(float MaxHP, int32 InMaxMP, const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills, float Speed, float Strength, float Intelligence)
{
    if (!HasAuthority() || IsBusy() || !AbilitySystem || !AttributeSet || !UnitDataRules::IsValidMaxHP(MaxHP) || !UnitDataRules::IsValidMP(InMaxMP, 0))
    {
        return false;
    }
    if (!UnitDataRules::IsValidSpeed(Speed) || !UnitDataRules::IsValidAttribute(Strength) || !UnitDataRules::IsValidAttribute(Intelligence))
    {
        return false;
    }
    FText SkillsError;
    if (!UnitDataRules::ValidateSkills(Skills, false, SkillsError)) return false;
    InitMaxHP = MaxHP;
    MaxMP = InMaxMP;
    RestoreFullMP();
    EquippedSkillDataAssets = Skills;
    DefaultAttackAbilityClass = Skills.IsEmpty() ? nullptr : Skills[0]->AbilityClass;
    AbilitySystem->ClearAllAbilities();
    AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetMaxHPAttribute(), MaxHP);
    AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), MaxHP);
    AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), Speed);
    AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetStrengthAttribute(), Strength);
    AbilitySystem->SetNumericAttributeBase(UAS_Unit::GetIntelligenceAttribute(), Intelligence);
    RefreshSkillPresentation();
    return true;
}

void AUnitBase::SetDebugEquippedSkills(const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills)
{
    EquippedSkillDataAssets = Skills;
    DefaultAttackAbilityClass = Skills.IsEmpty() ? nullptr : Skills[0]->AbilityClass;
    // Round execution consumes resolved profiles directly; preserve existing GAS effects and attributes.
    // 라운드 실행은 해석된 프로필을 직접 사용하므로 기존 GAS 효과와 어트리뷰트를 보존합니다.
    RefreshSkillPresentation();
    ForceNetUpdate();
}
