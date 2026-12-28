#include "ValleyWalk.h"
#include "RiverValley.h"
#include "GrassCloudSky.h"
#include "MountainModel.h"
#include "RangeView.h"
#include "Highlands.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Components/LightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"

ARiverValleyGameMode::ARiverValleyGameMode()
{
    DefaultPawnClass=AValleyWalker::StaticClass();
    HUDClass=AValleyHUD::StaticClass();
}

void ARiverValleyGameMode::InitGame(const FString& Map,const FString& Options,FString& Error)
{
    Super::InitGame(Map,Options,Error);
    // Resolve command line overrides before either the field or the pawn starts.
    // A non-default seed should cost exactly one build.
    TActorIterator<ARiverValley> It(GetWorld());
    if(It)
    {
        FParse::Value(FCommandLine::Get(),TEXT("ValleySeed="),It->Seed);
        It->bCacheMountainShape=true; // The demo lets the player adjust relief live.
        int32 Camera=0;
        if(FParse::Value(FCommandLine::Get(),TEXT("ValleyView="),Camera) && Camera>=13)
            It->MountainViewHeightMetres=1800;
        if(Camera>=15 && Camera<=19)
        {
            It->bHighlands=true;
            It->MountainDetail=EMountainDetail::Traverse;
        }
        if(Camera>=20) It->MountainDetail=EMountainDetail::Traverse;
        if(FParse::Param(FCommandLine::Get(),TEXT("ValleyNoTufts"))) It->bDistantTufts=false;
        if(FParse::Param(FCommandLine::Get(),TEXT("ValleyNoStoneContacts"))) It->bStoneContactShadows=false;
        int32 Topology=0;
        if(FParse::Value(FCommandLine::Get(),TEXT("ValleyRange="),Topology))
            It->MountainDetail=EMountainDetail(FMath::Clamp(Topology,0,3));
        float Relief=1;
        if(FParse::Value(FCommandLine::Get(),TEXT("ValleyRelief="),Relief))
            It->MountainHeightScale=FMath::Clamp(Relief,.35f,1.55f);
        int32 Season=int32(It->Season);
        if(FParse::Value(FCommandLine::Get(),TEXT("ValleySeason="),Season))
            It->Season=EValleySeason(FMath::Clamp(Season,0,3));
    }
}

AValleyWalker::AValleyWalker()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Feet")));
    Eye=CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
    Eye->SetupAttachment(RootComponent);
    Eye->SetUsingAbsoluteRotation(true);
    Eye->bConstrainAspectRatio=false;
}

void AValleyWalker::BeginPlay()
{
    Super::BeginPlay();
    TActorIterator<ARiverValley> It(GetWorld());
    if(It) Field=*It;
    if(!Field.IsValid()) return;
    Field->EnsureBuilt();
    if(!Field->GetBasin()) return;
    FParse::Value(FCommandLine::Get(),TEXT("ValleyLight="),LightMode);
    LightMode=FMath::Clamp(LightMode,0,8);
    int32 Key;
    if(FParse::Value(FCommandLine::Get(),TEXT("ValleyCloudSeed="),Key)) WeatherSeed=Key;
    FParse::Value(FCommandLine::Get(),TEXT("ValleyCloud="),CloudMode);
    FParse::Value(FCommandLine::Get(),TEXT("ValleyCloudQuality="),CloudQuality);
    FParse::Value(FCommandLine::Get(),TEXT("ValleyCloudRate="),CloudRate);
    CloudMode=FMath::Clamp(CloudMode,-1,9);
    CloudQuality=FMath::Clamp(CloudQuality,0,2);
    CloudRate=FMath::Clamp(CloudRate,-40.f,40.f);
    bShadow=Field->bCastGrassShadows;
    bWind=Field->Strength>0;
    LightValley();
    Field->AddTickPrerequisiteActor(this);
    Field->TrackActor(this);
    if(Field->bHighlands) View=16;
    FParse::Value(FCommandLine::Get(),TEXT("ValleyView="),View);
    Place(FMath::Clamp(View,0,22));
    int32 Species=-1, Age=-1;
    if(FParse::Value(FCommandLine::Get(),TEXT("ValleySpecies="),Species))
    {
        FParse::Value(FCommandLine::Get(),TEXT("ValleyStage="),Age);
        if(!Survey(Species,Age)) UE_LOG(LogTemp,Error,TEXT("Requested plant is absent or dormant."));
    }
    Toast=Field->bHighlands?TEXT("1–4   Shore to ridge     O   Next stop     Tab   River     C   Controls"):
        View>=13?TEXT("Z   Weather     Space   Altitude     Enter   Sky tour     C   Controls"):
        TEXT("WASD   Walk     O   Peaks     Tab   Highlands     Space   Sky     C   Controls");
#if !UE_BUILD_SHIPPING
    StartCapture();
#endif
}

