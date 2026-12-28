#ifndef GRASS_ENGINE_VALLEY_COMMON
#define GRASS_ENGINE_VALLEY_COMMON
#include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"
#include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Lighting.hlsl"

TEXTURE2D(_Grain);
SAMPLER(sampler_Grain);
CBUFFER_START(UnityPerMaterial)
float _Season;
float _Gust;
float _Climate;
float _CoverRange;
CBUFFER_END

struct ValleyInput
{
    float3 positionOS : POSITION;
    float3 normalOS : NORMAL;
    float4 pigment : COLOR;
    float3 data : TEXCOORD0;
};

half Grain(float2 p)
{
    return SAMPLE_TEXTURE2D(_Grain, sampler_Grain, (p + 0.5) / 256).r;
}

half3 Haze(half3 color, float3 world, half fog)
{
    float d = distance(world, _WorldSpaceCameraPos);
    half mist = _Climate < 0.5 ? 0.00336 : _Climate < 1.5 ? 0.00264 :
        _Climate < 2.5 ? 0.00475 : abs(_Climate - 6) < 0.5 ? 0.0081 : 0.00247;
    half amount = 1 - exp2(-max(0, d - 38) * mist);
    half3 air = lerp(half3(0.51, 0.654, 0.765), half3(0.664, 0.74, 0.798), step(2.5, _Season));
    return MixFog(lerp(color, air, amount), fog);
}

half3 SkyLight(float3 direction, float3 sun)
{
    half height = saturate(direction.y);
    half winter = step(2.5, _Season);
    half3 horizon = lerp(half3(0.77, 0.839, 0.857), half3(0.74, 0.802, 0.84), winter);
    half3 zenith = lerp(half3(0.092, 0.291, 0.546), half3(0.182, 0.318, 0.483), winter);
    if (abs(_Climate - 2) < 0.5) zenith = lerp(zenith, horizon, 0.42);
    if (_Climate > 2.5 && _Climate < 5.5) horizon *= half3(1.08, 0.97, 0.81);
    if (abs(_Climate - 6) < 0.5) zenith = lerp(zenith, horizon, 0.69);
    half3 color = lerp(horizon, zenith, sqrt(saturate(height * 1.33)));
    half halo = saturate(dot(direction, sun));
    return color + half3(1, 0.84, 0.61) * (0.26 * pow(halo, 10) + 0.9 * pow(halo, 260));
}
#endif
