#pragma once

#include "CoreMinimal.h"
#include "Types/SkillTypes.h"
#include "Combat/Round/CombatStatusTypes.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"
#include "CombatRoundTypes.generated.h"

class AUnitBase;
class UAnimMontage;
class UAnimSequenceBase;
class UGameplayEffect;
class UNiagaraSystem;
class UParticleSystem;
class USoundBase;
class UStaticMesh;

// Endpoint space belongs to the authored Niagara graph; ParameterType preserves legacy defaults.
// 끝점 공간은 작성된 Niagara 그래프가 결정하며 ParameterType은 기존 기본 동작을 보존합니다.
UENUM(BlueprintType)
enum class ECombatVfxEndpointSpace : uint8
{
    ParameterType,
    ComponentLocal,
    World
};

// Reference source effects without duplicating their packages or running third-party Blueprint logic.
// 원본 패키지를 복제하거나 외부 Blueprint 로직을 실행하지 않고 효과를 참조합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatSkillVfx
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TSoftObjectPtr<UNiagaraSystem> Niagara;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TSoftObjectPtr<UParticleSystem> Cascade;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FTransform RelativeTransform = FTransform::Identity;

    // Optional original audio is separate from sounds already authored inside a Niagara system.
    // 선택적 원본 오디오는 Niagara 시스템 내부에 이미 작성된 사운드와 별개입니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
    TSoftObjectPtr<USoundBase> Sound;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.0", ClampMax = "10.0"))
    float SoundVolume = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.125", ClampMax = "4.0"))
    float SoundPitch = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.01", ClampMax = "60.0"))
    float SoundMaxDuration = 5.f;

    // Bind typed endpoints before activation; empty names retain the original Niagara values.
    // 활성화 전에 타입에 맞는 끝점을 연결하며 빈 이름은 원본 Niagara 값을 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Niagara Parameters")
    FName StartPositionParameter;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Niagara Parameters")
    ECombatVfxEndpointSpace StartPositionSpace = ECombatVfxEndpointSpace::ParameterType;

    // Apply the start offset in the selected endpoint space, independently of its Niagara data type.
    // Niagara 자료형과 별개로 선택한 끝점 공간에서 시작 오프셋을 적용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Niagara Parameters")
    FVector StartPositionOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Niagara Parameters")
    FName EndPositionParameter;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Niagara Parameters")
    ECombatVfxEndpointSpace EndPositionSpace = ECombatVfxEndpointSpace::ParameterType;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, NotReplicated, Category = "Niagara Parameters")
    TMap<FName, bool> BoolParameters;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, NotReplicated, Category = "Niagara Parameters")
    TMap<FName, float> FloatParameters;

    // Native map replication is unsupported; serialize bounded cosmetic overrides explicitly.
    // 기본 Map 복제는 지원되지 않으므로 수량이 제한된 표현용 재정의를 명시적으로 직렬화합니다.
    bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FCombatSkillVfx> : public TStructOpsTypeTraitsBase2<FCombatSkillVfx>
{
    enum
    {
        WithNetSerializer = true
    };
};

UENUM(BlueprintType)
enum class ECombatRoundPhase : uint8
{
    WaitingForPlayers,
    Planning,
    Resolving,
    Finished,
    Suspended
};

UENUM(BlueprintType)
enum class ECombatRoundActionPhase : uint8
{
    Planned,
    Waiting,
    Approaching,
    Casting,
    Complete,
    Cancelled,
    Recovery
};

UENUM(BlueprintType)
enum class ECombatRoundSkillKind : uint8
{
    Melee,
    Projectile,
    GroundAttack,
    // Preserve the serialized Wait value after removing the former cover entry.
    // 기존 엄호 항목을 제거한 뒤에도 직렬화된 대기 값을 유지합니다.
    Wait = 4
};

UENUM(BlueprintType)
enum class ECombatRoundApproach : uint8
{
    None,
    Unit,
    Location
};

UENUM(BlueprintType)
enum class ECombatRoundTargetLoss : uint8
{
    Cancel,
    KeepLocation,
    NearestEnemy
};

