#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "MeadowWalk.generated.h"

class UCameraComponent;
class AGrassField;
struct FMeadowInput;

UCLASS(NotPlaceable, NotBlueprintable)
class AGrassMeadowHUD final : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

/** Used only by the sample project's GameMapsSettings. */
UCLASS(NotBlueprintable)
class AGrassMeadowGameMode final : public AGameModeBase
{
    GENERATED_BODY()
public:
    AGrassMeadowGameMode();
};

UCLASS(NotPlaceable, NotBlueprintable)
class AGrassMeadowPawn final : public APawn
{
    GENERATED_BODY()
public:
    AGrassMeadowPawn();
    void BeginPlay() override;
    void Tick(float DeltaTime) override;

private:
    friend class AGrassMeadowHUD;
    UPROPERTY()
    TObjectPtr<UCameraComponent> Eye;

    TWeakObjectPtr<AGrassField> Field;
    FVector2D Position=FVector2D(-320,-1480);
    float Heading=76;
    float Pitch=-9;
    float Height=93;
    bool bOverhead=false;
    bool bBreeze=true;
    bool bContact=true;
    bool bLean=false;
    bool bControls=false;
    float HintTime=7.f;
    const TCHAR* Hint=TEXT("WASD   Walk       H   Overhead       C   Controls");

    void Drive(const FMeadowInput& Input,float DeltaTime);

#if !UE_BUILD_SHIPPING
    int32 TestFrame=-1;
    void Playtest(APlayerController& PC);
#endif
};
