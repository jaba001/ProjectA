#include "MonsterAssetLibrary.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimMontage.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "AnimationGraphSchema.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_Slot.h"
#include "BlendSpaceController.h"
#include "BlendSpaceScriptingLibrary.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Unit/EnemyUnit.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNodeUtils.h"
#include "EdGraph/EdGraphPin.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Unit/MonsterAnimInstance.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogMonsterAssetLibrary, Log, All);

bool UMonsterAssetLibrary::EnsureMonsterMotion(UAnimMontage* Montage, UAnimSequence* Source, float Speed, float Split, float EndSpeed, float Release, bool bWrite)
{
    if (!IsValid(Montage) || !IsValid(Source)
        || !Montage->GetOutermost()->GetName().StartsWith(TEXT("/Game/User_JeHoon/"))
        || !Montage->GetName().StartsWith(TEXT("AM_Monster"))
        || Montage->GetSkeleton() != Source->GetSkeleton()
        || Montage->SlotAnimTracks.Num() != 1
        || Montage->SlotAnimTracks[0].SlotName != FAnimSlotGroup::DefaultSlotName
        || !Montage->Notifies.IsEmpty()
        || !FMath::IsFinite(Speed) || Speed <= 0.f
        || !FMath::IsFinite(EndSpeed) || EndSpeed <= 0.f
        || !FMath::IsFinite(Split) || Split < 0.f
        || Split >= Source->GetPlayLength()
        || !FMath::IsFinite(Release) || Release < 0.f
        || !FMath::IsFinite(Source->RateScale) || Source->RateScale <= 0.f) return false;
    // A segment also plays at the source's own rate, so real seconds divide by both.
    // 구간은 원본 자체의 배율로도 재생되므로 실제 시간은 두 배율로 나눕니다.
    const float Rate = Source->RateScale;
    const int32 Count = Split > 0.f ? 2 : 1;
    const float End = Source->GetPlayLength();
    const float Duration = Count == 1 ? End / (Speed * Rate) : Split / (Speed * Rate) + (End - Split) / (EndSpeed * Rate);
    if (Release >= Duration) return false;
    TArray<FAnimSegment>& Segments = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments;
    if (bWrite)
    {
        Montage->Modify();
        Segments.Reset();
        for (int32 Index = 0; Index < Count; ++Index)
        {
            FAnimSegment& Segment = Segments.AddDefaulted_GetRef();
            Segment.SetAnimReference(Source, true);
            Segment.StartPos = Index == 0 ? 0.f : Split / (Speed * Rate);
            Segment.AnimStartTime = Index == 0 ? 0.f : Split;
            Segment.AnimEndTime = Index + 1 == Count ? End : Split;
            Segment.AnimPlayRate = Index == 0 ? Speed : EndSpeed;
        }
        Montage->CompositeSections.Reset();
        FCompositeSection& Section = Montage->CompositeSections.AddDefaulted_GetRef();
        Section.SectionName = TEXT("Default");
        Section.SetTime(0.f);
        Montage->RateScale = 1.f;
        Montage->BlendIn.SetBlendTime(FMath::Min(0.08f, Duration * 0.12f));
        Montage->BlendOut.SetBlendTime(FMath::Min(0.12f, Duration * 0.16f));
        Montage->BlendOutTriggerTime = -1.f;
        Montage->bEnableAutoBlendOut = true;
        static_cast<UAnimCompositeBase*>(Montage)->UpdateCommonTargetFrameRate();
        Montage->GetController().SetFrameRate(Montage->GetSamplingFrameRate());
        Montage->SetCompositeLength(Montage->CalculateSequenceLength());
        if (Release > 0.f && Montage->AddAnimCompositeSection(AUnitBase::SpellReleaseSection, Release) != 1) return false;
        Montage->PostEditChange();
        Montage->MarkPackageDirty();
    }
    if (Segments.Num() != Count || !Montage->bEnableAutoBlendOut
        || Montage->RateScale != 1.f
        || !FMath::IsNearlyEqual(Montage->GetPlayLength(), Duration, 0.035f)
        || Montage->GetNumSections() != (Release > 0.f ? 2 : 1)
        || Montage->GetSectionName(0) != TEXT("Default")
        || Montage->CompositeSections[0].GetTime() != 0.f
        || !Montage->CompositeSections.Last().NextSectionName.IsNone()) return false;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FAnimSegment& Segment = Segments[Index];
        if (Segment.GetAnimReference() != Source || Segment.LoopingCount != 1
            || !FMath::IsNearlyEqual(Segment.StartPos, Index == 0 ? 0.f : Split / (Speed * Rate))
            || !FMath::IsNearlyEqual(Segment.AnimStartTime, Index == 0 ? 0.f : Split)
            || !FMath::IsNearlyEqual(Segment.AnimEndTime, Index + 1 == Count ? End : Split)
            || !FMath::IsNearlyEqual(Segment.AnimPlayRate, Index == 0 ? Speed : EndSpeed)) return false;
    }
    return Release == 0.f || (Montage->GetSectionName(1) == AUnitBase::SpellReleaseSection
        && Montage->CompositeSections[0].NextSectionName == AUnitBase::SpellReleaseSection
        && FMath::IsNearlyEqual(Montage->CompositeSections[1].GetTime(), Release));
}

