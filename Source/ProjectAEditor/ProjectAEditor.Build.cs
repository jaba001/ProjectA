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
			"InputCore",
			"IKRig",
			"IKRigEditor",
			"NavigationSystem",
			"Niagara",
			"NiagaraEditor",
			"NetCore",
			"Json",
			"JsonUtilities",
			"Kismet",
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
			"ToolMenus",
			"UMG",
			"UMGEditor",
			"UnrealEd"
		});
	}
}
