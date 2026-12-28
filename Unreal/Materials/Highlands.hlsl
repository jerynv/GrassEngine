// Bank = signed metres to water and wetness. Cover = canopy and signed
// distance to the trail. Habitat is the same field used to place vegetation.
float2 p=GroundUV;
float z=LocalCm.z*.01;
float d=distance(Eye,Pos)*.01;
float frost=saturate(1-Year);
float autumn=saturate(1-abs(Year-2));
float winter=saturate(Year-2);
float3 n=normalize(float3(Slope,sqrt(max(.001,1-dot(Slope,Slope)))));
float4 hummock=Texture2DSample(Grain,GrainSampler,p*.0261);
float4 lobe=Texture2DSample(Grain,GrainSampler,p*.0044+p.yx*.0011);
float4 scatter=Texture2DSample(Grain,GrainSampler,p*.162);
float2 warped=p+float2(13*lobe.b,17*lobe.g);
// Most of this material is seen nearly edge-on. Keep the horizontal
// detail when a pixel covers several metres in the other direction.
float4 moor=Texture2DSampleBias(Moor,MoorSampler,warped*float2(.0081,.0094),-.84);
float4 fleck=Texture2DSampleBias(Moor,MoorSampler,float2(.024*p.x-.021*p.y,.021*p.x+.024*p.y),-1.16);
// A sloping plane of the form (y, a*x-z) collapses wherever the
// hillside has slope a. Project onto the surface's three principal planes
// instead. Only fetch the extra side samples on rock-bearing slopes.
float3 weight=n*n;
weight*=weight;
weight/=max(.0001,dot(weight,float3(1,1,1)));
float strata=-z+.107*p.x-.067*p.y;
float2 across=float2(p.y,strata),along=float2(p.x,strata);
float4 bench=Texture2DSampleBias(Scree,ScreeSampler,p*.0048,-.84);
float4 ridges=Texture2DSampleBias(Scree,ScreeSampler,p*.0132,-1.19);
float4 folds=Texture2DSampleBias(ScreeN,ScreeNSampler,p*.0132,-1.19);
float2 face=weight.xy/max(.0001,weight.x+weight.y);
float side=smoothstep(.014,.76,1-weight.z);
[branch] if (side>0)
{
    float4 ledge=Texture2DSampleBias(Scree,ScreeSampler,across*.0112,-1.02);
    float4 edge=Texture2DSampleBias(Scree,ScreeSampler,along*.0112,-1.02);
    float4 ledgeN=Texture2DSampleBias(ScreeN,ScreeNSampler,across*.0112,-1.02);
    float4 edgeN=Texture2DSampleBias(ScreeN,ScreeNSampler,along*.0112,-1.02);
    ridges=lerp(ridges,face.x*ledge+face.y*edge,side);
    folds=lerp(folds,face.x*ledgeN+face.y*edgeN,side);
}
float pasture=smoothstep(.045,.168,Habitat.r);
float hay=Habitat.r;
float native=1-pasture;
float wet=saturate(Bank.y+.62*(hummock.b-.48)+.30*(scatter.g-.47));
float textureMix=saturate(.45+(moor.g-.379)*4.3+(fleck.r-.446)*2.53+(lobe.b-.5)*.73);
float gold=saturate(.39+1.01*(.53-wet)+.74*(hummock.b-.5)+.56*(lobe.g-.51)+.6*autumn-.32*frost);
float3 sedge=lerp(float3(.013,.033,.006),float3(.088,.136,.031),textureMix);
sedge=lerp(sedge,lerp(float3(.056,.044,.012),float3(.22,.17,.061),textureMix),gold);
float3 paddock=lerp(float3(.017,.063,.008),float3(.118,.172,.031),hay*hay);
paddock=lerp(paddock,paddock*float3(1.21,.88,.96),.65*autumn);
paddock*=.53+.96*textureMix+.17*hummock.g;
sedge=lerp(sedge,paddock,pasture);
float fern=smoothstep(.14,.84,Habitat.g+.54*(scatter.b-.47)+.67*(fleck.a-.52));
sedge=lerp(sedge,lerp(float3(.063,.047,.012),float3(.194,.102,.026),textureMix),fern*.69);
// Hold meter-scale ribbons of exposed stems through the middle
// distance. A broad diagonal warp keeps the grazing parcels irregular.
float4 rush=Texture2DSampleBias(Bed,BedSampler,(float2(.78*p.x-.63*p.y,.63*p.x+.78*p.y)
        +float2(5*hummock.b,4*hummock.g))*.019,-1.31);
