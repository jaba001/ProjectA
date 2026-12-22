#include "WarriorAssetLibrary.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AnimationGraphSchema.h"
#include "AnimGraphNode_ControlRig.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_LinkedInputPose.h"
#include "AnimGraphNode_Slot.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Combat/Library/CombatWeaponTraceLibrary.h"
#include "ControlRigAssetReference.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EditorAnimUtils.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Interfaces/ISlateNullRendererModule.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "SkeletalMeshAttributes.h"
#include "SkinnedAssetCompiler.h"
#include "GameFramework/Actor.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ObjectTools.h"
#include "RetargetEditor/IKRetargetBatchOperation.h"
#include "Retargeter/IKRetargeter.h"
#include "UObject/CoreRedirects.h"
#include "UObject/ObjectRedirector.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"
#include "Unit/UnitBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogWarriorAssetLibrary, Log, All);

namespace
{
    bool IsProjectCopy(const UObject* Object)
    {
        return IsValid(Object) && Object->GetOutermost()->GetName().StartsWith(TEXT("/Game/User_JeHoon/"));
    }

    bool Fail(const TCHAR* Reason)
    {
        UE_LOG(LogWarriorAssetLibrary, Error, TEXT("%s"), Reason);
        return false;
    }

    struct FWarriorTimedAttackMontagePlan
    {
        float DrawPlayRate = 1.f;
        float ReleaseEndTime = 0.f;
        float Length = 0.f;
        FFrameRate FrameRate;
    };

    bool BuildTimedAttackMontagePlan(const UAnimMontage* Montage, const UAnimSequence* Draw, const UAnimSequence* Release, float DrawStartTime, float DrawEndTime, float ReleaseStartTime, float ReleaseEndTime, float DrawDuration, FWarriorTimedAttackMontagePlan& OutPlan)
    {
        if (!IsProjectCopy(Montage) || !IsValid(Draw) || !IsValid(Release) || !IsValid(Montage->GetSkeleton())) return Fail(TEXT("Timed attack montage requires a project-owned destination and valid source animations and skeleton / 시간 조절 공격 몽타주에는 프로젝트 소유 대상과 유효한 원본 애니메이션·스켈레톤이 필요합니다"));
        if (Draw->GetSkeleton() != Montage->GetSkeleton() || Release->GetSkeleton() != Montage->GetSkeleton()) return Fail(TEXT("Timed attack sources must share the montage's exact skeleton / 시간 조절 공격 원본과 몽타주는 정확히 같은 스켈레톤을 사용해야 합니다"));
        if (!Montage->GetSkeleton()->ContainsSlotName(FAnimSlotGroup::DefaultSlotName)) return Fail(TEXT("Timed attack skeleton must already contain DefaultSlot / 시간 조절 공격 스켈레톤에는 DefaultSlot이 이미 있어야 합니다"));
        if (Montage->SlotAnimTracks.Num() != 1 || Montage->SlotAnimTracks[0].SlotName != FAnimSlotGroup::DefaultSlotName || Montage->CompositeSections.Num() != 1 || Montage->CompositeSections[0].SectionName != TEXT("Default") || Montage->CompositeSections[0].GetTime() != 0.f || !Montage->CompositeSections[0].NextSectionName.IsNone() || !Montage->Notifies.IsEmpty()) return Fail(TEXT("Timed attack destination requires one non-looping default slot and section without authored montage notifies / 시간 조절 공격 대상에는 별도 알림 없이 기본 슬롯·비반복 섹션 각 하나가 필요합니다"));
        const float DrawLength = Draw->GetPlayLength();
        const float ReleaseLength = Release->GetPlayLength();
        if (!FMath::IsFinite(DrawLength) || DrawLength <= 0.f || !FMath::IsFinite(ReleaseLength) || ReleaseLength <= 0.f || Draw->RateScale != 1.f || Release->RateScale != 1.f) return Fail(TEXT("Timed attack source lengths and original rates must be valid / 시간 조절 공격 원본 길이는 유효해야 하며 원본 재생 배율은 1이어야 합니다"));
        if (!FMath::IsFinite(DrawStartTime) || !FMath::IsFinite(DrawEndTime) || DrawStartTime < 0.f || DrawEndTime <= DrawStartTime || DrawEndTime > DrawLength || !FMath::IsFinite(ReleaseStartTime) || !FMath::IsFinite(ReleaseEndTime) || ReleaseStartTime < 0.f || ReleaseEndTime <= ReleaseStartTime || ReleaseEndTime > ReleaseLength || !FMath::IsFinite(DrawDuration) || DrawDuration <= 0.f) return Fail(TEXT("Timed attack trims or draw duration are outside the source ranges / 시간 조절 공격의 준비·발사 구간 또는 준비 시간이 유효한 원본 범위를 벗어납니다"));
        const FFrameRate DrawFrameRate = Draw->GetSamplingFrameRate();
        const FFrameRate ReleaseFrameRate = Release->GetSamplingFrameRate();
        if (!DrawFrameRate.IsValid() || !ReleaseFrameRate.IsValid() || DrawFrameRate.Numerator <= 0 || ReleaseFrameRate.Numerator <= 0 || DrawFrameRate.Denominator <= 0 || ReleaseFrameRate.Denominator <= 0) return Fail(TEXT("Timed attack sources require positive valid frame rates / 시간 조절 공격 원본에는 유효한 양수 프레임 레이트가 필요합니다"));
        FWarriorTimedAttackMontagePlan Candidate;
        Candidate.FrameRate = DrawFrameRate;
        if (DrawFrameRate.IsMultipleOf(ReleaseFrameRate)) Candidate.FrameRate = ReleaseFrameRate;
        else if (DrawFrameRate != ReleaseFrameRate && !ReleaseFrameRate.IsMultipleOf(DrawFrameRate)) return Fail(TEXT("Timed attack source frame rates do not share a supported montage rate / 시간 조절 공격 원본 프레임 레이트를 공통 몽타주 레이트로 결합할 수 없습니다"));
        Candidate.DrawPlayRate = (DrawEndTime - DrawStartTime) / DrawDuration;
        Candidate.ReleaseEndTime = ReleaseEndTime;
        Candidate.Length = DrawDuration + ReleaseEndTime - ReleaseStartTime;
        if (!FMath::IsFinite(Candidate.DrawPlayRate) || Candidate.DrawPlayRate <= 0.f || FMath::IsNearlyZero(Candidate.DrawPlayRate) || !FMath::IsFinite(Candidate.Length) || Candidate.Length <= DrawDuration) return Fail(TEXT("Timed attack playback rate or total length is invalid / 시간 조절 공격의 재생 배율 또는 전체 길이가 유효하지 않습니다"));
        // Validate the frame-quantized montage duration before mutation so authoring never silently shortens a release.
        // 작성 전에 프레임 단위 몽타주 길이를 검증하여 발사 구간이 조용히 잘리는 것을 방지합니다.
        const double FrameCount = static_cast<double>(Candidate.Length) * Candidate.FrameRate.AsDecimal();
        if (!FMath::IsFinite(FrameCount) || FrameCount < 1.0 || FrameCount > MAX_int32 - 1.0) return Fail(TEXT("Timed attack duration exceeds the supported frame range / 시간 조절 공격 길이가 지원하는 프레임 범위를 벗어납니다"));
        const double QuantizedLength = Candidate.FrameRate.AsSeconds(Candidate.FrameRate.AsFrameTime(Candidate.Length).RoundToFrame());
        if (!FMath::IsNearlyEqual(static_cast<double>(Candidate.Length), QuantizedLength, 0.0001)) return Fail(TEXT("Timed attack total length must align with its common frame rate / 시간 조절 공격 전체 길이는 공통 프레임 레이트의 경계와 일치해야 합니다"));
        OutPlan = Candidate;
        return true;
    }

    struct FWarriorTimedSwordMontagePlan
    {
        FWarriorTimedAttackMontagePlan Timing;
        TArray<FAnimSegment> Segments;
    };

