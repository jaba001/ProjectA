#include "UI/MainMenu/EncyclopediaWidget.h"
#include "Combat/Audio/CombatAudio.h"

#include "Combat/Round/CombatSkillPresentation.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/Viewport.h"
#include "DataAsset/CombatMeleeVfxCatalog.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "ProjectA.h"
#include "TimerManager.h"

struct FEncyclopediaPlayback
{
    FCombatRoundSkill Skill;
    TSharedPtr<FStreamableHandle> Load;
    TWeakObjectPtr<AStaticMeshActor> Anchor;
    TWeakObjectPtr<UStaticMeshComponent> Projectile;
    CombatSkillPresentation::FEndpointParameters Endpoints;
    FVector Start = FVector::ZeroVector;
    FVector Travel = FVector::ZeroVector;
    double StartedAt = 0.0;
    float Duration = 0.f;
    bool bImpacted = false;
};

void UEncyclopediaWidget::RefreshPreview()
{
    StopPreview();
    if (!IsActivated() || !Entries.IsValidIndex(SelectedIndex)
        || !Entries[SelectedIndex].bHasVisual) return;
    const USkillDefinitionDataAsset* Definition = Cast<USkillDefinitionDataAsset>(Entries[SelectedIndex].SkillAsset.ResolveObject());
    Playback = MakeShared<FEncyclopediaPlayback>();
    FCombatRoundSkill& Skill = Playback->Skill;
    FText Error;
    if (!Definition || !Definition->ResolveRoundSkill(Skill, Error))
    {
        FailPreview();
        return;
    }
    // Stream only the selected art. The viewport never activates abilities or applies gameplay effects.
    // 선택한 연출만 읽고 미리보기 월드에서는 어빌리티를 실행하거나 게임플레이 효과를 적용하지 않습니다.
    Skill.Vfx = GetDefault<UCombatMeleeVfxCatalog>()->Resolve(Skill, Skill.CastMontage);
    CombatAudio::MuteOriginal(Skill);
    TArray<FSoftObjectPath> Paths;
    CombatSkillPresentation::CollectAssetPaths(Skill, Paths);
    Playback->Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateUObject(this, &UEncyclopediaWidget::StartPreview));
    if (!Playback->Load) FailPreview();
}

void UEncyclopediaWidget::StartPreview()
{
    if (!Playback || !IsActivated()) return;
    UWorld* World = Preview->GetViewportWorld();
    const FCombatRoundSkill& Skill = Playback->Skill;
    TArray<TObjectPtr<UObject>> Prepared;
    FText Error;
    if (!World || World == GetWorld()
        || !CombatSkillPresentation::Prepare(World, {Skill}, Prepared, Error))
    {
        FailPreview();
        return;
    }
    AStaticMeshActor* Anchor = Cast<AStaticMeshActor>(Preview->Spawn(AStaticMeshActor::StaticClass()));
    if (!Anchor)
    {
        FailPreview();
        return;
    }
    Playback->Anchor = Anchor;
    Anchor->SetActorEnableCollision(false);
    Anchor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    const bool bProjectile = Skill.Kind == ECombatRoundSkillKind::Projectile;
    const bool bLink = !Skill.Vfx.EndPositionParameter.IsNone();
    const FVector Span = FVector::ForwardVector * PreviewDistance;
    CombatSkillPresentation::FEndpointParameters& Ends = Playback->Endpoints;
    Ends.SourceWorldPosition = PreviewAim - (bProjectile || bLink ? Span * 0.5 : FVector::ZeroVector);
    Ends.TargetWorldPosition = bProjectile || bLink ? Ends.SourceWorldPosition + Span : PreviewAim;
    const FVector Origin = Skill.Kind == ECombatRoundSkillKind::GroundAttack ? Ends.TargetWorldPosition : Ends.SourceWorldPosition;
    Playback->Start = Skill.bUseEffectCollision ? Origin + Skill.EffectOffset : Origin;
    Playback->Travel = bProjectile ? Span : Skill.bUseEffectCollision ? Skill.EffectTravel : FVector::ZeroVector;
    Playback->Duration = bProjectile ? FMath::Clamp(PreviewDistance / FMath::Max(1.f, Skill.ProjectileSpeed), 0.9f, 1.25f) : FMath::Max(0.1f, Skill.EffectDuration);
    Preview->SetShowFlag(TEXT("Lighting"), Skill.ProjectileMesh.IsNull());
    if (UStaticMesh* Mesh = Skill.ProjectileMesh.Get())
    {
        UStaticMeshComponent* Arrow = NewObject<UStaticMeshComponent>(Anchor);
        Arrow->SetupAttachment(Anchor->GetRootComponent());
        Arrow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Arrow->SetStaticMesh(Mesh);
        // Keep narrow projectiles legible in the small viewport without changing their combat scale.
        // 작은 미리보기에서 가는 투사체를 알아보도록 전투 배율은 유지하고 표시 크기만 조절합니다.
        FTransform Display = Skill.ProjectileMeshTransform;
        const double Length = 2.0 * Mesh->GetBounds().TransformBy(Display).BoxExtent.X;
        Display.MultiplyScale3D(FVector(FMath::Clamp(PreviewDistance * 0.28 / FMath::Max(Length, 1.0), 1.0, 4.0)));
        Arrow->SetRelativeTransform(Display);
        Arrow->RegisterComponent();
        Playback->Projectile = Arrow;
    }
    const double DistanceScale = bProjectile || bLink ? 1.0 : FMath::Clamp(Skill.EffectHalfExtent.GetMax() / 135.0, 1.25, 2.8);
    Preview->SetViewLocation(PreviewAim + (PreviewCamera - PreviewAim) * DistanceScale);
    Preview->SetViewRotation((PreviewAim - PreviewCamera).Rotation());
    Preview->SetShowFlag(TEXT("Bloom"), true);
    Preview->SetShowFlag(TEXT("PostProcessing"), true);
    PreviewBox->SetVisibility(ESlateVisibility::HitTestInvisible);
    StartPreviewCycle();
    GetWorld()->GetTimerManager().SetTimer(PreviewTimer, this, &UEncyclopediaWidget::UpdatePreview, 1.f / 60.f, true);
}

