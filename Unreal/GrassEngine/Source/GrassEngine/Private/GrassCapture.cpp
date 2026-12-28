#include "GrassCapture.h"

#if !UE_BUILD_SHIPPING
#include "GrassField.h"
#include "GrassBlend.h"
#include "GrassBatchComponent.h"
#include "GrassModel.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/App.h"
#include "RenderTimer.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "DynamicRHI.h"
#include "RHIStats.h"
#include "UnrealClient.h"

namespace GrassCapture
{
namespace
{
struct FView
{
    float X,Y,Height,Pitch,Yaw,Fov;
};
constexpr FView Views[]={
    {-320,-1480,93,-9,76,68},
    {92,-615,68,-8,112,54},
    {-1100,-2700,375,-18,64,80},
    {60,-450,310,-87,90,70},
    {-320,-1480,93,-9,76,68},
    {60,-450,310,-87,90,70},
    {60,-450,310,-87,90,70}
};

void Move(ACameraActor& Cam,const FView& V)
{
    Cam.SetActorLocationAndRotation(FVector(V.X,V.Y,GrassModel::ground(V.X,V.Y)+V.Height),
                                   FRotator(V.Pitch,V.Yaw,0));
    Cam.GetCameraComponent()->SetFieldOfView(V.Fov);
}

FView Path(float T)
{
    return {-320.f+520.f*T,-1480.f+1120.f*T,93.f+33.f*FMath::Sin(T*PI*2),
             -9.f-5.f*FMath::Sin(T*PI),76.f+22.f*T,68.f};
}

enum class EMode { Stills, Motion, Benchmark, Coverage, Continuity };
class FRun
{
    TWeakObjectPtr<AGrassField> Field;
    TWeakObjectPtr<ACameraActor> Camera;
    EMode Mode;
    int Frame=0,Stage=0;
    double Last=0;
    FString Directory,Rows;
    FDelegateHandle Handle;
    static constexpr int Warmup=90;
    static constexpr int Samples=360;
    TWeakObjectPtr<AActor> ContactActor;

    void Variant(int V)
    {
        Field->Grass->SetVisibility(V!=0);
        Field->SeedHeads->SetVisibility(V!=0);
        auto* Force=IConsoleManager::Get().FindConsoleVariable(TEXT("foliage.ForceLOD"));
        if (!Force)
        {
            UE_LOG(LogTemp,Error,TEXT("Grass comparison requires foliage.ForceLOD"));
            return;
        }
        Force->Set(V==1?0:-1,ECVF_SetByConsole);
        for(auto* Group:{Field->Grass.Get(),Field->SeedHeads.Get()})
            Group->SetForcedLodModel(V==1?1:0);
        // Forced LOD0 is the original, unmorphed reference.
        for(auto* Group:{Field->Grass.Get(),Field->SeedHeads.Get()})
            Group->SetCustomPrimitiveDataFloat(0,V==1?0.f:GrassBlend::ProjectionRadius(
                *Group,Group->GetAverageScale(),Group->GetLODDistanceScale()));
        UE_LOG(LogTemp,Display,TEXT("Grass treatment %d, forced LOD %d"),V,Force->GetInt());
    }

    void Snapshot(const FString& Name)
    {
        FScreenshotRequest::RequestScreenshot(Directory/(Name+TEXT(".png")),false,false,false);
    }

    void Done()
    {
        UE_LOG(LogTemp,Display,TEXT("Grass capture complete: %s"),*Directory);
        FPlatformMisc::RequestExit(false);
        FCoreDelegates::OnEndFrame.Remove(Handle);
    }

