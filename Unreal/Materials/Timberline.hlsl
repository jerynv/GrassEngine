// Spruce and fir crowns beyond the individual tree meshes. The footprint
// follows the terrain, the texture contains a whole run of overlapping trees.
float4 stand=Texture2DSample(Pines,PinesSampler,UV);
float tone=stand.r/max(.28,stand.a);
float3 pine=lerp(float3(.011,.029,.025),float3(.081,.133,.065),Data.x);
float3 lit=pine*(.32+1.36*tone+.34*stand.b)*(.24+.83*Data.y);
float rime=smoothstep(.23,.68,stand.g)*saturate(Year-2);
// The HISM trees contract into their roots between 145 and 213 m.
// Bring the far silhouettes in behind them. An end of zero retains only
// the distant stand in scenes that opt out of travelling detail.
float emerge=End<=0 ? 1 : smoothstep(.57,.95,distance(Eye,Pos)*.01/End+.15*(Data.x-.5));
return float4(lerp(lit,float3(.49,.59,.64)*(.47+.6*Data.y),rime),stand.a*emerge);
