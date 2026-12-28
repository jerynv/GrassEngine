#include "RiverValley.h"
#include "ValleyCover.h"
#include "StoneContacts.h"
#include "Engine/Texture2D.h"
#include "RHI.h"
#include "RangeSurface.h"
#include "FellRock.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "GrassBatchComponent.h"
#include "GrassScatter.h"
#include "Async/ParallelFor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UnrealEngine.h"

struct FValleyWindow
{
    Valley::SwardWindow Layout,Outer;
    FVector2D Location=FVector2D::ZeroVector;
    Valley::StoneContacts Shade;
    bool bContacts=false;

    void Upload(UTexture2D& Texture,const Valley::StoneContacts::Regions& Dirty) const
    {
        using Map=Valley::StoneContacts;
        using Grid=Valley::SwardWindow;
        struct FPatch
        {
            FUpdateTextureRegion2D Region;
            TArray<uint8> Data;
            FPatch(int Slot,Map::Rect Box)
                : Region((Slot%Grid::Width)*Map::Side+Box.x0,(Slot/Grid::Width)*Map::Side+Box.y0,
                         0,0,Box.width(),Box.height())
            {
                Data.SetNumUninitialized(Box.width()*Box.height());
            }
        };
        // The render thread keeps the exact rows it needs until the copy
        // ends. The next frame can immediately repopulate the same cell.
        for(const auto& Tile:Layout.tiles)
        {
            const auto& Box=Dirty[Tile.slot];
            if(Box.empty()) continue;
            auto Patch=MakeShared<FPatch,ESPMode::ThreadSafe>(Tile.slot,Box);
            Shade.paint(Tile,Box,Patch->Data.GetData());
            Texture.UpdateTextureRegions(0,1,&Patch->Region,Box.width(),1,Patch->Data.GetData(),
                [Patch](uint8*,const FUpdateTextureRegion2D*){});
        }
    }
};

namespace
{
// Borrow the cooked triangles for a synchronous query or tile update. The
// worker threads only see transforms, bounds and immutable Chaos geometry.
struct FRockSurface
{
    FTransform Instance;
    FBox Bounds;
    TConstArrayView<Chaos::FTriangleMeshImplicitObjectPtr> Meshes;

    void Intersect(FVector2D XY,float& FloorZ,GrassModel::Vec* Up=nullptr) const
    {
        if(FloorZ>=Bounds.Max.Z || !Bounds.IsInsideOrOnXY(FVector(XY,FloorZ))) return;
        const FVector Start=Instance.InverseTransformPosition(FVector(XY,Bounds.Max.Z+1.));
        const FVector Ray=Instance.InverseTransformPosition(FVector(XY,FloorZ))-Start;
        const double Length=Ray.Size();
        if(Length<=UE_SMALL_NUMBER) return;
        for(const auto& Mesh:Meshes)
        {
            Chaos::FReal Time;
            Chaos::FVec3 Point,Normal;
            int32 Face;
            if(!Mesh || !Mesh->Raycast(Start,Ray/Length,Length,0,Time,Point,Normal,Face)) continue;
            const float Z=Instance.TransformPosition(Point).Z;
            if(Z<=FloorZ) continue;
            FloorZ=Z;
            if(Up)
            {
                // Nonuniform block scales need the inverse transpose.
                const FVector N=Instance.GetRotation().RotateVector(Normal/Instance.GetScale3D()).GetSafeNormal();
                *Up={float(N.X),float(N.Y),float(N.Z)};
            }
        }
    }
};

template<class Visit>
void ForEachRock(UHierarchicalInstancedStaticMeshComponent* Batch,const FBox& Box,Visit Apply)
{
    if(!Batch || !Batch->GetInstanceCount()) return;
    const UStaticMesh* Rock=Batch->GetStaticMesh();
    const UBodySetup* Body=Rock?Rock->GetBodySetup():nullptr;
    if(!Body || Body->TriMeshGeometries.IsEmpty()) return;
    const FBox Bounds=Rock->GetBoundingBox();
    for(int32 Index:Batch->GetInstancesOverlappingBox(Box,false))
    {
        FTransform Instance;
        if(!Batch->GetInstanceTransform(Index,Instance,false)) continue;
        const FBox World=Bounds.TransformBy(Instance);
        if(Box.Intersect(World)) Apply(FRockSurface{Instance,World,Body->TriMeshGeometries});
    }
}
}

