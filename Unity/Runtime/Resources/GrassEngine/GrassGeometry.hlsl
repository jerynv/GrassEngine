#ifndef GRASS_ENGINE_GEOMETRY_INCLUDED
#define GRASS_ENGINE_GEOMETRY_INCLUDED

#include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"
#include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Lighting.hlsl"
#define UNITY_INDIRECT_DRAW_ARGS IndirectDrawIndexedArgs
#include "UnityIndirect.cginc"

CBUFFER_START(UnityPerMaterial)
    float4 _RootColor;
    float4 _TipColor;
    float4 _DryColor;
    float _Transmission;
CBUFFER_END

struct Tuft
{
    float4 rootHeight;
    float4 yawSlopeTone;
};
StructuredBuffer<Tuft> _Roots;
StructuredBuffer<uint> _Visible;
StructuredBuffer<float4> _Motion;
StructuredBuffer<float4> _PreviousMotion;
StructuredBuffer<uint> _Blend;
StructuredBuffer<uint> _PreviousBlend;
float _PreviousTag;
float4 _Profile; // root spacing, compensated half width, base soil weight, 1-based mesh or 0 for legacy

struct Blade
{
    float3 center : POSITION;
    float2 edgeT : TEXCOORD0;
    float4 axisWidthPigment : TEXCOORD1;
    float2 offset : TEXCOORD2;
    float4 parentCenter : TEXCOORD3;
    float4 parentEdge : TEXCOORD4;
    uint instanceID : SV_InstanceID;
};

struct Surface
{
    float3 position;
    float3 bladeNormal;
    float3 soilNormal;
    float height;
    float fertility;
    uint id;
    float3 motion;
    float3 base;
    float2 yaw;
    float tipCorrection;
    float shadowCoverage;
};

float2 RotateTuft(float2 pointXZ, float2 yaw)
{
    return float2(pointXZ.x * yaw.x - pointXZ.y * yaw.y,
                  pointXZ.x * yaw.y + pointXZ.y * yaw.x);
}

float3 ShapedPosition(Blade blade, float2 yaw, float height, float3 motion, uint packed, out float morph)
{
    float detail = (packed & 1023u) * (1.0 / 511);
    bool shadow = _Profile.w == 4;
    morph = (_Profile.w == 1 || _Profile.w == 2) ? saturate(detail + 1 - _Profile.w) : 0;
    float cover = (shadow ? packed >> 21 : ((packed >> 10) & 2047u)) * (1.0 / 2047);
    bool vanishes = blade.parentCenter.w < 0;
    float retained = vanishes ? 1 - morph : 1;
    float scale = sqrt(cover) * retained;
    float t = blade.edgeT.y;
    float3 center = blade.center;
    float2 rib = blade.axisWidthPigment.xy * (blade.edgeT.x * blade.axisWidthPigment.z);
    float2 bend = float2(t * t, t * center.y);
    [branch] if (morph > 0 && !vanishes)
    {
        // Lerp the two displaced edges, not just the centre line. At the handoff even a
        // strongly bent, twisted blade lies exactly on its next mesh's projected edges.
        float widening = _Profile.w == 1 ? 1.36 : (2.45 / 1.36);
        center = lerp(center, blade.parentCenter.xyz, morph);
        rib = lerp(rib, blade.parentEdge.xy * widening, morph);
        bend = lerp(bend, blade.parentEdge.zw, morph);
    }
    float2 lateral = RotateTuft(center.xz * (height * scale) + rib * (_Profile.y * cover * retained), yaw);
    lateral += motion.xy * (bend.x * height * scale);
    return float3(lateral.x, (center.y - bend.y * motion.z) * height * scale, lateral.y);
}

Surface BuildBlade(Blade b)
{
    InitIndirectDrawArgs(0);
    Surface s;
    s.id = _Visible[GetIndirectInstanceID(b.instanceID)];
    Tuft tuft = _Roots[s.id];
    s.height = tuft.rootHeight.w;
    s.fertility = tuft.yawSlopeTone.w;
    s.motion = _Motion[s.id].xyz;
    float2 yaw = tuft.yawSlopeTone.xy;
    s.yaw = yaw;
    uint code = (uint)tuft.yawSlopeTone.z;
    float2 slope = (float2(code & 2047u, code >> 11) - 1023) / 341;
    float2 axis = RotateTuft(b.axisWidthPigment.xy, yaw);
    float2 offset = RotateTuft(b.offset, yaw) * _Profile.x;
    float2 curve = RotateTuft(b.center.xz, yaw);
    float3 foot = float3(offset.x, dot(slope, offset) - min(0.012, 0.08 * s.height), offset.y);
    s.base = tuft.rootHeight.xyz + foot;
    float morph;
    uint packed = _Blend[_Profile.w == 0 ? 0 : s.id];
    s.position = s.base + ShapedPosition(b, yaw, s.height, s.motion, packed, morph);
    s.tipCorrection = max(0, b.parentCenter.w) * morph;
    s.shadowCoverage = (packed >> 21) * (1.0 / 2047);

    // Keep the upright component of the stem on hills. Broad blades have a subtle centre fold.
    float t = b.edgeT.y;
    float2 tangent = 2 * (curve / max(0.18, t) + t * s.motion.xy);
    float3 longitudinal = float3(tangent.x, max(0.15, 1 - 1.3 * s.motion.z * t), tangent.y);
    float3 side = float3(axis.x, 0, axis.y);
    float soil = _Profile.w == 2 ? lerp(_Profile.z, 0.68, morph) : _Profile.z;
    s.bladeNormal = normalize(cross(longitudinal, side) + side * (0.19 * b.edgeT.x)) * (1 - soil);
    s.soilNormal = normalize(float3(-slope.x, 1, -slope.y)) * soil;
    return s;
}

float3 FoliageNormal(float3 bladeNormal, float3 soilNormal, bool front)
{
    float3 facing = front ? bladeNormal : -bladeNormal;
    return SafeNormalize(facing + soilNormal);
}

#endif
