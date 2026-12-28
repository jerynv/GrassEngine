// World units are cm. Each leaf carries its own anchor, shared across LODs.
// Sample acceleration once per root location, so the edges move together.
// Root and parent offsets are computed in camera-relative space.
// Both contractions stay inside the original clump's expanded bounds.
float3 shapeOffset = lerp(ParentOffset * State.z, RootOffset, 1.0-State.w);
float t = saturate(State.y);
float d = distance(Eye,Root);
[branch] if (d >= 2800.0 || State.w == 0.0) return shapeOffset;
float falloff = 1.0 - smoothstep(1700.0,2800.0,d);
float2 dir = Flow.xy;
float2 lateral = float2(-dir.y,dir.x);
float2 p = Root.xy*0.01;
float along = dot(p,dir);
float across = dot(p,lateral);
// Harmonics repeat every 7.5 s at rate one. Benchmark passes have this length.
float phase = Seconds * Rate * (6.2831853/7.5);
float gust = sin(0.90*along + 0.51*across - 2.0*phase)
           + 0.55*sin(1.64*along - 0.87*across - 3.0*phase);
float flutter = sin(3.9*along + 1.9*across - 6.0*phase + Leaf.y*4.15);
float2 sway = dir*(0.095+0.12*gust+0.019*flutter)
            + lateral*(0.038*gust+0.025*flutter);
float flexibility = lerp(0.68,1.12,saturate(Shape.x/52.0))*(1.0-0.25*Shape.y);
float2 s = Flow.z*flexibility*sway;
// This branch is uniform across the field. Idle fields have no contact work.
[branch] if (TouchRadius > 0.01)
{
    float2 delta = Root.xy - Touch.xy;
    float alongTrail = saturate(dot(delta,Sweep.xy)*Sweep.z);
    float2 nearest = delta-alongTrail*Sweep.xy;
    float invRadius2 = rcp(TouchRadius*TouchRadius);
    float head = saturate(1.0-dot(delta,delta)*invRadius2);
    float tail = saturate(1.0-dot(nearest,nearest)*invRadius2)*(1.0-alongTrail*alongTrail);
    float contact = max(head,tail);
    contact = contact*contact*(3.0-2.0*contact)
            * (1.0-smoothstep(105.0,185.0,abs(Root.z-Touch.z)));
    float2 push = lerp(delta,nearest,smoothstep(0.0,0.20,tail-head));
    s = lerp(s,push*rsqrt(dot(push,push)+1.0)*0.94,contact);
}
s *= t * falloff;

// Rotate each root-to-vertex chord around a horizontal axis. The angle grows
// toward the tip. Chord lengths are invariant under this rotation.
float3 chord = shapeOffset-RootOffset;
float cosine = sqrt(max(0.01,1.0-dot(s,s)));
float proj = dot(s,chord.xy);
float3 displacement = float3(s*(chord.z-proj/(1.0+cosine)),(cosine-1.0)*chord.z-proj);
// Limit ground penetration and keep extreme scale/contact within the mesh bound.
displacement.z = max(displacement.z,-max(0.0,chord.z-1.5*t));
return shapeOffset + displacement * min(1.0,OffsetLimit*rsqrt(max(dot(displacement,displacement),0.001)));
