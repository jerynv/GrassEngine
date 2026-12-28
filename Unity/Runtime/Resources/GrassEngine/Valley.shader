Shader "GrassEngine/ValleySurface"
{
    Properties
    {
        [NoScaleOffset] _Leaves ("Branch sprays", 2D) = "white" {}
        [NoScaleOffset] _Grain ("Grain", 2D) = "gray" {}
        _Season ("Season", Float) = 1
        _Gust ("Wind", Float) = 1
        _Climate ("Climate", Float) = 0
        [HideInInspector] _CoverRange ("Inverse grass distance", Float) = 0
    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "RenderType"="Opaque" "Queue"="Geometry" }
        Cull Off
        ZWrite On

        HLSLINCLUDE
        #include "ValleyCommon.hlsl"
        #if defined(LOD_FADE_CROSSFADE)
            #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/LODCrossFade.hlsl"
        #endif
        TEXTURE2D(_Leaves);
        SAMPLER(sampler_Leaves);

        struct SurfaceDataVaryings
        {
            float4 clip : SV_POSITION;
            float3 world : TEXCOORD0;
            half3 normal : TEXCOORD1;
            half4 pigment : TEXCOORD2;
            float2 uv : TEXCOORD3;
            half fog : TEXCOORD4;
            half cover : TEXCOORD5;
        };

        bool Evergreen(half kind)
        {
            return abs(kind - 6) < 0.5 || abs(kind - 8) < 0.5;
        }

        float3 Sway(ValleyInput v, float seconds)
        {
            float3 p = TransformObjectToWorld(v.positionOS);
            float kind = round(v.pigment.a * 255);
            #if defined(VALLEY_LEAVES)
                // A whole card has one family. Collapse leafless crowns before rasterization.
                if (_Season > 2.5 && !Evergreen(kind)) return 0;
            #else
                if ((_Season > 1.5 && kind == 20) || (_Season > 2.5 && kind == 14)) return 0;
            #endif
            if (v.data.z > 0)
            {
                float front = dot(p.xz, float2(0.352, 0.123)) - seconds * 1.32;
                float gust = sin(front) * 0.62 + sin(front * 2.14 + p.y * 1.17) * 0.26;
                float flutter = sin(p.z * 2.35 + p.x * 1.97 + seconds * 5.8) * 0.12;
                p.xz += float2(gust + flutter, gust * 0.35 - flutter) * (v.data.z * _Gust);
            }
            return p;
        }

        SurfaceDataVaryings SurfaceVertex(ValleyInput v)
        {
            SurfaceDataVaryings o;
            o.world = Sway(v, _Time.y);
            o.clip = TransformWorldToHClip(o.world);
            o.normal = TransformObjectToWorldNormal(v.normalOS);
            o.uv = v.data.xy;
            o.cover = saturate(-v.data.z);
            o.pigment = half4(v.pigment.rgb, round(v.pigment.a * 255));
            o.fog = ComputeFogFactor(o.clip.z);
            return o;
        }

        half4 Cutout(float2 uv, half kind, float4 raster)
        {
            #if defined(LOD_FADE_CROSSFADE)
                LODFadeCrossFade(raster);
            #endif
            #if defined(VALLEY_LEAVES)
                half4 texel = SAMPLE_TEXTURE2D(_Leaves, sampler_Leaves, uv);
                texel.rgb /= max(0.001, texel.a);
                half shed = Evergreen(kind) ? 0 : _Season < 0.5 ? 0.115 :
                    _Season < 1.5 ? 0 : _Season < 2.5 ? 0.255 : 1.1;
                clip(min(texel.a - 0.337, texel.b - shed));
                return texel;
            #else
                return 1;
            #endif
        }
        ENDHLSL

        Pass
        {
            Name "Valley Forward"
            Tags { "LightMode"="UniversalForwardOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex SurfaceVertex
            #pragma fragment SurfaceFragment
            #pragma multi_compile_local _ VALLEY_LEAVES
            #pragma multi_compile_fragment _ LOD_FADE_CROSSFADE
            #pragma multi_compile _ _MAIN_LIGHT_SHADOWS _MAIN_LIGHT_SHADOWS_CASCADE _MAIN_LIGHT_SHADOWS_SCREEN
            #pragma multi_compile_fragment _ _SHADOWS_SOFT _SHADOWS_SOFT_LOW _SHADOWS_SOFT_MEDIUM _SHADOWS_SOFT_HIGH
            #pragma multi_compile_fog

            half4 SurfaceFragment(SurfaceDataVaryings i) : SV_Target
            {
                half kind = i.pigment.a;
                half3 n = normalize(i.normal);
                half3 color = i.pigment.rgb;
                half translucent = 0;
                half4 texel = Cutout(i.uv, kind, i.clip);
                #if defined(VALLEY_LEAVES)
                    if (Evergreen(kind))
                    {
                        // Needles stay on the tree, with frost on upward-facing boughs.
                        if (_Season > 2.5)
                            color = lerp(color, half3(0.84, 0.9, 0.956), smoothstep(0.48, 0.95, n.y * texel.r));
                    }
                    else if (_Season < 0.5)
                        color = lerp(color, half3(0.62, 0.788, 0.238), 0.5 * texel.g);
                    else if (_Season > 1.5)
                    {
                        half3 oak = lerp(half3(0.59, 0.162, 0.038), half3(0.91, 0.49, 0.093), texel.g);
                        half3 gold = lerp(half3(0.766, 0.451, 0.07), half3(0.889, 0.716, 0.224), texel.g);
                        if (kind > 6.5 && kind < 7.5) gold = lerp(gold, color, 0.49);
                        if (abs(kind - 9) < 0.5) oak = lerp(half3(0.53, 0.058, 0.027), half3(0.91, 0.24, 0.054), texel.g);
                        color = (kind < 4.5 || (kind > 7.5 && abs(kind - 10) > 0.5) ? oak : gold) * (0.46 + color.g);
                    }
                    color *= 0.56 + texel.r * 0.715;
                    translucent = 0.58;
                #else
                    if (kind > 1.5 && kind < 3.5)
                    {
                        float2 grain = i.uv * float2(21, 3.5);
                        half cracks = Grain(grain) * 0.64 + Grain(grain * 3.8) * 0.36;
                        half scars = Grain(i.uv * float2(4.7, 44));
                        color *= 0.52 + 0.92 * cracks;
                        if (kind > 2.5) color *= 1 - 0.82 * smoothstep(0.69, 0.85, scars);
                    }
                    else if (kind > 13.5 && kind < 21)
                    {
                        if (_Season > 1.5 && kind < 15.5)
                            color = lerp(color, half3(0.627, 0.489, 0.259), 0.82);
                        translucent = 0.34;
                    }
                    else
                    {
                        float2 uv = i.world.xz + i.world.y * float2(0.581, -0.704);
                        half grain = Grain(uv * 5.4) * 0.47 + Grain(uv * 27.1) * 0.33 + Grain(uv * 82) * 0.2;
                        color *= 0.585 + 0.81 * grain;
                        if (kind < 0.5 && i.uv.y > 0.74)
                        {
                            if (_Climate > 2.5 && _Climate < 5.5) color *= half3(1.12, 1.01, 0.96);
                            if (_Season < 0.5) color *= half3(0.97, 1.12, 0.98);
                            else if (_Season > 1.5) color *= half3(1.29, 0.93, 0.93);
                        }
                        if (_Season > 2.5)
                        {
                            half snow = smoothstep(0.62, 1.02, n.y + 0.18 * (grain - 0.5));
                            if (kind < 0.5) snow *= smoothstep(0.06, 0.89, i.uv.y);
                            color = lerp(color, half3(0.894, 0.925, 0.955), snow);
                        }
                        if (i.cover > 0)
                        {
                            // Match the disappearing geometric cover with stationary, seeded
                            // colour on the actual meadow footprint. Reuse soil grain and light.
                            half range = distance(i.world, _WorldSpaceCameraPos) * _CoverRange;
                            half weight = i.cover * smoothstep(0.44, 0.91, range);
                            half3 straw = _Season > 2.5 ? half3(0.64, 0.59, 0.48) :
                                _Season > 1.5 ? half3(0.516, 0.396, 0.161) :
                                _Season < 0.5 ? half3(0.352, 0.483, 0.145) : half3(0.338, 0.411, 0.132);
                            color = lerp(color, straw * (0.79 + 0.42 * grain), weight * (0.62 - 0.34 * grain));
                        }
                    }
                #endif

                Light sun = GetMainLight(TransformWorldToShadowCoord(i.world), i.world, half4(1, 1, 1, 1));
                half3 eye = GetWorldSpaceNormalizeViewDir(i.world);
                half facing = dot(n, sun.direction);
                half wrap = 0.09 + translucent * 0.36;
                half diffuse = saturate(wrap + (1 - wrap) * facing);
                half back = saturate(dot(eye, -sun.direction));
                half through = translucent * (0.14 + 0.86 * back * back) * saturate(0.5 - facing);
                half3 key = sun.color * sun.distanceAttenuation * sun.shadowAttenuation *
                    (diffuse + through * half3(1.17, 1.09, 0.71));
                half3 lit = color * color * (key + SampleSH(n));
                return half4(Haze(lit, i.world, i.fog), 1);
            }
            ENDHLSL
        }

        Pass
        {
            Name "Valley Depth"
            Tags { "LightMode"="DepthOnly" }
            ColorMask R
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex SurfaceDepthVertex
            #pragma fragment SurfaceDepthFragment
            #pragma multi_compile_local _ VALLEY_LEAVES
            #pragma multi_compile_fragment _ LOD_FADE_CROSSFADE
            SurfaceDataVaryings SurfaceDepthVertex(ValleyInput v) { return SurfaceVertex(v); }
            half SurfaceDepthFragment(SurfaceDataVaryings i) : SV_Target
            {
                Cutout(i.uv, i.pigment.a, i.clip);
                return i.clip.z;
            }
            ENDHLSL
        }

        Pass
        {
            Name "Valley Normals"
            Tags { "LightMode"="DepthNormalsOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex SurfaceNormalVertex
            #pragma fragment SurfaceNormalFragment
            #pragma multi_compile_local _ VALLEY_LEAVES
            #pragma multi_compile_fragment _ LOD_FADE_CROSSFADE
            #pragma multi_compile_fragment _ _GBUFFER_NORMALS_OCT
            SurfaceDataVaryings SurfaceNormalVertex(ValleyInput v) { return SurfaceVertex(v); }
            half4 SurfaceNormalFragment(SurfaceDataVaryings i) : SV_Target
            {
                Cutout(i.uv, i.pigment.a, i.clip);
                float3 n = normalize(i.normal);
                #if defined(_GBUFFER_NORMALS_OCT)
                    return half4(PackFloat2To888(saturate(PackNormalOctQuadEncode(n) * 0.5 + 0.5)), 0);
                #else
                    return half4(n, 0);
                #endif
            }
            ENDHLSL
        }

        Pass
        {
            Name "Valley Shadow"
            Tags { "LightMode"="ShadowCaster" }
            ColorMask 0
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex SurfaceShadowVertex
            #pragma fragment SurfaceShadowFragment
            #pragma multi_compile_local _ VALLEY_LEAVES
            #pragma multi_compile_fragment _ LOD_FADE_CROSSFADE
            #pragma multi_compile_vertex _ _CASTING_PUNCTUAL_LIGHT_SHADOW

            float3 _LightDirection;
            float3 _LightPosition;

            SurfaceDataVaryings SurfaceShadowVertex(ValleyInput v)
            {
                SurfaceDataVaryings o = SurfaceVertex(v);
                #if defined(_CASTING_PUNCTUAL_LIGHT_SHADOW)
                    float3 direction = normalize(_LightPosition - o.world);
                #else
                    float3 direction = _LightDirection;
                #endif
                o.clip = ApplyShadowClamping(TransformWorldToHClip(ApplyShadowBias(o.world, o.normal, direction)));
                return o;
            }
            half SurfaceShadowFragment(SurfaceDataVaryings i) : SV_Target
            {
                Cutout(i.uv, i.pigment.a, i.clip);
                return 0;
            }
            ENDHLSL
        }

        Pass
        {
            Name "Valley Velocity"
            Tags { "LightMode"="MotionVectors" }
            ColorMask RG
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex SurfaceVelocityVertex
            #pragma fragment SurfaceVelocityFragment
            #pragma multi_compile_local _ VALLEY_LEAVES
            #pragma multi_compile_fragment _ LOD_FADE_CROSSFADE
            #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/MotionVectorsCommon.hlsl"

            struct MovingSurface
            {
                float4 clip : SV_POSITION;
                float4 now : TEXCOORD0;
                float4 last : TEXCOORD1;
                float3 leaf : TEXCOORD2;
            };
            MovingSurface SurfaceVelocityVertex(ValleyInput v)
            {
                MovingSurface o;
                float3 current = Sway(v, _Time.y);
                float3 previous = Sway(v, _Time.y - unity_DeltaTime.x);
                o.clip = TransformWorldToHClip(current);
                o.now = mul(_NonJitteredViewProjMatrix, float4(current, 1));
                o.last = mul(_PrevViewProjMatrix, float4(previous, 1));
                o.leaf = float3(v.data.xy, round(v.pigment.a * 255));
                return o;
            }
            half4 SurfaceVelocityFragment(MovingSurface i) : SV_Target
            {
                Cutout(i.leaf.xy, i.leaf.z, i.clip);
                return half4(CalcNdcMotionVectorFromCsPositions(i.now, i.last), 0, 0);
            }
            ENDHLSL
        }
    }
}
