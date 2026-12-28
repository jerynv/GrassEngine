#include "GrassCloudBake.h"
#include "GlobalShader.h"
#include "Interfaces/IPluginManager.h"
#include "Modules/ModuleManager.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderResource.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"
#include "ShaderCore.h"

class FGrassCloudShadersModule final : public IModuleInterface
{
    virtual void StartupModule() override
    {
        const auto Plugin=IPluginManager::Get().FindPlugin(TEXT("GrassEngine"));
        AddShaderSourceDirectoryMapping(TEXT("/Plugin/GrassClouds"), Plugin->GetBaseDir()/TEXT("Shaders"));
    }
};
IMPLEMENT_MODULE(FGrassCloudShadersModule, GrassCloudShaders)

namespace GrassCloudShaders
{
class FCloudErodeCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FCloudErodeCS);
    SHADER_USE_PARAMETER_STRUCT(FCloudErodeCS, FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Shape)
        SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Cells)
        SHADER_PARAMETER_SAMPLER(SamplerState, WrapSampler)
        SHADER_PARAMETER_SAMPLER(SamplerState, ClampSampler)
        SHADER_PARAMETER(FVector3f, Span)
        SHADER_PARAMETER(FVector3f, NoiseOrigin)
        SHADER_PARAMETER(FVector3f, InvSize)
        SHADER_PARAMETER(float, Centre)
        SHADER_PARAMETER(float, Erosion)
        SHADER_PARAMETER(uint32, Kind)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float2>, FieldOut)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};

class FCloudLightCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FCloudLightCS);
    SHADER_USE_PARAMETER_STRUCT(FCloudLightCS, FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Field)
        SHADER_PARAMETER_SAMPLER(SamplerState, ClampSampler)
        SHADER_PARAMETER(FVector3f, Span)
        SHADER_PARAMETER(FVector3f, InvSize)
        SHADER_PARAMETER(FVector3f, Sun)
        SHADER_PARAMETER(float, Extinction)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, VisibilityOut)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};

class FCloudBounceCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FCloudBounceCS);
    SHADER_USE_PARAMETER_STRUCT(FCloudBounceCS, FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Visibility)
        SHADER_PARAMETER_SAMPLER(SamplerState, ClampSampler)
        SHADER_PARAMETER(FVector3f, InvSize)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, LightOut)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};

IMPLEMENT_GLOBAL_SHADER(FCloudErodeCS,  "/Plugin/GrassClouds/Private/CloudField.usf","ErodeCS",SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FCloudLightCS,  "/Plugin/GrassClouds/Private/CloudField.usf","LightCS",SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FCloudBounceCS, "/Plugin/GrassClouds/Private/CloudField.usf","BounceCS",SF_Compute);

static FVector3f Reciprocal(FIntVector Size)
{
    return {1.f/Size.X,1.f/Size.Y,1.f/Size.Z};
}

static FIntVector Groups(FIntVector Size)
{
    return FComputeShaderUtils::GetGroupCount(Size, FIntVector(8,4,4));
}

static FTextureRHIRef Upload(FRHICommandListImmediate& Cmd,const FGrassCloudBake& Bake)
{
    const auto& N=Bake.FormSize;
    const auto Source=FRHITextureCreateDesc::Create3D(TEXT("Grass.CloudForm"))
        .SetExtent(N.X,N.Y).SetDepth(N.Z).SetFormat(PF_G8).SetFlags(TexCreate_ShaderResource)
        .SetInitialState(ERHIAccess::CopyDest);
    auto Texture=Cmd.CreateTexture(Source);
    Cmd.UpdateTexture3D(Texture,0,FUpdateTextureRegion3D(0,0,0,0,0,0,N.X,N.Y,N.Z),N.X,N.X*N.Y,Bake.Scaffold.data());
    Cmd.Transition(FRHITransitionInfo(Texture,ERHIAccess::CopyDest,ERHIAccess::SRVMask));
    return Texture;
}

