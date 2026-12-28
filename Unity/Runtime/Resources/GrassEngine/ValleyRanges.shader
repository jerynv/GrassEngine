Shader "GrassEngine/ValleyRanges"
{
    Properties
    {
        [NoScaleOffset] _Grain ("Grain", 2D) = "gray" {}
        [NoScaleOffset] _Strata ("Bedrock", 2D) = "gray" {}
        _Season ("Season", Float) = 1
        _Gust ("Wind", Float) = 1
        _Climate ("Climate", Float) = 0
        [HideInInspector] _CoverRange ("Inverse grass distance", Float) = 0
    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "RenderType"="Opaque" "Queue"="Geometry" }
        Cull Back
        ZWrite On

        HLSLINCLUDE
        #include "ValleyCommon.hlsl"
        TEXTURE2D(_Strata);
        SAMPLER(sampler_Strata);

        half3 Crown(float2 uv)
        {
            half4 texel = SAMPLE_TEXTURE2D(_Strata, sampler_Strata, uv);
            clip(texel.a - 0.32);
            return texel.rgb / max(0.001, texel.a);
        }

        struct RangeVaryings
        {
            float4 clip : SV_POSITION;
            float3 localPosition : TEXCOORD0;
            half3 normal : TEXCOORD1;
            half4 pigment : TEXCOORD2;
            half4 exposure : TEXCOORD3;
        };
        ENDHLSL

        Pass
        {
            Name "Mountain ranges"
            Tags { "LightMode"="UniversalForwardOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma multi_compile_local _ VALLEY_WOODS
            #pragma vertex RangeVertex
            #pragma fragment RangeFragment
            #pragma multi_compile_fog

            RangeVaryings RangeVertex(ValleyInput v)
            {
                RangeVaryings o;
                float3 world = TransformObjectToWorld(v.positionOS);
                o.clip = TransformWorldToHClip(world);
                o.localPosition = v.positionOS;
                o.normal = TransformObjectToWorldNormal(v.normalOS);
                // The bank uses negative values for grass. Positive values mark conifer cover.
                o.pigment = half4(v.pigment.rgb, v.data.z);

                // Average an exponentially thinning layer along the view ray. Keep
                // bank mist near the river and a much thinner veil above the snowline.
                float h0 = _WorldSpaceCameraPos.y - GetObjectToWorldMatrix()._m13;
                float h1 = v.positionOS.y;
                float delta = (h1 - h0) / 375;
                float mean = exp2(-max(-1.0, h0 / 375));
                if (abs(delta) > 0.001)
                    mean = (mean - exp2(-h1 / 375)) * (1.442695 / delta);
                float d = max(0.0, distance(world, _WorldSpaceCameraPos) - 38);
                float climate = _Climate < 0.5 ? 1.27 : _Climate < 1.5 ? 1.0 :
                    _Climate < 2.5 ? 1.8 : abs(_Climate - 6) < 0.5 ? 3.07 : 0.94;
                float opticalDepth = ((min(85, d) * 0.00247 + d * 0.000185) * saturate(mean) +
                    d * 0.000018 + max(0, d - 6800) * 0.000132) * climate;
                o.exposure = half4(v.data.xy, 1 - exp2(-opticalDepth), ComputeFogFactor(o.clip.z));
                return o;
            }

            half4 RangeFragment(RangeVaryings i) : SV_Target
            {
                #if defined(VALLEY_WOODS)
                    half3 needles = Crown(i.exposure.xy);
                    half3 pigment = i.pigment.rgb;
                    if (_Season > 2.5)
                        pigment = lerp(pigment, half3(0.67, 0.74, 0.80), smoothstep(0.39, 0.77, needles.b));
                    half3 normal = normalize(i.normal + half3(needles.g - 0.5, needles.r - 0.45, 0.0));
                    Light light = GetMainLight();
                    half3 pine = pigment * pigment * (0.47 + 1.28 * needles.r) *
                        (SampleSH(normal) + light.color * saturate(dot(normal, light.direction) + 0.19));
                    half3 air = _Season > 2.5 ? half3(0.574, 0.676, 0.772) : half3(0.36, 0.514, 0.667);
                    return half4(MixFog(lerp(pine, air, i.exposure.z), i.exposure.w), 1);
                #else
                half3 n = normalize(i.normal);
                float bank = max(abs(i.localPosition.x), abs(i.localPosition.z)) - 96;
                half slope = saturate(i.exposure.y) * smoothstep(13, 21, bank);
                half hollow = i.exposure.x;
                half summit = smoothstep(180, 1200, i.localPosition.y);
                float3 p = i.localPosition;
                // Project from the valley centre. The rock pattern stays fixed when
                // the camera moves and gullies retain their detail along steep faces.
                float radial = rsqrt(dot(p.xz, p.xz));
                float3 unit = p * radial;
                float2 strata = float2(unit.x + 0.13 * unit.z, unit.y + 0.07 * unit.x);
                float2 crosscut = float2(unit.z - 0.28 * unit.x, unit.y + 0.13 * unit.z);
                half4 a = SAMPLE_TEXTURE2D(_Strata, sampler_Strata, strata * float2(3.8, 2.7));
                half4 b = SAMPLE_TEXTURE2D(_Strata, sampler_Strata, crosscut * float2(4.5, 3.3));
                // A diagonal diamond projection keeps fine strata from stretching
                // on slopes where one of the two larger projections flattens.
                float2 diagonal = float2(p.x + p.z, p.x - p.z);
                float u = diagonal.x / (abs(diagonal.x) + abs(diagonal.y));
                float2 bedding = float2(u * 17.3, unit.y * 8.6 + unit.x * 1.4 + unit.z * 0.66);
                half4 c = SAMPLE_TEXTURE2D(_Strata, sampler_Strata, bedding);
                half4 grain = lerp(a, b, abs(unit.x)) * 0.56 + c * 0.44 - 0.5;
                half3 relief = half3(1.3 * (a.r + 0.61 * c.r - 0.805), grain.g * 2.9,
                    1.3 * (b.r + 0.61 * c.g - 0.805));
                half3 face = normalize(n + relief * (0.09 + 1.38 * slope));
                half3 albedo = i.pigment.rgb * (1.13 + grain.b * 1.93 - grain.a * 0.73);
                half striation = smoothstep(0.31, 0.78, c.b + 0.24 * grain.a);
                albedo *= lerp(half3(0.78, 0.84, 0.92), half3(1.13, 1.08, 1.03), striation);
                half crest = smoothstep(0.34, 0.75, slope);
                half treeShade = saturate(i.pigment.a);
                half4 cover = SAMPLE_TEXTURE2D(_Strata, sampler_Strata, p.xz / 77);
                half fine = Grain(1.28 * (p.xz + p.y * float2(0.68, -0.45)));
                half stands = saturate(0.61 + 0.72 * grain.b + 1.4 * (cover.b - 0.5));
                albedo = lerp(albedo, lerp(half3(0.081, 0.134, 0.119), half3(0.23, 0.28, 0.159),
                    stands) * (0.56 + 0.94 * cover.r) * (0.65 + 0.79 * fine), 0.82 * (1 - crest));
                albedo *= 1 - 0.24 * treeShade;
                half winter = step(2.5, _Season);
                if (_Season > 1.5) albedo *= lerp(half3(1.36, 0.97, 0.83), 1, slope);
                if (_Season < 0.5) albedo *= lerp(half3(0.95, 1.18, 0.99), 1, slope);

                // Powder collects on ledges and in protected hollows. Broken ribs and
                // steep exposed rock stay visible even when the basin is snowed in.
                half catchment = saturate(0.22 + hollow * 0.59 + grain.a * 1.15 - grain.b * 1.51);
                half retention = 0.74 * face.y + 0.26 * n.y + 0.34 * catchment - grain.b * 0.93;
                float snowLine = _Season < 0.5 ? 840 : _Season < 1.5 ? 1240 : _Season < 2.5 ? 1220 : -500;
                if (abs(_Climate - 7) < 0.5) snowLine += (1 - winter) * 830;
                float balance = i.localPosition.y - snowLine - 295 * face.z + 665 * (catchment - 0.25) - 643 * grain.b;
                half snow = smoothstep(-113, 91, balance) * smoothstep(0.346, 0.586, retention);
                snow *= 1 - (1 - summit) * winter * saturate(0.19 + treeShade * 0.35 - fine * 0.22);
                albedo = lerp(albedo, half3(0.91, 0.954, 1.0) * (0.97 + 0.18 * grain.b) * (1 - 0.37 * treeShade), snow);

                Light sun = GetMainLight();
                half direct = saturate(0.056 + dot(face, sun.direction));
                half3 ambient = SampleSH(n) * half3(0.78, 0.89, 1.04) * (1 - 0.46 * saturate(hollow));
                half3 color = albedo * albedo * (ambient + sun.color * sun.distanceAttenuation * direct);
                half3 veil = lerp(half3(0.32, 0.485, 0.641), half3(0.22, 0.403, 0.61), summit);
                veil = lerp(veil, half3(0.677, 0.752, 0.822), 0.68 * winter);
                half3 lit = MixFog(lerp(color, veil, i.exposure.z), i.exposure.w);
                if (bank < 18)
                {
                    float3 world = TransformObjectToWorld(p);
                    half3 soil = ValleySoil(i.pigment.rgb, n, world, 0, i.exposure.y, saturate(-i.pigment.a));
                    half3 shaded = soil * soil * (SampleSH(n) + sun.color * sun.distanceAttenuation *
                        saturate(0.09 + 0.91 * dot(n, sun.direction)));
                    lit = lerp(Haze(shaded, world, i.exposure.w), lit, smoothstep(0, 18, bank));
                }
                return half4(lit, 1);
                #endif
            }
            ENDHLSL
        }
        Pass
        {
            Name "Mountain depth"
            Tags { "LightMode"="DepthOnly" }
            ColorMask R
            HLSLPROGRAM
            #pragma target 4.5
            #pragma multi_compile_local _ VALLEY_WOODS
            #pragma vertex RangeDepthVertex
            #pragma fragment RangeDepthFragment
            struct RidgeDepth { float4 clip : SV_POSITION; float2 uv : TEXCOORD0; };
            RidgeDepth RangeDepthVertex(ValleyInput v)
            {
                RidgeDepth o;
                o.clip = TransformObjectToHClip(v.positionOS);
                o.uv = v.data.xy;
                return o;
            }
            half RangeDepthFragment(RidgeDepth i) : SV_Target
            {
                #if defined(VALLEY_WOODS)
                    Crown(i.uv);
                #endif
                return i.clip.z;
            }
            ENDHLSL
        }
        Pass
        {
            Name "Mountain normals"
            Tags { "LightMode"="DepthNormalsOnly" }
            HLSLPROGRAM
            #pragma target 4.5
            #pragma multi_compile_local _ VALLEY_WOODS
            #pragma vertex RangeNormalVertex
            #pragma fragment RangeNormalFragment
            #pragma multi_compile_fragment _ _GBUFFER_NORMALS_OCT
            struct RidgeNormal { float4 clip : SV_POSITION; half3 normal : TEXCOORD0; float2 uv : TEXCOORD1; };
            RidgeNormal RangeNormalVertex(ValleyInput v)
            {
                RidgeNormal o;
                o.clip = TransformObjectToHClip(v.positionOS);
                o.normal = TransformObjectToWorldNormal(v.normalOS);
                o.uv = v.data.xy;
                return o;
            }
            half4 RangeNormalFragment(RidgeNormal i) : SV_Target
            {
                #if defined(VALLEY_WOODS)
                    Crown(i.uv);
                #endif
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
