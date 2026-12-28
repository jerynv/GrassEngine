# Clouds over River Valley

[Watch the 29-second tour](Clouds.mp4) · [Unity views and timings](../../Unity/Documentation~/Clouds.md)

![Sunlight breaking around a thunderhead above the river valley](cumulonimbus.webp)

Start with valley **1337** and summer. In Unreal, press **Space** to look up. In Unity, press **C**. Hold the wind with **B**, then use **comma** and **period** to change the shape without moving the mountains, river or trees. **Z** changes the family. **Shift Z** brings back the weather for this valley and season.

In Unreal, hold **backslash** to compare the original sky with the current one from the same spot. **K** changes the light and **Enter** plays the tour. Each 3.6-second shot follows 54 seconds of wind. The stills below are from the middle of those shots.

Compare [seed 18 at two seconds](light-day.webp) with [the same cloud 80 seconds later](wind.webp) or [seed 114 at two seconds](seed.webp). The camera, sun and landscape stay fixed.

With the wind paused, **K** cycles through [daylight](light-day.webp), [morning](light-morning.webp), [golden hour](light-evening.webp), [mist](light-mist.webp), [silver lining](light-silver.webp), [afterglow](light-afterglow.webp), [storm light](light-storm.webp) and [moonlight](light-moon.webp).

| Valley | Cloud seed | Light | Family |
| ---: | ---: | --- | --- |
| 1337 | 18 | Day | [Cumulus](cumulus.webp) |
| 206 | −244 | Morning | [Cirrus](cirrus.webp) |
| 9000 | 101 | Golden hour | [Lenticular](lenticular.webp) |
| 206 | −244 | Day | [Stratocumulus](stratocumulus.webp) |
| 1337 | 18 | Silver lining | [Cumulonimbus](cumulonimbus.webp) |
| 206 | −244 | Storm | [Mammatus](mammatus.webp) |
| 1337 | 18 | Storm | [Supercell](supercell.webp) |
| 9000 | 101 | Afterglow | [Sea of clouds](sea.webp) |

## Weather from the landscape seed

Try **Shift Z** in summer on seed **1337**, then press **P** once. The puffy cumulus gives way to a stack of lenticular clouds over **1336**. Change to winter to see the same ridge above a sea of clouds.

In Unreal, **G** opens seed entry and **T** changes the season. In Unity, set **Seed** on River Valley Demo and press **Space** to change the season. These seeds select the same cloud families in both demos. The links show Unreal captures at two seconds of wind.

| Seed | Summer | Winter |
| ---: | --- | --- |
| 1337 | [Cumulus](valley-1337-summer.webp) | [Cirrus](valley-1337-winter.webp) |
| 1336 | [Lenticular](valley-1336-summer.webp) | [Sea of clouds](valley-1336-winter.webp) |
| 1345 | [Cirrus](valley-1345-summer.webp) | [Stratocumulus](valley-1345-winter.webp) |
| 12 | [Stratocumulus](valley-12-summer.webp) | [Stratocumulus](valley-12-winter.webp) |
| 133 | [Sea of clouds](valley-133-summer.webp) | [Sea of clouds](valley-133-winter.webp) |
| 7 | [Cumulonimbus](valley-7-summer.webp) | [Sea of clouds](valley-7-winter.webp) |
| 4 | [Mammatus](valley-4-summer.webp) | [Sea of clouds](valley-4-winter.webp) |
| 0 | [Supercell](valley-0-summer.webp) | [Sea of clouds](valley-0-winter.webp) |

## Where the shapes come from