bool UMonsterAssetLibrary::ValidateMonsterMontage(UAnimMontage* Montage, UAnimSequence* Source)
{
    if (!IsValid(Montage) || !IsValid(Source) || !Montage->GetOutermost()->GetName().StartsWith(TEXT("/Game/User_JeHoon/")) || Montage->GetSkeleton() != Source->GetSkeleton()) return false;
    if (Montage->SlotAnimTracks.Num() != 1 || Montage->SlotAnimTracks[0].SlotName != FAnimSlotGroup::DefaultSlotName || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() != 1 || Montage->CompositeSections.Num() != 1 || !Montage->Notifies.IsEmpty()) return false;
    const FAnimSegment& Segment = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0];
    const FCompositeSection& Section = Montage->CompositeSections[0];
    return Segment.GetAnimReference() == Source && FMath::IsNearlyZero(Segment.StartPos) && FMath::IsNearlyZero(Segment.AnimStartTime) && FMath::IsNearlyEqual(Segment.AnimEndTime, Source->GetPlayLength()) && FMath::IsNearlyEqual(Segment.AnimPlayRate, 1.f) && Segment.LoopingCount == 1 && Section.SectionName == TEXT("Default") && FMath::IsNearlyZero(Section.GetTime()) && Section.NextSectionName.IsNone() && FMath::IsNearlyEqual(Montage->RateScale, 1.f) && FMath::IsNearlyEqual(Montage->GetPlayLength(), Source->GetPlayLength()) && Montage->bEnableAutoBlendOut;
}

namespace
{
    const FName AuthorKey(TEXT("ProjectA.MonsterAuthoring"));
    const TCHAR* BlendSpaceOwner = TEXT("BlendSpace1D.v1");
    const TCHAR* BlueprintOwner = TEXT("LocomotionAnimBlueprint.v1");

    bool IsProjectAsset(const UObject* Asset)
    {
        return IsValid(Asset) && Asset->GetOutermost()->GetName().StartsWith(TEXT("/Game/User_JeHoon/"));
    }

    bool HasOwner(const UObject* Asset, const TCHAR* Owner)
    {
        return IsProjectAsset(Asset) && Asset->GetOutermost()->GetMetaData().GetValue(Asset, AuthorKey) == Owner;
    }

    bool ReportMonsterAssetFailure(const TCHAR* Reason)
    {
        UE_LOG(LogMonsterAssetLibrary, Error, TEXT("%s"), Reason);
        return false;
    }

    bool ValidBlendSpaceInputs(UBlendSpace1D* BlendSpace, UAnimSequence* Idle, UAnimSequence* Walk, UAnimSequence* Run, float WalkSpeed, float RunSpeed)
    {
        if (!IsProjectAsset(BlendSpace) || !IsValid(Idle) || !IsValid(Walk) || !IsValid(Run) || !IsValid(Idle->GetSkeleton())) return false;
        if (!FMath::IsFinite(WalkSpeed) || !FMath::IsFinite(RunSpeed) || WalkSpeed <= UE_KINDA_SMALL_NUMBER || RunSpeed - WalkSpeed <= UE_KINDA_SMALL_NUMBER) return false;
        if (Walk->GetSkeleton() != Idle->GetSkeleton() || Run->GetSkeleton() != Idle->GetSkeleton() || (BlendSpace->GetSkeleton() && BlendSpace->GetSkeleton() != Idle->GetSkeleton())) return false;
        for (const UAnimSequence* Sequence : {Idle, Walk, Run})
        {
            if (!FMath::IsFinite(Sequence->GetPlayLength()) || Sequence->GetPlayLength() <= 0.f || Sequence->GetAdditiveAnimType() != AAT_None) return false;
        }
        return true;
    }

