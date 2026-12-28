# From the landing to the ridge

Import the **River Valley** sample, add **Grass Engine → River Valley Demo** to an empty GameObject and press Play. In the Game view press **H**. To start here each time, choose **Highlands** under **Landform** before pressing Play.

On seed 1337 the path climbs from a gravel beach to a ridge 806 m above the loch. Walking the bends covers about 2.13 km. **T** follows the trail uphill. Hold **Shift** to move faster. Manual input takes over anywhere along the trail.

![Landing on the eastern shore, summer](highlands-bank.webp)

| Key | Stop |
| --- | --- |
| 1 | Landing near the birches on the eastern shore |
| 2 | Walled pastures and the path back down to the water |
| 3 | Copper bracken on the open hillside |
| 4 | Broken rock and the crest above the loch |

![The path across the pasture](highlands-pasture.webp)

Right-drag to look. **WASD** follows the terrain at walking height. **E** adds height above the ground and **Q** brings you back down. The sample skims the water when crossing the loch. **O** cycles higher views. **C** looks toward the sky. **Space** steps through the seasons and **Z** changes clouds. **N/P** selects a new landscape seed. Press **H** again to return to the original [river valley](RiverValley.md).

![Bracken and rough moorland](highlands-bracken.webp)

## Using it in a scene

Select **Highlands** on a **River Valley** component. The local origin is beside the landing. The loch runs along +Z, water lies to the west and the walk heads east. The terrain covers 12.8 km across and 14.5 km along the valley. Sampling is finest near the shore and trail. A coarser continuous mesh carries the surrounding slopes and the far side of the loch.

Use **Existing Camera** to keep your light and camera settings. Set the far clip to at least 15,000 m near the trail. Enable **Replace Existing Sky** if you want the [generated sky](Clouds.md). Adjust **Mountain Relief** before Play or call `Rebuild()` after a change. Building the terrain and cooking mesh colliders are synchronous. Reserve rebuilds for landscape changes.

```csharp
if (valley.TryHighlandTrail(0.5f, out var point))
{
    // Ground position halfway east, in world metres.
    player.position = point + Vector3.up * 1.75f;
}

if (valley.TrySurface(probe.position, out float groundY, includeWater: false))
    Debug.DrawLine(probe.position, new Vector3(probe.position.x, groundY, probe.position.z));
```

- `GroundBounds` gives the world X/Z extents. `RiverValley.Width` still describes the original river square.
- `TryHighlandTrail` clamps eastward progress from 0 to 1. `TrySurface` uses the exact diagonal in each terrain cell and includes the water by default. `TryWalkingSurface` also tests the rock and wall collider when **Ground Collision** is enabled. The sample camera follows the top of obstacles. It does not simulate a character controller.
- `TryCurrent` reports still water and depth on the lake. `TryRiverPoint` returns false here. `TryPlant` includes the trees, shrubs and bracken. A weather change keeps all their roots in place.

![Fractured stone above the loch](highlands-ridge.webp)

## Cost and image checks

Grass stays in a moving window around the camera. At 3.75 tufts per metre, the cache holds 246,016 root slots in 3,844 patches. It updates only incoming strips beyond the 56 m draw limit. Crossing a block takes about 4.27 m. A stationary camera uploads no new roots. A teleport can refill the whole window and discards any stale grass motion. In a 240-step .NET run along the trail, refreshing strips averaged 338,496 bytes of changed data per step with zero measured managed allocations. This excludes the Unity buffer upload.

The images use seed 1337, summer, Cumulus seed 18 and two seconds of wind and cloud time. The standalone Metal probe renders the package meshes and translated URP shaders at 1600 × 900 with 4× MSAA. It reads the [Poly Haven terrain scans](../Third%20Party%20Notices.md#highland-terrain) without platform texture compression. Unity Editor was unavailable. See the [fixture instructions](../Tests~/README.md) to reproduce the checks.

We timed the terrain and outcrops on an Apple M5 Pro. Each run draws 1,166,970 triangles per pass. The shader skips gravel and close rock textures where their blend weight reaches zero. The control reads all the same textures everywhere. The largest difference after resolve was one 8-bit channel step.

| Stop | Selective median | Selective p95 | All layers median | All layers p95 |
| --- | ---: | ---: | ---: | ---: |
| Landing | 0.836 ms | 2.042 ms | 4.515 ms | 8.761 ms |
| Pasture | 1.290 ms | 2.158 ms | 10.434 ms | 13.121 ms |
| Bracken | 0.835 ms | 0.984 ms | 6.568 ms | 6.870 ms |
| Ridge | 1.011 ms | 1.307 ms | 9.490 ms | 10.236 ms |

The [raw timings](highlands-metal.csv) keep all 108 paired samples per view across three runs, including a 5.09 ms pasture spike. These are isolated Metal pass times. They exclude water, vegetation, sky, shadow map generation and engine work.
