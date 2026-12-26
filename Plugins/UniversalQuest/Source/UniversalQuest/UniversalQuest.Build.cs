using UnrealBuildTool;

public class UniversalQuest : ModuleRules
{
    /** @param Target 当前构建环境。编辑器工具不参与游戏目标。 */
    public UniversalQuest(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "GameplayTags", "UniversalGameEvents", "UniversalGameCore", "Json", "JsonUtilities" });
    }
}
