#include "RiverValley.h"
#include "ValleyModel.h"
#include "ValleyCover.h"
#include "StoneContacts.h"
#include "FellHabitat.h"
#include "FellRock.h"
#include "MountainMesh.h"
#include "RangeRefinement.h"
#include "MountainForest.h"
#include "UnrealEngine.h"
#include "Async/ParallelFor.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace RiverTools
{
template<class T>
T* Asset(const FString& Name)
{
    const FString Path=TEXT("/GrassEngine/Valley/")+Name;
    return FPackageName::DoesPackageExist(Path) ? ConstructorHelpers::FObjectFinder<T>(*Path).Object : nullptr;
}

constexpr int Tiles=Valley::Grid::Tiles;
enum ELayer { Silt, Current, Wood, Spray, Rock, Herb, Peaks, Forest, Slate, Trunks, Needles, Rushes, Layers };
using FStand=UHierarchicalInstancedStaticMeshComponent;

void Tri(FProcMeshSection& Target,int A,int B,int C)
{
    Target.ProcIndexBuffer.Add(uint32(A));
    Target.ProcIndexBuffer.Add(uint32(B));
    Target.ProcIndexBuffer.Add(uint32(C));
}

// Each new vertex bisects the same edge the CPU sampler descends.
// Keep XY in double precision when working in centimetres.
void Refine(const Valley::Mountain::Crests& Peaks,Valley::Mountain::Surface::Sector& Tile,
            FProcMeshSection& Section,FVector& Summit)
{
    using GrassModel::Vec;
    auto& Vertices=Section.ProcVertexBuffer;
    TArray<uint32> Base=MoveTemp(Section.ProcIndexBuffer);
    Section.ProcIndexBuffer.Reserve(Base.Num()+22000);
    Valley::Mountain::Crags Detail(Peaks,Tile);
    Detail.build(Base.GetData(),Base.Num()/3,[&](int I)
    {
        const FVector& P=Vertices[I].Position;
        return Vec{float(P.X*.01),float(P.Y*.01),Tile.points[I].height};
    },[&](int I,int J,float Height,Vec N)
    {
        FProcMeshVertex& V=Vertices.AddDefaulted_GetRef();
        const auto& A=Vertices[I];
        const auto& B=Vertices[J];
        V.Position=(A.Position+B.Position)*.5;
        V.Position.Z=Height*100.f;
        V.Normal=FVector(N.x,N.y,N.z);
        V.Tangent=FProcMeshTangent(FVector(N.z,0,-N.x).GetSafeNormal(),false);
        V.UV0=FVector2D(N.x,N.y);
        V.UV1=(A.UV1+B.UV1)*.5;
        V.UV2=(A.UV2+B.UV2)*.5;
        V.UV3=(A.UV3+B.UV3)*.5;
        V.Color=FColor((A.Color.R+B.Color.R+1)/2,(A.Color.G+B.Color.G+1)/2,
                       (A.Color.B+B.Color.B+1)/2,(A.Color.A+B.Color.A+1)/2);
        Section.SectionLocalBox+=V.Position;
        if(Height>Summit.Z) Summit=FVector(V.Position.X*.01,V.Position.Y*.01,Height);
    },[&](int A,int B,int C){Tri(Section,A,B,C);});
}

struct FGroup
{
    TArray<FTransform> Transforms;
    TArray<float> Data;

    void Add(const Valley::Individual& P,const Valley::World& Basin,const UStaticMesh& Mesh)
    {
        FVector Root(P.root.x*100,P.root.y*100,P.root.z*100);
        FQuat Rotation(FVector::UpVector,P.yaw);
        if (P.stage==Valley::Fallen)
        {
            const float X=FMath::Cos(P.yaw),Y=FMath::Sin(P.yaw);
            // Match the fallen trunk to its own length. Fit the slope with
            // three support samples, then lift the bole to the highest contact.
            const float Length=FMath::Max(.45f,float(Mesh.GetBoundingBox().Max.Z)*.01f*P.scale.z);
            const auto Ground=[&](float T){return Basin.site(P.root.x+X*Length*T,P.root.y+Y*Length*T).land;};
            const float Middle=Ground(.5f),End=Ground(1.f);
            const float Slope=(End-P.root.z)/Length;
            Rotation=FQuat::FindBetweenNormals(FVector::UpVector,FVector(X,Y,Slope).GetSafeNormal());
            const float Rise=FMath::Clamp(Middle-.5f*(P.root.z+End),0.f,.24f);
            Root.Z+=100*Rise+14*P.scale.x;
        }
        else if (P.family<Valley::Daisy) Root.Z-=6.f*P.scale.x;
        Transforms.Emplace(Rotation,Root,FVector(P.scale.x,P.scale.y,P.scale.z));
        Data.Add(P.variation);
        // The vitality lane is unused on dead wood. Negative values carry
        // burn severity, keeping the instance stride at four floats.
        Data.Add(P.stage==Valley::Fallen || P.stage==Valley::Snag ?
                 -Basin.river.burn(P.root.x,P.root.y,Basin.site(P.root.x,P.root.y).bank):P.health);
        Data.Add(float(P.stage));
        Data.Add(P.wetness);
    }

    void Install(FStand* Batch,UStaticMesh* Mesh,float Cull,float Detail,bool Shadows,bool GroundCover) const
    {
        const bool AutoBuild=Batch->bAutoRebuildTreeOnInstanceChanges;
        Batch->bAutoRebuildTreeOnInstanceChanges=false;
        Batch->ClearInstances();
        Batch->SetStaticMesh(Mesh);
        Batch->SetCastShadow(Shadows);
        Batch->SetLODDistanceScale(Detail);
        Batch->SetNumCustomDataFloats(4);
        Batch->SetCullDistances(FMath::RoundToInt((GroundCover?.68f:.87f)*Cull),FMath::RoundToInt(Cull));
        // Reeds can outlive the tree wind cutoff. Their material contracts
        // toward the root right up to the per-instance visibility limit.
        Batch->SetWorldPositionOffsetDisableDistance(GroundCover?0:7600);
        if (Mesh && !Transforms.IsEmpty())
        {
            Batch->AddInstances(Transforms,false,false,false);
            if(!Batch->IsAsyncBuilding())
                static_cast<UInstancedStaticMeshComponent*>(Batch)->SetCustomData(0,Transforms.Num()-1,Data,false);
            else for(int32 I=0;I<Transforms.Num();++I)
                Batch->SetCustomData(I,MakeArrayView(Data.GetData()+4*I,4),false);
        }
        Batch->bAutoRebuildTreeOnInstanceChanges=AutoBuild;
        Batch->BuildTreeIfOutdated(true,true);
        Batch->MarkRenderStateDirty();
    }
};
}

