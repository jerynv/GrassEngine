#include "GrassAssetBuilder.h"
#include "GrassModel.h"
#include "Math/Float16.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSourceData.h"
#include "Materials/MaterialInterface.h"
#include "Modules/ModuleManager.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "StaticMeshResources.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, GrassEngineEditor)

namespace
{
FVector3f ToUE(GrassModel::Vec V) { return FVector3f(V.x,V.y,V.z); }

class FSurface
{
    FMeshDescription& D;
    FStaticMeshAttributes Attr;
    FPolygonGroupID Slot;
    TArray<FVertexInstanceID> Indices;

public:
    FSurface(FMeshDescription& Description,FName SlotName,bool Ground) : D(Description), Attr(D)
    {
        Attr.Register();
        Attr.GetVertexInstanceUVs().SetNumChannels(Ground?4:7);
        Slot=D.CreatePolygonGroup();
        Attr.GetPolygonGroupMaterialSlotNames()[Slot]=SlotName;
    }

    int Add(const GrassModel::Vertex& V)
    {
        const auto Id=D.CreateVertex();
        // Match the half-precision parent positions in UV4/5. This avoids
        // even the last fraction of a millimetre of jump on a mesh swap.
        const auto Snap=[](float X) { return FFloat16(X).GetFloat(); };
        Attr.GetVertexPositions()[Id]=Attr.GetVertexInstanceUVs().GetNumChannels()>=7
            ? FVector3f(Snap(V.p.x),Snap(V.p.y),Snap(V.p.z)) : ToUE(V.p);
        const auto Instance=D.CreateVertexInstance(Id);
        Attr.GetVertexInstanceNormals()[Instance]=ToUE(V.normal);
        Attr.GetVertexInstanceTangents()[Instance]=ToUE(V.tangent);
        Attr.GetVertexInstanceBinormalSigns()[Instance]=1;
        auto UV=Attr.GetVertexInstanceUVs();
        UV.Set(Instance,0,FVector2f(V.u,V.t));
        UV.Set(Instance,1,FVector2f(V.tint,V.phase));
        UV.Set(Instance,2,FVector2f(V.length,V.seed));
        UV.Set(Instance,3,FVector2f(V.rootX,V.rootY));
        if (UV.GetNumChannels()>=7)
        {
            UV.Set(Instance,4,FVector2f(V.parent.x,V.parent.y));
            UV.Set(Instance,5,FVector2f(V.parent.z,V.nextScreen));
            UV.Set(Instance,6,FVector2f(V.parentU,V.parentT));
            // StaticMeshBuilder encodes linear vertex colors as sRGB bytes.
            // We need signed direction data with an exact zero at byte 128.
            const auto Pack=[](float C)
            {
                return uint8(128+FMath::RoundToInt(127.f*FMath::Clamp(C,-1.f,1.f)));
            };
            const auto B=GrassModel::cross(V.normal,V.tangent);
            const FColor Bytes(Pack(V.parentNormal.dot(V.tangent)),Pack(V.parentNormal.dot(B)),
                               Pack(V.parentNormal.dot(V.normal)),255);
            const auto Color=FLinearColor::FromSRGBColor(Bytes);
            Attr.GetVertexInstanceColors()[Instance]=FVector4f(Color.R,Color.G,Color.B,Color.A);
        }
        return Indices.Add(Instance);
    }

