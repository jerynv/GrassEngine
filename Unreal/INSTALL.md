# Grass Engine for Unreal 5.8 on Mac

Copy the GrassEngine folder into your project's `Plugins` directory and rebuild. If you have the Mac zip, extract it into `Plugins`. The descriptor belongs at `Plugins/GrassEngine/GrassEngine.uplugin`. Enable **Grass Engine** in **Edit → Plugins** and restart. Upgrade both source and content together. The supplied meshes and materials share a vertex layout. The editor upgrades 0.3.0 fields on load with the original placements and instance data. Save the level once to keep the new batches. Use the actor's **Grass** and **Seed Heads** references for access from Blueprint. The internal subobject names have changed to `BladeBatch` and `FlowerBatch`.

**For a new landscape**, place **River Valley** in a lit level at unit scale. Set the seed and season and choose **Rebuild**. Its terrain uses the locations of accepted grass clumps to shade the distant ground automatically.

**Mountain Detail** defaults to **Valley**. Choose **Traverse** to travel over the ridges. **Full** keeps every original radial sample and **Off** restores the short horizon. Change **Mountain Height Scale** between 0.35 and 1.55 and click **Rebuild Mountains**. The mountains reach 16.384 km in each direction. With the mountains enabled, **Sample Surface** and **Terrain Collision** cover the entire range. The mountain material uses the first atmosphere sun for ridge shadows.

**Sample Surface** gives the ground and water heights. **Sample Walking Surface** returns the top of the ground, permanent stone and walls. Clear **Include Water** to query the lake bed. Both take local XY in centimetres and work with **Terrain Collision** turned off. Turn collision on for a character that uses physics.

Turn on **Highlands** and **Traverse**, then click **Rebuild** to generate the loch and the trail. Set **Track Actor** to the character that should carry the detailed grass with it. For a free camera, call **Update Ground Cover** with its actor-local XY in centimetres. **Distant Tufts** controls the second layer on Highland grass. **Stone Contact Shadows** adds soft shade under loose stones. Switch it off before the first walk to skip the contact texture. These settings use the meshes, masks and CC0 terrain scans bundled with the plugin. The source names, links and file checksums are in `Extras/Materials/HighlandTiles.json`.

For frequent height edits, enable **Cache Mountain Shape** under the advanced mountain settings. It keeps about 2 MiB per valley in memory. The demo enables it for the **−** and **=** keys. A new seed replaces those heights. In the Highlands, changing the height also rebuilds the valley, path and vegetation.

**For existing ground**, place **Grass Field** over a surface that blocks world-static queries. Choose **Trace World Static**, set the extent and trace height, then **Rebuild** and save the level. The default field is 40 × 40 m. Rebuild after moving the field, editing the ground or changing the detail and distance settings.

**For clouds**, leave Sky Atmosphere and your directional light in place. Disable any other Volumetric Cloud component and place **Grass Cloud Sky**. Aim the main bank by turning the actor. Try **Cumulus** at seed 18 and set **Distance Km** to 8.7. In Blueprint, call **Set Weather** with a seed and family. Use **Update Clouds** after changing other properties. **Balanced** is the default quality. **Fast** takes fewer samples and **Cinematic** adds detail at the edges.

The sky needs a desktop rendering path with volume textures, compute shaders and volumetric clouds enabled. To show cloud shadows, turn on **Cast Cloud Shadows** on the sun. When photographing the range from above, raise **Mountain View Height Metres** to the highest camera altitude and click **Rebuild Mountains**. The sky in the sample uses 1,800 m. The Cloud Lab portions are covered by `CloudLab-LICENSE.txt`.

## Keep your Landscape textured beyond the last blades

1. Enable **Show Plugin Content** in the Content Browser. Find `/GrassEngine/Meadow/MF_GrassCover` and drag it into the ground material. This is an optional change to your material.
2. Connect the current base color to **Soil**. Connect **Ground** to Base Color or to that channel of your material attributes.
3. Connect the planting mask or a Landscape grass layer to **Planting**. White covers the ground. Black preserves the exact input. Match your field boundaries, density mask, water and slope exclusions. An unconnected pin assumes continuous grass.
4. Match **CullCm** to the field's **Cull Distance** in centimetres. Both default to 7,200. Share a scalar parameter with the field if your game changes that setting.
5. Pick a **FarColor** close to the average blade color in your light. For ground that already matches, feed the same color to **Soil** and **FarColor**. Leave **Rim** at zero unless you also want to continue the texture through a physical edge where the field tapers off. A gradual ramp from zero to one works there.

The function fades in over 53.4–85.2% of the cull distance. It takes one filtered texture sample in the ground pass. It adds no meshes or draw calls and casts no shadows. Distant detail is flat at grazing angles. The Meadow sample uses the function in `/Game/M_Soil`. The seasonal valley handles snow, soil, waterways and cover inside its own floodplain material.

## Detail selection

Keep the bundled meshes on conventional LODs. With GPU Scene, GPU LOD selection and instance culling active, each clump chooses its own detail level. The morph follows the primary camera. Secondary views with a different lens can differ. If GPU detail selection is unavailable, Unreal's hierarchical instancer uses recent camera positions. A fast stop can still show a delayed change in that mode. Rebuild after changing global foliage multipliers. The supplied sample uses conventional shadows on Mac.

The material code is included in `Extras/Materials`. No Python installation is required to use the plugin.
