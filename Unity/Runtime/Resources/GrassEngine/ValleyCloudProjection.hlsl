// The river and the sky sample the same completed keyframes.
#ifndef GRASS_VALLEY_CLOUD_PROJECTION_INCLUDED
#define GRASS_VALLEY_CLOUD_PROJECTION_INCLUDED

Texture2D<float4> _CloudA, _CloudB;
SamplerState sampler_CloudA;

float3 CloudLocal(float3 world)
{
    return float3(dot(world.xz, _CloudBasis.xy), world.y, dot(world.xz, _CloudBasis.zw));
}

float4 ReadCloud(float3 eye, float3 rd)
{
    // Project from the camera onto the formation's reference plane.
    // A blanket is horizontal. A distant tower is nearly vertical.
    float invDepth = _CloudMap.z > 3 ? max(0, rd.y) / max(.1, 1 - eye.y) :
        max(0, rd.z) / max(.1, -eye.z);
    rd = normalize(rd + (eye + float3(0, _CloudMap.x, _CloudMap.y)) * invDepth);
    if (rd.y <= 0) return 0;
    float azimuth = atan2(rd.x, rd.z + 1e-7);
    float magnitude = abs(azimuth), split = _CloudMap.z * .78;
    float coord = magnitude <= split ? magnitude / _CloudMap.z :
        .78 + .22 * (magnitude - split) / (3.141592654 - split);
    float u = .5 + .5 * sign(azimuth) * coord;
    float2 uv = float2(u, asin(saturate(rd.y)) * .63661977);
    float4 a = _CloudA.SampleLevel(sampler_CloudA, uv, 0);
    float4 b = _CloudB.SampleLevel(sampler_CloudA, uv, 0);
    return lerp(a, b, _CloudMap.w);
}
#endif
