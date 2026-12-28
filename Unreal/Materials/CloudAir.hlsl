// Airflow adapted from Cloud Lab, engine/trace.glsl, Copyright (c) 2026 Lovis Odin.
// MIT license in CloudLab/LICENSE.txt. UE centimetres to Cloud Lab kilometres.
float3 v=WorldCm*.00001-Anchor;
float3 p=float3(dot(v.xy,float2(-Axis.y,Axis.x)),v.z,dot(v.xy,Axis.xy)-Axis.z)/Band.x;
float kind=Band.z, center=Band.y;
float t=Seconds*.018;
bool blanket=kind==5 || kind==7;
float strength=kind==3?.132:kind==2?.55:kind==4?.305:1.0;
float3 origin=float3(0,center,0);
float3 q=p;

// A separate, faster current stretches thin ice filaments across clear sky.
// Only the top kilometre of the layer pays for these taps. A negative U
// marks an ice sample, so it never steps through the lower light cache.
float cap=(p.y-center-.5*Span.y)*Band.x;
if (cap>0)
{
    if (cap>1.08 || HighWisps<=0 || Optics.x<=0) return 0;
    // Sparse ice is below the shadow map footprint at the two lower settings.
    if (ShadowCm>0 && Optics.z<1.5) return 0;
    // Project the footprint to the middle of the thin sheet. This preserves
    // strand detail at grazing angles without turning up the ray count.
    float2 direction=float2(dot(ViewDir.xy,float2(-Axis.y,Axis.x)),dot(ViewDir.xy,Axis.xy));
    float2 slope=direction*(ViewDir.z/max(.009,ViewDir.z*ViewDir.z));
    float2 plane=p.xz*Band.x-.94*(cap-.54)*slope-float2(.024,-.002)*Seconds;
    float crosswind=.09+.53*NoiseOrigin.y;
    float2 jet=float2(plane.x-crosswind*plane.y,plane.y+crosswind*plane.x);
    float3 gust=Cells.SampleLevel(CellsSampler,float3(jet*.037,.17)+NoiseOrigin,0).rgb;
    float above=cap-.54+.52*(gust.r-.5);
    float wet=saturate((gust.r+.35*gust.g-.61)*4.4)*saturate(1.-5.4*above*above);
    wet*=smoothstep(.04,.21,abs(ViewDir.z));
    if (wet<=.001) return 0;
    float3 shear=Cells.SampleLevel(CellsSampler,float3(jet*float2(.063,.106),.045*above)+NoiseOrigin.zxy,0).rgb;
    jet.y+=2.4*(gust.r-.5)+.44*(gust.b-.5)+.71*(shear.r-.5)+.25*(shear.g-.5)+above*.16;
    float3 fine=float3(jet*float2(.134,.34),.14*above)+NoiseOrigin.yzx;
    fine+=.152*(shear.brg-.5)+.061*(gust.rgb-.5);
    float3 filament=Cells.SampleLevel(CellsSampler,fine,0).rgb;
    float silk=Cells.SampleLevel(CellsSampler,fine*float3(4.36,6.18,3.9)+.139*(filament.grb-.5),0).r;
    float ribbons=saturate((filament.r+.29*filament.g+.91*silk+.31*shear.b-1.14)*2.4);
    ribbons*=saturate(.71+1.9*(gust.g-.5)+.72*(shear.r-.5));
    return float4(wet*ribbons*HighWisps,-1,0,0);
}

