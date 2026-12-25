using UnrealBuildTool;

/** Typed data tables and validated balance overrides. */
public class UniversalGameData : ModuleRules
{
    /** @param Target 当前宿主的构建平台与目标类型。 */
    public UniversalGameData(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings" });
        
        
    }
}
