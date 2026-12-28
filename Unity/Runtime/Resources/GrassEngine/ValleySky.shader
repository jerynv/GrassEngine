Shader "GrassEngine/ValleySky"
{
    Properties
    {
        [NoScaleOffset] _Grain ("Grain", 2D) = "gray" {}
        _Season ("Season", Float) = 1
        _Gust ("Wind", Float) = 1
        _Climate ("Climate", Float) = 0
    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "Queue"="Background" "RenderType"="Background" "PreviewType"="Skybox" }
        Cull Off
        ZWrite Off
        HLSLINCLUDE
        #include "ValleyCommon.hlsl"
        ENDHLSL
        Pass
        {
            Name "Atmosphere"
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex AtmosphereVertex
            #pragma fragment AtmosphereFragment
            struct AtmosphereVaryings
            {
                float4 clip : SV_POSITION;
                float3 ray : TEXCOORD0;
            };
            AtmosphereVaryings AtmosphereVertex(float3 direction : POSITION)
            {
                AtmosphereVaryings o;
                o.clip = TransformObjectToHClip(direction);
                o.ray = direction;
                return o;
            }
            half4 AtmosphereFragment(AtmosphereVaryings i) : SV_Target
            {
                float3 ray = normalize(i.ray);
                float3 sun = GetMainLight().direction;
                float2 p = ray.xz / max(0.085, ray.y + 0.052) * 3.68 - _Time.y * float2(0.078, 0.023);
                half clouds = Grain(p) * 0.51 + Grain(p * 2.13) * 0.27 +
                    Grain(p * 4.65) * 0.15 + Grain(p * 10.14) * 0.07;
                half3 sky = SkyLight(ray, sun);
                half3 puff = lerp(half3(0.635, 0.73, 0.8), half3(1.05, 1.025, 0.987), smoothstep(0.51, 0.81, clouds));
                sky = lerp(sky, puff, smoothstep(0.498, 0.705, clouds) * smoothstep(0.022, 0.19, ray.y));
                return half4(sky, 1);
            }
            ENDHLSL
        }
    }
}
