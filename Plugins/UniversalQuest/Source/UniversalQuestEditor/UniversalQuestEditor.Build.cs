using UnrealBuildTool;

public class UniversalQuestEditor : ModuleRules
{
    /** @param Target 当前构建环境。编辑器工具不参与游戏目标。 */
    public UniversalQuestEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "GameplayTags", "UniversalGameEvents", "UniversalGameCore", "UniversalQuest", "UnrealEd", "Slate", "SlateCore", "PropertyEditor", "InputCore", "GraphEditor", "ToolMenus", "AssetTools", "UniversalGameEventsEditor" });
    }
}
