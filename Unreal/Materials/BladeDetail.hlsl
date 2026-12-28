// Slightly paler rib and darker margins. Suppress them below pixel resolution.
float span = abs(BladeUV.x*2.0-1.0);
float visible = 1.0-smoothstep(0.08,0.35,fwidth(BladeUV.x));
float rib = 1.0-smoothstep(0.0,0.10,span);
float margin = smoothstep(0.75,1.0,span);
return Pigment*(1.0+visible*(0.19*rib-0.12*margin));
