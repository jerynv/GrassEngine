using UnrealBuildTool;

public class GrassEngine : ModuleRules
{
    public GrassEngine(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.NoPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ProceduralMeshComponent" });
        PrivateDependencyModuleNames.AddRange(new[] { "InputCore", "PhysicsCore", "Chaos", "RenderCore", "RHI", "GrassCloudShaders" });
        if (target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("ImageCore");
        }
    }
}
