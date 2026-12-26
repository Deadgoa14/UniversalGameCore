using UnrealBuildTool;

public class UniversalGameEventsEditor : ModuleRules
{
    /** @param Target 当前构建环境。编辑器工具不参与游戏目标。 */
    public UniversalGameEventsEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "GameplayTags", "UniversalGameCore", "UniversalGameEvents", "UniversalGameCoreEditor", "UnrealEd", "Slate", "SlateCore", "PropertyEditor", "InputCore", "GraphEditor", "ToolMenus", "AssetTools" });
    }
}
