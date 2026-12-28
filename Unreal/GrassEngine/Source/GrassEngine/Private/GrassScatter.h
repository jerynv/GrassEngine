#pragma once
#include "GrassBlend.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"

// Shared by the fixed meadow and the bounded set of moving ground cells.
namespace GrassScatter
{
struct FBatch
{
    TArray<FTransform> Transforms;
    TArray<float> Parameters;
    FVector MinScale=FVector(UE_BIG_NUMBER),MaxScale=FVector::ZeroVector;

    void Install(UHierarchicalInstancedStaticMeshComponent* Component, UStaticMesh* Mesh, float Distance, float DetailScale, bool CastShadows) const
    {
        const bool AutoBuild=Component->bAutoRebuildTreeOnInstanceChanges;
        Component->bAutoRebuildTreeOnInstanceChanges=false;
        Component->ClearInstances();
        Component->SetStaticMesh(Mesh);
        Component->SetCastShadow(CastShadows);
        Component->SetLODDistanceScale(DetailScale);
        Component->SetNumCustomDataFloats(2);
        GrassBlend::Range(*Component,Distance);
        if (Mesh && !Transforms.IsEmpty())
        {
            // The tree builds asynchronously. Its bounding scale is already
            // known here, so never wait for its completion on the game thread.
            GrassBlend::Profile(*Component,(MinScale+MaxScale)*.5);
            Component->AddInstances(Transforms,false,false,false);
            if (!Component->IsAsyncBuilding())
            {
                // The range overload is hidden by HISM's single-row override.
                static_cast<UInstancedStaticMeshComponent*>(Component)->SetCustomData(
                    0,Transforms.Num()-1,Parameters,false);
            }
            else
            {
                // Let HISM invalidate an in-flight tree rebuild.
                for(int32 I=0; I<Transforms.Num(); ++I)
                    Component->SetCustomData(I,MakeArrayView(Parameters.GetData()+2*I,2),false);
            }
        }
        Component->bAutoRebuildTreeOnInstanceChanges=AutoBuild;
        Component->BuildTreeIfOutdated(true,true);
        Component->MarkRenderStateDirty();
    }
};
}
