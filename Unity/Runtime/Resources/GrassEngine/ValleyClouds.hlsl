// Volumetric sky adapted from Cloud Lab. See Third Party Notices.md.
#ifndef GRASS_VALLEY_CLOUDS_INCLUDED
#define GRASS_VALLEY_CLOUDS_INCLUDED

cbuffer UnityPerMaterial
{
    float4 _CloudSpan;    // Bounds in kilometres, original vertical centre
    float4 _CloudOffset;  // 3D noise offset, Cloud Lab kind (0..7)
    float4 _CloudSun;     // Local light direction, extinction per km
    float4 _CloudFlow;    // Shear, lift, swirl, erosion
    float4 _CloudCenter;  // World position in metres of local origin, seconds
    float4 _CloudBasis;   // Right XZ, forward XZ
    float4 _CloudColor;   // Linear sunlight, sample interval in km
    float4 _CloudAir;     // Season, climate, exposure, scattering
    float4 _CloudMap;     // Base altitude, stand-off in km, azimuth scale, keyframe blend
};

Texture3D<float4> _CloudCells;
Texture3D<float4> _CloudField;
Texture3D<float4> _CloudLight;
SamplerState sampler_CloudCells, sampler_CloudField, sampler_CloudLight;

int Kind() { return (int)_CloudOffset.w; }
bool Blanket() { return Kind() == 5 || Kind() == 7; }
float3 CloudEye() { return float3(0, -_CloudMap.x, -_CloudMap.y); }
float3 CloudOrigin() { return float3(0, _CloudSpan.w, 0); }
float3 CloudUV(float3 p) { return (p - CloudOrigin()) / _CloudSpan.xyz + .5; }
float4 CloudNoise(float3 p) { return _CloudCells.SampleLevel(sampler_CloudCells, p + _CloudOffset.xyz, 0); }
float Cell(float4 a) { return dot(a.gba, float3(.64, .265, .095)) - .485; }
float CloudDensity(float d) { return smoothstep(-.018, .181, d); }
float4 FieldAt(float3 uv, float level) { return _CloudField.SampleLevel(sampler_CloudField, uv, level); }
float4 LightAt(float3 uv, float level) { return _CloudLight.SampleLevel(sampler_CloudLight, uv, level); }
float CloudWall(float3 uv)
{
    float3 edge = abs(uv - .5);
    return Blanket() ? edge.y : max(max(edge.x, edge.z), edge.y);
}
#endif
