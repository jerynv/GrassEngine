// Attach colour to the individual leaf, preserving the original summer palette.
float spring = saturate(1-Year);
float fall = saturate(1-abs(Year-2));
float winter = saturate(Year-2);
float3 pale = lerp(float3(.106,.087,.038),float3(.43,.316,.123),Leaf.x);
float top = saturate(BladeUV.y);
float3 c = Pigment * lerp(float3(1,1,1),float3(.93,1.23,.82),spring);
c = lerp(c,pale*(.22+.78*top),fall*(.39+.46*Dry)+winter*.93);
float crust = smoothstep(.30,.90,top*.79+Leaf.y*.33);
return lerp(c,float3(.58,.66,.72)*(.4+.6*top),winter*crust);
