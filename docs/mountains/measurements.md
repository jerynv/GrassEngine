# Mountain measurements

[View the mountains](README.md) · [Compare the frames](index.html) · [Unity measurements](../../Unity/Documentation~/MountainRanges.md)

Measured on 28 December 2026 on an Apple M5 Pro with 24 GB of memory, macOS 27.2 and Unreal Engine 5.8.3. These numbers describe a camera moving inside the river valley. They do not rank general-purpose terrain engines.

## In the game

GPU frame times in milliseconds. Each cell gives the median and the 95th percentile.

| Path | Hills | Valley | Full |
| --- | ---: | ---: | ---: |
| Bank | 15.24 / 19.51 | 15.26 / 17.51 | 15.85 / 18.90 |
| Overlook | 8.77 / 9.81 | 9.03 / 9.94 | 9.51 / 11.01 |
| Peaks | 6.08 / 7.18 | 6.15 / 7.46 | 6.51 / 7.57 |

The mountains added 0.02 to 0.26 ms to the median over the old hills. Valley saved 0.59 ms over Full at the bank, 0.48 ms at the overlook and 0.36 ms in the telephoto shot. Only the bank and overlook showed savings on both runs.

Each camera travels along the same path in three modes. **Hills** selects the original terrain in the current app with the same light rig. **Full** retains every sampled row of the new range. **Valley** simplifies the same rock surface. Full and Valley use the same forest, rock material and cloud settings.

The locally signed Development build ran offscreen at 1600 × 900 with 100% screen percentage, temporal AA, Nanite off, dynamic resolution off and VSync off. For each camera, the three modes rotate through the first, second and third positions. Each pass discards 80 frames before recording 360, for 1,080 frames per camera and mode. The table pools 9,720 samples from Unreal’s GPU frame counter. Each link below includes the individual passes.

| Path | Seed | Frames | Summary |
| --- | ---: | --- | --- |
| Bank | 1337 | [CSV](data/bank.csv) | [JSON](data/bank.json) |
| Overlook | 1337 | [CSV](data/overlook.csv) | [JSON](data/overlook.json) |
| Peaks | 9000 | [CSV](data/face.csv) | [JSON](data/face.json) |

The [first run](data/first) used the same three paths before the low-height fix. The default-height mesh was identical. At the riverbank, Hills and Valley took 13.19 and 13.22 ms on that run. At the overlook the medians were 8.12 and 8.36 ms. In the close-up, Full beat Valley by 0.17 ms. Compare modes within a run, since absolute times vary.

Wall time includes frame pacing. The draw and primitive counters returned zero on this Metal configuration, so the summaries mark those counters unavailable. Triangle counts below come from generated index buffers.

### Generating a seed

The original ground alone contains 1,173,512 triangles. On seed 1337 the new ground uses 848,200, the mountains use 192,724 including 3,640 at the join, and the distant trees add 43,904. The total of 1,084,828 is 7.6% lower. Both counts exclude the water, grass and individual plants. The mesh changes on explicit edits and seed changes. Moving the camera does no terrain generation.

The [27 scene rebuilds](data/build.csv) include the river, plants and grass. The total runs from layout through submission on the game thread. The sample releases its rock cache when it switches to Hills. In this sequence, all three Valley passes and one of the three Full passes per view reuse the previous rock field. The `reused` column marks those passes. Use the separate test below to compare edits with and without the cache.

### Raising the same mountain

On seed 1337 the peak rises from 1,344 m to 5,952 m. The [nine views](data/heights.json) keep the same camera position and bearing. The camera tilts up as the mountain rises. The [editor test](../../Unreal/Scripts/check_meadow.py) primes the range at 1×, then times a height change on the game thread with rendering disabled. It visits eight heights in both directions, alternating which mode runs first.

Across [16 pairs](data/relief.csv), median time for a height edit fell from **6.62 ms to 2.58 ms** with the cache. That saves 61% for about 2 MiB per actor. The peak height and triangle counts matched in every pair. The test excludes the initial build and GPU work.

## What the geometry costs

The [isolated Metal test](../../tools/measure_ranges.mm) uses the same depth-only shader, 32-bit indices and position-only vertices for every method. It draws the entire outer rock mesh four times per command buffer, once in each compass direction. Each viewport is 1600 × 900 with a 90° horizontal field of view. The eye sits 54 m above the origin and looks 10° up. The measurement excludes the join, nearby terrain, trees, materials, CPU generation, streaming and readback.

| Mesh | Mean triangles | GPU ms | Depth error, p95 | Worst skyline error |
| --- | ---: | ---: | ---: | ---: |
| Valley | 178,051 | 0.2495 | 0.0704% | 0.00 px |
| Rings 200 | 164,168 | 0.2402 | 0.5403% | 17.77 px |
| Rings 256 | 268,832 | 0.3893 | 0.3292% | 16.76 px |
| MARTINI 25 m | 163,297 | 0.2626 | 0.6838% | 16.72 px |
| MARTINI 3 px | 162,181 | 0.2678 | 0.2882% | 5.03 px |
| MARTINI 2 px | 243,236 | 0.3760 | 0.1850% | 3.63 px |
| MARTINI 1 px | 402,455 | 0.5523 | 0.0923% | 3.04 px |
| Full | 1,048,576 | 1.1638 | 0 | 0 |

[5,760 timed passes](data/geometry.csv) · [All 20 mesh settings](data/skyline.csv)

