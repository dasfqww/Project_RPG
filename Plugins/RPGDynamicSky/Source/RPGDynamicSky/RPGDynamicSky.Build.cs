using UnrealBuildTool;

public class RPGDynamicSky : ModuleRules
{
	public RPGDynamicSky(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[] { "NetCore", "Projects", "RenderCore", "Niagara" });
	}
}
