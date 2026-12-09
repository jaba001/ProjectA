#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystemComponent.h"
#include "GAS/Attribute/AS_Unit.h"
#include "Types/UnitActionTypes.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "UnitBase.generated.h"

class ACombatGridTile;
class ACombatRoundCoordinator;
class AUnitAIController;
class UGameplayAbility;
class USkillDefinitionDataAsset;
class AUnitBase;
class UAnimInstance;
class UAnimMontage;
class UAnimSequenceBase;
class UCharacterAppearanceComponent;
class UCharacterEquipmentComponent;

// Team affiliation used by combat units.
// 전투 유닛의 소속 팀을 나타냅니다.
UENUM(BlueprintType)
enum class ETeam : uint8
{
    Player,
    Enemy
};

// High-level action currently being performed by a unit.
// 유닛이 현재 수행 중인 상위 행동 종류입니다.
UENUM(BlueprintType)
enum class EUnitActionType : uint8
{
    None,
    Skill,
    Move,
    Item
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnUnitActionCompleted, AUnitBase*, EUnitActionType, EUnitActionResult);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnUnitDied, AUnitBase*);

// Movement and action phase used while a unit is busy.
// 유닛이 바쁜 동안 사용하는 이동 및 행동 단계입니다.
UENUM(BlueprintType)
enum class EUnitMovePhase : uint8
{
    None,
    MovingToTile,
    MovingToTarget,
    WaitingForSkill,
    ReturningToOriginalTile
};

