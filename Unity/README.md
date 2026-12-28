# Grass Engine for Unity 6 URP

The package includes a river valley, a walkable Highland loch and a meadow. They use a single non-XR Game camera in desktop URP and require compute shaders, instancing and indirect draws.

## Explore the river valley

1. Open a Unity 6 URP project. In Package Manager choose **Install package from disk** and select this folder’s `package.json`.
2. Import **River Valley** in the package’s Samples tab. Create an empty GameObject in a new empty scene, add **Grass Engine → River Valley Demo** and press Play.
3. Focus the Game view and press **C** to see the clouds over the mountains. **Z** steps through eight cloud families and the original sky. **Comma** and **period** change the cloud seed. **B** pauses wind. **Shift+Z** restores automatic weather. **Space** changes the season.

Press **H** to switch to the [Highlands](Documentation~/Highlands.md). **1–4** take you from the lakeshore to the pasture, the bracken slope and the rocky ridge. **T** walks the trail. Use **WASD** to explore on foot.

![The trail overlooking the Highland loch, standalone Metal test](Documentation~/highlands-pasture.webp)

The turf, gravel and rock maps come from [Poly Haven](https://polyhaven.com/) under CC0. See the [material credits](Third%20Party%20Notices.md#highland-terrain).

![A summer cumulus above the valley, landscape seed 1337 and weather seed 18](Documentation~/cloud-cumulus.png)

In the original river valley, right-drag to look, use **WASD** to fly, **Q/E** to descend or rise and **Shift** to accelerate. **O** cycles through three mountain views and **T** follows the river. Press **1–4** for the bank, watershed, flower patches or upper river. **N/P** changes the seed and **Y** jumps to the next habitat.

To keep the landscape and change the sky, turn off **Follow Landscape Seed** and set **Weather Seed**. The [cloud guide](Documentation~/Clouds.md) covers the [Cloud Lab](https://github.com/lovisdotio/cloud-lab) port, animation and GPU cost.

For a runtime-only landscape, skip sample import and add **Grass Engine → River Valley** directly. Use **Existing Camera** with your own lighting and set its far clip plane to 15,000 m. Turn on **Replace Existing Sky** if you want the generated skybox too. The [valley guide](Documentation~/RiverValley.md) covers the eight climates, upper river shapes, seven tree families, five growth states, placement rules, performance limits, API and validation.

![Seed 1337, summer at the river bank, standalone Metal validation frame](Documentation~/cloud-river.png)

![The same summer valley viewed from the overlook with the Classic sky](Documentation~/mountains-overlook.png)

Seed 1337 puts a 3,599 m summit behind the river. Set **Mountain Relief** on the demo or the runtime component and use **Rebuild** to change the skyline while keeping the same banks and trees. See [how the ranges are built and timed](Documentation~/MountainRanges.md) and the separate [grass measurements](Documentation~/Validation.md). These images use the package’s meshes and shaders in a standalone Metal probe. Unity Editor was unavailable.

Compare [the hard cutoff](Documentation~/winter-ridge-hard.png) and [the gradual transition](Documentation~/winter-ridge-smooth.png) at the same winter viewpoint. Both select 20,852 tufts. Look across the river, below the tall pines.

## Try the meadow

1. Open a Unity 6 URP project. In Package Manager choose **Install package from disk** and select this folder’s `package.json`.
2. Open the package’s Samples tab and import **Rolling Meadow**.
3. Create a new empty scene, add an empty GameObject, attach **Grass Engine → Meadow Demo**, and press Play. No material or compute shader assignments are required.
4. In Game view, watch the moving contact press down the grass and the track recover. Toggle **Walk Through**, **Camera Glide** and **Cast Shadows** in the Inspector. The demo uses the main camera and a directional light when available, restoring their settings on disable. It creates temporary replacements in an empty scene.

The sample generates a 64 m terrain and plants a 48 × 48 m central field at 6 tufts per metre along each axis. That gives 82,944 roots, 1,296 patches and 995,328 candidate blades before visibility and detail selection. Ground, grass buffers and generated meshes are runtime objects.

## Place a field in another scene

Attach **Grass Field** to a GameObject, point **View Camera** at a non-XR Game camera or tag one MainCamera, then Play. Without a Terrain, grass sits on the horizontal plane at the object’s Y. The field uses the transform’s world position and yaw. Size is in metres, independent of transform scale and tilt. Use a ground surface under the blades.

- **Ground** accepts one Unity Terrain. Only the overlapped height and hole samples are fetched. Roots outside it, inside holes or above **Max Slope** are discarded. Root heights are bilinear and the tuft footprint follows the local tangent. Very sharp terrain breaks and hole margins can intersect individual blades.
- **Density Mask** is optional. Assign a readable linear texture with red 0 for bare soil and 1 for full density. It maps across the full field in local XZ space. Filtering and wrap mode follow the texture import settings.
- **Tufts Per Metre** controls spacing along both axes. Doubling it roughly quadruples planted roots. **Blade Height** and **Blade Width** use metres. Select the component’s **Rebuild** action in Play mode after changing the footprint, shape, mask, seed, transform, material, compute resource or terrain. Scripts can call `field.Rebuild()`. Rebuilding performs synchronous CPU work.
- **Near Pixels** and **Mid Pixels** set the approximate projected heights where each blade transition finishes. Raising them favors cheaper geometry. **Draw Distance** is an outer limit in metres. Each tuft shrinks over the last 45% of its own range. Nearby shadows taper independently. The shadow caster radius is capped at 80% of draw distance. Set **Shadow Distance** to zero to remove the separate shadow draw. Receiving shadows depends on the URP asset and light.
- **Interactor** takes a Transform near the feet. Radius is measured in metres. Recovery holds up to 16 recent contact samples. At high movement speeds, small radii or low frame rates the samples can separate. Zero recovery gives a live contact only. **Wind Direction** is world XZ. Wind speed is in metres per second. Wind strength controls lateral bend as a fraction of plant height.
- A custom material should use **GrassEngine/GeometricGrass**. Its base, new growth, dry tip and transmission colors can be tuned. The default resources live under `Runtime/Resources/GrassEngine`. Compute overrides with the original `CullPatches` and `CullTufts` kernels keep the old transitions. To support smooth transitions, also implement `CullTuftsSmooth` with the package’s packed `_Blend` output. The root, motion, visible ID and original mesh streams keep their previous layouts.

Visibility, wind, contact and shadows update every frame. The package supports one camera per field. Scene view, camera stacks, XR, terrain streaming, built-in pipeline, HDRP and mobile are outside this implementation. It lights foliage with the main light and spherical harmonics, with matching depth, normal, shadow and motion vector passes. It does not accumulate arbitrary additional lights.

## Cost model

A GPU pass tests one bounding sphere per 8 × 8 tile. Its accepted count becomes an indirect dispatch for one workgroup per surviving tile. Each lane owns one stored tuft. The second pass rejects holes and distant roots, computes wind and contact once per surviving tuft, then writes indices into three detail lists and an optional shadow list. The runtime never reads GPU counters back to the CPU.

| Mesh | Blades per tuft | Segments per blade | Triangles per tuft |
| --- | ---: | ---: | ---: |
| Near | 12 | 4 | 84 |
| Mid and shadow | 8 | 2 | 24 |
| Far | 4 | 1 | 4 |

As a tuft recedes, retained blades widen and their intermediate vertices move onto the next mesh’s bent, twisted edges. Four surplus blades shrink toward their own roots. This happens inside one active grass mesh per visible tuft. The renderer keeps the same three colour submissions and optional shadow draw throughout. Thresholds depend on projected height and fixed root orientation. The motion vector pass tracks the previous wind, deformation and visibility by permanent root ID and discards stale history.

The valley’s ground shader uses the planted mask and seasonal colour as grass recedes. A standalone **Grass Field** leaves your ground material alone. The rolling sample supplies its own mottled Terrain layer. Paint a matching base under other fields where distant soil will be exposed.

At most 16,384 patches fit one field. Each padded root slot costs 32 bytes of static data, 32 bytes of double-buffered motion and 8 bytes of double-buffered shape data. Four 4-byte index lists are allocated per living tuft. Patches and the indirect dispatch list use another 20 bytes per patch. At default density that is about 6.99 MiB of GPU buffers excluding driver overhead, meshes and startup staging. The new static edge data for all three shared meshes adds 5 KiB per field. Split large terrain into fields or lower the density.

Use the Unity Profiler, GPU Recorder or platform tools on a standalone build. In the Frame Debugger, inspect the indirect draws, shadow pass and motion vectors. Compare equal camera paths, visible coverage, light and quality settings. The package ships with a [CPU fixture and Metal probe](Tests~/README.md).
