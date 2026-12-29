#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "MonsterReviewGameMode.generated.h"

class ACombatRoundProjectile;
class ACombatSkillEffectActor;
class AEnemyUnit;
class AUnitBase;
class UAnimSequenceBase;
class UFont;

// Each review world owns its clips and camera settings independently of combat skills.
// 검수 월드별로 동작과 카메라 설정을 전투 스킬과 분리해 보관합니다.
struct FMonsterReviewMotion
{
    FString Label;
    TSoftObjectPtr<UAnimSequenceBase> Animation;
    float CameraDistance = 0.f;
    float Height = 0.f;
    float Yaw = 0.f;
};

// One monster placed in the review level and the attack it is currently repeating.
// 검수 레벨에 배치한 몬스터 하나와 현재 반복 중인 공격입니다.
USTRUCT()
struct FMonsterReviewEntry
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<AEnemyUnit> Unit;
    UPROPERTY()
    TArray<FCombatRoundSkill> Skills;
    // Slots from this index on are shown here only; battles never use them.
    // 이 번호부터의 칸은 검수 레벨에서만 보여 주며 전투에서는 쓰지 않습니다.
    int32 BattleSkillCount = 0;

    TArray<FMonsterReviewMotion> Motions;
    int32 MotionIndex = INDEX_NONE;
    bool bMotionFailed = false;
    const FMonsterReviewMotion* ActiveMotion() const { return Motions.IsValidIndex(MotionIndex) ? &Motions[MotionIndex] : nullptr; }
    FName MonsterId;
    FString Name;
    FString Issue;
    FVector Center = FVector::ZeroVector;
    float Radius = 100.f;
    float TopZ = 0.f;
    float TimeScale = 1.f;
    int32 SkillIndex = 0;
    int32 CastCount = 0;
    double StartedAt = 0.0;
    double NextCastAt = 0.0;
    float CastSeconds = 0.f;
    bool bCasting = false;
    bool bReleased = false;
    bool bDevelopment = false;
    // Releases and target hits counted while this monster is selected.
    // 이 몬스터를 선택한 동안의 이펙트 발동 횟수와 표적 적중 횟수입니다.
    int32 EffectCasts = 0;
    int32 EffectHits = 0;

    bool UsesEffects() const { return Skills.ContainsByPredicate([](const FCombatRoundSkill& Skill) { return UsesEffects(Skill); }); }
    static bool UsesEffects(const FCombatRoundSkill& Skill) { return Skill.bUseEffectCollision || Skill.Kind == ECombatRoundSkillKind::Projectile; }
    static bool TargetsSelf(const FCombatRoundSkill& Skill) { return Skill.TargetRule == ESkillTargetRule::AllyUnit; }
    // Distance from the monster to the target dummy, inside the reach of every monster skill.
    // 몬스터와 표적 사이 거리이며 모든 몬스터 스킬이 닿는 범위 안입니다.
    float TargetDistance() const { return FMath::Clamp(Radius + 200.f, 450.f, 600.f); }
};

// Repeat every placed monster's real attack montages without a Run, a grid or damage.
// The selected monster also releases its projectiles and effects at the target placed in the level.
// 런·전투 격자·피해 처리 없이 배치된 몬스터의 실제 공격 몽타주를 반복합니다.
// 선택한 몬스터는 레벨에 놓인 표적을 향해 투사체와 이펙트도 발동합니다.
UCLASS()
class PROJECTA_API AMonsterReviewGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    AMonsterReviewGameMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    const TArray<FMonsterReviewEntry>& GetEntries() const { return Entries; }
    const TArray<FString>& GetNotices() const { return Notices; }
    int32 GetSkillFilter() const { return SkillFilter; }

    // INDEX_NONE alternates every skill; otherwise only that slot repeats when the monster owns it.
    // INDEX_NONE은 모든 스킬을 번갈아 쓰며, 그 외에는 몬스터가 가진 경우 해당 칸만 반복합니다.
    void SetSkillFilter(int32 Slot);
    void PreviewMotion(int32 Index);
    void ToggleMotionCycle();
    bool IsCyclingMotions() const { return bCycleMotions; }

    // Select the monster that shows its effects; the others are hidden unless bOthersVisible is set.
    // 이펙트를 보여 줄 몬스터를 고르며 bOthersVisible이 아니면 나머지는 숨깁니다.
    void SetFocus(int32 Index);
    void SetOthersVisible(bool bVisible);
    bool AreOthersVisible() const { return bOthersVisible; }
    bool HasPendingEffects() const { return !Projectiles.IsEmpty() || !Effects.IsEmpty(); }

    // Imported mesh bounds can be many times larger than the creature, so measure the skinned bones in the idle pose.
    // 임포트한 메시 경계는 실제보다 훨씬 클 수 있어 대기 자세에서 스킨이 연결된 본의 위치로 크기를 잽니다.
    UFUNCTION(BlueprintCallable, Category = "ProjectA|Monster Review")
    static FBox MeasureUnit(AEnemyUnit* Unit);

