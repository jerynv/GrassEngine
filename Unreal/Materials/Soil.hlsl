// Vertex moisture follows the patch generator. Fine mottling is restricted to
// ground visible between nearby leaves. Attenuate the grain beyond a pixel.
float dry = saturate(0.68*(1.0-Patch.x)+0.44*Patch.y-0.085);
float3 earth = lerp(float3(0.014,0.026,0.009),float3(0.048,0.031,0.014),dry);
float3 grass = lerp(float3(0.062,0.122,0.032),float3(0.201,0.182,0.055),dry);
float d = distance(Eye,Pos);
float2 p = Pos.xy * 0.31;
float grainWeight = 1.0 - smoothstep(0.25,0.75,max(fwidth(p.x),fwidth(p.y)));
float2 cell = floor(p);
float2 f = frac(p);
f = f*f*(3.0-2.0*f);
float4 corners = dot(cell,float2(1.0,59.0)) + float4(0,1,59,60);
float4 n = frac(sin(corners) * 43758.5453);
float grain = lerp(lerp(n.x,n.y,f.x),lerp(n.z,n.w,f.x),f.y);
earth *= 1.0+grainWeight*(grain-0.5)*1.3;
float3 base = lerp(earth,grass,smoothstep(430.0,3250.0,d));
float3 distant = lerp(float3(0.052,0.112,0.058),float3(0.134,0.145,0.063),Patch.x);
return lerp(base,distant,saturate(Mountain.x));