// Base character class for all combat units.
// 모든 전투 유닛의 기본 캐릭터 클래스입니다.
UCLASS()
class PROJECTA_API AUnitBase
    : public ACharacter
    , public IAbilitySystemInterface
{
    GENERATED_BODY()

public:
    // Construction and base interface
    // 생성과 기본 인터페이스 처리입니다.
    AUnitBase(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

    // Cosmetic selection follows the unit without changing its attributes or death physics.
    // 능력치나 사망 물리를 변경하지 않고 유닛에 외형 선택을 적용합니다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UnitBase|Appearance")
    TObjectPtr<UCharacterAppearanceComponent> CharacterAppearance;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UnitBase|Equipment")
    TObjectPtr<UCharacterEquipmentComponent> CharacterEquipment;

    // Cosmetic launch data is editable per unit Blueprint and never moves the collision origin.
    // 유닛 Blueprint별 표현 발사 데이터를 편집하며 충돌 원점은 이동하지 않습니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UnitBase|Presentation")
    FName ProjectileVisualSocket = TEXT("hand_r");

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UnitBase|Presentation")
    FVector ProjectileVisualSocketOffset = FVector::ZeroVector;

    // The actor-local fallback supports skeletons without the configured hand socket.
    // 설정한 손 소켓이 없는 스켈레톤에는 액터 로컬 대체 위치를 사용합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UnitBase|Presentation")
    FVector ProjectileVisualFallbackOffset = FVector(40.f, 0.f, 45.f);

    // Returns the ability system component for GAS integration.
    // GAS 연동에 사용할 어빌리티 시스템 컴포넌트를 반환합니다.
    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

    // Returns the unit attribute set.
    // 유닛 어트리뷰트 세트를 반환합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|GAS")
    UAS_Unit* GetAttributeSet() const { return AttributeSet; }

    // Actor lifecycle
    // 액터 생명주기 처리입니다.
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaTime) override;

    // Network replication
    // 네트워크 복제 속성을 등록합니다.
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // Update locomotion inputs without enabling a second movement simulation.
    // 별도 이동 시뮬레이션을 활성화하지 않고 보행 입력을 갱신합니다.
    void SetRoundMovementVelocity(const FVector& InVelocity);

    // The server starts cosmetic round montages; null stops only the previous round montage.
    // 서버가 라운드 표현용 몽타주를 시작하며 null은 이전 라운드 몽타주만 중지합니다.
    void SetRoundCastMontage(UAnimMontage* Montage, bool bImmediateStop = false);

    // The server loops an approach animation until the cast montage or any round montage stop replaces it.
    // 서버가 접근 애니메이션을 반복 재생하며 시전 몽타주나 라운드 몽타주 중지가 이를 대체합니다.
    void SetRoundApproachAnimation(UAnimSequenceBase* Animation, float PlayRate);

    // Match shared skill presentation to this unit's skeleton without changing its gameplay definition.
    // 게임플레이 정의를 바꾸지 않고 공통 스킬 표현을 이 유닛의 스켈레톤에 맞춥니다.
    UPROPERTY(EditDefaultsOnly, Category = "UnitBase|Round")
    TMap<TObjectPtr<UAnimMontage>, TObjectPtr<UAnimMontage>> RoundMontageOverrides;

    UAnimMontage* ResolveRoundCastMontage(UAnimMontage* Montage) const;

    // Includes blend-out; inactive montages can still contribute to the final pose.
    // 비활성 몽타주도 최종 자세에 영향을 줄 수 있으므로 블렌드 아웃까지 포함합니다.
    bool HasRoundCastMontageInstance() const;

protected:
    friend class UCharacterEquipmentComponent;

    UFUNCTION(NetMulticast, Reliable)
    void MulticastSetRoundCastMontage(UAnimMontage* Montage, bool bImmediateStop);

    UFUNCTION(NetMulticast, Reliable)
    void MulticastSetRoundApproachAnimation(UAnimSequenceBase* Animation, float PlayRate);

    void StopRoundCastMontage(float BlendOutSeconds = 0.1f);
    void StopRoundApproachAnimation(float BlendOutSeconds);
    TWeakObjectPtr<UAnimInstance> RoundMontageAnimInstance;
    int32 RoundMontageInstanceId = INDEX_NONE;
    TWeakObjectPtr<UAnimInstance> RoundApproachAnimInstance;
    int32 RoundApproachInstanceId = INDEX_NONE;

public:
    // Unit identifier
    // 유닛 식별 번호입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "UnitBase")
    int32 UnitIndex = 0;

    // Read the current GAS speed for round initiative and melee approach timing.
    // 라운드 시작 순서와 근접 접근 시간에 사용할 현재 GAS 속도를 읽습니다.
    UFUNCTION(BlueprintPure, Category = "UnitBase|Round")
    float GetCombatSpeed() const;

    // Display name copied from the run party without owning persistent state.
    // 영구 상태를 소유하지 않고 런 파티에서 복사한 표시 이름입니다.
    UPROPERTY(BlueprintReadOnly, Replicated, Category = "UnitBase|Runtime")
    FText RuntimeCharacterName;

    // Team affiliation
    // 유닛의 팀 소속입니다.
    UPROPERTY(ReplicatedUsing = OnRep_Team)
    ETeam Team = ETeam::Player;

    // Changes this unit's team affiliation.
    // 이 유닛의 팀 소속을 변경합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase")
    void SetTeam(ETeam NewTeam);

    // Returns this unit's team affiliation.
    // 이 유닛의 팀 소속을 반환합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase")
    ETeam GetTeam() const { return Team; }

protected:
    // Replication updates presentation without running server combat callbacks.
    // 복제는 서버 전투 콜백을 실행하지 않고 화면만 갱신합니다.
    UFUNCTION()
    void OnRep_Team();

    UFUNCTION()
    void OnRep_CurrentTile(ACombatGridTile* PreviousTile);

    UFUNCTION()
    void OnRep_Death();

    void ApplyDeathPresentation();
    bool bDeathPresentationApplied = false;

    // Keep the pre-ragdoll presentation only for reviving this actor in the standalone debug arena.
    // 독립 디버그 전투에서 같은 액터를 부활시키기 위해 래그돌 이전 표현 상태만 보관합니다.
    FTransform DebugAliveMeshTransform = FTransform::Identity;
    FName DebugAliveMeshCollisionProfile;
    FName DebugAliveCapsuleCollisionProfile;
    FCollisionResponseContainer DebugAliveMeshCollisionResponses;
    FCollisionResponseContainer DebugAliveCapsuleCollisionResponses;
    ECollisionChannel DebugAliveMeshObjectType = ECC_WorldDynamic;
    ECollisionChannel DebugAliveCapsuleObjectType = ECC_Pawn;
    ECollisionEnabled::Type DebugAliveMeshCollisionEnabled = ECollisionEnabled::NoCollision;
    ECollisionEnabled::Type DebugAliveCapsuleCollisionEnabled = ECollisionEnabled::NoCollision;
    bool bHasDebugAlivePresentation = false;

    // Default battle orientation
    // Player uses Yaw 90
    // Enemy uses Yaw -90
    UPROPERTY()
    FRotator DefaultBattleRotation;


public:
    // Whether this unit is currently active in turn
    // 현재 이 유닛의 턴이 활성화되어 있는지 여부입니다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Replicated, Category = "UnitBase|Turn")
    bool bIsActiveTurn = false;

    // Retired individual turn entry point; never activates the unit.
    // 개별 턴 진입점은 제거되어 유닛을 활성화하지 않습니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Turn", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void OnTurnStart();

    // Deactivate unit at turn end
    // 턴 종료 시 유닛을 비활성화합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Turn", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void OnTurnEnd();

    // Flag indicating turn must end after current action
    UPROPERTY(Replicated)
    bool bTurnMustEndAfterCurrentAction = false;

    // Check if turn must end after current action
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Turn")
    bool MustEndTurnAfterCurrentAction() const { return bTurnMustEndAfterCurrentAction; }

    UFUNCTION(BlueprintCallable, Category = "UnitBase|Turn")
    bool IsActiveTurn() const { return bIsActiveTurn; }

public:
    // Mana resources
    // MP is not refilled each round; it carries between battles through the Run.
    // MP는 라운드마다 채워지지 않으며 Run을 통해 전투 사이에 이월됩니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|MP")
    int32 GetCurrentMP() const { return CurrentMP; }

    UFUNCTION(BlueprintCallable, Category = "UnitBase|MP")
    int32 GetMaxMP() const { return MaxMP; }

    UFUNCTION(BlueprintCallable, Category = "UnitBase|MP")
    bool HasEnoughMP(int32 Cost) const;

    UFUNCTION(BlueprintCallable, Category = "UnitBase|MP")
    bool ConsumeMP(int32 Cost);

    // Set the current MP within [0, MaxMP]; used to carry Run MP into combat and restore checkpoints.
    // 현재 MP를 [0, 최대 MP] 범위로 설정하며 Run MP 반영과 체크포인트 복구에 사용합니다.
    bool SetCurrentMP(int32 Value);

    UFUNCTION(BlueprintCallable, Category = "UnitBase|MP")
    void RestoreFullMP();

public:
    // Sub-action resources
    // Reset to MaxSubActionPoint during round planning.
    // 라운드 계획 단계에서 최대 보조 행동력으로 초기화합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|SubActionPoint")
    int32 GetCurrentSubActionPoint() const { return CurrentSubActionPoint; }

    UFUNCTION(BlueprintCallable, Category = "UnitBase|SubActionPoint")
    int32 GetMaxSubActionPoint() const { return MaxSubActionPoint; }

    UFUNCTION(BlueprintCallable, Category = "UnitBase|SubActionPoint")
    bool HasEnoughSubActionPoint(int32 Cost) const;

    UFUNCTION(BlueprintCallable, Category = "UnitBase|SubActionPoint")
    bool ConsumeSubActionPoint(int32 Cost);

    UFUNCTION(BlueprintCallable, Category = "UnitBase|SubActionPoint")
    void ResetSubActionPoint();

public:
    // Check if unit is alive
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Death")
    virtual bool IsUnitAlive() const;

    // Handle unit death
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Death")
    virtual void Die();

    // Restore a dead ally without replacing its actor, skills or equipment; debug worlds only.
    // 액터·스킬·장비를 교체하지 않고 죽은 아군을 복원하며 디버그 월드에서만 허용합니다.
    bool ReviveForDebug(ACombatGridTile* Tile);

    // Replicated death impulse for allied and enemy ragdolls.
    // 아군과 적 래그돌에 적용하는 복제 사망 충격량입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "UnitBase|Death")
    FVector DeathImpulse;

protected:
    // Death flag
    UPROPERTY(ReplicatedUsing = OnRep_Death)
    bool bIsDead = false;

public:
    // Current occupied combat tile
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, ReplicatedUsing = OnRep_CurrentTile, Category = "UnitBase|Grid")
    TObjectPtr<ACombatGridTile> CurrentTile = nullptr;

    UFUNCTION(BlueprintCallable, Category = "UnitBase|Grid")
    void SetCurrentTile(ACombatGridTile* NewTile);

    ACombatGridTile* GetCurrentTile() const { return CurrentTile; }