    bool CheckBlendSpace(UBlendSpace1D* BlendSpace, UAnimSequence* Idle, UAnimSequence* Walk, UAnimSequence* Run, float WalkSpeed, float RunSpeed)
    {
        if (!ValidBlendSpaceInputs(BlendSpace, Idle, Walk, Run, WalkSpeed, RunSpeed) || BlendSpace->GetSkeleton() != Idle->GetSkeleton()) return false;
        const FBlendParameter& Axis = BlendSpace->GetBlendParameter(0);
        if (Axis.DisplayName != TEXT("GroundSpeed") || !FMath::IsNearlyZero(Axis.Min) || !FMath::IsNearlyEqual(Axis.Max, RunSpeed) || Axis.GridNum != 8 || Axis.bSnapToGrid || Axis.bWrapInput) return false;
        const TArray<FBlendSample>& Samples = BlendSpace->GetBlendSamples();
        if (Samples.Num() != 3) return false;
        const UAnimSequence* Sequences[] = {Idle, Walk, Run};
        const float Speeds[] = {0.f, WalkSpeed, RunSpeed};
        for (int32 Index = 0; Index < 3; ++Index)
        {
            const FBlendSample& Sample = Samples[Index];
            if (!Sample.bIsValid || Sample.Animation != Sequences[Index] || !Sample.SampleValue.Equals(FVector(Speeds[Index], 0.f, 0.f), 0.001) || !FMath::IsNearlyEqual(Sample.RateScale, 1.f)) return false;
        }
        return true;
    }

    UAnimGraphNode_Root* FindRoot(UAnimBlueprint* Blueprint)
    {
        if (!IsValid(Blueprint)) return nullptr;
        TArray<UEdGraph*> Graphs;
        Blueprint->GetAllGraphs(Graphs);
        UAnimGraphNode_Root* Result = nullptr;
        for (UEdGraph* Graph : Graphs)
        {
            if (!Graph || Graph->GetFName() != TEXT("AnimGraph") || !Cast<UAnimationGraphSchema>(Graph->GetSchema())) continue;
            for (UEdGraphNode* Node : Graph->Nodes)
            {
                if (UAnimGraphNode_Root* Root = Cast<UAnimGraphNode_Root>(Node))
                {
                    if (Result) return nullptr;
                    Result = Root;
                }
            }
        }
        return Result;
    }

    UEdGraphPin* PosePin(UEdGraphNode* Node, EEdGraphPinDirection Direction)
    {
        if (!Node) return nullptr;
        for (UEdGraphPin* Pin : Node->Pins)
        {
            if (Pin && Pin->Direction == Direction && UAnimationGraphSchema::IsPosePin(Pin->PinType)) return Pin;
        }
        return nullptr;
    }

    bool LinkedPair(const UEdGraphPin* Output, const UEdGraphPin* Input)
    {
        return Output && Input && Output->Direction == EGPD_Output && Input->Direction == EGPD_Input && Input->LinkedTo.Num() == 1 && Input->LinkedTo[0] == Output && Output->LinkedTo.Num() == 1 && Output->LinkedTo[0] == Input;
    }

