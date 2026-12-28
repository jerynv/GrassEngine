#include "GrassAssetBuilder.h"
#include "FloraModel.h"
#include "Minerals.h"
#include "GrassTile.h"
#include "CragTile.h"
#include "PineTile.h"
#include "CloudCells.h"
#include "Async/ParallelFor.h"
#include "ValleyModel.h"
#include "HerbModel.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSourceData.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "UObject/Package.h"

namespace SpecimenAssets
{
template<class T>
T* Asset(const FString& Name)
{
    const FString Path=TEXT("/GrassEngine/Valley/")+Name;
    UPackage* Package=CreatePackage(*Path);
    Package->FullyLoad();
    T* Object=FindObject<T>(Package,*Name);
    if (!Object)
    {
        Object=NewObject<T>(Package,FName(*Name),RF_Public|RF_Standalone|RF_Transactional);
        FAssetRegistryModule::AssetCreated(Object);
    }
    Object->Modify();
    return Object;
}

FVector3f Vector(GrassModel::Vec V) { return FVector3f(V.x,V.y,V.z); }

struct FBuilder
{
    FMeshDescription& Desc;
    FStaticMeshAttributes Attributes;
    TArray<FVertexInstanceID> Verts;
    FPolygonGroupID Wood,Crown;
    float Species;

    FBuilder(FMeshDescription& Data,UStaticMesh* Mesh,int Family)
        : Desc(Data),Attributes(Data),Species(float(Family))
    {
        Attributes.Register();
        Attributes.GetVertexInstanceUVs().SetNumChannels(4);
        Wood=Desc.CreatePolygonGroup();
        Attributes.GetPolygonGroupMaterialSlotNames()[Wood]=Mesh->GetStaticMaterials()[0].MaterialSlotName;
        if (Mesh->GetStaticMaterials().Num()>1)
        {
            Crown=Desc.CreatePolygonGroup();
            Attributes.GetPolygonGroupMaterialSlotNames()[Crown]=Mesh->GetStaticMaterials()[1].MaterialSlotName;
        }
    }
    int Add(const Flora::Vertex& V)
    {
        const FVertexID Id=Desc.CreateVertex();
        Attributes.GetVertexPositions()[Id]=Vector(V.p);
        const auto Instance=Desc.CreateVertexInstance(Id);
        Attributes.GetVertexInstanceNormals()[Instance]=Vector(V.normal);
        Attributes.GetVertexInstanceTangents()[Instance]=Vector(V.tangent);
        Attributes.GetVertexInstanceBinormalSigns()[Instance]=1.f;
        auto Channels=Attributes.GetVertexInstanceUVs();
        Channels.Set(Instance,0,FVector2f(V.u,V.v));
        Channels.Set(Instance,1,FVector2f(V.tint,V.ambient));
        Channels.Set(Instance,2,FVector2f(V.sway,V.drop));
        Channels.Set(Instance,3,FVector2f(Species,0));
        return Verts.Add(Instance);
    }
    void Face(int A,int B,int C,bool Leaf)
    {
        Desc.CreateTriangle(Leaf?Crown:Wood,{Verts[A],Verts[B],Verts[C]});
    }