public:
    // Movement logic
    // Move to target tile
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Movement", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void MoveToTile(ACombatGridTile* TargetTile);

    // Move toward a target unit
    // Currently used for melee attack approach
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Movement", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void MoveToTarget(AUnitBase* TargetUnit);

    // Return to original tile after action
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Movement", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void ReturnToOriginalTile();

    // Snap to tile center with interpolation
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Movement", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void SnapToTile(ACombatGridTile* Tile, const FRotator& TargetRotation);

    // Callback after MoveComponentTo completes
    UFUNCTION(Category = "UnitBase|Movement", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void OnSnapToTileFinished();

    // Callback after returning to original tile completes
    UFUNCTION(Category = "UnitBase|Movement", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void OnReturnToOriginalTileFinished();

    // Check if unit is currently moving or acting
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Movement")
    bool IsBusy() const;

    // Cancels active abilities and movement before encounter cleanup.
    // 인카운터 정리 전에 활성 어빌리티와 이동을 취소합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Action")
    void CancelCurrentAction();

    FOnUnitActionCompleted OnActionCompleted;
    FOnUnitDied OnUnitDied;

    // Entry point for AIController movement completion callback
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Movement", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void HandleMoveCompleted();

    // Entry point for AIController movement failure callback
    virtual void HandleMoveFailed(EUnitActionResult Result = EUnitActionResult::Failed);

public:
    // Retired reflected entry points reject immediate execution.
    // 제거된 즉시 실행 진입점은 에셋 참조 호환을 위해 거절만 수행합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Skill", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void StartSkill(USkillDefinitionDataAsset* SkillData, ACombatGridTile* TargetTile);

    // Execute skill on stored target using GAS Ability
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Skill", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void ExecuteSkillAtTarget();

    // Resolve actual target units affected by the skill
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Skill", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual TArray<AUnitBase*> ResolveSkillTargetUnits();

    // Handle skill completion
    // Default behavior is returning to original tile
    UFUNCTION(Category = "UnitBase|Skill", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void OnSkillFinished();

    // Clear skill context
    UFUNCTION(Category = "UnitBase|Skill", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void ClearSkillContext();


protected:
    // Movement action category
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "UnitBase|Move")
    int32 MoveRange = 1;

public:
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Move")
    int32 GetMoveRange() const { return MoveRange; }

    UFUNCTION(BlueprintCallable, Category = "UnitBase|Move", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void StartMoveAction(ACombatGridTile* TargetTile);

    UFUNCTION(Category = "UnitBase|Move", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void OnMoveActionFinished();

    UFUNCTION(Category = "UnitBase|Move", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void ClearMoveContext();

public:
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Item", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void StartItemAction(AUnitBase* TargetUnit);

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "UnitBase|Item")
    float HealingItemAmount = 40.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "UnitBase|Item")
    int32 HealingItemCount = 1;

    // Authoritative consumable stock is captured at the existing Ready boundary.
    // 권위 소모품 재고는 기존 준비 완료 경계에서 저장합니다.
    UPROPERTY(BlueprintReadOnly, Replicated, Category = "UnitBase|Consumables")
    TArray<FRunConsumableStack> Consumables;

    UFUNCTION(BlueprintPure, Category = "UnitBase|Item", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    bool CanUseHealingItem(AUnitBase* TargetUnit) const;

    UFUNCTION(BlueprintCallable, Category = "UnitBase|Skill")
    bool AcquireAndEquipSkill(USkillDefinitionDataAsset* Skill);

    UFUNCTION(BlueprintCallable, Category = "UnitBase|Skill")
    USkillDefinitionDataAsset* AcquireSkillFromPool(class USkillPoolDataAsset* Pool);

    UFUNCTION(BlueprintCallable, Category = "UnitBase|Item", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void ExecuteItemAtTarget();

    UFUNCTION(Category = "UnitBase|Item", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void OnItemFinished();

    UFUNCTION(Category = "UnitBase|Item", meta = (DeprecatedFunction, DeprecationMessage = "Use round planning; this entry point only preserves legacy asset compatibility."))
    virtual void ClearItemContext();

protected:
    // GAS core component
    // Handles Ability, Effect, and Attribute processing
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UnitBase|GAS")
    TObjectPtr<UAbilitySystemComponent> AbilitySystem = nullptr;

    // Attribute set
    UPROPERTY()
    TObjectPtr<UAS_Unit> AttributeSet = nullptr;

    // Default attack Ability class
    UPROPERTY(EditDefaultsOnly, Replicated, Category = "UnitBase|GAS|Ability")
    TSubclassOf<UGameplayAbility> DefaultAttackAbilityClass;

    // Additional skill slots for AI and combat logic
    // Assumes up to 4 skills equipped in addition to default attack
    UPROPERTY(EditDefaultsOnly, Replicated, Category = "UnitBase|GAS|Ability")
    TArray<TSubclassOf<UGameplayAbility>> EquippedSkillAbilityClasses;

    // Skill definition data currently equipped by this unit
    UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing = OnRep_EquippedSkills, Category = "UnitBase|Skill", meta = (AllowPrivateAccess = "true"))
    TArray<TObjectPtr<USkillDefinitionDataAsset>> EquippedSkillDataAssets;

    UFUNCTION()
    void OnRep_EquippedSkills();

    // Authored weapon skills identify the geometry whose visibility follows the saved loadout.
    // 작성된 무기 스킬로 저장 장착에 따라 표시할 무기 지오메트리를 지정합니다.
    UPROPERTY(EditDefaultsOnly, Category = "UnitBase|Skill")
    TArray<TSoftObjectPtr<USkillDefinitionDataAsset>> WeaponPresentationSkills;

    // Rebuild skill-dependent visuals after authoritative setup or replicated loadout changes.
    // 권위 설정 또는 복제된 장착 변경 후 스킬에 종속된 외형을 갱신합니다.
    virtual void RefreshSkillPresentation();

public:
    // Get skill abilities available for AI evaluation
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Skill")
    virtual TArray<TSubclassOf<UGameplayAbility>> GetAvailableSkillAbilityClasses() const;

    // Find SkillData matching a given AbilityClass
    USkillDefinitionDataAsset* FindSkillDataByAbilityClass(TSubclassOf<UGameplayAbility> AbilityClass) const;

    const TArray<TObjectPtr<USkillDefinitionDataAsset>>& GetEquippedSkillDataAssets() const { return EquippedSkillDataAssets; }

    UFUNCTION(BlueprintCallable, Category = "UnitBase|Skill")
    TSubclassOf<UGameplayAbility> GetDefaultAttackAbilityClass() const { return DefaultAttackAbilityClass; }

    float GetInitialMaxHP() const { return InitMaxHP; }
    // Configure runtime movement data before this unit enters an active turn.
    // 유닛이 활성 턴에 들어가기 전에 런타임 이동 데이터를 설정합니다.
    bool ConfigureMoveRange(int32 InMoveRange);
    // Apply resolved profession data before the spawned unit enters combat.
    // 스폰 유닛이 전투에 들어가기 전에 해석된 직업 데이터를 적용합니다.
    bool ConfigureProfession(float MaxHP, int32 InMaxMP, int32 SubAP, const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills, float Speed = 10.0f, float Strength = 0.0f, float Intelligence = 0.0f);

    // Flat direct-damage bonus from the primary stat that matches the skill's attack category tag.
    // 스킬의 공격 분류 태그에 맞는 기본 능력치만큼 직접 피해에 더할 값입니다.
    float GetAttackStatBonus(const FGameplayTagContainer& SkillTags) const;
private:
    friend class ACombatRoundCoordinator;
    // The coordinator validates debug access and the complete catalog before replacing this loadout.
    // 조정자가 디버그 권한과 전체 목록을 검증한 후 이 장착을 교체합니다.
    void SetDebugEquippedSkills(const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills);
protected:
    // Initial attributes
    UPROPERTY(EditDefaultsOnly, Category = "UnitBase|GAS|Attribute")
    float InitMaxHP = 100.f;

    // Maximum MP; party members use Intelligence x10 and monsters use their stat table.
    // 최대 MP이며 파티원은 지능 × 10, 몬스터는 능력치 표 값을 사용합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Replicated, Category = "UnitBase|MP")
    int32 MaxMP = 0;

    // Remaining MP carried across rounds of this battle.
    // 이번 전투의 라운드를 넘어 유지되는 남은 MP입니다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Replicated, Category = "UnitBase|MP")
    int32 CurrentMP = 0;

    // Max Sub Action Points per unit
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Replicated, Category = "UnitBase|SubActionPoint")
    int32 MaxSubActionPoint = 1;

    // Remaining sub action points for the current round.
    // 현재 라운드의 남은 보조 행동력입니다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Replicated, Category = "UnitBase|SubActionPoint")
    int32 CurrentSubActionPoint = 0;

};
