# Reproduce the Unity package checks

This directory ends in a tilde so Unity ignores the native probe and command-line test entry point.

## Portable CPU fixture

With .NET 8, run the following from the Unity package root. The executable compiles the actual layout, mesh builder and sample terrain without requiring Unity assemblies.

```sh
dotnet run --project "Tests~/MeadowChecks.csproj" -c Release
```

Set `VALLEY_SWEEP=512` to add the longer drainage, plant census, mountain seam and triangle winding checks. The first 48 seeds also get a dense skyline comparison across 2,048 bearings each. Pass a directory after `--` to export the meadow GPU fixture. An optional second directory exports the valley, followed by an optional signed integer seed. The tests validate native data layouts, overlapping and rotated grids, slopes, exclusions, repeatability, LOD correspondence and the sample terrain. They also check connected water, downhill grades, all tree families and growth states, seasonal atlas data, procedural meshes and riverbank masking. The test executable targets .NET 8. Validation used Roslyn and the .NET 10 runtime bundled with Unreal 5.8 with major-version roll-forward enabled. Runtime and sample assemblies were compiled separately against the .NET Standard 2.1 API.

## Optional standalone Metal probe

The probe needs a Metal Mac, Xcode command-line tools, Python 3.9 or newer, [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross), and DXC with SPIR-V output. The measured build used SPIRV-Cross 1.4.370.0 and the DXC library bundled with Unreal Engine 5.8. There are no package runtime dependencies on these tools.

