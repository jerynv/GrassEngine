// Granite and slate share joints with the terrain. The projection lives in
// world metres, so scaled blocks, large crags and individual wall stones have
// the same grain size. Use all three planes only on the exposed stone meshes.
float3 n=normalize(Outer);
float3 p=WorldCm*.01;
float3 w=n*n;
w*=w;
w/=max(.0001,w.x+w.y+w.z);
float4 moss=Texture2DSample(Grain,GrainSampler,p.xy*.21+p.z*float2(.17,-.09));
float3 q=p*.192;
q.z+=dot(p.xy,float2(-.103,.064))+.014*moss.b;
float4 cx=Texture2DSampleBias(Slate,SlateSampler,float2(q.y,-q.z),-.91);
float4 cy=Texture2DSampleBias(Slate,SlateSampler,float2(q.x,-q.z),-.91);
float4 cz=Texture2DSampleBias(Slate,SlateSampler,q.xy+.32,-.91);
float4 mx=Texture2DSampleBias(SlateN,SlateNSampler,float2(q.y,-q.z),-.91);
float4 my=Texture2DSampleBias(SlateN,SlateNSampler,float2(q.x,-q.z),-.91);
float4 mz=Texture2DSampleBias(SlateN,SlateNSampler,q.xy+.32,-.91);
float4 col=w.x*cx+w.y*cy+w.z*cz;
float4 data=w.x*mx+w.y*my+w.z*mz;
float3 relief=w.x*float3(0,mx.r-.5,.5-mx.g)+w.y*float3(my.r-.5,0,.5-my.g)+w.z*float3(mz.rg-.5,0);
float cavity=smoothstep(.095,.98,Face.y)*.69+.31;
cavity*=lerp(.54,1.,smoothstep(.12,.65,Footing));
float3 slate=col.rgb*col.rgb;
float luma=dot(slate,float3(.29,.57,.14));
slate=lerp(luma*float3(.98,1.,1.042),slate,.35);
float vein=smoothstep(.38,.82,col.a+moss.g*.37-.17);
// The mass is cut across its bedding. Project one continuous stratum
// through neighbouring blocks. Keep slate on horizontal fracture caps.
float2 layerUV=float2(dot(p.xy,float2(.081,.143)),q.z*1.19+.014*moss.g);
float4 bed=Texture2DSampleBias(Strata,StrataSampler,layerUV,-.68);
float4 bedN=Texture2DSampleBias(StrataN,StrataNSampler,layerUV,-.68);
float exposed=1-smoothstep(.38,.96,abs(n.z));
float seam=smoothstep(.23,.69,bed.a+.41*(bed.g-.28));
float split=lerp(.58,seam,exposed);
float3 beds=bed.g*bed.g*float3(1.33,1.34,1.36)*(.35+.76*bedN.b);
slate=lerp(slate,beds,exposed*.55);
slate*=(.77+Face.x*.62)*(.72+.65*vein)*(.45+.89*data.b)*(.45+.93*split);
// Fresh mineral edges stay pale. A darker iron stain follows the
// recessed seams, independent of the direction of the light.
float flake=smoothstep(.54,.84,col.a+.28*(data.b-.57)+.19*(moss.g-.45));
float iron=exposed*smoothstep(.32,.73,moss.r+.32*Face.x)*(1-seam);
slate*=lerp(.84,1.48,flake)*lerp(1,float3(1.13,.88,.69),iron);
float3 bedNormal=float3(float2(.5,.86)*(bedN.r-.5),.5-bedN.g);
relief=lerp(relief,bedNormal*1.45+.54*relief,exposed);
float lichen=smoothstep(.63,.83,.42*Top.x+.32*moss.b+.28*moss.g+.19*col.a+.12*saturate(n.z));
float turf=smoothstep(.67,.93,n.z+.38*moss.a+.28*col.a-.4)*smoothstep(.19,.52,Top.x+.16*(moss.b-.5));
float3 rock=lerp(slate,float3(.203,.217,.172),lichen*.51);
rock=lerp(rock,lerp(float3(.062,.085,.018),float3(.181,.153,.061),moss.g),turf*smoothstep(.23,.9,moss.b+col.a-.41)*.68);
// Use the same seasonal snowline as the surrounding mountain. Bare
// windward ribs alternate with pockets of snow in the lee of each joint.
float altitude=Above.z*.01*InvHeightScale;
float cover=SnowLine*(.84-.22*saturate(1-Year)-.78*saturate(Year-2));
float drift=altitude-cover+113*(moss.g-.48)+121*dot(n.xy,float2(.44,.89));
float winter=saturate(Year-2);
float dust=max(winter,smoothstep(-143,115,drift));
float rim=dot(relief,float3(.4,.23,1.))+.36*(data.b-.66);
float snow=dust*smoothstep(.39-.12*winter,.84,n.z+.51*(moss.b-.45)+.4*(col.a-.45)+.68*rim);
Micro=normalize(n+2.4*relief*(1-.68*snow));
Rough=clamp(.72*data.a+.26+.09*lichen,.52,.98);
float3 ice=lerp(float3(.388,.504,.61),float3(.794,.865,.924),saturate(n.z+.41*(moss.b-.69)));
return lerp(rock,ice,snow)*cavity;