private:
    void CollectEntries();
    void StartCast(FMonsterReviewEntry& Entry);
    void AdvanceCast(FMonsterReviewEntry& Entry);
    void PlaceTargets(const FMonsterReviewEntry& Entry);
    void ReleaseEffects(FMonsterReviewEntry& Entry);
    void RegisterProjectile(ACombatRoundProjectile* Projectile, int32 Index);
    void AdvanceEffects(float DeltaSeconds);
    void ClearEffects();
    void RefreshVisibility();
    bool IsFocused(const FMonsterReviewEntry& Entry) const { return Entries.IsValidIndex(FocusIndex) && &Entries[FocusIndex] == &Entry; }

    UPROPERTY()
    TArray<FMonsterReviewEntry> Entries;
    // The second target stands beside the first only for chain skills.
    // 두 번째 표적은 연쇄 스킬에서만 첫 표적 옆에 섭니다.
    UPROPERTY()
    TArray<TObjectPtr<AUnitBase>> Targets;
    UPROPERTY()
    TArray<TObjectPtr<ACombatRoundProjectile>> Projectiles;
    UPROPERTY()
    TArray<TObjectPtr<ACombatSkillEffectActor>> Effects;
    // Resolved effects stay here until their visuals end.
    // 판정이 끝난 이펙트도 연출이 끝날 때까지 남습니다.
    TArray<TWeakObjectPtr<AActor>> EffectActors;
    UPROPERTY()
    TArray<TObjectPtr<UObject>> PreparedAssets;
    TArray<FString> Notices;
    int32 SkillFilter = INDEX_NONE;
    int32 FocusIndex = INDEX_NONE;
    bool bOthersVisible = false;
    bool bCycleMotions = false;
};

// Fly freely, or lock the camera on one monster at a time.
// 자유롭게 날아다니거나 몬스터를 하나씩 고정 화면으로 봅니다.
UCLASS()
class PROJECTA_API AMonsterReviewController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;
    virtual void OnPossess(APawn* InPawn) override;
    virtual void SetupInputComponent() override;

    void FocusEntry(int32 Index);
    void PlaceCamera();
    int32 GetFocusedIndex() const { return FocusedIndex; }
    float GetPlaybackSpeed() const { return PlaybackSpeed; }
    bool IsHelpVisible() const { return bHelpVisible; }
    bool IsCameraFixed() const { return bFixedCamera && FocusedIndex != INDEX_NONE; }

private:
    void Step(int32 Offset);
    void StepMotion(int32 Offset, bool bPage = false);
    // Pick a skill slot; while a motion preview is open the keys from 3 pick a motion row instead.
    // 스킬 칸을 고르며 동작 미리보기 중에는 3번부터 동작 행을 고릅니다.
    void SelectNumber(int32 Number);
    void SelectMotion(int32 Row);
    void FocusUnderCrosshair();
    void ChangeSpeed(int32 Direction);
    void OnWheel(bool bUp);
    void SetCameraFixed(bool bFixed);
    void ToggleOthers();
    void SetSkillFilter(int32 Slot);

    int32 FocusedIndex = INDEX_NONE;
    float PlaybackSpeed = 1.f;
    float Zoom = 1.f;
    bool bFixedCamera = true;
    bool bHelpVisible = true;
};

// Draw monster and skill names over the units and the details of the selected one.
// 몬스터 위에 이름과 스킬명을, 화면 아래에 선택한 몬스터의 상세 정보를 표시합니다.
UCLASS()
class PROJECTA_API AMonsterReviewHUD : public AHUD
{
    GENERATED_BODY()

public:
    AMonsterReviewHUD();
    virtual void DrawHUD() override;

private:
    struct FLine
    {
        FString Text;
        FLinearColor Color;
        int32 Size = 14;
    };

    // Skips the label and returns false when it would cover one of the occupied boxes.
    // 이미 차지한 영역을 가리는 이름표는 그리지 않고 false를 반환합니다.
    bool DrawLabel(const TArray<FLine>& Lines, FVector2D Anchor, bool bCentered, TArray<FBox2D>& Occupied);

    UPROPERTY()
    TObjectPtr<UFont> LabelFont;
};
