// Copyright 2026 ue-mcp. All Rights Reserved.

using UnrealBuildTool;

public class UE_MCP_Studio : ModuleRules
{
	public UE_MCP_Studio(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"Slate",
			"SlateCore",
			"UnrealEd",
			"LevelEditor",
			"ToolMenus",
			"WorkspaceMenuStructure",
			"WebBrowser",
			"Projects",
			"Json",
			"HTTP",
			"InputCore",
			"ApplicationCore",
			"ContentBrowser",
			"GraphEditor",
			"Kismet",
			"UMG",
			"RenderCore",
		});
	}
}