// A single target preserves existing content; limits bound server work rather than choose balance values.
// 단일 대상은 기존 콘텐츠를 보존하며 상한은 밸런스 수치가 아니라 서버 작업량을 제한합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatChainSettings
{
    GENERATED_BODY()

    // Include the first struck enemy in the total target count.
    // 총 대상 수에 최초 피격 적을 포함합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chain", meta = (ClampMin = "1", ClampMax = "32"))
    int32 MaxTargets = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chain", meta = (ClampMin = "0.0", ClampMax = "100000.0", EditCondition = "MaxTargets > 1"))
    float JumpDistance = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chain", meta = (ClampMin = "0.0", ClampMax = "10.0", EditCondition = "MaxTargets > 1"))
    float JumpIntervalSeconds = 0.f;

    // Apply this factor cumulatively after each jump; one preserves the authored damage.
    // 점프마다 배율을 누적 적용하며 1은 작성된 피해량을 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chain", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "MaxTargets > 1"))
    float DamageMultiplierPerJump = 1.f;

    bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FCombatChainSettings> : public TStructOpsTypeTraitsBase2<FCombatChainSettings>
{
    enum
    {
        WithNetSerializer = true
    };
};

// Slot queries preserve content classification through equipment grants and authoritative execution.
// 슬롯 조건은 장비 스킬 부여와 권위 실행까지 콘텐츠 태그 분류를 보존합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatEquipmentRequirement
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FGameplayTag Slot;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FGameplayTagQuery ItemQuery;
};

// Each strike uses its own weapon and collision at an offset after the first windup.
// 각 타격은 첫 선딜 이후의 시간차에 해당 무기와 개별 충돌 판정을 사용합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatMeleeStrike
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", ClampMax = "10.0"))
    float DelaySeconds = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FGameplayTag WeaponSlot;
};

// Equipment modifies an owner's execution copy without changing the source skill ID or its stat scaling.
// 장비는 원본 스킬 ID와 능력치 산식을 보존하고 소유자의 실행 사본만 변경합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatSkillVariant
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    int32 UnitId = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly)
    FGameplayTagContainer OriginalTags;

    UPROPERTY(BlueprintReadOnly)
    FGameplayTag Shape;

    UPROPERTY(BlueprintReadOnly)
    float PowerScale = 1.f;

    UPROPERTY(BlueprintReadOnly)
    float LengthCm = 0.f;

    UPROPERTY(BlueprintReadOnly)
    float InnerRadiusCm = 0.f;

    UPROPERTY(BlueprintReadOnly)
    float PulseSeconds = 0.f;

    UPROPERTY(BlueprintReadOnly)
    float WidthCm = 0.f;

    UPROPERTY(BlueprintReadOnly)
    float AngleDegrees = 0.f;

    UPROPERTY(BlueprintReadOnly)
    int32 MinimumTargets = 1;

    UPROPERTY(BlueprintReadOnly)
    int32 PierceCount = 0;

    UPROPERTY(BlueprintReadOnly)
    int32 ChainCount = 0;

    UPROPERTY(BlueprintReadOnly)
    int32 ProjectileCount = 1;

    UPROPERTY(BlueprintReadOnly)
    float SpreadDegrees = 30.f;

    UPROPERTY(BlueprintReadOnly)
    bool bFork = false;

    UPROPERTY(BlueprintReadOnly)
    bool bReturnOnly = false;

    UPROPERTY(BlueprintReadOnly)
    bool bPersistentArea = false;

    UPROPERTY(BlueprintReadOnly)
    int32 ExtraTargetId = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly)
    int32 TargetLimit = 0;

    UPROPERTY(BlueprintReadOnly)
    bool bRepeatShot = false;

    UPROPERTY(BlueprintReadOnly)
    float FirstHitScale = 1.f;

    UPROPERTY(BlueprintReadOnly)
    float PiercedHitScale = 1.f;

    UPROPERTY(BlueprintReadOnly)
    FGameplayTagContainer Modifiers;
};

