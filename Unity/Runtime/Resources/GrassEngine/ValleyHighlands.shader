Shader "GrassEngine/ValleyHighlands"
{
    Properties
    {
        [NoScaleOffset] _Grain ("Grain", 2D) = "gray" {}
        [NoScaleOffset] _Turf ("Turf", 2D) = "gray" {}
        [NoScaleOffset] _TurfNormal ("TurfNormal", 2D) = "gray" {}
        [NoScaleOffset] _Shingle ("Shingle", 2D) = "gray" {}
        [NoScaleOffset] _ShingleNormal ("ShingleNormal", 2D) = "gray" {}
        [NoScaleOffset] _Crag ("Crag", 2D) = "gray" {}
        [NoScaleOffset] _CragNormal ("CragNormal", 2D) = "gray" {}
        [NoScaleOffset] _Schist ("Schist", 2D) = "gray" {}
        [NoScaleOffset] _Moor ("Moor", 2D) = "gray" {}
        _Season ("Season", Float) = 1
        _Gust ("Wind", Float) = 1
        _Climate ("Climate", Float) = 8
        [HideInInspector] _CoverRange ("Inverse grass distance", Float) = 0
    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "RenderType"="Opaque" "Queue"="Geometry" }
        Cull Back
        ZWrite On

        HLSLINCLUDE
        #include "ValleyCommon.hlsl"
        TEXTURE2D(_Turf);
        TEXTURE2D(_TurfNormal);
        TEXTURE2D(_Shingle);
        TEXTURE2D(_ShingleNormal);
        TEXTURE2D(_Crag);
        TEXTURE2D(_CragNormal);
        TEXTURE2D(_Schist);
        TEXTURE2D(_Moor);
        SAMPLER(sampler_Turf);

        struct Fell
        {
            float4 clip : SV_POSITION;
            float3 local : TEXCOORD0;
            float3 world : TEXCOORD1;
            half3 normal : TEXCOORD2;
            half4 pigment : TEXCOORD3;
            float4 cover : TEXCOORD4;
        };

        Fell FellVertex(ValleyInput v)
        {
            Fell o;
            o.local = v.positionOS;
            o.world = TransformObjectToWorld(v.positionOS);
            o.clip = TransformWorldToHClip(o.world);
            o.normal = TransformObjectToWorldNormal(v.normalOS);
            o.pigment = half4(v.pigment.rgb, v.pigment.a * 255);
            o.cover = float4(v.data.xy, -v.data.z, ComputeFogFactor(o.clip.z));
            return o;
        }
        ENDHLSL

        Pass
        {
            Name "Highland ground"
            Tags { "LightMode"="UniversalForwardOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex FellVertex
            #pragma fragment FellFragment
            #pragma multi_compile _ _MAIN_LIGHT_SHADOWS _MAIN_LIGHT_SHADOWS_CASCADE _MAIN_LIGHT_SHADOWS_SCREEN
            #pragma multi_compile_fragment _ _SHADOWS_SOFT _SHADOWS_SOFT_LOW _SHADOWS_SOFT_MEDIUM _SHADOWS_SOFT_HIGH
            #pragma multi_compile_fog

            // The maps store raw channels. Blend paint in the same space as
            // the vertex tints, then square once for lighting. DirectX normal
            // maps have a downward green axis relative to Unity UVs.
            #define SCAN(tex,uv) SAMPLE_TEXTURE2D(tex, sampler_Turf, uv)
            // In the Metal test harness the reference samples every layer,
            // including those with zero contribution, using the same mips.
            #if defined(FELL_ALL_LAYERS)
                #define ACTIVE_LAYER(test) if (true)
            #else
                #define ACTIVE_LAYER(test) [branch] if (test)
            #endif
            #define SURFACE_MAP(tex,axes) SAMPLE_TEXTURE2D_GRAD(tex, sampler_Turf, localUV.axes, localDx.axes, localDy.axes)
            #define FISSURE(axes) SAMPLE_TEXTURE2D_GRAD(_Schist, sampler_Turf, fine.axes, fineDx.axes, fineDy.axes)
            half2 Gradient(half4 texel)
            {
                return (texel.xy - .5) * half2(2, -2);
            }

            half4 FellFragment(Fell i) : SV_Target
            {
                float3 p = i.local;
                half3 n = normalize(i.normal);
                half stone = step(.5, i.pigment.a);
                float3 flatNormal = cross(ddx(p), ddy(p));
                flatNormal *= rsqrt(max(1e-22, dot(flatNormal, flatNormal)));
                if (dot(flatNormal, n) < 0) flatNormal = -flatNormal;
                n = normalize(lerp(n, flatNormal, .86 * stone));
                half heath = i.cover.y;
                float d = distance(_WorldSpaceCameraPos, i.world);
                float2 uv = p.xz + p.y * float2(.21, -.27);
                half pasture = Grain(uv * .19);
                half clumps = Grain(uv * 1.62);
                half grit = Grain(uv * 12.74);
                half3 moor = SCAN(_Moor, uv / 136).rgb;
                half weather = (pasture - .5) * .41 + (clumps - .5) * .29 +
                    (grit - .5) * .17 + (moor.g - .43) * .76;
                half bank = smoothstep(.45, 1.21, p.y + (clumps - .5) * 1.22 + .27 * (grit - .5));
                half trail = (1 - smoothstep(.42, 1.23, abs(i.cover.x) + (clumps - .5) * .47 + (grit - .5) * .24)) *
                    smoothstep(7, 14, p.x) * (1 - smoothstep(1785, 1810, p.x));
                trail *= 1 - stone;
                half pebbles = saturate(1 - bank + trail);
                // Where the moor opens up, broken mineral soil and dead
                // stems show through the geometric blades. Match the bank
                // scan scale where the same shingle continues underwater.
                half litter = (1 - stone) * (1 - pebbles) * smoothstep(44, 155, p.y) *
                    (1 - smoothstep(24, 93, d));
                float2 gravelUV = p.xz / 3.41;
                float2 gravelDx = ddx(gravelUV), gravelDy = ddy(gravelUV);
                half3 shingle = 0;
                half2 loose = 0;
                ACTIVE_LAYER(pebbles + litter > 0)
                {
                    shingle = SAMPLE_TEXTURE2D_GRAD(_Shingle, sampler_Turf, gravelUV, gravelDx, gravelDy).rgb;
                    loose = Gradient(SAMPLE_TEXTURE2D_GRAD(_ShingleNormal, sampler_Turf, gravelUV, gravelDx, gravelDy));
                }
                half3 turf = SCAN(_Turf, uv / 3.76).rgb;
                half2 roots = Gradient(SCAN(_TurfNormal, uv / 3.76));
                half3 grass = i.pigment.rgb * (.98 + weather * 1.34) * (.29 + 1.74 * turf.g);
                grass *= lerp(half3(.77, .91, .83), half3(1.22, 1.095, 1.09), smoothstep(.33,.63,moor.r));
                grass *= 1 - .16 * (1 - smoothstep(.05, .58, d * _CoverRange));
                grass = lerp(grass, half3(.38, .246, .122) * (.61 + .79 * grit), heath * pasture * .55);
                if (_Season < .5) grass *= half3(.93, 1.12, .99);
                if (_Season > 1.5) grass *= half3(1.14, .865, .78);
                shingle *= (.49 + .62 * smoothstep(.018, .49, p.y)) * (.86 + .42 * clumps);
                half debris = saturate(1.49 * (shingle.r - .386) + .51 * loose.y);
                grass *= 1 + litter * (.72 * (grit - .5) + 1.11 * (shingle.r - .53));
                grass = lerp(grass, shingle * half3(.836,.773,.638), .54 * litter * debris);
                half3 soil = lerp(grass, shingle, pebbles);
                half2 floorDetail = lerp(roots * (.45 + litter * .54) + loose * (.48 * litter),
                    loose * .86, pebbles);

                // The same strata run through the cliff mesh and detached
                // blocks. These scales are fixed in metres, even in motion.
                float3 q = p;
                q.y += .23 * p.x - .124 * p.z;
                half3 weights = n * n;
                weights *= weights;
                weights /= dot(weights, 1);
                float3 far = q * float3(.0069, .0081, .0054);
                half3 farRock = SCAN(_Crag, far.zy).rgb * weights.x +
                    SCAN(_Crag, far.xz).rgb * weights.y + SCAN(_Crag, far.xy).rgb * weights.z;
                half rock = max(stone, smoothstep(.21, .78, i.cover.z + weather * 1.44 +
                    (farRock.b - .31) * .78)) * (1 - trail * .81);
                float3 localUV = q / 7.8;
                float3 localDx = ddx(localUV), localDy = ddy(localUV);
                float3 fine = float3(p.x + .26 * p.z, q.y + .21 * q.x, p.z - .26 * p.x) / 2.67;
                float3 fineDx = ddx(fine), fineDy = ddy(fine);
                half detail = 1 - smoothstep(64, 256, d);
                half3 slabs = 0, bump = 0;
                half cracks = 0;
                ACTIVE_LAYER(rock * detail > 0)
                {
                    slabs = SURFACE_MAP(_Crag, zy).rgb * weights.x + SURFACE_MAP(_Crag, xz).rgb * weights.y +
                        SURFACE_MAP(_Crag, xy).rgb * weights.z;
                    half2 a = Gradient(SURFACE_MAP(_CragNormal, zy));
                    half2 b = Gradient(SURFACE_MAP(_CragNormal, xz));
                    half2 c = Gradient(SURFACE_MAP(_CragNormal, xy));
                    bump = detail * (half3(0, a.y, a.x) * weights.x +
                        half3(b.x, 0, b.y) * weights.y + half3(c, 0) * weights.z);
                    cracks = FISSURE(zy).g * weights.x + FISSURE(xz).g * weights.y + FISSURE(xy).g * weights.z;
                }
                half3 strata = lerp(farRock, slabs, .77 * detail);
                half3 schist = lerp(strata, strata.grg, .25) * half3(.859, .92, 1.089);
                schist *= lerp(half3(.55,.60,.62), half3(1.45,1.42,1.4),
                    saturate(lerp(.26, cracks, detail) * 2.79));
                half quartz = smoothstep(.281, .472, cracks + .105 * weather);
                half fresh = saturate(.36 + 1.44 * (slabs.b - slabs.g) + .69 * quartz);
                half3 fracture = lerp(half3(.714, .675, .564), half3(.761,.795,.842), fresh);
                schist = lerp(schist, fracture, .48 * detail * quartz);
                schist *= 1 - .42 * detail * (1 - smoothstep(.079, .19, cracks));
                schist *= lerp(half3(1,1,1), i.pigment.rgb * 1.97 + .15, stone);
                half3 albedo = lerp(soil, schist, rock);
                half3 normal = normalize(n + lerp(half3(floorDetail.x, 0, floorDetail.y), bump, rock));
                if (_Season > 2.5 || _Season < .5)
                {
                    half snow = smoothstep(.365, .849, normal.y + .53 * weather) * smoothstep(.12, .72, p.y);
                    if (_Season < .5) snow *= smoothstep(602, 913, p.y - weather * 222);
                    albedo = lerp(albedo, half3(.865, .9, .943) * (.89 + .23 * turf.g), snow);
                }
                Light sun = GetMainLight(TransformWorldToShadowCoord(i.world), i.world, half4(1, 1, 1, 1));
                half shadow = sun.shadowAttenuation * sun.distanceAttenuation;
                half diffuse = saturate(.079 + .948 * dot(normal, sun.direction));
                half3 ambient = SampleSH(n) * half3(.926,.921,.857);
                half3 daylight = sun.color * shadow * diffuse;
                half3 color = albedo * albedo * (ambient + daylight);
                return half4(HighlandAir(color, i.world, p.y, i.cover.w), 1);
            }
            ENDHLSL
        }

        // Static terrain and stone use the same vertex layout and opaque
        // depth/normal/shadow passes. Their bend channel is always <= 0.
        UsePass "GrassEngine/ValleySurface/VALLEY DEPTH"
        UsePass "GrassEngine/ValleySurface/VALLEY NORMALS"
        UsePass "GrassEngine/ValleySurface/VALLEY SHADOW"
    }
}