ARiverValley::ARiverValley()
{
    // Only inputs belong in the level. Serializing full procedural sections
    // would add hundreds of MB of derived data per actor to every map save.
    static const EObjectFlags Derived=RF_Transient|RF_TextExportTransient;
    Grass->SetFlags(Derived);
    SeedHeads->SetFlags(Derived);
    Extent=FVector2D(17250,17250);
    EdgeFade=1240;
    CenterBias=.366f;
    ClumpCount=344000;
    CullDistance=7150;
    bCastGrassShadows=true;
    Radius=71;
    FloweringFraction=.19f;
    DetailDistanceScale=.61f;
    Timberline=RiverTools::Asset<UMaterialInterface>(TEXT("M_Timberline"));
    MountainRock=RiverTools::Asset<UMaterialInterface>(TEXT("M_Mountain"));
    Soil=RiverTools::Asset<UMaterialInterface>(TEXT("M_Floodplain"));
    Water=RiverTools::Asset<UMaterialInterface>(TEXT("M_River"));
    Branches=RiverTools::Asset<UMaterialInterface>(TEXT("M_Bark"));
    Leaves=RiverTools::Asset<UMaterialInterface>(TEXT("M_Crown"));
    FellCrown=RiverTools::Asset<UMaterialInterface>(TEXT("M_FellCrown"));
    FellHerb=RiverTools::Asset<UMaterialInterface>(TEXT("M_FellHerb"));
    TussockMesh=RiverTools::Asset<UStaticMesh>(TEXT("SM_Tussock"));
    TussockSurface=RiverTools::Asset<UMaterialInterface>(TEXT("M_Tussock"));
    FellNeedles=RiverTools::Asset<UMaterialInterface>(TEXT("M_FellNeedles"));
    FellBark=RiverTools::Asset<UMaterialInterface>(TEXT("M_FellBark"));
    for(int I=0;I<Valley::Mountain::StandTypes;++I)
    {
        const FName Name(*FString::Printf(TEXT("Stand_%d"),I));
        auto* TreesNear=CreateDefaultSubobject<RiverTools::FStand>(Name);
        TreesNear->SetFlags(Derived);
        TreesNear->SetupAttachment(RootComponent);
        TreesNear->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        TreesNear->SetCanEverAffectNavigation(false);
        TreesNear->SetGenerateOverlapEvents(false);
        TreesNear->SetAffectDistanceFieldLighting(false);
        TreesNear->SetReceivesDecals(false);
        Woodland.Add(TreesNear);
    }
    FellGround=RiverTools::Asset<UMaterialInterface>(TEXT("M_FellGround"));
    FellWater=RiverTools::Asset<UMaterialInterface>(TEXT("M_FellWater"));
    FellRockMaterial=RiverTools::Asset<UMaterialInterface>(TEXT("M_FellRock"));
    auto StoneBatch=[this](const FString& Name)
    {
        auto* Blocks=CreateDefaultSubobject<RiverTools::FStand>(FName(*Name));
        Blocks->SetFlags(Derived);
        Blocks->SetupAttachment(RootComponent);
        Blocks->SetCollisionObjectType(ECC_WorldStatic);
        Blocks->SetCollisionResponseToAllChannels(ECR_Block);
        Blocks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Blocks->SetCanEverAffectNavigation(false);
        Blocks->SetGenerateOverlapEvents(false);
        Blocks->SetAffectDistanceFieldLighting(false);
        Blocks->SetReceivesDecals(false);
        return Blocks;
    };
    for(int I=0;I<FellRock::Slots;++I)
    {
        const FString Name=FString::Printf(TEXT("SM_Fell_%02d"),I);
        RockLibrary.Add(RiverTools::Asset<UStaticMesh>(Name));
        Outcrops.Add(StoneBatch(Name));
        if(I<FellRock::Crags) SummitOutcrops.Add(StoneBatch(FString::Printf(TEXT("SummitRock_%02d"),I)));
    }
    Granite=RiverTools::Asset<UMaterialInterface>(TEXT("M_Granite"));
    Material=RiverTools::Asset<UMaterialInterface>(TEXT("M_Sedge"));
    Wildflowers=RiverTools::Asset<UMaterialInterface>(TEXT("M_Herb"));
    auto Configure=[this](UProceduralMeshComponent* Body)
    {
        Body->SetFlags(Derived);
        Body->SetupAttachment(RootComponent);
        Body->SetCanEverAffectNavigation(false);
        Body->SetGenerateOverlapEvents(false);
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Body->SetCastShadow(false);
        Body->bUseAsyncCooking=true;
    };
    Channels=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("River"));
    Configure(Channels);
    for(int K=0;K<Valley::Mountain::Sectors;++K)
    {
        auto* Sector=CreateDefaultSubobject<UProceduralMeshComponent>(FName(*FString::Printf(TEXT("Range_%02d"),K)));
        Configure(Sector);
        Sector->SetReceivesDecals(false);
        Sector->SetCollisionObjectType(ECC_WorldStatic);
        Sector->SetCollisionResponseToAllChannels(ECR_Block);
        Sector->bUseComplexAsSimpleCollision=true;
        MountainTiles.Add(Sector);
    }
    for(int K=0;K<RiverTools::Tiles*RiverTools::Tiles;++K)
    {
        auto* Land=CreateDefaultSubobject<UProceduralMeshComponent>(FName(*FString::Printf(TEXT("Land_%02d"),K)));
        Configure(Land);
        Land->SetCollisionObjectType(ECC_WorldStatic);
        Land->SetCollisionResponseToAllChannels(ECR_Block);
        Land->bUseComplexAsSimpleCollision=true;
        TerrainTiles.Add(Land);
    }
    for(int Slot=0;Slot<Valley::MeshSlots;++Slot)
    {
        const FString Name=FString::Printf(TEXT("Specimen_%02d"),Slot);
        Library.Add(RiverTools::Asset<UStaticMesh>(TEXT("SM_")+Name));
        auto* Component=CreateDefaultSubobject<RiverTools::FStand>(FName(*Name));
        Component->SetFlags(Derived);
        Component->SetupAttachment(RootComponent);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCanEverAffectNavigation(false);
        Component->SetGenerateOverlapEvents(false);
        Component->SetAffectDistanceFieldLighting(false);
        Component->SetReceivesDecals(false);
        Groves.Add(Component);
    }
}

