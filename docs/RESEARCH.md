# Grass rendering research

Reviewed 27 December 2026 for Unreal Engine 5.8 and Unity 6 URP. These are design recommendations and comparison criteria. The [validation record](VALIDATION.md) covers what has actually run here.

## What informed this build

The most useful idea was to keep each root fixed as its mesh gets cheaper. Both renderers retain the same root positions at coarser levels. Unreal uses four prebuilt meshes per grass type. GPU Scene chooses detail per instance where available. Unity uses three GPU visibility lists and indirect draws. Neither path requires mesh-shader hardware.

Unreal widens the surviving leaves to compensate for lost area. The [paired masks](BENCHMARK.md) check whether that works in projection, including small regions where a global average can hide a gap. The field also reserves extra space around each mesh for bending. An early version that expanded only the material's displacement bounds left annular gaps at detail transitions on UE 5.8.

[Epic's foliage guide](https://dev.epicgames.com/documentation/unreal-engine/foliage-mode-in-unreal-engine?application_version=5.8) explains that the material must use the per-instance fade value. In 0.3.1 the opaque grass uses that value to contract the geometry. A separate morph moves surviving vertices onto the next mesh, with the wind anchored to the same root. Both are project-specific choices. The [fixed-camera sweeps](valley/continuity/README.md) measure the largest change anywhere in each transition, including before the switch. The moving riverbank check tests a different failure mode, a visible boundary between grass and bare terrain.

In the moving test the original hierarchical path could replace a clump after the camera stopped. The new path uses Unreal's [instanced scene proxy](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/FInstancedStaticMeshSceneProxy?application_version=5.8) and the primary [view](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/FSceneView?application_version=5.8). The shader matches each instance's screen-size test with its scaled bounds, the projection and the view's detail factor. A shared callback keeps that factor current when the player zooms. A hierarchy remains available for projects with GPU detail selection disabled.

Both implementations keep a short memory of contact. Unreal stores a decaying segment and Unity stores up to 16 contact samples. These choices bound the cost and let a trail close behind the player. They do not persist tracks across a landscape.

## Why the original field looked sparse

The first demo placed 12,000 independent clumps across 40 × 40 m. Each clump scattered 12 blade roots in a 28 cm square, scaled uniformly between 0.7 and 1.3. That gives 90 blades/m² on average. It also leaves large gaps.

For a point well inside the field, the square in which one clump can place roots has an expected area of 0.28² × 1.03 m², where 1.03 is the mean squared scale. With independent placement, the chance that **no** square covers that point is approximately `(1 − 0.28² × 1.03 / 1600)^12000 ≈ 55%`. This estimates potential root coverage. Bent blades, perspective and occlusion change what the camera sees.

Start with evenly distributed roots. At this count, one jittered center per equal-area square would give a spacing of about 36.5 cm. Spread roots across the cell, then introduce deliberate variation in lean, height, dryness and density over larger patches. Use the same patch signal to tint the ground so the grass and soil agree at the horizon.

## Keep the same meadow across detail levels

- **Stable placement.** Ubisoft’s [Anno 117 presentation, GDC 2026, slides 79–83](https://media.gdcvault.com/gdc2026/Slides/Scherzinger_Aaron_AllRaysLeadToRome.pdf#page=79) describes generating tuft data on the GPU, issuing an indirect draw per level of detail (LOD), and adding jittered samples while retaining existing positions at finer levels. Use the cell coordinate and persistent blade index as the seed. Compaction order can change between frames.
- **Preserve coverage.** Choose a representative subset dispersed across the patch. [Progressive multi-jittered sequences](https://graphics.pixar.com/library/ProgressiveMultiJitteredSampling/paper.pdf) provide one way to keep successive sample prefixes well distributed. Applying that sampling result to blade roots is an engineering inference. Reduce curve subdivisions first, then blade count. [AMD’s grass study](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-procedural_grass_rendering/) compensates by widening survivors and fading the marginal blade. Cap widening before blades become conspicuous strips. Verify the result from above and at eye height.
- **Respect screen resolution.** A face-on blade of width `w` at view depth `z` projects to roughly `w × renderHeight / (2 × z × tan(verticalFOV / 2))` pixels in perspective. Use the internal render resolution. At 1080p and 60° vertical FOV a 1 cm blade is already under one pixel wide beyond roughly 9.4 m. [Jahrmann and Wimmer, I3D 2017, §6](https://www.cg.tuwien.ac.at/research/publications/2017/JAHRMANN-2017-RRTG/JAHRMANN-2017-RRTG-draft.pdf) adjust the blade profile as it becomes subpixel. Also test fading fine highlights and blending distant normals toward the terrain as in [the Unity-Grass example](https://github.com/cainrademan/Unity-Grass).

## Shape, light and interaction

Anchor each root and bend the centerline. [Jahrmann and Wimmer](https://www.cg.tuwien.ac.at/research/publications/2017/JAHRMANN-2017-RRTG/) model wind, recovery and collisions with constraints on length and ground penetration. [AMD’s dense grass shader](https://github.com/GPUOpen-LibrariesAndSDKs/WorkGraphsMeshNodeSample/blob/main/meshNodeSample/shaders/densegrassmeshshader.hlsl) evaluates two wind poses, corrects their lengths, and derives a surface normal from the curve tangent and width direction. For close views, check that bending lowers the tip, the root stays fixed, and the normal follows the bend.

For a lingering trail, keep interaction history in a [world-space render texture](https://github.com/EricHu33/UnityGrassIndirectRenderingExample). A candidate recovery rule is to multiply displacement by `2^(−elapsedSeconds / halfLifeSeconds)` before applying new impulses. Test recovery at 30 and 120 fps over the same elapsed time and clear stale texels when moving the texture window.

Share the gust direction across neighboring roots and vary their stiffness. Preserve the apparent magnitude and speed of swaying at LOD boundaries. The latter test adapts the motion-distribution principle from [HPG 2026’s dynamic foliage work](https://highperformancegraphics.org/2026/_assets/slides/Dietger_slides.pdf), which studied animated vegetation in a path tracer. Its timings do not predict rasterized grass cost.

Darken sheltered roots and test both front and back lighting. Unreal’s [Two Sided Foliage](https://dev.epicgames.com/documentation/unreal-engine/shading-models-in-unreal-engine?application_version=5.8) uses subsurface color to control transmission. Check that bright tips still show shape against the sky and shadowed blades retain color.

## Engine-specific decisions

| Concern | Unreal 5.8 | Unity 6 URP |
| --- | --- | --- |
| Visibility | [HISM](https://dev.epicgames.com/documentation/unreal-engine/instanced-static-mesh-component-in-unreal-engine?application_version=5.8) can accelerate static instances but switches LOD in groups. Check cluster boundaries. [Distance fading](https://dev.epicgames.com/documentation/unreal-engine/foliage-mode-in-unreal-engine?application_version=5.8) needs material participation. | [RenderMeshIndirect](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/Graphics.RenderMeshIndirect.html) uses a single world bound for the submission. Cull smaller patches within it, expand bounds for maximum deformation and use [platform-specific argument layouts](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/GraphicsBuffer.IndirectDrawIndexedArgs.html). |
| Temporal stability | [Deformation velocities](https://dev.epicgames.com/documentation/unreal-engine/temporal-super-resolution-in-unreal-engine?application_version=5.8) can evaluate time-based motion twice. Supply changing interaction parameters through [Previous Frame Switch](https://dev.epicgames.com/documentation/unreal-engine/utility-material-expressions-in-unreal-engine?application_version=5.8) with their previous values. | A custom [MotionVectors pass](https://docs.unity3d.com/6000.0/Documentation/Manual/urp/features/motion-vectors-custom-shader.html) must reproduce deformation. Compare color, depth, shadow and velocity silhouettes during a slow pan. |
| Shadows | [Virtual shadow maps](https://dev.epicgames.com/documentation/unreal-engine/virtual-shadow-maps-in-unreal-engine?application_version=5.8) can lose cached pages under world-position offset. Fade expensive wind first and inspect cached pages. Keep the cheaper vertex transition active through the end of the visibility range. | A camera-frustum list omits off-screen casters. Use a conservative shadow list or document a receive-only mode. Check the ground just inside the frame under low sun. |

Treat [Unreal’s experimental vegetation editor](https://dev.epicgames.com/documentation/unreal-engine/procedural-vegetation-editor-in-unreal-engine?application_version=5.8) and [HPG 2025’s GPU work-graph tree generator](https://gpuopen.com/download/Real-Time_GPU_Tree_Generation.pdf#page=1) as separate architectures. They require their own integration and measurements. Epic specifically flags [aggregate geometry and masked overdraw](https://dev.epicgames.com/documentation/unreal-engine/working-with-naniteenabled-content?application_version=5.8) as risks.

## What to measure

Repeat a fixed camera path with the same exposure, coverage, shadow settings, antialiasing and internal resolution. Save a geometry-only coverage mask alongside lit views so matched ground color cannot hide missing blades. Include stationary wind, traversal through LOD boundaries and a view facing away. Record rebuild cost separately from median and p95 frame time. [Unreal’s frame, game, draw and GPU timings](https://dev.epicgames.com/documentation/unreal-engine/stat-commands-in-unreal-engine?application_version=5.8) answer different questions. [Unity 6000.0 lists its GPU Usage module as unsupported on macOS Metal](https://docs.unity3d.com/6000.0/Documentation/Manual/ProfilerGPU.html) and directs users to Xcode’s GPU debugger.

Keep comparisons local. [Ubisoft’s reported grass workload](https://media.gdcvault.com/gdc2026/Slides/Scherzinger_Aaron_AllRaysLeadToRome.pdf#page=83) used an elevated camera on an RTX 5070 Ti and omitted grass from shadow maps. Those choices limit how well the timing predicts performance at ground level on a Mac.
