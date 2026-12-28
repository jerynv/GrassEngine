// The UV frame follows the supporting limb. Birch lenticels run across the trunk.
// Older oak and fir bark has deep furrows parallel to its axis.
float birch=1-saturate(abs(Family.x-1));
float dead=step(2.5,Life.z);
float2 uv=BarkUV+Life.x*float2(.12,.45);
float4 wide=Texture2DSample(Grain,GrainSampler,uv*float2(.61,.103));
float4 fine=Texture2DSample(Grain,GrainSampler,uv*float2(1.47,.167)+wide.b*.047);
float4 white=Texture2DSample(Grain,GrainSampler,uv*float2(.119,1.07));
// The longitudinal ridges are several cm apart and bend with the grain.
float4 ridge=Texture2DSample(Grain,GrainSampler,uv*float2(.284,.043)+.019*wide.b);
float cleft=smoothstep(.09,.35,ridge.r+.147*fine.b-.09*white.a);
float fissure=1-smoothstep(.08,.31,ridge.r+.17*wide.r-.074*fine.a);
float grainAge=lerp(.47,1,smoothstep(.24,1.65,Life.z));
float3 wood=lerp(float3(.041,.022,.013),float3(.167,.116,.067),wide.b);
wood*=.54+.24*fine.a+.22*fine.g+.21*wide.r;
wood*=lerp(.57,1.12,cleft);
float lenticel=smoothstep(.62,.84,white.b+.12*white.a);
float3 birchwood=lerp(float3(.52,.50,.4),float3(.045,.028,.016),lenticel);
birchwood*=.71+.42*white.g+.23*fine.a;
wood=lerp(wood,birchwood,birch*smoothstep(.2,.87,Leaf.y+.46*wide.b));
wood=lerp(wood,float3(.18,.137,.086)*(.56+fine.b),dead*.52);
// Warped annual rings on broken wood. Suppress frequencies too fine to sample.
float radius=length(BarkUV*float2(.89,1.07));
float ring=radius*463+5.6*fine.b+3.4*wide.r;
float grain=.87+.10*sin(ring)*saturate(1-fwidth(radius)*125)+.29*white.g;
float cut=dead*smoothstep(.763,.843,Leaf.x);
wood=lerp(wood,float3(.39,.245,.132)*grain,cut);
float lichen=smoothstep(.55,.78,.7*wide.b+.35*white.a+.14*Life.x);
float damp=smoothstep(.19,.79,Life.w);
wood=lerp(wood,float3(.118,.142,.079),lichen*(.47-.37*birch+.27*damp));
float moss=step(3.5,Life.z)*smoothstep(-.31,.49,UpZ)*(.37+.63*damp)
          *smoothstep(.37,.72,.62*wide.b+.28*fine.g+.33*white.a);
wood=lerp(wood,float3(.075,.118,.028)*(.4+fine.r),moss);
float charred=saturate(-Life.y)*smoothstep(.31,.94,.71*wide.b+.48*fine.g+.5*saturate(-Life.y));
wood=lerp(wood,float3(.018,.014,.012)*(.57+.6*fine.r+.9*white.a),charred*(1-cut*.59));
float patina=saturate((.35+.65*grainAge)*(1-.81*birch)*(1-cut));
wood*=lerp(1,(.46+.76*ridge.g+.43*wide.g)*(1-.84*fissure)*(.64+.53*cleft),patina);
wood=lerp(wood,wood*float3(1.16,.94,.79),.73*step(5.5,Family.x)*step(Family.x,6.5));
float3 c=wood*(.59+.9*Leaf.x)*(.53+.7*Leaf.y);
float snow=saturate(Year-2)*smoothstep(.44,.81,UpZ+.16*white.b);
float relief=(.39*cleft+.27*ridge.g+.19*fine.a+.15*wide.g-.57*fissure)*(.28+.72*patina);
relief=lerp(relief,.1*grain,cut);
return float4(lerp(c,float3(.62,.68,.76),snow),relief);
