// Standalone fixture only. Unity uses Terrain and the host scene's sky.
#include <metal_stdlib>
using namespace metal;
struct Background {
    float4x4 vp;
    float4 eye;
    float4 forward;
    float4 up;
    float4 right;
    float4 sun;
};
struct Vertex {
    float4 position [[position]];
    float3 local;
};
vertex Vertex SkyVertex(uint id [[vertex_id]], constant Background& b [[buffer(0)]]) {
    float2 xy = float2(id == 1 ? 3 : -1, id == 2 ? 3 : -1);
    return {float4(xy, 1, 1), b.forward.xyz + xy.x * b.right.xyz + xy.y * b.up.xyz};
}
float hash(float2 p) {
    float3 q = fract(float3(p.xyx) * float3(.1031,.1030,.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float noise(float2 p) {
    float2 cell = floor(p), f = fract(p);
    f = f * f * (3 - 2 * f);
    return mix(mix(hash(cell), hash(cell + float2(1,0)), f.x),
        mix(hash(cell + float2(0,1)), hash(cell + 1), f.x), f.y);
}
fragment float4 SkyFragment(Vertex v [[stage_in]], constant Background& b [[buffer(0)]]) {
    float3 d = normalize(v.local);
    float side = pow(saturate(dot(d, b.sun.xyz)), 4.0);
    float3 haze = mix(float3(.66,.77,.82), float3(.99,.88,.65), side);
    float3 sky = mix(haze,float3(.15,.38,.65),smoothstep(-.04,.47,d.y));
    float2 p = d.xz/max(d.y, .03) * float2(.93,1.7);
    float mist = .55*noise(p)+.28*noise(p*2.2)+.12*noise(p*5.4)+.05*noise(p*11);
    float alpha = smoothstep(.51,.86,mist)*smoothstep(.02,.22,d.y);
    return float4(mix(sky,float3(.94,.94,.9),alpha * .55),1);
}
vertex Vertex SoilVertex(uint id [[vertex_id]], constant Background& b [[buffer(0)]],
                          const device float* heights [[buffer(1)]]) {
    float3 p = float3(float(id%257)*.25-32, heights[id]*6-2, float(id/257)*.25-32);
    return {b.vp*float4(p,1),p};
}
fragment float4 SoilFragment(Vertex v [[stage_in]], constant Background& b [[buffer(0)]]) {
    float3 n = normalize(cross(dfdx(v.local),dfdy(v.local)));
    if (n.y < 0) n = -n;
    float3 soil = mix(float3(.014,.022,.004),float3(.055,.05,.012),noise(v.local.xz*1.75));
    return float4(soil * (.36+.7*saturate(dot(n,b.sun.xyz))),1);
}
