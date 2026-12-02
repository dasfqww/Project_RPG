using UnrealBuildTool;

public class RPGFieldWaterAudio : ModuleRules
{
    public RPGFieldWaterAudio(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.Add("Water");
    }
}
