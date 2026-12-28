Shader "GrassEngine/ValleyCloudSky"
{
    Properties
    {
        [NoScaleOffset] _CloudCells ("Cells", 3D) = "white" {}
        [NoScaleOffset] _CloudA ("Cloud keyframe A", 2D) = "black" {}
        [NoScaleOffset] _CloudB ("Cloud keyframe B", 2D) = "black" {}
    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "Queue"="Background" "RenderType"="Background" "PreviewType"="Skybox" }
        Cull Off
        ZWrite Off
        HLSLINCLUDE
        #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"
        #include "ValleyClouds.hlsl"
        #if defined(CLOUD_DIRECT_REFERENCE)
        #include "ValleyCloudTrace.hlsl"
        #endif
        #include "ValleyCloudProjection.hlsl"
        ENDHLSL
        Pass
        {
            Name "Clouds"
            HLSLPROGRAM
            #pragma target 4.5
            #pragma vertex CloudVertex
            #pragma fragment CloudFragment

            struct SkyVertex
            {
                float4 clip : SV_POSITION;
                float3 ray : TEXCOORD0;
            };

            SkyVertex CloudVertex(float3 direction : POSITION)
            {
                SkyVertex o;
                o.clip = TransformObjectToHClip(direction);
                o.ray = direction;
                return o;
            }

            float3 ClearAir(float3 eye, float3 ray)
            {
                float winter = step(2.5, _CloudAir.x);
                float haze = (abs(_CloudAir.y - 2) < .5 ? .23 : abs(_CloudAir.y - 6) < .5 ? .37 : 0);
                float3 zenith = lerp(float3(.014, .113, .276), float3(.087, .204, .387), winter);
                float3 horizon = lerp(float3(.77, .839, .857), float3(.74, .802, .84), winter);
                float storm = Kind() == 6 ? 1 : Kind() == 4 ? .48 : Kind() == 1 ? .21 : 0;
                zenith = lerp(zenith, float3(.036, .08, .097), storm);
                horizon = lerp(horizon, float3(.526, .602, .601), storm);
                float3 color = lerp(zenith, horizon, saturate(haze + (1 - haze) * exp(-5.5 * max(0, ray.y))));
                float mu = saturate(dot(ray, _CloudSun.xyz));
                float edge = 1 - mu;
                float3 direct = _CloudColor.rgb;
                color += direct * (.044 * exp(-6 * edge) + .083 * exp(-42 * edge));
                // Distant sheared ice. The projection stays continuous across
                // skybox faces. Only the nearest clouds need a volume march.
                float3 p = ray * float3(1.16, 5.7, 1.85) + eye * .011 - float3(_CloudCenter.w * .00027, 0, 0);
                float4 a = CloudNoise(p * .51);
                float4 b = CloudNoise(p * 1.45 + .23 * (a.rga - .5));
                float4 c = CloudNoise(p * 4.7 + .19 * (b.rbg - .5));
                float vapour = smoothstep(.51, .75, a.r * .53 + b.r * .29 + c.r * .18);
                color += vapour * (.19 + .15 * exp(-7 * abs(ray.y))) * float3(.92, .97, 1);
                // Preserve a narrow solar disc even without a camera tonemapper.
                float3 halo = direct * (.095 * exp(-165 * edge) + .29 * exp(-1470 * edge) +
                    1.7 * exp(-14500 * edge));
                float3 room = max(.0001, 1 - color);
                color += .9 * room * (1 - exp(-halo / room));
                return color + direct * 8 * smoothstep(.999976, .999989, mu);
            }

            half4 CloudFragment(SkyVertex i) : SV_Target
            {
                float3 ray = CloudLocal(normalize(i.ray));
                float3 eye = CloudLocal((_WorldSpaceCameraPos - _CloudCenter.xyz) * .001);
                #if defined(CLOUD_DIRECT_REFERENCE)
                float jitter = frac(52.982 * frac(dot(floor(i.clip.xy), float2(.06711056, .00583715))));
                float4 cloud = TraceCloud(eye, ray, jitter);
                #else
                float4 cloud = ReadCloud(eye, ray);
                #endif
                return half4((1 - cloud.a) * ClearAir(eye, ray) + cloud.rgb, 1);
            }
            ENDHLSL
        }
    }
}