void ARiverValley::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
#if WITH_EDITOR
    // The example map stores the seed and asset references only. Populate it on
    // editor load without regenerating each time the actor is dragged or saved.
    if (!Basin && !IsRunningCommandlet() && GetWorld() && GetWorld()->WorldType==EWorldType::Editor)
        GetWorld()->GetTimerManager().SetTimerForNextTick(this,&ARiverValley::EnsureBuilt);
#endif
}

void ARiverValley::EnsureBuilt()
{
    if (!Basin || Seed!=BuiltSeed || bHighlands!=bBuiltHighlands) Rebuild();
}

void ARiverValley::BeginPlay()
{
    EnsureBuilt();
    Super::BeginPlay();
    SetSeason(Season);
}

void ARiverValley::Generate(int32 NewSeed)
{
    Seed=NewSeed;
    Rebuild();
}

void ARiverValley::Rebuild()
{
    if (!GetWorld()) return;
    if (!Grass || !SeedHeads || !Channels || TerrainTiles.Num()!=RiverTools::Tiles*RiverTools::Tiles ||
        TerrainTiles.Contains(nullptr) || Groves.Contains(nullptr) ||
        MountainTiles.Num()!=Valley::Mountain::Sectors || MountainTiles.Contains(nullptr) ||
        Woodland.Num()!=Valley::Mountain::StandTypes || Woodland.Contains(nullptr) ||
        (bTravelDetail && !bHighlands && (!FellBark || !FellNeedles)) ||
        ((!MountainRock || !Timberline) && MountainDetail!=EMountainDetail::Off) ||
        (bHighlands && bTravelDetail && bDistantTufts && (!TussockMesh || !TussockSurface)) ||
        (bHighlands && (!FellGround || !FellWater || !FellCrown || !FellHerb)) || ((bTravelDetail || bHighlands) && (!FellRockMaterial ||
        RockLibrary.Num()!=FellRock::Slots || RockLibrary.Contains(nullptr) ||
        Outcrops.Num()!=FellRock::Slots || Outcrops.Contains(nullptr) ||
        SummitOutcrops.Num()!=FellRock::Crags || SummitOutcrops.Contains(nullptr))) ||
        !Material || !ClumpMesh || !Soil || !Water || !Leaves || !Branches || !Granite || !Wildflowers ||
        Library.Num()!=Valley::MeshSlots || Library.Contains(nullptr) || Groves.Num()!=Valley::MeshSlots)
    {
        UE_LOG(LogTemp,Error,TEXT("The river valley needs the complete GrassEngine Meadow and Valley asset library."));
        return;
    }
    // All valley roots use the generated mesh and its exact triangle normals.
    Surface=EGrassSurface::Plane;
    const double Start=FPlatformTime::Seconds();
    if (!Basin) Basin=MakeShared<Valley::World>();
    ResetGroundCover();
    Basin->prepare(uint32(Seed),bHighlands);
    const Valley::Fell::Shape Landscape(Basin->river,MountainHeightScale);
    if(bHighlands)
    {
        Basin->compactStrips=MountainDetail!=EMountainDetail::Off;
        const int N=Basin->n;
        ParallelFor(N,[&](int J)
        {
            const float Y=Basin->axis[J];
            const auto Shore=Landscape.section(Y);
            for(int I=0;I<N;++I)
                Basin->terrain[J*N+I]=Landscape.ground(Basin->axis[I],Y,Shore);
        });
        Landscape.erode(*Basin);
    }
    else
    {
        ParallelFor(Basin->n,[this](int Row){ Basin->sampleRow(Row); });
        Basin->weather();
        if(MountainDetail!=EMountainDetail::Off)
            Valley::Mountain::foothills(*Basin,[](int N,auto Row){ ParallelFor(N,Row); });
    }
    ParallelFor(Basin->n,[this](int Row){ Basin->normalRow(Row); });
    if(bHighlands) Valley::Fell::groves(*Basin,Landscape);
    else
    {
        Basin->succession();
        Basin->understory();
    }
    bBuiltHighlands=bHighlands;
    BuiltSeed=Seed;
    const double Layout=FPlatformTime::Seconds();
    Super::Rebuild();
    BuildOutcrops();
    BuildSurfaces();
    BuildMountains();
    BuildGroves();
    BindPalette();
    SetSeason(Season);
    SetWind(WindDirection,Strength,Speed);
    if(bHighlands && !GetWorld()->IsGameWorld()) UpdateGroundCover(FVector2D::ZeroVector);
    UE_LOG(LogTemp,Display,TEXT("Valley seed %d | %d trees (%d deadwood), %d shrubs, %d herbs, %d stones, %d grass patches | layout %.2f ms, total submit %.2f ms"),
        Seed,Trees,Deadwood,Shrubs,Herbs,Rocks,GetPatchCount(),1000*(Layout-Start),1000*(FPlatformTime::Seconds()-Start));
}

int32 ARiverValley::NextHabitatSeed() const
{
    const auto Next=Valley::Region((Valley::Course::regionFor(uint32(Seed))+1)%Valley::RegionCount);
    int32 Key=Seed;
    do { Key=Key==MAX_int32?MIN_int32:Key+1; } while(Valley::Course::regionFor(uint32(Key))!=Next);
    return Key;
}

FString ARiverValley::RegionName() const
{
    const TCHAR* Names[]={TEXT("Alpine meadow"),TEXT("Boreal forest"),TEXT("Hardwood forest"),TEXT("Floodplain"),TEXT("River gorge"),
                          TEXT("Chalk downs"),TEXT("Fire regrowth"),TEXT("Lowland fen")};
    static_assert(UE_ARRAY_COUNT(Names)==Valley::RegionCount);
    if(bHighlands) return TEXT("Highlands");
    return Basin ? Names[Basin->river.region] : FString();
}

FString ARiverValley::ReachName() const
{
    const TCHAR* Names[]={TEXT("River island"),TEXT("Deep pool"),TEXT("Rapids"),TEXT("Point bar")};
    static_assert(UE_ARRAY_COUNT(Names)==Valley::FormCount);
    if(bHighlands) return TEXT("Glacial lake");
    return Basin ? Names[Basin->river.form] : FString();
}

