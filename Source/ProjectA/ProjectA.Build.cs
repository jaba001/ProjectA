// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ProjectA : ModuleRules
{
	public ProjectA(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        // Stage the authored catalog at the same project-relative path for packaged reads.
        // 패키지에서도 같은 프로젝트 상대 경로로 읽도록 원본 카탈로그를 포함합니다.
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ITEM_DESIGN_DRAFT.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ARMOR_ASSETS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ITEM_RARITY_PROBABILITIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/SKILL_BALANCE.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/SKILL_RARITY_PROBABILITIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/SKILL_STATUS_EFFECTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ENCOUNTER_POOL.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/POTIONS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_STATS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_SPAWN_PROBABILITIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_ENCOUNTERS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/PVE_DIFFICULTIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/PVE_HEALTH_CURVE.csv", StagedFileType.UFS);
        // Load native localization before the startup loading screen, including packaged games.
        // 패키지에서도 시작 로딩 화면 이전에 기본 현지화 리소스를 읽을 수 있게 포함합니다.
        RuntimeDependencies.Add("$(ProjectDir)/Content/User_JeHoon/Localization/Game/Game.locmeta", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/Content/User_JeHoon/Localization/Game/ko/Game.locres", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/Content/User_JeHoon/Localization/Game/en/Game.locres", StagedFileType.UFS);
        // Ship the upstream license with the loading screen plugin in packaged games.
        // 패키지 게임에도 로딩 화면 플러그인의 원본 라이선스를 동봉합니다.
        RuntimeDependencies.Add("$(ProjectDir)/Plugins/AsyncLoadingScreen/LICENSE", StagedFileType.NonUFS);

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"NavigationSystem",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"CascadeRuntime",
			"Niagara",
			"UMG",
		    "CommonUI",
			"CommonInput",
            "Slate",
            "SlateCore",
            "Paper2D",
            "GameplayAbilities",
		    "GameplayTags",
			"GameplayTasks"
        });

		PrivateDependencyModuleNames.AddRange(new string[] { "AssetRegistry", "ApplicationCore" });
        PublicDependencyModuleNames.Add("DeveloperSettings");
        // Read the loading screen settings only when collecting editor cook dependencies.
        // 에디터의 쿠킹 의존성 수집에서만 로딩 화면 설정을 참조합니다.
        if (Target.bBuildEditor) PrivateDependencyModuleNames.Add("AsyncLoadingScreen");
        PublicDependencyModuleNames.Add("OnlineSubsystem");
        bool bSteamDevelopment = Target.Platform == UnrealTargetPlatform.Win64 && Target.Configuration != UnrealTargetConfiguration.Shipping && Target.Configuration != UnrealTargetConfiguration.Test;
        PublicDefinitions.Add("PROJECTA_WITH_STEAM_DEV=" + (bSteamDevelopment ? "1" : "0"));
        if (bSteamDevelopment)
        {
            PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystemSteam", "SteamSockets" });
        }

		PublicIncludePaths.AddRange(new string[] {
			"ProjectA",
		});


        // Uncomment if you are using Slate UI
        // PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

    }
}
