using UnrealBuildTool;

public class GrassCloudShaders : ModuleRules
{
    public GrassCloudShaders(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.NoPCHs;
        PublicDependencyModuleNames.Add("Core");
        PrivateDependencyModuleNames.AddRange(new[] { "Projects", "RenderCore", "RHI" });
        RuntimeDependencies.Add("$(PluginDir)/CloudLab-LICENSE.txt", StagedFileType.NonUFS);
    }
}
