// Silt, shingle, understory and alpine scree. R is microrelief in a periodic
// mineral bed. Real stone meshes interrupt that field at the waterline.
float2 p=GroundUV;
float4 pebble=Texture2DSample(Grain,GrainSampler,p*.218);
float4 sand=Texture2DSample(Grain,GrainSampler,p*.453+float2(.21,.41));
float4 patch=Texture2DSample(Grain,GrainSampler,p*.0257);
float4 rock=Texture2DSample(Grain,GrainSampler,(p+Slope.y*float2(.21,.13))*.0083);
float d=distance(Eye,Pos)*.01;
float shade=lerp(Cover.x,Crowns.r,smoothstep(68,137,d));
float wet=Bank.y;
float season=saturate(Year-2);
float fall=saturate(1-abs(Year-2));
float frost=saturate(1-Year);
float3 grass=lerp(float3(.157,.155,.043),float3(.051,.104,.023),saturate(.43*patch.b+wet*.93-.19));
grass=lerp(grass,float3(.214,.147,.043),fall*(.46+.28*patch.b));
grass*=float3(1,1+.21*frost,1);
float3 litter=lerp(float3(.021,.027,.008),float3(.09,.053,.024),saturate(shade+.63*patch.a));
float3 floorColor=lerp(litter,grass,smoothstep(2.8,23,d));
floorColor=lerp(floorColor,lerp(float3(.047,.049,.024),float3(.1,.061,.022),patch.b),saturate(1.28*shade));
floorColor*=.69+.38*patch.b+.23*sand.a;
float3 gravel=lerp(float3(.079,.066,.052),float3(.293,.272,.218),pebble.g);
gravel=lerp(gravel,float3(.139,.122,.101),.31*sand.b);
gravel*=.58+.61*pebble.r+.32*pebble.a+.34*(sand.a-.5);
float3 beach=lerp(float3(.21,.161,.092)*(.72+.48*sand.b),gravel,smoothstep(.09,.79,patch.b+.16*pebble.a));
beach*=lerp(.45,1,smoothstep(.0,.68,Bank.x+.14*(sand.b-.5)));
float edge=smoothstep(.31,1.34,Bank.x+1.57*(patch.b-.5)+.64*(pebble.b-.5));
float fallen=fall*smoothstep(.18,.69,shade)*smoothstep(.41,.76,pebble.g)*pebble.r;
floorColor=lerp(floorColor,float3(.49,.179,.027)*(.84+.35*pebble.g),fallen);
// The same disturbance mask drives charcoal, deadwood and pioneer plants.
float3 ash=lerp(float3(.014,.012,.01),float3(.098,.083,.066),sand.a*patch.b+.16*pebble.b);
floorColor=lerp(floorColor,ash,smoothstep(.14,.94,Crowns.g+.17*(pebble.a-.5))*.91);
float chalk=Crowns.b;
floorColor=lerp(floorColor,float3(.26,.20,.066)*(.62+.69*patch.b),chalk*(1-.72*wet)*smoothstep(2,44,d));
beach=lerp(beach,beach*1.44+float3(.044,.032,.019),chalk);
float3 c=lerp(beach,floorColor,edge);
float alpine=smoothstep(12,68,Slope.y+18*(patch.b-.5));
float steep=1-smoothstep(.59,.91,Slope.x-.13*(rock.b-.5));
float strata=Texture2DSample(Grain,GrainSampler,float2(p.x*.014+p.y*.022,Slope.y*.039+.23*rock.b)).b;
float3 cliff=lerp(float3(.045,.041,.039),float3(.24,.216,.191),.61*rock.b+.39*strata);
cliff*=.54+.58*patch.b+.31*rock.a;
float broken=smoothstep(.24,.72,.48*strata+.42*patch.g+.25*rock.b);
cliff*=.57+.75*broken;
float3 high=lerp(float3(.073,.102,.048),float3(.119,.139,.083),patch.b);
c=lerp(c,high,alpine);
c=lerp(c,cliff,saturate(steep+.58*smoothstep(86,180,Slope.y)));
float snowLine=Slope.y+61*(rock.b-.5)+26*(patch.b-.5)-110*(1-Slope.x);
float ice=smoothstep(Altitude,Altitude+67,snowLine+frost*43)*smoothstep(.48,.91,Slope.x+.43*(strata-.5)+.24*(patch.b-.5));
float dust=season*smoothstep(.48,.94,Slope.x+.17*(patch.b-.5))*smoothstep(.06,.91,Bank.x+.21*pebble.b);
c=lerp(c,float3(.55,.643,.721)*(.82+.28*patch.b),max(dust,ice));
float light=saturate(1-(.67-.30*season)*shade*(1-.62*smoothstep(85,172,d))-.42*Cover.y*(1-smoothstep(38,111,d)));
// One filtered ground sample replaces the lost subpixel area of the grass.
// UVs stay on the terrain in metres. Neither a free camera nor wind can
// drag this layer along. RootArea is accumulated from accepted tufts only.
// Distort only by low-frequency fields. Fine sand in this coordinate would
// magnify derivatives, select overly coarse mips and form streaks at grazing angles.
float2 detailUV=p+float2(.78*patch.b,1.87*rock.b);
float4 bed=Texture2DSampleBias(Bed,BedSampler,detailUV*(1.0/11.2),-.42);
float reveal=smoothstep(.534,.852,d/max(.01,GrassEnd));
float planted=saturate(RootArea*1.68)*smoothstep(.16,.83,Bank.x);
float field=planted*reveal;
// Diffuse occlusion under tussocks as the projected shadow gets smaller.
// The far deposit already contains shaded roots. Never darken it twice.
float contact=planted*smoothstep(12.,26.,d)*(1.-reveal);
light*=1.-contact*(.070+.12*season)*saturate(.43+.94*bed.r+.56*bed.a);
// Premultiplied green distinguishes bright tips from occluded roots at
// the same coverage. Contrast naturally decays in the last few mip levels.
float leaf=saturate(.67+2.58*(bed.r-.469)-1.35*(bed.a-.122));
float lum=clamp(.45+3.88*(bed.g-.40*bed.r)+.34*(patch.b-.5)+.24*(rock.b-.5),.08,1.34);
float3 mixBlade=grass*float3(.72,1.17,1.09)*lum;
mixBlade=lerp(mixBlade,float3(.064,.043,.019),Crowns.g*.83);
float3 dryBlade=lerp(float3(.11,.108,.097),float3(.234,.268,.267),saturate(.56*wet+bed.a));
float snow=saturate(season*max(dust,ice));
float stems=saturate(.49+3.91*(bed.b-.276)-1.34*(bed.a-.122));
float effective=lerp(leaf,stems,snow);
float3 bladeColor=lerp(mixBlade,dryBlade,snow);
c=lerp(c,bladeColor,field*effective);
float micro=lerp((pebble.r+.31*pebble.a)*1.48,sand.a*.41+.18*pebble.r,edge);
return float4(c*light,micro+field*(bed.a*3.4+bed.r*.73));
