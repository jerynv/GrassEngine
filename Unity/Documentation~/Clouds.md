# Clouds over River Valley

![Summer cumulus behind the central summit on seed 1337](cloud-cumulus.png)

Press **C** in the River Valley demo to frame the sky. **Z** cycles through eight cloud families and [Classic](cloud-classic.png). **Comma** and **period** step through seeds for the same cloud family. **B** stops and restarts the wind. **Shift+Z** restores automatic weather for the landscape seed. **Space** changes the season.

Automatic weather favours wave clouds over winter highlands and thunderstorms in warm, wet valleys. Pick a family under **Clouds** to keep it across seasons. To set a weather seed independently of the landscape, turn off **Follow Landscape Seed**.

The picture above uses landscape **1337** in summer. On a standalone River Valley component you can hold that sky with

```csharp
valley.clouds = CloudFamily.Cumulus;
valley.followLandscapeSeed = false;
valley.weatherSeed = 18;
valley.freezeClouds = true;
valley.cloudTime = 2;
```

**Freeze Clouds** seeks to the specified second. Set **Wind** to zero to pause where you are instead. **Cloud Density** controls extinction and **Cloud Erosion** breaks up the edges. Changing the sky leaves the landscape and grass buffers alone.

In **Existing Camera** mode, enable **Replace Existing Sky**, use a Skybox background and assign your directional light as the scene sun. Preview views manage their own lighting and dim the sun under heavy cloud.

![Cumulonimbus at the same weather seed](cloud-cumulonimbus.png)

## How it renders

The [Cloud Lab](https://github.com/lovisdotio/cloud-lab/tree/ca81df11147cdfc32b9a65cac83fc8c7dc6e5ba3) recipes and noise tile ship with the package under the [MIT licence](../Third%20Party%20Notices.md). C# blends ellipsoids on a 112 × 80 × 112 grid. Compute shaders erode it with 96³ cellular noise, fill a 160 × 112 × 160 density field and trace light through a 96 × 72 × 96 visibility field.

The skybox and river blend two complete views of the sky while the GPU builds a third. At 60 Hz and normal wind, each frame refreshes one of 32 groups of rays. The first image holds for about half a second while the next fills. Turning the camera costs no extra projection work.

This sky is meant for views from the valley. A reference plane approximates parallax, so flying through the clouds will expose the projection. Terrain draws in front of the sky. The preview changes sunlight globally without casting individual cloud shadows.

![Stratocumulus over the ridge](cloud-stratocumulus.png)

## GPU cost

These are full-screen sky passes in a standalone Metal harness on an Apple M5 Pro, using the package’s translated shaders at 1,600 × 900 with 4× MSAA. They exclude terrain, CPU work and Unity Editor, which was unavailable. Each value is a median in milliseconds over 96 blocks except the last column, which shows the 95th percentile.

A new sky pays the first two columns once. **Direct march** traces the same volume at every pixel. **Animated** includes one incremental update and the sky draw. Faster wind or lower frame rates can require several updates per frame.

| Family | Density + light | Full projection | Classic | Direct march | Frozen | Animated | Animated p95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Cumulus | 0.716 | 13.910 | 0.039 | 23.458 | 0.104 | 0.621 | 0.721 |
| Cumulonimbus | 1.200 | 15.384 | 0.039 | 29.368 | 0.114 | 0.690 | 0.792 |
| Cirrus | 3.376 | 19.215 | 0.039 | 30.799 | 0.107 | 0.824 | 0.954 |
| Lenticular | 2.976 | 16.097 | 0.039 | 30.975 | 0.109 | 0.703 | 0.825 |
| Mammatus | 1.440 | 8.450 | 0.039 | 44.909 | 0.130 | 0.502 | 0.564 |
| Stratocumulus | 1.456 | 33.406 | 0.097 | 40.049 | 0.161 | 1.204 | 1.336 |
| Supercell | 4.010 | 15.642 | 0.039 | 29.373 | 0.104 | 0.675 | 0.735 |
| Sea of Clouds | 3.556 | 34.626 | 0.094 | 45.299 | 0.163 | 1.254 | 1.336 |

The sun disc follows your light immediately. The clouds and river take the latest light at the start of each projection. At 60 Hz and normal wind a change starts to appear after 0.53–1.07 seconds and finishes blending within 1.6 seconds. A rotating sun adds at most one visibility bake per 32-frame cycle. Colour changes reuse visibility. Frozen clouds still relight, with one texture copy if you pause mid-blend.

The timings use a fixed sun. Changing the seed, family, density or erosion rebuilds a full projection, as does seeking to a specific time.

Moving skies use **31.7–35.5 MiB** of texture data before driver padding and CPU copies. **Classic** releases those textures. Unsupported hardware keeps the previous sky.

![Supercell and dimmed sunlight](cloud-supercell.png)

## Checks

All 128,450,560 scaffold bytes and the noise tile matched Cloud Lab across 16 seeds. A rotating light triggered 11 visibility bakes in 331 steps after setup at 60 Hz. Rendering in one dispatch or seven batches produced identical PNGs for each family. In the top 430 rows, the mean absolute RGB difference from direct marching ranged from **0.26 to 2.46** on a 0–255 scale. Blending adjacent frames differed from a freshly computed midpoint by **0.015 to 0.162**.

See the [timings](cloud-gpu.csv), [image comparisons](cloud-quality.csv) and [reproduction steps](../Tests~/README.md#replay-the-sky).

![Cumulus reflected in moving water at the bank](cloud-river.png)
