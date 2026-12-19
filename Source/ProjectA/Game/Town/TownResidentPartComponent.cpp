#include "Game/Town/TownResidentPartComponent.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "GroomComponent.h"
#include "Unit/CharacterAppearanceComponent.h"

void UTownResidentPartComponent::OnRegister()
{
    Super::OnRegister();
    auto* Body = Cast<USkeletalMeshComponent>(GetAttachParent());
    if (!Body || !GetSkeletalMeshAsset())
    {
        UE_LOG(LogTemp, Warning, TEXT("마을 주민의 몸체 또는 외형 부위 누락 %s"), *GetPathName());
        return;
    }
    if (!HeadFit.Equals(FTransform::Identity)) UCharacterAppearanceComponent::ApplyHeadFit(*this, HeadFit);
    SetLeaderPoseComponent(Body, true, false);
}

void UTownResidentPartComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!Palette) return;
    if (const FCharacterStyleColor* Skin = Palette->FindSkinTone(SkinToneId)) Skin->ApplyTo(*this);
    SetScalarParameterValueOnMaterials(TEXT("ShowBakedGroomTextures"), 1.f);
    if (const FCharacterStyleColor* Hair = Palette->FindHairColor(HairColorId))
    {
        for (USceneComponent* Child : GetAttachChildren())
        {
            if (auto* Groom = Cast<UGroomComponent>(Child)) Hair->ApplyTo(*Groom);
        }
    }
}
