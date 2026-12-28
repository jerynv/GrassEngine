// A still basin has no river velocity. Use the grass wind as a fetch
// direction, with a slower patch of rough water and crossing short waves.
float2 axis=Breeze.xy;
float2 normal=float2(-axis.y,axis.x);
float2 p=float2(dot(RiverUV,axis),dot(RiverUV,normal));
float d=distance(Eye,Pos)*.01;
float t=Seconds;
float swell=smoothstep(.04,1.8,Depth.x);
float open=smoothstep(.6,24,-Depth.y);
float4 wake=Texture2DSample(Grain,GrainSampler,(p-float2(t*2.7,0))*float2(.0013,.0041));
float gust=smoothstep(.17,.86,wake.b+.32*(wake.r-.41));
float wind=saturate(Breeze.z)*(.51+.49*open)*(.39+.89*gust);

// The first scale remains visible across the loch. At a grazing angle
// transfer subpixel ripples into roughness instead of sparkling.
float2 q=p+float2(.77*wake.b,.19*wake.b);
float4 body=Texture2DSample(Grain,GrainSampler,(q-float2(.96*t,.17*t))*float2(.047,.012));
float4 crosswind=Texture2DSample(Grain,GrainSampler,
    float2(.032*p.x+.022*p.y-.039*t,.007*p.y-.009*p.x+.0017*t));
float2 slope=float2(body.b-.5,crosswind.b-.5)*float2(.074,.049);
slope+=float2(crosswind.r-.37,body.r-.37)*.018;
float close=1-smoothstep(24,151,d);
[branch] if(close>0)
{
    float4 ripples=Texture2DSample(Grain,GrainSampler,
        (p+float2(.18*crosswind.b,.17*body.b)-float2(.55*t,-.092*t))*float2(.38,.106));
    slope+=close*(ripples.bg-.5)*float2(.102,.049);
    slope+=close*(ripples.aa-.5)*.034;
}
slope*=(.38+.62*wind)*(.71+.29*swell)*(.38+1.10*close);
float rough=.064+.059*wind+.016*(1-close)+.021*(1-swell);
return float4(normalize(float3(axis*slope.x+normal*slope.y,1)),rough);