    // Hold the projection and six patches fixed. Sweep the instance distance scale
    // through each mesh boundary, then bring the cull limit through the same
    // plants. White silhouettes isolate geometric changes from TAA, lighting,
    // gusts and camera motion. All measurements use the normal instance path.
    void Continuity()
    {
        constexpr int Steps=65;
        constexpr float Arm=680.f, Fov=40.f;
        const int Level=Stage/Steps, I=Stage%Steps;
        if(Level==UE_ARRAY_COUNT(GrassModel::Levels)) { Done(); return; }
        if(Stage==0 && !Frame)
        {
            const FRotator View(-46,90,0);
            Camera->SetActorLocationAndRotation(FVector(0,0,210)-Arm*View.Vector(),View);
            Camera->GetCameraComponent()->SetFieldOfView(Fov);
            Field->SetWind(FVector2D(1,0),0,0);
            // Wide, short clumps and upright ones have distinct projected
            // bounds even with the same mesh, lighting and actor transform.
            const bool Varied=FParse::Param(FCommandLine::Get(),TEXT("GrassSizes"));
            const FVector Sizes[]={FVector(.82,.82,1.15),FVector(1.,1.,.68),FVector(1.17,1.17,.42)};
            int Row=0;
            for(auto* Group:{Field->Grass.Get(),Field->SeedHeads.Get()})
            {
                Group->bAutoRebuildTreeOnInstanceChanges=false;
                Group->ClearInstances();
                Group->SetCastShadow(false);
                for(int Col=-1;Col<=1;++Col)
                {
                    const FTransform T(FRotator(0,Col*67+Row*23,0),FVector(146*Col,Row?77:-77,185),
                                       Varied ? Sizes[Col+1] : FVector::OneVector);
                    const int Index=Group->AddInstance(T);
                    Group->SetCustomDataValue(Index,0,.4f,false);
                    Group->SetCustomDataValue(Index,1,45.f,false);
                }
                Group->bAutoRebuildTreeOnInstanceChanges=true;
                Group->BuildTreeIfOutdated(false,true);
                ++Row;
            }
        }
        if(!Frame)
        {
            const float Projection=(16.f/9)/FMath::Tan(FMath::DegreesToRadians(.5f*Fov));
            const bool LastLevel=Level+1==UE_ARRAY_COUNT(GrassModel::Levels);
            const float Ratio=LastLevel?.34f+.84f*I/(Steps-1):.51f+.64f*I/(Steps-1);
            for(auto* Group:{Field->Grass.Get(),Field->SeedHeads.Get()})
            {
                const auto* Data=Group->GetStaticMesh()->GetRenderData();
                const float Radius=Data->Bounds.SphereRadius;
                const float Screen=Data->ScreenSize[Level+(LastLevel?0:1)].GetValue();
                // Keep the projected cut at the same reference distance in both
                // renderers. This probe uses a 40 degree lens on the default camera.
                auto* Batch=Cast<UGrassBatchComponent>(Group);
                const float Lens=Batch && Batch->GpuScale()>0 ? (Fov/90.f)/UGrassBatchComponent::ReferenceScale : 1.f;
                const float Scale=Lens*Arm*Screen/(Projection*Radius*(LastLevel?1.5f:Ratio));
                Group->SetLODDistanceScale(Scale);
                Group->SetCustomPrimitiveDataFloat(0,GrassBlend::ProjectionRadius(*Group,Group->GetAverageScale(),Scale));
                GrassBlend::Range(*Group,LastLevel?Arm/Ratio:12000.f);
                if(!I) UE_LOG(LogTemp,Display,TEXT("Grass continuity %s band %d radius %.3f screen %.5f expected %.5f, group %s"),
                    *Group->GetStaticMesh()->GetName(),Level,Radius,Screen,GrassModel::Levels[Level+(LastLevel?0:1)].screen,
                    *Group->GetAverageScale().ToString());
            }
        }
        if(++Frame==(Stage==0?120:4))
        {
            if(!I)
            {
                for(auto* Group:{Field->Grass.Get(),Field->SeedHeads.Get()})
                {
                    const auto* Batch=Cast<UGrassBatchComponent>(Group);
                    const bool Gpu=Batch && Batch->GpuScale()>0;
                    const auto& Values=Group->GetCustomPrimitiveData().Data;
                    const float Factor=Values.IsValidIndex(1)?Values[1]:0.f;
                    if(Gpu!=(Factor>0.f) || !FMath::IsFinite(Factor))
                        UE_LOG(LogTemp,Error,TEXT("Grass view and proxy disagree on LOD mode"));
                    UE_LOG(LogTemp,Display,TEXT("Grass detail %s band %d path %s factor %.6f"),
                        *Group->GetStaticMesh()->GetName(),Level,Gpu?TEXT("GPU"):TEXT("HISM"),Factor);
                }
            }
            Snapshot(FString::Printf(TEXT("sweep-%d-%03d"),Level,I));
            ++Stage;
            Frame=0;
        }
    }

