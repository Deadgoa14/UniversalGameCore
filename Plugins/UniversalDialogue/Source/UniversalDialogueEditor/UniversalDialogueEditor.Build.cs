using UnrealBuildTool;

public class UniversalDialogueEditor : ModuleRules
{
    /** @param Target 当前构建环境。编辑器工具不参与游戏目标。 */
    public UniversalDialogueEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "GameplayTags", "UniversalGameEvents", "UniversalGameCore", "UniversalDialogue", "UnrealEd", "Slate", "SlateCore", "PropertyEditor", "InputCore", "GraphEditor", "ToolMenus", "AssetTools", "UniversalGameEventsEditor" });
    }
}