    bool ValidBlueprintInputs(UAnimBlueprint* Blueprint, UBlendSpace* BlendSpace, FName SlotName, bool bReportErrors = false)
    {
        const TCHAR* Reason = nullptr;
        if (!IsProjectAsset(Blueprint)) Reason = TEXT("Monster AnimBlueprint destination must belong to /Game/User_JeHoon/ / 몬스터 AnimBlueprint 대상은 프로젝트 전용 경로에 있어야 합니다");
        else if (!IsValid(Blueprint->ParentClass) || !Blueprint->ParentClass->IsChildOf(UMonsterAnimInstance::StaticClass())) Reason = TEXT("Monster AnimBlueprint parent must derive from MonsterAnimInstance / 몬스터 AnimBlueprint 부모는 MonsterAnimInstance를 상속해야 합니다");
        else if (!IsValid(Blueprint->TargetSkeleton)) Reason = TEXT("Monster AnimBlueprint target skeleton is missing / 몬스터 AnimBlueprint 대상 스켈레톤이 없습니다");
        else if (!IsValid(BlendSpace) || Blueprint->TargetSkeleton != BlendSpace->GetSkeleton()) Reason = TEXT("Monster AnimBlueprint and BlendSpace skeletons differ / 몬스터 AnimBlueprint와 BlendSpace 스켈레톤이 다릅니다");
        else if (SlotName.IsNone()) Reason = TEXT("Monster AnimBlueprint slot name is empty / 몬스터 AnimBlueprint 슬롯 이름이 없습니다");
        else if (!Blueprint->TargetSkeleton->ContainsSlotName(SlotName))
        {
            // UE routes a missing DefaultSlot through DefaultGroup, including deterministic cook paths.
            // UE는 결정적 쿠킹 경로에서도 미등록 DefaultSlot을 DefaultGroup으로 처리합니다.
            if (SlotName != FAnimSlotGroup::DefaultSlotName) Reason = TEXT("Custom monster slots must already exist on the original skeleton / 사용자 정의 몬스터 슬롯은 원본 스켈레톤에 이미 있어야 합니다");
            else if (Blueprint->TargetSkeleton->GetSlotGroupName(SlotName) != FAnimSlotGroup::DefaultGroupName) Reason = TEXT("Missing DefaultSlot must resolve to the engine DefaultGroup / 미등록 DefaultSlot은 엔진 DefaultGroup으로 해석되어야 합니다");
        }
        return !Reason || (bReportErrors && ReportMonsterAssetFailure(Reason));
    }

    bool CheckBlueprint(UAnimBlueprint* Blueprint, UBlendSpace* BlendSpace, FName SlotName)
    {
        if (!ValidBlueprintInputs(Blueprint, BlendSpace, SlotName) || !Blueprint->IsUpToDate()) return false;
        UAnimGraphNode_Root* Root = FindRoot(Blueprint);
        if (!Root || Root->GetGraph()->Nodes.Num() != 4) return false;
        UAnimGraphNode_BlendSpacePlayer* Player = nullptr;
        UAnimGraphNode_Slot* Slot = nullptr;
        UK2Node_VariableGet* Speed = nullptr;
        for (UEdGraphNode* Node : Root->GetGraph()->Nodes)
        {
            if (UAnimGraphNode_BlendSpacePlayer* PlayerNode = Cast<UAnimGraphNode_BlendSpacePlayer>(Node)) Player = PlayerNode;
            else if (UAnimGraphNode_Slot* SlotNode = Cast<UAnimGraphNode_Slot>(Node)) Slot = SlotNode;
            else if (UK2Node_VariableGet* SpeedNode = Cast<UK2Node_VariableGet>(Node)) Speed = SpeedNode;
        }
        if (!Player || !Slot || !Speed || Player->Node.GetBlendSpace() != BlendSpace || !Player->Node.IsLooping() || Slot->Node.SlotName != SlotName || Speed->GetVarName() != GET_MEMBER_NAME_CHECKED(UMonsterAnimInstance, GroundSpeed) || !Speed->VariableReference.IsSelfContext()) return false;
        const UMonsterAnimInstance* Defaults = Blueprint->GeneratedClass ? Cast<UMonsterAnimInstance>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
        return Defaults && Defaults->RootMotionMode == ERootMotionMode::IgnoreRootMotion && LinkedPair(Speed->GetValuePin(), Player->FindPin(TEXT("X"), EGPD_Input)) && LinkedPair(PosePin(Player, EGPD_Output), PosePin(Slot, EGPD_Input)) && LinkedPair(PosePin(Slot, EGPD_Output), PosePin(Root, EGPD_Input));
    }
}

FCombatRoundSkill UMonsterAssetLibrary::GetResolvedMonsterSkill(USkillDefinitionDataAsset* SkillAsset)
{
    FCombatRoundSkill Resolved;
    FText Error;
    if (!IsValid(SkillAsset) || !SkillAsset->ResolveRoundSkill(Resolved, Error))
    {
        UE_LOG(LogMonsterAssetLibrary, Error, TEXT("Cannot resolve monster skill %s: %s / 몬스터 스킬을 해석할 수 없습니다"), *GetPathNameSafe(SkillAsset), *Error.ToString());
        return FCombatRoundSkill();
    }
    return Resolved;
}

