using UnrealBuildTool;
public class StarterTools : ModuleRules
{
    /** 构建当前模块或目标。@param Target UBT 传入的目标平台与编译配置。 */
    public StarterTools(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "UniversalGameEvents", "UniversalInteraction", "UniversalDialogue", "UniversalQuest", "Core","CoreUObject","Engine","UnrealEd","InputCore","EnhancedInput","AssetRegistry","GameplayTags"});
    }
}
