#include "GrassField.h"
#include "GrassBatchComponent.h"
#include "GrassModel.h"
#include "GrassBlend.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "StaticMeshCompiler.h"
#endif

#if !UE_BUILD_SHIPPING
#include "GrassCapture.h"
#endif

namespace
{
using FInstances = UHierarchicalInstancedStaticMeshComponent;

void Configure(FInstances* Component, USceneComponent* Root)
{
    Component->SetupAttachment(Root);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    Component->SetGenerateOverlapEvents(false);
    Component->SetAffectDistanceFieldLighting(false);
    Component->SetReceivesDecals(false);
    Component->SetCastShadow(false);
}

struct FBatch
{
    TArray<FTransform> Transforms;
    TArray<float> Parameters;
    FVector MinScale=FVector(UE_BIG_NUMBER),MaxScale=FVector::ZeroVector;

    void Install(FInstances* Component, UStaticMesh* Mesh, float Distance, float DetailScale, bool CastShadows) const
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

template<typename T>
T* DefaultAsset(const TCHAR* Path)
{
    // The asset baker itself runs once before these packages exist.
    if (!FPackageName::DoesPackageExist(Path)) return nullptr;
    return ConstructorHelpers::FObjectFinder<T>(Path).Object;
}
}

AGrassField::AGrassField()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FieldRoot")));
#if WITH_EDITORONLY_DATA
    // The UE 5.8 editor skips bulk instance data when the native class at a
    // saved subobject path changes. Keep just the two old archetypes available
    // to the loader. New fields never instantiate or draw legacy components.
    if(HasAnyFlags(RF_ClassDefaultObject))
    {
        for(const FName Name:{FName(TEXT("Grass")),FName(TEXT("SeedHeads"))})
        {
            auto* Legacy=CreateDefaultSubobject<FInstances>(Name);
            Configure(Legacy,RootComponent);
            Legacy->SetFlags(RF_Transient|RF_TextExportTransient);
        }
    }
#endif
    Grass=CreateDefaultSubobject<UGrassBatchComponent>(TEXT("BladeBatch"));
    SeedHeads=CreateDefaultSubobject<UGrassBatchComponent>(TEXT("FlowerBatch"));
    Configure(Grass,RootComponent);
    Configure(SeedHeads,RootComponent);
    ClumpMesh=DefaultAsset<UStaticMesh>(TEXT("/GrassEngine/Meadow/SM_Sward"));
    FloweringMesh=DefaultAsset<UStaticMesh>(TEXT("/GrassEngine/Meadow/SM_Fescue"));
    Material=DefaultAsset<UMaterialInterface>(TEXT("/GrassEngine/Meadow/M_Blade"));
}

int32 AGrassField::GetPatchCount() const
{
    return (Grass ? Grass->GetInstanceCount() : 0) + (SeedHeads ? SeedHeads->GetInstanceCount() : 0);
}

void AGrassField::PostLoad()
{
    Super::PostLoad();
    // Generated valleys intentionally save null references to their transient
    // components. Fields saved before 0.3.1 point at the old HISM exports.
    auto Restore=[this](TObjectPtr<FInstances>& Reference,FName Name)
    {
        if(Reference && Reference->IsA<UGrassBatchComponent>())return;
        auto* Batch=CastChecked<UGrassBatchComponent>(GetDefaultSubobjectByName(Name));
#if WITH_EDITOR
        if(auto* Old=Reference.Get();Old && Old->GetOuter()==this)
        {
            Old->ConditionalPostLoad();
            // Copy the editable component properties, then transfer the two
            // native streams. Preserve exact matrices, order and per-patch
            // material data even when the original traced terrain has moved.
            UEngine::FCopyPropertiesForUnrelatedObjectsParams Params;
            Params.bDoDelta=false;
            Params.bClearReferences=false;
            UEngine::CopyPropertiesForUnrelatedObjects(Old,Batch,Params);
            Batch->PerInstanceSMData=MoveTemp(Old->PerInstanceSMData);
            Batch->PerInstanceSMCustomData=MoveTemp(Old->PerInstanceSMCustomData);
            Batch->InvalidateInstanceDataTracking();
            // The old tree belongs to the old primitive. Complete this one
            // rebuild on upgrade so even a cold editor load has valid bounds
            // before registration. Ordinary fields still build asynchronously.
            if(UStaticMesh* Mesh=Batch->GetStaticMesh();Mesh && Mesh->IsCompiling())
                FStaticMeshCompilingManager::Get().FinishCompilation({Mesh});
            Batch->BuildTreeIfOutdated(false,true);
            Old->DestroyComponent();
        }
#endif
        Reference=Batch;
    };
    Restore(Grass,TEXT("BladeBatch"));
    Restore(SeedHeads,TEXT("FlowerBatch"));
}

