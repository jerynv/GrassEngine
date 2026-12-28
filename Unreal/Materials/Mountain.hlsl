// Local metres from the interpolated object position. Feeding kilometres
// through half-precision UVs makes small rock strata wobble between triangles.
float3 p = LocalCm * .01;
float3 n = float3(Slope, sqrt(saturate(1-dot(Slope,Slope))));
float z = p.z;
float4 mineral = Texture2DSample(Grain, GrainSampler, (p.xy + z*float2(.36,-.23)) * .00071);
float3 w = n*n;
w *= w;
w /= dot(w, float3(1,1,1)) + .00001;

// Follow gravity down both principal cliff faces. The third projection
// carries rubble and snow across the shoulders without edge stretching.
float4 east = Texture2DSample(Crag,CragSampler,float2(p.y+.18*p.x,-z+.13*p.x)*.00083);
float4 north = Texture2DSample(Crag,CragSampler,float2(p.x-.23*p.y,-z+.17*p.y)*.00089);
float4 top = Texture2DSample(Crag,CragSampler,float2(p.x+.41*p.y,p.y-.41*p.x)*.00107);
float4 stone = east*w.x+north*w.y+top*w.z;
float strata = z+.13*p.x-.19*p.y+57*mineral.b;
float4 shelf = Texture2DSample(Crag,CragSampler,float2(.59*p.x+.81*p.y,-strata)*.00287);
float flow = stone.b+.39*(shelf.b-.21);
float joint = .6*stone.a+.4*shelf.a;
float3 relief = w.x*float3(0,east.r-.5,.5-east.g)
              + w.y*float3(north.r-.5,0,.5-north.g)
              + w.z*float3(top.r-.5,top.g-.5,0);
relief += .34*float3(shelf.r-.5,.51*shelf.r-.255,.5-shelf.g);
float3 face = normalize(n+1.42*relief);
float hollow = Relief.x, exposed = Relief.y;
float frost = saturate(1-Year), winter = saturate(Year-2);

// The azimuth of the sun selects two adjacent horizon samples. Weight by
// projected area in the local octant, without an atan or a depth texture.
float2 ray = abs(Sun.xy);
float2 quadrant = step(0,Sun.xy);
float eastWest = lerp(HorizonX.y,HorizonX.x,quadrant.x);
float northSouth = lerp(HorizonY.y,HorizonY.x,quadrant.y);
float diagonal = lerp(lerp(SW,Diagonal.b,quadrant.x),lerp(Diagonal.g,Diagonal.r,quadrant.x),quadrant.y);
float diagonalWeight = 1.4142 * min(ray.x,ray.y);
float axialWeight = abs(ray.x-ray.y);
float axis = lerp(northSouth,eastWest,step(ray.y,ray.x));
float horizon = 2*(axis*axialWeight+diagonal*diagonalWeight)/max(.001,diagonalWeight+axialWeight);
float clearance = Sun.z - length(ray)*horizon;
float shadow = (1-smoothstep(-.065,.084,clearance+.032*(joint-.5)))*smoothstep(.04,.4,dot(Sun,n));
float blocked = dot(HorizonX+HorizonY,float2(1,1))+dot(Diagonal.rgb,float3(1,1,1))+SW;

