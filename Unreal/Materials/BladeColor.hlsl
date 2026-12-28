// Vertex-interpolated tint. All colors below are linear RGB.
float t = saturate(BladeUV.y);
float straw = smoothstep(0.54, 0.95, Dry * 0.74 + Leaf.x * 0.43);
float3 green = lerp(float3(0.018,0.083,0.029), float3(0.114,0.222,0.049), Leaf.x);
float3 gold = lerp(float3(0.094,0.123,0.042), float3(0.38,0.305,0.113), Leaf.x);
float3 color = lerp(green, gold, straw);
float3 hull = lerp(float3(0.156,0.092,0.022),float3(0.47,0.326,0.126),Leaf.x);
color = lerp(color,hull,Shape.y*smoothstep(0.69,0.79,t));
float occlusion = lerp(0.12,1.0,smoothstep(0.0,0.88,t));
float tip = t*t*t;
color = color * occlusion * lerp(0.83,1.15,Leaf.y);
return color + tip * float3(0.026,0.030,0.013);