bool ARiverValley::SampleCurrent(FVector2D LocalXY,FVector2D& Flow,float& Depth) const
{
    Flow=FVector2D::ZeroVector;
    Depth=0;
    if(!Basin || LocalXY.ContainsNaN() || LocalXY.GetAbsMax()>Basin->axis.back()*100.f) return false;
    const auto S=Basin->site(LocalXY.X*.01,LocalXY.Y*.01);
    if(S.land>=S.water) return false;
    Depth=100.f*(S.water-S.land);
    Flow=FVector2D(S.flowX,S.flowY)*(100.f*.31f*1.93f*Basin->river.climate.grade);
    return true;
}

bool ARiverValley::ReadPlant(int32 Index,FValleyPlant& Info) const
{
    Info=FValleyPlant();
    if(!Basin || Index<0 || Index>=PlantCount()) return false;
    // Stones are generated between the woody census and the smaller understory.
    if(Index>=Trees+Shrubs) Index+=Rocks;
    const auto& P=Basin->plants[Index];
    const TCHAR* Names[]={TEXT("Oak"),TEXT("Birch"),TEXT("Fir"),TEXT("Willow"),TEXT("Hazel"),TEXT("Juniper"),
        TEXT("Pine"),TEXT("Maple"),TEXT("Larch"),TEXT("Rowan"),TEXT("Dogwood"),TEXT("Elder"),TEXT("Daisy"),TEXT("Poppy"),
        TEXT("Lupine"),TEXT("Buttercup"),TEXT("Yarrow"),TEXT("Fireweed"),TEXT("Bellflower"),TEXT("Bulrush"),TEXT("Fern"),TEXT("Heather")};
    const TCHAR* States[]={TEXT("Sapling"),TEXT("Mature"),TEXT("Veteran"),TEXT("Snag"),TEXT("Fallen"),TEXT("Mineral"),TEXT("Herb")};
    static_assert(UE_ARRAY_COUNT(Names)==Valley::Stone && UE_ARRAY_COUNT(States)==Valley::StageCount);
    Info.Family=Names[P.family];
    Info.Stage=States[P.stage];
    Info.RootLocalCm=FVector(100*P.root.x,100*P.root.y,100*P.root.z);
    Info.Vitality=P.health;
    Info.RootMoisture=P.wetness;
    Info.Population=Basin->count[P.family];
    return true;
}

float ARiverValley::TravelExtentMetres() const
{
    return RangeGround?Valley::Mountain::Outer:Basin?Basin->axis.back():0.f;
}

bool ARiverValley::SampleSurface(FVector2D LocalXY,float& LandZ,float& WaterZ,float& Moisture,float& Shade) const
{
    LandZ=WaterZ=Moisture=Shade=0;
    if(!Basin || LocalXY.ContainsNaN()) return false;
    if(LocalXY.GetAbsMax()>Basin->axis.back()*100.f)
    {
        GrassModel::Vec Normal;
        if(!RangeGround || !RangeGround->sampleCentimetres(LocalXY.X,LocalXY.Y,LandZ,Normal)) return false;
        WaterZ=LandZ;
        return true;
    }
    const auto S=Basin->site(LocalXY.X*.01,LocalXY.Y*.01);
    LandZ=S.land*100; WaterZ=FMath::Max(LandZ,S.water*100);
    Moisture=S.wet; Shade=S.shade;
    return true;
}

bool ARiverValley::Plant(int32 Index,FVector& Position,FVector& Normal,float& Height,float& Dry) const
{
    Valley::Site S;
    float Size;
    if(!Basin || !Basin->meadow(Position.X*.01,Position.Y*.01,uint32(Index),S,Size,Dry)) return false;
    if(S.normal.z<FMath::Cos(FMath::DegreesToRadians(MaxSlopeDegrees))) return false;
    Position.Z=S.land*100;
    Normal=FVector(S.normal.x,S.normal.y,S.normal.z);
    Height*=Size;
    return true;
}

