#pragma once

#include "CoreMinimal.h"
#include <vector>

class FTexture;

// CPU and shader data use Cloud Lab's right, up, forward axes in kilometres.
struct FGrassCloudBake
{
    FVector3f Span;
    FVector3f Offset;
    FVector3f Sun;
    float Centre;
    float Erosion;
    float Extinction;
    uint32 Kind;
    FIntVector FormSize;
    std::vector<uint8> Scaffold; // Empty when only the sun or extinction changed.
    GRASSCLOUDSHADERS_API void Enqueue(FTexture* Cells, FTexture* Field, FTexture* Light) &&;
};
