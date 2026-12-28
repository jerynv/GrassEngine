# The mountains above River Valley

[18-second flight](Mountains.mp4) · [Interactive comparison](index.html) · [Measurements](measurements.md) · [Unity views and timings](../../Unity/Documentation~/MountainRanges.md)

![The high peaks above the alpine valley, seed 9000](face.webp)

Press **O** in either sample for a mountain view. In Unreal, **I** flies from the riverbank to the high country. **−** and **=** change the height of the range without moving the river or replanting the trees.

## Same bank, same seed

| Original hills | Mountain range |
| --- | --- |
| ![Original floodplain overlook](overlook-hills.webp) | ![New floodplain overlook](overlook.webp) |
| ![Original summer riverbank](bank-hills.webp) | ![New summer riverbank](bank.webp) |
| ![Original winter overlook](winter-hills.webp) | ![The same valley after snowfall](winter.webp) |

Each pair uses the same camera, light and seed in Unreal. Open [index.html](index.html) from a local checkout to drag between views. Switch **Original hills** to **Full mesh** to see what the cheaper mesh leaves out. Choose **Height** to scrub through nine captures of the same range, from 1,344 m to 5,952 m.

| 0.35× · 1,344 m | 1.55× · 5,952 m |
| --- | --- |
| ![The foothills on seed 1337 at minimum relief](height-35.webp) | ![The same ridges at maximum relief](height-155.webp) |

The camera tilts up to keep the summit in view. Its position and compass bearing stay fixed.

## Where to look

| Unreal seed | View | What to look for |
| --- | --- | --- |
| `1337` | Riverbank and overlook | The river runs through forested foothills below a 3,840 m summit. |
| `9000` | Peaks, daylight | The range reaches 4,541 m. Snow settles between the ribs of exposed rock. |
| `206` | Overlook, daylight | Tilted sandstone beds form shelves on the canyon walls. |
| `12` | Overlook | Marshland has lower, more distant ridges. |

![Alpine foothills below the main divide, seed 9000](alpine.webp)

The Unreal landscape spans **32.768 km** on each axis. You can walk across the full surface, including the reverse slopes. **End** visits three elevations in the range. **Tab** leads to the [Highland trail](../highlands/README.md). The [Unity Highlands](../../Unity/Documentation~/Highlands.md) cover 12.8 by 14.5 km. The two engines use different generators, so a seed repeats within its own engine.

## How the ridges work

Unreal places three overlapping mountain chains at roughly 4.7, 8.3 and 12.9 km. Each crest has a pass on either side. Spurs split as they run downhill. A shared displacement field bends both sides of each divide, so the rock on opposite slopes follows the same folds. The central 440 m square keeps the original terrain and plant locations.

Rock shading follows gravity down the faces. A separate projection covers the flatter shoulders. The generator measures concavity at two scales, then samples the surrounding horizon in eight directions. The material uses those measurements for shelter and broad shadows as the sun moves. Seasons change the snow cover in place. Distant conifers follow the ground in groups, with breaks along cliffs and riverbanks.

![The sandstone walls above the gorge, seed 206](gorge.webp)

The generator samples 2,048 profiles, each with 257 heights. It keeps potential skylines and their shoulders at full resolution and simplifies flatter stretches. A long triangle joining two ridges can fill a saddle when viewed from the side. Keeping the low point behind a crest and a short section of its back slope prevents most of those errors. Adjacent profiles share their boundary even when one needs fewer samples.

The mesh stays fixed while the camera moves. Use **Valley** for views from the river and **Traverse** for travel. Traverse keeps the reverse slopes and adds smaller triangles around the high points. With **Travel Detail** on, permanent stone follows each crest. Use **Sample Walking Surface** to include the tops of those rocks or **Sample Surface** for the terrain underneath. **Full** keeps every original sample and **Off** restores the short horizon. Terrain collision is optional. Generation is synchronous, so change seeds at a loading boundary if a pause would interrupt play.

For live height changes in Unreal, enable **Cache Mountain Shape** before the first build. That keeps about 2 MiB of rock heights in memory. In the river valley, subsequent adjustments reuse those heights, rebuild the mesh and move the summit rocks. Changing the relief in the Highlands also reshapes the valley and replants the slopes. The sample enables the cache by default.

[Terrain](../../Unreal/GrassEngine/Source/GrassEngine/Public/MountainModel.h) · [Mesh](../../Unreal/GrassEngine/Source/GrassEngine/Public/MountainMesh.h) · [Tree line](../../Unreal/GrassEngine/Source/GrassEngine/Public/MountainForest.h) · [Rock and snow](../../Unreal/Materials/Mountain.hlsl)

## References

- [Terrain Synthesis and Authoring based on Iso-Contours](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-05608822/) and [Forming Terrains by Glacial Erosion](https://www.cs.purdue.edu/cgvlab/www/resources/papers/Cordonnier-ToG-2023-forming.pdf) informed the large landforms. Here the generator builds the divides and shoulders directly. It runs no ice simulation.
- [Arenite](https://www-sop.inria.fr/reves/Basilic/2025/YJCCWB25/2025_SIGGRAPH_Arenite_Author_Version.pdf) describes how layers of varying resistance shape sandstone. The gorge approximates this with bands in the height field and finer layers in the material.
- [Snow-covered landscapes](https://cs.purdue.edu/homes/bbenes/papers/Cordonnier18EG.pdf) informed the use of slope, wind and shelter. [Fast Soft Self-Shadowing](https://www.microsoft.com/en-us/research/publication/fast-soft-self-shadowing-dynamic-height-fields/) describes horizon-based lighting. Our eight-direction estimate can miss narrow shadows between samples.
- [Geometry clipmaps](https://developer.nvidia.com/gpugems/gpugems2/part-i-geometric-complexity/chapter-2-terrain-rendering-using-gpu-based-geometry) and [adaptive GPU triangulation](https://ggx-research.github.io/publication/2024/07/27/publication-cbt.html) address moving observers. A bounded valley lets us do the work once. The [comparison](measurements.md) includes nested grids and [Mapbox MARTINI](https://github.com/mapbox/martini).