// Snow gathers in gullies and on lee slopes, retreats from exposed ribs,
// and breaks into streaks of perennial snow on the steepest headwalls.
float wind = dot(n.xy,float2(.44,.89));
float ledge = .49*n.z+.51*face.z + .21*flow + .16*(hollow-exposed);
float snowAltitude = SnowLine*(.84-.22*frost-.78*winter);
float shelter = 138*shadow+415*(hollow-exposed)+153*wind+440*(flow-.17)+216*(mineral.b-.5);
float covered = smoothstep(snowAltitude-124,snowAltitude+106,z+shelter-385*(1-ledge));
float snow = covered*smoothstep(.47-.11*winter,.785,ledge+.32*(shelf.a-.5));
float slope = 1-smoothstep(.55,.86,face.z);
float debris = smoothstep(.54,.87,n.z)*smoothstep(.32,.71,hollow+flow*.42);
float3 schist = lerp(float3(.022,.028,.041),float3(.175,.162,.154),joint);
float3 burnt = lerp(float3(.101,.038,.019),float3(.381,.178,.081),joint);
float3 rock = lerp(schist,burnt,Sandstone);
rock *= (.35+1.01*joint+.42*mineral.b)*(1-.43*flow);
rock = lerp(rock,float3(.145,.139,.125)*(.74+.6*shelf.a),debris*.64);
float timber = 1-smoothstep(TreeLine-230,TreeLine+60,z+270*(mineral.b-.5)+92*(shelf.a-.5));
float3 wood = lerp(float3(.016,.035,.029),float3(.062,.098,.063),mineral.b);
float3 herb = lerp(float3(.078,.094,.051),float3(.185,.162,.084),mineral.b);
float3 soil = lerp(herb,wood,timber)*(.59+.72*shelf.a);
float barren = smoothstep(TreeLine-190,TreeLine+450,z+242*(stone.a-.5));
float3 land = lerp(soil,rock,max(slope,barren));
float3 ice = lerp(float3(.374,.501,.617),float3(.81,.876,.927),smoothstep(.15,.74,ledge-.48*flow));
float occlusion = saturate(1.06-.41*hollow+.17*exposed-.21*flow);
float3 colour = lerp(land,ice,snow)*occlusion;
// Human-scale stone, scree and wind crust. Pass the same local tangent
// through to the normal output, including on steep reverse slopes.
float d=distance(Eye,Pos)*.01;
float detail=1-smoothstep(115,334,d);
[branch] if(detail>0)
{
    float3 q=p*float3(.139,.139,-.139);
    q.z+=dot(q.xy,float2(.13,-.053));
    float4 cx=Texture2DSampleBias(Slab,SlabSampler,q.yz,-.62);
    float4 cy=Texture2DSampleBias(Slab,SlabSampler,q.xz,-.62);
    float4 cz=Texture2DSampleBias(Slab,SlabSampler,q.xy,-.62);
    float4 mx=Texture2DSampleBias(SlabN,SlabNSampler,q.yz,-.62);
    float4 my=Texture2DSampleBias(SlabN,SlabNSampler,q.xz,-.62);
    float4 mz=Texture2DSampleBias(SlabN,SlabNSampler,q.xy,-.62);
    float4 chip=Texture2DSampleBias(Chips,ChipsSampler,p.xy*.237,-.51);
    float4 dull=Texture2DSampleBias(ChipsN,ChipsNSampler,p.xy*.237,-.51);
    float4 clast=w.x*cx+w.y*cy+w.z*cz;
    float3 grit=w.x*float3(0,mx.r-.5,.5-mx.g)+w.y*float3(my.r-.5,0,.5-my.g)+w.z*float3(mz.rg-.5,0);
    float ao=dot(w,float3(mx.b,my.b,mz.b));
    float bank=smoothstep(.58,.96,n.z+.46*(chip.a-.46));
    float3 rubble=lerp(clast.rgb*clast.rgb*(.37+.8*ao),chip.rgb*chip.rgb*(.21+.67*dull.b),bank);
    rubble=lerp(dot(rubble,float3(.32,.58,.1))*float3(.9,.955,1.04),rubble,.27+Sandstone*.73);
    float stoneMask=smoothstep(.12,.85,max(slope,barren)+.53*(chip.a-.42));
    float crust=clamp(1+.64*(chip.a-.52)+.42*(dull.b-.82),.68,1.26);
    float crystal=saturate(.92+.41*(clast.r-.47)+.29*(chip.g-.38))*crust;
    float frostCover=smoothstep(.08,.77,snow+.46*(.65-clast.a)+.21*(chip.a-.4));
    float3 nearRock=lerp(soil*(.42+1.29*chip.g),rubble,stoneMask);
    colour=lerp(colour,occlusion*lerp(nearRock,ice*crystal,frostCover),detail*.91);
    grit=lerp(grit,float3(dull.rg-.5,0),bank);
    face=normalize(face+detail*grit*(1.7-.87*frostCover));
}
colour *= (1-.27*smoothstep(.62,3.9,blocked))*lerp(float3(1,1,1),float3(.24,.31,.42),shadow);
float3 t = normalize(float3(n.z,0,-n.x));
float3 shadeNormal = normalize(lerp(face,n,(.59-.33*detail)*snow));
Tangent = float3(dot(shadeNormal,t),dot(shadeNormal,cross(n,t)),dot(shadeNormal,n));
return colour;
