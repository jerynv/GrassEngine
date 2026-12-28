// Two overlapping travel intervals keep local flow bounded near confluences.
// Use gradients of two advected noise fields so the water does not repeat a
// regular wave train. The slower eddies remain visible past the small riffles.
float2 p=RiverUV;
float2 v=FlowXY;
float t=Seconds*.31;
float a=frac(t);
float b=frac(t+.5);
float k=smoothstep(0,1,abs(2*a-1));
float2 across=float2(-v.y,v.x);
float2 drift=Texture2DSample(Grain,GrainSampler,p*.042).bb-.5;
float2 warp=across*.46*drift;
float2 p0=(p+warp-v*(a-.5)*1.93);
float2 p1=(p+warp-v*(b-.5)*1.93);
float2 rotX=float2(.82,.56);
float2 rotY=float2(-.56,.82);
float2 q0=float2(dot(p0,rotX),dot(p0,rotY))*float2(.39,.19);
float2 q1=float2(dot(p1,rotX),dot(p1,rotY))*float2(.39,.19);
float4 m=lerp(Texture2DSample(Grain,GrainSampler,q0),Texture2DSample(Grain,GrainSampler,q1),k);
float e=.018;
float x0=Texture2DSample(Grain,GrainSampler,q0+float2(e,0)).b;
float x1=Texture2DSample(Grain,GrainSampler,q1+float2(e,0)).b;
float y0=Texture2DSample(Grain,GrainSampler,q0+float2(0,e)).b;
float y1=Texture2DSample(Grain,GrainSampler,q1+float2(0,e)).b;
float2 grade=float2(lerp(x0,x1,k),lerp(y0,y1,k))-m.bb;
float4 wave=lerp(Texture2DSample(Grain,GrainSampler,p0*float2(.103,.157)),
                 Texture2DSample(Grain,GrainSampler,p1*float2(.103,.157)),k);
float fade=1-smoothstep(9,78,distance(Eye,Pos)*.01);
float rapid=smoothstep(1.59,2.56,length(v));
float riffle=saturate(.51+rapid-.49*Depth.x+.75*Shade.y+.41*(wave.b-.51));
float2 tilt=(rotX*grade.x+rotY*grade.y)*.62;
tilt+=float2(wave.b-.5,m.b-.5)*.11;
tilt+=float2(m.a-.5,wave.a-.5)*.13;
tilt+=float2(wave.r-.38,wave.g-.5)*.047;
return normalize(float3(tilt*(.52+.79*riffle+1.23*rapid)*(.17+.83*fade),1));