bool UMonsterAssetLibrary::ValidateMonsterSkill(USkillDefinitionDataAsset* SkillAsset)
{
    FCombatRoundSkill Resolved;
    FText Error;
    return IsValid(SkillAsset) && SkillAsset->ResolveRoundSkill(Resolved, Error);
}

bool UMonsterAssetLibrary::BakeMonsterInPlace(UAnimSequence* Source, UAnimSequence* Target, FName Bone, bool bKeepX, bool bCreate)
{
    if (!IsValid(Source)
        || !IsProjectAsset(Target)
        || Target == Source
        || Target->GetSkeleton() != Source->GetSkeleton()
        || !Target->GetName().EndsWith(TEXT("_MonsterInPlace"))
        || !FMath::IsNearlyEqual(Target->GetPlayLength(), Source->GetPlayLength())) return false;
    const IAnimationDataModel* Model = Source->GetDataModel();
    const IAnimationDataModel* Result = Target->GetDataModel();
    if (!Model || !Result
        || !Model->IsValidBoneTrackName(Bone)
        || !Result->IsValidBoneTrackName(Bone)
        || Model->GetNumberOfKeys() != Result->GetNumberOfKeys()) return false;
    TArray<FTransform> Keys;
    Model->GetBoneTrackTransforms(Bone, Keys);
    if (Keys.IsEmpty()) return false;
    TArray<FVector> Positions;
    TArray<FQuat> Rotations;
    TArray<FVector> Scales;
    for (FTransform& Key : Keys)
    {
        const FVector P = Key.GetTranslation();
        Key.SetTranslation(FVector(bKeepX ? P.X : 0.0, 0.0, P.Z));
        if (!bCreate) continue;
        Positions.Add(Key.GetTranslation());
        Rotations.Add(Key.GetRotation());
        Scales.Add(Key.GetScale3D());
    }
    if (bCreate && !Target->GetController().SetBoneTrackKeys(Bone, Positions, Rotations, Scales, false)) return false;
    TArray<FTransform> Baked;
    Result->GetBoneTrackTransforms(Bone, Baked);
    if (Baked.Num() != Keys.Num()) return false;
    for (int32 Index = 0; Index < Keys.Num(); ++Index)
    {
        if (!Keys[Index].Equals(Baked[Index], 0.001)) return false;
    }
    return true;
}

