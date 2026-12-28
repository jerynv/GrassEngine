#include "MeadowWalk.h"
#include "GrassField.h"
#include "GrassModel.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

struct FMeadowInput
{
    float Forward=0,Right=0,Turn=0,Look=0,Raise=0;
    bool Sprint=false,Overhead=false,Breeze=false,Contact=false,Lean=false,Reset=false,Controls=false;
};

AGrassMeadowGameMode::AGrassMeadowGameMode()
{
    DefaultPawnClass=AGrassMeadowPawn::StaticClass();
    HUDClass=AGrassMeadowHUD::StaticClass();
}

AGrassMeadowPawn::AGrassMeadowPawn()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Feet")));
    Eye=CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
    Eye->SetupAttachment(RootComponent);
    Eye->SetUsingAbsoluteRotation(true);
    Eye->bConstrainAspectRatio=false;
    Eye->SetFieldOfView(68);
}

void AGrassMeadowPawn::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<AGrassField> It(GetWorld());It;++It)
    {
        if (It->Surface==EGrassSurface::DemonstrationHills)
        {
            Field=*It;
#if WITH_EDITOR
            // Only the sample waits for its material before revealing the field.
            // User projects stay on Unreal's regular asynchronous loading path.
            if (Field->Material) Field->Material->EnsureIsComplete();
#endif
            break;
        }
    }
#if !UE_BUILD_SHIPPING
    const TCHAR* Args=FCommandLine::Get();
    if (FParse::Param(Args,TEXT("GrassStills")) || FParse::Param(Args,TEXT("GrassCoverage")) ||
        FParse::Param(Args,TEXT("GrassContinuity")) ||
        FParse::Param(Args,TEXT("GrassBench")) || FParse::Param(Args,TEXT("GrassMotion")))
    {
        SetActorTickEnabled(false);
        return;
    }
    if (FParse::Param(Args,TEXT("GrassWalk"))) TestFrame=0;
#endif
    Drive(FMeadowInput(),0);
    if (Field.IsValid())
    {
        Field->AddTickPrerequisiteActor(this);
        Field->TrackActor(this);
    }
}

void AGrassMeadowPawn::Drive(const FMeadowInput& In,float Dt)
{
    HintTime=FMath::Max(0.f,HintTime-Dt);
    if (In.Controls)
    {
        bControls=!bControls;
        HintTime=0;
    }
    const auto Notify=[this](const TCHAR* Message)
    {
        Hint=Message;
        HintTime=bControls?0.f:1.8f;
    };
    if (In.Reset)
    {
        Position=FVector2D(-320,-1480);
        Heading=76;
        Pitch=-9;
        Height=93;
        bOverhead=false;
        if (HintTime<2) Notify(TEXT("Back at the start       C   Controls"));
    }
    if (In.Overhead) bOverhead=!bOverhead;
    Heading=FRotator::NormalizeAxis(Heading+In.Turn);
    Pitch=FMath::Clamp(Pitch+In.Look,-87.f,75.f);
    Height=FMath::Clamp(Height+In.Raise*110.f*Dt,40.f,400.f);
    float S,C;
    FMath::SinCos(&S,&C,FMath::DegreesToRadians(Heading));
    const FVector2D Step(C*In.Forward-S*In.Right,S*In.Forward+C*In.Right);
    Position+=Step.GetSafeNormal()*(Dt*(In.Sprint?470.f:180.f));
    Position.X=FMath::Clamp(Position.X,-3920.0,3920.0);
    Position.Y=FMath::Clamp(Position.Y,-3920.0,3920.0);
    SetActorLocation(FVector(Position.X,Position.Y,GrassModel::ground(Position.X,Position.Y)));
    Eye->SetRelativeLocation(FVector(0,0,bOverhead?320:Height));
    Eye->SetWorldRotation(FRotator(bOverhead?-89:Pitch,Heading,0));

    if (!Field.IsValid()) return;
    if (In.Contact)
    {
        bContact=!bContact;
        Field->TrackActor(bContact?this:nullptr);
        Notify(bContact?TEXT("Footsteps on"):TEXT("Footsteps off"));
    }
    if (In.Breeze)
    {
        bBreeze=!bBreeze;
        Field->SetWind(Field->WindDirection,bBreeze?1:0,1);
        Notify(bBreeze?TEXT("Breeze on"):TEXT("Breeze off"));
    }
    if (In.Lean)
    {
        bLean=!bLean;
        // A further LOD reduction cost local coverage with little GPU benefit.
        // Keep the same geometry and remove grass shadow casters only.
        for(auto* Batch : {Field->Grass.Get(),Field->SeedHeads.Get()})
            Batch->SetCastShadow(!bLean && Field->bCastGrassShadows);
        Notify(Field->Grass->CastShadow?TEXT("Grass shadows on"):TEXT("Grass shadows off"));
    }
}

