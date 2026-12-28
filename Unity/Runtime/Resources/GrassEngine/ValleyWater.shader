Shader "GrassEngine/ValleyWater"
{
    Properties
    {
        [NoScaleOffset] _Grain ("Grain", 2D) = "gray" {}
        [NoScaleOffset] _Canopy ("Reflected heights", 2D) = "black" {}
        [NoScaleOffset] _Shingle ("Loch bed", 2D) = "gray" {}
        [NoScaleOffset] _CloudA ("Cloud keyframe A", 2D) = "black" {}
        [NoScaleOffset] _CloudB ("Cloud keyframe B", 2D) = "black" {}
        _Season ("Season", Float) = 1
        _Gust ("Wind", Float) = 1
        _Climate ("Climate", Float) = 0
    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "RenderType"="Opaque" "Queue"="Geometry+15" }
        Cull Off
        ZWrite On
        HLSLINCLUDE
        #define VALLEY_REFLECT_CLOUDS
        #include "ValleyCommon.hlsl"
        #include "ValleyCloudProjection.hlsl"
        TEXTURE2D(_Canopy);
        SAMPLER(sampler_Canopy);

        struct WaterVaryings
        {
            float4 clip : SV_POSITION;
            float3 world : TEXCOORD0;
            half3 normal : TEXCOORD1;
            float3 currentDepth : TEXCOORD2;
            half fog : TEXCOORD3;
            float3 local : TEXCOORD4;
        };
        WaterVaryings ChannelVertex(ValleyInput v)
        {
            WaterVaryings o;
            o.world = TransformObjectToWorld(v.positionOS);
            o.local = v.positionOS;
            o.clip = TransformWorldToHClip(o.world);
            o.normal = TransformObjectToWorldNormal(v.normalOS);
            o.currentDepth = v.data;
            o.fog = ComputeFogFactor(o.clip.z);
            return o;
        }
        ENDHLSL

        Pass
        {
            Name "Current"
            Tags { "LightMode"="UniversalForwardOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex ChannelVertex
            #pragma fragment ChannelFragment
            #pragma multi_compile_local_fragment _ VALLEY_LOCH
            #pragma multi_compile _ _MAIN_LIGHT_SHADOWS _MAIN_LIGHT_SHADOWS_CASCADE _MAIN_LIGHT_SHADOWS_SCREEN
            #pragma multi_compile_fragment _ _SHADOWS_SOFT _SHADOWS_SOFT_LOW _SHADOWS_SOFT_MEDIUM _SHADOWS_SOFT_HIGH
            #pragma multi_compile_fog

            half2 Ripples(float2 p)
            {
                half2 swell = half2(Grain(p * 2.35), Grain(p * 2.35 + 7.34));
                half2 ripple = half2(Grain(p * 8.34), Grain(p * 8.34 - 17.6));
                return (swell - 0.5) * 0.69 + (ripple - 0.5) * 0.51;
            }

            half3 ReflectedBanks(float3 origin, half3 ray, half3 sky, half noise)
            {
                // Short, coarse height-field rays approximate local banks and canopy silhouettes.
                // The seasonal class keeps bare winter hardwoods out of the reflection.
                half3 reflected = sky;
                [unroll]
                for (int k = 8; k > 0; --k)
                {
                    float distance = 0.32 + k * k * 0.532 + (noise - 0.5) * k * 0.48;
                    float3 p = origin + ray * distance;
                    float2 uv = p.xz / 192 + 0.5;
                    half4 cell = SAMPLE_TEXTURE2D_LOD(_Canopy, sampler_Canopy, uv, 0);
                    half3 heights = cell.rgb * 64 - 8;
                    half ground = smoothstep(-0.36, 0.5, heights.x - p.y);
                    half crown = smoothstep(-1.11, 1.06, min(p.y - heights.y, heights.z - p.y));
                    half evergreen = smoothstep(0.57, 0.81, cell.a);
                    half3 pigment = half3(0.079, 0.167, 0.049);
                    half3 earth = half3(0.129, 0.127, 0.071);
                    if (_Season > 2.5)
                    {
                        crown *= evergreen;
                        earth = half3(0.48, 0.526, 0.57);
                    }
                    else if (_Season > 1.5) pigment = half3(0.368, 0.121, 0.032);
                    pigment = lerp(pigment, half3(0.027, 0.078, 0.047), evergreen);
                    half3 color = lerp(earth, pigment, crown) * (0.61 + 0.59 * noise);
                    half fade = 1 - smoothstep(91, 96, max(abs(p.x), abs(p.z)));
                    reflected = lerp(reflected, color, 0.74 * fade * max(ground, crown));
                }
                return reflected;
            }

            #if defined(VALLEY_LOCH)
                #include "ValleyLoch.hlsl"
            #endif

            half4 ChannelFragment(WaterVaryings i) : SV_Target
            {
                #if defined(VALLEY_LOCH)
                    return Loch(i);
                #else
                float2 p = i.world.xz;
                half depth = max(0, i.currentDepth.z);
                float2 flow = i.currentDepth.xy;
                half rapids = smoothstep(1.1, 1.98, length(flow));
                float time = _Time.y * 0.39;
                // Blend two independently reset advections to avoid indefinitely stretching the map.
                float t0 = frac(time), t1 = frac(time + 0.5);
                float2 slide = flow * (1.08 + 0.82 * saturate(depth));
                half2 waves = lerp(Ripples(p - slide * t0), Ripples(p - slide * t1), abs(2 * t0 - 1));
                half eddy = Grain(p * 13.3 + time);
                waves += (eddy - 0.5) * 0.12 * _Gust;
                half3 n = normalize(i.normal + half3(waves.x, 0, waves.y) * (0.259 + 0.51 * rapids));
                half3 view = GetWorldSpaceNormalizeViewDir(i.world);
                Light sun = GetMainLight(TransformWorldToShadowCoord(i.world), i.world, half4(1, 1, 1, 1));
                half visibility = sun.shadowAttenuation * sun.distanceAttenuation;
                half fresnel = 0.032 + 0.86 * pow(1 - saturate(dot(n, view)), 4.5);
                half3 reflection = reflect(-view, n);
                half3 sky = SkyLight(reflection, sun.direction);
                if (_CloudMap.z > 0 && reflection.y > 0)
                {
                    float3 eye = CloudLocal((i.world - _CloudCenter.xyz) * .001);
                    half4 clouds = ReadCloud(eye, CloudLocal(reflection));
                    sky = (1 - clouds.a) * sky + clouds.rgb;
                }
                half horizon = smoothstep(-0.028, 0.24, reflection.y + 0.11 * waves.y);
                sky = lerp(half3(0.162, 0.234, 0.186), sky, horizon);
                half3 reflected = ReflectedBanks(i.local, reflection, sky, eddy);
                half3 gravel = half3(0.33, 0.278, 0.17) * (0.41 + 0.75 * Grain(p * 17.1 + waves * 1.43));
                half3 deep = lerp(half3(0.03, 0.161, 0.131), half3(0.013, 0.082, 0.095), saturate(depth));
                if (abs(_Climate - 6) < 0.5) deep = lerp(deep, half3(0.119, 0.124, 0.057), 0.72);
                if (abs(_Climate - 4) < 0.5) deep *= half3(1.35, 1.61, 1.48);
                half3 bed = lerp(gravel, deep, 1 - exp2(-depth * 5.48));
                half3 light = SampleSH(n) + sun.color * visibility * saturate(dot(n, sun.direction));
                half3 color = lerp(bed * light, reflected * (0.77 + 0.23 * visibility), fresnel);
                half glint = pow(saturate(dot(reflection, sun.direction)), 338);
                color += glint * 1.9 * sun.color * visibility;
                half foam = (1 - smoothstep(0.01, 0.16, depth)) *
                    smoothstep(0.48, 0.94, eddy + 0.83 * waves.y);
                foam = saturate(foam + rapids * smoothstep(0.39, 0.88, eddy + 0.76 * waves.x));
                color = lerp(color, half3(0.82, 0.89, 0.92) * light, 0.71 * foam);
                return half4(Haze(color, i.world, i.fog), 1);
                #endif
            }
            ENDHLSL
        }

        Pass
        {
            Name "Channel depth"
            Tags { "LightMode"="DepthOnly" }
            ColorMask R
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex ChannelDepthVertex
            #pragma fragment ChannelDepthFragment
            WaterVaryings ChannelDepthVertex(ValleyInput v) { return ChannelVertex(v); }
            half ChannelDepthFragment(WaterVaryings i) : SV_Target { return i.clip.z; }
            ENDHLSL
        }

        Pass
        {
            Name "Channel normals"
            Tags { "LightMode"="DepthNormalsOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex ChannelNormalVertex
            #pragma fragment ChannelNormalFragment
            #pragma multi_compile_fragment _ _GBUFFER_NORMALS_OCT
            WaterVaryings ChannelNormalVertex(ValleyInput v) { return ChannelVertex(v); }
            half4 ChannelNormalFragment(WaterVaryings i) : SV_Target
            {
                float3 n = normalize(i.normal);
                #if defined(_GBUFFER_NORMALS_OCT)
                    return half4(PackFloat2To888(saturate(PackNormalOctQuadEncode(n) * 0.5 + 0.5)), 0);
                #else
                    return half4(n, 0);
                #endif
            }
            ENDHLSL
        }
    }
}
