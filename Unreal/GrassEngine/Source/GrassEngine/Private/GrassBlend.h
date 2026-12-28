#pragma once
#include "CoreMinimal.h"
#include "GrassModel.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "StaticMeshResources.h"

namespace GrassBlend
{
using FGroup=UHierarchicalInstancedStaticMeshComponent;

// Match the HISM vertex factory. The public mesh bounds include extra room
// for wind, but UE 5.8 chooses a detail level with the render-data sphere
// and the midpoint of the component's per-axis instance scale range.
inline float ProjectionRadius(const FGroup& Group,FVector Average,float Detail)
{
    const UStaticMesh* Mesh=Group.GetStaticMesh();
    if(!Mesh || Average.IsNearlyZero())return 0.f;
#if WITH_EDITOR
    if(Mesh->IsCompiling())return 0.f;
#endif
    const auto* Data=Mesh->GetRenderData();
    if(!Data)return 0.f;
    static const auto* Multiplier=IConsoleManager::Get().FindConsoleVariable(TEXT("foliage.LODDistanceScale"));
    const auto Bounds=Data->Bounds.TransformBy(FTransform(FQuat::Identity,FVector::ZeroVector,Average));
    return Bounds.SphereRadius*Detail*(Multiplier?Multiplier->GetFloat():1.f);
}

inline void Range(FGroup& Group,float Distance)
{
    const int32 End=FMath::RoundToInt(Distance);
    Group.SetCullDistances(FMath::RoundToInt(GrassModel::FadeStart*End),End);
    // Wind stops at 28 m. Even stationary blades need the inexpensive
    // contraction step up to the final cull, including in the depth pass.
    Group.SetWorldPositionOffsetDisableDistance(0);
}

inline void Profile(FGroup& Group,FVector Average)
{
    const float Radius=ProjectionRadius(Group,Average,Group.GetLODDistanceScale());
    if(Radius>0.f) Group.SetDefaultCustomPrimitiveDataFloat(0,Radius);
}
}
