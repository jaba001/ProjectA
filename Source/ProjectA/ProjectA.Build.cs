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
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ITEM_PASSIVES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/WEAPON_ACTIVES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/WEAPON_LOADOUTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_DROPS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_DROP_RATES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ARMORS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/STARTING_OUTFITS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ITEM_RARITY_PROBABILITIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_SHOP_RARITIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_SHOP_RULES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/SKILL_BALANCE.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/SKILL_RARITY_PROBABILITIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/SKILL_STATUS_EFFECTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ENCOUNTER_POOL.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_STATS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_SPAWN_PROBABILITIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_ENCOUNTERS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_QUEST_WEIGHTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/PVE_DIFFICULTIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/PVE_HEALTH_CURVE.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/PVP_DUMMIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWNS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_SQUADS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_SQUAD_SCALING.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_ENEMY_STATUSES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_EFFECTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_CLASSES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_CONSTRAINTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_DIALOGUES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_ENCOUNTERS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/DRAGON_TRIALS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/COMPANIONS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/FIREARMS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/INN_GUESTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/INN_MEALS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/INN_SERVICES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ITEM_HIT_RULES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_ITEM_EFFECTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_REVIEW_MOTIONS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/MONSTER_REVIEW_SKILLS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/ROBOTS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/NOON_DUELS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_STORIES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_ENCOUNTER_OPTIONS.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/TOWN_AI_RULES.csv", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/DataCatalogs/SKILL_COOLDOWNS.csv", StagedFileType.UFS);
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

		PrivateDependencyModuleNames.AddRange(new string[] { "AssetRegistry", "ApplicationCore", "AnimationCore", "Json" });
        PublicDependencyModuleNames.Add("DeveloperSettings");
        PublicDependencyModuleNames.Add("HairStrandsCore");
        PrivateDependencyModuleNames.Add("RenderCore");
        PrivateDependencyModuleNames.Add("RHI");
        PrivateDependencyModuleNames.Add("AsyncLoadingScreen");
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
    }
}
