#include "ValleyWalk.h"
#include "GrassCloudSky.h"
#include "RiverValley.h"
#include "ValleyModel.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#if WITH_EDITOR
#include "Materials/MaterialInterface.h"
#include "MaterialShared.h"
#include "ShaderCore.h"
#endif

namespace
{
// This channel is independent of plant placement and terrain generation.
// The starting valley shares the original Cloud Lab demonstration seed.
int32 DefaultCloudSeed(int32 Landscape)
{
    return int32(uint32(Landscape)-1337u+18u);
}

int ChooseWeather(int32 Key,const ARiverValley& Field)
{
    const uint32 Roll=GrassModel::hash(uint32(Key)^GrassModel::hash(uint32(Field.Seed)))%100;
    const int Region=Field.GetBasin()->river.region;
    const bool Winter=Field.Season==EValleySeason::Winter;
    const bool Wet=Region==Valley::Floodplain || Region==Valley::Fen;
    const bool Ridge=Region==Valley::Alpine || Region==Valley::Gorge;
    if(Roll<3 && !Winter) return int(EGrassCloud::Supercell);
    if(Roll<8 && !Winter) return int(EGrassCloud::Mammatus);
    if(Roll<(Wet?26u:15u) && !Winter) return int(EGrassCloud::Cumulonimbus);
    if(Roll<(Winter?23u:15u) || (Wet && Roll<35)) return int(EGrassCloud::Sea);
    if(Ridge && Roll<(Winter?54u:30u)) return int(EGrassCloud::Lenticular);
    if(Roll<(Winter?68u:Wet?53u:36u)) return int(EGrassCloud::Stratocumulus);
    if(Roll<(Winter?85u:52u)) return int(EGrassCloud::Cirrus);
    return int(EGrassCloud::Cumulus);
}
}

FString AValleyWalker::WeatherName() const
{
    const TCHAR* Names[]={TEXT("Cumulus"),TEXT("Cumulonimbus"),TEXT("Cirrus"),TEXT("Lenticular"),
        TEXT("Mammatus"),TEXT("Stratocumulus"),TEXT("Supercell"),TEXT("Sea of clouds"),TEXT("Clear"),TEXT("Original")};
    return FString(Names[CloudKind])+(CloudMode<0?TEXT("  /  Seasonal"):TEXT(""));
}

void AValleyWalker::ShowCloudLayer(bool bCompare)
{
    // Toggle the two demo components without moving the sun, camera or wind
    // clock. The hidden volume stays resident so releasing the key is instant.
    bComparingSky=bCompare;
    for(TActorIterator<AVolumetricCloud> It(GetWorld());It;++It)
        if(auto* Old=It->FindComponentByClass<UVolumetricCloudComponent>())
        {
#if WITH_EDITOR
            // The editor defers shaders for hidden components until first use.
            // Queue the comparison material while the demo loads.
            if(!Sky.IsValid() && Old->GetMaterial())
            {
                const auto Platform=GetFeatureLevelShaderPlatform_Checked(GetWorld()->GetFeatureLevel());
                if(auto* Resource=Old->GetMaterial()->GetMaterialResource(Platform))
                    Resource->SubmitCompileJobs_GameThread(EShaderCompileJobPriority::Normal);
            }
#endif
            Old->SetViewSampleCountScale(.5f);
            Old->SetVisibility(bCompare || CloudKind==9);
        }
    if(Sky.IsValid()) Sky->Clouds->SetVisibility(!bCompare && CloudKind<8);
}

