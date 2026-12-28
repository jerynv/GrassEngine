#include "GrassCloudSky.h"
#include "CloudForm.h"
#include "GrassCloudBake.h"
#include "Components/LightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/TextureRenderTargetVolume.h"
#include "Engine/VolumeTexture.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "RHI.h"
#include "TextureResource.h"

namespace
{
UTextureRenderTargetVolume* VolumeCache(UObject* Outer,int32 X,int32 Y,int32 Z,EPixelFormat Format)
{
    auto* Tex=NewObject<UTextureRenderTargetVolume>(Outer,NAME_None,RF_Transient);
    Tex->bSupportsUAV=true;
    Tex->bForceLinearGamma=true;
    Tex->TargetGamma=1;
    Tex->Filter=TF_Bilinear;
    Tex->Init(X,Y,Z,Format);
    // Cancel the deferred first-frame clear before enqueueing the compute work.
    Tex->UpdateResourceImmediate(false);
    return Tex;
}

FLinearColor RGB(FVector3f V)
{
    return FLinearColor(V.X,V.Y,V.Z);
}
}

AGrassCloudSky::AGrassCloudSky()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.2f;
    Clouds=CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
    SetRootComponent(Clouds);
    Clouds->SetMobility(EComponentMobility::Movable);
    // Grass-only maps never load the sky material or its 96³ noise volume.
    CloudMaterial=TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/GrassEngine/Valley/M_CloudLab.M_CloudLab")));
    Clouds->Material=CloudMaterial;
}

void AGrassCloudSky::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    UpdateClouds();
}

#if WITH_EDITOR
void AGrassCloudSky::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    if(!Instance && GetWorld() && GetWorld()->WorldType==EWorldType::Editor && !IsRunningCommandlet())
        UpdateClouds();
}
#endif

void AGrassCloudSky::BeginPlay()
{
    Super::BeginPlay();
    UpdateClouds();
    if(!Instance) SetActorTickEnabled(false);
}

void AGrassCloudSky::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(Instance && Clouds->IsVisible()) RefreshLighting(false);
}

void AGrassCloudSky::SetWeather(int32 NewSeed,EGrassCloud NewFamily)
{
    Seed=NewSeed;
    Family=NewFamily;
    UpdateClouds();
}

void AGrassCloudSky::SetWindRate(float Rate)
{
    const float NewRate=FMath::Clamp(Rate,-40.f,40.f);
    TimeBias+=(WindRate-NewRate)*GetWorld()->GetTimeSeconds();
    WindRate=NewRate;
    if(Instance) Instance->SetVectorParameterValue(TEXT("Clock"),FLinearColor(WindRate,TimeBias,0));
}

void AGrassCloudSky::SetWeatherTime(float Seconds)
{
    TimeBias=Seconds-WindRate*GetWorld()->GetTimeSeconds();
    if(Instance) Instance->SetVectorParameterValue(TEXT("Clock"),FLinearColor(WindRate,TimeBias,0));
}

void AGrassCloudSky::UpdateClouds()
{
    if(!GetWorld() || !FApp::CanEverRender() || GUsingNullRHI || IsRunningDedicatedServer() ||
       GetWorld()->GetFeatureLevel()<ERHIFeatureLevel::SM5)
        return;
    if(!Instance)
    {
        UMaterialInterface* Parent=CloudMaterial.LoadSynchronous();
        UTexture* Tile=nullptr;
        if(Parent) Parent->GetTextureParameterValue(TEXT("Cells"),Tile);
        Cells=Cast<UVolumeTexture>(Tile);
#if WITH_EDITOR
        // A freshly loaded tile can still return the editor's 1³ placeholder.
        // The one-shot erosion pass must observe the finished volume.
        if(Cells) Cells->BlockOnAnyAsyncBuild();
#endif
        if(!Cells || !Cells->GetResource())
        {
            UE_LOG(LogTemp,Error,TEXT("Grass Cloud Sky needs M_CloudLab and its Cells volume."));
            return;
        }
        Field=VolumeCache(this,160,112,160,PF_R8G8);
        Lighting=VolumeCache(this,96,72,96,PF_R8G8B8A8);
        Instance=UMaterialInstanceDynamic::Create(Parent,this);
        Instance->SetTextureParameterValue(TEXT("CloudField"),Field);
        Instance->SetTextureParameterValue(TEXT("CloudLight"),Lighting);
        LastKind=-1;
    }
    RefreshLighting(true);
    Clouds->SetMaterial(Instance);
}

