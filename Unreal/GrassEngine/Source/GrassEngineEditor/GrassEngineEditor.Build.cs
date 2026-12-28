using UnrealBuildTool;

public class GrassEngineEditor : ModuleRules
{
    public GrassEngineEditor(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.NoPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "GrassEngine" });
        PrivateDependencyModuleNames.AddRange(new[] { "AssetRegistry", "ImageCore", "MeshDescription", "StaticMeshDescription", "UnrealEd" });
    }
}