float tuft=clamp(1+1.95*(rush.g-.187)-1.36*(rush.b-.276),.46,1.72);
sedge*=clamp(.99+2.71*(fleck.g-.38)+1.05*(fleck.a-.535),.31,1.77)*tuft;
float rockiness=Habitat.b+.61*(.90-n.z)+1.12*(bench.a-.54)+1.12*(ridges.a-.55)+.49*(hummock.b-.52);
float scar=native*max(1-smoothstep(.43,.71,n.z),smoothstep(.33,.81,rockiness));
float3 stone=lerp(bench.rgb*bench.rgb,ridges.rgb*ridges.rgb,.73);
stone=lerp(stone,dot(stone,float3(.29,.57,.14))*float3(.91,.96,1.03),.74);
stone*=.54+.82*folds.b;
float3 col=lerp(sedge,stone,scar);
float paths=abs(Cover.y);
float pathLimit=smoothstep(.3,5,Bank.x)*smoothstep(8,31,p.x)*(1-smoothstep(810,924,p.x));
float tread=(1-smoothstep(.52,1.34,paths+.86*(scatter.g-.46)+.79*(fleck.g-.36)))*pathLimit;
float edge=Bank.x+3.3*(hummock.g-.46)+1.3*(scatter.b-.46)+.42*(fleck.b-.16);
float beach=1-smoothstep(3.17,7.08,edge+2.3*(moor.r-.456)+2.38*(fleck.a-.53));
float gravel=max(tread,beach);
float3 scree=lerp(float3(.046,.037,.025),float3(.207,.175,.134),textureMix);
float damp=1-smoothstep(-.15,1.27,edge);
col=lerp(col,scree,gravel);
float3 relief=float3(folds.g-.5,folds.r-.5,0)*lerp(.39,1.56,scar);
Rough=.82;
float nearDetail=1-smoothstep(94.,230.,d);
[branch] if (nearDetail>0)
{
    float2 uv=float2(.391*p.x+.127*p.y,.391*p.y-.127*p.x);
    float4 turf=Texture2DSampleBias(Heath,HeathSampler,uv,-.85);
    float4 blades=Texture2DSample(HeathN,HeathNSampler,uv);
    // Even the highest stones cannot affect the blend when gravel
    // is zero. Keep the two full-resolution reads on the path and shore.
    float4 pebbles=float4(0,0,0,.55);
    float4 pebblesN=float4(.5,.5,1,1);
    [branch] if(gravel>0)
    {
        pebbles=Texture2DSampleBias(Shingle,ShingleSampler,p*.116,-1.05);
        pebblesN=Texture2DSampleBias(ShingleN,ShingleNSampler,p*.116,-1.05);
    }
    float4 bed=Texture2DSampleBias(Bed,BedSampler,(p+float2(.96*hummock.b,.84*hummock.g))*.047,-.84);
    float3 grass=sedge*clamp(1.04+3.05*(turf.g-.38)+1.19*(turf.a-.34),.25,1.87)*(.43+.64*blades.b);
    // The finer deposit takes over as individual blades contract.
    float deposit=smoothstep(.26,.79,d/max(2.,GrassEnd));
    float tip=clamp(1.08+3.4*(bed.g-.187)-1.81*(bed.b-.276),.32,1.84);
    grass*=lerp(.82,tip,deposit);
    float bankTurf=(1-smoothstep(7.,39.,Bank.x))*(1-autumn*.66);
    grass=lerp(grass,grass*float3(.78,1.14,.77),bankTurf);
    float3 shingle=pebbles.rgb*pebbles.rgb*(.22+.83*pebblesN.b);
    shingle*=clamp(.97+.73*(pebbles.a-.54)+.42*(scatter.r-.46),.55,1.52);
    shingle=lerp(shingle,dot(shingle,float3(.28,.58,.14))*float3(1,.995,1.05),.73*beach);
    shingle=lerp(shingle,shingle*float3(.84,.68,.49),tread*.76);
    float rut=pathLimit*smoothstep(.18,.45,paths)*(1-smoothstep(.53,.84,paths));
    shingle*=1-.35*rut;
    float chip=(pebbles.a-.55)*.72+.26*(scatter.b-.45);
    float soil=smoothstep(.13,.86,gravel+chip*smoothstep(0,.31,gravel));
    float3 base=lerp(grass,shingle,soil);
    float2 gradient=lerp(float2(.95*blades.r-.31*blades.g-.32,.95*blades.g+.31*blades.r-.63),pebblesN.rg-.5,soil);
    // This pass covers the foreground. Blend slopes by displacement,
    // so turf settles in the hollows and the edges of a bed stay sharp.
    float3 gradient3=float3(gradient,0);
    [branch] if(scar>.035 && soil<.999)
    {
        float3 q=float3(p,strata)*.154;
        float4 slab=Texture2DSampleBias(Slate,SlateSampler,q.xy,-.74);
        float4 slabN=Texture2DSampleBias(SlateN,SlateNSampler,q.xy,-.74);
        float4 left=Texture2DSampleBias(Slate,SlateSampler,q.yz,-.74);
        float4 leftN=Texture2DSampleBias(SlateN,SlateNSampler,q.yz,-.74);
        float4 front=Texture2DSampleBias(Slate,SlateSampler,q.xz,-.74);
        float4 frontN=Texture2DSampleBias(SlateN,SlateNSampler,q.xz,-.74);
        slab=slab*weight.z+left*weight.x+front*weight.y;
        float ao=slabN.b*weight.z+leftN.b*weight.x+frontN.b*weight.y;
        float2 layerUV=float2(dot(p,float2(.081,.143)),strata*.2285+.014*scatter.g);
        float4 bedrock=Texture2DSampleBias(Strata,StrataSampler,layerUV,-.64);
        float4 bedrockN=Texture2DSampleBias(StrataN,StrataNSampler,layerUV,-.64);
        float ribs=(1-smoothstep(.38,.96,n.z))*smoothstep(.1,.4,scar);
        float seam=smoothstep(.23,.69,bedrock.a+.41*(bedrock.g-.28));
        float3 local=slab.rgb*slab.rgb*(.53+.61*ao);
        float3 beds=bedrock.g*bedrock.g*float3(1.33,1.34,1.36)*(.35+.76*bedrockN.b);
        local=lerp(local,beds*(.45+.93*seam),ribs*.61);
        local*=clamp(1.04+1.85*(ridges.r-.414)+1.37*(folds.b-.85),.37,1.92);
        local=lerp(local,dot(local,float3(.29,.57,.14))*float3(.92,.96,1.07),.74);
        float exposed=(1-soil)*smoothstep(.19,.66,scar+1.3*(slab.a-.657)+.68*(ridges.a-.55));
        exposed*=smoothstep(.035,.14,scar);
        base=lerp(base,local,exposed);
        float3 worldDelta=weight.z*float3(slabN.rg-.5,0)+weight.x*float3(0,leftN.r-.5,.5-leftN.g)
                       +weight.y*float3(frontN.r-.5,0,.5-frontN.g);
        float3 bedNormal=float3(float2(.5,.86)*(bedrockN.r-.5),.5-bedrockN.g);
        worldDelta=lerp(worldDelta,bedNormal*1.45+.54*worldDelta,ribs);
        float3 tangent=normalize(float3(n.z,0,-n.x));
        float3 grad=float3(dot(worldDelta,tangent),dot(worldDelta,cross(n,tangent)),0);
        gradient3=lerp(gradient3,grad*1.46,exposed);
    }
    col=lerp(col,base,nearDetail);
    relief=lerp(relief,1.74*gradient3,nearDetail);
    Rough=lerp(.82,lerp(blades.a,pebblesN.a,soil)*.48+.45,nearDetail);
}
float shelter=max(Cover.x,.83*Litter);
float snow=winter*smoothstep(.49,.86,n.z+.37*(fleck.a-.48)+.22*(hummock.g-.5))*smoothstep(.07,1.32,edge);
col=lerp(col,float3(.54,.609,.67)*(.76+.4*textureMix),snow);
col*=lerp(1,float3(.37,.41,.34),shelter*(1-.36*snow));
col*=lerp(1,.41,damp);
Rough=lerp(clamp(Rough,.54,.99),.19,damp);
Micro=normalize(float3(relief.xy*(1-.73*snow),1));
return col;