void AValleyWalker::Weather()
{
    const int32 Key=CloudSeed();
    CloudKind=CurrentWeather();
    ShowCloudLayer(false);
    if(CloudKind>=8) return;

    const float Altitudes[]={2.21f,1.97f,5.44f,2.94f,2.32f,2.4f,1.65f,.57f};
    const float Distances[]={8.7f,16.6f,13.7f,10.7f,10.1f,7.6f,14.1f,6.9f};
    // Keep the wind axis and the sky camera anchored to the valley when
    // the player changes only the shape of a cloud.
    const float Yaw=(Field->bHighlands?-96.f:91.f)+13.f*(GrassModel::random01(uint32(DefaultCloudSeed(Field->Seed)),121)-.5f);
    const FTransform Transform(FRotator(0,Yaw,0),FVector::ZeroVector);
    const bool NewSky=!Sky.IsValid();
    if(NewSky)
        Sky=GetWorld()->SpawnActorDeferred<AGrassCloudSky>(AGrassCloudSky::StaticClass(),Transform,this,nullptr,
                                                           ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    else Sky->SetActorTransform(Transform);
    if(!Sky.IsValid()) return;
    const bool ValleyBanks=Field->bHighlands && CloudKind==int(EGrassCloud::Cumulus);
    Sky->BaseAltitudeKm=ValleyBanks?1.72f:Altitudes[CloudKind];
    Sky->DistanceKm=ValleyBanks?10.6f:Distances[CloudKind];
    Sky->Quality=EGrassCloudQuality(CloudQuality);
    Sky->Seed=Key;
    Sky->Family=EGrassCloud(CloudKind);
    Sky->Size=CloudKind==7?.325f:ValleyBanks?.81f:1.f;
    const float Gains[]={.59f,.45f,.54f,.57f,.39f,.52f,.38f,.34f};
    const float High[]={.49f,.46f,.62f,.35f,.28f,.37f,.47f,0.f};
    Sky->HighWisps=CloudQuality==0?0:High[CloudKind];
    const FLinearColor Ambient[]={
        {.32f,.52f,.83f},{.47f,.56f,.89f},{.33f,.4f,.65f},{.58f,.64f,.76f},
        {.24f,.32f,.52f},{.51f,.32f,.53f},{.22f,.26f,.35f},{.077f,.142f,.35f}};
    Sky->SkyFill=Ambient[AppliedLight-1];
    Sky->Exposure=Gains[CloudKind]*(AppliedLight==5?.75f:AppliedLight==7?1.18f:1.f);
    Sky->Scattering=CloudKind==6 || CloudKind==4?.71f:.91f;
    Sky->Density=CloudKind==2?.325f:1.f;
    Sky->Erosion=CloudKind==2?1.77f:1.38f;
    if(NewSky)
    {
        Sky->WindRate=bWind?CloudRate:0.f;
        Sky->FinishSpawning(Transform);
        Sky->SetActorTickEnabled(false); // LightValley updates all demo lights together.
        float At;
        if(FParse::Value(FCommandLine::Get(),TEXT("ValleyCloudTime="),At))
            Sky->SetWeatherTime(At);
    }
    else Sky->UpdateClouds();
    UE_LOG(LogTemp,Display,TEXT("Valley clouds %s seed %d preset %d"),*WeatherName(),Key,CloudQuality);
}

int32 AValleyWalker::CloudSeed() const
{
    return PreviewCloudSeed.Get(WeatherSeed.Get(DefaultCloudSeed(Field->Seed)));
}

int32 AValleyWalker::CurrentWeather() const
{
    return CloudMode<0?ChooseWeather(CloudSeed(),*Field):CloudMode;
}

void AValleyWalker::WeatherView(int32 Cut,float Motion)
{
    // The same path drives the interactive tour and its 30 fps capture.
    // Each 3.6 second shot shows 54 seconds of weather.
    struct FShot
    {
        int32 Basin,Shape;
        EGrassCloud Family;
        int32 Camera,Light;
        float Start;
    };
    const FShot Shots[]={
        {1337, 18,EGrassCloud::Cumulus,       13,1, 0},
        { 206,-244,EGrassCloud::Cirrus,       14,2, 7},
        {9000,101,EGrassCloud::Lenticular,    13,3,16},
        { 206,-244,EGrassCloud::Stratocumulus,14,1, 4},
        {1337, 18,EGrassCloud::Cumulonimbus,  13,5, 5},
        { 206,-244,EGrassCloud::Mammatus,     13,7, 8},
        {1337, 18,EGrassCloud::Supercell,     13,7,16},
        {9000,101,EGrassCloud::Sea,           13,6,26}
    };
    static_assert(UE_ARRAY_COUNT(Shots)==WeatherLength);
    const auto& Shot=Shots[Cut];
    if(Field->Seed!=Shot.Basin || Shot.Light!=LightMode || CloudMode!=int(Shot.Family) ||
       !PreviewCloudSeed.IsSet() || PreviewCloudSeed.GetValue()!=Shot.Shape)
    {
        if(Field->Seed!=Shot.Basin)
        {
            Field->MountainViewHeightMetres=1800;
            Field->Generate(Shot.Basin);
        }
        if(Field->Season!=EValleySeason::Summer) Field->SetSeason(EValleySeason::Summer);
        PreviewCloudSeed=Shot.Shape;
        CloudMode=int(Shot.Family);
        LightMode=Shot.Light;
        LightValley();
    }
    if(Sky.IsValid()) Sky->SetWeatherTime(Shot.Start+54*Motion);
    Place(Shot.Camera,.4f*Motion);
}
