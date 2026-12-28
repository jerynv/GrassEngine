#include "ValleyWalk.h"

#if !UE_BUILD_SHIPPING
#include "GrassCloudSky.h"
#include "RiverValley.h"
#include "ValleyModel.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "RHIStats.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

class FValleyCapture
{
public:
    enum EMode { Stills, Film, Walk, Bench, Look, Atlas, Journey, Stress, Ranges, Summits, Skies, Skybench, Weather };
    EMode Mode;
    int Frame=0,Stage=0,Seed=0,Count=0;
    int32 WeatherChoice=-1;
    float Land=0,Summit=0;
    double Last=0;
    FTransform HeldView;
    double HeldBearing=0;
    FVector2D Start;
    FString Directory,Rows;
    explicit FValleyCapture(EMode Type,AValleyWalker& P) : Mode(Type)
    {
        Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("ValleyCapture"));
        FPlatformFileManager::Get().GetPlatformFile().CreateDirectoryTree(*Directory);
        P.Timer=0;
        const auto* Nanite=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Nanite"));
        UE_LOG(LogTemp,Display,TEXT("Valley renderer setting r.Nanite=%d"),Nanite?Nanite->GetInt():-1);
        Seed=P.Field->Seed;
        WeatherChoice=P.CloudMode;
        Count=P.Field->GetPatchCount();
        Start=P.XY;
        Land=P.Field->GetBasin()->site(34.4f,-18.8f).land;
        Rows=TEXT("repeat,variant,frame,width,height,wall_ms,game_ms,render_ms,gpu_ms,draws,primitives\n");
    }

    void Shot(const FString& Name)
    {
        FScreenshotRequest::RequestScreenshot(Directory/(Name+TEXT(".png")),false,false,false);
    }
    void End(bool Pass=true)
    {
        if(Pass) { UE_LOG(LogTemp,Display,TEXT("Valley capture complete: %s"),*Directory); }
        else UE_LOG(LogTemp,Error,TEXT("Valley validation failed at frame %d stage %d"),Frame,Stage);
        FPlatformMisc::RequestExit(false);
    }

    void Stages(AValleyWalker& P)
    {
        struct FView { int Number,Season; const TCHAR* Name; };
        const FView Shots[]={
            {1,1,TEXT("bank")},{2,1,TEXT("confluence")},{3,1,TEXT("ridge")},{9,1,TEXT("watershed")},
            {4,1,TEXT("oak")},{5,1,TEXT("willow")},{6,1,TEXT("fir")},{7,1,TEXT("hazel")},{8,1,TEXT("snag")},
            {1,0,TEXT("spring")},{1,2,TEXT("autumn")},{1,3,TEXT("winter")},{3,2,TEXT("ridge-autumn")},
            {3,3,TEXT("ridge-winter")},{0,1,TEXT("lower")},{1,1,TEXT("morning")},{1,1,TEXT("evening")},{1,1,TEXT("mist")}};
        if(FScreenshotRequest::IsScreenshotRequested()) return;
        if(Stage==(Mode==Look?1:UE_ARRAY_COUNT(Shots))) { End(); return; }
        const auto& V=Shots[Stage];
        if(!Frame && Mode==Look)
        {
            float T;
            if(FParse::Value(FCommandLine::Get(),TEXT("ValleyMotion="),T))
                P.Place(P.View,FMath::Clamp(T,0.f,1.f));
        }
        if(!Frame && Mode!=Look)
        {
            if(Stage>=UE_ARRAY_COUNT(Shots)-3)
            {
                P.LightMode=Stage-UE_ARRAY_COUNT(Shots)+5;
                P.LightValley();
            }
            P.Field->SetSeason(EValleySeason(V.Season));
            P.LightValley();
            P.Place(V.Number);
        }
        if(++Frame==(Stage==0?125:41))
        {
            const FString Name=Mode==Look?TEXT("view"):V.Name;
            const auto Location=P.Eye->GetComponentLocation();
            UE_LOG(LogTemp,Display,TEXT("Valley image %s (%s) pitch %.2f yaw %.2f"),*Name,*Location.ToString(),P.Tilt,P.Heading);
            Shot(Name);
            Frame=0; ++Stage;
        }
    }

    void CloudDecks(AValleyWalker& P)
    {
        if(FScreenshotRequest::IsScreenshotRequested()) return;
        if(Stage==8) { End(); return; }
        if(!Frame)
        {
            P.CloudMode=Stage;
            P.LightValley();
            P.Place(P.View);
            if(!P.Sky.IsValid() || !P.Sky->Clouds->GetMaterial() || int(P.Sky->Family)!=Stage)
            { End(false); return; }
        }
        if(++Frame==(Stage?64:125))
        {
            Shot(FString::Printf(TEXT("sky-%d"),Stage));
            Frame=0;
            ++Stage;
        }
    }

    // Photograph the actual specimens picked by the in-game guide. A missing
    // family is a failed capture, never a silently substituted specimen.
    void Specimens(AValleyWalker& P)
    {
        if(FScreenshotRequest::IsScreenshotRequested()) return;
        constexpr int Views=int(Valley::Stone)+int(Valley::Fallen)+1;
        if(Stage==Views) { End(); return; }
        const bool ByAge=Stage>=Valley::Stone;
        const int Species=ByAge?int(Valley::Oak):Stage;
        const int Age=ByAge?Stage-Valley::Stone:-1;
        if(!Frame && !P.Survey(Species,Age)) { End(false); return; }
        if(++Frame==(Stage?45:125))
        {
            const FString Name=ByAge?FString::Printf(TEXT("state-%d"),Age):FString::Printf(TEXT("plant-%02d"),Species);
            UE_LOG(LogTemp,Display,TEXT("Valley specimen %s | %s | %s"),*Name,*P.GuideLabel(),*P.SpecimenInfo());
            const auto& Actual=P.Field->GetBasin()->plants[P.Focus];
            if(Actual.family!=Species || (ByAge && Actual.stage!=Age)) { End(false); return; }
            Shot(Name);
            Frame=0;
            ++Stage;
        }
    }

    void Movie(AValleyWalker& P)
    {
        if(FScreenshotRequest::IsScreenshotRequested()) return;
        const int Cuts=Mode==Weather?AValleyWalker::WeatherLength:Mode==Summits?AValleyWalker::SummitLength:
                       Mode==Journey?AValleyWalker::JourneyLength:AValleyWalker::TourLength;
        if(Stage==Cuts) { End(); return; }
        const int Settle=Stage?39:103;
        constexpr int Frames=108;
        const float T=FMath::Max(Frame-Settle,0)/float(Frames-1);
        P.TourView(Stage,T,Mode==Weather?EValleyRoute::Weather:Mode==Summits?EValleyRoute::Peaks:
                   Mode==Journey?EValleyRoute::Habitats:EValleyRoute::River);
        const TCHAR* Prefix=Mode==Weather?TEXT("weather"):Mode==Summits?TEXT("summits"):
            Mode==Journey?TEXT("journey"):TEXT("film");
        if(Frame>=Settle) Shot(FString::Printf(TEXT("%s-%04d"),Prefix,Stage*Frames+Frame-Settle));
        if(++Frame==Settle+Frames) { ++Stage; Frame=0; }
    }

    void Check(AValleyWalker& P,APlayerController& PC)
    {
        auto& F=*P.Field.Get();
        const int I=Frame++;
        auto Key=[&](FKey K,int First,int Duration=1)
        {
            if(I==First) PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Pressed,1));
            if(I==First+Duration) PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Released,0));
        };
        Key(EKeys::W,70,60);
        Key(EKeys::T,81);
        Key(EKeys::H,135);
        Key(EKeys::B,138);
        Key(EKeys::C,149);
        Key(EKeys::V,155);
        Key(EKeys::X,158);
        Key(EKeys::C,190);
        Key(EKeys::N,197);
        Key(EKeys::P,244);
        Key(EKeys::Five,280);
        Key(EKeys::F,290);
        Key(EKeys::J,328);
        Key(EKeys::RightBracket,332);
        Key(EKeys::LeftBracket,336);
        Key(EKeys::G,340);
        Key(EKeys::One,345);
        Key(EKeys::Seven,351);
        Key(EKeys::Enter,385);
        Key(EKeys::R,419);
        Key(EKeys::H,423);
        if(I==92 && (F.Season!=EValleySeason::Autumn || F.GetPatchCount()!=Count)) { End(false); return; }
        if(I==171 && (!P.bControls || !P.bMap || P.bWind || P.bShadow || P.bFoot || F.Interactor ||
                       !FMath::IsNearlyEqual((P.XY-Start).Size(),2.51,.08))) { End(false); return; }
        if(I==176) Shot(TEXT("controls"));
        if(I==236 && (F.Seed==Seed || F.GetBasin()->site(34.4f,-18.8f).land==Land)) { End(false); return; }
        if(I==274 && (F.Seed!=Seed || F.GetPatchCount()!=Count || F.GetBasin()->site(34.4f,-18.8f).land!=Land))
        { End(false); return; }
        if(I==326)
        {
            if(!P.bGuide || P.Focus<0 || P.View!=5) { End(false); return; }
            Shot(TEXT("guide"));
        }
        if(I==331 && (P.Focus<0 || F.GetBasin()->plants[P.Focus].stage==Valley::Mature)) { End(false); return; }
        if(I==335 && (P.Focus<0 || F.GetBasin()->plants[P.Focus].family!=Valley::Hazel)) { End(false); return; }
        if(I==339 && (P.Focus<0 || F.GetBasin()->plants[P.Focus].family!=Valley::Willow)) { End(false); return; }
        if(I==378) Shot(TEXT("entry"));
        if(I==469)
        {
            if(P.bTyping || !P.bMap || F.Seed!=17 || !F.Trees || !F.Shrubs) { End(false); return; }
            Shot(TEXT("reseeded"));
        }
        Key(EKeys::Zero,483);
        Key(EKeys::L,502);
        Key(EKeys::L,542);
        if(I==499 && (P.View!=0 || P.bMap || F.ReachName().IsEmpty())) { End(false); return; }
        if(I==533 && (P.TourTime<=0 || P.View!=1 || F.Season!=EValleySeason::Summer)) { End(false); return; }
        Key(EKeys::K,551);
        Key(EKeys::K,558);
        Key(EKeys::K,565);
        Key(EKeys::K,572);
        Key(EKeys::K,579);
        for(int Extra=0;Extra<4;++Extra) Key(EKeys::K,582+Extra*3);
        if(I==569 && P.AppliedLight!=3) { End(false); return; }
        for(int Zone=0;Zone<Valley::RegionCount;++Zone)
        {
            const int First=595+Zone*28;
            Key(EKeys::Y,First);
            if(I==First+21)
            {
                const auto Expected=Valley::Region((int(Valley::Hardwood)+Zone+1)%Valley::RegionCount);
                if(F.GetBasin()->river.region!=Expected || !F.Trees || !F.Herbs || F.Seed!=P.LitSeed)
                { End(false); return; }
            }
        }
        constexpr int Finish=595+28*Valley::RegionCount;
        Key(EKeys::U,Finish);
        if(I==Finish+28 && (P.TourTime<=0 || P.Route!=EValleyRoute::Habitats || F.Seed!=1337 || F.Season!=EValleySeason::Summer))
        { End(false); return; }
        Key(EKeys::U,Finish+32);
        for(int K=0;K<4;++K)
        {
            const int First=Finish+49+K*12;
            Key(EKeys::O,First);
            if(I==First+8 && (P.View!=10+K%3 || P.Focus>=0 || P.bMap || P.Elevation<=0 ||
               F.MountainTriangles<=0 || F.HighestSummitMetres<=1000.f))
            { End(false); return; }
        }
        if(I==Finish+98 && (P.TourTime>=0 || P.LightMode!=0)) { End(false); return; }
        Key(EKeys::I,Finish+100);
        if(I==Finish+113 && (P.TourTime<=0 || P.Route!=EValleyRoute::Peaks || P.View!=10 || P.AppliedLight!=1))
        { End(false); return; }
        Key(EKeys::I,Finish+117);
        if(I==Finish+126)
        {
            if(P.TourTime>=0) { End(false); return; }
            Summit=F.HighestSummitMetres;
        }
        Key(EKeys::Equals,Finish+130);
        if(I==Finish+141 && (F.HighestSummitMetres<=Summit || F.GetPatchCount()!=Count))
        { End(false); return; }
        Key(EKeys::Hyphen,Finish+145);
        if(I==Finish+158 && (!FMath::IsNearlyEqual(Summit,F.HighestSummitMetres,.01f) || F.GetPatchCount()!=Count))
        { End(false); return; }
        Key(EKeys::SpaceBar,Finish+160);
        if(I==Finish+171 && (!P.Sky.IsValid() || P.View!=13 || P.CloudMode!=-1 || P.CloudKind!=0 ||
                            P.Sky->Seed!=18 || !P.Sky->Clouds->GetMaterial()))
        { End(false); return; }
        for(int K=1;K<=8;++K)
        {
            const int First=Finish+172+K*9;
            Key(EKeys::Z,First);
            if(I==First+6 && (P.CloudKind!=K || P.Sky->Clouds->IsVisible()!=(K<8) ||
                (K<8 && int(P.Sky->Family)!=K) || F.Seed!=1337 || F.GetPatchCount()!=Count))
            { End(false); return; }
        }
        Key(EKeys::LeftShift,Finish+256,6);
        Key(EKeys::Z,Finish+258);
        if(I==Finish+269 && (!P.Sky.IsValid() || !P.Sky->Clouds->IsVisible() || P.CloudKind!=0 || P.CloudMode!=-1))
        { End(false); return; }
        Key(EKeys::SpaceBar,Finish+273);
        if(I==Finish+280 && (P.View!=14 || P.Elevation<=700)) { End(false); return; }
        Key(EKeys::Enter,Finish+285);
        if(I==Finish+296 && (P.TourTime<=0 || P.Route!=EValleyRoute::Weather || P.View!=13))
        { End(false); return; }
        Key(EKeys::Enter,Finish+302);
        Key(EKeys::Right,Finish+305,3);
        Key(EKeys::W,Finish+305,3);
        if(I==Finish+310 && (P.TourTime>=0 || !P.Sky.IsValid() || P.Sky->Seed!=18 || P.Sky->WindRate!=0.f))
        { End(false); return; }
        if(I==Finish+310)
        {
            HeldView=P.Eye->GetComponentTransform();
            HeldBearing=P.Sky->GetActorRotation().Yaw;
        }
        Key(EKeys::Period,Finish+312);
        if(I==Finish+318 && (P.Sky->Seed!=19 || P.CloudKind!=0 || F.GetPatchCount()!=Count || F.Seed!=1337))
        { End(false); return; }
        Key(EKeys::Comma,Finish+320);
        if((I==Finish+318 || I==Finish+325) &&
           (!HeldView.Equals(P.Eye->GetComponentTransform(),.001) ||
            !FMath::IsNearlyEqual(HeldBearing,P.Sky->GetActorRotation().Yaw,.001)))
        { End(false); return; }
        Key(EKeys::B,Finish+326);
        if(I==Finish+330 && (P.Sky->Seed!=18 || P.Sky->WindRate!=P.CloudRate || !P.bWind))
        { End(false); return; }
        Key(EKeys::Period,Finish+333);
        Key(EKeys::LeftShift,Finish+340,6);
        Key(EKeys::Z,Finish+342);
        if(I==Finish+352)
        {
            if(P.CloudMode!=-1 || P.PreviewCloudSeed.IsSet() || P.Sky->Seed!=18) { End(false); return; }
            HeldView=P.Eye->GetComponentTransform();
            P.Timer=0;
        }
        Key(EKeys::Backslash,Finish+355,54);
        if(I==Finish+402 || I==Finish+457)
        {
            const bool Comparing=I==Finish+402;
            if(P.bComparingSky!=Comparing || !P.Sky.IsValid() || P.Sky->Clouds->IsVisible()==Comparing ||
               P.Sky->Seed!=18 || !HeldView.Equals(P.Eye->GetComponentTransform(),.001))
            { End(false); return; }
            Shot(Comparing?TEXT("previous-sky"):TEXT("restored-sky"));
        }
        if(I>=Finish+458 && !FScreenshotRequest::IsScreenshotRequested()) End();
    }

    static void Treatment(AValleyWalker& P,int V)
    {
        auto& F=*P.Field.Get();
        for(auto& Grove:F.Groves) Grove->SetVisibility(V!=0);
        if(V!=0) F.SetSeason(F.Season);
        for(auto* Group:{F.Grass.Get(),F.SeedHeads.Get()})
        {
            Group->SetVisibility(V!=0);
            Group->SetCastShadow(V==1);
        }
        P.Place(1);
    }

    // Exercise both the user-facing V switch and the exact render state changes
    // made in the timing fixture. The stress run contributes no timing samples.
    void Switches(AValleyWalker& P,APlayerController& PC)
    {
        constexpr int First=72, Taps=96, Step=6;
        constexpr int StartBatches=First+Step*Taps;
        constexpr int Order[]={0,2,1,2,0,1};
        constexpr int Batches=32*UE_ARRAY_COUNT(Order);
        constexpr int LastBatch=StartBatches+Step*Batches;
        const int I=Frame++;
        const auto& F=*P.Field.Get();
        if(I<First) return;
        if(I<StartBatches)
        {
            const int Phase=(I-First)%Step;
            if(Phase<2)
                PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::V,Phase==0?IE_Pressed:IE_Released,Phase==0?1:0));
            if(Phase==4)
            {
                const bool On=((I-First)/Step)%2==1;
                if(P.bShadow!=On || F.Grass->CastShadow!=On || F.SeedHeads->CastShadow!=On)
                { End(false); return; }
            }
        }
        else if(I<LastBatch)
        {
            const int V=Order[((I-StartBatches)/Step)%UE_ARRAY_COUNT(Order)];
            if((I-StartBatches)%Step==0) Treatment(P,V);
            if(F.Grass->IsVisible()!=(V!=0) || F.SeedHeads->IsVisible()!=(V!=0) ||
               F.Grass->CastShadow!=(V==1) || F.SeedHeads->CastShadow!=(V==1) || F.GetPatchCount()!=Count)
            { End(false); return; }
        }
        else if(I==LastBatch+48)
        {
            UE_LOG(LogTemp,Display,TEXT("Valley stress complete: %d shadow inputs and %d batch switches"),Taps,Batches);
            End(F.Seed==Seed && F.GetPatchCount()==Count && F.Grass->CastShadow && F.Grass->IsVisible());
        }
    }

    void Time(AValleyWalker& P)
    {
        constexpr int Rounds[]={0,2,1,1,0,2,2,1,0};
        constexpr int Warm=80, N=360;
        const int V=Rounds[Stage];
        const bool Mountains=Mode==Ranges;
        const bool SkyCost=Mode==Skybench;
        const TCHAR* Names[]={TEXT("original"),TEXT("valley"),TEXT("full")};
        const TCHAR* SkiesMeasured[]={TEXT("clear"),TEXT("original"),TEXT("clouds")};
        if(!Frame)
        {
            if(Mountains)
            {
                auto& F=*P.Field.Get();
                F.MountainDetail=EMountainDetail(V);
                F.Rebuild();
                if(F.GetPatchCount()!=Count || F.Seed!=Seed ||
                   (V==0?F.MountainTriangles!=0:V==1?F.MountainTriangles<=0 || F.MountainTriangles>=500000:
                    F.MountainTriangles<1048576))
                { End(false); return; }
                P.Place(P.View);
            }
            else if(SkyCost)
            {
                P.CloudMode=V==0?8:V==1?9:WeatherChoice;
                P.Weather();
                P.Place(P.View);
                if(!P.Sky.IsValid() || P.Sky->Clouds->IsVisible()!=(V==2)) { End(false); return; }
            }
            else Treatment(P,V);
        }
        // Capture each treatment at the same pose, well before measurement.
        if(SkyCost && Stage<3 && Frame==Warm/2) Shot(SkiesMeasured[V]);
        const double Now=FPlatformTime::Seconds();
        if(Frame>=Warm)
        {
            const int I=Frame-Warm;
            const auto ToMs=[](uint32 Cycles){return FPlatformTime::ToSeconds(Cycles)*1000.;};
            const FIntPoint Size=P.GetWorld()->GetGameViewport()->Viewport->GetSizeXY();
            Rows+=FString::Printf(TEXT("%d,%s,%d,%d,%d,%.5f,%.5f,%.5f,%.5f,%d,%d\n"),
                Stage/3+1,Mountains?Names[V]:SkyCost?SkiesMeasured[V]:V==0?TEXT("terrain"):V==1?TEXT("valley"):TEXT("lean"),I,Size.X,Size.Y,
                (Now-Last)*1000,ToMs(GGameThreadTime),ToMs(GRenderThreadTime),ToMs(RHIGetGPUFrameCycles()),
                GNumDrawCallsRHI[0],GNumPrimitivesDrawnRHI[0]);
            P.Place((Mountains || SkyCost)?P.View:1,float(I+1)/N);
        }
        Last=Now;
        if(++Frame==Warm+N)
        {
            Frame=0;
            UE_LOG(LogTemp,Display,TEXT("Valley performance pass %d of 9"),Stage+1);
            if(++Stage==UE_ARRAY_COUNT(Rounds))
                End(FFileHelper::SaveStringToFile(Rows,*(Directory/TEXT("frames.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        }
    }
};

void AValleyWalker::StartCapture()
{
    const TCHAR* Args=FCommandLine::Get();
    const TCHAR* Flags[]={TEXT("ValleyStills"),TEXT("ValleyFilm"),TEXT("ValleyWalk"),TEXT("ValleyBench"),
        TEXT("ValleyLook"),TEXT("ValleyAtlas"),TEXT("ValleyJourney"),TEXT("ValleyStress"),TEXT("ValleyRanges"),
        TEXT("ValleySummits"),TEXT("ValleySkies"),TEXT("ValleySkybench"),TEXT("ValleyWeather")};
    for(int I=0;I<UE_ARRAY_COUNT(Flags);++I) if(FParse::Param(Args,Flags[I]))
    {
#if WITH_EDITOR
        for(auto* Parent:{Field->Soil.Get(),Field->Water.Get(),Field->Branches.Get(),Field->Leaves.Get(),
                         Field->MountainRock.Get(),Field->Timberline.Get(),Field->Granite.Get(),Field->Material.Get(),Field->Wildflowers.Get()})
            if(Parent) Parent->EnsureIsComplete();
        if(Sky.IsValid())
        {
            UMaterialInterface* CloudMat=Sky->Clouds->GetMaterial();
            if(CloudMat) CloudMat->EnsureIsComplete();
            UE_LOG(LogTemp,Display,TEXT("Valley sky material %s layer %.2f through %.2f km"),
                   *GetNameSafe(CloudMat),Sky->Clouds->LayerBottomAltitude,
                   Sky->Clouds->LayerBottomAltitude+Sky->Clouds->LayerHeight);
        }
        if(GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
        Capture=MakeShared<FValleyCapture>(FValleyCapture::EMode(I),*this);
        break;
    }
}

void AValleyWalker::Record(APlayerController& PC,float Dt)
{
    switch(Capture->Mode)
    {
        case FValleyCapture::Stills:
        case FValleyCapture::Look: Capture->Stages(*this); break;
        case FValleyCapture::Weather:
        case FValleyCapture::Summits:
        case FValleyCapture::Journey:
        case FValleyCapture::Film: Capture->Movie(*this); break;
        case FValleyCapture::Atlas: Capture->Specimens(*this); break;
        case FValleyCapture::Skies: Capture->CloudDecks(*this); break;
        case FValleyCapture::Walk: ReadInput(PC,Dt); Capture->Check(*this,PC); break;
        case FValleyCapture::Ranges:
        case FValleyCapture::Skybench:
        case FValleyCapture::Bench: Capture->Time(*this); break;
        case FValleyCapture::Stress: ReadInput(PC,Dt); Capture->Switches(*this,PC); break;
    }
}
#endif