    bool BuildTimedSwordMontagePlan(const UAnimMontage* Montage, UAnimSequence* Attack, UAnimSequence* Recovery, float ReleaseTime, float Windup, float RecoveryStart, FWarriorTimedSwordMontagePlan& OutPlan)
    {
        if (!IsValid(Attack) || !IsValid(Recovery)) return Fail(TEXT("Timed sword requires valid attack and recovery sequences / 시간 조절 검 공격에는 유효한 공격·복귀 시퀀스가 필요합니다"));
        FWarriorTimedAttackMontagePlan AttackPlan;
        if (!BuildTimedAttackMontagePlan(Montage, Attack, Attack, 0.f, ReleaseTime, ReleaseTime, Attack->GetPlayLength(), Windup, AttackPlan)) return false;
        FWarriorTimedSwordMontagePlan Candidate;
        // Reuse the common guards for both source ranges and the final three-segment frame-quantized duration before mutation.
        // 변경 전에 공통 검증으로 두 원본 범위와 세 구간을 합친 프레임 단위 전체 길이를 확인합니다.
        if (!BuildTimedAttackMontagePlan(Montage, Attack, Recovery, 0.f, Attack->GetPlayLength(), RecoveryStart, Recovery->GetPlayLength(), AttackPlan.Length, Candidate.Timing)) return false;
        FAnimSegment Preparation;
        Preparation.SetAnimReference(Attack, true);
        Preparation.AnimStartTime = 0.f;
        Preparation.AnimEndTime = ReleaseTime;
        Preparation.AnimPlayRate = AttackPlan.DrawPlayRate;
        FAnimSegment FollowThrough;
        FollowThrough.SetAnimReference(Attack, true);
        FollowThrough.StartPos = Preparation.GetEndPos();
        FollowThrough.AnimStartTime = ReleaseTime;
        FollowThrough.AnimEndTime = Attack->GetPlayLength();
        FAnimSegment RecoverySegment;
        RecoverySegment.SetAnimReference(Recovery, true);
        // Match Unreal's saved segment normalization to avoid a floating-point gap after reload.
        // 재로드 후 부동소수점 간격이 생기지 않도록 엔진의 저장 구간 정규화와 맞춥니다.
        RecoverySegment.StartPos = FollowThrough.GetEndPos();
        RecoverySegment.AnimStartTime = RecoveryStart;
        RecoverySegment.AnimEndTime = Recovery->GetPlayLength();
        if (!FMath::IsNearlyEqual(Preparation.GetEndPos(), FollowThrough.StartPos, 0.0001f) || !FMath::IsNearlyEqual(FollowThrough.GetEndPos(), RecoverySegment.StartPos, 0.0001f) || !FMath::IsNearlyEqual(RecoverySegment.GetEndPos(), Candidate.Timing.Length, 0.0001f)) return Fail(TEXT("Timed sword segments cannot represent the requested continuous timing / 시간 조절 검 구간으로 요청한 연속 시간을 표현할 수 없습니다"));
        Candidate.Segments = {Preparation, FollowThrough, RecoverySegment};
        OutPlan = MoveTemp(Candidate);
        return true;
    }

    USCS_Node* FindComponentNode(UBlueprint* Blueprint, FName ComponentName)
    {
        if (!IsValid(Blueprint) || !Blueprint->SimpleConstructionScript || ComponentName.IsNone()) return nullptr;
        for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
        {
            if (Node && Node->GetVariableName() == ComponentName) return Node;
        }
        return nullptr;
    }

    UAnimGraphNode_Root* FindOutputNode(UAnimBlueprint* Blueprint)
    {
        if (!IsValid(Blueprint)) return nullptr;
        TArray<UEdGraph*> Graphs;
        Blueprint->GetAllGraphs(Graphs);
        for (UEdGraph* Graph : Graphs)
        {
            if (!Graph || Graph->GetFName() != TEXT("AnimGraph") || !Cast<UAnimationGraphSchema>(Graph->GetSchema())) continue;
            for (UEdGraphNode* Node : Graph->Nodes)
            {
                if (UAnimGraphNode_Root* Root = Cast<UAnimGraphNode_Root>(Node)) return Root;
            }
        }
        return nullptr;
    }

    UEdGraphPin* FindPosePin(UEdGraphNode* Node, EEdGraphPinDirection Direction)
    {
        if (!Node) return nullptr;
        for (UEdGraphPin* Pin : Node->Pins)
        {
            if (Pin && Pin->Direction == Direction && UAnimationGraphSchema::IsPosePin(Pin->PinType)) return Pin;
        }
        return nullptr;
    }

    bool ValidateExternalSkeletonSlots(const TArray<UObject*>& Assets, const USkeleton* Skeleton, bool bIncludeReferencedAssets)
    {
        if (IsProjectCopy(Skeleton)) return true;
        TArray<UAnimationAsset*> Animations;
        TSet<const UAnimBlueprint*> VisitedBlueprints;
        for (UObject* Asset : Assets)
        {
            if (!IsValid(Asset)) return false;
            if (UAnimationAsset* Animation = Cast<UAnimationAsset>(Asset)) Animations.AddUnique(Animation);
            UAnimBlueprint* Blueprint = Cast<UAnimBlueprint>(Asset);
            while (Blueprint && !VisitedBlueprints.Contains(Blueprint))
            {
                VisitedBlueprints.Add(Blueprint);
                for (FName SlotName : UWarriorAssetLibrary::GetAnimationSlotNames(Blueprint))
                {
                    if (!Skeleton->ContainsSlotName(SlotName)) return Fail(TEXT("Retargeting cannot add animation slots to an external skeleton / 리타깃은 외부 스켈레톤에 애니메이션 슬롯을 추가할 수 없습니다"));
                }
                if (bIncludeReferencedAssets) EditorAnimUtils::GetAllAnimationSequencesReferredInBlueprint(Blueprint, Animations);
                Blueprint = Blueprint->ParentClass ? Cast<UAnimBlueprint>(Blueprint->ParentClass->ClassGeneratedBy) : nullptr;
            }
        }
        for (int32 Index = 0; Index < Animations.Num(); ++Index)
        {
            UAnimationAsset* Animation = Animations[Index];
            if (!IsValid(Animation)) return false;
            if (const UAnimMontage* Montage = Cast<UAnimMontage>(Animation))
            {
                for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
                {
                    if (!Skeleton->ContainsSlotName(Track.SlotName)) return Fail(TEXT("Retargeting cannot add montage slots to an external skeleton / 리타깃은 외부 스켈레톤에 몽타주 슬롯을 추가할 수 없습니다"));
                }
            }
            if (bIncludeReferencedAssets) Animation->HandleAnimReferenceCollection(Animations, true);
        }
        return true;
    }
}