For headers, set `GRAPHICS` to a local checkout of [Unity Graphics](https://github.com/Unity-Technologies/Graphics/tree/7df184c4d06701cf7e1782ef585f4e0d506331e5) at revision `7df184c4d06701cf7e1782ef585f4e0d506331e5` or `52dcb5726277b769559de8bf0155f7b021bea913`. Only the core, universal and universal-config shader includes under `Packages` are needed. Set `CG_INCLUDES` to the directory containing Unity 6’s [UnityIndirect.cginc](https://github.com/chsxf/unity-built-in-shaders/blob/6000.0/Shaders/CGIncludes/UnityIndirect.cginc). Toolchains and third-party headers stay outside this package.

From the package root, use a new scratch directory. The script writes translated sources, SPIR-V, binaries and PNGs there.

```sh
GRASS_PACKAGE="$PWD"
GRASS_SCRATCH="$(mktemp -d)"
dotnet run --project "$GRASS_PACKAGE/Tests~/MeadowChecks.csproj" -c Release -- "$GRASS_SCRATCH/fixture"
cd "$GRASS_SCRATCH"
python3 "$GRASS_PACKAGE/Tests~/Metal/prepare.py" \
  --graphics "$GRAPHICS" --cg-includes "$CG_INCLUDES" \
  --ue-engine "/Users/Shared/Epic Games/UE_5.8/Engine"
./TransitionProbe
./MetalProbe 4 1 5 2 landscape.png
./MetalProbe 4 1 6 2 landscape-contact.png
./MetalProbe 4 1 0 2 lod-msaa.png
./MetalProbe 4 1 1 2 full-msaa.png
./MetalProbe 4 1 2 2 away.png
./MetalProbe 4 1 3 2 contact.png
python3 "$GRASS_PACKAGE/Tests~/Metal/paired.py"
```

Use `--dxc /path/to/dxc` in place of `--ue-engine` for a separate compiler. Use `--spirv-cross /path/to/spirv-cross` to override the default executable. The driver extracts the shared HLSL and each pass directly from the package. It compiles the D3D11 macro path to SPIR-V with DXC and translates the base stages into Metal. The runtime probe binds constants to the offsets emitted for the pinned headers and compiler. A different compiler or header version can change the layout. Check the generated Metal buffer declarations before using alternate toolchains.

Arguments are sample count (1 or 4), frame count, fixture mode, starting wind time in seconds, and output PNG. The timing tests use no MSAA. Mode 0 enables projected LOD on the flat field. Mode 1 forces the near mesh for all visible tufts. Mode 2 faces away from the field. Mode 3 checks contact and off-camera shadow candidates. Mode 4 alternates LOD and full detail in pairs after a 120-frame warmup. Modes 5 and 6 add the rolling sample terrain and a procedural background with and without contact.

`TransitionProbe` takes no arguments. Use the current C# fixture including the three `parents*.bin` edge streams. It sends two 16,384-position sweeps through `CullTuftsSmooth`, repeats each with changed wind time and tests list membership, monotone range fades and the two topology endpoints. It renders a single tuft in four orientations using the package’s forward stage, exercises the shadow caster with a nonzero normal bias and verifies motion with valid and stale previous-frame tags. It fails if endpoint alpha or RGB error exceeds 1% of the incoming silhouette, using the normalization in [the measurements](../Documentation~/Validation.md#crossing-a-detail-boundary).

Timing uses each completed Metal command buffer’s `GPUEndTime - GPUStartTime`. The probe waits between frames to inspect failures and record measurements. This deliberately differs from an engine’s pipelined frame scheduling. The package itself has no synchronous count readback.

`paired.py` executes three 840-frame trials and saves `paired.csv` and `paired-summary.json` in the working directory. Each trial discards 120 frames and compares the remaining 360 pairs. The script checks order, wind time, visible counts and triangle counts before calculating the median and nearest-rank p95. For a single trial, run `./MetalProbe 1 840 4 2 paired.png trial.csv`. The sixth argument requests per-pair data for mode 4.

[Recorded measurements and limitations](../Documentation~/Validation.md).

## Render the seeded valley on Metal

Start in the package root with the same header and compiler paths described above. By default the standalone probe renders a single frame. The optional timing run is described below. Reserve a few hundred megabytes in the temporary directory for the generated fixture and compiler outputs.

```sh
GRASS_PACKAGE="$PWD"
GRASS_SCRATCH="$(mktemp -d)"
dotnet run --project "$GRASS_PACKAGE/Tests~/MeadowChecks.csproj" -c Release -- \
  "$GRASS_SCRATCH/fixture" "$GRASS_SCRATCH/valley" 1337
cd "$GRASS_SCRATCH"
python3 "$GRASS_PACKAGE/Tests~/Metal/prepare.py" \
  --graphics "$GRAPHICS" --cg-includes "$CG_INCLUDES" \
  --ue-engine "/Users/Shared/Epic Games/UE_5.8/Engine"
python3 "$GRASS_PACKAGE/Tests~/Metal/valley.py" \
  --graphics "$GRAPHICS" --cg-includes "$CG_INCLUDES" \
  --ue-engine "/Users/Shared/Epic Games/UE_5.8/Engine"
./ValleyProbe 0 2 river-spring.png
./ValleyProbe 1 0 river-summer.png
./ValleyProbe 1 3 river-rapids.png
./ValleyProbe 2 1 river-autumn.png
./ValleyProbe 3 0 river-winter.png
./ValleyProbe 3 4 winter-ridge-hard.png --hard
./ValleyProbe 3 4 winter-ridge-smooth.png
./ValleyProbe 1 5 mountains-overlook.png
./ValleyProbe 1 6 mountains-north-face.png
./ValleyProbe 1 7 mountains-high-pass.png
```

Pass the same DXC and SPIRV-Cross options to both Python scripts. `prepare.py` builds the grass stages and DXC driver used by `valley.py`. The arguments select season (0 spring, 1 summer, 2 autumn, 3 winter), camera (0 river bank, 1 watershed, 2 meadow edge, 3 upper river, 4 fixed ridge, 5 overlook, 6 north face, 7 high pass, 8 cloudscape) and destination PNG. The probe defaults to the Classic sky so the original gallery commands remain valid. The optional `--hard` control selects the original `CullTufts` kernel, hard mesh switches and no distant meadow tint. Camera 4 looks from (−16, 17, −75) toward (−3, 0, −20) in the seed 1337 valley.

To reproduce the other gallery images, export the fixture again with the corresponding seed. The shader build is shared across seeds. Run `./ValleyProbe 1 CAMERA OUTPUT.png` for the summer views.

| Seed | Camera | Gallery subject |
| ---: | ---: | --- |
| 76081 | 0 / 3 | Wet glen / river island |
| 0 / −1 | 3 | Point bar / deep pool |
| 9 / 13 | 1 | Fire regrowth / chalk downs |
| 10 / 6 | 0 | Red gorge / lowland fen |

See [the valley validation notes](../Documentation~/RiverValley.md) for render settings and limitations.

## Replay the sky

Use the seed 1337 scratch folder and compiler steps above. The fixture contains the raw distance grids, sky parameters and dimensions produced by the C# generator. To try a different weather seed without touching terrain, set `CLOUD_SEED` in the environment for the .NET fixture command.

```sh
./ValleyProbe 1 8 cloud-classic.png
./ValleyProbe 1 8 cloud-cumulus.png --cloud 0 2
./ValleyProbe 1 8 cloud-cumulonimbus.png --cloud 1 2
./ValleyProbe 1 8 cloud-stratocumulus.png --cloud 5 2
./ValleyProbe 1 8 cloud-supercell.png --cloud 6 2
./ValleyProbe 1 0 cloud-river.png --cloud 0 2
python3 "$GRASS_PACKAGE/Tests~/Metal/clouds.py"
python3 "$GRASS_PACKAGE/Tests~/Metal/clouds.py" --measure
```

The family IDs are 0 cumulus, 1 cumulonimbus, 2 cirrus, 3 lenticular, 4 mammatus, 5 stratocumulus, 6 supercell and 7 sea of clouds. The final number is cloud time in seconds. `--cloud-direct` marches rays per fragment. `--cloud-slices` builds the same frozen projection in seven batches of unequal size. `--cloud-blend` samples halfway between two keyframes starting at the specified time.

`--cloud-shift` translates the skybox observer and volume together by (4096, 512, −8192) metres. `--cloud-season` changes the season after building a summer projection. The script checks both cases against fresh renders.

`--cloud-rotate` blends the current sky with a relit projection. `--cloud-hold` rebuilds the second image in 32 slices and copies the blend into the spare texture. The check compares the sky and the river after both operations. The .NET clock tests exercise changing illumination, paused wind and frozen simulation time.

The image check needs Pillow for numerical comparisons. It checks exact agreement between full and sliced dispatches, renders a second instant, and writes `cloud-quality.csv` with mean absolute and root mean square RGB errors. The separate timing run uses the standard Python library and writes `cloud-gpu.csv`. [Measurement conditions](../Documentation~/Clouds.md) explain the columns.

The probe rotates the order of the six measurements and discards the first six blocks. Classic and Frozen each use ten draws per command buffer, divided by ten. The other measurements each use one operation per command buffer, timed between Metal’s GPU start and end timestamps.

The default .NET checks include Cloud Lab’s eight seed 18 grid checksums and the three-frame scheduler. For a byte-level comparison with the original generator, use a local checkout of [Cloud Lab at ca81df1](https://github.com/lovisdotio/cloud-lab/tree/ca81df11147cdfc32b9a65cac83fc8c7dc6e5ba3) and Node.js. Set `CLOUD_LAB` to its root and `CHECKS_DLL` to the compiled MeadowChecks.dll.

```sh
node "$GRASS_PACKAGE/Tests~/compare_cloud_forms.mjs" "$CLOUD_LAB/engine/forms.mjs" "$CHECKS_DLL"
```

This compares all 128 grids, their offsets, physical bounds and extinction coefficients for the same 16 seeds used in the C++ test. It also compares the raw 96³ noise tile.

## Compare the mountain passes

Start with the seed 1337 fixture and compiled probe above. The previous implementation comes from the repository at `b3e95be`. The commands below extract only its Unity source and tests into scratch space.

```sh
cd "$GRASS_SCRATCH"
mkdir -p previous
git -C "$GRASS_PACKAGE" archive b3e95be Runtime 'Tests~' 'Samples~' | tar -xf - -C previous
dotnet run --project previous/Tests~/MeadowChecks.csproj -c Release -- \
  previous/fixture previous/valley 1337
cp previous/valley/scene.bin valley/previous.bin
./ValleyProbe 1 5 mountains-previous.png --previous
python3 "$GRASS_PACKAGE/Tests~/measure_ranges.py" previous mountains-cpu.csv
python3 "$GRASS_PACKAGE/Tests~/Metal/measure_ranges.py" mountains-gpu.csv
```

The CPU comparison builds the previous and current geometry in one .NET process, each with its own namespace. The GPU comparison uses the same camera matrices, render targets and season for all treatments. It reads the exported dense control from `valley/dense.bin`. Each command buffer contains 24 complete forward passes, including clear and resolve. See [measurements and limitations](../Documentation~/MountainRanges.md).

## Highlands

In the same scratch directory as `ValleyProbe`, use the literal fixture name `highlands`. The generator writes the four cameras, rolling grass windows, lake, vegetation, stone, land and clouds. Use the current `valley.py` build so the `Fells` directory contains the packaged 1K JPEGs.

```sh
HIGHLANDS_SWEEP=128 dotnet run --project "$GRASS_PACKAGE/Tests~/MeadowChecks.csproj" \
  -c Release -- fixture highlands 1337
python3 "$GRASS_PACKAGE/Tests~/Metal/highlands.py" --time
```

Omit the environment variable for the short run. The optional sweep covers the signed seed range and relief values of 0.5, 1 and 1.3. The `HIGHLAND` row reports seed, relief, summit height, accumulated ascent, route length, steepest sampled rise/run, its X, then tree, shrub and fern counts. The `SWARD` row reports root slots, patch slots, median and p95 CPU milliseconds, mean dirty bytes per move and total measured managed allocation. Timings cover 240 moves along the trail after 16 warmups and exclude Unity's buffer upload.

Without `--time`, the script still renders each stop and compares the selective terrain shader with the all-layer version. The four `highlands-*.png` images use summer, weather family 0 and time 2. For another season or family use `./ValleyProbe 3 3 winter-ridge.png --highlands-check 3 2`. The first two arguments are season and camera, each zero-based. Cameras 0–3 match the demo's 1–4 stops.

The timing option writes `highlands-cost.csv` with paired GPU timings. It runs six warm-up pairs and 36 measured pairs per camera, alternating order. Each sample averages eight terrain draws with all ground and stone batches, depth testing, a precomputed directional shadow map and a 4× MSAA resolve. Compare those draws only. Water, sky, vegetation, shadow rendering and Unity's frustum culling are excluded.

For the [recorded timings](../Documentation~/highlands-metal.csv) we ran the script twice from the bank, saving each CSV separately, then once with `--time --reverse` from the ridge. That option writes `highlands-reverse-cost.csv`. Pool all 108 block means per stop from the three runs. The table uses the median and nearest-rank 95th percentile for each treatment.