// A continuous world-space current carries the smaller banks. Each street
// has a different scale, frequency and footprint. The focal bank keeps the
// original Cloud Lab proportions and column profile.
if (!blanket)
{
    q.x-=kind==3 ? 0 : .007*Seconds;
    float2 pitch=Span.xz*1.16;
    float2 street=floor(q.xz/pitch+.5);
    if(any(street!=0))
    {
        float3 rnd=frac(float3(street.xyx)*float3(.1031,.1030,.0973)+NoiseOrigin);
        rnd+=dot(rnd,rnd.yzx+33.33);
        rnd=frac((rnd.xxy+rnd.yzz)*rnd.zyx);
        if (rnd.z>.82) return 0;
        float scale=.28+.57*rnd.z;
        float2 local=q.xz-street*pitch;
        local-=(rnd.xy-.5)*pitch*(.95-scale);
        q.xz=local/scale;
        q.y=(q.y-(rnd.x-.26)*.63)/(scale*(.72+.53*rnd.y));
    }
}
float3 uv=(q-origin)/Span+.5;
if (abs(uv.y-.5)>.5 || (!blanket && any(abs(uv.xz-.5)>.5))) return 0;
float h=uv.y;
float3 still=q;
float drift=blanket?t*1.6:sin(t)*.84;
q.x-=Flow.x*drift*(.1+h*h);
float spin=Flow.z*(kind==6?.74:.23)*sin(t*.86)*(.4+.7*h);
if(kind==6) spin+=.074*sin(.007*Seconds+q.y*.25);
float sn,cs;
sincos(spin,sn,cs);
q.xz=float2(cs*q.x+sn*q.z,cs*q.z-sn*q.x);
float4 w=Cells.SampleLevel(CellsSampler,q*.126+NoiseOrigin+Seconds*float3(-.0011,-.00053,.00034),0);
float age=.54*q.x+.75*q.z;
float layer=kind==3?.33:kind==4?-.52:1.;
q.y-=layer*Flow.y*(.22*sin(t*1.67)*(.5+w.r)+.142*(sin(t*1.27+age)-sin(age)))*smoothstep(.05,.52,h);
q+=strength*(.174+.21*Flow.z*sin(.68*t))*(w.rgb-.5);
q.x+=.09*sin(.017*Seconds+.8*still.y);
if(blanket) q.y+=.34*sin(q.x*.43+q.z*.13+Seconds*.002);
float3 edge=abs(uv-.5);
float wall=blanket?edge.y:max(edge.x,max(edge.y,edge.z));
q=lerp(q,still,smoothstep(.396,.499,wall));
uv=(q-origin)/Span+.5;
if (blanket) uv.xz=1-abs(2*frac(.5*uv.xz)-1);

// Shadows need the integrated density, never the sun or the camera's
// sub-voxel edge noise. A negative U distinguishes this from the ice layer.
float2 field=CloudField.SampleLevel(CloudFieldSampler,uv,0).rg;
if(ShadowCm>0) return float4(field.g,-2,0,0);

// A filtered noise sample is a convex combination of texels. The largest
// positive ripples over the baked tile are .09749, .04223 and .02488.
// Leave room for filter rounding and reject air before the next lookup.
float sdf=field.r-.5;
float wear=strength*Optics.y;
float last=Optics.z>1.5?.027:0;
float tail=Optics.z>.5?.045+last:0;
if(sdf<=-.018-wear*(.102+tail)) return 0;
if (sdf<.38 && wear>0)
{
    float3 scroll=Seconds*float3(-.0031,-.0018,.00048);
    float3 pos=(uv-.5)*Span+origin;
    if (kind==2)
    {
        pos.y-=.24*sin(.75*pos.x+.48*pos.z+NoiseOrigin.z*4.)+.13*pos.x-.019*pos.x*pos.x;
        pos*=float3(.082,1.73,.62);
    }
    float4 a=Cells.SampleLevel(CellsSampler,pos*1.48+scroll+NoiseOrigin,0);
    float3 weights=float3(.64,.265,.095);
    float ripple=.207*(dot(a.gba,weights)-.485)+.101*(a.r-.5);
    if(Optics.z>.5)
    {
        if(sdf+wear*(ripple+tail)<=-.018) return 0;
        float4 b=Cells.SampleLevel(CellsSampler,pos*3.84+.047*(a.brg-.5)+scroll*1.72+NoiseOrigin,0);
        ripple+=.096*(dot(b.gba,weights)-.485);
        if(Optics.z>1.5)
        {
            if(sdf+wear*(ripple+last)<=-.018) return 0;
            float4 c=Cells.SampleLevel(CellsSampler,pos*9.5+.052*(b.rab-.5)+scroll*2.96+NoiseOrigin,0);
            ripple+=.052*(dot(c.gba,weights)-.485)+.029*(c.r-.5);
        }
    }
    sdf+=wear*ripple;
}
// The sign of this value controls the native empty-space test.
return float4(sdf+.018,uv);