bool UMonsterAssetLibrary::EnsureMonsterPart(UBlueprint* Blueprint, UObject* Part, FName Name, FName Socket, const FTransform& Offset, bool bCreate,
    UAnimSequence* Animation, bool bCast, bool bAmmo)
{
    if (!IsProjectAsset(Blueprint)
        || !Blueprint->SimpleConstructionScript
        || !Blueprint->GeneratedClass
        || !IsValid(Part)
        || Name.IsNone()) return false;
    const AEnemyUnit* Unit = Cast<AEnemyUnit>(Blueprint->GeneratedClass->GetDefaultObject());
    const USkeletalMeshComponent* Body = Unit ? Unit->GetMesh() : nullptr;
    if (!Body || !Body->GetSkeletalMeshAsset()) return false;
    USkeletalMesh* Skin = Cast<USkeletalMesh>(Part);
    UStaticMesh* Prop = Cast<UStaticMesh>(Part);
    // Shells share the body pose. Weapons use a socket or bone and keep their own skeleton.
    // 등껍질은 몸의 자세를 공유하고 무기는 독립된 골격을 유지하면서 소켓이나 본을 따라갑니다.
    if (!Skin && !Prop) return false;
    if (bCast && !Animation) return false;
    if (bAmmo && Socket.IsNone()) return false;
    if (Animation && (!Skin
        || Socket.IsNone()
        || Animation->GetSkeleton() != Skin->GetSkeleton())) return false;
    if (!Offset.IsValid() || Offset.GetScale3D().GetMin() <= 0.f) return false;
    if (Socket.IsNone())
    {
        if (!Skin || Skin->GetSkeleton() != Body->GetSkeletalMeshAsset()->GetSkeleton()) return false;
    }
    else if (!Body->DoesSocketExist(Socket)) return false;
    USimpleConstructionScript* Script = Blueprint->SimpleConstructionScript;
    USCS_Node* Node = Script->FindSCSNode(Name);
    if (bCreate)
    {
        const bool bNew = !Node;
        UClass* ComponentClass = Skin ? USkeletalMeshComponent::StaticClass() : UStaticMeshComponent::StaticClass();
        Blueprint->Modify();
        if (bNew) Node = Script->CreateNode(ComponentClass, Name);
        if (!Node) return false;
        UMeshComponent* Piece = Cast<UMeshComponent>(Node->ComponentTemplate);
        if (!Piece
            || !Piece->IsA(ComponentClass)
            || (!bNew && !Piece->ComponentHasTag(TEXT("MonsterPart")))) return false;
        Node->Modify();
        Piece->Modify();
        Piece->SetRelativeTransform(Offset);
        if (Skin)
        {
            USkeletalMeshComponent* Component = CastChecked<USkeletalMeshComponent>(Piece);
            Component->SetSkeletalMeshAsset(Skin);
            if (Animation) Component->OverrideAnimationData(Animation, !bCast, !bCast, 0.f, 1.f);
        }
        else CastChecked<UStaticMeshComponent>(Piece)->SetStaticMesh(Prop);
        Node->AttachToName = Socket;
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCanEverAffectNavigation(false);
        Piece->ComponentTags.AddUnique(TEXT("MonsterPart"));
        Piece->ComponentTags.Remove(TEXT("MonsterCast"));
        Piece->ComponentTags.Remove(TEXT("MonsterAmmo"));
        if (bCast) Piece->ComponentTags.Add(TEXT("MonsterCast"));
        if (bAmmo) Piece->ComponentTags.Add(TEXT("MonsterAmmo"));
        Piece->SetVisibility(!bAmmo);
        if (bNew) Script->AddNode(Node);
        Node->SetParent(Body);
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
        return Blueprint->Status != BS_Error;
    }
    const UMeshComponent* Piece = Node ? Cast<UMeshComponent>(Node->ComponentTemplate) : nullptr;
    if (!Piece
        || !Node->bIsParentComponentNative
        || Node->ParentComponentOrVariableName != Body->GetFName()
        || Node->AttachToName != Socket
        || !Piece->GetRelativeTransform().Equals(Offset, 0.001f)
        || !Piece->ComponentHasTag(TEXT("MonsterPart"))
        || Piece->ComponentHasTag(TEXT("MonsterCast")) != bCast
        || Piece->ComponentHasTag(TEXT("MonsterAmmo")) != bAmmo
        || Piece->GetCollisionEnabled() != ECollisionEnabled::NoCollision) return false;
    if (Skin)
    {
        const USkeletalMeshComponent* Component = Cast<USkeletalMeshComponent>(Piece);
        if (!Component || Component->GetSkeletalMeshAsset() != Skin) return false;
        return !Animation || (Component->GetAnimationMode() == EAnimationMode::AnimationSingleNode
            && Component->AnimationData.AnimToPlay == Animation
            && Component->AnimationData.bSavedLooping == !bCast
            && Component->AnimationData.bSavedPlaying == !bCast);
    }
    const UStaticMeshComponent* Component = Cast<UStaticMeshComponent>(Piece);
    return Component && Component->GetStaticMesh() == Prop;
}

