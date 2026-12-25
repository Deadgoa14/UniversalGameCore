using UnrealBuildTool;

/** Signed game data updates with fallback. */
public class UniversalHotUpdate : ModuleRules
{
    /** @param Target 当前宿主的构建平台与目标类型。 */
    public UniversalHotUpdate(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "UniversalGameData" });
        PrivateDependencyModuleNames.AddRange(new[] { "HTTP", "Json" });
        AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenSSL");
    }
}