static void Run(FRHICommandListImmediate& Cmd,const FGrassCloudBake& Bake,FTexture* Cells,FTexture* Field,FTexture* Light)
{
    const auto Clamp=TStaticSamplerState<SF_Trilinear,AM_Clamp,AM_Clamp,AM_Clamp>::GetRHI();
    auto* Shaders=GetGlobalShaderMap(GMaxRHIFeatureLevel);
    FRDGBuilder Graph(Cmd);
    const auto Density=Graph.RegisterExternalTexture(CreateRenderTarget(Field->GetTextureRHI(),TEXT("Grass.CloudDensity")));
    const auto Lighting=Graph.RegisterExternalTexture(CreateRenderTarget(Light->GetTextureRHI(),TEXT("Grass.CloudLight")));
    if(!Bake.Scaffold.empty())
    {
        auto* P=Graph.AllocParameters<FCloudErodeCS::FParameters>();
        P->Shape=Graph.RegisterExternalTexture(CreateRenderTarget(Upload(Cmd,Bake),TEXT("Grass.CloudForm")));
        P->Cells=Graph.RegisterExternalTexture(CreateRenderTarget(Cells->GetTextureRHI(),TEXT("Grass.CloudCells")));
        P->WrapSampler=TStaticSamplerState<SF_Trilinear,AM_Wrap,AM_Wrap,AM_Wrap>::GetRHI();
        P->ClampSampler=Clamp;
        P->Span=Bake.Span;
        P->NoiseOrigin=Bake.Offset;
        P->Centre=Bake.Centre;
        P->Kind=Bake.Kind;
        P->Erosion=Bake.Erosion;
        const auto Size=Density->Desc.GetSize();
        P->InvSize=Reciprocal(Size);
        P->FieldOut=Graph.CreateUAV(Density);
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Grass.CloudErosion"),TShaderMapRef<FCloudErodeCS>(Shaders),P,Groups(Size));
    }

    // Keep the unfiltered visibility atlas alive only between these two passes.
    const auto LightSize=Lighting->Desc.GetSize();
    const auto Scratch=Graph.CreateTexture(FRDGTextureDesc::Create3D(LightSize, PF_R8G8B8A8,
        FClearValueBinding::None,TexCreate_ShaderResource | TexCreate_UAV),TEXT("Grass.CloudVisibility"));
    {
        auto* P=Graph.AllocParameters<FCloudLightCS::FParameters>();
        P->ClampSampler=Clamp;
        P->Field=Density;
        P->VisibilityOut=Graph.CreateUAV(Scratch);
        P->Sun=Bake.Sun;
        P->Span=Bake.Span;
        P->Extinction=Bake.Extinction;
        P->InvSize=Reciprocal(LightSize);
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Grass.CloudVisibility"),TShaderMapRef<FCloudLightCS>(Shaders),P,Groups(LightSize));
    }
    {
        auto* P=Graph.AllocParameters<FCloudBounceCS::FParameters>();
        P->ClampSampler=Clamp;
        P->Visibility=Scratch;
        P->LightOut=Graph.CreateUAV(Lighting);
        P->InvSize=Reciprocal(LightSize);
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Grass.CloudBounce"),TShaderMapRef<FCloudBounceCS>(Shaders),P,Groups(LightSize));
    }
    Graph.SetTextureAccessFinal(Density,ERHIAccess::SRVMask);
    Graph.SetTextureAccessFinal(Lighting,ERHIAccess::SRVMask);
    Graph.Execute();
}
}

void FGrassCloudBake::Enqueue(FTexture* Cells,FTexture* Field,FTexture* Light) &&
{
    ENQUEUE_RENDER_COMMAND(BuildGrassCloud)(
        [Bake=MoveTemp(*this),Cells,Field,Light](FRHICommandListImmediate& Cmd)
        {
            GrassCloudShaders::Run(Cmd,Bake,Cells,Field,Light);
        });
}
