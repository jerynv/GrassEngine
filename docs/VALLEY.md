# River Valley 0.3.1

This field guide records the valley before the mountain update. [Version 0.4.0](mountains/README.md) keeps the planting near the river and extends the horizon in both engines.

[Explore the field guide](valley/index.html) · [Eight habitats in 43 seconds](valley/EightHabitats.mp4) · [One year in 25 seconds](valley/RiverValley.mp4) · [Frame measurements](valley/measurements/README.md)

The Mac app opens on the floodplain. Walk upstream or press **U** for the habitat tour. To try a new place without launching the game, open `docs/valley/index.html` locally and choose **Seed map**. It runs a WebAssembly build of the [same C++ landscape model](../Unreal/GrassEngine/Source/GrassEngine/Public/ValleyModel.h) used by the Unreal plugin.

The three full-length videos use Git LFS. Run `git lfs pull` if you cloned the repo without them. Both plugins and the seed map work without the videos.

In **Seasons** or **Light**, press **Compare** and move the divider. Each pair uses matching camera positions and angles recorded by the game. The river and grass continue to move between captures.

## Explore a seed

1. In **Seed map**, enter a signed 32-bit integer and press **Generate**. Alternatively, choose a habitat, river shape or both and press **Find next**. The finder tests up to 4,096 candidate seeds by inspecting their courses. For instance, a river gorge has rapids, while a lowland fen has a pool. Some combinations never occur.
2. Switch between the landscape, moisture, shade and elevation layers. The contours are five metres apart. The map looks upstream with local +Y at the top. It starts 430 m across. **River**, **Hills** and **Mountains** change the extent.
3. Pick a plant family to mark its positions in orange. Point at the map or tap to hold a reading. Tap the marker again to release it. The count describes the entire valley, including plants beyond the map window. Selecting a plant photo before opening the map preselects that family.
4. Select a life stage to highlight it. Select it again to show the whole group. **All plants** reports the five stages of trees only. Select a shrub for its three living stages or **Deadwood** to compare snags and fallen logs. Opening the map from **Oak ages** selects that stage of oak. For example, the 691 oaks at seed 1337 include 176 saplings, 412 mature trees, 62 veterans, 27 snags and 14 fallen logs. **Hills** fits the full planting area.
5. Press **G** in the Unreal sample, type the same seed, then press **Enter**. **0** visits the lower river, **3** the ridge and **H** the overhead view. **F** opens the field guide. [Controls](../Unreal/Meadow/PLAY.md)

