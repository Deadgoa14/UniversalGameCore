using UnrealBuildTool;

/** 编辑器工具仅依赖同插件的运行时模块，游戏目标不编译此模块。 */
public class UniversalHotUpdateEditor : ModuleRules
{
    /** @param Target 当前编辑器构建的目标平台与配置。 */
    public UniversalHotUpdateEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "UniversalHotUpdate" });
    }
}