Valley used **83% fewer triangles** than Full. Its median GPU time was 34% lower than MARTINI at a 2 px split threshold. The result varied by landscape. Valley was faster on seven of the nine seeds. The cheaper 200-cell rings beat Valley on six seeds, with larger errors along steep ridges.

For each seed, 16 warm-up blocks precede 80 measured blocks with a rotating, reversing order. GPU time is the median of the nine per-seed medians, using Metal command-buffer timestamps. A separate untimed depth pass masks the foreground. Depth error is the median across seeds of the 95th percentile of relative view-space Z error where both surfaces are visible. The CSV also counts pixels where only one mesh was visible.

- **MARTINI** uses [Mapbox’s JavaScript implementation](https://github.com/mapbox/martini) at version 0.2.0 on eight 257 × 257 tiles of the same filtered radial height field. The metre variant uses raw heights. The angular variants split on `1024 × height / radius` and restore the original coordinates for rendering. These thresholds describe the split rule. The measured silhouette error can differ. We leave out any extra stitching work at tile boundaries.
- **Rings** uses [nested regular grids](https://developer.nvidia.com/gpugems/gpugems2/part-i-geometric-complexity/chapter-2-terrain-rendering-using-gpu-based-geometry) with doubled spacing and stitched edges. The number is the target cell count across the outer side of a complete level. This tests the topology at equal extent. It omits clipmap streaming, view culling and dynamic transitions.

### How much of the skyline changes?

The [projection test](../../tools/compare_ranges.cpp) rasterizes triangle edges from 12 positions, including the four corners of the walk at both 0.34 m and 210 m above the ground or water. Each eye covers four 90° projections at 2,048 pixel columns each. We compare the highest intersection on every column with the dense reference. The result measures the mountain outline. Features below that outline can still differ.

The nine comparison seeds cover all eight habitats. Their sampled silhouettes matched at the precision stored in the CSV. We also ran a [separate sweep](data/sweep.csv) of 896 seeds. The first 384 helped tune the protection around crests and saddles. On the remaining 512 seeds, the largest miss was **0.508 px** in 50,331,648 comparisons. The worst over all 896 seeds was **0.670 px**. This is a sampled result for default relief and the specified viewpoints.

Lowering the peaks leaves the riverbanks in place. A tall bank can obscure a crest from the centre but leave it visible from the opposite shore. The simplifier now accounts for the bank’s fixed height where the two surfaces meet. Across [all 25 heights on nine seeds](data/scales.csv), the largest miss was 0.263 px. The [low-height sweep](data/low.csv) covers five heights on 96 seeds, then three heights on 256 fresh seeds. The largest miss on those fresh seeds was **0.924 px**.

The [matched 1080p captures](data/poses.json) compare the fully shaded frames before WebP compression. The mean absolute difference per 8-bit RGB channel between Valley and Full was 0.23 at the overlook and 1.58 on the close-up. In the close-up, 6.31% of pixels changed by more than eight levels in at least one channel. Use Full when the small differences on the rock faces matter.

## Reproduce

From the repo root, use the [Unreal build instructions](../../Unreal/README.md#build-and-reproduce) to create the local app. The app captures require macOS and Metal. The photo script uses Pillow, NumPy and `cwebp`. The flight uses FFmpeg and FFprobe.

```sh
python3 tools/test_models.py --seeds 512
python3 tools/test_models.py --sanitize --seeds 8
python3 Unreal/Scripts/meadow.py check
cp Unreal/Meadow/Saved/GrassCapture/relief.csv docs/mountains/data/
python3 Unreal/Scripts/valley.py ranges --app --view 10 --label BankFrames
python3 Unreal/Scripts/valley.py ranges --app --view 11 --label RangeFrames
python3 Unreal/Scripts/valley.py ranges --app --view 12 --seed 9000 --light day --label FaceFrames
python3 Unreal/Scripts/valley.py summits --app --startup --height 1080 --label Summits
cp Unreal/Meadow/Saved/ValleyCapture/Summits/Mountains.mp4 docs/mountains/
python3 tools/mountain_photos.py
```

For the comparison, use Node.js, a C++17 compiler and an unpacked copy of MARTINI. Neither plugin loads JavaScript. Omit `--metal` and its output path for the CPU-only skyline comparison.

```sh
work=$(mktemp -d)
npm pack --ignore-scripts --pack-destination "$work" @mapbox/martini@0.2.0
tar -xOf "$work/mapbox-martini-0.2.0.tgz" package/index.js > "$work/martini.mjs"
node tools/compare_ranges.mjs --metal "$work/geometry.csv" "$work/martini.mjs" > "$work/skyline.csv"
node tools/compare_ranges.mjs --valley $(seq 24000 24127) $(seq 42000 42255) $(seq 50000 50511) > "$work/sweep.csv"
node tools/compare_ranges.mjs --heights > "$work/scales.csv"
node tools/compare_ranges.mjs --heights=35,40,50,60,75 $(seq 80000 80095) > "$work/low.csv"
node tools/compare_ranges.mjs --heights=35,45,60 $(seq 81100 81355) > "$work/holdout.csv"
tail -n +2 "$work/holdout.csv" >> "$work/low.csv"
```

To refresh the published comparison, copy `geometry.csv`, `skyline.csv`, `sweep.csv`, `scales.csv` and `low.csv` into `docs/mountains/data`. Run `python3 tools/mountain_report.py --frames --refresh --portable Dist/Mountains.html`. Open the portable file directly. It includes every comparison photo.