    void Face(int A,int B,int C)
    {
        D.CreateTriangle(Slot,{Indices[A],Indices[B],Indices[C]});
    }
};

UStaticMesh* MakeAsset(const FString& Path, UMaterialInterface* Material, bool Ground, bool Flowering)
{
    if (!Material) return nullptr;
    const FName Name(*FPackageName::GetLongPackageAssetName(Path));
    UPackage* Package=CreatePackage(*Path);
    Package->FullyLoad();
    UStaticMesh* Mesh=FindObject<UStaticMesh>(Package,*Name.ToString());
    if (!Mesh)
    {
        Mesh=NewObject<UStaticMesh>(Package,Name,RF_Public|RF_Standalone|RF_Transactional);
        FAssetRegistryModule::AssetCreated(Mesh);
    }
    Mesh->Modify();
    Mesh->GetStaticMaterials().Reset();
    const FName Slot=Mesh->AddMaterial(Material);
    const int32 Count=Ground?1:UE_ARRAY_COUNT(GrassModel::Levels);
    Mesh->SetNumSourceModels(Count);
    Mesh->SetAutoComputeLODScreenSize(false);
    Mesh->SetLightMapCoordinateIndex(0);
    Mesh->GetNaniteSettings().bEnabled=false;
    for (int32 Level=0;Level<Count;++Level)
    {
        auto& Source=Mesh->GetSourceModel(Level);
        Source.BuildSettings.bRecomputeNormals=false;
        Source.BuildSettings.bRecomputeTangents=false;
        Source.BuildSettings.bGenerateLightmapUVs=false;
        Source.BuildSettings.bBuildReversedIndexBuffer=false;
        Source.BuildSettings.DistanceFieldResolutionScale=0;
        Source.ReductionSettings.BaseLODModel=Level;
        Source.ReductionSettings.PercentTriangles=1.f;
        Source.ReductionSettings.PercentVertices=1.f;
        Source.ScreenSize.Default=GrassModel::Levels[Level].screen;
        FMeshDescription Description;
        FSurface Surface(Description,Slot,Ground);
        if (!Ground)
        {
            GrassModel::buildPatch(Level,Flowering?1:0,
                [&](const GrassModel::Vertex& V) { return Surface.Add(V); },
                [&](int A,int B,int C) { Surface.Face(A,B,C); });
        }
        else
        {
            // 40 cm grid near the plants. Extend it into a low-cost distant backdrop.
            constexpr int Half=152;
            constexpr int Stride=2*Half+1;
            const auto Coord=[](int I) {
                const float Offset=FMath::Max(0,FMath::Abs(I)-125);
                return 40.f*I+FMath::Sign(I)*Offset*Offset*20.f;
            };
            for(int Row=-Half;Row<=Half;++Row)
            {
                for (int Col=-Half;Col<=Half;++Col)
                {
                    const float X=Coord(Col),Y=Coord(Row);
                    const float Far=GrassModel::smooth((FMath::Max(FMath::Abs(X),FMath::Abs(Y))-5000.f)/8500.f);
                    const float H=GrassModel::ground(X,Y)+Far*(520.f+1300.f*GrassModel::noise(X*.00026f,Y*.00026f,782));
                    const auto N=GrassModel::normal(X,Y);
                    const auto Tangent=GrassModel::Vec{N.z,0,-N.x}.unit();
                    const int I=Surface.Add({{X,Y,H},N,Tangent,X*.01f,Y*.01f,
                        GrassModel::noise(X*.0023f,Y*.0023f,1337),
                        GrassModel::noise(X*.009f,Y*.009f,1338),Far,0});
                    if(Row>-Half && Col>-Half)
                    {
                        Surface.Face(I-Stride-1,I-1,I);
                        Surface.Face(I-Stride-1,I,I-Stride);
                    }
                }
            }
        }
        Mesh->CreateMeshDescription(Level,MoveTemp(Description));
        UStaticMesh::FCommitMeshDescriptionParams Commit;
        Commit.bUseHashAsGuid=true;
        Mesh->CommitMeshDescription(Level,Commit);
        if(!Ground)
        {
            // At the last level the per-blade shadow has already contracted.
            FMeshSectionInfo Info=Mesh->GetSectionInfoMap().Get(Level,0);
            Info.bCastShadow=Level+1<Count;
            Mesh->GetSectionInfoMap().Set(Level,0,Info);
        }
    }
    if (!Ground)
    {
        // Leave room for wind and the wider parent strips in the spatial tree.
        // LOD projection itself uses the unexpanded render-data sphere.
        Mesh->SetPositiveBoundsExtension(FVector(46));
        Mesh->SetNegativeBoundsExtension(FVector(46));
    }
    Mesh->CreateBodySetup();
    if (Ground) Mesh->GetBodySetup()->CollisionTraceFlag=CTF_UseComplexAsSimple;
    Mesh->Build(true);
    FStaticMeshCompilingManager::Get().FinishCompilation({Mesh});
    Mesh->MarkPackageDirty();
    return Mesh;
}
}

