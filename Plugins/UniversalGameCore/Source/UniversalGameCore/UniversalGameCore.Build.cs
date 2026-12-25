using UnrealBuildTool;

public class UniversalGameCore : ModuleRules
{
    /** 构建当前模块或目标。@param Target UBT 传入的目标平台与编译配置。 */
    public UniversalGameCore(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "EnhancedInput", "InputCore", "GameplayTags" });
    }
}