// Round execution values and optional presentation are resolved without activating legacy abilities.
// 기존 어빌리티를 활성화하지 않고 라운드 실행 수치와 선택적 표현을 해석합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatRoundSkill
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FName SkillId;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    FCombatSkillVariant Variant;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FText Name;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target")
    ESkillTargetRule TargetRule = ESkillTargetRule::EnemyUnit;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
    FCombatSkillVfx Vfx;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
    FCombatSkillVfx ImpactVfx;

    // The first beam, breath or projectile visual starts at this socket while collision remains in combat space.
    // 첫 연결 광선·브레스·투사체의 연출만 소켓에서 시작하며 충돌 판정은 전투 좌표를 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
    FName CastOriginSocket;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
    FVector CastOriginOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
    bool bAimAtHead = false;

    // Projectile skills may fly a plain mesh, such as an arrow, instead of the temporary sphere; it is shown alongside any Vfx.
    // 투사체 스킬은 임시 구체 대신 화살 같은 일반 메시를 날릴 수 있으며 Vfx가 있으면 함께 표시됩니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
    TSoftObjectPtr<UStaticMesh> ProjectileMesh;

    // Turns and scales the mesh so its tip points along the flight direction (+X).
    // 메시 끝이 비행 방향(+X)을 향하도록 회전·크기를 맞춥니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (EditCondition = "!ProjectileMesh.IsNull()"))
    FTransform ProjectileMeshTransform;

    // A shared actor transform moves the visual and query volume; no rigid-body simulation is used.
    // 같은 액터 변환으로 연출과 판정 영역을 이동하며 강체 물리 시뮬레이션은 사용하지 않습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect Collision")
    bool bUseEffectCollision = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect Collision", meta = (EditCondition = "bUseEffectCollision"))
    FVector EffectHalfExtent = FVector(150.f, 150.f, 100.f);

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect Collision", meta = (EditCondition = "bUseEffectCollision"))
    FVector EffectOffset = FVector(150.f, 0.f, 0.f);

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect Collision", meta = (EditCondition = "bUseEffectCollision"))
    FVector EffectTravel = FVector::ZeroVector;

    // Start the visual at release, then enable collision after this preparation time.
    // 발동 시 연출을 시작한 뒤 이 준비 시간이 지나면 충돌 판정을 활성화합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect Collision", meta = (ClampMin = "0.0", ClampMax = "10.0", EditCondition = "bUseEffectCollision"))
    float EffectHitDelaySeconds = 0.f;

    // Keep the active collision interval independent of the visual preparation delay.
    // 실제 충돌 판정 기간은 연출 준비 지연과 별개로 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect Collision", meta = (ClampMin = "0.01", ClampMax = "10.0", EditCondition = "bUseEffectCollision"))
    float EffectDuration = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect Collision", meta = (EditCondition = "bUseEffectCollision"))
    bool bEffectSphere = false;

    // Empty tag conditions preserve existing content; effects receive these tags through a GAS spec.
    // 빈 태그 조건은 기존 콘텐츠를 유지하며 효과는 GAS Spec을 통해 이 태그를 받습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
    FGameplayTagContainer EffectTags;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chain")
    FCombatChainSettings Chain;

    // Every successful hit applies these statuses after its effect; an empty list keeps existing content.
    // 성공한 모든 피격은 효과 적용 뒤 이 상태를 부여하며 빈 목록은 기존 콘텐츠를 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Status")
    TArray<FCombatStatusApplication> StatusApplications;

    // A direct hit also applies the wearer's summed equipment status amount times the power scale; an entry here replaces that scale's ratio for one status.
    // 직접 적중은 착용 장비의 상태 수치 합계에 위력 배율을 곱해 함께 부여하며, 여기에 적은 상태는 그 배율의 비율을 대신 씁니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
    TArray<FCombatStatusScale> EquipmentStatusScales;

    // A surviving target of a direct hit slides this far away from the attacker; walls stop the slide and 0 disables it.
    // 직접 피해를 받고 생존한 대상이 공격자 반대편으로 이 거리만큼 밀려나며 벽에 닿으면 멈추고 0이면 밀려나지 않습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
    float KnockbackCm = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
    FGameplayTagQuery SourceTagQuery;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
    FGameplayTagQuery TargetTagQuery;

    // Only Instant effects fit the checkpoint contract; an unset effect uses the existing Data.Damage effect.
    // 체크포인트 계약은 Instant 효과만 지원하며 효과가 비어 있으면 기존 Data.Damage 효과를 사용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
    TSubclassOf<UGameplayEffect> EffectClass;

    // Retain authored legacy ability requirements without reactivating its retired lifecycle.
    // 사용 중단된 생명주기를 다시 활성화하지 않고 기존 어빌리티의 제작 조건을 보존합니다.
    UPROPERTY(BlueprintReadOnly, Category = "Effect")
    FGameplayTagContainer SourceRequiredTags;

    UPROPERTY(BlueprintReadOnly, Category = "Effect")
    FGameplayTagContainer SourceBlockedTags;

    UPROPERTY(BlueprintReadOnly, Category = "Effect")
    FGameplayTagContainer TargetRequiredTags;

    UPROPERTY(BlueprintReadOnly, Category = "Effect")
    FGameplayTagContainer TargetBlockedTags;

    // Weapon traces sample this montage on the server; cosmetic notifies never apply damage.
    // 무기 궤적은 서버가 이 몽타주에서 샘플링하며 표현용 Notify는 피해를 적용하지 않습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
    TObjectPtr<UAnimMontage> CastMontage = nullptr;

    // Optional looping full-body animation shown while approaching; the round simulation still owns every position change.
    // 접근 중 공통 보행 대신 반복 재생하는 선택적 전신 애니메이션이며 위치 변화는 계속 라운드 시뮬레이션이 결정합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (AllowedClasses = "/Script/Engine.AnimSequence"))
    TObjectPtr<UAnimSequenceBase> ApproachAnimation = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (ClampMin = "0.1", ClampMax = "5.0"))
    float ApproachAnimationPlayRate = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    ECombatRoundSkillKind Kind = ECombatRoundSkillKind::Melee;

    // TargetAndSides sweeps across the aim point perpendicular to the horizontal attack direction.
    // TargetAndSides는 조준점을 중심으로 수평 공격 방향에 수직인 선분을 따라 타격합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (EditCondition = "Kind == ECombatRoundSkillKind::Melee"))
    ESkillAreaType MeleeArea = ESkillAreaType::Single;

    // Hit every enemy overlapping the forward box.
    // 전방 박스와 겹치는 모든 적을 타격합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (EditCondition = "Kind == ECombatRoundSkillKind::Melee"))
    bool bUseMeleeAreaCollision = false;

    // Box half extents in cm, with the rear face at the caster. TargetAndSides uses only Y for the sweep distance on each side of the aim point.
    // 시전자 위치에서 시작하는 박스의 전방·좌우·높이 반크기(cm)입니다. TargetAndSides는 조준점 양쪽으로 각각 Y만큼 타격합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.1", ClampMax = "1000.0", EditCondition = "bUseMeleeAreaCollision || MeleeArea == ESkillAreaType::TargetAndSides"))
    FVector MeleeAreaHalfExtent = FVector(75.f, 250.f, 100.f);

    // Trace the equipped blade during a bounded swing window instead of a fixed forward volume.
    // 고정 전방 범위 대신 제한된 휘두르기 구간에 장착한 칼날의 궤적을 검사합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Trace")
    bool bUseWeaponTrace = false;

    // Component and socket names bind authored geometry, not weapon classifications.
    // 컴포넌트와 소켓 이름은 무기 분류가 아니라 작성된 판정 지오메트리를 연결합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Trace", meta = (EditCondition = "bUseWeaponTrace"))
    FName WeaponComponentName;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Trace", meta = (EditCondition = "bUseWeaponTrace"))
    FName WeaponBaseSocket;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Trace", meta = (EditCondition = "bUseWeaponTrace"))
    FName WeaponTipSocket;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Trace", meta = (EditCondition = "bUseWeaponTrace"))
    FName WeaponMontageSlot = TEXT("DefaultSlot");

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Trace", meta = (ClampMin = "0.01", ClampMax = "5.0", EditCondition = "bUseWeaponTrace"))
    float WeaponTraceDuration = 0.2f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Trace", meta = (ClampMin = "0.1", ClampMax = "100.0", EditCondition = "bUseWeaponTrace"))
    float WeaponTraceRadius = 4.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    ECombatRoundApproach Approach = ECombatRoundApproach::Unit;

    // Preserve serialized policies; resolving forces NearestEnemy only for enemy-unit melee and projectile attacks, other skills keep their authored policy.
    // 저장된 정책은 보존하며 해석 시 적 유닛 대상 근접·투사체 공격만 가장 가까운 적 재선택으로 강제하고 나머지 스킬은 작성된 정책을 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    ECombatRoundTargetLoss TargetLoss = ECombatRoundTargetLoss::NearestEnemy;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    bool bHoming = false;

    // Restrict projectile collisions to the aimed unit only when the skill explicitly requires it.
    // 스킬이 명시적으로 요구하는 경우에만 투사체 충돌을 조준 유닛으로 제한합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (EditCondition = "Kind == ECombatRoundSkillKind::Projectile"))
    bool bTargetOnly = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float WindupSeconds = 0.3f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
    TArray<FCombatEquipmentRequirement> RequiredEquipment;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
    FText EquipmentRequirementText;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
    bool bUseEquippedWeaponDamage = false;

    // Empty strikes preserve single-release skills; explicit strikes pay costs once for the entire cast.
    // 빈 타격 목록은 단발 스킬을 유지하며 명시적 연속 타격은 전체 시전에 비용을 한 번만 지불합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee Sequence")
    TArray<FCombatMeleeStrike> MeleeStrikes;

    // A single attack can select one weapon slot; a melee sequence can override it for each hit.
    // 단발 공격은 무기 슬롯을 지정할 수 있으며 연속 타격은 타격마다 이를 재지정할 수 있습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (EditCondition = "bUseEquippedWeaponDamage"))
    FGameplayTag DamageWeaponSlot;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float Power = 25.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float HitRange = 150.f;

    // The melee sweep radius is capped at half the forward reach to keep its volume in front of the caster.
    // 근접 스윕 반경은 전방 사거리의 절반으로 제한하여 판정 범위를 시전자 앞에 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.1", ClampMax = "1000.0", EditCondition = "Kind == ECombatRoundSkillKind::Melee"))
    float MeleeRadius = 35.f;

    // Melee approach applies the round speed scale to this authored movement rate.
    // 근접 접근은 이 작성 이동 속도에 라운드 속도 배율을 적용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float MoveSpeed = 700.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float ProjectileSpeed = 700.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float ProjectileRadius = 12.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float ProjectileLifetime = 5.f;

    // MP spent when the action starts in auto battle or when the round locks in DebugCombat planning; basic attacks cost 0.
    // 자동 전투에서는 행동 시작 시, DebugCombat 계획에서는 라운드 잠금 시 소모하는 MP이며 기본 공격은 0입니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cost", meta = (ClampMin = "0", ClampMax = "100"))
    int32 MPCost = 0;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cost", meta = (ClampMin = "0", ClampMax = "100"))
    int32 AmmoCost = 0;

    // Auto battle cooldown read from the current SKILL_COOLDOWNS table at combat start.
    // 전투 시작 시 현재 SKILL_COOLDOWNS 표에서 읽는 자동 전투 쿨타임입니다.
    UPROPERTY(BlueprintReadOnly, Category = "Cost")
    float CooldownSeconds = 0.f;
};

