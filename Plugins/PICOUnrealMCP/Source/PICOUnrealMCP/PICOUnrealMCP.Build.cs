// Copyright 2024 PICO Inc. All Rights Reserved.

using UnrealBuildTool;

public class PICOUnrealMCP : ModuleRules
{
	public PICOUnrealMCP(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[] {
				"Core",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[] {
				"AndroidRuntimeSettings",
				"AssetRegistry",
				"BlueprintGraph",
				"CoreUObject",
				"Engine",
				"EnhancedInput",
				"InputBlueprintNodes",
				"InputCore",
				"Json",
				"KismetCompiler",
				"ModelContextProtocol",
				"ModelContextProtocolEngine",
				"Projects",
				"SettingsEditor",
				"Sockets",
				"ToolsetRegistry",
				"UnrealEd",
				"XRBase",
			}
		);

		if (Target.bBuildEditor && Target.Platform == UnrealTargetPlatform.Win64)
		{
			PrivateDependencyModuleNames.Add("LiveCoding");
		}
	}
}
