#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystemComponent.h"
#include "GAS/Attribute/AS_Unit.h"
#include "Types/UnitActionTypes.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunSkillPriority.h"
#include "GameplayTagContainer.h"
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
class UTownConstraintVisualComponent;
struct FCombatSkillFootprint;

// Team affiliation used by combat units.
// 전투 유닛의 소속 팀을 나타냅니다.
UENUM(BlueprintType)
enum class ETeam : uint8
{
    Player,
    Enemy
};

// Temporary body a town class takes on during combat.
// 마을 전직이 전투 중에 잠시 취하는 형태입니다.
UENUM()
enum class ETownForm : uint8
{
    None,
    Cocoon,
    Beast
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnUnitDied, AUnitBase*);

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

    // Network replication
    // 네트워크 복제 속성을 등록합니다.
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // Update locomotion inputs without enabling a second movement simulation.
    // 별도 이동 시뮬레이션을 활성화하지 않고 보행 입력을 갱신합니다.
    void SetRoundMovementVelocity(const FVector& InVelocity);

    // The server starts cosmetic round montages; null stops only the previous round montage.
    // WindupSeconds is the real windup of this cast and TimeScale its skill time scale: the whole montage plays in length × TimeScale.
    // 서버가 라운드 표현용 몽타주를 시작하며 null은 이전 라운드 몽타주만 중지합니다.
    // WindupSeconds는 이번 시전의 실제 선딜, TimeScale은 스킬 시간 배율이며 몽타주 전체를 길이 × TimeScale 동안 재생합니다.
    void SetRoundCastMontage(UAnimMontage* Montage, bool bImmediateStop = false, float WindupSeconds = -1.f, float TimeScale = 1.f);

    // Only montages with this section opt into aligning the release pose with the server windup.
    // 이 섹션이 있는 몽타주만 발동 자세를 서버 선딜에 맞춥니다.
    static const FName SpellReleaseSection;
    void BeginRoundSpellRecovery(float ElapsedSeconds);

    // The server loops an approach animation until the cast montage or any round montage stop replaces it.
    // 서버가 접근 애니메이션을 반복 재생하며 시전 몽타주나 라운드 몽타주 중지가 이를 대체합니다.
    void SetRoundApproachAnimation(UAnimSequenceBase* Animation, float PlayRate);

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastCombatSound(FName Cue, float Pitch, bool bHurt, bool bKill);

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastSkillFootprint(const FCombatSkillFootprint& Footprint, FVector Origin, float Yaw = 0.f, float Lifetime = 0.25f);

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
    void MulticastSetRoundCastMontage(UAnimMontage* Montage, bool bImmediateStop, float WindupSeconds, float TimeScale);

    UFUNCTION(NetMulticast, Reliable)
    void MulticastBeginRoundSpellRecovery(float ElapsedSeconds);

    UFUNCTION(NetMulticast, Reliable)
    void MulticastSetRoundApproachAnimation(UAnimSequenceBase* Animation, float PlayRate);

    void StopRoundCastMontage(float BlendOutSeconds = 0.1f);
    void StopRoundApproachAnimation(float BlendOutSeconds);
    TWeakObjectPtr<UAnimInstance> RoundMontageAnimInstance;
    int32 RoundMontageInstanceId = INDEX_NONE;
    float RoundSpellReleaseTime = 0.f;
    float RoundMontageTimeScale = 1.f;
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

    // Poison this unit starts the combat with; only the server reads it.
    // 전투를 시작할 때 자신에게 걸리는 중독이며 서버만 읽습니다.
    int32 OpeningPoison = 0;

    // Armor this unit has without equipment, used by quest monsters; only the server reads it.
    // 장비 없이 가진 방어도이며 퀘스트 몬스터가 쓰고 서버만 읽습니다.
    float NaturalArmor = 0.f;

    const FRunSkillPriority& GetSkillPriority() const { return SkillPriority; }
    void SetSkillPriority(const FRunSkillPriority& Priority) { SkillPriority = Priority; }

    // Server-local formation slots keep party identities out of combat targeting and separate repeated opponents.
    // 서버에서 편성 슬롯으로 대상을 찾아 전투에 파티 고유 ID를 노출하지 않고 복제 조를 구분합니다.
    void SetTacticSlots(int32 Slot, int32 AllySlot)
    {
        TacticSlot = Slot;
        TacticAllySlot = AllySlot;
    }
    int32 GetTacticSlot() const { return TacticSlot; }
    int32 GetTacticAllySlot() const { return TacticAllySlot; }

    // Apply town effects and their body size on the server; the combat coordinator reads the tags for its rules.
    // 서버에서 마을 효과와 몸 크기를 적용하며 전투 조정자가 태그로 전투 규칙을 읽습니다.
    void SetTownEffects(const FGameplayTagContainer& Effects, int32 Bond = 0);
    void SetShadowBody(bool bEnabled);
    bool IsShadowBody() const { return bShadowBody; }
    const FGameplayTagContainer& GetTownEffects() const { return TownEffects; }
    // Two living units of one team with the same nonzero number are tied together.
    // 같은 편에서 0이 아닌 번호가 같은 두 유닛은 서로 이어져 있습니다.
    int32 GetTownBond() const { return TownBond; }

    // The combat coordinator switches forms and stealth on the server; every client changes only the meshes.
    // 전투 조정자가 서버에서 형태와 은신을 바꾸고 각 클라이언트는 메시만 교체합니다.
    void SetTownForm(ETownForm Form, bool bStealth);
    ETownForm GetTownForm() const { return TownForm; }
    bool IsTownStealthed() const { return bTownStealth; }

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

    UPROPERTY(Transient)
    FRunSkillPriority SkillPriority;

    int32 TacticSlot = INDEX_NONE;
    int32 TacticAllySlot = INDEX_NONE;

    UPROPERTY(ReplicatedUsing = OnRep_TownEffects)
    FGameplayTagContainer TownEffects;

    UPROPERTY(ReplicatedUsing = OnRep_TownEffects)
    int32 TownBond = 0;

    UPROPERTY(Transient)
    TObjectPtr<UTownConstraintVisualComponent> ConstraintVisual;

    UFUNCTION()
    void OnRep_TownEffects();

    UPROPERTY(ReplicatedUsing = OnRep_TownForm)
    bool bShadowBody = false;

    UPROPERTY(ReplicatedUsing = OnRep_TownForm)
    ETownForm TownForm = ETownForm::None;

    UPROPERTY(ReplicatedUsing = OnRep_TownForm)
    bool bTownStealth = false;

    UFUNCTION()
    void OnRep_TownForm();

    UFUNCTION()
    void OnRep_CurrentTile(ACombatGridTile* PreviousTile);

    UFUNCTION()
    void OnRep_Death();

    void ApplyDeathPresentation();
    void StopDeathRagdoll();
    FTimerHandle DeathRagdollTimer;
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
    bool bDebugAliveMeshTickEnabled = false;
    bool bDebugAliveAnimsPaused = false;
    bool bHasDebugAlivePresentation = false;

    // Spawn rotation captured in BeginPlay and restored when a debug ally is revived.
    // BeginPlay에서 기록한 스폰 회전값이며 디버그 아군 부활 시 복원합니다.
    UPROPERTY()
    FRotator DefaultBattleRotation;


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
    // Check if unit is alive
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Death")
    virtual bool IsUnitAlive() const;

    // The killer sets the direction. Death without a damage event uses the base launch speed.
    // 처치자는 발사 방향을 정하며 피해 정보가 없는 사망은 기본 발사 속도를 사용합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Death")
    virtual void Die(AActor* Killer = nullptr, float KillingDamage = 0.f);

    // Restore a dead ally without replacing its actor, skills or equipment; debug worlds only.
    // 액터·스킬·장비를 교체하지 않고 죽은 아군을 복원하며 디버그 월드에서만 허용합니다.
    bool ReviveForDebug(ACombatGridTile* Tile);

    // Replicated ragdoll launch velocity (cm/s) added to every body; generated on death when zero.
    // 모든 바디에 더하는 복제 래그돌 발사 속도(cm/s)이며 0이면 사망 시 생성합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "UnitBase|Death")
    FVector DeathImpulse;

    // Horizontal launch speed (cm/s) for a killing hit worth half of the victim's maximum HP.
    // 마지막 피해가 사망 유닛 최대 체력의 절반일 때의 수평 발사 속도(cm/s)입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UnitBase|Death", meta = (ClampMin = "0"))
    float DeathLaunchHorizontalSpeed = 350.f;

    // Upward launch speed (cm/s).
    // 위쪽 발사 속도(cm/s)입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UnitBase|Death", meta = (ClampMin = "0"))
    float DeathLaunchUpSpeed = 250.f;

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
    // Check if unit is currently moving or acting
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Movement")
    bool IsBusy() const;

    // Cancels active abilities and movement before encounter cleanup.
    // 인카운터 정리 전에 활성 어빌리티와 이동을 취소합니다.
    UFUNCTION(BlueprintCallable, Category = "UnitBase|Action")
    void CancelCurrentAction();

    FOnUnitDied OnUnitDied;

    // Retired healing-item stock; kept server-side only so combat checkpoints round-trip unchanged.
    // 폐기된 회복 아이템 재고이며 전투 체크포인트 왕복 보존을 위해서만 서버에 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UnitBase|Item")
    float HealingItemAmount = 40.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UnitBase|Item")
    int32 HealingItemCount = 1;

    // Authoritative consumable stock is captured at the existing Ready boundary.
    // 권위 소모품 재고는 기존 준비 완료 경계에서 저장합니다.
    UPROPERTY(BlueprintReadOnly, Replicated, Category = "UnitBase|Consumables")
    TArray<FRunConsumableStack> Consumables;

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
    const TArray<TObjectPtr<USkillDefinitionDataAsset>>& GetEquippedSkillDataAssets() const { return EquippedSkillDataAssets; }

    UFUNCTION(BlueprintCallable, Category = "UnitBase|Skill")
    TSubclassOf<UGameplayAbility> GetDefaultAttackAbilityClass() const { return DefaultAttackAbilityClass; }

    float GetInitialMaxHP() const { return InitMaxHP; }
    // Apply resolved profession data before the spawned unit enters combat.
    // 스폰 유닛이 전투에 들어가기 전에 해석된 직업 데이터를 적용합니다.
    bool ConfigureProfession(float MaxHP, int32 InMaxMP, const TArray<TObjectPtr<USkillDefinitionDataAsset>>& Skills, float Speed = 10.0f, float Strength = 0.0f, float Intelligence = 0.0f);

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

    // Current MP; carried between battles through the Run.
    // 현재 MP이며 Run을 통해 전투 사이에 이월됩니다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Replicated, Category = "UnitBase|MP")
    int32 CurrentMP = 0;
};