void AGrassField::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    // Upgrade serialized fields without scattering them again. Transient
    // valley instances are initialized by Rebuild instead.
    if (!bHasBuiltField) return;
    for (auto* Group:{Grass.Get(),SeedHeads.Get()}) if (Group && Group->GetInstanceCount()>0)
    {
        GrassBlend::Range(*Group,FMath::Clamp(CullDistance,100.f,1000000.f));
        // The saved tree can be usable while a fresh one builds. The
        // completion callback updates this value if the scale range changes.
        GrassBlend::Profile(*Group,Group->GetAverageScale());
    }
}

void AGrassField::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    // Never trace terrain while dragging an actor. A new flat field is useful immediately.
    if (ClumpMesh && Surface==EGrassSurface::Plane && !bHasBuiltField && ClumpCount<=20000)
        Rebuild();
}

#if WITH_EDITOR
bool AGrassField::BakeDensity()
{
    if (!DensityTexture)
    {
        DensitySamples.Empty();
        BakedMaskSize=FIntPoint(0,0);
        return true;
    }
    auto& Source=DensityTexture->Source;
    FImage Pixels;
    if (!Source.IsValid() || Source.GetSizeX()>2048 || Source.GetSizeY()>2048 ||
        Source.GetNumBlocks()!=1 || !Source.GetMipImage(Pixels,0) || Pixels.NumSlices!=1)
    {
        UE_LOG(LogTemp,Warning,TEXT("Grass field retained. Use a single 2D density source up to 2048 x 2048."));
        return false;
    }
    Pixels.ChangeFormat(ERawImageFormat::BGRA8,EGammaSpace::Linear);
    BakedMaskSize=FIntPoint(Pixels.SizeX,Pixels.SizeY);
    DensitySamples.SetNumUninitialized(Pixels.SizeX*Pixels.SizeY);
    const auto Colors=Pixels.AsBGRA8();
    for (int32 I=0;I<DensitySamples.Num();++I) DensitySamples[I]=Colors[I].R;
    return true;
}
#endif

