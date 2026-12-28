// Sample once at a stable world footprint. The mip chain attenuates the
// difference between bright tips and occluded stems as the view recedes.
float4 bed = Texture2DSample(Bed, BedSampler, Pos.xy * (1.0/1120.0));
float detail = .83*(bed.g-.187) - .98*(bed.b-.276);
float reveal = smoothstep(.534, .852, distance(Eye,Pos) / max(1.,CullCm));
float weight = saturate(Planting) * max(saturate(Rim),reveal);
return lerp(Soil, FarColor * (1.0+detail), weight);
