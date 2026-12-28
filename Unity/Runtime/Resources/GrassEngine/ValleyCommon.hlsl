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
#if defined(VALLEY_REFLECT_CLOUDS)
float4 _CloudCenter;
float4 _CloudBasis;
float4 _CloudMap;
#endif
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

// Playable ground and its extension share the same edge vertices and material.
half3 ValleySoil(half3 color, half3 n, float3 world, half kind, float bank, half cover)
{
    float2 uv = world.xz + world.y * float2(0.581, -0.704);
    half grain = Grain(uv * 5.4) * 0.47 + Grain(uv * 27.1) * 0.33 + Grain(uv * 82) * 0.2;
    color *= 0.585 + 0.81 * grain;
    if (kind < 0.5 && bank > 0.74)
    {
        if (_Climate > 2.5 && _Climate < 5.5) color *= half3(1.12, 1.01, 0.96);
        if (_Season < 0.5) color *= half3(0.97, 1.12, 0.98);
        else if (_Season > 1.5) color *= half3(1.29, 0.93, 0.93);
    }
    if (_Season > 2.5)
    {
        half snow = smoothstep(0.62, 1.02, n.y + 0.18 * (grain - 0.5));
        if (kind < 0.5) snow *= smoothstep(0.06, 0.89, bank);
        color = lerp(color, half3(0.894, 0.925, 0.955), snow);
    }
    if (cover > 0)
    {
        // Match the disappearing geometric cover with stationary, seeded
        // colour on the actual meadow footprint. Reuse soil grain and light.
        half range = distance(world, _WorldSpaceCameraPos) * _CoverRange;
        half weight = cover * smoothstep(0.44, 0.91, range);
        half3 straw = _Season > 2.5 ? half3(0.64, 0.59, 0.48) :
            _Season > 1.5 ? half3(0.516, 0.396, 0.161) :
            _Season < 0.5 ? half3(0.352, 0.483, 0.145) : half3(0.338, 0.411, 0.132);
        color = lerp(color, straw * (0.79 + 0.42 * grain), weight * (0.62 - 0.34 * grain));
    }
    return color;
}

// Light spreads through a shallow layer of warm mist above the loch.
// High ridges pierce it, so they remain legible across the water.
half3 HighlandAir(half3 color, float3 world, float height, half fog)
{
    float3 ray = world - _WorldSpaceCameraPos;
    float d = max(.01, length(ray));
    half sunward = saturate(dot(ray / d, GetMainLight().direction));
    half scatter = sunward * sunward * sunward * sunward;
    float base = height - ray.y;
    float air = .5 * (exp2(-max(0, base) * .0029) + exp2(-max(0, height) * .0029));
    float extinction = (.000092 + air * .000187) * (.77 + .67 * scatter);
    float opacity = 1 - exp2(-max(0, d - 12) * extinction - max(0, d - 4800) * .00026);
    half3 mist = lerp(half3(.321, .406, .516), half3(.865, .751, .624), scatter);
    mist = lerp(mist, half3(.692, .742, .79), .62 * step(2.5, _Season));
    return MixFog(lerp(color, mist, opacity), fog);
}

half3 Haze(half3 color, float3 world, half fog)
{
    if (_Climate > 7.5) return HighlandAir(color, world, world.y - GetObjectToWorldMatrix()._m13, fog);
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
