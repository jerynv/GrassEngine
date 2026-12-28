#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "ValleyWalk.generated.h"

class ARiverValley;
class AGrassCloudSky;
class UCameraComponent;
class FValleyCapture;
enum class EValleyRoute : uint8 { River, Habitats, Peaks, Weather, Highlands };

UCLASS(NotPlaceable,NotBlueprintable)
class AValleyHUD final : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

UCLASS(NotBlueprintable)
class ARiverValleyGameMode final : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARiverValleyGameMode();
    virtual void InitGame(const FString& Map,const FString& Options,FString& Error) override;
};

UCLASS(NotPlaceable,NotBlueprintable)
class AValleyWalker final : public APawn
{
    GENERATED_BODY()
public:
    AValleyWalker();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    friend class AValleyHUD;
    friend class FValleyCapture;
    UPROPERTY()
    TObjectPtr<UCameraComponent> Eye;
    TWeakObjectPtr<ARiverValley> Field;
    FVector2D XY=FVector2D::ZeroVector;
    float Heading=80,Tilt=-6,Elevation=1.7f,Lens=70;
    int32 View=10, Focus=-1;
    bool bControls=false,bGuide=false,bMap=false,bWind=true,bFoot=true,bShadow=true,bTyping=false;
    FString Typed,Toast;
    float Timer=7;
    void Move();
    void SwitchLandscape(bool Highlands);
    void Trail(float X);
    bool bFollowPath=false;
    void Place(int32 Number,float Motion=0);
    static constexpr int TourLength=7;
    static constexpr int JourneyLength=12;
    static constexpr int SummitLength=5;
    static constexpr int WeatherLength=8;
    static constexpr int HighlandLength=5;
    EValleyRoute Route=EValleyRoute::River;
    float PathHeight=-1;
    float TourTime=-1;
    int32 LightMode=0;
    int32 AppliedLight=0;
    int32 LitSeed=0;
    TWeakObjectPtr<AGrassCloudSky> Sky;
    bool bComparingSky=false;
    int32 CloudMode=-1,CloudKind=0,CloudQuality=1;
    TOptional<int32> WeatherSeed,PreviewCloudSeed;
    float CloudRate=1;
    int32 CloudSeed() const;
    int32 CurrentWeather() const;
    void ShowCloudLayer(bool bCompare);
    void Weather();
    void WeatherView(int32 Cut,float Motion);
    FString WeatherName() const;
    void LightValley();
    FString LightName() const;
    void TourView(int32 Cut,float Motion,EValleyRoute Trip);
    void Choose(int32 Key);
    bool Survey(int32 Family,int32 Stage=-1);
    void Browse(int32 Direction);
    void AdvanceStage();
    bool VisibleSpecies(int32 Family) const;
    void Notify(const FString& Text);
    void ReadInput(APlayerController& PC,float Dt);
    FString SpecimenInfo() const;
    FString GuideLabel() const;

#if !UE_BUILD_SHIPPING
    TSharedPtr<FValleyCapture> Capture;
    void StartCapture();
    void Record(APlayerController& PC,float Dt);
#endif
};