void AGrassMeadowPawn::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC=Cast<APlayerController>(GetController());
    if (!PC || !PC->IsLocalController()) return;
    if (PC->GetViewTarget()!=this) return;
    if (PC->WasInputKeyJustPressed(EKeys::M))
    {
        UGameplayStatics::OpenLevel(this,TEXT("/Game/RiverValley"));
        return;
    }
    auto Axis=[PC](FKey Plus,FKey Minus)
    {
        return float(PC->IsInputKeyDown(Plus))-float(PC->IsInputKeyDown(Minus));
    };
    FMeadowInput In;
    In.Forward=Axis(EKeys::W,EKeys::S);
    In.Right=Axis(EKeys::D,EKeys::A);
    In.Raise=Axis(EKeys::E,EKeys::Q);
    float X,Y;
    PC->GetInputMouseDelta(X,Y);
    In.Turn=X*.13f+Axis(EKeys::Right,EKeys::Left)*85*Dt;
    In.Look=Y*.13f+Axis(EKeys::Up,EKeys::Down)*65*Dt;
    In.Sprint=PC->IsInputKeyDown(EKeys::LeftShift);
    In.Overhead=PC->WasInputKeyJustPressed(EKeys::H);
    In.Contact=PC->WasInputKeyJustPressed(EKeys::X);
    In.Breeze=PC->WasInputKeyJustPressed(EKeys::B);
    In.Lean=PC->WasInputKeyJustPressed(EKeys::V);
    In.Reset=PC->WasInputKeyJustPressed(EKeys::R);
    In.Controls=PC->WasInputKeyJustPressed(EKeys::C);
    Drive(In,Dt);
#if !UE_BUILD_SHIPPING
    if (TestFrame>=0) Playtest(*PC);
#endif
}

#if !UE_BUILD_SHIPPING
void AGrassMeadowPawn::Playtest(APlayerController& PC)
{
    // Send keys directly to this game controller. Input goes through the
    // normal Unreal key-state processing before the pawn reads it next frame.
    const int I=TestFrame++;
    const auto Hold=[I,&PC](FKey Key,int First,int End)
    {
        if (I==First) PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1));
        if (I==End) PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0));
    };
    Hold(EKeys::E,30,50);
    Hold(EKeys::Left,30,50);
    Hold(EKeys::R,65,66);
    Hold(EKeys::W,189,309);
    Hold(EKeys::H,259,260);
    Hold(EKeys::C,276,277);
    Hold(EKeys::C,296,297);
    Hold(EKeys::B,254,255);
    Hold(EKeys::B,329,330);
    Hold(EKeys::X,319,320);
    Hold(EKeys::X,344,345);
    Hold(EKeys::V,319,320);
    Hold(EKeys::V,344,345);
    Hold(EKeys::R,349,350);
    bool Valid=Field.IsValid() && PC.GetViewTarget()==this;
    if (Valid && I==60) Valid=Heading<65 && Height>115;
    if (Valid && I==288) Valid=bControls && bOverhead && !bBreeze;
    if (Valid && I==302)
        Valid=!bControls && bOverhead && !bBreeze && Field->Interactor==this &&
            FMath::IsNearlyEqual((Position-FVector2D(-320,-1480)).Size(),339.,3.1);
    if (Valid && I==325)
        Valid=!Field->Interactor && !Field->Grass->CastShadow && !Field->SeedHeads->CastShadow &&
            FMath::IsNearlyEqual(Field->Grass->GetLODDistanceScale(),Field->DetailDistanceScale) &&
            FMath::IsNearlyEqual(Field->SeedHeads->GetLODDistanceScale(),Field->DetailDistanceScale);
    if (Valid && I==359)
        Valid=!bOverhead && bBreeze && Field->Interactor==this && Field->Grass->CastShadow &&
            Position.Equals(FVector2D(-320,-1480));
    if (!Valid)
    {
        UE_LOG(LogTemp,Error,TEXT("Grass walk failed at %d, heading %.1f, height %.1f, moved %.1f cm"),
            I,Heading,Height,(Position-FVector2D(-320,-1480)).Size());
        FPlatformMisc::RequestExit(false);
        return;
    }
    if (I==180 || I==288 || I==302)
    {
        const FString Out=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("GrassCapture"));
        FPlatformFileManager::Get().GetPlatformFile().CreateDirectoryTree(*Out);
        const FString Path=Out/(I==180?TEXT("walk.png"):I==288?TEXT("controls.png"):TEXT("footstep.png"));
        FScreenshotRequest::RequestScreenshot(Path,false,false,false);
    }
    if (I==360)
    {
        UE_LOG(LogTemp,Display,TEXT("Grass walk complete: simulated keys, camera, movement, wind, tracking, controls, shadow toggle, LOD retention and reset passed"));
        FPlatformMisc::RequestExit(false);
    }
}
#endif
