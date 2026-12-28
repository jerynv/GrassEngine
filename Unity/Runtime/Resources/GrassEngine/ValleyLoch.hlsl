#ifndef GRASS_ENGINE_VALLEY_LOCH
#define GRASS_ENGINE_VALLEY_LOCH

TEXTURE2D(_Shingle);

// Test the reflected ray against the same seeded landforms and shoreline
// woods. RMS-height packing retains small silhouettes along the waterline.
half3 LochBanks(float3 origin, float3 ray, half3 sky, half noise)
{
    half3 value = sky;
    [unroll]
    for (int k = 9; k > 0; k--)
    {
        float distance = 5.8 * exp2((k + .22 * (noise - .5)) * 1.052);
        float3 p = origin + ray * distance;
        float2 uv = p.xz / float2(8192, 10240) + .5;
        half3 cell = SAMPLE_TEXTURE2D_LOD(_Canopy, sampler_Canopy, uv, 0).rgb;
        float2 heights = cell.rb * cell.rb * 2048;
        float crown = smoothstep(-3, 1, heights.y - p.y) * step(.5, heights.y);
        float side = smoothstep(-.087, .067, (heights.x - p.y) / distance) * step(.5, heights.x);
        half3 hill = lerp(half3(.088, .106, .062), half3(.199, .178, .149), cell.g);
        if (_Season > 2.5) hill = half3(.59, .646, .687);
        hill = lerp(hill, half3(.035, .058, .034), .89 * crown);
        hill = lerp(hill, half3(.374, .418, .459), .64 * smoothstep(320, 3650, distance));
        half fade = 1 - smoothstep(.447, .5, max(abs(uv.x - .5), abs(uv.y - .5)));
        value = lerp(value, hill * (.78 + .36 * noise), .92 * fade * max(crown, side));
    }
    return value;
}

half4 Loch(WaterVaryings i)
{
    float depth = max(0, i.currentDepth.z);
    float t = _Time.y * _Gust;
    float2 p = i.local.xz;
    half2 a = half2(Grain(p * float2(.72, 2.28) + t * .4), Grain(p * float2(.4, 1.36) - t * .33));
    half2 b = half2(Grain(p * float2(3.1, 7.6) + t * 1.7), Grain(p * float2(1.01, 8.1) - t * 1.1));
    half noise = Grain(p * .191);
    half2 waves = (a - .5) * .087 + (b - .5) * .062;
    half3 n = normalize(half3(waves.x, 1, waves.y));
    half3 view = GetWorldSpaceNormalizeViewDir(i.world);
    Light sun = GetMainLight(TransformWorldToShadowCoord(i.world), i.world, half4(1, 1, 1, 1));
    float3 reflection = reflect(-view, n);
    half3 sky = SkyLight(reflection, sun.direction);
    if (_CloudMap.z > 0 && reflection.y > 0)
    {
        float3 eye = CloudLocal((i.world - _CloudCenter.xyz) * .001);
        half4 clouds = ReadCloud(eye, CloudLocal(reflection));
        sky = (1 - clouds.a) * sky + clouds.rgb;
    }
    half3 reflected = LochBanks(i.local, reflection, sky, noise);
    half fresnel = .126 + .823 * pow(1 - saturate(dot(view, n)), 3.6);
    half visibility = sun.shadowAttenuation * sun.distanceAttenuation;
    half3 gravel = SAMPLE_TEXTURE2D(_Shingle, sampler_Grain,
        (p + waves * min(depth, 1) * 4) / 3.41).rgb;
    gravel *= .49 * (.86 + .42 * Grain(p * 1.62));
    half3 bank = gravel * gravel * (SampleSH(n) + sun.color * saturate(dot(n, sun.direction)) * visibility);
    half3 bed = lerp(bank, half3(.023, .066, .071), 1 - exp2(-depth * 3.45));
    half edge = smoothstep(.007, .127, depth + waves.x * .75);
    half3 color = lerp(bed, reflected, fresnel * edge);
    half mu = saturate(dot(reflection, sun.direction));
    color += edge * visibility * sun.color * (.147 * pow(mu, 22) + .392 * pow(mu, 401) + 1.32 * pow(mu, 2650));
    color *= 1 - .27 * edge * (1 - visibility);
    return half4(HighlandAir(color, i.world, 0, i.fog), 1);
}
#endif
