#include "Modules/ModuleManager.h"
#include "GrassBlend.h"
#include "GrassField.h"
#include "InstancedStaticMeshDelegates.h"

class FGrassEngineModule final : public IModuleInterface
{
    FDelegateHandle TreeReady;

    // Existing maps may register before their mesh or instance tree is ready.
    // Use UE's completed scale range without polling or forcing a synchronous build.
    static void Refresh(UHierarchicalInstancedStaticMeshComponent* Group,bool)
    {
        if(!IsInGameThread() || !Group || !Group->GetInstanceCount())return;
        const auto* Field=Cast<AGrassField>(Group->GetOwner());
        if(Field && (Group==Field->Grass.Get() || Group==Field->SeedHeads.Get()))
            GrassBlend::Profile(*Group,Group->GetAverageScale());
    }

public:
    void StartupModule() override
    {
        TreeReady=FHierarchicalInstancedStaticMeshDelegates::OnTreeBuilt.AddStatic(&Refresh);
    }

    void ShutdownModule() override
    {
        FHierarchicalInstancedStaticMeshDelegates::OnTreeBuilt.Remove(TreeReady);
    }
};

IMPLEMENT_MODULE(FGrassEngineModule, GrassEngine)
