using UnrealBuildTool;
using EpicGames.Core;

public class UniversalGameStarter : ModuleRules
{
    /** 构建当前模块或目标。@param Target UBT 传入的目标平台与编译配置。 */
    public UniversalGameStarter(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UniversalGameCore", "UniversalGameUI", "EnhancedInput", "InputCore", "UniversalGameEvents","UniversalInteraction","UniversalDialogue","UniversalQuest","UMG","CommonUI","CommonInput","DeveloperSettings","Slate","SlateCore", "GameplayTags" });
        // Only the sample host wires optional gameplay modules into its own character and menus.
        var Project = JsonObject.Read(Target.ProjectFile!);
        foreach (var Feature in new[] { "UniversalGameData", "UniversalAchievements", "UniversalHotUpdate" })
        {
            bool Enabled = false;
            foreach (var Plugin in Project.GetObjectArrayField("Plugins"))
                if (Plugin.GetStringField("Name") == Feature)
                    Enabled = Plugin.GetBoolField("Enabled");
            if (Enabled) PrivateDependencyModuleNames.Add(Feature);
            PrivateDefinitions.Add("STARTER_WITH_" + Feature.ToUpperInvariant() + "=" + (Enabled ? "1" : "0"));
        }
    }
}