bool UMonsterAssetLibrary::ConfigureMonsterBlendSpace(UBlendSpace1D* BlendSpace, UAnimSequence* Idle, UAnimSequence* Walk, UAnimSequence* Run, float WalkSpeed, float RunSpeed, bool bReplaceSamples)
{
    if (!ValidBlendSpaceInputs(BlendSpace, Idle, Walk, Run, WalkSpeed, RunSpeed)) return ReportMonsterAssetFailure(TEXT("Monster BlendSpace requires a project destination, matching skeletons, nonadditive sequences and increasing finite speeds / 몬스터 BlendSpace에는 프로젝트 대상과 일치하는 스켈레톤, 일반 시퀀스, 증가하는 유한 속도가 필요합니다"));
    const bool bOwned = HasOwner(BlendSpace, BlendSpaceOwner);
    if (bOwned && CheckBlendSpace(BlendSpace, Idle, Walk, Run, WalkSpeed, RunSpeed)) return true;
    if (bOwned && !bReplaceSamples) return ReportMonsterAssetFailure(TEXT("The saved monster BlendSpace differs / 기존 몬스터 이동 표본을 보존합니다"));
    if (!bOwned && (BlendSpace->GetOutermost()->GetMetaData().HasValue(BlendSpace, AuthorKey)
        || !BlendSpace->GetBlendSamples().IsEmpty())) return ReportMonsterAssetFailure(TEXT("Only a new empty monster BlendSpace may be configured / 새로운 빈 몬스터 BlendSpace만 구성할 수 있습니다"));
    UBlendSpaceController* Controller = UBlendSpaceScriptingLibrary::GetController(BlendSpace);
    const FBlendParameter PreviousAxis = BlendSpace->GetBlendParameter(0);
    if (!Controller || !PreviousAxis.IsValidAxis()) return ReportMonsterAssetFailure(TEXT("The monster BlendSpace requires an editable axis / 몬스터 BlendSpace에 편집 가능한 축이 필요합니다"));
    USkeleton* PreviousSkeleton = BlendSpace->GetSkeleton();
    const TArray<FBlendSample> PreviousSamples = BlendSpace->GetBlendSamples();
    const auto RestoreBlendSpace = [&]()
    {
        Controller->ClearSamples(false);
        Controller->SetAxisParameter(0, PreviousAxis, false);
        BlendSpace->SetSkeleton(PreviousSkeleton);
        for (const FBlendSample& Sample : PreviousSamples) Controller->AddSample(Sample, false);
        BlendSpace->ValidateSampleData();
        BlendSpace->PostEditChange();
        BlendSpace->ResampleData();
    };
    BlendSpace->Modify();
    if (bOwned) Controller->ClearSamples(false);
    BlendSpace->SetSkeleton(Idle->GetSkeleton());
    FBlendParameter Axis;
    Axis.DisplayName = TEXT("GroundSpeed");
    Axis.Max = RunSpeed;
    Axis.GridNum = 8;
    if (!Controller->SetAxisParameter(0, Axis, false))
    {
        RestoreBlendSpace();
        return ReportMonsterAssetFailure(TEXT("Could not set the monster BlendSpace axis / 몬스터 BlendSpace 축을 설정할 수 없습니다"));
    }
    if (Controller->AddAnimationSample(Idle, FVector::ZeroVector, false) == INDEX_NONE
        || Controller->AddAnimationSample(Walk, FVector(WalkSpeed, 0.f, 0.f), false) == INDEX_NONE
        || Controller->AddAnimationSample(Run, FVector(RunSpeed, 0.f, 0.f), false) == INDEX_NONE)
    {
        RestoreBlendSpace();
        return ReportMonsterAssetFailure(TEXT("Could not add the monster locomotion samples; restored previous samples / 몬스터 이동 표본 추가에 실패하여 이전 표본을 복구했습니다"));
    }
    BlendSpace->ValidateSampleData();
    BlendSpace->PostEditChange();
    BlendSpace->ResampleData();
    if (!CheckBlendSpace(BlendSpace, Idle, Walk, Run, WalkSpeed, RunSpeed))
    {
        RestoreBlendSpace();
        return ReportMonsterAssetFailure(TEXT("Authored monster BlendSpace validation failed; restored previous samples / 작성된 몬스터 BlendSpace 검증에 실패하여 이전 표본을 복구했습니다"));
    }
    BlendSpace->GetOutermost()->GetMetaData().SetValue(BlendSpace, AuthorKey, BlendSpaceOwner);
    BlendSpace->MarkPackageDirty();
    return true;
}

bool UMonsterAssetLibrary::ValidateMonsterBlendSpace(UBlendSpace1D* BlendSpace, UAnimSequence* Idle, UAnimSequence* Walk, UAnimSequence* Run, float WalkSpeed, float RunSpeed)
{
    return HasOwner(BlendSpace, BlendSpaceOwner) && CheckBlendSpace(BlendSpace, Idle, Walk, Run, WalkSpeed, RunSpeed);
}

