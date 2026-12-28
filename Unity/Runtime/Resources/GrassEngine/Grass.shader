Shader "GrassEngine/GeometricGrass"
{
    Properties
    {
        _RootColor ("Base", Color) = (0.135, 0.205, 0.058, 1)
        _TipColor ("New growth", Color) = (0.53, 0.65, 0.23, 1)
        _DryColor ("Dry tips", Color) = (0.77, 0.65, 0.34, 1)
        _Transmission ("Backlighting", Range(0, 1)) = 0.44
    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "RenderType"="Opaque" "Queue"="Geometry" }
        Cull Off
        ZWrite On

        HLSLINCLUDE
        #include "GrassGeometry.hlsl"
        ENDHLSL

        Pass
        {
            Name "Meadow Forward"
            Tags { "LightMode"="UniversalForwardOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex GrassVertex
            #pragma fragment GrassFragment
            #pragma multi_compile _ _MAIN_LIGHT_SHADOWS _MAIN_LIGHT_SHADOWS_CASCADE _MAIN_LIGHT_SHADOWS_SCREEN
            #pragma multi_compile_fragment _ _SHADOWS_SOFT _SHADOWS_SOFT_LOW _SHADOWS_SOFT_MEDIUM _SHADOWS_SOFT_HIGH
            #pragma multi_compile_fog

            struct LitBlade
            {
                float4 clip : SV_POSITION;
                float3 world : TEXCOORD0;
                half3 normal : TEXCOORD1;
                half3 soil : TEXCOORD2;
                half4 colorT : TEXCOORD3;
                half fog : TEXCOORD4;
            };

            LitBlade GrassVertex(Blade b)
            {
                Surface s = BuildBlade(b);
                LitBlade o;
                o.world = s.position;
                o.clip = TransformWorldToHClip(s.position);
                o.normal = s.bladeNormal;
                o.soil = s.soilNormal;
                half t = b.edgeT.y;
                half pigment = b.axisWidthPigment.w;
                half dry = saturate((0.49 - s.fertility) * 1.65 + (pigment - 0.5) * 0.5);
                half3 tip = lerp(_TipColor.rgb, _DryColor.rgb, dry);
                half3 albedo = lerp(_RootColor.rgb, tip, t * (1.6 - 0.6 * t) - s.tipCorrection);
                o.colorT = half4(albedo * (0.82 + 0.26 * pigment + 0.1 * s.fertility), t);
                o.fog = ComputeFogFactor(o.clip.z);
                return o;
            }

            half4 GrassFragment(LitBlade i, FRONT_FACE_TYPE front : FRONT_FACE_SEMANTIC) : SV_Target
            {
                half3 n = FoliageNormal(i.normal, i.soil, IS_FRONT_VFACE(front, true, false));
                Light sun = GetMainLight(TransformWorldToShadowCoord(i.world), i.world, half4(1, 1, 1, 1));
                half3 view = GetWorldSpaceNormalizeViewDir(i.world);
                half nl = dot(n, sun.direction);
                half wrapped = saturate(0.25 + 0.75 * nl);
                half glint = saturate(dot(-sun.direction, view));
                half through = saturate(-nl) * _Transmission * (0.48 + glint * glint) * i.colorT.a;
                half3 lit = sun.color * sun.distanceAttenuation * sun.shadowAttenuation *
                    (wrapped + through * half3(1.13, 1.05, 0.79));
                half occlusion = lerp(0.42, 1, i.colorT.a);
                half3 color = i.colorT.rgb * (SampleSH(n) + lit) * occlusion;
                return half4(MixFog(color, i.fog), 1);
            }
            ENDHLSL
        }

        Pass
        {
            Name "Meadow Depth"
            Tags { "LightMode"="DepthOnly" }
            ColorMask R
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex DepthVertex
            #pragma fragment DepthFragment
            float4 DepthVertex(Blade b) : SV_POSITION
            {
                return TransformWorldToHClip(BuildBlade(b).position);
            }
            half DepthFragment(float4 clip : SV_POSITION) : SV_Target { return clip.z; }
            ENDHLSL
        }

        Pass
        {
            Name "Meadow Normals"
            Tags { "LightMode"="DepthNormalsOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex NormalVertex
            #pragma fragment NormalFragment
            #pragma multi_compile_fragment _ _GBUFFER_NORMALS_OCT

            struct NormalBlade
            {
                float4 clip : SV_POSITION;
                half3 normal : TEXCOORD0;
                half3 soil : TEXCOORD1;
            };
            NormalBlade NormalVertex(Blade b)
            {
                Surface s = BuildBlade(b);
                NormalBlade o;
                o.clip = TransformWorldToHClip(s.position);
                o.normal = s.bladeNormal;
                o.soil = s.soilNormal;
                return o;
            }
            half4 NormalFragment(NormalBlade i, FRONT_FACE_TYPE front : FRONT_FACE_SEMANTIC) : SV_Target
            {
                float3 n = FoliageNormal(i.normal, i.soil, IS_FRONT_VFACE(front, true, false));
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
            Name "Meadow Shadow"
            Tags { "LightMode"="ShadowCaster" }
            ColorMask 0
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex ShadowVertex
            #pragma fragment ShadowFragment
            #pragma multi_compile_vertex _ _CASTING_PUNCTUAL_LIGHT_SHADOW

            float3 _LightDirection;
            float3 _LightPosition;

            float4 ShadowVertex(Blade b) : SV_POSITION
            {
                Surface s = BuildBlade(b);
                #if defined(_CASTING_PUNCTUAL_LIGHT_SHADOW)
                    float3 lightDir = normalize(_LightPosition - s.position);
                #else
                    float3 lightDir = _LightDirection;
                #endif
                float3 n = FoliageNormal(s.bladeNormal, s.soilNormal, dot(s.bladeNormal, lightDir) > 0);
                // A fixed normal offset can open a collapsed triangle back up.
                float3 biased = ApplyShadowBias(s.position, n, lightDir);
                float3 position = lerp(s.position, biased, s.shadowCoverage);
                return ApplyShadowClamping(TransformWorldToHClip(position));
            }
            half4 ShadowFragment() : SV_Target { return 0; }
            ENDHLSL
        }

        Pass
        {
            Name "Meadow Velocity"
            Tags { "LightMode"="MotionVectors" }
            ColorMask RG
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex VelocityVertex
            #pragma fragment VelocityFragment
            #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/MotionVectorsCommon.hlsl"

            struct VelocityBlade
            {
                float4 clip : SV_POSITION;
                float4 now : TEXCOORD0;
                float4 last : TEXCOORD1;
            };
            VelocityBlade VelocityVertex(Blade b)
            {
                Surface s = BuildBlade(b);
                float4 old = _PreviousMotion[s.id];
                float3 last = s.position;
                if (old.w == _PreviousTag)
                {
                    float ignored;
                    uint packed = _PreviousBlend[_Profile.w == 0 ? 0 : s.id];
                    last = s.base + ShapedPosition(b, s.yaw, s.height, old.xyz, packed, ignored);
                }
                VelocityBlade o;
                o.clip = TransformWorldToHClip(s.position);
                o.now = mul(_NonJitteredViewProjMatrix, float4(s.position, 1));
                o.last = mul(_PrevViewProjMatrix, float4(last, 1));
                return o;
            }
            half4 VelocityFragment(VelocityBlade i) : SV_Target
            {
                return half4(CalcNdcMotionVectorFromCsPositions(i.now, i.last), 0, 0);
            }
            ENDHLSL
        }
    }
}
