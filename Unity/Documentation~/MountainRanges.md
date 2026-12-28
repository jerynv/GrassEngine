# Mountains in River Valley

Press **O** in the sample to cycle through **Overlook**, **North Face** and **High Pass**. For the images below, use seed **1337** in summer. Try **10** for red rock terraces or **6** for open fenland.

| 0.3.1 | 0.4.0 |
| --- | --- |
| ![Lower rounded hills behind the original valley](mountains-previous.png) | ![The same camera facing foothills and snow-covered summits](mountains-overlook.png) |

The highest point in this seed rose from 113 m to 3,599 m above the valley origin. The far edge now lies 13.4 km from the centre. Collision, grass and interactive planting still occupy the 192 m square. The mountains are scenery designed to be seen from that square.

**Mountain Relief** scales the distant heights between 0.5 and 1.3. Set it on **River Valley Demo** or **River Valley** before pressing Play. During Play, use **Rebuild** in the component menu after changing it. Preview cameras use a 15,000 m far plane. **Existing Camera** leaves that setting to you. In a script, assign `camera.farClipPlane = RiverValley.RecommendedFarClip` to include the whole range. Strong scene fog can still hide the peaks.

## Where the triangles go

The first strip matches all 2,048 vertices on the valley boundary. Both sides use the same soil shading. The bank colour, snow mask and meadow coverage extend 13 m past the boundary and blend into the hills. All 58 rings share one mesh with 16-bit indices.

Most rings start at 512 or 1,024 samples. The two main crests get 2,048. During generation, the builder checks the horizon from 36 m and 396 m above the valley. It spends the remaining vertices on edges near either skyline, then joins both sides of each new edge. The mesh stays fixed as the camera moves. The terrain has a hard limit of 49,152 vertices and 95,744 triangles.

Each seed places two divides at different depths. Their saddles, spurs and gullies follow the river’s heading. The first crest is roughly 6 km away and the second about 10 km. Red Gorge has stepped rock beds. Chalk Downs and Lowland Fen use lower, smoother slopes and leave out the conifer stands.

![Looking across the western shoulders from High Pass](mountains-high-pass.png)

A small repeating texture supplies fractures and fine relief. Slope, aspect, elevation and local hollows affect where snow survives. The shader integrates a thinning layer of haze between the camera and each vertex, so low slopes fade into valley mist while the higher rock stays visible. A second draw in wooded climates places up to 3,560 fixed groups of conifers on the foothills. Both draws skip shadow maps.

The shapes draw on [Terrain Modelling from Feature Primitives](https://diglib.eg.org/items/d6201af0-9b6c-4700-bf27-2dc750dee67f) and the cirques and sharp divides in [Forming Terrains by Glacial Erosion](https://www.cs.purdue.edu/cgvlab/www/resources/papers/Cordonnier-ToG-2023-forming.pdf). The generator approximates those shapes directly and runs no ice or sediment simulation. [Geometry clipmaps](https://developer.nvidia.com/gpugems/gpugems2/part-i-geometric-complexity/chapter-2-terrain-rendering-using-gpu-based-geometry) update nested grids as an observer travels. Here a bounded viewpoint lets the rings stay fixed, with extra samples reserved for the skyline.

![Seasonal snow and exposed rock in the North Face view](mountains-north-face.png)

## Measurements

These are standalone .NET and Metal tests on an Apple M5 Pro. The [reproduction steps](../Tests~/README.md#compare-the-mountain-passes) use the package’s geometry and shader code. They measure the distant terrain and forest separately from the playable scene. Unity Editor and player timing were unavailable.

For seed 1337 the previous hills used 163,840 triangles. The new terrain uses 92,740 plus 6,386 for the trees. Combined vertex and index data fell from 5.08 to 2.87 MiB. The new bedrock and forest textures add about 0.42 MiB including mipmaps.

**CPU generation** took a median 4.70 ms, down from 5.83 ms across eight climates. Measured allocations fell from 1,171,504 to 699,488 bytes per call. Each seed had eight warm-up pairs followed by 40 pairs in alternating order. The [320 pairs](mountains-cpu.csv) reuse output lists and exclude map construction, first-use texture generation, mesh upload and Unity object creation.

**GPU time** below is the median in milliseconds for one forward pass at 1600 × 900 with 4× MSAA. The dense control uses the same equations, shader, trees and radial positions, with all 58 rings at 2,048 samples. That puts 233,472 triangles in the terrain alone. Every view ran 12 warm-up blocks and 90 measured blocks with balanced order. [Raw timings](mountains-gpu.csv) include clearing the render targets and resolving the image.

| Summer view | 0.3.1 hills | Dense control | 0.4.0 | Saved vs dense |
| --- | ---: | ---: | ---: | ---: |
| River Bank | 0.0695 | 0.0933 | 0.0751 | 19% |
| Overlook | 0.0914 | 0.1436 | 0.1090 | 24% |
| North Face | 0.0340 | 0.0905 | 0.0789 | 13% |
| High Pass | 0.0239 | 0.1271 | 0.0997 | 22% |

The new mountains cover more of the screen and cost 0.006–0.076 ms more than the old hills in these views. At High Pass the old hills sit below the camera. The dense control is the closer visual match. These tests establish no ranking against other terrain engines.

## Skyline check

The fixture measures the highest projected ring crossing at 2,048 bearings from 42 m above the valley centre. It compares each bearing to the dense control at a 51° vertical field of view and 900 px height. For seed 1337, the 95th percentile was below 0.001 px and the maximum difference was 0.83 px.

Across 48 more seeds, 15 of 98,304 bearings (0.015%) differed by more than one pixel. The 99th percentile was below 0.001 px and the largest difference was 5.42 px. This estimate covers ring crossings at one viewpoint. It leaves out lighting, trees and triangles between the sampled crossings.
