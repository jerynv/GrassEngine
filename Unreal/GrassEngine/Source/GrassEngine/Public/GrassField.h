#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrassField.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UTexture2D;

UENUM(BlueprintType)
enum class EGrassSurface : uint8
{
    Plane,
    TraceWorldStatic,
    DemonstrationHills
};

/** Patch transforms are baked on rebuild. Idle fields do not tick. */
UCLASS()
class GRASSENGINE_API AGrassField : public AActor
{
    GENERATED_BODY()
public:
    AGrassField();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Grass")
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Grass;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Grass")
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> SeedHeads;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Appearance")
    TObjectPtr<UStaticMesh> ClumpMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Appearance")
    TObjectPtr<UStaticMesh> FloweringMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Appearance")
    TObjectPtr<UMaterialInterface> Material;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Appearance", meta=(ClampMin="0",ClampMax="1"))
    float FloweringFraction = .16f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Scatter", meta=(ClampMin="1",ClampMax="500000"))
    int32 ClumpCount = 12000;

    /** Half size in local centimetres. The default gives 7.5 patches per square metre. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Scatter")
    FVector2D Extent = FVector2D(2000,2000);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Scatter")
    int32 Seed = 1337;

#if WITH_EDITORONLY_DATA
    /** Optional red channel in field UVs. On editor Rebuild, bake up to 2048 x 2048 linear samples.
     * Black excludes patches before tracing. White preserves all candidates. */
    UPROPERTY(EditAnywhere, Category="Grass|Scatter")
    TObjectPtr<UTexture2D> DensityTexture;
#endif

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Grass|Scatter")
    FIntPoint BakedMaskSize=FIntPoint(0,0);

    /** Redistribute clumps towards the centre of the field. Zero keeps a uniform grid. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Scatter", meta=(ClampMin="0",ClampMax="0.5"))
    float CenterBias = 0;

    /** Optional soft edge in local cm. Leave at zero where adjacent fields meet. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Scatter", meta=(ClampMin="0"))
    float EdgeFade = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Scatter")
    EGrassSurface Surface = EGrassSurface::Plane;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Scatter", meta=(ClampMin="1",EditCondition="Surface == EGrassSurface::TraceWorldStatic"))
    float TraceHalfHeight = 2000;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Scatter", meta=(ClampMin="0",ClampMax="89"))
    float MaxSlopeDegrees = 50;

    /** End of the grass transition in cm. The per-blade fade window opens at 48 percent. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Performance", meta=(ClampMin="100"))
    float CullDistance = 7200;

    /** Higher values keep dense leaves further from the camera. Applies on Rebuild. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Performance", meta=(ClampMin="0.25",ClampMax="3"))
    float DetailDistanceScale = .64f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Performance")
    bool bCastGrassShadows = false;

    /** XY wind direction in world space. Set Strength to zero for still air. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Wind")
    FVector2D WindDirection = FVector2D(1,.32);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Wind", meta=(ClampMin="0",ClampMax="2"))
    float Strength = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Wind", meta=(ClampMin="0",ClampMax="4"))
    float Speed = 1;

    /** Optional tracked foot or pawn. Grass springs back as the contact moves away. */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Grass|Bend")
    TObjectPtr<AActor> Interactor;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Bend", meta=(ClampMin="1",ClampMax="300"))
    float Radius = 55;

    /** Seconds for the swept contact to shrink by half. Zero gives a single live point. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grass|Bend", meta=(ClampMin="0",ClampMax="1"))
    float RecoveryHalfLife = .18f;

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Grass")
    virtual void Rebuild();

    UFUNCTION(BlueprintCallable, Category="Grass")
    virtual void SetWind(FVector2D Direction, float Amplitude, float Rate);

    UFUNCTION(BlueprintCallable, Category="Grass")
    void SetBendAt(FVector WorldCenter, float RadiusCm);

    UFUNCTION(BlueprintCallable, Category="Grass")
    void TrackActor(AActor* Target);

    UFUNCTION(BlueprintPure, Category="Grass")
    virtual int32 GetPatchCount() const;

    virtual void PostLoad() override;
    virtual void PostRegisterAllComponents() override;
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaSeconds) override;

protected:
    virtual void BeginPlay() override;

    /** Moving fields plant their cells separately and share the wind material. */
    virtual bool UsesFixedScatter() const { return true; }

    /** A generated landscape can project candidates without per-instance ray casts. */
    virtual bool Plant(int32 Index, FVector& Position, FVector& Normal, float& Height, float& Dry) const { return true; }

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LiveMaterial;

private:

    UPROPERTY()
    TArray<uint8> DensitySamples;
    UPROPERTY()
    bool bHasBuiltField = false;

#if WITH_EDITOR
    bool BakeDensity();
#endif
    FLinearColor Contact = FLinearColor(0,0,0,0);
    FLinearColor Trail = FLinearColor(0,0,0,0);
    uint64 ContactFrame = 0;
    bool bContactChanged = false;
    bool bTracking = false;
    void BindMaterial();
    void ApplyContact(const FLinearColor& Next, float Elapsed);
};