// Requests carry identifiers and coordinates, never client-authored damage or timing.
// 요청은 식별자와 좌표만 전달하며 클라이언트가 피해나 시각을 지정하지 않습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatRoundCommand
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    int32 UnitId = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly)
    FName SkillId;

    UPROPERTY(BlueprintReadOnly)
    int32 TargetUnitId = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly)
    bool bHasTargetLocation = false;

    UPROPERTY(BlueprintReadOnly)
    FVector TargetLocation = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCombatRoundUnitView
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    int32 UnitId = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly)
    int32 OwnerSlot = 0;

    UPROPERTY(BlueprintReadOnly)
    bool bEnemy = false;

    // Companions use their own combat ID and retain the summoner's ID even when changing teams.
    // 동반자는 별도 전투 ID를 가지며 진영이 바뀌어도 소환자의 ID를 유지합니다.
    UPROPERTY(BlueprintReadOnly)
    int32 CompanionOf = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly)
    FGameplayTag CompanionTag;

    UPROPERTY(BlueprintReadOnly)
    bool bTurned = false;

    UPROPERTY(BlueprintReadOnly)
    TObjectPtr<AUnitBase> Unit = nullptr;

    UPROPERTY(BlueprintReadOnly)
    float Speed = 0.0f;

    UPROPERTY(BlueprintReadOnly)
    TArray<FName> SkillIds;

    UPROPERTY(BlueprintReadOnly)
    float HP = 0.f;

    UPROPERTY(BlueprintReadOnly)
    int32 Ammo = 0;

    UPROPERTY(BlueprintReadOnly)
    FIntPoint HomeCoord = FIntPoint::ZeroValue;

    UPROPERTY(BlueprintReadOnly)
    FCombatRoundCommand Command;

    UPROPERTY(BlueprintReadOnly)
    bool bReady = false;

    UPROPERTY(BlueprintReadOnly)
    ECombatRoundActionPhase ActionPhase = ECombatRoundActionPhase::Planned;

    // Presentation follows the first applied impact or the final miss, independently of the cast animation.
    // 시전 애니메이션과 별개로 최초 적용된 피격 또는 마지막 불발 종료를 시점 연출에 전달합니다.
    UPROPERTY(BlueprintReadOnly)
    bool bSkillImpactSettled = false;

    UPROPERTY(BlueprintReadOnly)
    bool bAwaitingSkillImpact = false;

    // Planning: speed-based seconds after resolution start; auto battle: absolute simulation time when the current action began.
    // 계획 흐름에서는 판정 시작 후 속도 기반 지연(초), 자동 전투에서는 현재 행동이 시작된 절대 시뮬레이션 시각입니다.
    UPROPERTY(BlueprintReadOnly)
    float StartDelay = 0.f;

    // Skill time scale of the current action, fixed when the action starts; 1 outside auto battle. Server only.
    // 현재 행동의 스킬 시간 배율이며 행동 시작 시 고정합니다. 오토배틀이 아니면 1이고 서버에서만 씁니다.
    UPROPERTY(NotReplicated)
    float ActionTimeScale = 1.f;

    // Whole seconds until this unit breaks out of its cocoon; zero without one.
    // 유닛이 고치에서 나올 때까지 남은 초이며 고치가 없으면 0입니다.
    UPROPERTY(BlueprintReadOnly)
    int32 SealSeconds = 0;

    UPROPERTY(BlueprintReadOnly)
    int32 ShadowSeconds = 0;

    // Instant stuns do not occupy a stack in Statuses. Only the server knows when the action lock expires.
    // 즉시 적용되는 스턴은 상태 수치로 남지 않으며 행동 제한의 종료는 서버가 판정합니다.
    UPROPERTY(BlueprintReadOnly)
    bool bStunned = false;

    // Server diagnostics only; clients derive their display from phases and commands, so the text is not replicated.
    // 서버 진단 전용이며 클라이언트는 단계와 명령으로 표시를 만들므로 이 문구는 복제하지 않습니다.
    UPROPERTY(BlueprintReadOnly, NotReplicated)
    FText Status;

    // Harmful statuses are combat-local and cleared when the combat ends.
    // 해로운 상태는 전투 안에서만 유지되며 전투가 끝나면 정리됩니다.
    UPROPERTY(BlueprintReadOnly)
    TArray<FCombatStatusEntry> Statuses;

