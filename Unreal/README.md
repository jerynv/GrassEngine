# Grass Engine for Unreal 5.8

## Start on the riverbank

On macOS, [build the plugin](#build-and-reproduce) once, then double-click [Play Meadow](../Play%20Meadow.command). You can also open [Meadow.uproject](Meadow/Meadow.uproject) and press **Play**.

Press **Enter** for the sky tour, **O** for the overlook or **I** for the mountains. **Comma** and **period** change just the cloud seed. **B** pauses wind. Hold **backslash** to see the original sky and release it to bring back the clouds. **U** visits eight habitats, **L** stays in one valley and **C** shows the controls. [All controls and seeds](Meadow/PLAY.md) · [Play Clouds](../Play%20Clouds.command) · [Winter ridge](../Play%20Winter%20Ridge.command)

![Summer riverbank below the mountains on seed 1337](../docs/mountains/bank.webp)

## Place a sky

In a level with **Sky Atmosphere**, a movable directional light and a skylight, disable the existing **Volumetric Cloud** and add **Grass Cloud Sky**. Leave the actor at sea level and turn it to point the main cloud bank down the valley. Set **Sun** if there is more than one directional light.

Start with **Cumulus**, seed `18`, **Distance Km** `8.7` and **Base Altitude Km** `2.21`. The actor measures these distances in kilometres. **Size** scales the cloud about its base. **Shear** stretches the upper lobes, **Lift** changes how they rise and **Swirl** turns the air around the vertical axis. **High Wisps** adds a second current above the bank.

In Blueprint, call **Set Weather** with a signed seed and a family. After changing other properties, call **Update Clouds**. **Set Wind Rate** preserves the current pose at the new speed. Use a rate of zero and **Set Weather Time** to hold a particular second. The actor follows the light as it turns in play. To project cloud shadows, enable **Cast Cloud Shadows** on your directional light. Only the demo configures the sun, shadows and atmosphere for you.

For a camera above the valley, set **Mountain View Height Metres** on **River Valley** to its maximum altitude and click **Rebuild Mountains**. The sky view uses 1,800 m. [Clouds, captures and timings](../docs/clouds/README.md)

## Generate a landscape in a project

1. Copy [GrassEngine](GrassEngine) to `Plugins/GrassEngine` in your project and rebuild. Enable **Grass Engine** under **Edit → Plugins** and restart. The plugin enables Unreal’s **Procedural Mesh Component** dependency.
2. In a level with a sky, a directional light and a skylight, place **River Valley** at unit scale. This actor generates both the terrain and its vegetation. For an existing Landscape, use **Grass Field** below.
3. Set **Seed**, **Season**, **Terrain Collision**, **Clump Count**, **Tree Cull Distance** and **Tree Detail Scale** as needed, then click **Rebuild**. You can move the actor as a unit. Keep its Z axis upright. The camera and light controls in the sample live in its game mode and pawn. Placing just the actor preserves the host game's camera, lighting and input.
4. Save the map. The actor retains its inputs and asset references and reconstructs the generated terrain and instances on load. Use the same plugin and assets to reproduce the layout.

The included Meadow project disables Nanite with `r.Nanite=0` in [DefaultEngine.ini](Meadow/Config/DefaultEngine.ini). Its meshes use conventional LODs. This avoids a UE 5.8.3 Nanite scene update assertion reproduced on Mac while switching shadows on large instance batches. The plugin does not change the rendering settings of other projects. The [stress test](../docs/VALLEY.md#verification) exercises shadow and visibility changes.

The river and terrain are continuous meshes. The river uses **Single Layer Water**. Enable desktop shader support and configure your reflection and shadow settings for the target GPU. Terrain uses 36 tiled mesh components. Collision defaults on for new actors and cooks asynchronously in game worlds. **Terrain Collision** includes permanent crags, boulders and field walls. Trees, loose stones and water have no physics bodies.

**Sample Surface** returns the terrain and water heights in local centimetres. **Sample Walking Surface** also checks the stone meshes. Turn off **Include Water** to follow the bottom of the loch. The walk-through uses this second query with water included, so you can climb over rock and cross water with physics disabled.

### Highlands

[Play Highlands](../Play%20Highlands.command) opens just above the fields. **Tab** switches between the river and the loch. Press **5**, then hold **W** to climb and **S** to retrace the route. Look around with the mouse. **A** or **D** leaves the track. **1** through **4** visit the shore, pastures, moor and ridge. Press **End** to visit the outer range.

For your own level, enable **Highlands**, choose **Traverse** and rebuild. Assign your character with **Track Actor**, or call **Update Ground Cover** for a camera. **Travel Detail** adds grass and loose stones nearby. **Distant Tufts** adds a second layer across the hillside. **Stone Contact Shadows** darkens the ground under loose stones. Switching it off before the first walk saves a 1,280 × 1,280 single-channel texture per valley. [Terrain, controls and measurements](../docs/highlands/README.md)

### Mountains

Start at seed `1337` or try `9000` with daylight to see the high peaks. Set **Mountain Height Scale** between 0.35 and 1.55 and choose **Rebuild Mountains**. In the sample, press **-** or **=** to change the height live. The river stays put. In the Highlands, changing the height rebuilds the slopes, trail and planting together. Use the **Highest Summit Metres**, **Mountain Triangles** and **Timber Triangles** readouts to check the result. The material uses the first atmosphere sun for broad shadows. Seasonal snow changes with **Set Season**.

Enable **Cache Mountain Shape** in the advanced settings for repeated edits. It keeps about 2 MiB of unscaled heights per valley in memory, so changing heights or detail can skip the geology calculation. The sample enables this for live editing. New actors leave it off. **Off** releases the cached heights.

| Mountain Detail | Use |
| --- | --- |
| Valley | Default for observers in the central valley. The mesh stays fixed as the camera moves. |
| Traverse | Keeps the reverse slopes and adds finer triangles around the highest crest in each sector. Use this for travel. |
| Full | Retains every original radial sample for comparisons. |
| Off | Restores the shorter horizon and original terrain resolution. |

The range extends to 16.384 km on each axis. **Sample Surface** and optional **Terrain Collision** cover all eight sectors. The sample camera reads the same triangles without waiting for a physics cook. The outer sectors cast no shadow maps and add no navigation data. [Shapes, measurements and camera comparisons](../docs/mountains/README.md)

### Blueprint interface

| Function | Result |
| --- | --- |
| Generate | Rebuild from a signed 32-bit seed. Generation is synchronous. Call at a loading boundary or on request. |
| Rebuild Mountains | Apply height or detail changes. Rebuilds the basin in the Highlands and when switching to or from **Off**. |
| Update Ground Cover | Move the local grass and gravel to the target XY in centimetres. Use local coordinates. |
| Next Habitat Seed | Find a seed for the next of eight regions with a hash search. Pass it to Generate. |
| Region Name / Reach Name | Read the habitat and lower river form for the active layout. |
| Set Season | Change leaves, flowering, bark, snow, ground and grasses in place. Use the function to apply a runtime change. |
| Sample Surface | At local XY in cm, return land Z and water Z in cm, root moisture and canopy shade. Water Z equals land Z on dry ground. |
| Sample Walking Surface | Return the top of the terrain, permanent rock and field walls in local cm. Include Water defaults on. |
| Travel Extent Metres | Return the half-width of the generated landscape. |
| Sample Current | At local XY in cm, return visual drift in cm/s and depth in cm. Returns false outside the mesh and on dry ground. |
| Plant Count / Read Plant | Read a 0-based census of trees, shrubs and herbs. Includes the family, life stage, local root, vitality, root moisture and family count. A seed change invalidates old indices. |

For world coordinates, call **Inverse Transform Location** using the actor transform. Query the resulting X and Y, then transform the surface point back to world space. A current describes visual water movement. Buoyancy, character physics and sediment simulation belong to the host game.

For C++, add `GrassEngine` to the dependency list in your module’s `.Build.cs`. This example assumes a valid `ARiverValley*` after BeginPlay.

```cpp
#include "RiverValley.h"

void SetUpRiver(ARiverValley* Valley)
{
    Valley->Generate(1337);
    Valley->SetSeason(EValleySeason::Autumn);
    FVector2D Drift;
    float Depth = 0;
    if (Valley->SampleCurrent(FVector2D::ZeroVector, Drift, Depth))
    {
        UE_LOG(LogTemp, Display, TEXT("Channel depth %.0f cm"), Depth);
    }
}
```

The 57 prototype meshes each have three manually generated detail levels. Instancers share the assets. The [generator](GrassEngine/Source/GrassEngine/Public/ValleyModel.h), [tree geometry](GrassEngine/Source/GrassEngine/Public/FloraModel.h), [foliage texture](GrassEngine/Source/GrassEngine/Public/FloraAtlas.h) and [herbs](GrassEngine/Source/GrassEngine/Public/HerbModel.h) are portable C++. [Implementation and timings](../docs/VALLEY.md)

## Add grass to a separate surface

1. Copy the [plugin folder](GrassEngine) to `Plugins/GrassEngine` and compile your project against UE 5.8. If you built the Mac zip, you can extract it into `Plugins` instead.
2. Enable **Grass Engine** under **Edit → Plugins**. Restart the editor and place a **Grass Field** actor on a ground surface. Bundled meshes and a two-sided foliage material come with the plugin. Python is used to regenerate the sample assets and run tests only.
3. With the field selected, adjust **Extent** and **Clump Count**, then click **Rebuild**. The default half-size of 2,000 cm on each axis gives a 40 × 40 m square with 12,000 patches. Keep the actor at unit scale for predictable distances and bend bounds.
4. For a landscape, select **Trace World Static**. Put the actor close enough that the vertical range covers the surface, and make sure the ground blocks world-static queries with simple collision. Set **Trace Half Height** and **Max Slope Degrees**. Rebuild and save the level. The top hit wins, so avoid overlapping roofs or bridges. Rebuild after editing the terrain or moving the field.

The **Plane** option keeps all roots on local Z = 0. **Demonstration Hills** evaluates the sample's height function and belongs with its ground mesh. Moving an actor in the editor never performs per-patch landscape traces. Large rebuilds can stall the game thread, especially with tracing enabled. Save the populated field in the editor when possible.

### Keep grass detail on a Landscape

The **River Valley** actor supplies its own ground cover. A **Grass Field** leaves existing materials alone. For distant ground on a Landscape or a mesh, drag `/GrassEngine/Meadow/MF_GrassCover` into its material and connect your base color to **Soil**. Connect the mask or Landscape layer used for planting to **Planting**. Pass the function's **Ground** output to Base Color. The [installation guide](INSTALL.md) explains tint, distance and field edges. The rolling hills use the same [function](Materials/GrassCover.hlsl).

## Shape the meadow

- A fixed **Seed** reproduces jittered cell positions, rotations, flowering fraction and broad height and color variations. **Clump Count** accepts 1 to 500,000 candidates. To keep density steady, scale the count with area.
- **Density Texture** accepts a single 2D source up to 2048 × 2048. Use a linear grayscale mask. Editor **Rebuild** bakes its red channel into the actor. Black rejects patches, white retains them and gray controls the acceptance probability. Local −X/−Y maps to (0,0). Mask rejection precedes ground traces. Clear the texture and rebuild to remove the mask. Invalid sources preserve the last successful field.
- **Flowering Fraction** controls how many patches carry seed heads. **Edge Fade** shortens the outer band in centimetres. Use zero at boundaries shared with neighboring fields. This setting controls the physical edges of the planted field. Camera distance has a separate fade.
- **Cull Distance** defaults to 7,200 cm. The bundled grass materials use a fade interval from 48% to 100% of the limit and finish contracting before removal. A lower **Detail Distance Scale** moves cheaper levels closer. The default is 0.64. **Cast Grass Shadows** starts off for new fields. The rolling meadow sample enables shadows with a 15 m directional shadow range and uses a 12,000 cm cutoff. The **V** key toggles grass shadows while preserving the same detail. **C** shows the current settings. Profile shadows with your project's own light settings.

## Call from Blueprints

| Function | Use |
| --- | --- |
| `Rebuild` | Apply scatter, surface, mesh and performance properties. Instances have no collision, overlap events or navigation contribution. |
| `Get Patch Count` | Count surviving patches in both components. |
| `Set Wind` | Give a world XY direction, strength from 0 to 2 and rate from 0 to 4. Use zero strength for still air. |
| `Track Actor` | Supply a pawn or foot marker near the ground. Give it a null target to stop tracking. The sample uses a 70 cm contact radius. |
| `Set Bend At` | Supply one world location and a radius in cm, up to 300. A zero radius clears the bend. Disable actor tracking when driving this manually. |

The field tracks one swept contact. **Recovery Half Life** controls how quickly the trailing segment shrinks, with a default of 0.18 seconds. A stationary actor continues to press down the grass. Zero recovery gives a single live contact. The field has no per-blade update. Actor ticking stops when tracking, recovery and motion history have settled.

## Rendering details

| Level | Blades | Segments | Width multiplier | Sward triangles | Flowering triangles |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0 | 72 | 5 | 1.00 | 648 | 728 |
| 1 | 48 | 3 | 1.60 | 240 | 256 |
| 2 | 28 | 2 | 3.01 | 84 | 84 |
| 3 | 20 | 1 | 6.38 | 20 | 20 |

[BladeTransition](Materials/BladeTransition.hlsl) moves each fine ribbon onto its next coarser shape. Extra rows collapse onto retained rows. A disappearing blade narrows to its centerline. The material uses the tuft's projected size, the next screen threshold and stable timing per blade to finish the change before the mesh switch. The final distance fade uses **PerInstanceFadeAmount** to retract blades to their roots. Both operations run in the existing instancing path. The last level casts no individual shadows. The preceding level tapers its shadow as it recedes.

[GrassBatchComponent](GrassEngine/Source/GrassEngine/Private/GrassBatchComponent.cpp) retains a hierarchy for grouping and queries. On UE 5.8 with GPU Scene, `r.InstancedStaticMeshes.GpuLod` and `r.CullInstances` enabled, the bundled four-level meshes use the native GPU instancer. Each clump's own scaled, wind-padded bounding box drives selection. A shared view callback supplies the primary view's LOD factor and mesh scale in custom primitive data slot 1. It updates batches when the value changes, without visiting the individual tufts. A scene capture or secondary viewport using a different lens can have a different transition point.

With GPU selection unavailable, the engine falls back to its hierarchical renderer. [GrassBlend](GrassEngine/Source/GrassEngine/Private/GrassBlend.h) supplies the scaled render sphere through custom primitive data slot 0. The shader blends the same two recent camera positions as the hierarchical instancer where available. That path can lag after a fast stop. [Camera tests](../docs/valley/continuity/README.md) separate motion, holds and fixed-view sweeps.

The vertex shader subtracts the vertex position from the target and root in camera-relative coordinates. This avoids subtracting two large absolute positions when a field is far from the world origin.

The [mesh builder](GrassEngine/Source/GrassEngineEditor/Private/GrassAssetBuilder.cpp) writes seven UV sets. Replacement meshes need this layout or a matching replacement material.

| Stream | Meaning |
| --- | --- |
| UV0 | Width and height coordinates of the blade |
| UV1 | Tint and stable phase |
| UV2 | Length and seed-head flag |
| UV3 | Local root XY, with Z fixed at −1.25 cm |
| UV4 | Target position XY in local centimetres |
| UV5 | Target Z and next screen threshold, zero threshold on the last level |
| UV6 | Target blade coordinates |
| Vertex RGB | Target normal expressed in the source tangent basis. Byte 128 represents zero, with 127 steps on either side. |

The builder compensates for Unreal’s sRGB conversion when it writes the direction bytes. The vertex shader decodes the target, blends in the local tangent basis and passes the resulting world normal to the pixel shader. The last level maps each vertex to itself. The asset check requires every normal on that level to encode as `(128, 128, 255)`. This catches a change in shading even when [the blade outline stays fixed](../docs/valley/continuity/README.md#shaded-blades).

When upgrading, replace plugin content and code together. On opening a 0.3.0 level, the editor moves the stored matrices and per-instance material data into the new batches and builds their bounds once. It does no new terrain traces. Saving the upgraded level retains the new batches. The public **Grass** and **Seed Heads** properties point to the active components. Direct string lookups on internal subobjects should use `BladeBatch` and `FlowerBatch` from 0.3.1 onward. Saved actors refresh their fade settings on registration and their projection radius when the instance tree is ready. Rebuild after changing the detail scale, distance settings or global foliage distance multipliers. The [valley terrain](../docs/VALLEY.md#distant-grass) calculates a mask from accepted roots on each rebuild.

[BladeMotion](Materials/BladeMotion.hlsl) rotates root-to-vertex chords, caps movement to fit the expanded mesh bounds and limits downward displacement. Wind fades from 17 to 28 m. Farther away the shader skips wind and contact calculations while keeping the cheaper vertex transition active through the cull distance. Previous-frame contacts and trails feed the velocity pass. The two per-instance values encode dryness and a displacement limit. Mesh geometry and authored normals approximate curved leaves. Lighting uses root darkening, tip color, a fine rib that fades below pixel size, and two-sided transmission.

## Build and reproduce

Run from the **GrassEngine** folder with UE 5.8, its macOS toolchain and Python 3. Set `GRASS_UE_ROOT` to the installed Engine directory if necessary. The default is `/Users/Shared/Epic Games/UE_5.8/Engine`. The supplied project links to the sibling plugin in source and contains a regular plugin directory in the zip.

```sh
python3 Unreal/Scripts/meadow.py package
python3 Unreal/Scripts/meadow.py check
python3 Unreal/Scripts/meadow.py continuity --sizes
python3 Unreal/Scripts/measure_transitions.py Unreal/Meadow/Saved/GrassCapture/Sizes --sizes
python3 Unreal/Scripts/valley.py play --seed 9000 --view 11 --light day
python3 Unreal/Scripts/valley.py look --view 12 --seed 1337 --relief 1.15
python3 Unreal/Scripts/valley.py summits
python3 Unreal/Scripts/valley.py look --view 13 --cloud cumulus --cloud-seed 18 --cloud-time 2
python3 Unreal/Scripts/valley.py skies --light silver --cloud-quality cinematic --cloud-time 18
python3 Unreal/Scripts/valley.py weather
python3 Unreal/Scripts/valley.py skybench --view 13 --cloud cumulus --light day
python3 Unreal/Scripts/valley.py ranges --view 11
python3 Unreal/Scripts/valley.py play --seed 17 --season autumn
python3 Unreal/Scripts/valley.py walk
python3 Unreal/Scripts/valley.py stops --height 1080 --label Loch
python3 Unreal/Scripts/valley.py highlands --height 1080 --stream --label Trail
python3 Unreal/Scripts/valley.py hike --height 810 --label TimedWalk
python3 Unreal/Scripts/meadow.py play
python3 tools/test_models.py
```

The first command runs Unreal's BuildPlugin, updates the editor modules and writes the plugin and project archives to `Dist`. To change the procedural meshes, materials or sample level, edit the [model](GrassEngine/Source/GrassEngine/Public/GrassModel.h), [HLSL](Materials) or [baker](Scripts/bake_meadow.py). Run `package` to compile C++ changes, `bake` to regenerate the distributed assets in an isolated project, then `package` again to distribute the new assets. Baking replaces the generated assets in this source tree.

Build the native Apple silicon game with `python3 Unreal/Scripts/standalone.py`. It uses the installed engine's bundled .NET 10 and Xcode. It stages a project copy, compiles, cooks, generates the app bundle with UnrealBuildTool, packages and verifies the signature. An existing `Dist/Meadow.app` is preserved. Move it before requesting a fresh build. The app is locally signed for development and is not notarized for distribution.

The capture tool supports `stops`, `highlands`, `hike`, `stills`, `atlas`, `look`, `film`, `journey`, `summits`, `weather`, `skies`, `walk`, `stress`, `ranges`, `skybench` and `bench`. Add `--app` for the signed game. `--startup` exercises its configured startup map. `--label Example` writes into `Unreal/Meadow/Saved/ValleyCapture/Example`. Movie modes use ffmpeg and ffprobe. `--keep-frames` retains the source PNGs. For lower river rapids use `look --seed 0 --view 0 --light day`.

The [Highland guide](../docs/highlands/README.md) covers the terrain scans and the timed climb. Use `--no-tufts` to isolate the middle distance or `--no-stone-contacts` to compare ground shading. A movie recorded with `--stream` keeps the middle frame of each shot and deletes the rest as it encodes.

To edit the cloud material, change [CloudAir](Materials/CloudAir.hlsl) or [CloudLight](Materials/CloudLight.hlsl) and run `python3 Unreal/Scripts/meadow.py bake --clouds-only`. The editor generates the [noise tile](GrassEngine/Source/GrassEngineEditor/Private/CloudCells.h) in C++. The [compute shaders](GrassEngine/Shaders/Private/CloudField.usf) load directly from the plugin. The material and noise volume come prebuilt.

To check the winter transition at the camera position used in the comparison, run the following commands. The first saves a single frame. The next two measure four 65-step sweeps. The [comparison guide](../docs/valley/continuity/README.md) explains the control renders.

```sh
python3 Unreal/Scripts/valley.py look --app --seed 1337 --view 3 --motion 0.887850467 --season winter --label SnowBank
python3 Unreal/Scripts/meadow.py continuity --app
python3 Unreal/Scripts/measure_transitions.py Unreal/Meadow/Saved/GrassCapture/Packaged
```

For the original rolling meadow, the [verification guide](../docs/VALIDATION.md) covers controller input, geometry and image checks. The [timing method](../docs/BENCHMARK.md) describes the standalone measurements.