UStaticMesh* UGrassAssetBuilder::BakePatch(UMaterialInterface* Material,bool Flowering)
{
    return MakeAsset(Flowering?TEXT("/GrassEngine/Meadow/SM_Fescue"):TEXT("/GrassEngine/Meadow/SM_Sward"),
        Material,false,Flowering);
}

UStaticMesh* UGrassAssetBuilder::BakeGround(UMaterialInterface* Material)
{
    return MakeAsset(TEXT("/Game/SM_Hills"),Material,true,false);
}

int32 UGrassAssetBuilder::Triangles(UStaticMesh* Mesh,int32 Level)
{
    return Mesh && Level>=0 && Level<Mesh->GetNumLODs() ? Mesh->GetNumTriangles(Level):0;
}

bool UGrassAssetBuilder::HasGrassTransitions(UHierarchicalInstancedStaticMeshComponent* Component)
{
    if(!Component)return false;
    UStaticMesh* Mesh=Component->GetStaticMesh();
    if(!Mesh)return false;
    if(Mesh->IsCompiling()) FStaticMeshCompilingManager::Get().FinishCompilation({Mesh});
    const auto* Data=Mesh->GetRenderData();
    if(!Data || Data->LODResources.Num()!=GrassModel::LevelCount)return false;
    for(int L=0;L<GrassModel::LevelCount;++L)
    {
        const auto& Resource=Data->LODResources[L];
        if(Resource.Sections.Num()!=1 || Resource.Sections[0].bCastShadow!=(L+1<GrassModel::LevelCount) ||
            Resource.GetNumTexCoords()!=7 ||
            Resource.VertexBuffers.ColorVertexBuffer.GetNumVertices()!=Resource.GetNumVertices() ||
            !FMath::IsNearlyEqual(Data->ScreenSize[L].GetValue(),GrassModel::Levels[L].screen))
        {
            UE_LOG(LogTemp,Warning,TEXT("Incomplete transition streams %s level %d, UV %d color %d/%d screen %g"),
                *Mesh->GetName(),L,Resource.GetNumTexCoords(),Resource.VertexBuffers.ColorVertexBuffer.GetNumVertices(),
                Resource.GetNumVertices(),Data->ScreenSize[L].GetValue());
            return false;
        }
        // The last level maps every vertex to itself. Even a systematic
        // color-space error leaves positions and silhouette tests unchanged.
        if (L==GrassModel::LevelCount-1)
        {
            const auto& Colors=Resource.VertexBuffers.ColorVertexBuffer;
            for(uint32 I=0;I<Colors.GetNumVertices();++I)
            {
                if(Colors.VertexColor(I)!=FColor(128,128,255,255))
                {
                    UE_LOG(LogTemp,Warning,TEXT("Encoded normal changed during the mesh build for %s"),*Mesh->GetName());
                    return false;
                }
            }
        }
    }
    int32 Start,End;
    Component->GetCullDistances(Start,End);
    const auto& Settings=Component->GetCustomPrimitiveData().Data;
    UE_LOG(LogTemp,Display,TEXT("Grass profile %s | WPO %d fade %d-%d radius %.4f built %d average %s"),
        *Mesh->GetName(),Component->GetWorldPositionOffsetDisableDistance(),Start,End,
        Settings.IsEmpty()?-1:Settings[0],int(Component->IsTreeFullyBuilt()),*Component->GetAverageScale().ToString());
    return Component->GetWorldPositionOffsetDisableDistance()==0 && End>0 &&
        Start==FMath::RoundToInt(End*GrassModel::FadeStart) &&
        !Settings.IsEmpty() && FMath::IsFinite(Settings[0]) && Settings[0]>0;
}

float UGrassAssetBuilder::HeightAt(float X,float Y)
{
    return GrassModel::ground(X,Y);
}