    // Project a subdivided cube onto a superellipsoid, erode the corners, then
    // blend smooth and faceted normals for glacial blocks and smaller cobbles.
    void Boulder(uint32 Seed,int Level)
    {
        using namespace GrassModel;
        const int Steps=Level==0?6:Level==1?3:1;
        auto Point=[&](Vec P)
        {
            Vec V=P.unit();
            const float Warp=.8f+.42f*noise(V.x*1.6f+V.z*.8f,V.y*1.6f-V.z*.87f,Seed);
            V=(V*.65f+P*.35f)*Warp;
            V.z=std::min(.81f+V.x*.11f-V.y*.24f,V.z);
            V.x+=.18f*V.z;
            return V*100.f;
        };
        auto Triangle=[&](Vec A,Vec B,Vec C)
        {
            const Vec Flat=cross(C-A,B-A).unit();
            auto Corner=[&](Vec P)
            {
                const Vec N=(Flat*.67f+P.unit()*.33f).unit();
                const Vec T=cross(N,std::abs(N.z)<.9f ? Up : Vec{1,0,0}).unit();
                return Add({P,N,T,P.x*.01f,P.y*.01f,.5f,sat(.59f+P.z*.0048f),0,0});
            };
            const int I=Corner(A),J=Corner(B),K=Corner(C);
            Face(I,J,K,false);
        };
        const Vec Axes[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        for(const Vec Dir:Axes)
        {
            const Vec U=cross(Dir,Dir.z==0 ? Up : Vec{1,0,0});
            const Vec V=cross(Dir,U);
            auto P=[&](int X,int Y) { return Point(Dir+U*(2.f*X/Steps-1)+V*(2.f*Y/Steps-1)); };
            for(int J=0;J<Steps;++J) for(int I=0;I<Steps;++I)
            {
                const Vec A=P(I,J), B=P(I+1,J), C=P(I+1,J+1), D=P(I,J+1);
                Triangle(A,D,C);
                Triangle(A,C,B);
            }
        }
    }
};
}

static UTexture2D* BakeMasks(const TCHAR* Name,int Size,void (*Bake)(uint8*))
{
    UTexture2D* Tex=SpecimenAssets::Asset<UTexture2D>(Name);
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(Size*Size*4);
    Bake(Pixels.GetData());
    Tex->Source.Init(Size,Size,1,1,TSF_BGRA8,Pixels.GetData());
    Tex->SRGB=false;
    Tex->CompressionSettings=TC_Masks;
    Tex->MipGenSettings=TMGS_SimpleAverage;
    Tex->PostEditChange();
    Tex->MarkPackageDirty();
    return Tex;
}

UTexture2D* UGrassAssetBuilder::BakeGrassTile()
{
    return BakeMasks(TEXT("T_GrassBed"),GrassTile::Size,GrassTile::bake);
}

UTexture2D* UGrassAssetBuilder::BakeCragTile()
{
    return BakeMasks(TEXT("T_Crag"),CragTile::Size,CragTile::bake);
}

UTexture2D* UGrassAssetBuilder::BakePineTile()
{
    return BakeMasks(TEXT("T_Pines"),PineTile::Size,PineTile::bake);
}

UVolumeTexture* UGrassAssetBuilder::BakeCloudCells()
{
    constexpr int Side=CloudCells::Size;
    constexpr int Slice=4*Side*Side;
    const CloudCells::Tile Tile;
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(Side*Slice);
    ParallelFor(Side,[&](int Z)
    {
        uint8* Plane=Pixels.GetData()+Z*Slice;
        Tile.bakeSlice(Plane,Z);
        for(int I=0;I<Slice;I+=4) Swap(Plane[I],Plane[I+2]); // RGBA to BGRA
    });
    auto* Tex=SpecimenAssets::Asset<UVolumeTexture>(TEXT("T_CloudCells"));
    Tex->PreEditChange(nullptr);
    Tex->Source.Init(Side,Side,Side,1,TSF_BGRA8,Pixels.GetData());
    Tex->SRGB=false;
    Tex->NeverStream=true;
    Tex->Filter=TF_Bilinear;
    Tex->CompressionSettings=TC_VectorDisplacementmap;
    Tex->MipGenSettings=TMGS_NoMipmaps;
    Tex->PostEditChange();
    Tex->MarkPackageDirty();
    return Tex;
}

UTexture2D* UGrassAssetBuilder::BakeMinerals()
{
    UTexture2D* Tex=SpecimenAssets::Asset<UTexture2D>(TEXT("T_Minerals"));
    constexpr int Size=Minerals::Size;
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(Size*Size*4);
    ParallelFor(Size,[&](int Row){ Minerals::bakeRow(Pixels.GetData()+Row*4*Size,Row); });
    Tex->Source.Init(Size,Size,1,1,TSF_BGRA8,Pixels.GetData());
    Tex->SRGB=false;
    Tex->CompressionSettings=TC_Masks;
    Tex->MipGenSettings=TMGS_SimpleAverage;
    Tex->PostEditChange();
    Tex->MarkPackageDirty();
    return Tex;
}

UTexture2D* UGrassAssetBuilder::BakeAtlas()
{
    UTexture2D* Tex=SpecimenAssets::Asset<UTexture2D>(TEXT("T_Shoots"));
    constexpr int Size=Flora::AtlasSize;
    TArray<uint8> Bytes;
    Bytes.SetNumZeroed(Size*Size*4);
    Flora::makeAtlas(Bytes.GetData());
    for(int I=0;I<Bytes.Num();I+=4) Swap(Bytes[I],Bytes[I+2]);
    Tex->Source.Init(Size,Size,1,1,TSF_BGRA8,Bytes.GetData());
    Tex->SRGB=false;
    Tex->CompressionSettings=TC_Masks;
    Tex->AddressX=TA_Clamp;
    Tex->AddressY=TA_Clamp;
    Tex->bDoScaleMipsForAlphaCoverage=true;
    Tex->AlphaCoverageThresholds=FVector4(0,0,0,.42);
    Tex->MipGenSettings=TMGS_SimpleAverage;
    Tex->PostEditChange();
    Tex->MarkPackageDirty();
    return Tex;
}

UStaticMesh* UGrassAssetBuilder::BakeSpecimen(int32 Slot,UMaterialInterface* Bark,UMaterialInterface* Leaves,UMaterialInterface* Granite,UMaterialInterface* Herb)
{
    if(Slot<0 || Slot>=Valley::MeshSlots || !Bark || !Leaves || !Granite || !Herb) return nullptr;
    static_assert(int(Flora::Species::Elder)==int(Valley::Elder));
    const Valley::Family Family=Valley::familyOf(Slot);
    const bool Rock=Family==Valley::Stone;
    const bool Small=Valley::herb(Family);
    const bool Dead=Slot>=Valley::DeadSlot && Slot<Valley::StoneSlot;
    const uint32 Seed=GrassModel::hash(7717u+uint32(Dead?Family*Valley::Variants:Slot));
    auto* Mesh=SpecimenAssets::Asset<UStaticMesh>(FString::Printf(TEXT("SM_Specimen_%02d"),Slot));
    Mesh->GetStaticMaterials().Reset();
    Mesh->AddMaterial(Rock?Granite:Small?Herb:Bark);
    if (!Rock && !Dead && !Small) Mesh->AddMaterial(Leaves);
    Mesh->SetNumSourceModels(3);
    Mesh->SetAutoComputeLODScreenSize(false);
    Mesh->SetLightMapCoordinateIndex(0);
    Mesh->GetNaniteSettings().bEnabled=false;
    for(int Level=0;Level<3;++Level)
    {
        auto& Model=Mesh->GetSourceModel(Level);
        Model.BuildSettings.bRecomputeNormals=false;
        Model.BuildSettings.bRecomputeTangents=false;
        Model.BuildSettings.bGenerateLightmapUVs=false;
        Model.BuildSettings.bBuildReversedIndexBuffer=false;
        Model.BuildSettings.bUseFullPrecisionUVs=true;
        Model.BuildSettings.DistanceFieldResolutionScale=0.f;
        Model.ReductionSettings.BaseLODModel=Level;
        Model.ReductionSettings.PercentTriangles=1.f;
        Model.ReductionSettings.PercentVertices=1.f;
        Model.ScreenSize.Default=Level==0?1.f:Level==1?(Rock||Small?.17f:.46f):(Rock||Small?.048f:.19f);
        FMeshDescription Data;
        SpecimenAssets::FBuilder Builder(Data,Mesh,Family);
        auto Add=[&](const Flora::Vertex& V){ return Builder.Add(V); };
        auto Face=[&](int A,int B,int C,bool Leaf){ Builder.Face(A,B,C,Leaf); };
        if (Small) HerbModel::build(Family,Seed,Level,Add,Face);
        else if (Rock) Builder.Boulder(Seed,Level);
        else if (Dead) Flora::buildDead(Flora::Species(Family),Seed,Level,Add,Face);
        else Flora::build(Flora::Species(Family),Seed,Level,Add,Face,
                          Valley::shrub(Family)?Flora::Form::Full:Flora::Form(Slot%Valley::Variants));
        Mesh->CreateMeshDescription(Level,MoveTemp(Data));
        UStaticMesh::FCommitMeshDescriptionParams Commit;
        Commit.bUseHashAsGuid=true;
        Mesh->CommitMeshDescription(Level,Commit);
    }
    if (!Rock && !Dead)
    {
        Mesh->SetPositiveBoundsExtension(FVector(Small?12:32));
        Mesh->SetNegativeBoundsExtension(FVector(Small?12:32));
    }
    Mesh->CreateBodySetup();
    Mesh->Build(true);
    FStaticMeshCompilingManager::Get().FinishCompilation({Mesh});
    Mesh->MarkPackageDirty();
    return Mesh;
}
