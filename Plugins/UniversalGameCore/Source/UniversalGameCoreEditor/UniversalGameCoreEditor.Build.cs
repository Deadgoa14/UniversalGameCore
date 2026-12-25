using UnrealBuildTool;

/** 编辑器工具仅依赖同插件的运行时模块，游戏目标不编译此模块。 */
public class UniversalGameCoreEditor : ModuleRules
{
    /** @param Target 当前编辑器构建的目标平台与配置。 */
    public UniversalGameCoreEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "UniversalGameCore", "UnrealEd", "PropertyEditor", "Slate", "SlateCore", "Localization", "Projects", "Json", "InputCore" });
    }
}