bool UMonsterAssetLibrary::ConfigureLocomotionAnimBlueprint(UAnimBlueprint* Blueprint, UBlendSpace* BlendSpace, FName SlotName)
{
    if (!ValidBlueprintInputs(Blueprint, BlendSpace, SlotName, true)) return false;
    if (HasOwner(Blueprint, BlueprintOwner)) return CheckBlueprint(Blueprint, BlendSpace, SlotName) || ReportMonsterAssetFailure(TEXT("The saved monster graph differs; preserve it for explicit repair / 저장된 몬스터 그래프가 달라 명시적 수정을 위해 보존합니다"));
    UAnimGraphNode_Root* Root = FindRoot(Blueprint);
    UEdGraphPin* ResultPin = PosePin(Root, EGPD_Input);
    if (Blueprint->GetOutermost()->GetMetaData().HasValue(Blueprint, AuthorKey) || !Root || Root->GetGraph()->Nodes.Num() != 1 || !ResultPin || !ResultPin->LinkedTo.IsEmpty()) return ReportMonsterAssetFailure(TEXT("Only a new empty project AnimGraph may be configured / 새로운 빈 프로젝트 AnimGraph만 구성할 수 있습니다"));
    UEdGraph* Graph = Root->GetGraph();
    const UEdGraphSchema* Schema = Graph->GetSchema();
    Blueprint->Modify();
    Graph->Modify();
    Root->Modify();
    FGraphNodeCreator<UAnimGraphNode_BlendSpacePlayer> PlayerCreator(*Graph);
    UAnimGraphNode_BlendSpacePlayer* Player = PlayerCreator.CreateNode();
    Player->Node.SetBlendSpace(BlendSpace);
    Player->NodePosX = Root->NodePosX - 440;
    Player->NodePosY = Root->NodePosY;
    PlayerCreator.Finalize();
    FGraphNodeCreator<UAnimGraphNode_Slot> SlotCreator(*Graph);
    UAnimGraphNode_Slot* Slot = SlotCreator.CreateNode();
    Slot->Node.SlotName = SlotName;
    Slot->NodePosX = Root->NodePosX - 220;
    Slot->NodePosY = Root->NodePosY;
    SlotCreator.Finalize();
    FGraphNodeCreator<UK2Node_VariableGet> SpeedCreator(*Graph);
    UK2Node_VariableGet* Speed = SpeedCreator.CreateNode();
    Speed->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UMonsterAnimInstance, GroundSpeed));
    Speed->NodePosX = Root->NodePosX - 660;
    Speed->NodePosY = Root->NodePosY + 120;
    SpeedCreator.Finalize();
    UEdGraphPin* SpeedOutput = Speed->GetValuePin();
    UEdGraphPin* SpeedInput = Player->FindPin(TEXT("X"), EGPD_Input);
    UEdGraphPin* PlayerOutput = PosePin(Player, EGPD_Output);
    UEdGraphPin* SlotInput = PosePin(Slot, EGPD_Input);
    UEdGraphPin* SlotOutput = PosePin(Slot, EGPD_Output);
    const bool bConnected = SpeedOutput && SpeedInput && PlayerOutput && SlotInput && SlotOutput && Schema->TryCreateConnection(SpeedOutput, SpeedInput) && Schema->TryCreateConnection(PlayerOutput, SlotInput) && Schema->TryCreateConnection(SlotOutput, ResultPin);
    if (!bConnected)
    {
        Player->DestroyNode();
        Slot->DestroyNode();
        Speed->DestroyNode();
        return ReportMonsterAssetFailure(TEXT("Could not connect the monster graph; restored its empty root / 몬스터 그래프 연결에 실패하여 빈 최종 포즈를 복구했습니다"));
    }
    // UE may register DefaultSlot in memory during compilation; original skeleton packages are never saved here.
    // UE는 컴파일 중 DefaultSlot을 메모리에 등록할 수 있으며 여기서는 원본 스켈레톤 패키지를 저장하지 않습니다.
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    if (!CheckBlueprint(Blueprint, BlendSpace, SlotName))
    {
        Player->DestroyNode();
        Slot->DestroyNode();
        Speed->DestroyNode();
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
        FKismetEditorUtilities::CompileBlueprint(Blueprint);
        return ReportMonsterAssetFailure(TEXT("Authored monster graph validation failed; restored its empty root / 작성된 몬스터 그래프 검증에 실패하여 빈 최종 포즈를 복구했습니다"));
    }
    Blueprint->GetOutermost()->GetMetaData().SetValue(Blueprint, AuthorKey, BlueprintOwner);
    Blueprint->MarkPackageDirty();
    return true;
}

bool UMonsterAssetLibrary::ValidateLocomotionAnimBlueprint(UAnimBlueprint* Blueprint, UBlendSpace* BlendSpace, FName SlotName)
{
    return HasOwner(Blueprint, BlueprintOwner) && CheckBlueprint(Blueprint, BlendSpace, SlotName);
}