bool UWarriorAssetLibrary::ValidateCharacterPhysics(USkeletalMesh* Mesh, UPhysicsAsset* PhysicsOverride)
{
    if (!IsValid(Mesh)) return false;
    const UPhysicsAsset* Physics = PhysicsOverride ? PhysicsOverride : Mesh->GetPhysicsAsset();
    if (!IsValid(Physics)) return Fail(TEXT("Character physics asset is missing / 캐릭터 물리 에셋이 없습니다"));
    TSet<FName> Bones;
    for (const USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
    {
        if (!IsValid(Body)) return Fail(TEXT("Physics body is missing / 물리 바디가 없습니다"));
        if (Bones.Contains(Body->BoneName) || Mesh->GetRefSkeleton().FindBoneIndex(Body->BoneName) == INDEX_NONE || Body->AggGeom.GetElementCount() == 0) return Fail(*FString::Printf(TEXT("Invalid physics body / 유효하지 않은 물리 바디: %s bone=%s shapes=%d"), *Mesh->GetName(), *Body->BoneName.ToString(), Body->AggGeom.GetElementCount()));
        Bones.Add(Body->BoneName);
    }
    if (Bones.Num() < 6) return false;
    TSet<FName> Connected = {Physics->SkeletalBodySetups[0]->BoneName};
    for (int32 Pass = 0; Pass < Bones.Num(); ++Pass)
    {
        for (const UPhysicsConstraintTemplate* Constraint : Physics->ConstraintSetup)
        {
            if (!IsValid(Constraint)) return false;
            const FConstraintInstance& Instance = Constraint->DefaultInstance;
            if (!Bones.Contains(Instance.ConstraintBone1) || !Bones.Contains(Instance.ConstraintBone2)) return Fail(*FString::Printf(TEXT("Missing constrained body / 제약의 물리 바디 누락: %s %s -> %s"), *Mesh->GetName(), *Instance.ConstraintBone1.ToString(), *Instance.ConstraintBone2.ToString()));
            // Auxiliary angular constraints may translate freely; only locked links prove body connectivity.
            // 보조 각도 제약은 이동이 자유로울 수 있으며 잠긴 연결만 바디 연결성의 근거로 사용합니다.
            if (Instance.GetLinearXMotion() != LCM_Locked || Instance.GetLinearYMotion() != LCM_Locked || Instance.GetLinearZMotion() != LCM_Locked) continue;
            if (Connected.Contains(Instance.ConstraintBone1) || Connected.Contains(Instance.ConstraintBone2))
            {
                Connected.Add(Instance.ConstraintBone1);
                Connected.Add(Instance.ConstraintBone2);
            }
        }
    }
    UE_LOG(LogWarriorAssetLibrary, Display, TEXT("Physics structure / 물리 구조: %s bodies=%d constraints=%d connected=%d"), *Mesh->GetName(), Bones.Num(), Physics->ConstraintSetup.Num(), Connected.Num());
    for (FName Bone : Bones)
    {
        if (!Connected.Contains(Bone)) UE_LOG(LogWarriorAssetLibrary, Display, TEXT("Disconnected body / 분리된 바디: %s"), *Bone.ToString());
    }
    return Connected.Num() == Bones.Num();
}

bool UWarriorAssetLibrary::EnsureSelectedProfessionSlot(USkeleton* Skeleton)
{
    if (!IsValid(Skeleton)) return false;
    const FString Path = Skeleton->GetPathName();
    if (Path != TEXT("/Game/Assassin/Mesh/SK_Assassin_Skeleton.SK_Assassin_Skeleton") && Path != TEXT("/Game/stylized_dark_witch_fbx__extracted/Stylized_Dark_Witch_Skeleton.Stylized_Dark_Witch_Skeleton")) return false;
    if (!Skeleton->ContainsSlotName(TEXT("DefaultSlot")))
    {
        Skeleton->Modify();
        Skeleton->SetSlotGroupName(TEXT("DefaultSlot"), TEXT("DefaultGroup"));
        Skeleton->MarkPackageDirty();
    }
    return true;
}

bool UWarriorAssetLibrary::NormalizeWitchImport(USkeletalMesh* Mesh)
{
    if (!IsValid(Mesh) || Mesh->GetPathName() != TEXT("/Game/stylized_dark_witch_fbx__extracted/Stylized_Dark_Witch.Stylized_Dark_Witch") || !IsValid(Mesh->GetSkeleton()) || !IsValid(Mesh->GetPhysicsAsset())) return Fail(TEXT("Only the selected Witch import can be normalized / 선택한 마녀 임포트만 정규화할 수 있습니다"));
    FSkinnedAssetCompilingManager::Get().FinishCompilation({Mesh});
    const FReferenceSkeleton Original = Mesh->GetRefSkeleton();
    if (Original.GetRawBoneNum() == 0 || Original.GetBoneName(0) != TEXT("rig")) return false;
    const bool bUnitScale = Original.GetRefBonePose()[0].GetScale3D().Equals(FVector::OneVector, 0.001);
    const int32 CapeIndex = Original.FindBoneIndex(TEXT("Cape1"));
    if (bUnitScale && CapeIndex != INDEX_NONE && Original.GetParentIndex(CapeIndex) == Original.FindBoneIndex(TEXT("DEF-spine_003"))) return Mesh->GetBounds().BoxExtent.Z > 80.0 && Mesh->GetBounds().BoxExtent.Z < 110.0;
    if (!bUnitScale && !Original.GetRefBonePose()[0].GetScale3D().Equals(FVector(100.0), 0.001)) return Fail(TEXT("Unexpected Witch import scale / 예상하지 못한 마녀 임포트 배율입니다"));
    for (int32 LOD = 0; LOD < Mesh->GetLODNum(); ++LOD)
    {
        if (!Mesh->GetMeshDescription(LOD)) return Fail(TEXT("Normalization requires editable source geometry at every LOD / 모든 LOD에 편집 가능한 원본 형상이 필요합니다"));
    }
    const double GeometryScale = bUnitScale ? 1.0 : 0.12;
    TArray<FTransform> OriginalGlobal;
    TArray<FTransform> NormalizedGlobal;
    FReferenceSkeleton Normalized;
    for (int32 Index = 0; Index < Original.GetRawBoneNum(); ++Index)
    {
        FMeshBoneInfo Info = Original.GetRawRefBoneInfo()[Index];
        const FTransform Global = Info.ParentIndex == INDEX_NONE ? Original.GetRefBonePose()[Index] : Original.GetRefBonePose()[Index] * OriginalGlobal[Info.ParentIndex];
        OriginalGlobal.Add(Global);
        NormalizedGlobal.Add(FTransform(Global.GetRotation(), Global.GetTranslation() * GeometryScale, FVector::OneVector));
        // Connect weighted deform bones directly, retaining their world bind pose and all existing names.
        // 가중치가 있는 변형 본을 직접 연결하며 월드 바인드 자세와 기존 본 이름을 유지합니다.
        const FString Name = Info.Name.ToString();
        FName ParentOverride = NAME_None;
        if (Name == TEXT("DEF-thigh_L") || Name == TEXT("DEF-thigh_R")) ParentOverride = TEXT("DEF-spine");
        if (Name == TEXT("DEF-pelvis_L") || Name == TEXT("DEF-pelvis_R")) ParentOverride = TEXT("DEF-spine");
        if (Name == TEXT("DEF-breast_L") || Name == TEXT("DEF-breast_R") || Name == TEXT("Cape1")) ParentOverride = TEXT("DEF-spine_003");
        if (Name == TEXT("DEF-shoulder_L") || Name == TEXT("DEF-shoulder_R")) ParentOverride = TEXT("DEF-spine_003");
        if (Name == TEXT("DEF-upper_arm_L")) ParentOverride = TEXT("DEF-shoulder_L");
        if (Name == TEXT("DEF-upper_arm_R")) ParentOverride = TEXT("DEF-shoulder_R");
        if (Name == TEXT("Eye_L") || Name == TEXT("Eye_R")) ParentOverride = TEXT("DEF-spine_006");
        if (!ParentOverride.IsNone()) Info.ParentIndex = Original.FindBoneIndex(ParentOverride);
        if (Info.ParentIndex >= Index) return Fail(TEXT("Invalid normalized bone ordering / 정규화 본 순서가 올바르지 않습니다"));
        FTransform Local = Info.ParentIndex == INDEX_NONE ? NormalizedGlobal[Index] : NormalizedGlobal[Index].GetRelativeTransform(NormalizedGlobal[Info.ParentIndex]);
        Local.NormalizeRotation();
        FReferenceSkeletonModifier Modifier(Normalized, Mesh->GetSkeleton());
        Modifier.Add(Info, Local);
    }
    Mesh->Modify();
    Mesh->GetSkeleton()->Modify();
    for (int32 LOD = 0; LOD < Mesh->GetLODNum(); ++LOD)
    {
        Mesh->ModifyMeshDescription(LOD);
        FMeshDescription* Description = Mesh->GetMeshDescription(LOD);
        FSkeletalMeshAttributes Attributes(*Description);
        Attributes.Register();
        const bool bCreateBoneAttributes = Attributes.Bones().Num() == 0;
        TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
        for (FVertexID Vertex : Description->Vertices().GetElementIDs()) Positions[Vertex] *= GeometryScale;
        for (FName Morph : Attributes.GetMorphTargetNames())
        {
            TVertexAttributesRef<FVector3f> Deltas = Attributes.GetVertexMorphPositionDelta(Morph);
            for (FVertexID Vertex : Description->Vertices().GetElementIDs()) Deltas[Vertex] *= GeometryScale;
        }
        for (int32 Index = 0; Index < Normalized.GetRawBoneNum(); ++Index)
        {
            const FBoneID Bone(Index);
            if (bCreateBoneAttributes)
            {
                Attributes.CreateBone(Bone);
                Attributes.GetBoneNames()[Bone] = Normalized.GetBoneName(Index);
            }
            if (Attributes.GetBoneNames()[Bone] != Normalized.GetBoneName(Index)) return Fail(TEXT("Source geometry bone order differs / 원본 형상의 본 순서가 다릅니다"));
            Attributes.GetBonePoses()[Bone] = Normalized.GetRefBonePose()[Index];
            Attributes.GetBoneParentIndices()[Bone] = Normalized.GetParentIndex(Index);
        }
        if (!Mesh->CommitMeshDescription(LOD)) return false;
    }
    Mesh->SetRefSkeleton(Normalized);
    Mesh->GetRefBasesInvMatrix().Reset();
    Mesh->CalculateInvRefMatrices();
    Mesh->GetSkeleton()->RecreateBoneTree(Mesh);
    Mesh->GetSkeleton()->UpdateReferencePoseFromMesh(Mesh);
    Mesh->SetImportedBounds(FBoxSphereBounds(Mesh->GetImportedBounds().Origin * GeometryScale, Mesh->GetImportedBounds().BoxExtent * GeometryScale, Mesh->GetImportedBounds().SphereRadius * GeometryScale));
    Mesh->PostEditChange();
    FSkinnedAssetCompilingManager::Get().FinishCompilation({Mesh});
    UPhysicsAsset* Physics = Mesh->GetPhysicsAsset();
    Physics->Modify();
    Physics->SkeletalBodySetups.Reset();
    Physics->ConstraintSetup.Reset();
    Physics->CollisionDisableTable.Reset();
    Physics->UpdateBodySetupIndexMap();
    Physics->UpdateBoundsBodiesArray();
    FPhysAssetCreateParams Params;
    Params.MinBoneSize = 5.0f;
    FText Error;
    if (!FPhysicsAssetUtils::CreateFromSkeletalMesh(Physics, Mesh, Params, Error, true, false))
    {
        UE_LOG(LogWarriorAssetLibrary, Error, TEXT("Witch physics creation failed / 마녀 물리 생성 실패: %s"), *Error.ToString());
        return false;
    }
    Physics->MarkPackageDirty();
    Mesh->GetSkeleton()->MarkPackageDirty();
    Mesh->MarkPackageDirty();
    return true;
}

UObject* UWarriorAssetLibrary::LoadSavedAssetReference(const FSoftObjectPath& Path)
{
    return Path.TryLoad();
}

bool UWarriorAssetLibrary::RemoveUnusedAssetRedirector(FName PackageName)
{
    const FString PackagePath = PackageName.ToString();
    if (!PackagePath.StartsWith(TEXT("/Game/User_JeHoon/")) || !FPackageName::IsValidLongPackageName(PackagePath)) return Fail(TEXT("Redirector cleanup requires an exact project-owned package / Redirector 정리에는 정확한 작업 사본 패키지가 필요합니다"));
    const FCoreRedirectObjectName OriginalPackage(NAME_None, NAME_None, PackageName);
    if (FCoreRedirects::GetRedirectedName(ECoreRedirectFlags::Type_Package, OriginalPackage) != OriginalPackage) return Fail(TEXT("Remove the package core redirect before cleaning its asset redirector / 에셋 Redirector 정리 전에 해당 패키지의 Core Redirect를 제외해야 합니다"));
    FString PackageFilename;
    if (!FPackageName::DoesPackageExist(PackagePath, &PackageFilename)) return true;
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.SearchAllAssets(true);
    Registry.ScanFilesSynchronous({PackageFilename}, true);
    TArray<FAssetData> Assets;
    if (!Registry.GetAssetsByPackageName(PackageName, Assets, true, false) || Assets.Num() != 1 || Assets[0].AssetClassPath != UObjectRedirector::StaticClass()->GetClassPathName()) return Fail(TEXT("Only a package containing exactly one asset redirector can be removed / 에셋 Redirector 하나만 포함된 패키지만 제거할 수 있습니다"));
    TArray<FName> Referencers;
    if (!Registry.GetReferencers(PackageName, Referencers, UE::AssetRegistry::EDependencyCategory::Package) || !Referencers.IsEmpty()) return Fail(TEXT("The redirector still has package references or its reference data is unavailable / Redirector의 패키지 참조가 남아 있거나 참조 정보를 확인할 수 없습니다"));
    const FString ObjectPath = Assets[0].GetObjectPathString();
    const FCoreRedirectObjectName OriginalObject(ObjectPath);
    if (FCoreRedirects::GetRedirectedName(ECoreRedirectFlags::Type_Object, OriginalObject) != OriginalObject) return Fail(TEXT("Remove the object core redirect before cleaning its asset redirector / 에셋 Redirector 정리 전에 해당 오브젝트의 Core Redirect를 제외해야 합니다"));
    UObjectRedirector* Redirector = Cast<UObjectRedirector>(StaticLoadObject(UObjectRedirector::StaticClass(), nullptr, *ObjectPath, nullptr, LOAD_NoRedirects));
    if (!IsValid(Redirector) || Redirector->GetClass() != UObjectRedirector::StaticClass() || Redirector->GetPathName() != ObjectPath || Redirector->GetOutermost()->GetFName() != PackageName) return Fail(TEXT("The exact asset redirector could not be loaded without redirection / 경로 변경 없이 정확한 에셋 Redirector를 불러올 수 없습니다"));
    UPackage* Package = Redirector->GetOutermost();
    Package->FullyLoad();
    TArray<UObject*> PackageObjects;
    GetObjectsWithPackage(Package, PackageObjects);
    if (PackageObjects.Num() != 1 || PackageObjects[0] != Redirector) return Fail(TEXT("The loaded package contains objects other than the single redirector / 불러온 패키지에 단일 Redirector 외의 오브젝트가 있습니다"));
    // Registry and exact package checks replace the transient Python reference check for this redirector only.
    // 이 Redirector에 한해 레지스트리 및 정확한 패키지 검사로 Python 임시 참조 검사를 대체합니다.
    if (!ObjectTools::DeleteSingleObject(Redirector, false)) return false;
    ObjectTools::CleanupAfterSuccessfulDelete({Package}, false);
    return !FPackageName::DoesPackageExist(PackagePath);
}

bool UWarriorAssetLibrary::RetargetAnimations(const TArray<UObject*>& Assets, USkeletalMesh* SourceMesh, USkeletalMesh* TargetMesh, UIKRetargeter* Retargeter, const FString& Destination, const FString& Suffix, bool bOverwriteExistingFiles, bool bIncludeReferencedAssets)
{
    if (Assets.IsEmpty() || !IsValid(SourceMesh) || !IsValid(SourceMesh->GetSkeleton()) || !IsValid(TargetMesh) || !IsValid(TargetMesh->GetSkeleton()) || !IsProjectCopy(Retargeter) || !Destination.StartsWith(TEXT("/Game/User_JeHoon/")) || !FPackageName::IsValidLongPackageName(Destination) || Destination.Contains(TEXT("..")) || Destination.EndsWith(TEXT("/")) || Suffix.IsEmpty() || Suffix.Contains(TEXT("/"))) return Fail(TEXT("IK batch authoring requires valid meshes and a project-owned output directory / IK 일괄 작성에는 유효한 메시와 작업 사본 출력 폴더가 필요합니다"));
    if (bOverwriteExistingFiles && bIncludeReferencedAssets) return Fail(TEXT("Sequence overwrite must exclude referenced assets / 시퀀스 덮어쓰기에는 참조 에셋을 포함할 수 없습니다"));
    // Engine compilation registers missing slots, so external skeletons must already contain every required slot.
    // 엔진 컴파일은 누락 슬롯을 등록하므로 외부 스켈레톤에는 필요한 모든 슬롯이 이미 있어야 합니다.
    if (!ValidateExternalSkeletonSlots(Assets, TargetMesh->GetSkeleton(), bIncludeReferencedAssets)) return false;
    FIKRetargetBatchOperationContext Context;
    TSet<FString> InputPaths;
    TSet<FString> OutputPaths;
    TMap<FString, TWeakObjectPtr<UAnimSequence>> PreviousOutputs;
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    for (const UObject* Asset : Assets)
    {
        if (!IsValid(Asset)) return false;
        InputPaths.Add(Asset->GetPathName());
    }
    for (UObject* Asset : Assets)
    {
        const FString Name = Asset->GetName() + Suffix;
        const FString PackagePath = Destination / Name;
        const FString ObjectPath = PackagePath + TEXT(".") + Name;
        if (!FPackageName::IsValidObjectPath(ObjectPath) || OutputPaths.Contains(ObjectPath) || InputPaths.Contains(ObjectPath)) return Fail(TEXT("Retarget output names must be valid, unique, and distinct from inputs / 리타깃 출력 이름은 유효하고 고유하며 입력과 달라야 합니다"));
        OutputPaths.Add(ObjectPath);
        if (bOverwriteExistingFiles)
        {
            if (!Cast<UAnimSequence>(Asset)) return Fail(TEXT("Overwrite accepts animation sequences only / 덮어쓰기에는 애니메이션 시퀀스만 사용할 수 있습니다"));
            const FCoreRedirectObjectName OriginalPackage(NAME_None, NAME_None, FName(*PackagePath));
            const FCoreRedirectObjectName OriginalObject(ObjectPath);
            if (FCoreRedirects::GetRedirectedName(ECoreRedirectFlags::Type_Package, OriginalPackage) != OriginalPackage || FCoreRedirects::GetRedirectedName(ECoreRedirectFlags::Type_Object, OriginalObject) != OriginalObject) return Fail(TEXT("Overwrite requires an output path without core redirects / 덮어쓰기 출력 경로에는 Core Redirect가 없어야 합니다"));
            const FAssetData ExistingData = Registry.GetAssetByObjectPath(FSoftObjectPath(ObjectPath));
            UObject* ExistingObject = ExistingData.IsValid() ? ExistingData.GetAsset() : FindObject<UObject>(nullptr, *ObjectPath);
            if (ExistingData.IsValid() || ExistingObject || FPackageName::DoesPackageExist(PackagePath))
            {
                UAnimSequence* ExistingSequence = Cast<UAnimSequence>(ExistingObject);
                if (!IsProjectCopy(ExistingSequence) || ExistingSequence->GetPathName() != ObjectPath || ExistingSequence->GetClass() != Asset->GetClass() || ExistingSequence->GetSkeleton() != TargetMesh->GetSkeleton()) return Fail(TEXT("Overwrite requires the exact project sequence with the target skeleton / 덮어쓰기에는 대상 스켈레톤을 사용하는 정확한 작업 사본 시퀀스가 필요합니다"));
                PreviousOutputs.Add(ObjectPath, ExistingSequence);
            }
        }
        Context.AssetsToRetarget.Add(Asset);
    }
    Context.SourceMesh = SourceMesh;
    Context.TargetMesh = TargetMesh;
    Context.IKRetargetAsset = Retargeter;
    // The Python convenience API defaults to /Game and invokes Slate; specify the owned folder explicitly.
    // Python 편의 API는 /Game을 기본값으로 사용하고 Slate를 호출하므로 작업 사본 폴더를 명시합니다.
    Context.NameRule.FolderPath = Destination;
    Context.NameRule.Suffix = Suffix;
    Context.bUseSourcePath = false;
    Context.bOverwriteExistingFiles = bOverwriteExistingFiles;
    Context.bIncludeReferencedAssets = bIncludeReferencedAssets;
    // The engine batch utility accesses Slate even in unattended asset authoring; no editor window or gameplay is needed.
    // 엔진 일괄 도구의 무인 에셋 작성에도 Slate가 필요하며 에디터 창이나 게임 실행은 필요하지 않습니다.
    if (IsRunningCommandlet() && !FSlateApplication::IsInitialized())
    {
        ISlateNullRendererModule& Renderer = FModuleManager::LoadModuleChecked<ISlateNullRendererModule>(TEXT("SlateNullRenderer"));
        FSlateApplication::InitializeAsStandaloneApplication(Renderer.CreateSlateNullRenderer());
        FSlateNotificationManager::Get().SetAllowNotifications(false);
    }
    TStrongObjectPtr<UIKRetargetBatchOperation> Operation(NewObject<UIKRetargetBatchOperation>());
    Operation->RunRetarget(Context);
    for (const FString& ObjectPath : OutputPaths)
    {
        UObject* Output = LoadObject<UObject>(nullptr, *ObjectPath);
        if (!IsProjectCopy(Output) || Output->GetPathName() != ObjectPath) return false;
        if (bOverwriteExistingFiles)
        {
            UAnimSequence* Sequence = Cast<UAnimSequence>(Output);
            const TWeakObjectPtr<UAnimSequence>* Previous = PreviousOutputs.Find(ObjectPath);
            if (!Sequence || Sequence->GetSkeleton() != TargetMesh->GetSkeleton() || (Previous && Previous->Get() == Sequence)) return Fail(TEXT("Sequence overwrite did not produce the expected replacement / 시퀀스 덮어쓰기에서 예상한 교체 결과가 생성되지 않았습니다"));
        }
    }
    return true;
}

bool UWarriorAssetLibrary::SetWeaponAttachment(UBlueprint* Blueprint, FName ComponentName, FName SocketName)
{
    if (!IsProjectCopy(Blueprint) || !Blueprint->GeneratedClass || SocketName.IsNone()) return Fail(TEXT("Weapon attachment requires a project-owned Blueprint and named socket / 작업 사본 Blueprint와 소켓 이름이 필요합니다"));
    USCS_Node* Node = FindComponentNode(Blueprint, ComponentName);
    UStaticMeshComponent* Weapon = Node ? Cast<UStaticMeshComponent>(Node->ComponentTemplate) : nullptr;
    AActor* Defaults = Cast<AActor>(Blueprint->GeneratedClass->GetDefaultObject());
    USkeletalMeshComponent* Mesh = Defaults ? Defaults->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
    if (!Weapon || !Mesh || !Mesh->DoesSocketExist(SocketName) || !Node->bIsParentComponentNative || Node->ParentComponentOrVariableName != Mesh->GetFName()) return Fail(TEXT("Weapon must already be attached to the native skeletal mesh with a valid bone or socket / 무기는 유효한 본 또는 소켓을 가진 네이티브 스켈레탈 메시의 자식이어야 합니다"));
    Blueprint->Modify();
    Node->Modify();
    Weapon->Modify();
    // SCS attachment metadata is authoritative when the Blueprint creates a component instance.
    // Blueprint가 컴포넌트 인스턴스를 생성할 때 SCS 부착 메타데이터를 기준으로 사용합니다.
    Node->AttachToName = SocketName;
    Weapon->SetupAttachment(Mesh, SocketName);
    FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    return Blueprint->Status != BS_Error && GetWeaponAttachment(Blueprint, ComponentName) == SocketName;
}

FName UWarriorAssetLibrary::GetWeaponAttachment(UBlueprint* Blueprint, FName ComponentName)
{
    const USCS_Node* Node = FindComponentNode(Blueprint, ComponentName);
    return Node ? Node->AttachToName : NAME_None;
}

TArray<FVector> UWarriorAssetLibrary::SampleWeaponBlade(UBlueprint* Blueprint, USkillDefinitionDataAsset* SkillAsset, float MontageSeconds)
{
    if (!IsValid(Blueprint) || !Blueprint->GeneratedClass || !IsValid(SkillAsset)) return {};
    FCombatRoundSkill Skill;
    FText Error;
    if (!SkillAsset->ResolveRoundSkill(Skill, Error) || !Skill.bUseWeaponTrace) return {};
    const AUnitBase* Defaults = Cast<AUnitBase>(Blueprint->GeneratedClass->GetDefaultObject());
    const USCS_Node* Node = FindComponentNode(Blueprint, Skill.WeaponComponentName);
    const UStaticMeshComponent* Weapon = Node ? Cast<UStaticMeshComponent>(Node->ComponentTemplate) : nullptr;
    const USkeletalMeshComponent* Mesh = Defaults ? Defaults->GetMesh() : nullptr;
    if (!Weapon || !Weapon->GetStaticMesh() || !Mesh) return {};
    const UStaticMeshSocket* Base = Weapon->GetStaticMesh()->FindSocket(Skill.WeaponBaseSocket);
    const UStaticMeshSocket* Tip = Weapon->GetStaticMesh()->FindSocket(Skill.WeaponTipSocket);
    FTransform Hand;
    if (!Base || !Tip || !CombatWeaponTrace::SampleBoneTransform(Mesh->GetSkeletalMeshAsset(), Defaults->ResolveRoundCastMontage(Skill.CastMontage), Skill.WeaponMontageSlot, Node->AttachToName, MontageSeconds, Hand)) return {};
    const FTransform WeaponToActor = Weapon->GetRelativeTransform() * Hand * Mesh->GetRelativeTransform();
    return {WeaponToActor.TransformPosition(Base->RelativeLocation), WeaponToActor.TransformPosition(Tip->RelativeLocation)};
}

TArray<FName> UWarriorAssetLibrary::GetAnimationSlotNames(UAnimBlueprint* Blueprint)
{
    TArray<FName> Names;
    if (!IsValid(Blueprint)) return Names;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (const UEdGraph* Graph : Graphs)
    {
        if (!Graph) continue;
        for (const UEdGraphNode* Node : Graph->Nodes)
        {
            if (const UAnimGraphNode_Slot* Slot = Cast<UAnimGraphNode_Slot>(Node)) Names.AddUnique(Slot->Node.SlotName);
        }
    }
    return Names;
}

TArray<UAnimSequenceBase*> UWarriorAssetLibrary::GetMontageAnimations(UAnimMontage* Montage)
{
    TArray<UAnimSequenceBase*> Animations;
    if (!IsValid(Montage)) return Animations;
    for (const FSlotAnimationTrack& Slot : Montage->SlotAnimTracks)
    {
        for (const FAnimSegment& Segment : Slot.AnimTrack.AnimSegments)
        {
            UAnimSequenceBase* Animation = Segment.GetAnimReference();
            if (!IsValid(Animation)) return {};
            Animations.Add(Animation);
        }
    }
    return Animations;
}

bool UWarriorAssetLibrary::EnsureSpellReleaseSection(UAnimMontage* Montage, UAnimSequence* Source, float ReleaseSeconds, bool bAddMissing)
{
    if (!IsProjectCopy(Montage) || !IsValid(Source)
        || Montage->GetSkeleton() != Source->GetSkeleton()
        || Montage->SlotAnimTracks.Num() != 1
        || Montage->SlotAnimTracks[0].SlotName != FAnimSlotGroup::DefaultSlotName
        || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() != 1
        || !Montage->Notifies.IsEmpty()
        || !Montage->bEnableAutoBlendOut
        || Montage->RateScale != 1.f) return false;
    const FAnimSegment& Segment = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0];
    if (Segment.GetAnimReference() != Source || Segment.LoopingCount != 1
        || Segment.StartPos != 0.f
        || Segment.AnimStartTime != 0.f
        || Segment.AnimPlayRate != 1.f
        || !FMath::IsNearlyEqual(Segment.AnimEndTime, Source->GetPlayLength())) return false;
    if (!FMath::IsFinite(ReleaseSeconds) || ReleaseSeconds <= 0.f
        || ReleaseSeconds >= Montage->GetPlayLength()
        || Montage->GetNumSections() == 0
        || Montage->GetSectionName(0) != TEXT("Default")
        || Montage->CompositeSections[0].GetTime() != 0.f) return false;
    const FName Release = AUnitBase::SpellReleaseSection;
    if (bAddMissing && Montage->GetNumSections() == 1
        && Montage->CompositeSections[0].NextSectionName.IsNone())
    {
        Montage->Modify();
        if (Montage->AddAnimCompositeSection(Release, ReleaseSeconds) != 1) return false;
        Montage->PostEditChange();
    }
    return Montage->GetNumSections() == 2
        && Montage->CompositeSections[0].NextSectionName == Release
        && Montage->GetSectionName(1) == Release
        && Montage->CompositeSections[1].NextSectionName.IsNone()
        && FMath::IsNearlyEqual(Montage->CompositeSections[1].GetTime(), ReleaseSeconds);
}

