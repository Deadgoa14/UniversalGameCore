using UnrealBuildTool;

public class UniversalGameStarterEditorTarget : TargetRules
{
    /** 构建当前模块或目标。@param Target UBT 传入的目标平台与编译配置。 */
    public UniversalGameStarterEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("UniversalGameStarter");
        ExtraModuleNames.Add("StarterTools");
    }
}
