// Inputs are constant per clump except phase and the current/parent UVs.
// Dryness is already stored per instance. This permutation keeps coincident
// leaves in neighbouring copies from changing width on the same frame.
float timeBias = frac(Leaf.y + 41.7*Dry);
// A whole blade shares its timing. A tuft thus thins in small increments
// without temporally random pixels or a step in its shadow silhouette.
float visible = smoothstep(0.022 + 0.157*timeBias, 0.689 + 0.243*timeBias, Fade);
// Ease out size more slowly than coverage (projected area scales as size^2).
float size = visible * (1.82 - 0.82*visible);
// The final mesh has no successor. All its vertices can skip the
// projection, bounds lookup and mesh handoff as a group.
[branch] if (Next.y == 0.0 || Radius <= 0.001 || size == 0.0)
    return float4(BladeUV, 0.0, size);

float projection = max(abs(ResolvedView.ViewToClip[0][0]), abs(ResolvedView.ViewToClip[1][1]));
float ratio;
#if USE_INSTANCE_CULLING && !IS_NANITE_PASS
// Match UE's screen-size test with this tuft's scaled box and current view.
[branch] if (GpuFactor > 0.0)
{
    float3 extent = Parameters.SceneData.InstanceData.LocalBoundsExtent;
    float3 scale = Parameters.SceneData.InstanceData.NonUniformScale.xyz;
    ratio = length(InstanceVector)*Next.y*GpuFactor / max(0.001, length(extent*scale)*projection);
}
else
#endif
{
    // HISM selects geometry from two trailing camera samples. Blend
    // those same origins continuously through the handoff. During motion the
    // current eye can enter the detailed range before the old mesh is retired.
    float3 history = 0;
#if USE_DITHERED_LOD_TRANSITION && (USE_INSTANCING || USE_INSTANCE_CULLING) && !IS_NANITE_PASS
    #if IS_INSTANCED_STATIC_MESH_VF
        float4 first = InstancedVFLooseParameters.InstancingTranslatedWorldViewOriginZero;
        float4 last = InstancedVFLooseParameters.InstancingTranslatedWorldViewOriginOne;
        history = first.xyz * first.w + last.xyz * last.w;
    #elif USE_INSTANCE_CULLING && VF_SUPPORTS_SPEEDTREE_WIND
        float4 first = LocalVF.InstancingTranslatedWorldViewOriginZero;
        float4 last = LocalVF.InstancingTranslatedWorldViewOriginOne;
        history = first.xyz * first.w + last.xyz * last.w;
    #endif
#endif
    ratio = length(InstanceVector-history)*Next.y / max(0.001, Radius*projection);
}
float phase = timeBias - 0.5;
// Keep the first curved ribbons at full width longer under a close
// overhead camera. The coarser levels have more room to change shape.
float start = (Next.y > 0.15 ? 0.66 : 0.52) + 0.068*phase;
float amount = smoothstep(start, 0.906 + 0.06*phase, ratio);
#if SHADOW_DEPTH_SHADER
// In the last shadow-casting mesh, fade to the diffuse ground shade
// before its replacement stops submitting blades to the shadow map.
if (Next.y<0.05) size *= 1.0 - smoothstep(.48+.045*phase,.91+.06*phase,ratio);
#endif
return float4(lerp(BladeUV, ParentUV, amount), amount, size);
