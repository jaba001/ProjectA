// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ProjectAEditor : ModuleRules
{
	public ProjectAEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"ProjectA"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"AnimationBlueprintLibrary",
			"AnimGraph",
			"AnimGraphRuntime",
			"ApplicationCore",
			"AssetRegistry",
			"AssetTools",
			"AudioMixer",
			"BlueprintGraph",
			"CascadeRuntime",
			"CommonUI",
			"ControlRig",
			"ControlRigDeveloper",
			"GameplayAbilities",
			"GameplayTags",
			"HairStrandsCore",
			"InputCore",
			"IKRig",
			"IKRigEditor",
			"Niagara",
			"NiagaraEditor",
			"Json",
			"KismetCompiler",
			"MeshDescription",
			"SkeletalMeshDescription",
			"StaticMeshDescription",
			"PhysicsUtilities",
			"RenderCore",
			"RHI",
			"SlateNullRenderer",
			"Slate",
			"SlateCore",
			"UMG",
			"UMGEditor",
			"UnrealEd"
		});
	}
}
