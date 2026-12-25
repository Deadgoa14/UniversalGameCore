using UnrealBuildTool;

public class StarterPoolDemo : ModuleRules
{
    /** 构建当前模块或目标。@param Target UBT 传入的目标平台与编译配置。 */
    public StarterPoolDemo(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "UniversalActorPool" });
    }
}