bool ARiverValley::SampleWalkingSurface(FVector2D LocalXY,float& FloorZ,bool bIncludeWater) const
{
    float WaterZ,Wet,Shade;
    if(!SampleSurface(LocalXY,FloorZ,WaterZ,Wet,Shade)) return false;
    if(bIncludeWater) FloorZ=WaterZ;
    const FVector Base(LocalXY,FloorZ);
    // Use the instance tree and the twelve shared, cooked stone meshes.
    // No per-instance physics body is needed in the free camera demo.
    auto Trace=[&](const FBox& Bounds,const auto& Groups)
    {
        if(!Bounds.IsValid || !Bounds.IsInsideOrOnXY(Base) || FloorZ>=Bounds.Max.Z) return;
        const FVector Top(LocalXY,Bounds.Max.Z+1.);
        const FBox Column=FBox(Base,Top).ExpandBy(.1);
        for(const auto& Batch:Groups)
            ForEachRock(Batch.Get(),Column,[&](const FRockSurface& Rock){ Rock.Intersect(LocalXY,FloorZ); });
    };
    Trace(RockBounds,Outcrops);
    for(const auto& Bounds:SummitBounds) Trace(Bounds,SummitOutcrops);
    return true;
}

int32 ARiverValley::GetPatchCount() const
{
    int32 Count=Super::GetPatchCount();
    for(const auto& Tile:Sward) if(Tile) Count+=Tile->GetInstanceCount();
    for(const auto& Tile:Tussocks) if(Tile) Count+=Tile->GetInstanceCount();
    return Count;
}

void ARiverValley::SetGrassShadows(bool Enabled)
{
    bCastGrassShadows=Enabled;
    Grass->SetCastShadow(Enabled);
    SeedHeads->SetCastShadow(Enabled);
    for(auto& Part:Sward) if(Part) Part->SetCastShadow(Enabled);
}

void ARiverValley::ResetGroundCover()
{
    if(Window && StoneShade) SetStoneShade(FVector2D::ZeroVector,0,false);
    Window.Reset();
    for(auto& Tile:Sward) if(Tile) Tile->ClearInstances();
    for(auto& Tile:Fragments) if(Tile) Tile->ClearInstances();
    for(auto& Tile:Tussocks) if(Tile) Tile->ClearInstances();
}

void ARiverValley::RefreshGroundCover()
{
    if(!Window) return;
    const FVector2D Location=Window->Location;
    ResetGroundCover();
    UpdateGroundCover(Location);
}

void ARiverValley::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(IsValid(Interactor))
    {
        const FVector Target=GetActorTransform().InverseTransformPosition(Interactor->GetActorLocation());
        UpdateGroundCover(FVector2D(Target));
    }
}