TArray<FTransform> UWarriorAssetLibrary::GetAnimationBoneTrackTransforms(UAnimSequence* Sequence, FName BoneName)
{
    if (!IsValid(Sequence) || BoneName.IsNone()) return {};
    const IAnimationDataModel* Model = Sequence->GetDataModel();
    if (!Model || !Model->IsValidBoneTrackName(BoneName)) return {};
    TArray<FTransform> Transforms;
    Model->GetBoneTrackTransforms(BoneName, Transforms);
    return Transforms;
}

bool UWarriorAssetLibrary::ConfigureSwordMontage(UAnimMontage* Montage, UAnimSequence* Attack, UAnimSequence* Recovery, float RecoveryStartTime)
{
    if (!IsProjectCopy(Montage) || !IsValid(Attack) || !IsValid(Recovery) || !IsValid(Montage->GetSkeleton())) return Fail(TEXT("Sword montage authoring requires a project-owned montage and valid source animations and skeleton / 검 몽타주 작성에는 작업 사본 몽타주와 유효한 원본 애니메이션 및 스켈레톤이 필요합니다"));
    if (Attack->GetSkeleton() != Montage->GetSkeleton() || Recovery->GetSkeleton() != Montage->GetSkeleton()) return Fail(TEXT("Sword montage animations must share its exact skeleton / 검 몽타주 애니메이션은 동일한 스켈레톤을 사용해야 합니다"));
    if (!IsProjectCopy(Montage->GetSkeleton()) && !Montage->GetSkeleton()->ContainsSlotName(FAnimSlotGroup::DefaultSlotName)) return Fail(TEXT("The external sword skeleton must already contain DefaultSlot / 외부 검 스켈레톤에 DefaultSlot이 이미 있어야 합니다"));
    const float AttackLength = Attack->GetPlayLength();
    const float RecoveryLength = Recovery->GetPlayLength();
    if (!FMath::IsFinite(AttackLength) || AttackLength <= 0.f || !FMath::IsFinite(RecoveryLength) || RecoveryLength <= 0.f || Attack->RateScale != 1.f || Recovery->RateScale != 1.f || !FMath::IsFinite(RecoveryStartTime) || RecoveryStartTime < 0.f || RecoveryStartTime >= RecoveryLength) return Fail(TEXT("Sword montage source lengths, rates or recovery start are invalid / 검 몽타주 원본 길이, 재생 속도 또는 회복 시작점이 유효하지 않습니다"));
    if (Montage->SlotAnimTracks.Num() != 1 || Montage->SlotAnimTracks[0].SlotName != FAnimSlotGroup::DefaultSlotName || Montage->CompositeSections.Num() != 1 || Montage->CompositeSections[0].SectionName != TEXT("Default")) return Fail(TEXT("Sword montage authoring requires the single default factory slot and section / 검 몽타주 작성에는 팩토리 기본 슬롯과 섹션 각 하나가 필요합니다"));
    const float ExpectedLength = AttackLength + RecoveryLength - RecoveryStartTime;
    if (!FMath::IsFinite(ExpectedLength) || !Attack->GetSamplingFrameRate().IsValid() || !Recovery->GetSamplingFrameRate().IsValid()) return Fail(TEXT("Sword montage duration or source frame rates are invalid / 검 몽타주 길이 또는 원본 프레임 레이트가 유효하지 않습니다"));
    FAnimSegment AttackSegment;
    AttackSegment.SetAnimReference(Attack, true);
    FAnimSegment RecoverySegment;
    RecoverySegment.SetAnimReference(Recovery, true);
    RecoverySegment.StartPos = AttackLength;
    RecoverySegment.AnimStartTime = RecoveryStartTime;
    Montage->Modify();
    Montage->SlotAnimTracks[0].AnimTrack.AnimSegments = {AttackSegment, RecoverySegment};
    Montage->CompositeSections.Reset();
    FCompositeSection& Section = Montage->CompositeSections.AddDefaulted_GetRef();
    Section.SectionName = TEXT("Default");
    Section.SetTime(0.f);
    Section.NextSectionName = NAME_None;
    Montage->RateScale = 1.f;
    Montage->BlendModeIn = EMontageBlendMode::Standard;
    Montage->BlendModeOut = EMontageBlendMode::Standard;
    Montage->BlendIn.SetBlendTime(0.08f);
    Montage->BlendOut.SetBlendTime(0.12f);
    Montage->BlendOutTriggerTime = -1.f;
    Montage->bEnableAutoBlendOut = true;
    // Update the common sampling rate before quantizing the combined duration into montage frames.
    // 합산 길이를 몽타주 프레임으로 변환하기 전에 공통 샘플링 레이트를 갱신합니다.
    static_cast<UAnimCompositeBase*>(Montage)->UpdateCommonTargetFrameRate();
    Montage->GetController().SetFrameRate(Montage->GetSamplingFrameRate());
    Montage->SetCompositeLength(Montage->CalculateSequenceLength());
    Montage->PostEditChange();
    Montage->MarkPackageDirty();
    return ValidateSwordMontage(Montage, Attack, Recovery, RecoveryStartTime);
}

