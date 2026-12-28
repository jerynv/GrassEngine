#pragma once
#include "CoreMinimal.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "GrassBatchComponent.generated.h"

// Keep the hierarchy for placement, queries and the renderer fallback. With
// GPU Scene the base instancer can cull each tuft for the current eye.
UCLASS()
class UGrassBatchComponent : public UHierarchicalInstancedStaticMeshComponent
{
    GENERATED_BODY()
public:
    // Match the existing projected cut distances at an 80-degree lens.
    static constexpr float ReferenceScale=80.f/90.f;
    float GpuScale() const;
    float ActiveScale() const { return DrawScale.Load(); }

protected:
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual FPrimitiveSceneProxy* CreateStaticMeshSceneProxy(Nanite::FMaterialAudit& Audit,bool NaniteMesh) override;

private:
    TAtomic<float> DrawScale{0.f};
    TSharedPtr<class FGrassLodViews, ESPMode::ThreadSafe> LodViews;
};