void UEncyclopediaWidget::StartPreviewCycle()
{
    // Reuse the loaded assets and projectile while replacing the previous cast and impact.
    // 불러온 에셋과 투사체는 유지하고 이전 발동·피격 이펙트만 교체합니다.
    AStaticMeshActor* Anchor = Playback->Anchor.Get();
    const FCombatRoundSkill& Skill = Playback->Skill;
    CombatSkillPresentation::Destroy(ImpactEffects);
    Playback->StartedAt = Anchor->GetWorld()->GetTimeSeconds();
    Playback->bImpacted = false;
    Anchor->SetActorLocation(Playback->Start);
    if (UStaticMeshComponent* Arrow = Playback->Projectile.Get()) Arrow->SetVisibility(true);
    CombatSkillPresentation::FAudioState Silent;
    const CombatSkillPresentation::FProjectileParameters Flight{Playback->Travel / Playback->Duration, Playback->Duration};
    const bool bProjectile = Skill.Kind == ECombatRoundSkillKind::Projectile;
    CombatSkillPresentation::Attach(Anchor, Skill.Vfx, ReleaseEffects, Silent, Playback->Endpoints, false, bProjectile ? &Flight : nullptr);
}

void UEncyclopediaWidget::UpdatePreview()
{
    if (!Playback || !Playback->Anchor.IsValid())
    {
        FailPreview();
        return;
    }
    AStaticMeshActor* Anchor = Playback->Anchor.Get();
    const FCombatRoundSkill& Skill = Playback->Skill;
    const float Time = Anchor->GetWorld()->GetTimeSeconds() - Playback->StartedAt;
    const float Progress = FMath::Clamp(Time / Playback->Duration, 0.f, 1.f);
    if (!Playback->Travel.IsNearlyZero()) Anchor->SetActorLocation(Playback->Start + Playback->Travel * Progress);
    const bool bProjectile = Skill.Kind == ECombatRoundSkillKind::Projectile;
    if (!Playback->bImpacted && Time >= (bProjectile ? Playback->Duration : Skill.EffectHitDelaySeconds))
    {
        Playback->bImpacted = true;
        if (bProjectile)
        {
            CombatSkillPresentation::Destroy(ReleaseEffects);
            if (UStaticMeshComponent* Arrow = Playback->Projectile.Get()) Arrow->SetVisibility(false);
        }
        const FVector Target = Playback->Endpoints.TargetWorldPosition;
        FCombatSkillVfx Hit = Skill.ImpactVfx;
        Hit.RelativeTransform.AddToTranslation(Target - Anchor->GetActorLocation());
        CombatSkillPresentation::FAudioState Silent;
        CombatSkillPresentation::Attach(Anchor, Hit, ImpactEffects, Silent, {Target, Target});
    }
    if (Time >= FMath::Max(3.2f, Skill.EffectHitDelaySeconds + 2.f)) StartPreviewCycle();
}

void UEncyclopediaWidget::FailPreview()
{
    StopPreview();
    UE_LOG(LogProjectA, Warning, TEXT("스킬 이펙트 미리보기를 준비할 수 없습니다."));
    PlayLabel->SetText(FText::FromString(TEXT("재생 실패 · 재시도")));
    Play->SetVisibility(ESlateVisibility::Visible);
}

void UEncyclopediaWidget::StopPreview()
{
    if (Playback)
    {
        if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PreviewTimer);
        if (Playback->Load) Playback->Load->CancelHandle();
        CombatSkillPresentation::Destroy(ReleaseEffects);
        CombatSkillPresentation::Destroy(ImpactEffects);
        if (AStaticMeshActor* Anchor = Playback->Anchor.Get()) Anchor->Destroy();
        Playback.Reset();
    }
    PreviewBox->SetVisibility(ESlateVisibility::Collapsed);
    Play->SetVisibility(ESlateVisibility::Collapsed);
}
