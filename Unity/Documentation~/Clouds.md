# Clouds over River Valley

![Summer cumulus behind the central summit on seed 1337](cloud-cumulus.png)

Press **C** in the River Valley demo to frame the sky. **Z** cycles through eight cloud families and [Classic](cloud-classic.png). **Comma** and **period** step through seeds for the same cloud family. **B** stops and restarts the wind. **Shift+Z** restores automatic weather for the landscape seed. **Space** changes the season.

Automatic weather favours wave clouds over winter highlands and thunderstorms in warm, wet valleys. Pick a family under **Clouds** to keep it across seasons. To set a weather seed independently of the landscape, turn off **Follow Landscape Seed**.

Try landscape **1336** in summer for lenticular clouds. The same valley fills with low cloud in winter. In summer, **0** gives you a supercell and **4** gives you mammatus.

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

The [ray marcher](../Runtime/Resources/GrassEngine/ValleyCloudTrace.hlsl) starts with the broad shape. It reads finer noise only when that noise can still change the density. For the smaller banks it can often rule out an entire sample from the height of the cloud top.

The skybox and river blend two complete views of the sky while the GPU builds a third. At 60 Hz and normal wind, each frame refreshes one of 32 groups of rays. The first image holds for about half a second while the next fills. Turning the camera costs no extra projection work.

This sky is meant for views from the valley. A reference plane approximates parallax, so flying through the clouds will expose the projection. Terrain draws in front of the sky. The preview changes sunlight globally without casting individual cloud shadows.

![Stratocumulus over the ridge](cloud-stratocumulus.png)

## GPU cost

These are full-screen sky passes in a standalone Metal harness on an Apple M5 Pro, using the package’s translated shaders at 1,600 × 900 with 4× MSAA. They exclude terrain, CPU work and Unity Editor, which was unavailable. Each value is a median in milliseconds over 96 blocks except the last column, which shows the 95th percentile.

A new sky pays the first two columns once. **Direct march** traces the same volume at every pixel. **Animated** includes one incremental update and the sky draw. Faster wind or lower frame rates can require several updates per frame.

| Family | Density + light | Full projection | Classic | Direct march | Frozen | Animated | Animated p95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Cumulus | 0.695 | 6.662 | 0.039 | 15.974 | 0.103 | 0.384 | 0.450 |
| Cumulonimbus | 1.065 | 8.282 | 0.039 | 23.052 | 0.121 | 0.451 | 0.534 |
| Cirrus | 3.299 | 10.935 | 0.039 | 21.401 | 0.103 | 0.548 | 0.669 |
| Lenticular | 2.904 | 8.781 | 0.039 | 26.272 | 0.123 | 0.469 | 0.589 |
| Mammatus | 1.489 | 7.987 | 0.039 | 41.383 | 0.107 | 0.480 | 0.556 |
| Stratocumulus | 1.472 | 28.662 | 0.092 | 33.750 | 0.127 | 1.038 | 1.146 |
| Supercell | 3.933 | 8.507 | 0.039 | 22.134 | 0.113 | 0.444 | 0.522 |
| Sea of Clouds | 3.623 | 30.742 | 0.089 | 39.189 | 0.122 | 1.120 | 1.227 |

The sun disc follows your light immediately. The clouds and river take the latest light at the start of each projection. At 60 Hz and normal wind a change starts to appear after 0.53–1.07 seconds and finishes blending within 1.6 seconds. A rotating sun adds at most one visibility bake per 32-frame cycle. Colour changes reuse visibility. Frozen clouds still relight, with one texture copy if you pause mid-blend.

The timings use a fixed sun. Changing the seed, family, density or erosion rebuilds a full projection, as does seeking to a specific time.

Moving skies use **31.7–35.5 MiB** of texture data before driver padding and CPU copies. **Classic** releases those textures. Unsupported hardware keeps the previous sky.

![Supercell and dimmed sunlight](cloud-supercell.png)

## Checks

All 128,450,560 scaffold bytes and the noise tile matched Cloud Lab across 16 seeds. A rotating light triggered 11 visibility bakes in 331 steps after setup at 60 Hz. Rendering in one dispatch or seven batches produced identical PNGs for each family. In the top 430 rows, the mean absolute RGB difference from direct marching ranged from **0.26 to 2.46** on a 0–255 scale. Blending adjacent frames differed from a freshly computed midpoint by **0.015 to 0.162**.

See the [timings](cloud-gpu.csv), [image comparisons](cloud-quality.csv) and [reproduction steps](../Tests~/README.md#replay-the-sky).

![Cumulus reflected in moving water at the bank](cloud-river.png)