void AGrassField::Rebuild()
{
    if (!GetWorld()) return;
#if WITH_EDITOR
    if (!GetWorld()->IsGameWorld())
    {
        if(!Grass->HasAnyFlags(RF_Transient)) Modify();
        if (!BakeDensity()) return;
    }
#endif
    if (!ClumpMesh)
    {
        Grass->ClearInstances();
        SeedHeads->ClearInstances();
        bHasBuiltField=false;
        return;
    }
    const int32 Count=FMath::Clamp(ClumpCount,1,500000);
    const auto WorldTransform=GetActorTransform();
    const float SlopeLimit=FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxSlopeDegrees,0.f,89.f)));
    const float Fraction=FloweringMesh ? FMath::Clamp(FloweringFraction,0.f,1.f):0.f;
    const FVector Trace(0,0,FMath::Max(TraceHalfHeight,1.f));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(GrassProjection),false,this);
    const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    FBatch Batches[2];
    const int32 ExpectedHeads=FMath::RoundToInt(Count*Fraction);
    Batches[0].Transforms.Reserve(Count-ExpectedHeads);
    Batches[1].Transforms.Reserve(ExpectedHeads);
    Batches[0].Parameters.Reserve(2*(Count-ExpectedHeads));
    Batches[1].Parameters.Reserve(2*ExpectedHeads);
    const float FieldScale=WorldTransform.GetScale3D().GetAbsMin();

    const float Ex=FMath::Clamp(FMath::Abs(Extent.X),1.,1000000.);
    const float Ey=FMath::Clamp(FMath::Abs(Extent.Y),1.,1000000.);
    const bool Masked=!DensitySamples.IsEmpty() && int64(BakedMaskSize.X)*BakedMaskSize.Y==DensitySamples.Num();
    GrassModel::scatter(Count,Ex,Ey,uint32(Seed),
        [&](int Index,const GrassModel::Patch& P)
        {
            if (Masked && GrassModel::random01(uint32(Index)+uint32(Seed),79) >=
                GrassModel::density(DensitySamples.GetData(),BakedMaskSize.X,BakedMaskSize.Y,
                                    .5f+.5f*P.x/Ex,.5f+.5f*P.y/Ey)) return;
            FVector Position(P.x,P.y,0);
            FVector Normal=FVector::UpVector;
            if (Surface==EGrassSurface::TraceWorldStatic)
            {
                const FVector Point=WorldTransform.TransformPosition(Position);
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByObjectType(Hit,Point+Trace,Point-Trace,Objects,Query)
                    || Hit.ImpactNormal.Z<SlopeLimit) return;
                Position=WorldTransform.InverseTransformPosition(Hit.ImpactPoint);
                Normal=WorldTransform.InverseTransformVectorNoScale(Hit.ImpactNormal).GetSafeNormal();
            }
            else if (Surface==EGrassSurface::DemonstrationHills)
            {
                const auto N=GrassModel::normal(P.x,P.y);
                if (N.z<SlopeLimit) return;
                Position.Z=GrassModel::ground(P.x,P.y);
                Normal=FVector(N.x,N.y,N.z);
            }
            float Height=P.height, Dry=P.dry;
            if (!Plant(Index,Position,Normal,Height,Dry)) return;
            const FQuat Rotation=FQuat::FindBetweenNormals(FVector::UpVector,Normal)*FQuat(FVector::UpVector,P.yaw);
            const float Chance=GrassModel::random01(uint32(Index)+uint32(Seed),73);
            FBatch& Batch=Batches[Chance<Fraction ? 1 : 0];
            const float Border=FMath::Min(Ex-FMath::Abs(P.x),Ey-FMath::Abs(P.y));
            const float Taper=EdgeFade>0 ? .08f+.92f*GrassModel::smooth(Border/EdgeFade):1.f;
            const FVector PatchScale(P.spread,P.spread,Height*Taper);
            Batch.MinScale=Batch.MinScale.ComponentMin(PatchScale);
            Batch.MaxScale=Batch.MaxScale.ComponentMax(PatchScale);
            Batch.Transforms.Emplace(Rotation,Position,PatchScale);
            Batch.Parameters.Add(Dry);
            // The offset is in world cm, but the expanded bounds are mesh local.
            Batch.Parameters.Add(45.f*FMath::Min(1.f,float(PatchScale.GetMin())*FieldScale));
        },FMath::Clamp(CenterBias,0.f,.5f));
    const float Distance=FMath::Clamp(CullDistance,100.f,1000000.f);
    const float Scale=FMath::Clamp(DetailDistanceScale,.25f,3.f);
    Batches[0].Install(Grass,ClumpMesh,Distance,Scale,bCastGrassShadows);
    Batches[1].Install(SeedHeads,FloweringMesh,Distance,Scale,bCastGrassShadows);
    Grass->SetMaterial(0,Material);
    SeedHeads->SetMaterial(0,Material);
    bHasBuiltField=true;
    LiveMaterial=nullptr;
    if (GetWorld()->IsGameWorld()) BindMaterial();
}

void AGrassField::BindMaterial()
{
    if (!Material || LiveMaterial) return;
    LiveMaterial=UMaterialInstanceDynamic::Create(Material,this);
    if (!LiveMaterial) return;
    Grass->SetMaterial(0,LiveMaterial);
    SeedHeads->SetMaterial(0,LiveMaterial);
    const FVector2D D=WindDirection.GetSafeNormal();
    LiveMaterial->SetVectorParameterValue(TEXT("Breeze"),FLinearColor(D.X,D.Y,Strength,Speed));
    LiveMaterial->SetVectorParameterValue(TEXT("Contact"),Contact);
    LiveMaterial->SetVectorParameterValue(TEXT("PreviousContact"),Contact);
    LiveMaterial->SetVectorParameterValue(TEXT("Trail"),Trail);
    LiveMaterial->SetVectorParameterValue(TEXT("PreviousTrail"),Trail);
}