#if WITH_DEV_AUTOMATION_TESTS
    // Count explicit spends on this target independently of decay, cleansing and death.
    // 자연 감소·정화·사망과 분리해 이 대상에게서 실제 소모한 상태 수치만 집계합니다.
    TMap<FGameplayTag, int32> ConsumedStatuses;
#endif

    // Remaining auto battle cooldown per entry of SkillIds, in seconds.
    // SkillIds 항목별 남은 자동 전투 쿨타임(초)입니다.
    UPROPERTY(BlueprintReadOnly)
    TArray<float> SkillCooldowns;

    // Store hit history per combatant so separate battles never share reaction windows.
    // 반응 조건이 전투 사이에 공유되지 않도록 유닛별 피격 이력을 저장합니다.
    UPROPERTY()
    float LastMovementSeconds = 0.f;

    UPROPERTY()
    float LastDirectHitSeconds = -1.f;

    UPROPERTY()
    float LastMeleeHitSeconds = -1.f;

    UPROPERTY()
    int32 LastAttackerId = INDEX_NONE;

    UPROPERTY()
    float StoredDirectLoss = 0.f;

    UPROPERTY()
    float IncomingMeleeUntil = -1.f;

    UPROPERTY()
    float BraceUntil = -1.f;

    UPROPERTY()
    float NextAttackPenalty = 0.f;

    UPROPERTY()
    bool bPenaltyMeleeOnly = false;

    UPROPERTY()
    bool bInterruptRequested = false;

    UPROPERTY()
    int32 WeaponHitCount = 0;

    UPROPERTY()
    float ArmorWeakenedUntil = -1.f;

    UPROPERTY(NotReplicated)
    bool bArmorWeaknessExtended = false;

    UPROPERTY(NotReplicated)
    FGameplayTagContainer SeamSlots;

    UPROPERTY(NotReplicated)
    TArray<FIntPoint> SeamContacts;

    UPROPERTY()
    float NextApproachUntil = -1.f;

    UPROPERTY()
    float SlipUntil = -1.f;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCombatRoundView
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    FGuid CombatId;

    UPROPERTY(BlueprintReadOnly)
    int32 RoundNumber = 0;

    UPROPERTY(BlueprintReadOnly)
    int32 PlanRevision = 0;

    UPROPERTY(BlueprintReadOnly)
    ECombatRoundPhase Phase = ECombatRoundPhase::WaitingForPlayers;

    UPROPERTY(BlueprintReadOnly)
    float ElapsedSeconds = 0.f;

    UPROPERTY(BlueprintReadOnly)
    int32 PendingProjectiles = 0;

    UPROPERTY(BlueprintReadOnly)
    int32 PendingEffects = 0;

    UPROPERTY(BlueprintReadOnly)
    FText Message;

    UPROPERTY(BlueprintReadOnly)
    TArray<FCombatRoundUnitView> Units;
};

