#include "GrassBatchComponent.h"
#include "GrassModel.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "InstancedStaticMeshSceneProxyDesc.h"
#include "RenderUtils.h"
#include "SceneInterface.h"
#include "SceneViewExtension.h"
#include "StaticMeshResources.h"
#include "UnrealEngine.h"

// UE includes the view's LOD factor in the GPU screen test. It can
// differ from the projection alone on zoom and wide displays.
// Share a single view hook. Only the grass batches in this world receive the
// scalar, and UE uploads it only on change. No instance buffer gets rewritten.
class FGrassLodViews final : public FSceneViewExtensionBase
{
public:
    FGrassLodViews(const FAutoRegister& AutoRegister):FSceneViewExtensionBase(AutoRegister){}
    TArray<TWeakObjectPtr<UGrassBatchComponent>> Batches;

    virtual void SetupView(FSceneViewFamily& Family,FSceneView& View) override
    {
        if(!IsInGameThread() || View.bIsSceneCapture || View.bIsReflectionCapture ||
           (Family.Views.Num() && Family.Views[0]!=&View))return;
        const float Factor=GetCachedScalabilityCVars().StaticMeshLODDistanceScale*View.LODDistanceFactor;
        for(auto& Weak:Batches)
        {
            auto* Group=Weak.Get();
            if(!Group || !Group->GetWorld() || Group->GetWorld()->Scene!=Family.Scene)continue;
            // Match the proxy already in the scene. A new scale takes
            // effect when UE recreates the proxy, even across a CVar change.
            const float Scale=Group->ActiveScale();
            Group->SetCustomPrimitiveDataFloat(1,Scale>0 ? Factor/Scale : 0.f);
        }
    }
};

void UGrassBatchComponent::OnRegister()
{
    Super::OnRegister();
    const UWorld* World=GetWorld();
    if(!FApp::CanEverRender() || !World || (!World->IsGameWorld() && World->WorldType!=EWorldType::Editor))return;
    static TWeakPtr<FGrassLodViews,ESPMode::ThreadSafe> Shared;
    LodViews=Shared.Pin();
    if(!LodViews)
    {
        LodViews=FSceneViewExtensions::NewExtension<FGrassLodViews>();
        Shared=LodViews;
    }
    LodViews->Batches.AddUnique(this);
}

void UGrassBatchComponent::OnUnregister()
{
    if(LodViews)
    {
        LodViews->Batches.RemoveSwap(this);
        LodViews.Reset();
    }
    DrawScale.Store(0.f);
    Super::OnUnregister();
}

float UGrassBatchComponent::GpuScale() const
{
    const auto* World=GetWorld();
    const UStaticMesh* Mesh=GetStaticMesh();
    if(!LodViews || !bUseGpuLodSelection || !Mesh || !World || (!World->IsGameWorld() && World->WorldType!=EWorldType::Editor) ||
       !World->Scene ||
       !UseGPUScene(World->Scene->GetShaderPlatform()))return 0.f;
#if WITH_EDITOR
    if(Mesh->IsCompiling())return 0.f;
#endif
    const auto* Data=Mesh->GetRenderData();
    if(!Data || Data->LODResources.Num()!=GrassModel::LevelCount ||
       Data->LODResources[0].GetNumTexCoords()!=7 || Mesh->HasValidNaniteData())return 0.f;
    static const auto* Enabled=IConsoleManager::Get().FindConsoleVariable(TEXT("r.InstancedStaticMeshes.GpuLod"));
    static const auto* Cull=IConsoleManager::Get().FindConsoleVariable(TEXT("r.CullInstances"));
    static const auto* Detail=IConsoleManager::Get().FindConsoleVariable(TEXT("foliage.LODDistanceScale"));
    if(!Enabled || !Enabled->GetInt() || !Cull || !Cull->GetInt())return 0.f;

    // GPU selection uses the wind-padded box diagonal, unlike HISM's unpadded
    // sphere. Restore the artist's distance convention at a normal game FOV.
    const double Extent=Mesh->GetBounds().BoxExtent.Size();
    return Extent>UE_SMALL_NUMBER ? float(GetLODDistanceScale()*ReferenceScale*
        Data->Bounds.SphereRadius/Extent)*(Detail?Detail->GetFloat():1.f) : 0.f;
}

FPrimitiveSceneProxy* UGrassBatchComponent::CreateStaticMeshSceneProxy(Nanite::FMaterialAudit& Audit,bool NaniteMesh)
{
    const float Scale=NaniteMesh ? 0.f : GpuScale();
    DrawScale.Store(Scale);
    if(Scale<=0)return Super::CreateStaticMeshSceneProxy(Audit,NaniteMesh);
    GetOrCreateInstanceDataSceneProxy();
    FInstancedStaticMeshSceneProxyDesc Desc(this);
    Desc.InstanceLODDistanceScale=Scale;
    return ::new FInstancedStaticMeshSceneProxy(Desc,GetWorld()->GetFeatureLevel());
}
