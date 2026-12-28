#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrassCloudSky.generated.h"

class ADirectionalLight;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTextureRenderTargetVolume;
class UVolumeTexture;
class UVolumetricCloudComponent;

UENUM(BlueprintType)
enum class EGrassCloud : uint8
{
    Cumulus, Cumulonimbus, Cirrus, Lenticular, Mammatus, Stratocumulus, Supercell,
    Sea UMETA(DisplayName="Sea of clouds")
};

UENUM(BlueprintType)
enum class EGrassCloudQuality : uint8 { Fast, Balanced, Cinematic };

/** A seeded atmosphere for a level with a Sky Atmosphere and a directional light.
 * Use one cloud component per sky. Location offsets the layer, yaw aims the main bank. */
UCLASS(Blueprintable)
class GRASSENGINE_API AGrassCloudSky : public AActor
{
    GENERATED_BODY()
public:
    AGrassCloudSky();

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Clouds")
    TObjectPtr<UVolumetricCloudComponent> Clouds;

    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds")
    int32 Seed=18;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds")
    EGrassCloud Family=EGrassCloud::Cumulus;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds")
    EGrassCloudQuality Quality=EGrassCloudQuality::Balanced;

    /** Height of the condensation level above the anchor point. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds",meta=(ClampMin=".5",ClampMax="15",Units="km"))
    float BaseAltitudeKm=2.21f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds",meta=(ClampMin="0",ClampMax="45",Units="km"))
    float DistanceKm=8.7f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds",meta=(ClampMin=".2",ClampMax="2.5"))
    float Size=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds",meta=(ClampMin="0",ClampMax="2"))
    float Erosion=1.38f;
    /** Fraction of the thin wind-stretched ice layer to keep above the main bank. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds",meta=(ClampMin="0",ClampMax="1"))
    float HighWisps=.49f;

    /** The first directional light in the world is used when this is left empty. */
    UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="Clouds|Light")
    TObjectPtr<ADirectionalLight> Sun;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds|Light",meta=(ClampMin="0",ClampMax="3"))
    float Density=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds|Light",meta=(ClampMin="0",ClampMax="3"))
    float Scattering=.91f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds|Light",meta=(ClampMin="0"))
    float Exposure=.59f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds|Light")
    FLinearColor SkyFill=FLinearColor(.32f,.52f,.83f);

    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Clouds|Motion",meta=(ClampMin="-40",ClampMax="40"))
    float WindRate=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds|Motion",meta=(ClampMin="0",ClampMax="2"))
    float Shear=.36f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds|Motion",meta=(ClampMin="0",ClampMax="2"))
    float Lift=.55f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Clouds|Motion",meta=(ClampMin="0",ClampMax="2"))
    float Swirl=.32f;

    UFUNCTION(BlueprintCallable,Category="Clouds")
    void SetWeather(int32 NewSeed,EGrassCloud NewFamily);
    /** Apply edited parameters. An unchanged shape reuses its density cache. */
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Clouds")
    void UpdateClouds();
    /** Set to zero to freeze the current weather without a jump. */
    UFUNCTION(BlueprintCallable,Category="Clouds")
    void SetWindRate(float Rate);
    UFUNCTION(BlueprintCallable,Category="Clouds")
    void SetWeatherTime(float Seconds);

    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
#if WITH_EDITOR
    virtual void PostRegisterAllComponents() override;
#endif
private:
    UPROPERTY()
    TSoftObjectPtr<UMaterialInterface> CloudMaterial;
    UPROPERTY(Transient,DuplicateTransient)
    TObjectPtr<UVolumeTexture> Cells;
    UPROPERTY(Transient,DuplicateTransient)
    TObjectPtr<UTextureRenderTargetVolume> Field;
    UPROPERTY(Transient,DuplicateTransient)
    TObjectPtr<UTextureRenderTargetVolume> Lighting;
    UPROPERTY(Transient,DuplicateTransient)
    TObjectPtr<UMaterialInstanceDynamic> Instance;

    TWeakObjectPtr<ADirectionalLight> AutomaticSun;
    int32 LastSeed=0, LastKind=-1;
    float LastErosion=-1, LastExtinction=-1, TimeBias=0;
    FVector3f NoiseOrigin=FVector3f::ZeroVector;
    FVector3f LastSun=FVector3f::ZeroVector;
    FLinearColor LastKey=FLinearColor::Black;
    void RefreshLighting(bool bFullUpdate);
};