bool UWarriorAssetLibrary::ValidateSwordMontage(UAnimMontage* Montage, UAnimSequence* Attack, UAnimSequence* Recovery, float RecoveryStartTime)
{
    if (!IsProjectCopy(Montage) || !IsValid(Attack) || !IsValid(Recovery) || !IsValid(Montage->GetSkeleton())) return Fail(TEXT("Sword montage verification requires a project-owned montage and valid source animations and skeleton / 검 몽타주 검증에는 작업 사본 몽타주와 유효한 원본 애니메이션 및 스켈레톤이 필요합니다"));
    if (Attack->GetSkeleton() != Montage->GetSkeleton() || Recovery->GetSkeleton() != Montage->GetSkeleton()) return Fail(TEXT("Sword montage skeleton verification failed / 검 몽타주 스켈레톤 검증 실패"));
    if (!IsProjectCopy(Montage->GetSkeleton()) && !Montage->GetSkeleton()->ContainsSlotName(FAnimSlotGroup::DefaultSlotName)) return Fail(TEXT("The external sword skeleton must already contain DefaultSlot / 외부 검 스켈레톤에 DefaultSlot이 이미 있어야 합니다"));
    const float AttackLength = Attack->GetPlayLength();
    const float RecoveryLength = Recovery->GetPlayLength();
    if (!FMath::IsFinite(AttackLength) || AttackLength <= 0.f || !FMath::IsFinite(RecoveryLength) || RecoveryLength <= 0.f || Attack->RateScale != 1.f || Recovery->RateScale != 1.f || !FMath::IsFinite(RecoveryStartTime) || RecoveryStartTime < 0.f || RecoveryStartTime >= RecoveryLength) return Fail(TEXT("Sword montage source length, rate or recovery start verification failed / 검 몽타주 원본 길이, 재생 속도 또는 회복 시작점 검증 실패"));
    const float ExpectedLength = AttackLength + RecoveryLength - RecoveryStartTime;
    if (Montage->SlotAnimTracks.Num() != 1 || Montage->SlotAnimTracks[0].SlotName != FAnimSlotGroup::DefaultSlotName || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() != 2 || Montage->CompositeSections.Num() != 1 || Montage->CompositeSections[0].SectionName != TEXT("Default") || Montage->CompositeSections[0].GetTime() != 0.f || !Montage->CompositeSections[0].NextSectionName.IsNone()) return Fail(TEXT("Sword montage slot or section verification failed / 검 몽타주 슬롯 또는 섹션 검증 실패"));
    const TArray<FAnimSegment>& Segments = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments;
    if (Segments[0].GetAnimReference() != Attack || Segments[1].GetAnimReference() != Recovery || Segments[0].StartPos != 0.f || Segments[0].AnimStartTime != 0.f || Segments[0].AnimEndTime != AttackLength || Segments[1].StartPos != AttackLength || Segments[1].AnimStartTime != RecoveryStartTime || Segments[1].AnimEndTime != RecoveryLength || Segments[0].AnimPlayRate != 1.f || Segments[1].AnimPlayRate != 1.f || Segments[0].LoopingCount != 1 || Segments[1].LoopingCount != 1) return Fail(TEXT("Sword montage animation segment verification failed / 검 몽타주 애니메이션 구간 검증 실패"));
    if (Montage->BlendModeIn != EMontageBlendMode::Standard || Montage->BlendModeOut != EMontageBlendMode::Standard || !FMath::IsNearlyEqual(Montage->BlendIn.GetBlendTime(), 0.08f, 0.0001f) || !FMath::IsNearlyEqual(Montage->BlendOut.GetBlendTime(), 0.12f, 0.0001f) || Montage->BlendOutTriggerTime != -1.f || !Montage->bEnableAutoBlendOut) return Fail(TEXT("Sword montage blend verification failed / 검 몽타주 블렌드 검증 실패"));
    return FMath::IsFinite(ExpectedLength) && Montage->RateScale == 1.f && Attack->GetSamplingFrameRate().IsValid() && Recovery->GetSamplingFrameRate().IsValid() && Montage->GetCommonTargetFrameRate().IsValid() && FMath::IsNearlyEqual(Montage->GetPlayLength(), ExpectedLength, 0.0001f) && FMath::IsNearlyEqual(Montage->CalculateSequenceLength(), ExpectedLength, 0.0001f);
}

