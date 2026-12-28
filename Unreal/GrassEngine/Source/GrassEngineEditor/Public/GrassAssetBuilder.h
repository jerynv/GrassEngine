#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GrassAssetBuilder.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UTexture2D;
class UVolumeTexture;

/** Tools for regenerating the plugin's source assets. No editor dependency in a game. */
UCLASS()
class GRASSENGINEEDITOR_API UGrassAssetBuilder : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UStaticMesh* BakePatch(UMaterialInterface* Material, bool Flowering);

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UStaticMesh* BakeGround(UMaterialInterface* Material);

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UTexture2D* BakeAtlas();

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UTexture2D* BakeMinerals();

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UTexture2D* BakeGrassTile();

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UTexture2D* BakeCragTile();

    /** Import the source material pair as one tile. Detail packs normal XY, AO and roughness. */
    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UTexture2D* BakeFellTile(const FString& Name, const FString& Colour, const FString& Mask, bool Detail);

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UStaticMesh* BakeFellRock(int32 Slot, UMaterialInterface* Surface);

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UStaticMesh* BakeTussock(UMaterialInterface* Surface);

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UTexture2D* BakePineTile();

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UVolumeTexture* BakeCloudCells();

    UFUNCTION(BlueprintCallable, Category="Grass|Authoring")
    static UStaticMesh* BakeSpecimen(int32 Slot, UMaterialInterface* Bark, UMaterialInterface* Leaves, UMaterialInterface* Granite, UMaterialInterface* Herb);

    UFUNCTION(BlueprintPure, Category="Grass|Authoring")
    static int32 Triangles(UStaticMesh* Mesh, int32 Level);

    /** Check a loaded field for all transition streams and renderer settings. */
    UFUNCTION(BlueprintPure, Category="Grass|Authoring")
    static bool HasGrassTransitions(UHierarchicalInstancedStaticMeshComponent* Component);

    UFUNCTION(BlueprintPure, Category="Grass|Authoring")
    static float HeightAt(float X, float Y);
};