The map paints an overhead view of the terrain samples and plant positions. Its tree circles approximate crown widths. Grass blades, moving water and the lighting rigs belong to the 3D renderer. Photographs in the Unreal collections are captures from the signed Mac app. The Unity collection uses the [standalone Metal probe](../Unity/Documentation~/RiverValley.md#validation). For reliable replay, use the same generator version and engine. The Unity and Unreal implementations have different coordinate systems, seed mappings and extents.

| Seed | Unreal habitat | Where to look |
| ---: | --- | --- |
| 1337 | Floodplain | [The secondary channel around an island](valley/photos/journey-05.webp) |
| 9000 | Alpine meadow | [Lupines around the open upper bank](valley/photos/journey-01.webp) |
| 0 | River gorge | [Shallow, fast water and exposed boulders](valley/photos/journey-02.webp) |
| 5 | Chalk downs | [Grassland with long folds and pockets of trees](valley/photos/journey-03.webp) |
| 12 | Lowland fen | [Reeds and willows across the misty flats](valley/photos/journey-04.webp) |
| 2 | Fire regrowth | [A broken canopy, blackened ground and surviving stream banks](valley/photos/journey-06.webp) |
| 1 | Boreal forest | [A slow, deep pool between conifers](valley/photos/journey-07.webp) |
| 17 | Hardwood forest | [Autumn leaves and a point bar](valley/photos/journey-08.webp) |

## Geographic model

The [research review](ECOSYSTEM_RESEARCH.md) covers the papers and their reference code. The following choices describe the shipped Unreal implementation.

- **Drainage first.** [Génevaux et al.](https://doi.org/10.1145/2461912.2461996) motivated the use of an explicit river network. A course has two tributaries and a main channel. Each tributary rises away from its mouth. A shared elevation function keeps their junctions continuous. Lower reaches can split around an island, widen into a pool, cross shallow rapids or wrap around a point bar. Climate affects runoff, terrain relief, gradients and vegetation.
- **Slopes and runoff.** A 767 × 767 nonuniform grid samples the central ground at 0.5 m intervals and gradually coarsens toward a horizon about 2.3 km from the centre. Three passes transfer material downhill on exposed slopes, weighting by cell area. A coarser grid routes runoff to the steepest lower neighbour among eight choices. Contributing area informs moisture and shallow incision away from the bed. Closed hollows can retain runoff. The approach borrows the separation of terrain scales from [Schott et al.](https://doi.org/10.1145/3658200). It does not perform geological time integration.
- **River surface.** [Procedural Riverscapes](https://doi.org/10.1111/cgf.13814) connects river shape and motion. Here, depth, bank distance and the channel tangent drive visual flow. The material blends two advected noise fields to keep visible travel bounded. The Unreal sample uses Single Layer Water. The current query reports drift and depth. It is suitable for visual effects. There is no fluid solver, flood model or buoyancy model.
- **Shared surface.** The terrain is split into 36 mesh components. Scatter, water, surface queries and movement use the triangles’ actual diagonal. New Unreal actors enable terrain collision. The walk-through reads the ground and permanent rock meshes directly. It can climb field walls and crags, cross water and pass through trees. The same height query works over the outer range. [Highlands](highlands/README.md) has a path from the loch to the ridge.

## Vegetation and succession

The generator assigns climate and suitability before placing plants. Each family has a spatial preference and correlated patches. Trees compete for room first. Their crown footprints influence shade, then shrubs and stones occupy ground. Herb colonies respond to the remaining light, moisture and space. Finally, meadow patches reject water, steep ground and occupied roots. This ordering follows the canopy and understory distinction in [Kapp et al.](https://doi.org/10.1145/3414685.3417848). The generator keeps separate random streams for different layers so changing small plants does not move the forest.

| Layer | Forms in the Unreal sample |
| --- | --- |
| Canopy | Oak, birch, fir, willow, pine, maple, larch and rowan |
| Shrubs | Hazel, juniper, dogwood and elder |
| Flowering groundcover | Daisy, poppy, lupine, buttercup, yarrow, fireweed, bellflower and heather |
| Wet or shaded ground | Bulrush and fern |
| Trees over time | Sapling, mature, veteran, standing snag and fallen log |

**Architecture.** [Palubicki et al.](https://doi.org/10.1145/1531326.1531364) describe the connection between branching and available space. This implementation builds reusable, seed-derived tree structures with family-specific taper, branch angles, bending, forks and twigs. Three living forms give each woody family a full, narrow or weathered silhouette. Age influences the choice. Each tree instance carries a size, orientation, vitality and color variation. A separate broken skeleton per tree family handles snags and fallen logs. The standing or fallen state is part of the seed. The sample shows snapshots of growth and disturbance.

**Disturbance.** Seed 2 generates 2,003 dead trees out of 5,400. A continuous burn mask drives charred ground, canopy gaps, surviving banks, birch and rowan saplings, and fireweed colonies. A fallen tree near water or on a steep slope can become a snag to keep its trunk off unsuitable ground. [Peytavie et al.](https://doi.org/10.1145/3641816) informed the separate deadwood layer. The map’s **Deadwood** filter shows the distribution.

**Season.** Leaf retention, color, dry stalks, evergreen crowns, flowering, soil, snow and grass respond to the season while the individual plant records stay fixed. Larch is a deciduous conifer. **K** changes the sample lighting without altering the distribution of plants. A daylight change cannot cause established roots to move.

**Work per frame.** The grass scatter tests 344,000 candidates across the 345 m square, biased toward the central area. Two grass batches use four mesh levels. GPU Scene selects detail per tuft on the sample's Mac renderer. The valley shares 36 living woody meshes, eight broken skeletons, three rock forms and ten herb meshes, each with three detail levels. A 4096 × 4096 foliage atlas carries generated leaves, flowers and needles. Distance settings differ for trees, shrubs, rocks, river reeds and the small herb layer. These choices reuse geometry across tens of thousands of plants.

[Tree and shrub geometry](../Unreal/GrassEngine/Source/GrassEngine/Public/FloraModel.h) · [Atlas generator](../Unreal/GrassEngine/Source/GrassEngine/Public/FloraAtlas.h) · [Groundcover](../Unreal/GrassEngine/Source/GrassEngine/Public/HerbModel.h) · [Materials](../Unreal/Materials) · [Blueprint and C++ APIs](../Unreal/README.md#blueprint-interface)

## Distant grass

[Replay the winter riverbank](valley/continuity/index.html) · [Measurements and method](valley/continuity/README.md)

The winter ridge exposed a straight line where three-dimensional grass stopped. The patch material now uses the renderer's fade value to retract each blade toward its root. Grass still ends at the same distance. Each leaf also has a destination on the next cheaper mesh. Its shape, shading coordinates and normal approach that destination before Unreal swaps meshes. The [integration guide](../Unreal/README.md#rendering-details) describes the vertex layout.

Once per rebuild, [MeadowCover](../Unreal/GrassEngine/Source/GrassEngine/Public/ValleyCover.h) distributes each planted tuft's weight to the four surrounding terrain vertices. It accounts for the local grid area, the tuft's width and height, and rejects water, banks below the waterline and steep slopes. Terrain vertex alpha holds the result. This keeps unplanted clearings open. The grid can only locate coverage as precisely as the spacing of its vertices.

The [texture generator](../Unreal/GrassEngine/Source/GrassEngineEditor/Private/GrassTile.h) projects samples of the actual blades into a repeating 1024 × 1024 texture with mipmaps. [Floodplain](../Unreal/Materials/Floodplain.hlsl) adds one filtered texture sample to the ground material. Between 53.4% and 85.2% of the effective cull distance it brings in the grass color, tip contrast and dry winter stems. The pattern stays fixed to the terrain. Between 12 and 26 m the planted area gradually takes on subtle contact shading. The last shadow-casting grass mesh fades out its shadow before the cheapest mesh takes over. At long distances the surface cannot supply upright silhouettes or individual blade shadows. No duplicate grass pass or CPU update per blade is needed.

Wildflowers, ferns and bulrushes used to end in another visible band. The [herb material](../Unreal/Scripts/bake_meadow.py) shrinks these plants toward their individual roots over the last 32% of their range. The timing varies by plant. The limits are 46.5 m for low herbs and 77.5 m for bulrushes at normal view distance. A ridge view shows fewer bright flower tips at the far end of that interval. The root positions, species and number of plants stay the same.

## Performance method

[Measured times and populations](valley/measurements/README.md) · [Per-pass statistics](valley/measurements/summary.json) · [Environment](valley/measurements/environment.json) · [Measurement code](../Unreal/GrassEngine/Source/GrassEngine/Private/ValleyCapture.cpp)

The habitat matrix covers 1440 × 810, the default game window, and 1600 × 900, the film resolution. Seed 1337 also runs at 1920 × 1080, 2560 × 1440 and 3840 × 2160. The signed UE 5.8.3 Development game runs offscreen on an Apple M5 Pro with 16 GPU cores and 24 GB of unified memory, connected to AC power. The game uses Metal SM6, conventional mesh LODs, temporal antialiasing and 100% screen percentage with dynamic resolution, VSync, frame limiting and motion blur off. Simulation advances in fixed 1/60 s steps. Timing uses the host clock and the renderer’s GPU counter. The supplied videos are separate 30 fps captures.

All treatments follow the same short moving bank view within each seed, advancing 4.3 m upstream. Each treatment warms for 80 frames, then records 360 frames. Three passes rotate the order. Every run contains 3,240 measured frames. The terrain treatment leaves sky, ground, baked habitat values and water visible but hides the two grass and 57 valley instancers. Lean enables those instances and switches off grass shadow casting. Full enables the normal grass shadows. Press **V** to switch while exploring.

The median and the nearest-rank 95th percentile pool 1,080 measured frames per treatment. Host wall time includes the effect of waiting for other work. The CPU and GPU counters can overlap. Draw and primitive counters reported zero on this Metal path and are marked unavailable in the summary. Each habitat uses a representative seed with its own terrain, light and view. The 900p matrix ran first, then the higher resolutions, then the default window. Results for separate runs include changes in GPU clocks and system load. A smaller viewport can occasionally take longer. The results apply to these routes and this machine. They do not isolate species cost, measure Unity frame time or rank competing plugins.

### Changing a seed

Across 12 changes after startup in the [native control run](valley/field-guide.json), median landscape and plant layout took **39.53 ms**. The entire synchronous rebuild through submission took **115.07 ms** at the median, including layout. The previous 0.3.0 capture measured 100.04 ms through submission. The new work includes projecting accepted grass patches onto the ground. The two runs cannot isolate that step’s exact cost. Neither includes completion of asynchronous work. Schedule a full seed change at a transition. Switch seasons in place to keep the existing population.

## Verification

- The [C++ model suite](../tools/test_models.py) exercised the fixed examples, signed boundaries and 1,024 more seeds. The eight region counts were 120, 134, 132, 133, 131, 124, 136 and 114 in enumeration order. There were 214 islands, 327 pools, 269 rapids and 214 point bars. Total placements ranged from 14,021 to 23,301 including stones and excluding grass. The tests check connected wet vertices in the central area, downhill channel samples, island separation, contact with the terrain, habitat constraints and repeatability. Mesh tests cover masks, winding, branch caps and projected cover. A second run used AddressSanitizer and UndefinedBehaviorSanitizer with the fixed examples and eight more seeds.
- The [editor test](../Unreal/Scripts/check_meadow.py) verified 36 tiles and 57 instancers, the census, terrain collision, triangle sampling, seed replay and all four seasons. An extracted copy of the project created a fresh map with a valley at seed −72635 in autumn, saved 10,361 bytes and reloaded it. Assets and plugin binaries remain separate from the level.
- A packaged control run exercised movement, seed entry, the field guide, season and lighting changes, all eight habitat transitions, both tours and switches for wind, contact and grass shadows. Re-entering seed 1337 restored the same population and sampled height. The signed build also ran the original rolling meadow control sequence.
- In an earlier build an asynchronous Nanite scene update hit a scatter upload assertion during the switch from the lean to full treatment in the boreal seed. The sample uses conventional meshes with instancing. Its project configuration now disables the unused Nanite path. Engine source and host projects are unchanged. The [stress test](valley/stress.json) runs 96 simulated **V** presses and 192 explicit visibility and shadow treatments on each of seeds 1, 17, 1337 and 2. It checks both grass components and patch counts throughout the run. Measurements require a fresh signed run with the sample’s Nanite setting and a complete nine-pass sequence.
- The [grass transition tests](valley/continuity/README.md) include a matched moving riverbank and 260 fixed-view silhouettes and 260 [shaded frames](valley/continuity/README.md#shaded-blades) for each renderer version. Six patches cross each of three mesh boundaries and the end of visible geometry. A separate moving-camera fixture approaches and retreats across the four boundaries and checks for delayed jumps after a fast stop. A [zoom pass](valley/continuity/README.md#changing-the-lens) varies the field of view from 48° to 82°. The [ground cover check](valley/continuity/README.md#ground-cover-across-habitats) samples all planted roots in the eight reference habitats.
- The [capture verifier](../tools/valley_evidence.py) checked 68 stills, the 22 families and five oak states, the sum of the family counts, all 12 stops in the mixed tour, and both H.264 streams at 1600 × 900 and 30 frames per second. The two films contain 1,296 and 756 frames.
- The Unity package has its own [validation record](../Unity/Documentation~/RiverValley.md#validation), including 512 additional terrain seeds, C# builds, rendering and graphics shader checks. The Unity Editor was unavailable on this Mac. The standalone Metal renders exercise the package data and shaders with an independent host. Unity import, Play Mode and URP scheduling require a Unity installation.

## Reproduce

Begin with the [build and asset instructions](../Unreal/README.md#build-and-reproduce). Use a current Python 3 with NumPy and Pillow for the measurement fixtures, Clang, the UE 5.8 Mac toolchain, Node.js, ffmpeg, ffprobe and cwebp. For browser compilation, set `WASI_SDK_PATH` to the unpacked [WASI SDK 35](https://github.com/WebAssembly/wasi-sdk/releases/tag/wasi-sdk-35). The map binary ships with the guide. Recompilation is necessary only when the adapter or generator changes.

```sh
python3 tools/test_models.py --seeds 1024
python3 tools/test_models.py --sanitize --seeds 8
python3 -m unittest discover -s tests -v
python3 tools/check_release.py
python3 Unreal/Scripts/meadow.py walk --app
python3 tools/valley_evidence.py stress
python3 tools/valley_evidence.py capture
python3 tools/valley_evidence.py profile
python3 tools/valley_metrics.py
python3 tools/build_map.py
node tests/test_map.js
python3 tools/valley_gallery.py
```

The capture and profiling steps write raw logs and captures under `Unreal/Meadow/Saved/ValleyCapture`. Use `python3 tools/valley_evidence.py collect` to recheck and copy them without rendering again. Capturing the movies temporarily uses several gigabytes for lossless PNG frames. The script retains one still per camera cut after checking the encoded streams.

The [browser adapter](../tools/valley_map.cpp) exports map pixels, point queries, population counts and a bounded search. [Map tests](../tests/test_map.js) compare the eight native population records and all 22 family counts at the default seed. They sum the stage distributions for each woody family and check that points on each of the five oak overlays resolve to the matching stage. The map has no file or network access. Its [library notices](valley/licenses) accompany the binary and are embedded in the guide.

To make a compact, self-contained guide, use avifenc and an ffmpeg build with libsvtav1. It embeds an AV1 copy of the habitat tour and AVIF copies of the photographs at the original resolution. The separate H.264 movies above also work on players without AV1 support.

```sh
scratch="$(mktemp -d)"
python3 tools/valley_gallery.py --inline "$scratch/view.html" --portable Dist/River-Valley.html
```