namespace CombatRoundRules
{
    inline constexpr int32 MaximumAmmo = 100;
    // Preserve the two four-member teams for snapshots and debug sessions. PvE has its own population limit.
    // 스냅샷과 디버그는 양쪽 네 명씩 유지하고 PvE에는 별도의 적 수 제한을 적용합니다.
    inline constexpr int32 MaxCombatUnits = 8;
    inline constexpr int32 MaxPveEnemies = 10;
    inline constexpr int32 MaxPveUnits = 4 + MaxPveEnemies;
    PROJECTA_API float StartDelay(float HighestSpeed, float UnitSpeed);
    PROJECTA_API float AttackMoveSpeed(const FCombatRoundSkill& Skill, float RoundSpeed);
    // Auto battle skill charge: every unit gains charge once per tick, and a skill needs its cooldown seconds × this gauge.
    // 오토배틀 스킬 충전: 유닛은 틱마다 한 번 충전을 얻고 스킬은 쿨타임(초) × 이 게이지만큼 필요합니다.
    inline constexpr float ChargeTickSeconds = 0.1f;
    inline constexpr float ChargeGaugePerSecond = 100.f;
    inline constexpr float MinimumChargePerTick = 1.f;
    // Charge gained per tick from the current combat speed (agility minus chill); never below the minimum, so a unit cannot stall.
    // 현재 전투 속도(민첩 − 냉각)로 틱마다 얻는 충전량이며 유닛이 멈추지 않도록 최소값 아래로 내려가지 않습니다.
    PROJECTA_API float ChargePerTick(float CombatSpeed);
    // Charge left after a skill use: the skill's gauge is spent and at most one tick of the surplus carries over.
    // 스킬 사용 뒤 남는 충전이며 스킬 게이지를 소모하고 남은 충전은 최대 한 틱분만 이월합니다.
    PROJECTA_API float ChargeAfterUse(float Charge, float Gauge, float PerTick);
    // Cast time multiplier matching the charge rate: 1 when a tick charges exactly one tick of gauge (speed 10). Auto battle only; manual rounds stay at 1.
    // 충전 속도와 같은 비율의 시전 시간 배율이며 한 틱에 게이지 한 틱분을 충전할 때(속도 10) 1입니다. 오토배틀에만 쓰고 수동 라운드는 1을 유지합니다.
    PROJECTA_API float SkillTimeScale(float CombatSpeed);
    PROJECTA_API bool IsTerminal(ECombatRoundActionPhase Phase);
    PROJECTA_API FCombatRoundCommand MakeIdleCommand(const FCombatRoundUnitView& Entry);
    PROJECTA_API bool IsOwnTerritory(bool bEnemy, FIntPoint Coord);
    PROJECTA_API bool UsesUnitTarget(const FCombatRoundSkill& Skill);
    PROJECTA_API bool MatchesTargetTeam(const FCombatRoundSkill& Skill, bool bSourceEnemy, bool bTargetEnemy);
    PROJECTA_API bool UsesChain(const FCombatRoundSkill& Skill);
    // Coverage follows authoritative execution geometry, including target locks and chain limits.
    // 단일 대상 제한과 연쇄 수를 포함한 실제 권위 실행의 판정 형태로 적용 범위를 구분합니다.
    PROJECTA_API bool CanHitMultipleTargets(const FCombatRoundSkill& Skill);
    PROJECTA_API FText TargetCoverageText(const FCombatRoundSkill& Skill);
    PROJECTA_API bool IsSupportedEffectDuration(const FCombatRoundSkill& Skill);
    PROJECTA_API bool IsValidSkill(const FCombatRoundSkill& Skill);
}