void AGrassCloudSky::RefreshLighting(bool bFullUpdate)
{
    ADirectionalLight* Source=IsValid(Sun)?Sun.Get():AutomaticSun.Get();
    if(!Source)
    {
        TActorIterator<ADirectionalLight> It(GetWorld());
        if(It) AutomaticSun=Source=*It;
    }
    const auto* Lamp=Source?Source->GetLightComponent():nullptr;
    const FVector3f WorldSun=Lamp?-FVector3f(Lamp->GetForwardVector()):FVector3f(-.76f,-.22f,.61f).GetSafeNormal();
    float S,C;
    FMath::SinCos(&S,&C,FMath::DegreesToRadians(float(GetActorRotation().Yaw)));
    const FVector3f LocalSun(C*WorldSun.Y-S*WorldSun.X,WorldSun.Z,C*WorldSun.X+S*WorldSun.Y);
    const auto Colour=Lamp?Lamp->GetLightColor():FLinearColor(1,.93f,.84f);
    const float Power=Lamp?(Lamp->IsVisible()?Lamp->Intensity:0):5.f;
    const float Gain=FMath::Max(0.f,Exposure);
    const FLinearColor Key=Colour*(Power*.46f*Gain*FMath::SmoothStep(-.075f,.12f,WorldSun.Z));
    const bool bMoved=LocalSun.Dot(LastSun)<.999981f; // about 1/3 degree at a time
    if(!bFullUpdate && !bMoved && Key.Equals(LastKey,.001f)) return;
    LastKey=Key;
    Instance->SetVectorParameterValue(TEXT("SunKey"),Key);

    const int32 Kind=FMath::Clamp(int32(Family),0,7);
    const auto Recipe=GrassCloud::Recipes[Kind];
    const float Wear=FMath::Clamp(Erosion,0.f,2.f);
    const float Extinction=Recipe.extinction*FMath::Clamp(Density,0.f,3.f);
    const bool bShape=LastSeed!=Seed || LastKind!=Kind || LastErosion!=Wear;
    if(bShape || bMoved || LastExtinction!=Extinction)
    {
        FGrassCloudBake Bake;
        if(bShape)
        {
            auto Form=GrassCloud::build(Kind,uint32(Seed));
            NoiseOrigin=FVector3f(Form.offset[0],Form.offset[1],Form.offset[2]);
            Bake.Scaffold=MoveTemp(Form.data);
            LastSeed=Seed;
            LastKind=Kind;
            LastErosion=Wear;
        }
        Bake.FormSize=FIntVector(GrassCloud::Width,GrassCloud::Height,GrassCloud::Depth);
        Bake.Span=FVector3f(Recipe.spanX,Recipe.spanY,Recipe.spanZ);
        Bake.Centre=Recipe.center;
        Bake.Offset=NoiseOrigin;
        Bake.Sun=LocalSun;
        Bake.Kind=Kind;
        Bake.Erosion=Wear;
        Bake.Extinction=Extinction;
        MoveTemp(Bake).Enqueue(Cells->GetResource(),Field->GetResource(),Lighting->GetResource());
        LastSun=LocalSun;
        LastExtinction=Extinction;
        Instance->SetVectorParameterValue(TEXT("LocalSun"),RGB(LastSun));
    }
    if(!bFullUpdate) return;

    const float Scale=FMath::Clamp(Size,.2f,2.5f);
    const float Distance=FMath::Clamp(DistanceKm,0.f,45.f);
    FVector3f Anchor(GetActorLocation()*1.e-5);
    Anchor.Z=FMath::Max(.5f,Anchor.Z+BaseAltitudeKm);
    Instance->SetVectorParameterValue(TEXT("SkyFill"),SkyFill*Gain);
    Instance->SetVectorParameterValue(TEXT("Span"),FLinearColor(Recipe.spanX,Recipe.spanY,Recipe.spanZ));
    Instance->SetVectorParameterValue(TEXT("Anchor"),RGB(Anchor));
    Instance->SetVectorParameterValue(TEXT("Axis"),FLinearColor(C,S,Distance));
    Instance->SetVectorParameterValue(TEXT("Band"),FLinearColor(Scale,Recipe.center,Kind));
    Instance->SetVectorParameterValue(TEXT("NoiseOrigin"),RGB(NoiseOrigin));
    Instance->SetVectorParameterValue(TEXT("Flow"),FLinearColor(Shear,Lift,Swirl));
    Instance->SetVectorParameterValue(TEXT("Optics"),FLinearColor(Extinction,Wear,float(Quality)));
    Instance->SetVectorParameterValue(TEXT("Clock"),FLinearColor(WindRate,TimeBias,0));
    Instance->SetScalarParameterValue(TEXT("Scatter"),FMath::Clamp(Scattering,0.f,3.f));
    const float Wisps=FMath::Clamp(HighWisps,0.f,1.f);
    Instance->SetScalarParameterValue(TEXT("HighWisps"),Wisps);

    const float Bottom=FMath::Max(.05f,Anchor.Z-1.1f*Scale);
    Clouds->SetLayerBottomAltitude(Bottom);
    Clouds->SetLayerHeight(Anchor.Z-Bottom+Scale*(Recipe.center+.5f*Recipe.spanY)+(Wisps>0?1.22f:.5f));
    Clouds->SetTracingStartMaxDistance(FMath::Max(48.f,Distance+16.f));
    Clouds->SetTracingMaxDistance(FMath::Max(32.f,Distance+Scale*.6f*Recipe.spanZ));
    const bool Fast=Quality==EGrassCloudQuality::Fast;
    const float Samples=Fast?.72f:Quality==EGrassCloudQuality::Cinematic?2.6f:1.38f;
    Clouds->SetViewSampleCountScale(Samples*FMath::InvSqrt(FMath::Min(1.f,Scale)));
    Clouds->SetReflectionViewSampleCountScale(.18f);
    Clouds->SetShadowViewSampleCountScale(.15f);
    Clouds->SetShadowReflectionViewSampleCountScale(.1f);
    Clouds->SetStopTracingTransmittanceThreshold(Fast?.028f:.012f);
}
