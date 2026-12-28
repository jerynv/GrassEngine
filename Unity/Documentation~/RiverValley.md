# River Valley in Unity 6 URP

**Seed 1337** creates a 192 × 192 m mountain valley with two connected channels, a grass floodplain, mixed woodland and exposed slopes. The [two mountain ranges](MountainRanges.md) extend 13.4 km from the centre. Positive Z points upstream. The component’s world position sets the centre. Rotation, scale and later transform changes do not move the generated world.

![Seed 1337 in autumn, looking upstream from the watershed view](river-autumn.png)

The pictures in this guide use **Classic**. [See the new skies over the same valley](Clouds.md). All are 1600 × 900 standalone Metal renders of the Unity package’s procedural geometry and shader code. See [what was verified](#validation) for the rendering conditions.

## Start in an empty scene

Install the package through Package Manager by selecting `package.json`. Use a Unity 6 desktop URP project with the Universal Renderer and linear colour space. Pick one of these starting points.

- For exploration, import the **River Valley** sample. Add **Grass Engine → River Valley Demo** to an empty GameObject, enter Play mode and focus Game view. The demo creates the landscape and manages exploration.
- For an existing world, add **Grass Engine → River Valley** directly. Set **View** to **Existing Camera** and supply **View Camera** or a camera tagged MainCamera. This preserves the scene’s original lighting, sky and clip planes. To use only the generated sky, enable **Replace Existing Sky** and set the camera background to Skybox. Set the camera’s far clip to at least `RiverValley.RecommendedFarClip` (15,000 m) to see the whole skyline. Supply a directional light and enable main-light shadows in the URP asset for shadowed foliage.

Preview views use the main or assigned camera and a directional light when available. They create temporary replacements in an empty scene, set the scene’s skybox and restore borrowed settings on disable. Use a single preview at a time. The generated objects and resources are released when the component is disabled. The field runs in Play mode.

| Demo control | Action |
| --- | --- |
| Right mouse drag | Look around |
| WASD or arrow keys | Fly forward, back and sideways |
| Q / E | Move down / up |
| Shift | Accelerate |
| T | Follow the main channel upstream. Manual movement cancels the tour |
| 1 / 2 / 3 | Return to river bank / watershed / meadow edge |
| Space | Cycle spring, summer, autumn, winter |
| 4 | Frame the upper river |
| O | Cycle through Overlook, North Face and High Pass |
| C | Frame the sky above the highest ridge |
| Z | Next cloud family, including Classic |
| , / . | Previous or next cloud seed. Keep the current family and landscape |
| B | Pause or resume wind |
| Shift+Z | Return to automatic weather and follow the landscape seed |
| N / P | Go to the next or previous signed seed and regenerate |
| Y | Jump to the next habitat. Reuse the resulting seed to regenerate it |

The demo selects Unity’s Input System when enabled and otherwise supports the legacy Input Manager. The Inspector also exposes **River Tour**, **Speed**, **Wind**, **Seed**, **View** and **Season**. The tour follows the channel centre and the free camera stays above terrain and water. Trees and rocks are visual scenery, so the free camera can pass through them.

Press **H** for the [Highlands](Highlands.md). The same component and sample controls work there. The following habitat and river measurements apply to the original **River Valley** landform.

## Different seeds and seasons

A seed changes the channel path, tributary side, relief, stand boundaries, individual plants, atlas artwork and climate. The climate changes moisture, woodland cover, tree preferences and atmospheric haze. Local site conditions still matter. Willows prefer wet banks, the sunny understory gets wildflowers, reeds favour the shoreline, and ferns grow in damp woodland.

| Seed | Climate | Press 4 to see | Trees | Willow | Pine + spruce | Maple |
| ---: | --- | --- | ---: | ---: | ---: | ---: |
| 1337 | Pine Highlands | [Rapids](river-rapids.png) | 300 | 22 | 162 | 27 |
| 0 | Sunny Meadow | [Point bar](river-bar.png) | 225 | 15 | 76 | 31 |
| −1 | Mixed Forest | [Deep pool](river-pool.png) | 300 | 29 | 97 | 50 |
| 76081 | Wet Glen | [River island](river-island.png) | 300 | 32 | 105 | 25 |
| 13 | [Chalk Downs](river-downs.png) | Point bar | 163 | 7 | 68 | 28 |
| 9 | [Fire Regrowth](river-regrowth.png) | River island | 300 | 21 | 101 | 27 |
| 6 | [Lowland Fen](river-fen.png) | Deep pool | 234 | 43 | 52 | 25 |
| 10 | [Red Gorge](river-gorge.png) | Rapids | 300 | 26 | 82 | 23 |

The downs have long, low folds and a lighter ground palette. The fen has a low water gradient, high soil moisture, willow stands and taller reeds. The gorge has layered red rock and a steeper river. A single seeded burn mask controls fire regrowth, including charred ground and bark, reduced grass cover, standing snags, downed logs, birch saplings and pink flowers. Seed 9 has 76 snags and 44 logs.

![Recovering hillsides and connected river channels in seed 9](river-regrowth.png)

![Wet Glen, seed 76081 in summer](river-wet-glen.png)

Young trees have slimmer stems and smaller crowns. Mature trees carry a full scaffold. Veterans have thicker stems, more lean and occasional dead limbs. Snags have a splintered trunk and bare branch stubs. Fallen trees lie in six connected sections along dry, gently sloping ground. These are seeded snapshots of growth and health. They do not advance with elapsed game time.

Oak grows spreading forks, birch has pale marked bark, maple has ascending limbs, and willow has hanging curtains. Spruce carries deep whorls, pine holds a higher crown and larch forms a more open spire. Hazel, hawthorn and dogwood form the shrub layer. The ground layer includes flower patches with five colour families, reed stands with seed spikes, and radial fern fronds.

![Spring wildflower patches from the Meadow Edge view](river-spring.png)

Season changes update shared materials while retaining the world layout. Spring thins the emerging canopy. Summer fills it. Autumn sheds a fraction of leaves and changes colour by family. Winter drops the remaining broadleaf and larch foliage, retains pine and spruce, and frosts terrain, needles and grass. The river continues flowing.

| Summer | Winter |
| --- | --- |
| ![Summer at the river](river-summer.png) | ![Winter from the same camera](river-winter.png) |

## Runtime API

Assign the `RiverValley` component from a scene or get the sample’s `RiverValleyDemo.Valley` during Play. The example moves a marker to the main channel and samples the bed below it.

```csharp
using GrassEngine;
using UnityEngine;

public class RiverMarker : MonoBehaviour
{
    public RiverValley valley;

    void Start()
    {
        valley.season = ValleySeason.Autumn;
        if (valley.TryRiverPoint(0.5f, out Vector3 water) &&
            valley.TrySurface(water, out float bedY, includeWater: false))
        {
            transform.position = water;
            Debug.Log($"Channel depth {water.y - bedY:F2} m");
        }
    }
}
```

- **Seed** accepts signed 32-bit integers. A seed change regenerates the scene on the next update. For immediate access to a new layout, assign `seed` and call `Rebuild()` once. Rebuilding is synchronous. Avoid changing the seed each frame.
- **Season**, **Wind** and **Interactor** update live. An interactor near the player’s feet presses the GPU grass. Set **Grass Density** between 1 and 5 tufts per metre on each axis, then call **Rebuild**. Lower values reduce both placement and draw costs.
- **Clouds** selects an automatic or fixed sky. Turn off **Follow Landscape Seed** to set **Weather Seed** directly. `EffectiveWeatherSeed` and `ResolvedCloudFamily` report the selection. The [cloud guide](Clouds.md) explains the time, density and erosion controls.
- **Mountain Relief** scales the distant terrain from 0.5 to 1.3. Set it on **River Valley Demo** or **River Valley**, then choose **Rebuild** in the component menu. The river, planted square and collision surface stay put. Use **O** to see the change in the sample.
- **Ground Collision** adds a static mesh collider per ground tile. Change it with **Rebuild**. The terrain is a mesh height field. It is independent of Unity Terrain editing tools.
- **TryRiverPoint** clamps progress between zero downstream and one upstream. **TrySurface** returns false outside the square or before generation. It reports world Y and includes water by default. It follows the same diagonal as each collision triangle. Grass roots use that diagonal too.
- **TryCurrent** takes a world position, ignores its height and returns the water material’s drift vector in m/s and depth in metres. It returns false on dry land.
- **TryPlant** reads one of **PlantCount** records in constant time. It returns the family, growth stage, world root, size, moisture and shade. Indices stay stable through seasons. Counts include a single record per flower or reed patch and exclude stones and grass. **SnagCount**, **FallenCount** and **Reach** describe the deadwood and upper river.
- **RiverValley.NextHabitat(seed)** returns another signed seed without generating a mesh. Its climate is the next entry in the **ValleyClimate** enum, wrapping after Red Gorge. Assign the new value to **seed** to rebuild.
- **Field** exposes the generated grass component. **TreeCount**, **ShrubCount**, **RockCount**, **FlowerPatches**, **ReedPatches**, **FernCount** and **Climate** expose generation results. **ResetView** recentres the current preview camera.

## How it works

The terrain generator starts with a main channel and a tributary. Both use a common downhill grade. The tributary rises monotonically away from the mouth. Bank distance and channel tangent guide width, riverbed depth, moist soil and valley walls. A single water mesh follows terrain triangulation at the shore, avoiding overlapping sheets at the confluence. Repeated advected noise adds moving ripples and shallow water foam. Eight short reflected-ray samples use a 1 MiB texture of terrain heights and crown ranges. The result approximates banks and vegetation. When the cloud sky is active, the ripples also sample its two completed frames. It does not reflect moving actors or simulate fluid dynamics.

This design draws on the river-first modelling approach in [Génevaux et al.](https://www.cs.purdue.edu/cgvlab/www/resources/papers/Genevaux-ACM_Trans_Graph-2013-Terrain_Generation_Using_Procedural_Models_Based_on_Hydrology.pdf) and the connection between plant form and space in [Palubicki et al.](https://algorithmicbotany.org/papers/selforg.sig2009.html). The implementation uses analytic watercourses, a spatial crown-spacing test and bounded species-specific branching. It omits watershed simulation, erosion time steps and light competition between individual buds.

The 513 × 513 height map and its vegetation mask are sampled directly by the meadow layout. A shoreline exclusion margin, slope test, rock footprints and crown shading control grass. The generated atlas uses eight botanical forms with four arrangements each. Alpha-tested sprays carry per-leaf shedding values and wind displacement. [Unity’s mesh buffer API](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/Mesh.SetVertexBufferData.html) uploads 40-byte vertices with packed colour and material class. Sixteen 48 m tiles combine wood, rocks, herbs and foliage into shared batches. Each tile has a native [LODGroup](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/LODGroup.html). There are no per-leaf, per-plant or per-stone GameObjects or update loops.

### Budget and tradeoffs

Generation caps the square at 300 trees, 430 shrubs, 1,150 stones, 235 wildflower patches, 205 reed stands and 240 ferns. Per-tile limits bound dense local clusters. Far meshes retain the major branches and a wider subset of the same leaf sprays. Small stones and flower details drop out. The [distant terrain and forest](MountainRanges.md) are scenery beyond the collision and planting area. They stay fixed when the camera moves.

The plant and rock tiles use a [distance-based crossfade](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/LOD-fadeTransitionWidth.html). During a transition Unity can render both tile meshes and dither the handoff. Enable **LOD Cross Fade** on the [URP asset](https://docs.unity3d.com/6000.0/Documentation/Manual/urp/universalrp-asset.html) and in the [active quality settings](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/QualitySettings-enableLODCrossFade.html) to see it. The component leaves project quality settings alone. The grass transition works independently of these settings.

### Grass seen from the ridge

![Gradual transition on the snowy bank in a standalone Metal render](winter-ridge-smooth.png)

Compare the far bank with [the same view using hard switches](winter-ridge-hard.png). The seed, light, time and camera match, and each frame selects 20,852 tufts. This probe camera looks upstream from 17 m above the valley origin. It is separate from the sample’s seven camera bookmarks.

At the default 74 m grass distance, fixed per-root variation spreads the last visible geometry across roughly 62–74 m. Each tuft starts narrowing and shortening well ahead of its own cutoff. From roughly 33–67 m, the terrain shader gradually adds a seasonal ground colour using the same meadow mask and grain as the planted field. It respects the bank and rock exclusions. This adds no extra terrain draw or texture. Changing `Field.drawDistance` moves both transitions together. The terrain shading cannot reproduce individual blades beyond the draw distance.

### Default scene

Seed 1337 generated 32 oak, 36 birch, 81 spruce, 22 willow, 81 pine, 27 maple and 21 larch trees. The forest included 86 young trees, 164 mature trees, 35 veterans, 9 standing snags and 6 fallen trees. It also generated 430 shrubs, 984 rocks, 235 wildflower patches, 201 reed stands and 240 ferns.

| Seed 1337 resource | Count |
| --- | ---: |
| Grass patches / planted tufts | 8,100 / 210,078 |
| Potential blades before culling and detail selection | 2,520,936 |
| Near / distant plant and rock triangles | 1,059,002 / 177,562 |
| Playable terrain / mountain triangles | 524,288 / 92,740 |
| Foothill forest triangles | 6,386 |
| Water triangles including horizon extensions | 35,283 |

The default field uses about 39 MiB of grass buffers, including 3.96 MiB for the current and previous shape. The near meshes, water, ground and horizon total about 77.3 MiB in vertex and index payloads using Unity’s selected 16- or 32-bit index formats. These estimates exclude far plant LODs, textures, collision data, retained CPU fields, rebuild staging and driver overhead. The renderer targets desktop GPUs. Profile the complete valley in a standalone player before setting a frame budget.

## Validation

The [reproduction guide](../Tests~/README.md) describes the CPU fixtures and Metal probe. Unity Editor was unavailable. Actual import, Play mode input, Unity collision cooking, LOD switching, URP scheduling and player frame time require engine-level verification.

- Roslyn compiled the runtime and both separate samples against Unity 6000.0.85 module references and .NET Standard 2.1 with warnings treated as errors. The demo compiled with legacy input, the [Unity Input System 1.14.2](https://packages.unity.com/com.unity.inputsystem/-/com.unity.inputsystem-1.14.2.tgz) and input disabled. The Input System reference was built from the package source for this check.
- Ten seeds covering every climate, including the signed integer extrema, passed channel-grade, flood-fill connectivity, habitat, camera and count checks. A separate 512-seed run checked flow, wet connectivity, island separation, root heights, plant counts, the terrain seam, triangle winding and the mountain vertex budget. The tests also verify repeated mesh generation, every tree family and state, finite vertices, valid triangle indices, both LODs, atlas coverage and the grass exclusion mask. All 14 meadow fixture binaries matched 0.3.1 byte for byte.
- DXC compiled 77 valley stages and variants including the direct cloud reference, plus four cloud kernels and four shadow receivers against URP [17.0.3](https://github.com/Unity-Technologies/Graphics/tree/7df184c4d06701cf7e1782ef585f4e0d506331e5) and [17.0.4](https://github.com/Unity-Technologies/Graphics/tree/52dcb5726277b769559de8bf0155f7b021bea913). The 65 translated Metal files across the meadow and valley matched between revisions. The seed 1337 roots, patches, atlas, grain and reflection fixtures matched version 0.3.1 byte for byte.
- The standalone probe ran on an Apple M5 Pro, with four-sample MSAA, a warm directional light, ambient spherical harmonics and a single 3072 × 3072 directional shadow map. Ground and vegetation cast shadows. River, playable terrain, foliage and grass receive them. The mountains and distant forest use direct and ambient light without shadow maps. Grass shadow casting is omitted in the probe. All vegetation tiles use their near meshes. The GPU evaluates the actual meadow visibility, wind and blade LOD kernels. The images use two seconds of simulation time and no postprocessing.
- The seed 1337 captures submitted 1,717,699 non-grass triangles each. Spring, summer, autumn and winter selected 22,495, 24,896, 2,768 and 24,896 grass tufts respectively. The summer rapids view selected 22,827 tufts. These are coverage counts from the probe. The [transition checks and paired timing study](Validation.md) measure separate grass workloads.
