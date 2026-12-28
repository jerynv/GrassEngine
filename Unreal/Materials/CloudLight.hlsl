// Adapted from Cloud Lab, engine/trace.glsl, Copyright (c) 2026 Lovis Odin.
// MIT license in CloudLab/LICENSE.txt. UE integrates extinction in metres.
float3 uv=SampleData.yzw;
if(uv.x< -1.5) return float4(0,0,0,SampleData.x*Optics.x*.001/Band.x);
if(uv.x<0)
{
    float kIce=.00021*SampleData.x;
    return float4(kIce*(.61*SunKey+.63*SkyFill),kIce);
}
float kind=Band.z, center=Band.y;
float3 p=(uv-.5)*Span+float3(0,center,0);
float sdf=SampleData.x-.018;
float k=smoothstep(-.018,.181,sdf);
if(k<=.0002) return 0;
float extinction=Optics.x;
float3 toSun=LocalSun/Span;
float nearSdf=CloudField.SampleLevel(CloudFieldSampler,uv+.035*toSun,0).r-.5;
float coarse=CloudField.SampleLevel(CloudFieldSampler,uv,0).r-.5;
nearSdf+=.46*(sdf-coarse);
float4 aperture=CloudLight.SampleLevel(CloudLightSampler,uv,0);
float k1=smoothstep(-.018,.181,nearSdf);
float k2=CloudField.SampleLevel(CloudFieldSampler,uv+.128*toSun,0).g;
float tau=(.014*k+.063*k1+.128*k2)*extinction+(rcp(max(.022,aperture.r))-1.)/.24;
float3 ray=-ViewDir;
float mu=clamp(dot(LocalSun,float3(dot(ray.xy,float2(-Axis.y,Axis.x)),ray.z,dot(ray.xy,Axis.xy))),-1.,1.);
float3 g=float3(.64,.89,-.28);
float3 den=1+g*g-2*g*mu;
float phase=.22+dot(float3(.335,.043,.13),(1-g*g)/(den*sqrt(den)));
float beam=phase*exp(-tau);
float multiple=(.406+.103*mu)*exp(-.32*tau)+(.221+.02*mu)*exp(-.094*tau)+.068*exp(-.034*tau);
float h=saturate((p.y+.22)/(center*2.2));
float3 bounce=SkyFill*float3(.41,.32,.28);
float3 fill=SkyFill*(.038+.095*h+(.16+.34*h)*aperture.g)+bounce*(.245+.19*(1-h));
float under=kind==4?1.06:kind==6?.73:.24;
fill+=aperture.a*under*(bounce*.76+SunKey*.041+SkyFill*.092);
float relief=lerp(.42,1.,aperture.g);
float shoulder=lerp(1.,.49*relief+.06,smoothstep(.03,.91,-mu));
float3 radiance=(SunKey*(beam+Scatter*(multiple+aperture.b))+Scatter*fill)*shoulder;
float coefficient=k*extinction*.001/Band.x;
return float4(coefficient*radiance,coefficient);
