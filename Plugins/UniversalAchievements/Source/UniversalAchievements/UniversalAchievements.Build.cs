using UnrealBuildTool;

/** Account-local achievements and optional online provider. */
public class UniversalAchievements : ModuleRules
{
    /** @param Target 当前宿主的构建平台与目标类型。 */
    public UniversalAchievements(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings" });
        PrivateDependencyModuleNames.AddRange(new[] { "OnlineSubsystem", "OnlineSubsystemUtils" });
        
    }
}