Lovis Odin’s [Cloud Lab](https://github.com/lovisdotio/cloud-lab/tree/ca81df11147cdfc32b9a65cac83fc8c7dc6e5ba3) supplies the eight recipes, the cellular noise and the lighting model. Both ports include the [MIT license](../../Unreal/GrassEngine/CloudLab-LICENSE.txt).

Each seed starts as a set of overlapping ellipsoids. The [C++ port](../../Unreal/GrassEngine/Source/GrassEngine/Public/CloudForm.h) matched all 2,055,208,960 bytes of the original 112 × 80 × 112 fields across [256 seeds](data/forms.csv) and eight families. The [C# port](../../Unity/Runtime/ValleyCloudForm.cs) matched 16 seeds, including both limits of a signed 32-bit integer. These comparisons cover the shapes and their parameters before the engines apply wind, lighting and tone mapping.

Warm wetlands get thunderstorms more often. Winter ridges favour lens-shaped clouds. This is a seeded choice based on the landscape. Wind bends the volume and peels back the edges over time. There’s no fluid simulation.

## What the GPU does

Unreal [erodes the shape](../../Unreal/GrassEngine/Shaders/Private/CloudField.usf) once when the family, seed or erosion changes. A second volume stores sunlight, light from nearby air and how much sky is visible above and below each point. Turning the sun or changing the density refreshes that lighting. Wind moves both fields together. The [material](../../Unreal/Materials/CloudAir.hlsl) checks for empty space before running the [lighting code](../../Unreal/Materials/CloudLight.hlsl). Cloud shadows use the cached density.

The two persistent textures take 8 MiB per sky, plus a shared 3.375 MiB noise tile, before driver padding. The [Unreal editor](../../Unreal/GrassEngine/Source/GrassEngineEditor/Private/CloudCells.h) bakes each slice of the tile in parallel. All 96 slices matched the [Unity volume](../../Unity/Runtime/Resources/GrassEngine/CloudCells.bytes) byte for byte. A level with only grass skips the cloud assets.

Both engines skip fine detail where even the strongest ripple would leave the air clear. The [noise test](../../tests/cloud_cells.cpp) checks that limit against every texel. A filtered sample blends neighbouring texels, so it stays within the same limits.

Unreal handles the view ray, atmospheric haze, occlusion and temporal filtering. The demo keeps [Unreal’s default cloud rendering mode](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-cloud-component-in-unreal-engine) so a ridge can cut through a low cloud. At 4K, a half-size buffer in mode 2 left blocky edges. Doubling the step through empty air also missed narrow strands of backlit cloud.

Unity shares a pair of sky images with the water while the GPU fills the next one in pieces. That saves repeated ray marches as you look around. It works best from the valley floor. A camera inside a cloud will expose the projection. See the [Unity measurements](../../Unity/Documentation~/Clouds.md#gpu-cost) for the cost of building and updating the sky.

## Unreal frame times

These are whole-frame GPU times in milliseconds on an Apple M5 Pro running the packaged Unreal 5.8.3 demo at 1600 × 900 or, for the 4K rows, 3840 × 2160. Each cell gives the median and 95th percentile of 1,080 frames. Select a time to see the frame or a scene name to open the raw measurements.

| View and quality | Clear | Original | Cloud Lab |
| --- | ---: | ---: | ---: |
| [Riverbank, Balanced](data/bank.csv) | [13.45 / 15.52](bank-clear.webp) | [16.58 / 17.59](bank-original.webp) | [15.13 / 17.25](bank-clouds.webp) |
| [Cumulus, Balanced](data/balanced.csv) | [5.38 / 7.69](balanced-clear.webp) | [6.33 / 7.10](balanced-original.webp) | [6.22 / 7.10](balanced-clouds.webp) |
| [Stratocumulus, Balanced](data/stratus.csv) | [6.22 / 8.06](stratus-clear.webp) | [6.62 / 7.56](stratus-original.webp) | [6.71 / 7.55](stratus-clouds.webp) |
| [Cumulus, Fast](data/fast.csv) | [5.87 / 7.97](fast-clear.webp) | [6.73 / 7.86](fast-original.webp) | [6.45 / 7.71](fast-clouds.webp) |
| [Cumulus, Cinematic](data/cinema.csv) | [5.36 / 7.37](cinema-clear.webp) | [8.36 / 8.91](cinema-original.webp) | [8.05 / 8.77](cinema-clouds.webp) |
| [Cumulus 4K, Balanced](data/balanced-4k.csv) | [14.54 / 16.29](balanced-4k-clear.webp) | [25.21 / 27.16](balanced-4k-original.webp) | [26.66 / 29.56](balanced-4k-clouds.webp) |
| [Stratocumulus 4K, Balanced](data/stratus-4k.csv) | [13.72 / 14.67](stratus-4k-clear.webp) | [23.66 / 25.25](stratus-4k-original.webp) | [26.24 / 28.53](stratus-4k-clouds.webp) |
| [Cumulus 4K, Fast](data/fast-4k.csv) | [13.87 / 14.81](fast-4k-clear.webp) | [22.52 / 23.88](fast-4k-original.webp) | [19.80 / 21.07](fast-4k-clouds.webp) |
| [Cumulus 4K, Cinematic](data/cinema-4k.csv) | [13.87 / 14.54](cinema-4k-clear.webp) | [25.29 / 26.96](cinema-4k-original.webp) | [36.00 / 38.81](cinema-4k-clouds.webp) |

Each run uses summer daylight, valley 1337 and cloud seed 18. The three skies follow the same camera path. Each gets three passes of 80 warm-up frames and 360 measured frames, with the order rotated between passes. The sample runs at a fixed simulation step with VSync and dynamic resolution off. The GPU counter comes from `RHIGetGPUFrameCycles`.

**Original** uses the previous demo’s Unreal cloud material at its 0.5 sample scale. The same sun and shadow settings apply to both cloud materials within each row. **Fast** skips projected shadows and the upper wisps in the demo. **Cinematic** spends more samples on the edges and shadows. Cloud cover differs between the old and new skies. GPU clocks also change between passes, so a small difference in the medians can disappear on another run.

GPU time alone can miss a hitch. During an [earlier 4K stratocumulus test](data/stratus-4k-load.csv) the Mac was under memory pressure. The 95th percentile for frame intervals reached 70.45 ms with the original sky and 116.77 ms with Cloud Lab. The corresponding GPU times were 28.79 and 33.48 ms. An [earlier 4K Cinematic test](data/cinema-4k-load.csv) had similar stalls. Both recordings predate the change to edge sampling.

![Late light falling on low cloud between the peaks](sea.webp)

## Reproduce it

From the repository root on a Mac with [Unreal 5.8](../../Unreal/INSTALL.md) and Xcode, build the demo once. Omit the build commands if you already have `Dist/Meadow.app`.

```sh
python3 Unreal/Scripts/meadow.py package
python3 Unreal/Scripts/standalone.py
python3 Unreal/Scripts/valley.py play --app --view 13 --seed 1337
```

The demo starts on **Balanced**. Use **Fast** for a cheaper pass at high resolution or **Cinematic** for close views of backlit edges. To try a storm over the gorge, run the following from the same folder.

```sh
./Play\ Clouds.command --seed 206 --cloud mammatus --cloud-seed -244 --light storm --cloud-quality fast
```

For a still, a timed pass or the whole gallery, use the commands below. The last command records new footage and replaces the gallery’s images, movie and frame data. It needs ffmpeg, ffprobe and cwebp.

```sh
python3 Unreal/Scripts/valley.py look --app --view 13 --cloud cumulus --cloud-seed 18 --cloud-time 2
python3 Unreal/Scripts/valley.py skybench --app --view 13 --cloud cumulus --light day
python3 tools/cloud_report.py --record
```

To compare the geometry with Cloud Lab, check out the revision linked above alongside this repository. This command uses Node and Clang. A mismatch stops the run at the first differing byte.

```sh
node tools/compare_cloud_forms.mjs ../cloud-lab/engine/forms.mjs $(python3 -c 'print(*[i*2654435769 & 0xffffffff for i in range(256)])') > forms.csv
```