void AGrassField::SetWind(FVector2D Direction,float Amplitude,float Rate)
{
    WindDirection=Direction.GetSafeNormal();
    Strength=FMath::Clamp(Amplitude,0.f,2.f);
    Speed=FMath::Clamp(Rate,0.f,4.f);
    BindMaterial();
    if (LiveMaterial) LiveMaterial->SetVectorParameterValue(TEXT("Breeze"),
        FLinearColor(WindDirection.X,WindDirection.Y,Strength,Speed));
}

void AGrassField::SetBendAt(FVector WorldCenter,float RadiusCm)
{
    BindMaterial();
    ApplyContact(FLinearColor(WorldCenter.X,WorldCenter.Y,WorldCenter.Z,FMath::Clamp(RadiusCm,0.f,300.f)),0);
}

void AGrassField::ApplyContact(const FLinearColor& Next,float Elapsed)
{
    if (!LiveMaterial || (Contact.Equals(Next,.001f) && Trail.B==0)) return;
    FLinearColor NewTrail(0,0,0,0);
    if (GetWorld()->IsGameWorld())
    {
        if (Contact.A>0 && Next.A>0)
        {
            const auto Offset=GrassModel::recover({Trail.R,Trail.G,0},
                {Next.R-Contact.R,Next.G-Contact.G,Next.B-Contact.B},Next.A,RecoveryHalfLife,Elapsed);
            const float Size2=Offset.dot(Offset);
            if (Size2>0)
                NewTrail=FLinearColor(Offset.x,Offset.y,1.f/(Size2+.10f*Next.A*Next.A),0);
        }
        if (Next.Equals(Contact,.001f) && NewTrail==Trail) return;
        // Multiple input events in a frame share the last rendered position.
        if (!bContactChanged || ContactFrame!=GFrameCounter)
        {
            LiveMaterial->SetVectorParameterValue(TEXT("PreviousContact"),Contact);
            LiveMaterial->SetVectorParameterValue(TEXT("PreviousTrail"),Trail);
        }
        ContactFrame=GFrameCounter;
        bContactChanged=true;
        SetActorTickEnabled(true);
    }
    Contact=Next;
    Trail=NewTrail;
    LiveMaterial->SetVectorParameterValue(TEXT("Contact"),Contact);
    LiveMaterial->SetVectorParameterValue(TEXT("Trail"),Trail);
}

void AGrassField::TrackActor(AActor* Target)
{
    Interactor=Target;
    bTracking=IsValid(Target);
    if (bTracking) SetBendAt(Target->GetActorLocation(),Radius);
    else if (Contact.A>0) SetBendAt(FVector::ZeroVector,0);
    SetActorTickEnabled(bTracking || bContactChanged);
}

void AGrassField::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bTracking && IsValid(Interactor))
    {
        const FVector P=Interactor->GetActorLocation();
        ApplyContact(FLinearColor(P.X,P.Y,P.Z,FMath::Clamp(Radius,0.f,300.f)),DeltaSeconds);
    }
    else if (bTracking) TrackActor(nullptr);
    else if (Trail.B>0) ApplyContact(Contact,DeltaSeconds);
    if (bContactChanged && ContactFrame!=GFrameCounter)
    {
        // The previous vector must also settle when the interactor stops.
        if (LiveMaterial)
        {
            LiveMaterial->SetVectorParameterValue(TEXT("PreviousContact"),Contact);
            LiveMaterial->SetVectorParameterValue(TEXT("PreviousTrail"),Trail);
        }
        bContactChanged=false;
    }
    if (!bTracking && !bContactChanged) SetActorTickEnabled(false);
}

void AGrassField::BeginPlay()
{
    Super::BeginPlay();
    if (!bHasBuiltField) Rebuild();
    BindMaterial();
    if (Interactor) TrackActor(Interactor);
#if !UE_BUILD_SHIPPING
    GrassCapture::StartIfRequested(*this);
#endif
}