void ARiverValley::UpdateGroundCover(FVector2D LocalXY)
{
    using FLayout=Valley::SwardWindow;
    if(!Basin || LocalXY.ContainsNaN() || LocalXY.GetAbsMax()>100*TravelExtentMetres())return;
    if(!bTravelDetail)
    {
        if(Window) ResetGroundCover();
        return;
    }
    // The original planted square already covers this whole view.
    if(!bHighlands && LocalXY.GetAbsMax()<9300)
    {
        if(Window) ResetGroundCover();
        return;
    }
    if(Window && Window->bContacts!=bStoneContactShadows) ResetGroundCover();
    const bool First=!Window;
    if(First)
    {
        Window=MakeShared<FValleyWindow>();
        Window->bContacts=bStoneContactShadows;
        if(bStoneContactShadows && !StoneShade && FApp::CanEverRender() && !GUsingNullRHI && !IsRunningCommandlet())
        {
            constexpr int Width=Valley::StoneContacts::Width;
            StoneShade=UTexture2D::CreateTransient(Width,Width,PF_G8);
            if(StoneShade)
            {
                StoneShade->SRGB=false;
                StoneShade->NeverStream=true;
                StoneShade->Filter=TF_Bilinear;
                StoneShade->UpdateResource();
            }
        }
        Sward.SetNum(FLayout::Cells);
        Fragments.SetNum(FLayout::Cells);
        Tussocks.SetNum(FLayout::Cells);
    }
    Window->Location=LocalXY;
    TArray<FLayout::Tile,TInlineAllocator<2*FLayout::Cells>> Entering;
    auto Enter=[&](const FLayout::Tile& Tile){Entering.Add(Tile);};
    Window->Layout.move(LocalXY.X*.01,LocalXY.Y*.01,Enter);
    const int Inner=Entering.Num();
    if(bHighlands && bDistantTufts && TussockMesh && TussockSurface)
        Window->Outer.moveTussocks(LocalXY.X*.01,LocalXY.Y*.01,Enter);
    else if(Window->Outer.filled)
    {
        Window->Outer=FLayout();
        for(auto& Tile:Tussocks) if(Tile) Tile->ClearInstances();
    }
    auto* Shade=bStoneContactShadows && StoneShade && StoneShade->GetResource()?&Window->Shade:nullptr;
    const bool Bind=Shade && !Shade->positioned;
    const bool Recenter=Shade && Shade->follow(LocalXY.X*.01,LocalXY.Y*.01);
    if(Entering.IsEmpty() && !Recenter) return;
    const float Scale=GetActorTransform().GetScale3D().GetAbsMin();
    const float Far=FMath::Min(CullDistance,100*FLayout::FadeEnd*Scale/
        FMath::Max(1.f,GetCachedScalabilityCVars().ViewDistanceScale));
    if(Recenter)
    {
        const float Reach=Far*.01f*GetCachedScalabilityCVars().ViewDistanceScale;
        SetStoneShade(LocalXY*.01f,Reach,Bind);
    }
    if(Entering.IsEmpty()) return;
    Valley::StoneContacts::Regions Dirty{};
    if(Shade)
        for(int I=0;I<Inner;++I)
        {
            Shade->invalidate(Entering[I].slot,Window->Layout,Dirty);
            Shade->clear(Entering[I]);
        }
    const float Edge=Basin->axis.back();
    const auto* Ground=RangeGround.Get();
    const Valley::Fell::Shape Habitat(Basin->river,MountainHeightScale);
    const int Density=FMath::Clamp(FMath::RoundToInt(64.f*FMath::Sqrt(FMath::Max(1,ClumpCount)/344000.f)),1,80);
    TArray<GrassScatter::FBatch> Groups;
    Groups.SetNum(Entering.Num());
    TArray<TArray<FTransform>> Pebbles;
    Pebbles.SetNum(Entering.Num());
    // Only the permanent cliff bands grow turf on their shelves. Collect
    // candidates once per new near tile, never once per grass root.
    TArray<TArray<FRockSurface>> Shelves;
    if(bHighlands && RockBounds.IsValid)
    {
        Shelves.SetNum(Inner);
        for(int I=0;I<Inner;++I)
        {
            const auto& Tile=Entering[I];
            constexpr double W=100.*FLayout::Step;
            const FBox Box(FVector(W*Tile.i,W*Tile.j,RockBounds.Min.Z),
                           FVector(W*(Tile.i+1),W*(Tile.j+1),RockBounds.Max.Z));
            if(!RockBounds.Intersect(Box)) continue;
            for(int K=0;K<FellRock::Crags;++K)
                ForEachRock(Outcrops[K].Get(),Box,[&](const FRockSurface& Rock){ Shelves[I].Add(Rock); });
        }
    }
    ParallelFor(Entering.Num(),[&](int Task)
    {
        auto& Group=Groups[Task];
        const auto& Tile=Entering[Task];
        const bool Middle=Task>=Inner;
        const auto* Ledges=Shelves.IsValidIndex(Task) && !Shelves[Task].IsEmpty()?&Shelves[Task]:nullptr;
        const int Rows=Middle?FMath::Max(1,Density*3/4):Density;
        const float X=FLayout::Step*(Tile.i+.5f),Y=FLayout::Step*(Tile.j+.5f);
        if(!bHighlands && FMath::Max(FMath::Abs(X),FMath::Abs(Y))<159.f-.5f*FLayout::Step)return;
        auto Site=[&](float Px,float Py,Valley::Site& S)
        {
            if(FMath::Max(FMath::Abs(Px),FMath::Abs(Py))<=Edge)
            {
                S=Basin->site(Px,Py,Valley::SurfaceNormal::Geometric);
                if(Ledges)
                {
                    float Z=S.land*100.f;
                    const FVector2D XY(Px*100.,Py*100.);
                    for(const FRockSurface& Rock:*Ledges) Rock.Intersect(XY,Z,&S.normal);
                    if(Z>S.land*100.f)
                    {
                        S.land=Z*.01f;
                        S.ledge=true;
                    }
                }
                return true;
            }
            if(!Ground || !Ground->sampleCentimetres(100.*Px,100.*Py,S.land,S.normal,
                Valley::SurfaceNormal::Geometric))return false;
            S.land*=.01f;
            S.water=S.land-1;
            S.bank=100;
            S.shade=S.cover=0;
            S.wet=Valley::sat(.54f-.00047f*S.land);
            return true;
        };
        Group.Transforms.Reserve(Rows*Rows);
        Group.Parameters.Reserve(2*Rows*Rows);
        Valley::plantTile(Tile,uint32(Seed),bHighlands?&Habitat:nullptr,Rows,Site,[&](const Valley::Clump& P)
        {
            const FVector Root(100*P.root.x,100*P.root.y,100*P.root.z);
            const FVector N(P.normal.x,P.normal.y,P.normal.z);
            const FQuat Rotation=FQuat::FindBetweenNormals(FVector::UpVector,N)*FQuat(FVector::UpVector,P.yaw);
            const FVector Size(P.width,P.width,P.height);
            Group.Transforms.Emplace(Rotation,Root,Size);
            Group.Parameters.Add(P.dry);
            Group.Parameters.Add(45*FMath::Min(1.f,float(Size.GetMin())*Scale));
            Group.MinScale=Group.MinScale.ComponentMin(Size);
            Group.MaxScale=Group.MaxScale.ComponentMax(Size);
        },[&](const Valley::Fragment& P)
        {
            if(Shade) Shade->add(Tile.slot,P);
            const FVector N(P.normal.x,P.normal.y,P.normal.z);
            const FQuat Rotation=FQuat::FindBetweenNormals(FVector::UpVector,N)*FQuat(FVector::UpVector,P.yaw);
            Pebbles[Task].Emplace(Rotation,FVector(100*P.root.x,100*P.root.y,100*P.root.z),
                                  FVector(P.scale.x,P.scale.y,P.scale.z));
        },Middle);
    });
    if(Shade && Inner)
    {
        for(int I=0;I<Inner;++I) Shade->invalidate(Entering[I].slot,Window->Layout,Dirty);
        Window->Upload(*StoneShade,Dirty);
    }
    auto Configure=[this](UHierarchicalInstancedStaticMeshComponent* Part)
    {
        Part->SetupAttachment(RootComponent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetGenerateOverlapEvents(false);
        Part->SetAffectDistanceFieldLighting(false);
        Part->SetReceivesDecals(false);
        Part->RegisterComponent();
    };
    for(int I=0;I<Groups.Num();++I)
    {
        const auto& Tile=Entering[I];
        auto& Group=Groups[I];
        if(I>=Inner)
        {
            auto& Tuft=Tussocks[Tile.slot];
            if(!Group.Transforms.IsEmpty())
            {
                if(!Tuft)
                {
                    Tuft=NewObject<UHierarchicalInstancedStaticMeshComponent>(this,NAME_None,RF_Transient|RF_TextExportTransient);
                    Configure(Tuft.Get());
                }
                Tuft->SetMaterial(0,LiveTussocks);
                Group.Install(Tuft,TussockMesh,FMath::Max(100.f,2*Far),1.f,false);
            }
            else if(Tuft) Tuft->ClearInstances();
            continue;
        }
        auto& Loose=Fragments[Tile.slot];
        if(Loose) Loose->ClearInstances();
        if(!Pebbles[I].IsEmpty())
        {
            if(!Loose)
            {
                Loose=NewObject<UHierarchicalInstancedStaticMeshComponent>(this,NAME_None,RF_Transient|RF_TextExportTransient);
                Configure(Loose.Get());
            }
            const uint32 Type=Valley::address(Tile.i,Tile.j,uint32(Seed)+291u)%FellRock::Boulders;
            Loose->SetStaticMesh(RockLibrary[FellRock::Crags+Type]);
            Loose->SetMaterial(0,Outcrops[0]->GetMaterial(0));
            Loose->SetCullDistances(FMath::RoundToInt(.61f*Far),FMath::RoundToInt(Far));
            Loose->SetLODDistanceScale(.71f);
            Loose->AddInstances(Pebbles[I],false,false,false);
        }
        auto& Part=Sward[Tile.slot];
        if(Group.Transforms.IsEmpty())
        {
            if(Part) Part->ClearInstances();
            continue;
        }
        if(!Part)
        {
            Part=NewObject<UGrassBatchComponent>(this,NAME_None,RF_Transient|RF_TextExportTransient);
            Configure(Part.Get());
        }
        Part->SetMaterial(0,LiveMaterial?LiveMaterial.Get():Material.Get());
        Group.Install(Part,ClumpMesh,FMath::Max(100.f,Far),DetailDistanceScale,bCastGrassShadows);
    }
}