// These light rigs are sample-only. Dropping a River Valley actor into an
// existing game never edits the host project's lights or its atmosphere.
void AValleyWalker::LightValley()
{
    PathHeight=-1;
    const auto& R=Field->GetBasin()->river;
    // Mode zero follows the region and an independent, replayable seed channel.
    const float V=GrassModel::random01(R.seed,511);
    LitSeed=Field->Seed;
    const int Kind=CurrentWeather();
    const bool Storm=Kind==4 || Kind==6;
    AppliedLight=LightMode?LightMode:Storm?7:R.region==Valley::Fen?4:R.region==Valley::Recovery?2:
        R.region==Valley::Downs?(V<.38f?3:1):R.region==Valley::Boreal?(V<.8f?4:2):
        R.region==Valley::Alpine?2:R.region==Valley::Hardwood?(V<.78f?3:1):
        R.region==Valley::Gorge?(V<.34f?4:1):1;
    struct FLight
    {
        float Pitch,Yaw,Lux,Fill,Mist,Falloff,Start;
        FLinearColor Sun,Sky,Haze;
    };
    const FLight Options[]={
        {-29,-13,5.52f,1.46f,.015f,.24f,3650,{1,.87f,.68f,1},{1,1,1,1},{.43f,.56f,.69f,1}},
        {-17,9,4.95f,1.65f,.023f,.42f,2150,{1,.77f,.56f,1},{.86f,.94f,1,1},{.69f,.72f,.78f,1}},
        {-13,-17,5.46f,1.51f,.027f,.35f,1750,{1,.56f,.29f,1},{.95f,.84f,.91f,1},{.82f,.55f,.38f,1}},
        {-34,24,2.13f,2.08f,.062f,.63f,350,{.87f,.91f,1,1},{.89f,.97f,1,1},{.48f,.62f,.68f,1}},
        {-18,-64,4.72f,1.5f,.017f,.4f,2900,{1,.95f,.85f,1},{.8f,.86f,1,1},{.32f,.42f,.63f,1}},
        {-7,-42,4.8f,1.62f,.031f,.43f,1950,{1,.37f,.17f,1},{.85f,.67f,.93f,1},{.86f,.39f,.33f,1}},
        {-14,-28,2.61f,1.71f,.029f,.32f,1950,{1,.84f,.69f,1},{.71f,.79f,.92f,1},{.33f,.41f,.49f,1}},
        {-31,-49,.56f,1.36f,.022f,.45f,2000,{.45f,.62f,1,1},{.36f,.52f,.85f,1},{.12f,.21f,.42f,1}}
    };
    auto L=Options[AppliedLight-1];
    if(Field->bHighlands)
    {
        L.Yaw+=74.f;
        if(AppliedLight==1)
            L={-15,59,5.52f,1.98f,.00432f,.141f,13800,{1,.895f,.761f,1},{1,.98f,1,1},{.66f,.68f,.69f,1}};
    }
    for(TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
    {
        It->SetActorRotation(FRotator(L.Pitch,L.Yaw,0));
        It->GetLightComponent()->SetIntensity(L.Lux);
        It->GetLightComponent()->SetLightColor(L.Sun);
        if(auto* Sun=Cast<UDirectionalLightComponent>(It->GetLightComponent()))
        {
            Sun->bCastCloudShadows=CloudQuality>0 && Kind<8;
            Sun->CloudShadowMapResolutionScale=CloudQuality==2?.7f:.375f;
            Sun->CloudShadowRaySampleCountScale=CloudQuality==2?2.f:1.f;
            Sun->CloudShadowExtent=18;
            Sun->CloudShadowStrength=Storm?.74f:Field->bHighlands?.214f:.46f;
            Sun->SetDynamicShadowDistanceMovableLight(Field->bHighlands?12200.f:4800.f);
            Sun->CloudShadowOnSurfaceStrength=Field->bHighlands && !Storm?.26f:.9f;
            Sun->CloudShadowOnAtmosphereStrength=.48f;
            Sun->MarkRenderStateDirty();
        }
    }
    // Keep a cool zenith as the direct beam reddens at low solar elevation.
    const FLinearColor Zenith[]={
        {.83f,1,1.37f},{.93f,1,1.57f},{.95f,1.28f,3.68f},{.91f,.99f,1.13f},
        {.51f,.65f,.92f},{1,1.43f,6.32f},{.63f,.79f,1.04f},{.77f,1,1.31f}};
    for(TActorIterator<ASkyAtmosphere> It(GetWorld());It;++It)
        It->GetComponent()->SetSkyLuminanceFactor(Zenith[AppliedLight-1]);
    for(TActorIterator<ASkyLight> It(GetWorld());It;++It)
    {
        It->GetLightComponent()->SetIntensity(L.Fill);
        It->GetLightComponent()->SetLightColor(L.Sky);
    }
    Weather();
    for(TActorIterator<AExponentialHeightFog> It(GetWorld());It;++It)
    {
        It->GetComponent()->SetFogDensity(L.Mist);
        It->GetComponent()->SetFogHeightFalloff(L.Falloff);
        // The shallow layer in the river basin is almost fully below
        // the observer at altitude. A much deeper, thinner haze carries
        // distant mountains into the sky on both sides of the horizon.
        It->GetComponent()->SetSecondFogHeightFalloff(.0054f);
        It->GetComponent()->SetSecondFogDensity(Field->bHighlands?.00031f:.00064f);
        It->GetComponent()->SetStartDistance(L.Start);
        It->GetComponent()->SetFogInscatteringColor(L.Haze);
    }
}

FString AValleyWalker::LightName() const
{
    const TCHAR* Names[]={TEXT(""),TEXT("Daylight"),TEXT("Early morning"),TEXT("Golden hour"),TEXT("River mist"),
                         TEXT("Silver lining"),TEXT("Afterglow"),TEXT("Storm light"),TEXT("Moonlight")};
    return FString(Names[AppliedLight])+(LightMode?TEXT(""):TEXT("  /  Seeded"));
}

void AValleyWalker::Move()
{
    float Floor;
    if(!Field->SampleWalkingSurface(XY*100.,Floor)) return;
    SetActorLocation(FVector(100*XY.X,100*XY.Y,Floor));
    Eye->SetRelativeLocation(FVector(0,0,bMap?16800:Elevation*100));
    Eye->SetWorldRotation(FRotator(bMap?-89.9f:Tilt,bMap?90:Heading,0));
    Eye->SetFieldOfView(bMap?77:Lens);
    Field->UpdateGroundCover(XY*100.);
}

void AValleyWalker::SwitchLandscape(bool Highlands)
{
    if(Field->bHighlands==Highlands) return;
    Field->bHighlands=Highlands;
    // The valley optimisation may omit the far side of a peak. Keep it
    // present once the player can travel along either side of the skyline.
    if(Field->MountainDetail==EMountainDetail::Valley)
        Field->MountainDetail=EMountainDetail::Traverse;
    Field->MountainViewHeightMetres=FMath::Max(Field->MountainViewHeightMetres,1800.f);
    Field->Rebuild();
    bGuide=bFollowPath=bMap=false;
    Focus=-1;
    LightValley();
}

void AValleyWalker::Trail(float X)
{
    const auto& W=*Field->GetBasin();
    const Valley::Fell::Shape Land(W.river,Field->MountainHeightScale);
    XY=FVector2D(X,Land.pathY(X));
    Move();
}

void AValleyWalker::Place(int32 Number,float Motion)
{
    const auto& W=*Field->GetBasin();
    const auto& River=W.river;
    bMap=false;
    bFollowPath=false;
    View=Number;
    Focus=-1;
    Lens=70;
    const auto SummitAngle=[&]()
    {
        const float Lift=Valley::Mountain::Profiles[River.region].lift*Field->MountainHeightScale;
        return FMath::RadiansToDegrees(FMath::Atan(.39f*Lift));
    };
    if(Number>=15 && Number<=19)
    {
        const Valley::Fell::Shape Land(River,Field->MountainHeightScale);
        // Four stops on a continuous, walkable east shore. Only the final
        // view lifts away from the footpath for a view along the escarpment.
        if(Number==15)
        {
            const float Y=-108-7*Motion;
            XY=FVector2D(Land.shore(Y)+8.55f,Y);
            Elevation=2.48f;
            Heading=-86.f+1.6f*Motion;
            Tilt=-6.3f;
            Lens=77;
        }
        else if(Number==16)
        {
            const float X=311-7*Motion;
            XY=FVector2D(X,Land.pathY(X));
            Heading=-126+4*Motion;
            Tilt=-8.7f;
            Elevation=3.32f;
            Lens=73;
        }
        else if(Number==17)
        {
            const float X=414-11*Motion;
            XY=FVector2D(X,Land.pathY(X)+18);
            Heading=-134+7*Motion;
            Tilt=-11.f;
            Elevation=2.06f;
            Lens=71;
        }
        else if(Number==18)
        {
            // Fly along the fracture instead of bobbing over each ledge.
            const float Y=139-8*Motion;
            XY=FVector2D(Land.escarpment(Y),Y);
            Heading=-112+2*Motion;
            Tilt=-17.f;
            Elevation=19.f;
            float Mid,Here;
            if(Field->SampleWalkingSurface(FVector2D(Land.escarpment(135),135)*100.,Mid) &&
               Field->SampleWalkingSurface(XY*100.,Here))
                Elevation=FMath::Max(6.f,Elevation+.01f*(Mid-Here));
            Lens=74;
        }
        else
        {
            const float X=21+774*Motion;
            XY=FVector2D(X,Land.pathY(X));
            Heading=-125;
            Tilt=-10;
            Elevation=1.72f;
            Lens=75;
        }
    }
    else if(Number>=20 && Number<=22)
    {
        const FVector2D Crest(Field->SummitMetres);
        const FVector2D Axis=Crest.GetSafeNormal();
        if(Number==21)
        {
            const auto Viewpoint=Valley::Mountain::shoulder(Crest.X,Crest.Y,[this](double X,double Y,float& Z)
            {
                if(!Field->SampleWalkingSurface(FVector2D(X,Y)*100.,Z)) return false;
                Z*=.01f;
                return true;
            });
            XY=FVector2D(Viewpoint.x,Viewpoint.y);
            Heading=Viewpoint.heading;
        }
        else
        {
            XY=Axis*(Number==20?931.:Crest.Size()-.85);
            Heading=FMath::RadiansToDegrees(FMath::Atan2(Axis.Y,Axis.X))+(Number==22?174.5f:0.f);
        }
        XY+=FVector2D(Axis.Y,-Axis.X)*(Motion*14.);
        Tilt=Number==20?3.f:Number==21?Valley::Mountain::Lookout::Pitch:-18.f;
        Elevation=Number==20?4.f:Number==21?Valley::Mountain::Lookout::Eye:3.5f;
        Lens=Number==22?73:76;
    }
    else if(Number==0)
    {
        const auto R=River.reach(River.focusY);
        const bool Falls=River.form==Valley::Rapids;
        const bool Island=River.form==Valley::Island;
        const float Y=River.focusY-(Falls?13.9f:Island?22.1f:28.5f)+(Falls?6.1f:Island?9.5f:11.3f)*Motion;
        const float X=Island?R.x+R.split*.13f:River.reach(Y).x;
        const float AimX=R.x+.53f*R.split;
        const float AimY=River.focusY+(Falls?2.f:2.8f);
        const float Above=Falls?3.8f+.37f*Motion:Island?45.f-9.5f*Motion:18.7f-4.f*Motion;
        XY=FVector2D(X,Y);
        Heading=FMath::RadiansToDegrees(FMath::Atan2(AimY-Y,AimX-X));
        Tilt=FMath::RadiansToDegrees(FMath::Atan2(-Above,Valley::length(AimX-X,AimY-Y)))+(Falls?2.f:4.f);
        const auto At=W.site(X,Y);
        Elevation=FMath::Max(1.f,R.level+Above-FMath::Max(At.water,At.land));
        Lens=Falls?73:81;
    }
    else if(Number==1)
    {
        const float Y=River.TrailY+4.3f*Motion;
        const float X=River.trailX(Y);
        XY=FVector2D(X,Y);
        Heading=FMath::RadiansToDegrees(FMath::Atan2(18.f,River.reach(Y+18).x-X))+2.2f;
        Tilt=-3.8f+.84f*Motion;
        Elevation=1.62f+.22f*Motion;
        Lens=75;
    }
    else if(Number==2)
    {
        const float Y=FMath::Min(River.mouth[0],River.mouth[1]);
        const float Side=River.mouth[0]<River.mouth[1]?-1.f:1.f;
        const auto R=River.reach(Y);
        XY=FVector2D(River.reach(Y-13.f+Motion*6.f).x+Side*.88f,Y-13.f+Motion*6.f);
        Heading=FMath::RadiansToDegrees(FMath::Atan2(Y+1.f-float(XY.Y),R.x+Side*1.4f-float(XY.X)));
        Tilt=-7.3f;
        Elevation=1.39f+.42f*Motion;
        Lens=68;
    }
    else if(Number==3)
    {
        XY=FVector2D(-26+18*Motion,-41+14*Motion);
        Heading=66+11*Motion;
        Tilt=-17.6f-3.5f*Motion;
        const float Z=W.site(-26,-41).land+24.f+7.f*Motion;
        const auto At=W.site(XY.X,XY.Y);
        Elevation=FMath::Max(10.f,Z-FMath::Max(At.water,At.land));
        Lens=77;
    }
    else if(Number==10)
    {
        // Keep the riverbank position. The higher sightline fits the skyline.
        Place(1,Motion);
        View=Number;
        Tilt=5.4f+.9f*Motion+FMath::Max(0.f,SummitAngle()-24.f);
        Elevation+=.62f;
        Lens=74;
    }
    else if(Number==13 || Number==14)
    {
        if(Field->MountainViewHeightMetres<1800)
        {
            Field->MountainViewHeightMetres=1800;
            Field->RebuildMountains();
        }
        XY=FVector2D(-44+78*Motion,-115+21*Motion);
        const auto At=W.site(XY.X,XY.Y);
        Elevation=163.f+19.f*Motion-FMath::Max(At.land,At.water);
        const int32 K=Sky.IsValid()?int32(Sky->Family):0;
        const float Angles[]={24,22,29,23,29,27,23,23};
        const float Lenses[]={69,71,72,68,78,83,85,84};
        Heading=(Sky.IsValid()?float(Sky->GetActorRotation().Yaw):92.f)+4.f+7.f*Motion;
        Tilt=Angles[K]+2.5f*Motion;
        Lens=Lenses[K];
        if((Number==14) != (K==7))
        {
            // The inversion settles below the peaks. Keep the distant rim
            // behind the nearer crest even when looking across the cloud tops.
            const float Height=K==7?1510.f:970.f;
            Elevation=Height+110.f*Motion-FMath::Max(At.land,At.water);
            Heading+=6.f;
            Tilt=(K==7?5.f:Angles[K]-8.f)+2.5f*Motion;
            Lens=K==7?66.f:83.f;
        }
    }
    else if(Number==11 || Number==12)
    {
        // Fixed focal lengths and a lateral pass reveal parallax between ranges.
        const bool LongLens=Number==12;
        XY=FVector2D(-57+74*Motion,-112+32*Motion);
        const auto At=W.site(XY.X,XY.Y);
        if(PathHeight<0)
        {
            PathHeight=River.region==Valley::Gorge?112.f:54.f;
            for(int i=0;i<=80;++i)
            {
                const float t=i/80.f;
                const auto Ground=W.site(-57+74*t,-112+32*t);
                PathHeight=FMath::Max(PathHeight,FMath::Max(Ground.land,Ground.water)+22.f-8.f*t);
            }
        }
        const float Height=LongLens?FMath::Max(113.f,PathHeight):PathHeight;
        Elevation=Height+8.f*Motion-FMath::Max(At.land,At.water);
        const float Axis=FMath::RadiansToDegrees(Valley::Mountain::heading(River));
        const float Angle=SummitAngle();
        Heading=(LongLens?Axis-4:River.region==Valley::Gorge?Axis-13:104.f)+8.f*Motion;
        Tilt=LongLens?FMath::Max(4.f,Angle-5.f):FMath::Max(5.5f,Angle-14.5f);
        Lens=LongLens?35.f:70.f;
    }
    else if(Number==9)
    {
        XY=FVector2D(0,37.f+Motion*27);
        Heading=90;
        Tilt=-84;
        Elevation=176.f-19.f*Motion;
        Lens=77;
    }
    else
    {
        const int Families[]={Valley::Oak,Valley::Willow,Valley::Fir,Valley::Hazel,-1};
        if(!Survey(Families[Number-4],Number==8?Valley::Snag:-1))
            Browse(1);
        return;
    }
    Move();
}

void AValleyWalker::TourView(int32 Cut,float Motion,EValleyRoute Trip)
{
    if(Trip==EValleyRoute::Highlands)
    {
        // Pass through the first gate on foot, then look back along
        // the route from the woods, open moor and ridge.
        constexpr int Stops[]={15,19,16,17,18};
        static_assert(UE_ARRAY_COUNT(Stops)==HighlandLength);
        Place(Stops[Cut],Cut==1?(.009f+.012f*Motion):Motion);
        if(Cut==1)
        {
            const Valley::Fell::Shape Land(Field->GetBasin()->river,Field->MountainHeightScale);
            float Z=0;
            for(int K=-5;K<=5;++K)
            {
                const float X=float(XY.X)+K*.69f;
                Z+=(6-FMath::Abs(K))*Field->GetBasin()->site(X,Land.pathY(X)).land;
            }
            Heading=44-3*Motion;
            Tilt=5;
            Elevation=2.06f+Z/36.f-Field->GetBasin()->site(XY.X,XY.Y).land;
            Move();
        }
        return;
    }
    if(Trip==EValleyRoute::Weather) { WeatherView(Cut,Motion); return; }
    if(PreviewCloudSeed.IsSet())
    {
        PreviewCloudSeed.Reset();
        CloudMode=-1;
        LightMode=0;
        LightValley();
    }
    struct FScene { int Camera; EValleySeason Weather; };
    const FScene Plan[]={{1,EValleySeason::Summer},{2,EValleySeason::Summer},{0,EValleySeason::Summer},
        {3,EValleySeason::Summer},{1,EValleySeason::Autumn},{3,EValleySeason::Winter},{1,EValleySeason::Spring}};
    static_assert(UE_ARRAY_COUNT(Plan)==TourLength);
    // The ordinary tour stays on the player's seed. The journey uses the
    // same public generation path as a typed seed, including the light rig.
    struct FStop { int Seed,Camera,Light; EValleySeason Season; };
    const FStop Stops[]={
        {1337,1,0,EValleySeason::Summer}, {9000,1,0,EValleySeason::Summer},
        {0,0,1,EValleySeason::Summer},    {5,3,1,EValleySeason::Summer},
        {12,1,0,EValleySeason::Summer},   {1337,0,1,EValleySeason::Spring},
        {2,3,1,EValleySeason::Summer},    {1,0,0,EValleySeason::Summer},
        {17,0,1,EValleySeason::Autumn},   {17,1,0,EValleySeason::Autumn},
        {1337,3,1,EValleySeason::Winter}, {1337,1,1,EValleySeason::Spring}
    };
    static_assert(UE_ARRAY_COUNT(Stops)==JourneyLength);
    const FStop Peaks[]={
        {1337,10,1,EValleySeason::Summer},{9000,11,1,EValleySeason::Summer},
        {206,11,1,EValleySeason::Summer},{1337,11,1,EValleySeason::Winter},
        {9000,12,1,EValleySeason::Summer}
    };
    static_assert(UE_ARRAY_COUNT(Peaks)==SummitLength);
    const bool Local=Trip==EValleyRoute::River;
    const auto* RoutePlan=Trip==EValleyRoute::Peaks?Peaks:Stops;
    const int Camera=Local?Plan[Cut].Camera:RoutePlan[Cut].Camera;
    const EValleySeason Season=Local?Plan[Cut].Weather:RoutePlan[Cut].Season;
    if(!Local)
    {
        const auto& Stop=RoutePlan[Cut];
        if(Field->Seed!=Stop.Seed) Field->Generate(Stop.Seed);
        if(LitSeed!=Stop.Seed || LightMode!=Stop.Light)
        {
            LightMode=Stop.Light;
            LightValley();
        }
    }
    if(Field->Season!=Season) { Field->SetSeason(Season); LightValley(); }
    Place(Camera,Motion);
    if(Camera==1 || Camera==10)
    {
        // A moving dolly follows the average slope, ignoring individual
        // clods that would otherwise move the horizon every few frames.
        const auto& W=*Field->GetBasin();
        const auto Level=[&](float Y)
        {
            const auto At=W.site(W.river.trailX(Y),Y);
            return FMath::Max(At.land,At.water);
        };
        float Sum=0;
        for(int I=-4;I<=4;++I) Sum+=Level(float(XY.Y)+I*.255f)*(5-FMath::Abs(I));
        Elevation+=Sum/25.f-Level(float(XY.Y));
        Move();
    }
}

bool AValleyWalker::VisibleSpecies(int32 Family) const
{
    if(Family<0 || Family>=Valley::Stone || !Field->GetBasin()->count[Family]) return false;
    const int Slot=Family<Valley::Daisy?Family*Valley::Variants:Valley::HerbSlot+Family-Valley::Daisy;
    return Field->Groves[Slot]->IsVisible();
}

bool AValleyWalker::Survey(int32 Family,int32 Age)
{
    const auto& W=*Field->GetBasin();
    TActorIterator<ADirectionalLight> Sun(GetWorld());
    const FVector RayIn=Sun?Sun->GetActorForwardVector():FVector(.852f,-.197f,-.4848f);
    const FVector Sunward=(-RayIn).GetSafeNormal2D();
    const float Bearing=FMath::Atan2(float(RayIn.Y),float(RayIn.X));
    const float Grade=-RayIn.Z/FMath::Max(.1,RayIn.Size2D());
    if(Family>=0 && !VisibleSpecies(Family)) return false;
    struct FCandidate { int Index; float Rank; };
    TArray<FCandidate> Options;
    const auto Pick=Valley::Family(Family<0?0:Family);
    const bool Small=Valley::herb(Pick);
    const bool Bush=Valley::shrub(Pick);
    for(int I=0;I<int(W.plants.size());++I)
    {
        const auto& P=W.plants[I];
        if(P.family==Valley::Stone || (Family>=0 && P.family!=Family)) continue;
        if(Age>=0 ? int(P.stage)!=Age : !(P.stage==Valley::Mature || P.stage==Valley::Veteran || P.stage==Valley::Herb)) continue;
        const auto S=W.site(P.root.x,P.root.y);
        // Estimate the shadow along the sun direction. The canopy stores
        // crown coverage, independent of the shrub or flower being examined.
        float Occlusion=0;
        for(float D=Small||Bush?2.f:5.f;D<23.f;D+=2.f)
        {
            const auto Ahead=W.site(P.root.x+Sunward.X*D,P.root.y+Sunward.Y*D);
            const float SunZ=P.root.z+(Small?.55f:Bush?1.25f:5.1f)+D*Grade;
            Occlusion+=Ahead.canopy*Valley::ramp(17,5,SunZ-Ahead.land);
        }
        const float Rank=Valley::length(P.root.x,P.root.y)*(Small?.28f:.48f)+6.1f*S.shade+6.5f*Occlusion
                        +9.3f*FMath::Abs((Small?1.08f:.99f)-P.scale.z)+16.f*(1.f-S.normal.z);
        Options.Add(FCandidate{I,Rank});
    }
    if(Options.IsEmpty()) return false;
    Options.Sort([](const FCandidate& A,const FCandidate& B){return A.Rank==B.Rank?A.Index<B.Index:A.Rank<B.Rank;});
    constexpr float Heights[]={11,13,18,9,1.7f,1.1f,16,12,17,8,1.5f,2.3f,.61f,.68f,.86f,.50f,.77f,.97f,.59f,1.39f,.68f,.44f};
    static_assert(UE_ARRAY_COUNT(Heights)==Valley::Stone);
    // One lookup per prototype. The camera has to avoid the outermost
    // foliage at its own height, including sprays behind the centre ray.
    struct FSize { float Height,Radius; };
    FSize Bounds[Valley::MeshSlots]{};
    for(int Slot=0;Slot<Valley::MeshSlots;++Slot)
    {
        const UStaticMesh* Asset=Field->Groves[Slot]->GetStaticMesh();
        if(!Asset) continue;
        const FBox Box=Asset->GetBoundingBox();
        const FVector Extent=Box.GetExtent(),Middle=Box.GetCenter();
        Bounds[Slot]={float(Box.Max.Z*.01),float((FMath::Max(Extent.X,Extent.Y)+Middle.Size2D())*.01)};
    }
    float Best=1.e9f;
    FVector2D Origin=FVector2D::ZeroVector;
    for(int K=0;K<FMath::Min(Options.Num(),Small?32:56);++K)
    {
        const auto& P=W.plants[Options[K].Index];
        const bool Fallen=P.stage==Valley::Fallen;
        if(Bounds[P.slot].Height<=0) continue;
        const float H=Small?Heights[P.family]*P.scale.z:
            FMath::Clamp(Bounds[P.slot].Height,.4f,28.f)*P.scale.z;
        const bool Fern=P.family==Valley::Fern;
        const float Radius=Small?FMath::Max(1.24f,H*1.37f):Bush?FMath::Max(2.32f,H*1.78f):
                           Fallen?FMath::Max(3.15f,H*1.14f):FMath::Max(4.f,H*1.37f);
        const float EyeLevel=Fern?1.7f:Small?H*.76f+.42f:Bush?H*.54f+1.03f:Fallen?2.45f:1.7f;
        const FVector2D Center=FVector2D(P.root.x,P.root.y)+(Fallen?
            FVector2D(FMath::Cos(P.yaw),FMath::Sin(P.yaw))*(H*.42f):FVector2D::ZeroVector);
        const float Target=Fallen?W.site(Center.X,Center.Y).land+.29f:
            P.root.z+H*(Fern?.48f:Small?.83f:Bush?.53f:.46f);
        // Check woody stems and the broad silhouette of nearby crowns in 3D.
        // A gap on the ground may still put the camera inside a low branch.
        struct FObstacle { FVector2D FromTarget; float Base,Top,Width,Trunk,Clearance; };
        TArray<FObstacle,TInlineAllocator<128>> Near;
        for(const auto& Q:W.plants)
        {
            if(&P==&Q) continue;
            const FVector2D Offset=FVector2D(Q.root.x,Q.root.y)-Center;
            if(Offset.SizeSquared()>Valley::sqr(Radius+8.f)) continue;
            const bool Rock=Q.family==Valley::Stone;
            const bool Herb=Valley::herb(Q.family);
            const bool Shrub=Valley::shrub(Q.family);
            const float High=Q.scale.z*(Q.stage==Valley::Fallen?1.3f:Bounds[Q.slot].Height);
            if(Herb && (!Small || Q.family!=Valley::Bulrush)) continue;
            if(Herb && Q.family==P.family) continue;
            const float Trunk=Rock||Herb||Shrub ? 0.f:.34f*Q.scale.x;
            const float Rad=Rock?Q.scale.x:Herb?.19f*Q.scale.x:Shrub?1.23f*Q.scale.x:
                            Q.stage>=Valley::Snag?Trunk:Q.family==Valley::Willow?5.1f*Q.scale.x:
                            Q.scale.x*(Valley::needle(Q.family)?3.f:4.13f);
            const float Start=Rock || Shrub || Herb ? 0.f : Q.family==Valley::Willow?.02f:
                                Q.family==Valley::Pine?.40f:Valley::needle(Q.family)?.052f:.14f;
            const float Safe=Bounds[Q.slot].Radius*Q.scale.x;
            Near.Add(FObstacle{Offset,Q.root.z+Start*High,Q.root.z+High,Rad,Trunk,Safe});
        }
        for(int I=0;I<16;++I)
        {
            const float Angle=.39269908f*I;
            const FVector2D D(FMath::Cos(Angle),FMath::Sin(Angle));
            const FVector2D Start=Center+D*Radius;
            if(Start.GetAbsMax()>150.f) continue;
            const auto Base=W.site(Start.X,Start.Y);
            const float Z=FMath::Max(Base.water,Base.land)+EyeLevel;
            const float Looking=FMath::RadiansToDegrees(FMath::Atan2(Target-Z,Radius));
            float Cost=.041f*Options[K].Rank+.036f*FMath::Abs(Looking-(Small?-13.f:Bush?-5.f:12.f));
            Cost+=(Small||Bush?.71f:1.16f)*FMath::Cos(Angle-Bearing+.23f);
            if(Fallen) Cost+=2.1f*FMath::Abs(FMath::Cos(Angle-P.yaw));
            if(P.stage==Valley::Snag || Fallen) Cost+=3.4f*Base.canopy;
            const bool Portrait=!Small && !Bush && !Fallen;
            // Project the subject's crown and bole to each possible blocker,
            // accounting for foreground parallax rather than testing one ray.
            const float HalfSpan=Portrait?.21f*H:Fallen?.41f*H:Bush?.52f*H:.09f;
            const float HalfRise=Portrait?.36f*H:Bush?.33f*H:.14f;
            for(const auto& Block:Near)
            {
                const float Safety=Block.Clearance+.61f;
                if(Z<Block.Top+.63f && Z>Block.Base-1.44f &&
                   (Block.FromTarget-D*Radius).SizeSquared()<Safety*Safety) Cost+=19.f;
                if(Cost>=Best) break;
                const float Along=FMath::Clamp(float(D.Dot(Block.FromTarget)),.0f,Radius);
                const float Gap=(Block.FromTarget-D*Along).Size();
                const float Span=HalfSpan*(1-Along/Radius);
                if(Gap>Block.Width+Span || Along<.045f) continue;
                const float Ray=FMath::Lerp(Target,Z,Along/Radius);
                const float Rise=HalfRise*(1-Along/Radius);
                if(Ray-Rise>Block.Top+.05f) continue;
                if(Block.Trunk>0 && Gap<Block.Trunk+.48f*Span) Cost+=10.f;
                if(Ray+Rise>=Block.Base-.16f)
                {
                    const float Weight=1.f-Gap/(Block.Width+Span);
                    Cost+=(Portrait?4.82f:3.7f)*Weight*FMath::Min(1.f,Along*3.f);
                }
                if(Cost>=Best) break;
            }
            if(Cost>=Best) continue;
            for(int Step=0;Step<9;++Step)
            {
                const float t=float(Step)/11;
                const FVector2D V=Start-D*(Radius*t);
                const auto S=W.site(V.X,V.Y);
                const float Gap=FMath::Lerp(Z,Target,t)-FMath::Max(S.land,S.water);
                Cost+=1.7f*FMath::Max(0.f,.41f-Gap)+S.shade*(Small?.45f:.51f);
                if(Small || Bush) Cost+=.63f*S.canopy;
                Cost+=S.cover*(Step<4?1.85f:.93f)*(Small||Bush?1.f:1.64f);
                if(Cost>=Best) break;
            }
            if(Cost<Best)
            {
                bFollowPath=false;
                XY=Start;
                Origin=Center;
                Elevation=EyeLevel;
                Focus=Options[K].Index;
                Tilt=Looking;
                Best=Cost;
            }
        }
    }
    if(Best>=1.e9f) return false;
    Lens=Small?48:Bush?62:78;
    Heading=FMath::RadiansToDegrees(FMath::Atan2(float(Origin.Y-XY.Y),float(Origin.X-XY.X)));
    bMap=false;
    Move();
    return true;
}

void AValleyWalker::Browse(int32 Direction)
{
    const auto& W=*Field->GetBasin();
    int Family=Focus>=0?int(W.plants[Focus].family):(Direction>0?-1:Valley::Stone);
    for(int I=0;I<Valley::Stone;++I)
    {
        Family=(Family+Direction+Valley::Stone)%Valley::Stone;
        if(Survey(Family)) break;
    }
    bControls=false;
    bGuide=true;
}

void AValleyWalker::AdvanceStage()
{
    const auto& W=*Field->GetBasin();
    if(Focus<0 || !Valley::tree(W.plants[Focus].family)) { Survey(Valley::Oak,Valley::Sapling); }
    else
    {
        const auto& P=W.plants[Focus];
        for(int K=1;K<=5;++K)
            if(Survey(P.family,(int(P.stage)+K)%5)) break;
    }
    bControls=false;
    bGuide=true;
}

FString AValleyWalker::GuideLabel() const
{
    if(Focus<0) return TEXT("Site conditions");
    FValleyPlant Info;
    const int Index=Focus>=Field->Trees+Field->Shrubs+Field->Rocks ? Focus-Field->Rocks:Focus;
    if(!Field->ReadPlant(Index,Info)) return FString();
    return FString::Printf(TEXT("%s    /    %s    /    %d in this valley"),*Info.Family,*Info.Stage,Info.Population);
}

FString AValleyWalker::SpecimenInfo() const
{
    const auto& World=*Field->GetBasin();
    if(Focus<0 || Focus>=int(World.plants.size()))
    {
        float Ground,Water,Wet,Shade;
        if(!Field->SampleSurface(XY*100.,Ground,Water,Wet,Shade)) return FString();
        return FString::Printf(TEXT("Ground  %+.1f m     Water  %.2f m     Moisture  %.0f%%     Shade  %.0f%%"),
            .01*Ground,.01*(Water-Ground),100*Wet,100*Shade);
    }
    const auto& P=World.plants[Focus];
    return FString::Printf(TEXT("Vitality  %.0f%%     Root moisture  %.0f%%     Elevation  %+.1f m"),
        100*P.health,100*P.wetness,P.root.z);
}

void AValleyWalker::Notify(const FString& Text)
{
    Toast=Text;
    Timer=2.65f;
}

void AValleyWalker::Choose(int32 Key)
{
    if(PreviewCloudSeed.IsSet())
    {
        PreviewCloudSeed.Reset();
        CloudMode=-1;
        LightMode=0;
        if(Key==Field->Seed) LightValley();
    }
    if (Key!=Field->Seed) { Field->Generate(Key); LightValley(); }
    bGuide=false;
    Place(View>=10?View:1);
    Notify(TEXT("N / P   Next or previous seed      G   Enter seed"));
}

void AValleyWalker::ReadInput(APlayerController& PC,float Dt)
{
    if(LitSeed!=Field->Seed || Focus>=int32(Field->GetBasin()->plants.size()))
    {
        Focus=-1;
        LightValley();
    }
    Timer=FMath::Max(0.f,Timer-Dt);
    const bool Compare=CloudKind<8 && TourTime<0 && !bTyping && PC.IsInputKeyDown(EKeys::Backslash);
    if(Compare!=bComparingSky) ShowCloudLayer(Compare);
    const auto Tap=[&](FKey Key){return PC.WasInputKeyJustPressed(Key);};
    const FKey Digits[]={EKeys::Zero,EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,
                         EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    if(!bTyping && Tap(EKeys::Tab))
    {
        TourTime=-1;
        SwitchLandscape(!Field->bHighlands);
        Place(Field->bHighlands?16:10);
        Notify(Field->bHighlands?TEXT("1–4   Viewpoints     5   Follow path     I   Tour     Tab   River"):
                                 TEXT("O   Mountain views     Tab   Highlands"));
        return;
    }
    if(!bTyping && Tap(EKeys::K))
    {
        LightMode=(LightMode+1)%9;
        LightValley();
        Notify(LightName());
    }
    if(!bTyping && (Tap(EKeys::L) || Tap(EKeys::U) || Tap(EKeys::I) || Tap(EKeys::Enter)))
    {
        const auto Trip=Tap(EKeys::Enter)?EValleyRoute::Weather:Tap(EKeys::I)?
            (Field->bHighlands?EValleyRoute::Highlands:EValleyRoute::Peaks):
            Tap(EKeys::U)?EValleyRoute::Habitats:EValleyRoute::River;
        TourTime=TourTime<0 || Route!=Trip?0.f:-1.f;
        if(Trip==EValleyRoute::River || Trip==EValleyRoute::Habitats) SwitchLandscape(false);
        Route=Trip;
        bGuide=bControls=false;
        Timer=0;
        if(TourTime<0) return;
    }
    if(TourTime>=0)
    {
        if(Tap(EKeys::B) || Tap(EKeys::Comma) || Tap(EKeys::Period) ||
           Tap(EKeys::Z) || Tap(EKeys::SpaceBar) || Tap(EKeys::Hyphen) || Tap(EKeys::Equals) || Tap(EKeys::K) || Tap(EKeys::Y) || Tap(EKeys::G) || Tap(EKeys::C) || Tap(EKeys::N) || Tap(EKeys::P) || Tap(EKeys::T) ||
           Tap(EKeys::W) || Tap(EKeys::A) || Tap(EKeys::S) || Tap(EKeys::D) || Tap(EKeys::R) || Tap(EKeys::F) ||
           Tap(EKeys::O) || Tap(EKeys::End) || Tap(EKeys::H) || Tap(EKeys::M) || Tap(EKeys::LeftBracket) || Tap(EKeys::RightBracket) || Tap(EKeys::J))
            TourTime=-1;
        for(auto D:Digits) if(Tap(D)) TourTime=-1;
        if(TourTime>=0)
        {
            const float Step=TourTime/3.6f;
            const int Cuts=Route==EValleyRoute::Highlands?HighlandLength:Route==EValleyRoute::Weather?WeatherLength:Route==EValleyRoute::Peaks?SummitLength:
                Route==EValleyRoute::Habitats?JourneyLength:TourLength;
            TourView(int32(Step)%Cuts,Step-FMath::FloorToFloat(Step),Route);
            TourTime=FMath::Fmod(TourTime+Dt,3.6f*Cuts);
            return;
        }
    }
    if(Tap(EKeys::G)) { bTyping=!bTyping; Typed.Reset(); bControls=false; return; }
    if(bTyping)
    {
        if(Tap(EKeys::Escape)) bTyping=false;
        if(Tap(EKeys::BackSpace) && Typed.Len()) Typed.LeftChopInline(1);
        if(Tap(EKeys::Hyphen) && !Typed.Len()) Typed=TEXT("-");
        for(int K=0;K<10;++K) if(Tap(Digits[K]) && Typed.Len()<(Typed.StartsWith(TEXT("-"))?11:10))
            Typed.AppendChar(TCHAR('0'+K));
        if(Tap(EKeys::Enter) && Typed.Len() && Typed!=TEXT("-"))
        {
            const int64 Key=FCString::Atoi64(*Typed);
            if(Key>=MIN_int32 && Key<=MAX_int32) { bTyping=false; Choose(int32(Key)); }
        }
        return;
    }
    if(Tap(EKeys::Hyphen) || Tap(EKeys::Equals))
    {
        const float Old=Field->MountainHeightScale;
        const float Relief=FMath::Clamp(Old+(Tap(EKeys::Equals)?.05f:-.05f),.35f,1.55f);
        if(Field->MountainDetail==EMountainDetail::Off)
        {
            Notify(TEXT("Mountain Detail is off"));
        }
        else
        {
            if(!FMath::IsNearlyEqual(Old,Relief))
            {
                Field->MountainHeightScale=Relief;
                Field->RebuildMountains();
                if(View>=10 && View<=12 && !bMap)
                {
                    // Keep the player's position and manual aim offsets.
                    const float Slope=.39f*Valley::Mountain::Profiles[Field->GetBasin()->river.region].lift;
                    const auto Pitch=[&](float Scale)
                    {
                        const float Angle=FMath::RadiansToDegrees(FMath::Atan(Slope*Scale));
                        return FMath::Max(Angle,View==10?24.f:View==11?20.f:9.f);
                    };
                    Tilt=FMath::Clamp(Tilt+Pitch(Relief)-Pitch(Old),-89.f,78.f);
                }
            }
            Notify(FString::Printf(TEXT("Relief  %.2f     /     High point %.0f m     /     -  =   Adjust"),
                                   Relief,Field->HighestSummitMetres));
        }
    }
    if(Tap(EKeys::M)) { UGameplayStatics::OpenLevel(this,TEXT("/Game/Meadow")); return; }
    if(Tap(EKeys::Y))
    {
        // Advance by region while keeping the selected world reproducible via G.
        if(Field->bHighlands){ SwitchLandscape(false); Place(10); }
        Choose(Field->NextHabitatSeed());
        Notify(TEXT("Y   Next habitat       0   Lower river       K   Lighting"));
    }
    if(Tap(EKeys::N)) Choose(Field->Seed==MAX_int32?MIN_int32:Field->Seed+1);
    if(Tap(EKeys::P)) Choose(Field->Seed==MIN_int32?MAX_int32:Field->Seed-1);
    if(Tap(EKeys::T))
    {
        Field->SetSeason(EValleySeason((int32(Field->Season)+1)%4));
        LightValley();
        if((View==13 || View==14) && !bMap) Place(View);
        if(Focus>=0 && !VisibleSpecies(Field->GetBasin()->plants[Focus].family)) Browse(1);
        Notify(TEXT("T   Change season"));
    }
    const int ShapeStep=int(Tap(EKeys::Period))-int(Tap(EKeys::Comma));
    if(ShapeStep || Tap(EKeys::Z) || Tap(EKeys::SpaceBar))
    {
        if(ShapeStep)
        {
            // Pin the family so stepping the shape never rolls a new climate.
            CloudMode=CloudKind<8?CloudKind:0;
            PreviewCloudSeed=int32(uint32(CloudSeed())+uint32(ShapeStep));
            LightValley();
        }
        else if(Tap(EKeys::Z))
        {
            CloudMode=PC.IsInputKeyDown(EKeys::LeftShift) || PC.IsInputKeyDown(EKeys::RightShift)?-1:(CloudKind+1)%9;
            if(CloudMode==-1) { PreviewCloudSeed.Reset(); LightMode=0; }
            LightValley();
        }
        bGuide=bControls=false;
        if(Tap(EKeys::SpaceBar)) Place(View==13?14:13);
        else if((View==13 || View==14) && !ShapeStep) Place(View);
        const FString Shape=CloudKind<8?FString::Printf(TEXT("    /    Cloud seed %d"),CloudSeed()):FString();
        Notify(WeatherName()+Shape+TEXT("       Z   Weather       Shift Z   Auto       K   Light"));
    }
    if(Tap(EKeys::End))
    {
        if(Field->MountainTriangles>0)
        {
            bGuide=false;
            Place(View==20?21:View==21?22:20);
            Notify(View==20?TEXT("Foothills     End   Continue"):View==21?
                TEXT("Upper slope     End   Summit"):TEXT("Summit     R   Return"));
        }
        else Notify(TEXT("Mountain detail is off"));
    }
    if(Field->bHighlands)
    {
        int Stop=Tap(EKeys::O)?(View>=15 && View<18?View+1:15):0;
        for(int K=1;K<=4;++K) if(Tap(Digits[K])) Stop=14+K;
        if(Tap(EKeys::R) || Tap(Digits[0])) Stop=15;
        if(Stop)
        {
            bGuide=false;
            Place(Stop);
            const TCHAR* Names[]={TEXT("Loch shore"),TEXT("Pastures"),TEXT("Bracken moor"),TEXT("High crags")};
            Notify(FString::Printf(TEXT("%s     O   Next stop     5   Follow path"),Names[Stop-15]));
        }
        if(Tap(Digits[5]))
        {
            bGuide=false;
            Place(19);
            bFollowPath=true;
            const Valley::Fell::Shape Land(Field->GetBasin()->river,Field->MountainHeightScale);
            Heading=Land.trailHeading(float(XY.X));
            Tilt=6;
            Notify(TEXT("W / S   Follow path     A / D   Leave path"));
        }
    }
    else if(Tap(EKeys::O))
    {
        bGuide=false;
        Place(View==10?11:View==11?12:10);
        const TCHAR* Camera=View==10?TEXT("Riverbank"):View==11?TEXT("Valley overlook"):TEXT("Peaks");
        Notify(Field->MountainTriangles>0?
               FString::Printf(TEXT("%s     /     High point %.0f m     /     O   Next view"),Camera,Field->HighestSummitMetres):
               FString(Camera));
    }
    if(Tap(EKeys::H)) { bMap=!bMap; Notify(TEXT("H   Toggle overhead")); }
    if(Tap(EKeys::C)) { bControls=!bControls; Timer=0; }
    if(Tap(EKeys::F)) { bGuide=!bGuide; bControls=false; Timer=0; }
    if(Tap(EKeys::RightBracket)) Browse(1);
    if(Tap(EKeys::LeftBracket)) Browse(-1);
    if(Tap(EKeys::J)) AdvanceStage();
    if(!Field->bHighlands)
    {
        if(Tap(EKeys::R)) { Place(1); Notify(TEXT("Riverbank")); }
        if(Tap(Digits[0])) { Place(0); bGuide=false; Notify(Field->ReachName()); }
        for(int K=1;K<10;++K) if(Tap(Digits[K])) { Place(K); Notify(Focus>=0?GuideLabel():SpecimenInfo()); }
    }
    if(Tap(EKeys::B))
    {
        bWind=!bWind;
        Field->SetWind(Field->WindDirection,bWind?1:0,1);
        if(Sky.IsValid()) Sky->SetWindRate(bWind?CloudRate:0.f);
        Notify(bWind?TEXT("Wind on"):TEXT("Wind paused"));
    }
    if(Tap(EKeys::V))
    {
        bShadow=!bShadow;
        Field->SetGrassShadows(bShadow);
        Notify(bShadow?TEXT("Grass shadows on"):TEXT("Grass shadows off"));
    }
    if(Tap(EKeys::X))
    {
        bFoot=!bFoot;
        Field->TrackActor(bFoot?this:nullptr);
        Notify(bFoot?TEXT("Footsteps on"):TEXT("Footsteps off"));
    }
    const auto Axis=[&](FKey A,FKey B){return float(PC.IsInputKeyDown(A))-float(PC.IsInputKeyDown(B));};
    float X,Y;
    PC.GetInputMouseDelta(X,Y);
#if !UE_BUILD_SHIPPING
    if(Capture) X=Y=0;
#endif
    if(!bMap)
    {
        Heading=FRotator::NormalizeAxis(Heading+X*.14f+Axis(EKeys::Right,EKeys::Left)*72*Dt);
        Tilt=FMath::Clamp(Tilt+Y*.14f+Axis(EKeys::Up,EKeys::Down)*62*Dt,-89.f,78.f);
    }
    const bool Fast=PC.IsInputKeyDown(EKeys::LeftShift);
    const float Climb=(View==13 || View==14)?FMath::Max(12.f,Elevation*.34f)*(Fast?2.6f:1.f):Fast?13.f:1.6f+Elevation*.43f;
    Elevation=FMath::Clamp(Elevation+Axis(EKeys::E,EKeys::Q)*Dt*Climb,.34f,View>=13?1750.f:210.f);
    const float Speed=(bMap?24.f:FMath::Clamp(Elevation*1.23f,2.51f,31.f))*(Fast?3.2f:1.f);
    float S,C;
    FMath::SinCos(&S,&C,FMath::DegreesToRadians(bMap?90.f:Heading));
    const float U=Axis(EKeys::W,EKeys::S),V=Axis(EKeys::D,EKeys::A);
    if(U!=0 || V!=0) Focus=-1;
    if(V!=0 || bMap) bFollowPath=false;
    if(bFollowPath)
    {
        if(U==0) { Move(); return; }
        const Valley::Fell::Shape Land(Field->GetBasin()->river,Field->MountainHeightScale);
        const float Along=float(XY.X);
        const float Grade=Land.pathY(Along+.5f)-Land.pathY(Along-.5f);
        const float Next=FMath::Clamp(Along+Speed*Dt*U/FMath::Sqrt(1+Grade*Grade),21.f,795.f);
        // Apply only the change in bearing so the player can keep looking
        // to either side or back downhill while walking in either direction.
        Heading=FRotator::NormalizeAxis(Heading+(Land.trailHeading(Next)-Land.trailHeading(Along)));
        Trail(Next);
        return;
    }
    XY+=FVector2D(C*U-S*V,S*U+C*V).GetSafeNormal()*(Speed*Dt);
    const double Edge=Field->TravelExtentMetres()-.5;
    XY.X=FMath::Clamp(XY.X,-Edge,Edge);
    XY.Y=FMath::Clamp(XY.Y,-Edge,Edge);
    Move();
}

void AValleyWalker::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC=Cast<APlayerController>(GetController());
    if(!PC || !PC->IsLocalController() || PC->GetViewTarget()!=this || !Field.IsValid() || !Field->GetBasin()) return;
#if !UE_BUILD_SHIPPING
    if (Capture) { Record(*PC,Dt); return; }
#endif
    ReadInput(*PC,Dt);
}
