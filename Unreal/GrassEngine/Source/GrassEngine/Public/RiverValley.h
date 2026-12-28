#pragma once

#include "CoreMinimal.h"
#include "GrassField.h"
#include "RiverValley.generated.h"

class UProceduralMeshComponent;
namespace Valley { struct World; namespace Mountain { struct RockCache; struct Surface; } }

UENUM(BlueprintType)
enum class EValleySeason : uint8 { Spring, Summer, Autumn, Winter };

UENUM(BlueprintType)
enum class EMountainDetail : uint8
{
    /** The original short horizon. */
    Off,
    /** Static profiles simplified for observers inside the valley. */
    Valley,
    /** Keep every radial sample. Useful for views from outside the valley. */
    Full,
    /** Keep the reverse slopes of every mountain for travel beyond the valley. */
    Traverse
};

/** Immutable observations from the current seed. Index order is stable across seasons. */
USTRUCT(BlueprintType)
struct GRASSENGINE_API FValleyPlant
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Valley")
    FString Family;
    UPROPERTY(BlueprintReadOnly, Category="Valley")
    FString Stage;
    UPROPERTY(BlueprintReadOnly, Category="Valley")
    FVector RootLocalCm=FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="Valley")
    float Vitality=0;
    UPROPERTY(BlueprintReadOnly, Category="Valley")
    float RootMoisture=0;
    UPROPERTY(BlueprintReadOnly, Category="Valley")
    int32 Population=0;
};

/** One replayable drainage basin, forest and meadow. Local Z is up. */
UCLASS()
class GRASSENGINE_API ARiverValley : public AGrassField
{
    GENERATED_BODY()
public:
    ARiverValley();

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley")
    TArray<TObjectPtr<UProceduralMeshComponent>> TerrainTiles;

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley")
    TObjectPtr<UProceduralMeshComponent> Channels;

    /** Rendered range. Terrain Collision includes its rock but excludes the tree line. */
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley")
    TArray<TObjectPtr<UProceduralMeshComponent>> MountainTiles;

    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Valley|Mountains")
    EMountainDetail MountainDetail=EMountainDetail::Valley;

    /** Multiplier on the habitat's natural relief. Does not move the river or trees. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Valley|Mountains",meta=(ClampMin="0.35",ClampMax="1.55"))
    float MountainHeightScale=1.f;

    /** Highest camera altitude over the valley centre. Higher views reveal more reverse slopes. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,AdvancedDisplay,Category="Valley|Mountains",meta=(ClampMin="210",ClampMax="3000",Units="m"))
    float MountainViewHeightMetres=210.f;

    /** Keep about 2 MiB of unscaled rock for repeated height or detail changes. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,AdvancedDisplay,Category="Valley|Mountains")
    bool bCacheMountainShape=false;

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Mountains")
    int32 MountainTriangles=0;

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Mountains")
    int32 TimberTriangles=0;

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Mountains")
    float HighestSummitMetres=0.f;

    /** Highest emitted vertex of the range in actor-local metres. */
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Mountains")
    FVector SummitMetres=FVector::ZeroVector;

    /** Half-width of the built landscape in local metres. */
    UFUNCTION(BlueprintPure, Category="Valley")
    float TravelExtentMetres() const;

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley")
    TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Groves;

    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Valley")
    EValleySeason Season=EValleySeason::Summer;

    /** Collision is optional. SampleSurface avoids a trace for the walk camera. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Valley")
    bool bTerrainCollision=true;

    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Valley",meta=(ClampMin=".3",ClampMax="2"))
    float TreeDetailScale=.83f;

    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Valley",meta=(ClampMin="3000",ClampMax="55000"))
    float TreeCullDistance=28500;

    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Valley")
    bool bTreeShadows=true;

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Population")
    int32 Trees=0;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Population")
    int32 Shrubs=0;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Population")
    int32 Rocks=0;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Population")
    int32 Deadwood=0;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Valley|Population")
    int32 Herbs=0;

    /** Search by hash only. Pass the result to Generate to enter the next habitat. */
    UFUNCTION(BlueprintPure, Category="Valley")
    int32 NextHabitatSeed() const;

    UFUNCTION(BlueprintPure, Category="Valley")
    FString RegionName() const;

    UFUNCTION(BlueprintPure, Category="Valley")
    FString ReachName() const;

    /** Local centimetres per second of visual drift, interpolated from the water mesh. False on dry land. */
    UFUNCTION(BlueprintPure, Category="Valley")
    bool SampleCurrent(FVector2D LocalXY,FVector2D& Flow,float& Depth) const;

    /** Number of addressable woody plants and herbs, excluding stones and grass. */
    UFUNCTION(BlueprintPure, Category="Valley")
    int32 PlantCount() const { return Trees+Shrubs+Herbs; }

    UFUNCTION(BlueprintPure, Category="Valley")
    bool ReadPlant(int32 Index,FValleyPlant& Info) const;

    /** Ordered like Valley::MeshSlots. Mature tree, understory, snag, then stone meshes. */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TArray<TObjectPtr<UStaticMesh>> Library;

    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TObjectPtr<UMaterialInterface> Soil;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TObjectPtr<UMaterialInterface> MountainRock;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TObjectPtr<UMaterialInterface> Timberline;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TObjectPtr<UMaterialInterface> Water;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TObjectPtr<UMaterialInterface> Branches;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TObjectPtr<UMaterialInterface> Leaves;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TObjectPtr<UMaterialInterface> Granite;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Valley|Library")
    TObjectPtr<UMaterialInterface> Wildflowers;

    UFUNCTION(BlueprintCallable, Category="Valley")
    void Generate(int32 NewSeed);

    /** Apply relief or detail changes. Switching the old horizon on or off
        also rebuilds the basin because it uses a different border. */
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Valley|Mountains")
    void RebuildMountains();

    /** Change leaf retention, colour, light response, snow and ground cover in place. */
    UFUNCTION(BlueprintCallable, Category="Valley")
    void SetSeason(EValleySeason NewSeason);

    /** Local cm, matching the rendered triangles. WaterZ equals LandZ on dry land. */
    UFUNCTION(BlueprintPure, Category="Valley")
    bool SampleSurface(FVector2D LocalXY,float& LandZ,float& WaterZ,float& Moisture,float& Shade) const;

    virtual void Rebuild() override;
    virtual void SetWind(FVector2D Direction,float Amplitude,float Rate) override;
    virtual void PostRegisterAllComponents() override;
    void EnsureBuilt();
    const Valley::World* GetBasin() const { return Basin.Get(); }

protected:
    virtual void BeginPlay() override;
    virtual bool Plant(int32 Index,FVector& Position,FVector& Normal,float& Height,float& Dry) const override;

private:
    TSharedPtr<Valley::World> Basin;
    TSharedPtr<Valley::Mountain::RockCache> CachedShape;
    TSharedPtr<Valley::Mountain::Surface> RangeGround;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Palette;

    int32 BuiltSeed=0;
    void BuildSurfaces();
    void BuildMountains(bool KeepForest=false);
    void BuildGroves();
    void BindPalette();
};
