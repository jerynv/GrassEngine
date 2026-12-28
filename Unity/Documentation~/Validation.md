# Meadow validation on 27 December 2026

Version 0.3.1 ran on an Apple M5 Pro through standalone Metal probes. Unity Editor was unavailable. Import, ShaderLab parsing, actual URP pass scheduling, resource loading and final appearance in a Unity project require engine-level verification. The [river valley checks](RiverValley.md#validation) use a separate scene.

![Rolling meadow from the standalone Metal probe](landscape.png)

The rolling capture uses the [sample heightmap](../Samples~/Meadow/MeadowLandscape.cs), package scatter and mesh builders, and actual compute and forward shader entry points. The probe supplies view matrices, warm directional light, ambient spherical harmonics and a separate sky and soil shader. The camera is 1.05 m above the terrain, pitched down 8.4 degrees. At 1280 × 720 with 4× MSAA, the frame contains 47,880 visible tufts and 919,020 grass triangles. It excludes shadow maps, fog and temporal postprocessing. [Contact at the same instant](landscape-contact.png) shows a single pressure point.

## Crossing a detail boundary

Compare the winter ridge [with the hard switch](winter-ridge-hard.png) and [with gradual transitions](winter-ridge-smooth.png). The first image uses the compatibility kernel, fixed blade profiles and no distant ground tint. The second uses the default renderer. Both use seed 1337, the same camera, 20,852 selected tufts and the same wind time. These are controlled comparisons made by one version of the probe.

The [transition probe](../Tests~/Metal/TransitionProbe.mm) isolates a single bent tuft in the package’s forward shader. It magnifies the two meshes to 512 × 512 at 4× MSAA and switches between them at a fixed pose, wind and pressure. It repeats the comparison at four rotations. The following values are the sum of absolute differences in resolved alpha divided by the total alpha of the incoming mesh. Missing and extra pixels both count, so this ratio can exceed 100%. It measures change in painted area at the switch, independent of normal camera movement.

| Grass switch | Hard switch | Gradual transition |
| --- | ---: | ---: |
| Near to mid | 94.665% | 0.237% |
| Mid to far | 172.334% | 0.013% |

The [raw checks](transition-checks.txt) also record colour differences. RGB uses the sum of channel differences divided by three times the incoming alpha sum in the same 8-bit range. The tests exercise these cases.

- A synthetic 81.92 m sweep runs 16,384 samples at 5 mm spacing through the actual compute kernel. Perspective crosses both thresholds. The orthographic camera keeps projected height constant. Repeating the sweep with different wind time and frame tag gives identical shape bits. Each root belongs to at most one visible list.
- Both visible and shadow strength reach zero before culling. Actual forward and shadow caster stages produce no covered samples at zero strength, including a stress case with 28 mm of normal bias.
- With stationary camera and wind, valid changes in detail or range produce motion vectors. Identical state and stale history each produce zero motion.

These cases check switches and endpoints. Thin, moving grass can still alias. Wind, lighting and camera changes in a complete frame affect what viewers see.

## Matched GPU comparison

The timing fixture uses the flat 48 × 48 m field, a steeper camera looking across the blades, 1280 × 720 at one sample per pixel and a solid clear colour. Every frame includes patch rejection, indirect tuft dispatch, visibility counters, wind, shape calculation and the grass colour and depth draw. It omits engine work, presentation, sample sky and ground, shadow maps and post effects. These times do not predict Unity frame rate.

| Setting | Visible tufts | Grass triangles | GPU time for each trial, p50 | GPU time for each trial, p95 |
| --- | ---: | ---: | --- | --- |
| Near mesh at all distances | 46,318 | 3,890,712 | 2.119 / 1.810 / 1.717 ms | 2.294 / 2.201 / 1.842 ms |
| Projected LOD | 46,318 | 965,492 | 1.043 / 0.881 / 0.851 ms | 1.126 / 1.051 / 0.895 ms |

Three trials each discard 120 warmup frames and measure 360 pairs. A pair holds the wind time fixed, then the next pair reverses draw order. The probe checks indirect counts for every timed frame. Projected LOD reduced the triangle count by 75.2% and was faster in 1,080 of 1,080 pairs. The median per-pair ratios of LOD time to full-detail time were 0.491, 0.495 and 0.495. See the [per-pair CSV](paired.csv) and [per-trial statistics](paired-summary.json). Compare [forced near detail](full-msaa.png) and [projected LOD](lod-msaa.png), captured at the same time with 4× MSAA for inspection.

Both treatments use this version’s renderer. The timing experiment measures the benefit of LOD, and cannot establish a speedup over an older package. Absolute times vary with power state and GPU load. Earlier measurements remain available in the [separate runs](timings.txt), [initial paired summaries](paired.txt), [earlier CSV](paired-030.csv) and [earlier summary](paired-summary-030.json).

## Other checks

- Roslyn compiled the runtime and both samples as separate assemblies in C# 9 with .NET Standard 2.1 references and warnings treated as errors. The [Unity 6000.0.85 module references](https://nuget.bepinex.dev/v3/package/unityengine.modules/6000.0.85/unityengine.modules.6000.0.85.nupkg) were compile inputs only.
- [MeadowChecks](../Tests~/MeadowChecks.cs) checked deterministic scatter, patch bounds, partial rows, masks, slope and hole rejection, retained roots and tips, bent edge correspondence under pressure, tip colour, buffer strides and allocation limits. The original eleven binary fixtures remained identical. Three new static buffers describe the coarser edges.
- DXC compiled three kernels and 19 grass graphics stages or variants against [URP 17.0.3](https://github.com/Unity-Technologies/Graphics/tree/7df184c4d06701cf7e1782ef585f4e0d506331e5) and [URP 17.0.4](https://github.com/Unity-Technologies/Graphics/tree/52dcb5726277b769559de8bf0155f7b021bea913). The 13 base Metal stages translated byte-for-byte identically on these revisions. Apple’s Metal compiler accepted all 13. The probes execute all three kernels, forward, shadow and velocity. Depth-only and normals received compilation checks.
- On the [flat fixture](gpu-checks.txt), the out-of-view camera produced zero workgroups and zero draw instances. Shadow-enabled culling retained 11,913 shadow candidates, including casters behind the eye. A contact point compressed nearby roots. Assertions checked unique detail-list membership, bounded indices, finite movement and indirect counts.
- The package manifest and assembly definition parsed, both sample paths resolved and all 27 import metadata files had unique GUIDs.

[Reproduce the probes](../Tests~/README.md). For integration measurements use a Unity standalone build with the project’s actual URP settings and target cameras.