    void Benchmark()
    {
        // Each treatment appears once in each ordinal position.
        constexpr int Order[]={0,2,1,1,0,2,2,1,0};
        const int V=Order[Stage];
        const double Now=FPlatformTime::Seconds();
        if(Frame==0)
        {
            Variant(V);
            Move(*Camera,Path(0));
        }
        if(Frame>=Warmup)
        {
            const int Sample=Frame-Warmup;
            const auto ToMs=[](uint32 Cycles) { return 1000.*FPlatformTime::ToSeconds(Cycles); };
            const FIntPoint Size=Field->GetWorld()->GetGameViewport()->Viewport->GetSizeXY();
            Rows+=FString::Printf(TEXT("%d,%s,%d,%d,%d,%.5f,%.5f,%.5f,%.5f,%d,%d\n"),
                Stage/3+1,V==0?TEXT("ground"):V==1?TEXT("full"):TEXT("adaptive"),Sample,
                Size.X,Size.Y,(Now-Last)*1000.,ToMs(GGameThreadTime),ToMs(GRenderThreadTime),
                ToMs(RHIGetGPUFrameCycles()),GNumDrawCallsRHI[0],GNumPrimitivesDrawnRHI[0]);
            Move(*Camera,Path(float(Sample+1)/Samples));
        }
        Last=Now;
        if(++Frame==Warmup+Samples)
        {
            UE_LOG(LogTemp,Display,TEXT("Grass pass %d/9 complete"),Stage+1);
            Frame=0;
            if(++Stage==UE_ARRAY_COUNT(Order))
            {
                if (!FFileHelper::SaveStringToFile(Rows,*(Directory/TEXT("frames.csv")),
                    FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
                    UE_LOG(LogTemp,Error,TEXT("Cannot write the benchmark CSV to %s"),*Directory);
                Done();
            }
        }
    }

    void Movie()
    {
        constexpr int Durations[]={90,150,120};
        constexpr int Start[]={0,90,240};
        if (Stage==UE_ARRAY_COUNT(Durations)) { Done(); return; }
        const int Settle=Stage?24:Warmup;
        const int Index=FMath::Max(Frame-Settle,0);
        const float T=float(Index)/(Durations[Stage]-1);
        if (Stage==0)
        {
            FView V=Views[0];
            V.Yaw-=5*T;
            V.Height+=12*T;
            Move(*Camera,V);
        }
        else if (Stage==1) Move(*Camera,Path(T));
        else
        {
            if (!Frame)
            {
                Move(*Camera,Views[3]);
                ContactActor=Field->GetWorld()->SpawnActor<ACameraActor>();
                Field->Radius=85;
                Field->TrackActor(ContactActor.Get());
            }
            const float X=-228+576*T, Y=-450+35*FMath::Sin(2*PI*T);
            ContactActor->SetActorLocation(FVector(X,Y,GrassModel::ground(X,Y)));
        }
        if (Frame>=Settle)
            Snapshot(FString::Printf(TEXT("frame-%04d"),Start[Stage]+Index));
        if (++Frame==Settle+Durations[Stage])
        {
            ++Stage;
            Frame=0;
        }
    }

public:
    FRun(AGrassField& Actor,EMode RunMode): Field(&Actor),Mode(RunMode)
    {
        Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("GrassCapture"));
        if(Mode==EMode::Continuity && FParse::Param(FCommandLine::Get(),TEXT("GrassSizes")))
            Directory/=TEXT("Sizes");
        FPlatformFileManager::Get().GetPlatformFile().CreateDirectoryTree(*Directory);
        Rows=TEXT("repeat,variant,frame,width,height,wall_ms,game_ms,render_ms,gpu_ms,draws,primitives\n");
    }

    void Tick()
    {
        if (!Field.IsValid()) { Done(); return; }
        UWorld* World=Field->GetWorld();
        if (!Camera.IsValid())
        {
            auto* PC=World->GetFirstPlayerController();
            if (!PC || !World->GetGameViewport() || !World->GetGameViewport()->Viewport) return;
            Camera=World->SpawnActor<ACameraActor>();
            Camera->GetCameraComponent()->bConstrainAspectRatio=false;
            PC->bAutoManageActiveCameraTarget=false;
            if (APawn* Pawn=PC->GetPawn()) Pawn->SetActorHiddenInGame(true);
            PC->SetViewTarget(Camera.Get());
            Move(*Camera,Views[0]);
            float Scale=Field->DetailDistanceScale;
            if (FParse::Value(FCommandLine::Get(),TEXT("GrassScale="),Scale))
            {
                Scale=FMath::Clamp(Scale,.25f,3.f);
                Field->Grass->SetLODDistanceScale(Scale);
                Field->SeedHeads->SetLODDistanceScale(Scale);
                for(auto* Group:{Field->Grass.Get(),Field->SeedHeads.Get()})
                    Group->SetCustomPrimitiveDataFloat(0,GrassBlend::ProjectionRadius(*Group,Group->GetAverageScale(),Scale));
            }
            if (FParse::Param(FCommandLine::Get(),TEXT("GrassLean")))
            {
                Field->Grass->SetCastShadow(false);
                Field->SeedHeads->SetCastShadow(false);
            }
            if (Mode==EMode::Coverage || Mode==EMode::Continuity)
            {
                auto* White=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/M_White.M_White"));
                auto* Black=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/M_Black.M_Black"));
                if (!White || !Black)
                {
                    UE_LOG(LogTemp,Error,TEXT("Unable to load the grass coverage materials."));
                    Done();
                    return;
                }
                White->EnsureIsComplete();
                Black->EnsureIsComplete();
                Field->Grass->SetMaterial(0,White);
                Field->SeedHeads->SetMaterial(0,White);
                for (TActorIterator<AStaticMeshActor> It(World);It;++It)
                    It->GetStaticMeshComponent()->SetMaterial(0,Black);
                auto& Flags=World->GetGameViewport()->EngineShowFlags;
                Flags.SetAtmosphere(false);
                Flags.SetFog(false);
                Flags.SetBloom(false);
                Flags.SetAntiAliasing(false);
            }
#if WITH_EDITOR
            // A cold shader cache must never turn the first mask into a checkerboard.
            if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
            UE_LOG(LogTemp,Display,TEXT("Grass capture: %d patches, LOD scale %.2f, shadow %d, fixed %d at %.2f Hz"),
                Field->GetPatchCount(),Field->Grass->GetLODDistanceScale(),int(Field->Grass->CastShadow),
                int(FApp::UseFixedTimeStep()),1.0/FApp::GetFixedDeltaTime());
        }
        if(Mode==EMode::Benchmark) { Benchmark(); return; }
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        if (Mode==EMode::Continuity) { Continuity(); return; }
        if (Mode==EMode::Coverage)
        {
            if (Stage==6) { Done(); return; }
            if (!Frame)
            {
                Variant((Stage%2)==0?2:1);
                Move(*Camera,Views[Stage==0 || Stage==1?0:Stage==2 || Stage==3?2:3]);
            }
            if (++Frame==(Stage==0?180:60))
            {
                Snapshot(FString::Printf(TEXT("coverage-%d"),Stage++));
                Frame=0;
            }
            return;
        }
        if (Mode==EMode::Stills)
        {
            constexpr const TCHAR* Names[]={TEXT("meadow"),TEXT("blades"),TEXT("hills"),TEXT("overhead"),
                TEXT("full"),TEXT("still"),TEXT("contact")};
            static_assert(UE_ARRAY_COUNT(Names)==UE_ARRAY_COUNT(Views));
            if(Stage==UE_ARRAY_COUNT(Views)) { Done(); return; }
            if (Frame==0)
            {
                Variant(Stage==4?1:2);
                if (Stage>=5) Field->SetWind(FVector2D(1,0),0,0);
                if (Stage==6) Field->SetBendAt(FVector(60,-450,GrassModel::ground(60,-450)),95);
                Move(*Camera,Views[Stage]);
            }
            if(++Frame==(Stage==0?130:45))
            {
                Snapshot(Names[Stage++]);
                Frame=0;
            }
            return;
        }
        Movie();
    }

    void Start(const TSharedRef<FRun>& Self)
    {
        // Done removes this delegate. Hold a reference until Tick has returned.
        Handle=FCoreDelegates::OnEndFrame.AddLambda([Self](){ const auto Alive=Self; Alive->Tick(); });
    }
};
}

void StartIfRequested(AGrassField& Field)
{
    if (!FApp::IsGame() || !Field.GetWorld()->IsGameWorld()) return;
    const TCHAR* Args=FCommandLine::Get();
    EMode Mode;
    if (FParse::Param(Args,TEXT("GrassBench"))) Mode=EMode::Benchmark;
    else if (FParse::Param(Args,TEXT("GrassStills"))) Mode=EMode::Stills;
    else if (FParse::Param(Args,TEXT("GrassMotion"))) Mode=EMode::Motion;
    else if (FParse::Param(Args,TEXT("GrassCoverage"))) Mode=EMode::Coverage;
    else if (FParse::Param(Args,TEXT("GrassContinuity"))) Mode=EMode::Continuity;
    else return;
    static bool Started=false;
    if (Started) return;
    Started=true;
    auto Run=MakeShared<FRun>(Field,Mode);
    Run->Start(Run);
}
}
#endif
