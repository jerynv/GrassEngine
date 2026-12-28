# Grass across distance · 0.3.1

[Compare the renders](index.html) · [Watch the bank](bank.mp4) · [How the shaders work](../../../Unreal/README.md#rendering-details)

![Winter floodplain, with the previous build on the left and the blended version on the right](bank.png)

## The winter bank in motion

Both views come from the packaged Unreal game. The left side is the 0.3.0 habitat tour. The right side uses the same seed, flight, lighting, season and frame from 0.3.1. The floodplain has 223,896 rooted patches and a 71.5 m grass cull limit in both. The more distant blades in the new image are filtered detail on the terrain. They have no independent geometry, animation or shadows.

The [original](winter-before.png) and [updated](winter-after.png) frames are 1600 × 900. Frame 1175 at 30 fps is 39.17 seconds into the mixed habitat tour. The panel on each side is 356 × 266 pixels, starting at column 956 and row 440. The comparison movie places the same crop of both source movies side by side. Its H.264 encoding is for viewing. The measurements use the decoded source frames.

| Measure on the right bank | Before | Blended |
| --- | ---: | ---: |
| Strongest brightness step at the photographed edge | 11.11 | 3.12 |
| Local contrast just above it | 0.76 | 3.81 |
| Median of the strongest steps over the last 60 frames | 10.11 | 3.92 |
| 95th percentile of those steps | 11.11 | 5.47 |

The step is the absolute difference of the average grayscale value in two adjoining strips, each 168 pixels wide and 10 pixels tall. Values range from 0 to 255. The test uses columns 1096–1263 and searches rows 556–577 for the maximum in the photographed frame. Local contrast is the average absolute horizontal neighbor difference in rows 546–561. It checks that smoothing the edge did not leave a flat patch of snow above it.

As the camera moves the boundary travels across the screen. For frames 1128–1187 the search interval grows to rows 534–591 for both films. This includes any other local edges in the window. The strongest step fell in all 60 frames, with a 61% reduction in the median. The first part of the shot passes behind a foreground tree. This is a local measurement of the visible line. It cannot establish that every transition will be invisible at every camera speed or field of view.

[Frame measurements](bank.csv) · [Crop, sample windows and statistics](bank.json) · [Winter ridge before](ridge-before.png) · [Winter ridge after](ridge-after.png) · [Summer ridge before](summer-before.png) · [Summer ridge after](summer-after.png)

The [summer walkthrough](walk.mp4) shows the first 108 frames of the same 4.3 m camera move from ground level. The crops are 464 × 346 pixels, starting at (0, 386) in each 1600 × 900 frame. Both runs keep wind, shadows and anti-aliasing enabled.

### Ground cover across habitats

The [cover fixture](../../../tests/cover.cpp) scatters the same 344,000 candidates in each habitat as the Unreal sample. It checks the support for every ground vertex and evaluates the resulting byte mask on the actual terrain triangles. All [eight accepted clump counts](field.csv) agree with the signed game. The Clang fixture uses Unreal's `-ffp-contract=off` setting so rounding at habitat thresholds agrees with this build.

Of 1,706,676 accepted clumps, 46 were over a zero mask value, all in the outer 12.4 m where plants deliberately taper to the edge. All 223,896 floodplain roots had nonzero mask values. No unsupported vertex, submerged vertex or steep excluded vertex received grass. This checks the mask before the shader applies the bank and viewing distance fades.

## Isolating the mesh changes

A separate [Unreal capture mode](../../../Unreal/GrassEngine/Source/GrassEngine/Private/GrassCapture.cpp) frames three ordinary and three flowering clumps at different rotations. It keeps the camera fixed, with a 40° field of view. Wind, shadows, anti-aliasing, bloom, fog and atmosphere are off. White blades against black isolate the geometry.

The control uses the previous mesh and material assets with the same measurement setup. The updated run uses the signed app. The control uses hierarchical instancing. The updated run uses per-instance GPU Scene selection with the primary camera. The fixture compensates for the 40° lens so the distance scale crosses the same intended boundaries. Each band has 65 samples. The first three vary the level-of-detail distance scale, leaving all six positions fixed. The fourth moves the cull limit through them. Each sample after startup gets four game frames. The clips replay the bottom middle clump at 20 samples per second.

For each adjacent pair, the test counts pixels that switched between black and white in either direction. Counting both directions catches a blade moving sideways even if total area stays the same. Each row reports the maximum across the **entire** sweep for the six clumps together.

| Sweep | Before, pixels | Blended, pixels | Peak reduction |
| --- | ---: | ---: | ---: |
| [LOD 0 → 1](near.mp4) | 15,994 | 2,181 | 86.36% |
| [LOD 1 → 2](middle.mp4) | 17,848 | 2,062 | 88.45% |
| [LOD 2 → 3](far.mp4) | 20,294 | 2,872 | 85.85% |
| [Final cull](cull.mp4) | 14,062 | 2,735 | 80.55% |

In a second check, each clump is evaluated at its own biggest jump in the control. In this fixture all 24 corresponding steps had zero changed pixels for that clump in the new render. Other clumps could still be moving. The numbers above include the gradual motion before the switch. The final four cull samples have zero geometry in both versions.

The C++ [geometry fixture](../../../tests/transition.cpp) compares every surviving triangle with the next mesh, including winding, normal, root, position, shading coordinates, pigment, phase, length and seed-head flag. The [whole-field checks](../../BENCHMARK.md#does-cheaper-geometry-leave-holes) measure a different property, coverage loss against full detail at three camera positions.

### Mixed proportions

A [second set of 260 masks](sizes/after.npz) places tufts scaled to (0.82, 0.82, 1.15), (1, 1, 0.68) and (1.17, 1.17, 0.42) side by side in each row. This tests how grass height and width affect the screen-size calculation. Across all six clumps the biggest one-step changes were 3.41%, 3.50% and 4.79% of initial coverage through the three mesh changes, then 5.54% at the fade. Each [individual clump](sizes/clumps.csv) stayed below 10% per step. These percentages include motion during the morph. [Step counts for varied scales](sizes/sweeps.csv) · [Peaks](sizes/sweeps.json)

### Hierarchical fallback

In a separate copy of the project, setting `r.InstancedStaticMeshes.GpuLod=0` selected [hierarchical instancing](hierarchical/path.txt). The [fixed-view sweeps](hierarchical/sweeps.json) reduced peak changes by 80.55–88.44% on this path. At the old switch points, all [24 individual comparisons](hierarchical/clumps.csv) had zero changed pixels. The fallback uses recent camera positions and may keep changing briefly after a sudden stop. The moving-camera results below apply to the primary GPU path.

[Fallback masks](hierarchical/after.npz) · [Fallback steps](hierarchical/sweeps.csv) · [GPU steps](sweeps.csv) · [GPU clumps](clumps.csv) · [GPU peaks](sweeps.json) · [Mask reader](../../../Unreal/Scripts/measure_transitions.py)

## Shaded blades

An unchanged outline can still flash if the surface normal, pigment or lighting changes. A second capture uses the summer **M_Sedge** material with wind off. Both runs use the same Unreal editor executable in game mode and the same measurement code, with each version's original plugin content. The [probe](../../../Unreal/Scripts/lit_probe.py) creates its material instance only in a temporary copy of the sample. It checks the season and wind values after setting them.

For each step we add the absolute changes in red, green and blue over pixels covered by grass in **either** frame. We divide by the sum of RGB over the grass at the first step of that run. A blade moving from one pixel to another can register both a loss and a gain, so this measure can exceed 100%. The comparison uses the lossless 8-bit game captures. The clips are for viewing.

The two peak columns use all six patches together and search all 64 adjacent pairs. The other columns take the largest individual change among the six patches, each evaluated at its own original mesh switch and normalized by its own initial RGB sum. With static lighting and wind off, every blended value at those switches is below 1%. The grass still moves gradually on the approach.

| Sweep | Peak before | Peak blended | Worst clump at the old switch, before | Same test, blended |
| --- | ---: | ---: | ---: | ---: |
| [LOD 0 → 1](lit-near.mp4) | 32.043% | 4.898% | 86.403% | 0.313% |
| [LOD 1 → 2](lit-middle.mp4) | 35.604% | 4.720% | 101.398% | 0.273% |
| [LOD 2 → 3](lit-far.mp4) | 40.362% | 6.798% | 115.753% | 0.290% |
| [Final cull](lit-cull.mp4) | 28.508% | 6.857% | 100.057% | 0.000% |

[All 1,560 measurements](lit.csv) · [Shading summary](lit.json) · [Capture and analysis code](../../../tools/lit_transitions.py)

## Moving camera

[Watch the approach and retreat](travel.mp4) · [Full traces](travel.csv) · [Per-leg peaks](travel.json) · [Sudden stops](stop.json)

A fixed camera isolates a mesh change but cannot expose a delayed decision as the camera moves. The [test camera](../../../tests/CameraTravel.inl) moves past one stationary clump, then runs the same path in reverse. It records two types of clump at four distances in both directions, with 171 consecutive frames per pass and 120 warmup frames after each cut. That gives **2,736 moving frames per build**. The comparison runs in Unreal’s game renderer at a fixed 60 Hz, 1600 × 900, with a 65° lens, wind and anti-aliasing off. The film plays the plain tuft at half speed with the earlier render on the left.

The numbers below are the largest one-frame changes in **covered area** over all four passes in each row. They include real perspective changes. A silhouette can move without growing, so the CSV also records pixels that changed sides of the silhouette. At the closest handoff, the largest relative area change fell from **27.10% to 2.79%**. Each pair uses its larger area as the denominator. At long range a single vanishing pixel can register as 100%, so the table uses pixel counts.

| Detail change | Speed, m/s | Before, pixels | Blended, pixels |
| --- | ---: | ---: | ---: |
| LOD 0 → 1 | 1.65–1.90 | 2152 | 331 |
| LOD 1 → 2 | 3.65–4.21 | 660 | 107 |
| LOD 2 → 3 | 7.84–9.04 | 117 | 30 |
| Final cull | 21.45 | 35 | 10 |

A second run moves three times faster at the nearest handoff. It records 91 positions, stops, then holds for another 80 frames. Across four passes the earlier build changed up to 5,736 pixels in a single frame after the stop. In the new build no pixels changed over the 320 stationary frames and every position matched its reverse visit. These checks use static, windless silhouettes. Lighting, moving foliage and temporal anti-aliasing can still change a live frame.

The [measurement script](../../../tools/moving_transitions.py) injects the camera path into a temporary copy of the sample. It checks each full-size mask and saves lossless bit-packed crops. The movie is for viewing. The calculations read the [old](travel-before.npz) and [new](travel-after.npz) masks and the [old](stop-before.npz) and [new](stop-after.npz) fast passes.

### Changing the lens

This test holds the camera still and changes the horizontal field of view from 48° to 82° and back, in 0.2° steps. Both grass meshes pass through each of their three projected size thresholds at 60 Hz. The distance limit is independent of the lens. Across all 1,026 matching zoom positions the silhouettes repeated exactly on the return sweep in both builds. During camera travel, the new build also repeated all 1,368 pairs while the old build differed by up to 3,203 pixels at the same position.

Each table entry is the worst one-frame change across both directions and both types of clump. The first two columns count every pixel entering or leaving the silhouette during the entire zoom. The last two measure the change in total area. These can differ when a blade shifts sideways. The middle switch shows a small increase in the peak area change even though fewer pixels flip.

| Detail change | Pixels flipped before | Pixels flipped after | Area change before, px | Area change after, px |
| --- | ---: | ---: | ---: | ---: |
| LOD 0 → 1 | 2,874 | 2,570 | 124 | 119 |
| LOD 1 → 2 | 731 | 392 | 44 | 53 |
| LOD 2 → 3 | 196 | 58 | 18 | 17 |

[All zoom steps](zoom.csv) · [Per-leg measurements](zoom.json) · [Old masks](zoom-before.npz) · [New masks](zoom-after.npz)

## GPU cost

[Paired runs](paired/summary.csv) · [Per-launch statistics and binary identifiers](paired/runs.json) · [All 19 route comparisons](routes.csv) · [Current frame times](../measurements/README.md)

The paired experiment alternates two signed builds on the same Apple M5 Pro at 1600 × 900. A is 0.3.0 and B is 0.3.1. The floodplain and hardwood routes run A, B, B, A followed by B, A, A, B. The chalk downs use the opposite order. Each launch rotates three treatments across three passes each. The full scene includes grass shadows and all vegetation. Lean turns off grass shadows. Terrain includes the sky, river and ground material.

The table reports the median of four launch medians per build. Each launch records 1,080 timed frames per treatment, for 77,760 frames in all. The second block reverses the first because the original floodplain build varied substantially between launches. All results count. The CSV includes arithmetic means and the lowest and highest launch medians. Choose **GPU time** in the [viewer](index.html). A thin line on each bar shows the range. Toggle **Grass shadows** to switch between full and lean on a common scale.

| Scene with shadows | 0.3.0 median GPU (range) | 0.3.1 median GPU (range) | Change |
| --- | ---: | ---: | ---: |
| Floodplain · 1337 | 12.16 ms (12.14–14.02) | 12.57 ms (12.56–12.57) | +0.41 ms (+3.3%) |
| Chalk downs · 5 | 10.50 ms (10.03–10.95) | 10.58 ms (10.14–11.82) | +0.09 ms (+0.8%) |
| Hardwood forest · 17 | 14.90 ms (14.89–15.84) | 15.32 ms (14.80–15.92) | +0.42 ms (+2.8%) |

With grass shadows off, the same routes measured floodplain 11.56 → 11.51 ms, chalk downs 9.40 → 9.28 ms, hardwood forest 13.95 → 14.12 ms. The ground texture stays visible with either shadow setting. The difference in medians is smaller than the full range of repeated launches on several routes.

The [19-route comparison](routes.csv) pairs earlier and later captures by scene, population and resolution. Those two complete series ran at different times. Their run-to-run differences include machine load and clock changes. Use the alternating launches for the closer comparison. Neither experiment isolates a single shader instruction.

## Unity

[Compare the two Metal renders](../../../Unity/Documentation~/Validation.md#crossing-a-detail-boundary). The Unity test uses projected height, three mesh levels and a different fixture. It measured 0.237% and 0.013% residual change in resolved alpha at the respective switches. The Unity values describe just the switch, while the Unreal table reports the largest step anywhere during a change. They cannot be compared numerically. No Unity Editor was installed on the host. The test executes the package shaders on Metal outside the editor.

## Repeat the measurements

From the GrassEngine folder, Python 3 with NumPy and Pillow can replay the packed sequences without an engine. The fixed-camera archives store the first binary mask followed by bit-packed differences against the previous frame. XOR restores the full 1600 × 900 masks. The moving, stopped and zoom sequences store a lossless central crop of 640 × 640 pixels per frame. The optional movie export also needs ffmpeg and ffprobe.

```sh
report=docs/valley/continuity
results="$(mktemp -d)"
python3 tools/moving_transitions.py --replay "$report" --output "$results" --include-stop --include-zoom --movie
for file in travel.csv travel.json stop.json zoom.csv zoom.json; do cmp "$report/$file" "$results/$file"; done
python3 Unreal/Scripts/measure_transitions.py "$report/after.npz" \
  --reference "$report/before.npz" --output "$results"
cmp "$report/sweeps.json" "$results/sweeps.json"
cmp "$report/sweeps.csv" "$results/sweeps.csv"
cmp "$report/clumps.csv" "$results/clumps.csv"
python3 Unreal/Scripts/measure_transitions.py "$report/sizes/after.npz" \
  --sizes --output "$results/sizes"
cmp "$report/sizes/sweeps.json" "$results/sizes/sweeps.json"
cmp "$report/sizes/clumps.csv" "$results/sizes/clumps.csv"
python3 Unreal/Scripts/measure_transitions.py "$report/hierarchical/after.npz" \
  --reference "$report/before.npz" --output "$results/hierarchical"
cmp "$report/hierarchical/sweeps.json" "$results/hierarchical/sweeps.json"
```

For a fresh Unreal measurement use the [built game](../../../Unreal/README.md#build-and-reproduce). The earlier [control masks](before.npz) and [new masks](after.npz) preserve this comparison even without a copy of the old engine project.

```sh
python3 Unreal/Scripts/meadow.py continuity --app
python3 Unreal/Scripts/measure_transitions.py Unreal/Meadow/Saved/GrassCapture/Packaged \
  --reference "$report/before.npz" --output "$results"
```

To capture a fresh moving pass against the saved control, run the following from the project root.

```sh
python3 tools/moving_transitions.py --capture "$report/travel-before.npz" \
  --output "$results" --include-stop --include-zoom --movie
```

To repeat the lighting test, supply the path to the archived 0.3.0 Unreal directory as `OLD_UNREAL`. Both mask archives and `sweeps.json` have to match the assets under test. This example uses the temporary results folder created by the replay command above.

```sh
cp "$report/before.npz" "$report/after.npz" "$results/"
python3 tools/lit_transitions.py capture --source "$OLD_UNREAL" --output "$results/old"
python3 tools/lit_transitions.py capture --output "$results/new"
python3 tools/lit_transitions.py compare --before "$results/old" --after "$results/new" --output "$results"
```

The [capture exporter](../../../tools/transition_evidence.py) rebuilds the clips and data from two sets of original game captures and the two native mask directories. It uses ffmpeg and ffprobe. Supply the archived 0.3.0 ValleyCapture/Packaged directory as `--old-scenes` and its control PNG directory as `--old-masks`. The [timing tool](../../../tools/transition_timings.py) accepts the archived 0.3.0 Dist directory as `--capture` and its measurements directory as `--prior-matrix`. Use `--resume` with `--capture` to validate completed launches and pick up an interrupted experiment with unchanged binaries. Use `--collect` to verify a complete run from the native capture folders. Rebuild the offline viewer from the exported evidence with `python3 tools/transition_view.py --portable Dist/Grass-Transitions.html`.