void ARiverValley::BuildSurfaces()
{
    // Read the logical instance array once, before submitting the terrain.
    // We need only the origin and two positive axis lengths. Avoid extracting
    // rotations for hundreds of thousands of patches on the game thread.
    const Valley::Fell::Shape Landscape(Basin->river,MountainHeightScale);
    Valley::MeadowCover Carpet(*Basin);
    for (const auto* Group:{Grass.Get(),SeedHeads.Get()})
    {
        for(const auto& Instance:Group->PerInstanceSMData)
        {
            const FMatrix& M=Instance.Transform;
            const FVector P=M.GetOrigin();
            Carpet.add(P.X*.01,P.Y*.01,M.GetScaledAxis(EAxis::X).Size(),M.GetScaledAxis(EAxis::Z).Size());
        }
    }
    // Emit a water triangle only where the matching land triangle intersects
    // the water table. Shared indices at the two mouths avoid double surfaces.
    const int N=Basin->n;
    FProcMeshSection River;
    TArray<int32> WaterIndices;
    WaterIndices.Init(INDEX_NONE,N*N);
    River.ProcVertexBuffer.Reserve(N*N/17);
    River.ProcIndexBuffer.Reserve(N*N/3);
    auto Wet=[&](int Id)
    {
        if (WaterIndices[Id]!=INDEX_NONE) return WaterIndices[Id];
        const auto& C=Basin->terrain[Id];
        FProcMeshVertex V;
        V.UV0=FVector2D(Basin->axis[Id%N],Basin->axis[Id/N]);
        V.Position=FVector(100*V.UV0.X,100*V.UV0.Y,100*C.water);
        V.Normal=FVector::UpVector;
        V.Tangent=FProcMeshTangent();
        V.UV1=FVector2D(C.water-C.land,C.bank);
        V.UV2=FVector2D(C.flowX,C.flowY);
        V.UV3=FVector2D(C.shade,C.cover);
        River.SectionLocalBox+=V.Position;
        WaterIndices[Id]=River.ProcVertexBuffer.Add(V);
        return WaterIndices[Id];
    };
    auto WaterTriangle=[&](int A,int B,int C)
    {
        if(Basin->terrain[A].bank<0 || Basin->terrain[B].bank<0 || Basin->terrain[C].bank<0)
            RiverTools::Tri(River,Wet(A),Wet(B),Wet(C));
    };
    // Two rows of scratch space keep peak memory bounded. Worker tasks write
    // disjoint plain arrays. Component updates stay on the game thread.
    constexpr int Batch=2*RiverTools::Tiles;
    static_assert(RiverTools::Tiles%2==0);
    const bool Collision=bTerrainCollision;
    const bool Mountains=MountainDetail!=EMountainDetail::Off;
    TArray<int32> GridIds[Batch];
    TArray<FProcMeshSection> Sections;
    Sections.SetNum(Batch);
    for(int Base=0;Base<TerrainTiles.Num();Base+=Batch)
    {
        ParallelFor(Batch,[&](int Slot)
        {
            const Valley::Grid::Patch Patch(N,Base+Slot,Mountains);
            auto& Land=Sections[Slot];
            auto& Ids=GridIds[Slot];
            Ids.Reset(Patch.vertices());
            Land.SectionLocalBox=FBox(ForceInit);
            Land.bEnableCollision=Collision;
            Land.ProcVertexBuffer.Reset(Patch.vertices());
            Land.ProcIndexBuffer.Reset(6*Patch.vertices());
            Patch.mesh([&](int K)
            {
                const int I=K%N,J=K/N;
                Ids.Add(K);
                const auto& C=Basin->terrain[K];
                FProcMeshVertex& V=Land.ProcVertexBuffer.AddDefaulted_GetRef();
                V.UV0=FVector2D(Basin->axis[I],Basin->axis[J]);
                V.Position=FVector(100*V.UV0.X,100*V.UV0.Y,100*C.land);
                V.Normal=FVector(C.normal.x,C.normal.y,C.normal.z);
                V.Tangent=FProcMeshTangent(FVector(C.normal.z,0,-C.normal.x).GetSafeNormal(),false);
                V.UV1=FVector2D(C.bank,C.wet);
                if(bHighlands)
                {
                    const auto H=Landscape.habitat(V.UV0.X,V.UV0.Y,C.bank,C.land,C.normal.z);
                    auto Pack=[](float T){return uint8(255*Valley::sat(T)+.5f);};
                    V.UV2=FVector2D(C.normal.x,C.normal.y);
                    V.UV3=FVector2D(C.shade,FMath::Clamp(H.path,-20.f,20.f));
                    V.Color=FColor(Pack(H.pasture*H.hay),Pack(H.bracken),Pack(H.cliff),Pack(C.cover));
                    Land.SectionLocalBox+=V.Position;
                    return;
                }
                V.UV2=FVector2D(C.normal.z,C.land);
                const bool Upland=Mountains &&
                    FMath::Max(FMath::Abs(V.UV0.X),FMath::Abs(V.UV0.Y))>174.f;
                V.UV3=FVector2D(C.shade,Upland?Valley::Mountain::timber(Basin->river,V.UV0.X,V.UV0.Y,C.land,C.bank,C.normal.z):C.cover);
                const float Burn=Basin->river.burn(Basin->axis[I],Basin->axis[J],C.bank);
                V.Color=FColor(uint8(C.canopy*255.f+.5f),uint8(Burn*255.f+.5f),Basin->river.region==Valley::Downs?255:0,Carpet.sample(I,J));
                Land.SectionLocalBox+=V.Position;
            },[&](int A,int B,int C){ RiverTools::Tri(Land,A,B,C); });
        });
        for(int Slot=0;Slot<Batch;++Slot)
        {
            const auto& Ids=GridIds[Slot];
            const auto& Indices=Sections[Slot].ProcIndexBuffer;
            for(int K=0;K<Indices.Num();K+=3)
                WaterTriangle(Ids[Indices[K]],Ids[Indices[K+1]],Ids[Indices[K+2]]);
            auto* Tile=TerrainTiles[Base+Slot].Get();
            Tile->SetCastShadow(bHighlands);
            Tile->SetCollisionEnabled(Collision?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
            Tile->SetProcMeshSection(0,Sections[Slot]);
        }
    }
    Channels->SetProcMeshSection(0,River);
}

void ARiverValley::RebuildMountains()
{
    if(!GetWorld()) return;
    const bool Enabled=MountainDetail!=EMountainDetail::Off;
    if(!Basin || Seed!=BuiltSeed || bHighlands || bBuiltHighlands || Basin->compactStrips!=Enabled ||
       MountainTiles.Num()!=Valley::Mountain::Sectors || MountainTiles.Contains(nullptr))
    {
        Rebuild();
        return;
    }
    if(Enabled)
    {
        BuildMountains(true);
        RefreshGroundCover();
    }
}

void ARiverValley::BuildMountains(bool KeepForest)
{
    using namespace Valley::Mountain;
    MountainTriangles=0;
    if(!KeepForest) TimberTriangles=0;
    HighestSummitMetres=0;
    SummitMetres=FVector::ZeroVector;
    RangeGround.Reset();
    if(!bCacheMountainShape || MountainDetail==EMountainDetail::Off) CachedShape.Reset();
    if(MountainDetail==EMountainDetail::Off)
    {
        BuildSummitOutcrops({});
        for(auto& Sector:MountainTiles)
        {
            Sector->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            if(Sector->GetNumSections()) Sector->ClearAllMeshSections();
        }
        return;
    }
    const bool Full=MountainDetail==EMountainDetail::Full;
    const double Start=FPlatformTime::Seconds();
    if(bCacheMountainShape && !CachedShape) CachedShape=MakeShared<RockCache>();
    auto* Cache=CachedShape.Get();
    Range Ridges(*Basin,FMath::Clamp(MountainHeightScale,.35f,1.55f),MountainViewHeightMetres);
    Ridges.traverse=MountainDetail==EMountainDetail::Traverse;
    Ridges.highlands=bHighlands;
    if(bHighlands) Ridges.geology.climate.lift=.29f*FMath::Clamp(MountainHeightScale,.35f,1.55f);
    // Work on plain buffers only. UObject calls and section submission stay
    // on the game thread. Group adjacent rays to amortise scheduling overhead.
    constexpr int Batch=16;
    static_assert(Columns%Batch==0);
    ParallelFor(Columns/Batch,[&](int Block)
    {
        for(int I=Block*Batch;I<(Block+1)*Batch;++I) Ridges.sample(*Basin,I,Cache);
    });
    std::vector<Column> Filtered(Columns);
    ParallelFor(Columns/Batch,[&](int Block)
    {
        for(int I=Block*Batch;I<(Block+1)*Batch;++I) Ridges.filter(I,Filtered[I]);
    });
    Ridges.profiles.swap(Filtered);
    const double Sampled=FPlatformTime::Seconds();
    auto Ground=MakeShared<Valley::Mountain::Surface>(Ridges);
    TOptional<Crests> Peaks;
    if(Ridges.traverse)
        Peaks.Emplace(Ridges,uint32(Seed),Ridges.geology.climate.lift);
    const bool Collision=bTerrainCollision;
    FVector Summits[Sectors]{};
    TArray<FProcMeshSection> Buffers;
    Buffers.SetNum(KeepForest?Sectors:Sectors*2);
    ParallelFor(Sectors,[&](int K)
    {
        auto& Surface=Buffers[K];
        const int Estimate=(1+Columns/Sectors)*(Full?Depth+1:Ridges.traverse?224:56)+Basin->mid+1;
        Surface.ProcVertexBuffer.Reserve(Estimate);
        Surface.ProcIndexBuffer.Reserve(Estimate*6);
        Surface.bEnableCollision=Collision;
        auto& Tile=Ground->sectors[K];
        Tile.reserve(Estimate);
        Ridges.mesh(*Basin,K,Full,[&](const Sample& A)
        {
            Tile.vertex(A);
            if(A.p.z>Summits[K].Z) Summits[K]=FVector(A.p.x,A.p.y,A.p.z);
            auto& V=Surface.ProcVertexBuffer.AddDefaulted_GetRef();
            V.Position=FVector(A.p.x*100,A.p.y*100,A.p.z*100);
            V.Normal=FVector(A.normal.x,A.normal.y,A.normal.z);
            V.Tangent=FProcMeshTangent(FVector(A.normal.z,0,-A.normal.x).GetSafeNormal(),false);
            V.UV0=FVector2D(A.normal.x,A.normal.y);
            V.UV1=FVector2D(A.shelter,A.exposure);
            const auto& H=A.horizon;
            V.UV2=FVector2D(H[0],H[1]);
            V.UV3=FVector2D(H[2],H[3]);
            V.Color=FColor(uint8(H[4]*255+.5f),uint8(H[5]*255+.5f),uint8(H[6]*255+.5f),uint8(H[7]*255+.5f));
            Surface.SectionLocalBox+=V.Position;
        },[&](int A,int B,int C)
        {
            Tile.triangle(A,B,C);
            RiverTools::Tri(Surface,A,B,C);
        });
        if(Peaks) RiverTools::Refine(Peaks.GetValue(),Tile,Surface,Summits[K]);
        if(KeepForest || bHighlands) return;
        auto& Woods=Buffers[K+Sectors];
        Woods.bEnableCollision=false;
        forest(*Basin,K,[&](const Crown& A)
        {
            auto& V=Woods.ProcVertexBuffer.AddDefaulted_GetRef();
            V.Position=FVector(A.p.x*100,A.p.y*100,A.p.z*100);
            V.Normal=FVector(A.normal.x,A.normal.y,A.normal.z);
            V.Tangent=FProcMeshTangent(FVector(A.normal.z,0,-A.normal.x).GetSafeNormal(),false);
            V.UV0=FVector2D(A.u,A.v);
            V.UV1=FVector2D(A.tint,A.light);
            Woods.SectionLocalBox+=V.Position;
        },[&](int A,int B,int C){RiverTools::Tri(Woods,A,B,C);});
    });
    RangeGround=MoveTemp(Ground);
    const double Meshed=FPlatformTime::Seconds();
    for(int K=0;K<Sectors;++K)
    {
        const auto& Surface=Buffers[K];
        MountainTriangles+=Surface.ProcIndexBuffer.Num()/3;
        HighestSummitMetres=FMath::Max(HighestSummitMetres,float(Surface.SectionLocalBox.Max.Z*.01));
        if(Summits[K].Z>SummitMetres.Z) SummitMetres=Summits[K];
        MountainTiles[K]->SetCollisionEnabled(Collision?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
        MountainTiles[K]->SetProcMeshSection(0,Surface);
        if(!KeepForest)
        {
            TimberTriangles+=Buffers[K+Sectors].ProcIndexBuffer.Num()/3;
            if(!bHighlands) MountainTiles[K]->SetProcMeshSection(1,Buffers[K+Sectors]);
            else if(MountainTiles[K]->GetNumSections()>1) MountainTiles[K]->ClearMeshSection(1);
        }
    }
    if(Peaks && bTravelDetail) BuildSummitOutcrops(Summits);
    else BuildSummitOutcrops({});
    UE_LOG(LogTemp,Display,TEXT("Valley mountains | %d rock, %d timber triangles, %.1f m peak, %.0f m half-width | sample %.2f ms, mesh %.2f ms, submit %.2f ms"),
        MountainTriangles,TimberTriangles,HighestSummitMetres,Outer,1000*(Sampled-Start),1000*(Meshed-Sampled),1000*(FPlatformTime::Seconds()-Meshed));
}

namespace RiverTools
{
FTransform StoneTransform(const Valley::Fell::Block& Block)
{
    const auto& P=Block.root;
    const auto& S=Block.scale;
    const FQuat Spin(FVector::UpVector,Block.yaw);
    const FQuat Bank(FVector::ForwardVector,Block.pitch);
    return FTransform(Spin*Bank,FVector(100*P.x,100*P.y,100*P.z),FVector(S.x,S.y,S.z));
}

void InstallStone(FStand& Blocks,UStaticMesh* Stone,const TArray<FTransform>& Transforms,int End,bool Collision)
{
    Blocks.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Blocks.ClearInstances();
    if(Transforms.IsEmpty()) return;
    Blocks.SetStaticMesh(Stone);
    Blocks.SetCullDistances(End*8/10,End);
    Blocks.SetCastShadow(true);
    Blocks.SetLODDistanceScale(.85f);
    Blocks.AddInstances(Transforms,false,false,false);
    // Bulk creation lets Chaos share each cooked mesh across its instances.
    if(Collision) Blocks.SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
}
}

void ARiverValley::BuildSummitOutcrops(TConstArrayView<FVector> Peaks)
{
    // Keep this set separate from the valley. Adjusting the height of
    // the range must move its rock without rebuilding every wall below.
    SummitBounds.Reset();
    TArray<FTransform> Transforms[FellRock::Crags];
    for(int I=0;I<Peaks.Num();++I)
    {
        const FVector& P=Peaks[I];
        if(P.Z<=0) continue;
        // Neighbouring sectors can share a high point.
        bool Shared=false;
        for(int J=0;J<I;++J)
            if(FVector::DistSquared2D(P,Peaks[J])<FMath::Square(392.)) { Shared=true; break; }
        if(Shared) continue;
        FBox Bounds(ForceInit);
        Valley::Fell::summitBeds(uint32(Seed),{float(P.X),float(P.Y),float(P.Z)},
            [&](float X,float Y,float& Z,GrassModel::Vec& Normal)
            {
                if(!RangeGround->sampleCentimetres(100.*X,100.*Y,Z,Normal,Valley::SurfaceNormal::Geometric)) return false;
                Z*=.01f;
                return true;
            },[&](const Valley::Fell::Block& Block)
            {
                const FTransform T=RiverTools::StoneTransform(Block);
                Bounds+=RockLibrary[Block.slot]->GetBoundingBox().TransformBy(T);
                Transforms[Block.slot].Add(T);
            });
        if(Bounds.IsValid) SummitBounds.Add(Bounds);
    }
    for(int I=0;I<SummitOutcrops.Num();++I)
        RiverTools::InstallStone(*SummitOutcrops[I],RockLibrary[I],Transforms[I],87000,bTerrainCollision);
}

void ARiverValley::BuildOutcrops()
{
    RockBounds.Init();
    TArray<FTransform> Transforms[FellRock::Slots];
    if((bHighlands || bTravelDetail) && (bHighlands || MountainDetail!=EMountainDetail::Off))
    {
        const Valley::Fell::Shape Landscape(Basin->river,MountainHeightScale);
        auto Add=[&](const Valley::Fell::Block& Block)
        {
            const auto& P=Block.root;
            const auto& S=Block.scale;
            // Root shade travels with the rock even beyond the last
            // shadow cascade. Reuse the litter channel on the terrain.
            if(bHighlands && Block.slot<FellRock::Crags+FellRock::Boulders)
            {
                const bool Crag=Block.slot<FellRock::Crags;
                const float Width=(Crag?3.3f:1.26f)*FMath::Max(S.x,S.y);
                Basin->shadeDisk(P.x,P.y,Width,Crag?.82f:.57f,true);
            }
            Transforms[Block.slot].Add(RiverTools::StoneTransform(Block));
        };
        Valley::Fell::outcrops(*Basin,bHighlands?&Landscape:nullptr,Add);
        if(bHighlands) Valley::Fell::enclosures(*Basin,Landscape,Add);
    }
    for(int I=0;I<Outcrops.Num();++I)
    {
        const int End=I<FellRock::Crags?144000:I<FellRock::Crags+FellRock::Boulders?28600:118000;
        RiverTools::InstallStone(*Outcrops[I],RockLibrary[I],Transforms[I],End,bTerrainCollision);
        if(Transforms[I].IsEmpty()) continue;
        const FBox Bounds=RockLibrary[I]->GetBoundingBox();
        for(const FTransform& T:Transforms[I]) RockBounds+=Bounds.TransformBy(T);
    }
}

void ARiverValley::BuildGroves()
{
    RiverTools::FGroup Stands[Valley::Mountain::StandTypes];
    if(bTravelDetail && !bHighlands && MountainDetail!=EMountainDetail::Off)
        Valley::Mountain::forestFloor(*Basin,[&](int I,const Valley::Individual& Tree)
        {
            Stands[I].Add(Tree,*Basin,*Library[Tree.slot]);
        });
    for(int I=0;I<Woodland.Num();++I)
        Stands[I].Install(Woodland[I],Library[Valley::Mountain::StandSlots[I]],21300.f,TreeDetailScale,bTreeShadows,true);
    TArray<RiverTools::FGroup> Groups;
    Groups.SetNum(Valley::MeshSlots);
    for(const auto& Specimen:Basin->plants) Groups[Specimen.slot].Add(Specimen,*Basin,*Library[Specimen.slot]);
    Trees=Shrubs=0;
    for(int I=0;I<Valley::Daisy;++I)
    {
        if(Valley::shrub(Valley::Family(I))) Shrubs+=Basin->count[I];
        else Trees+=Basin->count[I];
    }
    Herbs=Basin->ages[Valley::Herb];
    Rocks=Basin->count[Valley::Stone];
    Deadwood=Basin->ages[Valley::Snag]+Basin->ages[Valley::Fallen];
    for(int Slot=0;Slot<Groups.Num();++Slot)
    {
        const auto Family=Valley::familyOf(Slot);
        const bool Small=Valley::herb(Family);
        const float Range=Small?(Family==Valley::Bulrush?7750.f:4650.f):
            Family==Valley::Stone?13200.f:Valley::shrub(Family)?14400.f:bHighlands?122000.f:TreeCullDistance;
        const bool Shadow=bTreeShadows && (!Small || Family==Valley::Bulrush);
        Groups[Slot].Install(Groves[Slot],Library[Slot],Range,TreeDetailScale,Shadow,Small);
    }
}

void ARiverValley::BindPalette()
{
    Palette.Reset();
    for(auto* Parent:{bHighlands?FellGround.Get():Soil.Get(),bHighlands?FellWater.Get():Water.Get(),Branches.Get(),
                      bHighlands?FellCrown.Get():Leaves.Get(),Granite.Get(),bHighlands?FellHerb.Get():Wildflowers.Get()})
        Palette.Add(UMaterialInstanceDynamic::Create(Parent,this));
    Palette.Add(MountainRock?UMaterialInstanceDynamic::Create(MountainRock,this):nullptr);
    Palette.Add(Timberline?UMaterialInstanceDynamic::Create(Timberline,this):nullptr);
    Palette.Add(FellRockMaterial?UMaterialInstanceDynamic::Create(FellRockMaterial,this):nullptr);
    Palette.Add(FellBark?UMaterialInstanceDynamic::Create(FellBark,this):nullptr);
    Palette.Add(FellNeedles?UMaterialInstanceDynamic::Create(FellNeedles,this):nullptr);
    LiveTussocks=TussockSurface?UMaterialInstanceDynamic::Create(TussockSurface,this):nullptr;
    Palette.Add(LiveTussocks);
    for(auto& Group:Woodland)
    {
        Group->SetMaterial(0,Palette[RiverTools::Trunks]);
        Group->SetMaterial(1,Palette[RiverTools::Needles]);
    }
    if(auto* TreesFar=Palette[RiverTools::Forest].Get())
        TreesFar->SetScalarParameterValue(TEXT("TimberEnd"),bTravelDetail?213.f*GetCachedScalabilityCVars().ViewDistanceScale:0.f);
    for(auto& Group:Outcrops) Group->SetMaterial(0,Palette[RiverTools::Slate]);
    for(auto& Group:SummitOutcrops) Group->SetMaterial(0,Palette[RiverTools::Slate]);
    if(auto* Slate=Palette[RiverTools::Slate].Get())
    {
        Slate->SetScalarParameterValue(TEXT("SnowLine"),bHighlands?1080.f:Valley::Mountain::Profiles[Basin->river.region].snow);
        Slate->SetScalarParameterValue(TEXT("InvHeightScale"),1.f/FMath::Max(.001f,float(FMath::Abs(GetActorScale3D().Z))));
    }
    Palette[RiverTools::Silt]->SetScalarParameterValue(TEXT("Montane"),MountainDetail==EMountainDetail::Off?0.f:Basin->river.region==Valley::Gorge?2.f:1.f);
    if(auto* Peaks=Palette[RiverTools::Peaks].Get())
    {
        const auto& Profile=Valley::Mountain::Profiles[Basin->river.region];
        Peaks->SetScalarParameterValue(TEXT("SnowLine"),bHighlands?1080.f:Profile.snow);
        Peaks->SetScalarParameterValue(TEXT("TreeLine"),Profile.forest);
        Peaks->SetScalarParameterValue(TEXT("Sandstone"),Basin->river.region==Valley::Gorge?1.f:0.f);
        for(auto& Sector:MountainTiles)
        {
            Sector->SetMaterial(0,Peaks);
            Sector->SetMaterial(1,Palette[RiverTools::Forest]);
        }
    }
    const float End=FMath::Clamp(CullDistance,100.f,1000000.f)*.01f*GetCachedScalabilityCVars().ViewDistanceScale;
    const float FadeRange=Valley::SwardWindow::FadeEnd*GetActorTransform().GetScale3D().GetAbsMin();
    Palette[RiverTools::Silt]->SetScalarParameterValue(TEXT("GrassEndMetres"),bHighlands?FMath::Min(End,FadeRange):End);
    for(auto& Tile:TerrainTiles) Tile->SetMaterial(0,Palette[RiverTools::Silt]);
    Channels->SetMaterial(0,Palette[RiverTools::Current]);
    for(int Slot=0;Slot<Groves.Num();++Slot)
    {
        Groves[Slot]->SetMaterial(0,Palette[Slot>=Valley::HerbSlot?RiverTools::Herb:Slot>=Valley::StoneSlot?RiverTools::Rock:RiverTools::Wood]);
        if(Slot<Valley::DeadSlot) Groves[Slot]->SetMaterial(1,Palette[RiverTools::Spray]);
    }
}

void ARiverValley::SetStoneShade(FVector2D Center,float Reach,bool Bind)
{
    if(Palette.Num()!=RiverTools::Layers) return;
    for(const int I:{RiverTools::Silt,RiverTools::Peaks})
        if(auto* Layer=Palette[I].Get())
        {
            if(Bind) Layer->SetTextureParameterValue(TEXT("StoneShade"),StoneShade);
            Layer->SetVectorParameterValue(TEXT("StoneArea"),FLinearColor(Center.X,Center.Y,Reach,1.f/Valley::StoneContacts::Metres));
        }
}

void ARiverValley::SetSeason(EValleySeason NewSeason)
{
    Season=NewSeason;
    for(auto& Layer:Palette) if(Layer) Layer->SetScalarParameterValue(TEXT("Season"),float(Season));
    if(Basin && Palette.Num()==RiverTools::Layers)
    {
        // Optical depth varies by watershed. These are art-directed attenuation
        // coefficients in inverse centimetres, not chemistry measurements.
        const FLinearColor Absorption[]={
            {.015f,.0060f,.0057f},{.014f,.0081f,.0099f},{.0126f,.0094f,.0109f},
            {.0148f,.0087f,.0095f},{.0165f,.0066f,.0065f},
            {.013f,.0072f,.0069f},{.013f,.0083f,.0084f},{.0121f,.0119f,.019f}};
        const FLinearColor Scatter[]={
            {.0015f,.0036f,.0039f},{.0015f,.0028f,.0023f},{.0026f,.0031f,.0021f},
            {.0018f,.0033f,.0031f},{.0014f,.0024f,.0029f},
            {.002f,.0044f,.0037f},{.0024f,.0031f,.0031f},{.0031f,.0032f,.0022f}};
        static_assert(UE_ARRAY_COUNT(Absorption)==Valley::RegionCount && UE_ARRAY_COUNT(Scatter)==Valley::RegionCount);
        const int Zone=Basin->river.region;
        Palette[RiverTools::Current]->SetVectorParameterValue(TEXT("Scattering"),Scatter[Zone]);
        Palette[RiverTools::Current]->SetVectorParameterValue(TEXT("Absorption"),Absorption[Zone]);
        Palette[RiverTools::Current]->SetScalarParameterValue(TEXT("Speed"),Basin->river.climate.grade);
        if(bHighlands)
        {
            Palette[RiverTools::Current]->SetVectorParameterValue(TEXT("Scattering"),FLinearColor(.00054f,.0008f,.00089f,1));
            Palette[RiverTools::Current]->SetVectorParameterValue(TEXT("Absorption"),FLinearColor(.009f,.0057f,.0048f,1));
            Palette[RiverTools::Current]->SetScalarParameterValue(TEXT("Speed"),.52f);
        }
        Palette[RiverTools::Silt]->SetScalarParameterValue(TEXT("SnowLine"),MountainDetail==EMountainDetail::Off?(Zone==Valley::Alpine?116.f:174.f):900.f);
    }
    for(int Slot=Valley::HerbSlot;Slot<Groves.Num();++Slot)
    {
        const auto F=Valley::familyOf(Slot);
        const bool Dormant=(Season==EValleySeason::Winter && F!=Valley::Bulrush && F!=Valley::Heather)
            || (Season==EValleySeason::Autumn && (F==Valley::Buttercup || F==Valley::Poppy))
            || (Season==EValleySeason::Spring && (F==Valley::Heather || F==Valley::Fireweed));
        Groves[Slot]->SetVisibility(!Dormant);
    }
    if(!LiveMaterial && Basin) Super::SetWind(WindDirection,Strength,Speed);
    if(LiveMaterial) LiveMaterial->SetScalarParameterValue(TEXT("Season"),float(Season));
}

void ARiverValley::SetWind(FVector2D Direction,float Amplitude,float Rate)
{
    Super::SetWind(Direction,Amplitude,Rate);
    for(auto& Layer:Palette) if(Layer)
        Layer->SetVectorParameterValue(TEXT("Breeze"),FLinearColor(WindDirection.X,WindDirection.Y,Strength,Speed));
}