bool UWarriorAssetLibrary::ConnectPostProcessInput(UAnimBlueprint* Blueprint)
{
    UAnimGraphNode_Root* Root = FindOutputNode(Blueprint);
    UEdGraphPin* Result = FindPosePin(Root, EGPD_Input);
    if (!Result || !Result->LinkedTo.IsEmpty()) return false;
    UEdGraph* Graph = Root->GetGraph();
    FGraphNodeCreator<UAnimGraphNode_LinkedInputPose> Creator(*Graph);
    UAnimGraphNode_LinkedInputPose* Input = Creator.CreateNode();
    Input->NodePosX = Root->NodePosX - 320;
    Input->NodePosY = Root->NodePosY;
    Creator.Finalize();
    UEdGraphPin* Output = FindPosePin(Input, EGPD_Output);
    if (!Output || !Graph->GetSchema()->TryCreateConnection(Output, Result))
    {
        Input->DestroyNode();
        return false;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    return Blueprint->Status != BS_Error;
}

bool UWarriorAssetLibrary::ConfigureTimedAttackMontage(UAnimMontage* Montage, UAnimSequence* Draw, UAnimSequence* Release, float DrawStartTime, float DrawEndTime,
    float ReleaseStartTime, float ReleaseEndTime, float DrawDuration, float PlaybackRate)
{
    if (!FMath::IsFinite(PlaybackRate) || PlaybackRate <= 0.f) return Fail(TEXT("Invalid montage playback rate / 몽타주 재생 속도가 유효하지 않습니다"));
    FWarriorTimedAttackMontagePlan Plan;
    if (!BuildTimedAttackMontagePlan(Montage, Draw, Release, DrawStartTime, DrawEndTime, ReleaseStartTime, ReleaseEndTime, DrawDuration, Plan)) return false;
    FAnimSegment DrawSegment;
    DrawSegment.SetAnimReference(Draw, true);
    DrawSegment.AnimStartTime = DrawStartTime;
    DrawSegment.AnimEndTime = DrawEndTime;
    DrawSegment.AnimPlayRate = Plan.DrawPlayRate;
    FAnimSegment ReleaseSegment;
    ReleaseSegment.SetAnimReference(Release, true);
    ReleaseSegment.StartPos = DrawDuration;
    ReleaseSegment.AnimStartTime = ReleaseStartTime;
    ReleaseSegment.AnimEndTime = Plan.ReleaseEndTime;
    if (!FMath::IsNearlyEqual(DrawSegment.GetLength(), DrawDuration, 0.0001f) || !FMath::IsNearlyEqual(ReleaseSegment.GetEndPos(), Plan.Length, 0.0001f)) return Fail(TEXT("Timed attack segment timing cannot represent the requested duration / 시간 조절 공격 구간으로 요청한 시간을 표현할 수 없습니다"));
    // The same sequence may supply both trims; only destination segments and blending are authored.
    // 같은 시퀀스의 서로 다른 구간을 사용할 수 있으며 대상 구간과 블렌딩만 작성합니다.
    Montage->Modify();
    Montage->SlotAnimTracks[0].AnimTrack.AnimSegments = {DrawSegment, ReleaseSegment};
    Montage->RateScale = PlaybackRate;
    Montage->BlendModeIn = EMontageBlendMode::Standard;
    Montage->BlendModeOut = EMontageBlendMode::Standard;
    Montage->BlendIn.SetBlendTime(0.06f / PlaybackRate);
    Montage->BlendOut.SetBlendTime(0.12f / PlaybackRate);
    Montage->BlendOutTriggerTime = -1.f;
    Montage->bEnableAutoBlendOut = true;
    static_cast<UAnimCompositeBase*>(Montage)->UpdateCommonTargetFrameRate();
    Montage->GetController().SetFrameRate(Plan.FrameRate);
    Montage->SetCompositeLength(Plan.Length);
    Montage->PostEditChange();
    Montage->MarkPackageDirty();
    return ValidateTimedAttackMontage(Montage, Draw, Release, DrawStartTime, DrawEndTime, ReleaseStartTime, ReleaseEndTime, DrawDuration, PlaybackRate);
}

bool UWarriorAssetLibrary::ValidateTimedAttackMontage(UAnimMontage* Montage, UAnimSequence* Draw, UAnimSequence* Release, float DrawStartTime, float DrawEndTime,
    float ReleaseStartTime, float ReleaseEndTime, float DrawDuration, float PlaybackRate)
{
    if (!FMath::IsFinite(PlaybackRate) || PlaybackRate <= 0.f) return Fail(TEXT("Invalid montage playback rate / 몽타주 재생 속도가 유효하지 않습니다"));
    FWarriorTimedAttackMontagePlan Plan;
    if (!BuildTimedAttackMontagePlan(Montage, Draw, Release, DrawStartTime, DrawEndTime, ReleaseStartTime, ReleaseEndTime, DrawDuration, Plan)) return false;
    const TArray<FAnimSegment>& Segments = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments;
    if (Segments.Num() != 2) return Fail(TEXT("Timed attack montage must contain exactly two segments / 시간 조절 공격 몽타주는 정확히 두 구간을 포함해야 합니다"));
    if (Segments[0].GetAnimReference() != Draw || Segments[1].GetAnimReference() != Release || Segments[0].StartPos != 0.f || Segments[0].AnimStartTime != DrawStartTime || Segments[0].AnimEndTime != DrawEndTime || Segments[1].StartPos != DrawDuration || Segments[1].AnimStartTime != ReleaseStartTime || Segments[1].AnimEndTime != ReleaseEndTime || Segments[0].AnimPlayRate != Plan.DrawPlayRate || Segments[1].AnimPlayRate != 1.f || Segments[0].LoopingCount != 1 || Segments[1].LoopingCount != 1) return Fail(TEXT("Timed attack animation references, trims, rate or loop count differ / 시간 조절 공격의 원본 참조·구간·배율·반복 횟수가 다릅니다"));
    if (!FMath::IsNearlyEqual(Segments[0].GetLength(), DrawDuration, 0.0001f) || !FMath::IsNearlyEqual(Segments[0].GetEndPos(), Segments[1].StartPos, 0.0001f) || !FMath::IsNearlyEqual(Segments[1].GetEndPos(), Plan.Length, 0.0001f)) return Fail(TEXT("Timed attack segment timing has a gap or unexpected length / 시간 조절 공격 구간 사이에 틈이 있거나 길이가 다릅니다"));
    if (Montage->RateScale != PlaybackRate
        || Montage->BlendModeIn != EMontageBlendMode::Standard
        || Montage->BlendModeOut != EMontageBlendMode::Standard
        || !FMath::IsNearlyEqual(Montage->BlendIn.GetBlendTime(), 0.06f / PlaybackRate, 0.0001f)
        || !FMath::IsNearlyEqual(Montage->BlendOut.GetBlendTime(), 0.12f / PlaybackRate, 0.0001f)
        || Montage->BlendOutTriggerTime != -1.f
        || !Montage->bEnableAutoBlendOut)
    {
        return Fail(TEXT("Timed attack montage blending or playback settings differ / 시간 조절 공격 몽타주의 블렌딩 또는 재생 설정이 다릅니다"));
    }
    if (Montage->GetCommonTargetFrameRate() != Plan.FrameRate || Montage->GetSamplingFrameRate() != Plan.FrameRate || !FMath::IsNearlyEqual(Montage->GetPlayLength(), Plan.Length, 0.0001f) || !FMath::IsNearlyEqual(Montage->CalculateSequenceLength(), Plan.Length, 0.0001f)) return Fail(TEXT("Timed attack montage frame rate or stored length differs / 시간 조절 공격 몽타주의 프레임 레이트 또는 저장 길이가 다릅니다"));
    return true;
}

bool UWarriorAssetLibrary::ConfigureTimedSwordMontage(UAnimMontage* Montage, UAnimSequence* Attack, UAnimSequence* Recovery, float ReleaseTime, float Windup, float RecoveryStart)
{
    FWarriorTimedSwordMontagePlan Plan;
    if (!BuildTimedSwordMontagePlan(Montage, Attack, Recovery, ReleaseTime, Windup, RecoveryStart, Plan)) return false;
    Montage->Modify();
    Montage->SlotAnimTracks[0].AnimTrack.AnimSegments = Plan.Segments;
    Montage->RateScale = 1.f;
    Montage->BlendModeIn = EMontageBlendMode::Standard;
    Montage->BlendModeOut = EMontageBlendMode::Standard;
    Montage->BlendIn.SetBlendTime(0.06f);
    Montage->BlendOut.SetBlendTime(0.12f);
    Montage->BlendOutTriggerTime = -1.f;
    Montage->bEnableAutoBlendOut = true;
    static_cast<UAnimCompositeBase*>(Montage)->UpdateCommonTargetFrameRate();
    Montage->GetController().SetFrameRate(Plan.Timing.FrameRate);
    Montage->SetCompositeLength(Plan.Timing.Length);
    Montage->PostEditChange();
    Montage->MarkPackageDirty();
    return ValidateTimedSwordMontage(Montage, Attack, Recovery, ReleaseTime, Windup, RecoveryStart);
}

bool UWarriorAssetLibrary::ValidateTimedSwordMontage(UAnimMontage* Montage, UAnimSequence* Attack, UAnimSequence* Recovery, float ReleaseTime, float Windup, float RecoveryStart)
{
    FWarriorTimedSwordMontagePlan Plan;
    if (!BuildTimedSwordMontagePlan(Montage, Attack, Recovery, ReleaseTime, Windup, RecoveryStart, Plan)) return false;
    const TArray<FAnimSegment>& Segments = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments;
    if (Segments.Num() != Plan.Segments.Num()) return Fail(TEXT("Timed sword montage must contain exactly three segments / 시간 조절 검 몽타주는 정확히 세 구간을 포함해야 합니다"));
    for (int32 Index = 0; Index < Segments.Num(); ++Index)
    {
        const FAnimSegment& Actual = Segments[Index];
        const FAnimSegment& Expected = Plan.Segments[Index];
        if (Actual.GetAnimReference() != Expected.GetAnimReference() || Actual.StartPos != Expected.StartPos || Actual.AnimStartTime != Expected.AnimStartTime || Actual.AnimEndTime != Expected.AnimEndTime || Actual.AnimPlayRate != Expected.AnimPlayRate || Actual.LoopingCount != 1 || !FMath::IsNearlyEqual(Actual.GetEndPos(), Expected.GetEndPos(), 0.0001f))
        {
            UE_LOG(LogWarriorAssetLibrary, Error, TEXT("Timed sword segment mismatch / 시간 조절 검 구간 불일치: Montage=%s Index=%d Actual{Source=%s Start=%.9g TrimStart=%.9g TrimEnd=%.9g Rate=%.9g Loops=%d End=%.9g} Expected{Source=%s Start=%.9g TrimStart=%.9g TrimEnd=%.9g Rate=%.9g Loops=%d End=%.9g}"), *GetPathNameSafe(Montage), Index, *GetPathNameSafe(Actual.GetAnimReference()), Actual.StartPos, Actual.AnimStartTime, Actual.AnimEndTime, Actual.AnimPlayRate, Actual.LoopingCount, Actual.GetEndPos(), *GetPathNameSafe(Expected.GetAnimReference()), Expected.StartPos, Expected.AnimStartTime, Expected.AnimEndTime, Expected.AnimPlayRate, Expected.LoopingCount, Expected.GetEndPos());
            return Fail(TEXT("Timed sword references, trims, rates or continuity differ / 시간 조절 검의 원본 참조·구간·배율·연속성이 다릅니다"));
        }
    }
    if (Montage->RateScale != 1.f || Montage->BlendModeIn != EMontageBlendMode::Standard || Montage->BlendModeOut != EMontageBlendMode::Standard || !FMath::IsNearlyEqual(Montage->BlendIn.GetBlendTime(), 0.06f, 0.0001f) || !FMath::IsNearlyEqual(Montage->BlendOut.GetBlendTime(), 0.12f, 0.0001f) || Montage->BlendOutTriggerTime != -1.f || !Montage->bEnableAutoBlendOut) return Fail(TEXT("Timed sword montage blending or playback settings differ / 시간 조절 검 몽타주의 블렌딩 또는 재생 설정이 다릅니다"));
    if (Montage->GetCommonTargetFrameRate() != Plan.Timing.FrameRate || Montage->GetSamplingFrameRate() != Plan.Timing.FrameRate || !FMath::IsNearlyEqual(Montage->GetPlayLength(), Plan.Timing.Length, 0.0001f) || !FMath::IsNearlyEqual(Montage->CalculateSequenceLength(), Plan.Timing.Length, 0.0001f)) return Fail(TEXT("Timed sword montage frame rate or stored length differs / 시간 조절 검 몽타주의 프레임 레이트 또는 저장 길이가 다릅니다"));
    return true;
}

bool UWarriorAssetLibrary::IsOutputSlotConnected(UAnimBlueprint* Blueprint, FName SlotName)
{
    UAnimGraphNode_Root* Root = FindOutputNode(Blueprint);
    if (!Root || SlotName.IsNone()) return false;
    TArray<const UEdGraphNode*> Pending = {Root};
    TSet<const UEdGraphNode*> Visited;
    while (!Pending.IsEmpty())
    {
        const UEdGraphNode* Node = Pending.Pop(EAllowShrinking::No);
        if (!Node || Visited.Contains(Node)) continue;
        Visited.Add(Node);
        if (const UAnimGraphNode_Slot* Slot = Cast<UAnimGraphNode_Slot>(Node); Slot && Slot->Node.SlotName == SlotName) return true;
        for (const UEdGraphPin* Pin : Node->Pins)
        {
            if (!Pin || Pin->Direction != EGPD_Input || !UAnimationGraphSchema::IsPosePin(Pin->PinType)) continue;
            for (const UEdGraphPin* Source : Pin->LinkedTo)
            {
                if (Source) Pending.Add(Source->GetOwningNode());
            }
        }
    }
    return false;
}

bool UWarriorAssetLibrary::EnsureOutputSlot(UAnimBlueprint* Blueprint, FName SlotName)
{
    if (!IsProjectCopy(Blueprint) || !IsValid(Blueprint->TargetSkeleton) || SlotName.IsNone()) return Fail(TEXT("Output slot changes require a project-owned AnimBlueprint and valid skeleton / 슬롯 변경에는 작업 사본 AnimBlueprint와 유효한 스켈레톤이 필요합니다"));
    if (!IsProjectCopy(Blueprint->TargetSkeleton) && !Blueprint->TargetSkeleton->ContainsSlotName(SlotName)) return Fail(TEXT("Output slots must already exist on an external skeleton / 외부 스켈레톤에는 출력 슬롯이 이미 있어야 합니다"));
    if (!ValidateExternalSkeletonSlots({Blueprint}, Blueprint->TargetSkeleton, false)) return false;
    if (IsOutputSlotConnected(Blueprint, SlotName)) return true;
    if (GetAnimationSlotNames(Blueprint).Contains(SlotName)) return Fail(TEXT("An unconnected matching slot already exists; preserve it for explicit repair / 연결되지 않은 동일 슬롯이 있어 명시적 수정을 위해 보존합니다"));
    UAnimGraphNode_Root* Root = FindOutputNode(Blueprint);
    UEdGraphPin* ResultPin = FindPosePin(Root, EGPD_Input);
    if (!ResultPin || ResultPin->LinkedTo.Num() > 1) return Fail(TEXT("The main AnimGraph output has no unambiguous pose input / 기본 AnimGraph 출력의 포즈 입력을 확인할 수 없습니다"));
    UEdGraph* Graph = Root->GetGraph();
    const UEdGraphSchema* Schema = Graph->GetSchema();
    UEdGraphPin* PreviousSource = ResultPin->LinkedTo.IsEmpty() ? nullptr : ResultPin->LinkedTo[0];
    Blueprint->Modify();
    Graph->Modify();
    Root->Modify();
    FGraphNodeCreator<UAnimGraphNode_Slot> Creator(*Graph);
    UAnimGraphNode_Slot* Slot = Creator.CreateNode();
    Slot->Node.SlotName = SlotName;
    Slot->NodePosX = Root->NodePosX - 220;
    Slot->NodePosY = Root->NodePosY;
    Creator.Finalize();
    UEdGraphPin* SlotInput = FindPosePin(Slot, EGPD_Input);
    UEdGraphPin* SlotOutput = FindPosePin(Slot, EGPD_Output);
    if (PreviousSource) Schema->BreakSinglePinLink(PreviousSource, ResultPin);
    const bool bConnected = SlotInput && SlotOutput && (!PreviousSource || Schema->TryCreateConnection(PreviousSource, SlotInput)) && Schema->TryCreateConnection(SlotOutput, ResultPin);
    if (!bConnected)
    {
        Slot->DestroyNode();
        if (PreviousSource) Schema->TryCreateConnection(PreviousSource, ResultPin);
        return Fail(TEXT("Could not insert the montage slot; restored the original pose connection / 몽타주 슬롯 삽입 실패로 원래 포즈 연결을 복구했습니다"));
    }
    if (IsProjectCopy(Blueprint->TargetSkeleton) && !Blueprint->TargetSkeleton->ContainsSlotName(SlotName))
    {
        Blueprint->TargetSkeleton->Modify();
        Blueprint->TargetSkeleton->RegisterSlotNode(SlotName);
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    return Blueprint->Status != BS_Error && IsOutputSlotConnected(Blueprint, SlotName);
}

bool UWarriorAssetLibrary::RemoveLegacyFootIK(UAnimBlueprint* Blueprint)
{
    if (!IsProjectCopy(Blueprint)) return Fail(TEXT("Foot IK removal requires a project-owned AnimBlueprint copy / Foot IK 제거에는 AnimBlueprint 작업 사본이 필요합니다"));
    const FString LegacyRigPath(TEXT("/Game/Characters/Mannequins/Rigs/CR_Mannequin_FootIK.CR_Mannequin_FootIK_C"));
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    TArray<UAnimGraphNode_ControlRig*> LegacyNodes;
    for (UEdGraph* Graph : Graphs)
    {
        const UAnimationGraphSchema* Schema = Graph ? Cast<UAnimationGraphSchema>(Graph->GetSchema()) : nullptr;
        if (!Schema) continue;
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            UAnimGraphNode_ControlRig* RigNode = Cast<UAnimGraphNode_ControlRig>(Node);
            const UClass* RigClass = RigNode ? RigNode->Node.GetControlRigAssetReference().GetBlueprintClass().Get() : nullptr;
            if (!RigClass || RigClass->GetPathName() != LegacyRigPath) continue;
            UEdGraphPin* Input = FindPosePin(RigNode, EGPD_Input);
            UEdGraphPin* Output = FindPosePin(RigNode, EGPD_Output);
            if (!Input || !Output || Input->LinkedTo.Num() != 1 || Output->LinkedTo.Num() != 1) return Fail(TEXT("Legacy Foot IK has an ambiguous pose connection; preserved the graph / 기존 Foot IK 포즈 연결이 명확하지 않아 그래프를 보존합니다"));
            UEdGraphPin* Source = Input->LinkedTo[0];
            UEdGraphPin* Destination = Output->LinkedTo[0];
            if (!Source || !Destination || Source->LinkedTo.Num() != 1 || Destination->LinkedTo.Num() != 1 || !Schema->ArePinsCompatible(Source, Destination, nullptr)) return Fail(TEXT("Legacy Foot IK cannot be bypassed without changing other pose links / 다른 포즈 연결 변경 없이 기존 Foot IK를 우회할 수 없습니다"));
            LegacyNodes.Add(RigNode);
        }
    }
    if (LegacyNodes.IsEmpty()) return true;
    TArray<FName> ConnectedSlots;
    for (FName SlotName : GetAnimationSlotNames(Blueprint))
    {
        if (IsOutputSlotConnected(Blueprint, SlotName)) ConnectedSlots.Add(SlotName);
    }
    Blueprint->Modify();
    for (UAnimGraphNode_ControlRig* RigNode : LegacyNodes)
    {
        UEdGraph* Graph = RigNode->GetGraph();
        const UEdGraphSchema* Schema = Graph->GetSchema();
        UEdGraphPin* Input = FindPosePin(RigNode, EGPD_Input);
        UEdGraphPin* Output = FindPosePin(RigNode, EGPD_Output);
        UEdGraphPin* Source = Input->LinkedTo[0];
        UEdGraphPin* Destination = Output->LinkedTo[0];
        Graph->Modify();
        RigNode->Modify();
        // Bypass only the verified template rig, preserving the existing locomotion and montage slot chain.
        // 확인된 템플릿 리그만 우회하며 기존 이동 및 몽타주 슬롯 연결을 보존합니다.
        if (!Schema->TryCreateConnection(Source, Destination))
        {
            Schema->TryCreateConnection(Source, Input);
            Schema->TryCreateConnection(Output, Destination);
            return Fail(TEXT("Could not bypass the legacy Foot IK pose connection / 기존 Foot IK 포즈 연결 우회에 실패했습니다"));
        }
        FBlueprintEditorUtils::RemoveNode(Blueprint, RigNode, true);
        Graph->NotifyGraphChanged();
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    for (FName SlotName : ConnectedSlots)
    {
        if (!IsOutputSlotConnected(Blueprint, SlotName)) return Fail(TEXT("The existing montage slot connection was not preserved / 기존 몽타주 슬롯 연결이 보존되지 않았습니다"));
    }
    return Blueprint->Status != BS_Error;
}
