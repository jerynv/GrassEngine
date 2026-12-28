// Large-scale gusts share world phase with the grasses. Small deformation is
// proportional to distance from the rachis base, keeping each spray attached.
float t = Seconds*Rate;
float2 xy = Pos.xy * .01;
float fade = 1 - smoothstep(4400,7300,distance(Eye,Pos));
float phase = 6.2832*Seed;
float thrum = sin(dot(xy,float2(.067,.044)) - t*1.91);
float gust = sin(dot(xy,Flow.xy)*.47-t*3.16 + .6*thrum);
float sway = Flex.x;
float flutter = sin(dot(Pos,float3(.034,.012,.028)) - 8.41*t + phase);
float weight = saturate(sway*2-1);
float push = (5.4+5.3*thrum+3.8*gust)*sway + 1.41*weight*flutter;
float3 shift = float3(Flow.xy*push + float2(-Flow.y,Flow.x)*sway*(1.9*gust+flutter), .91*flutter*weight);
return shift * (Flow.z * fade * ((Family.x>3.5 && Family.x<5.5) || Family.x>9.5 ? .34 : 1.0));
