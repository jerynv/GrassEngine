# Walking up from the loch

[Play the 18-second film](Highlands.mp4) · [Unity walk](../../Unity/Documentation~/Highlands.md) · [Unreal controls](../../Unreal/Meadow/PLAY.md)

![A strip of shingle below the fields](shore.webp)

Open [Play Highlands](../../Play%20Highlands.command) on a Mac with the [sample built](../../README.md#unreal). Press **5** to start at the lower gate, then hold **W**. The path cuts through gaps in the walls, winds across the moor and climbs above the exposed rock. On seed 1337 the walk covers 1.24 km and ends 345 m above the gate. **S** takes you back. The camera follows the bends, so you can turn with the mouse to look out over the water as you climb. **A** or **D** lets you leave the path.

![Climbing from the first gate](path.webp)

For a shortcut to the view above the fields, press **2**.

![The track down to the fields](fields.webp)

The opposite bank is steep enough that it gets very little pasture. The gentler side has a gravel beach, a bench for the fields and a broken line of crags. Changing the seed shifts the headlands, the width of the loch, the rock beds and the route through them. The [terrain generator](../../Unreal/GrassEngine/Source/GrassEngine/Public/Highlands.h) routes runoff before it grades the path. The [planting pass](../../Unreal/GrassEngine/Source/GrassEngine/Public/FellHabitat.h) uses that same path to leave gates and keep trees off the track.

![Bracken and grass on the moor](heather.webp)

Press **1** for the shore, **2** for the fields, **3** for the bracken and **4** for the rock face. **Q** brings you down to the surface. Look back at the walls from above the crags to get a sense of scale.

**T** changes the season. Try [winter above the fields](winter.webp) on seed 1337 or [autumn on the path](autumn.webp) on seed 17.

![Looking along the rock face toward the loch](ridge.webp)

The track bends [between the rocks](bend.webp) just below the top. Turn around there to see the loch from the trail. The camera is 1.72 m above the ground in both views.

![Looking back over the loch from the end of the path](top.webp)

## Walking on the rock

In your own level, enable **Highlands** and set **Mountain Detail** to **Traverse** on a **River Valley** actor. Rebuild once. The outer range spans 32.768 km on each side. The highest crest in each of its eight sectors gets extra triangles and a bed of fractured stone. **End** in the sample visits the foothills, shoulder and summit. **Tab** switches to the original river valley.

On a narrow spur the next cliff can block the view. The [camera](../../Unreal/GrassEngine/Source/GrassEngine/Public/RangeView.h) checks both sides, then moves along the slope if it needs a clearer view. It does this once when you pick the stop.

Try the [upper slope in summer](shoulder.webp) on river seed 1337 or the [winter pass](winter-pass.webp) on river seed `-2147483648`. Press **End** twice from the riverbank for the shoulder and once more for the summit below.

**Sample Surface** gives the land and water heights. **Sample Walking Surface** also finds the top of permanent rock and field walls. Both use local centimetres. The sample camera skims the water and follows the ground without a physics cook. A character can use **Terrain Collision** instead. Loose pebbles, plants and water have no collision.

![Snow on the upper ridge above the river valley](summit.webp)

## Cost of the walk

The [grass window](../../Unreal/GrassEngine/Source/GrassEngine/Public/ValleyCover.h) recycles a five-by-five grid of 32 m tiles. A second grid uses 64 m tiles for the coarser tufts. The rows are staggered to spread the work over several frames. Stone contact shadows use a 1.56 MiB single-channel texture. A stone near a seam can cast across four tiles. The [update](../../Unreal/GrassEngine/Source/GrassEngine/Public/StoneContacts.h) replaces the incoming tile and repaints just the strips needed on its neighbours.

With seed 1337 the [CPU test](../../tests/highlands.cpp) compared every pixel with a full redraw across 243 tile changes. All matched. The rectangles took 18.6 MB of pixel data over the walk. Sending every affected tile in full would have used 60.6 MB. These figures count the R8 pixels before driver padding. The test samples the terrain directly and skips the game’s extra queries against the crags.

The Mac game ran offscreen at 1440 × 810 on an M5 Pro with 24 GB of memory, macOS 27.2 and Unreal 5.8.3. The Development build used Metal, 100% screen resolution, temporal AA, balanced clouds and no frame cap. VSync and dynamic resolution were off.

The camera loads both landscapes, checks the controls, then settles for 74 frames. Each pass takes 1,201 samples along the same path at a fixed simulation step. For the timed stretch the camera looks back down the valley at a fixed angle and covers the whole trail in 20 seconds of simulation. Frame times come from the wall clock. Each row pools two passes, run in reverse order the second time. The numbered links open the raw samples.

| Settings | Runs | Frame median | Frame p95 | GPU median | GPU p95 | Move p95 on tile changes |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Default | [1](runs/01-app.csv), [8](runs/08-app.csv) | 13.74 | 15.91 | 13.61 | 15.47 | 1.65 |
| Without stone shadows | [2](runs/02-light.csv), [7](runs/07-light.csv) | 13.50 | 15.79 | 13.45 | 15.47 | 1.80 |
| Without distant tufts | [3](runs/03-bare.csv), [6](runs/06-bare.csv) | 13.17 | 15.19 | 13.07 | 14.93 | 1.74 |
| Without either | [4](runs/04-lean.csv), [5](runs/05-lean.csv) | 13.16 | 15.02 | 13.07 | 14.90 | 1.75 |

All times are in milliseconds. With both effects on, 2,360 of 2,402 frames finished within 16.67 ms. The slowest took 22.43 ms. Move includes the ground query, camera placement and submission of incoming grass and stone instances. The default walk loads new tiles on 343 frames. On the other 858 frames its median move time was 0.022 ms. Metal returned zero for the draw and primitive counters, so the table omits them.

We repeated the default walk [after checking the weather controls](runs/replay.csv), [after adding the camera turns](runs/replay-turns.csv) and [in the final build](runs/replay-final.csv). The path, ground heights, grass counts and tile changes matched at all 1,201 positions. Across the five default runs, the median was 13.65 ms and the 95th percentile was 15.67 ms. Of 6,005 frames, 5,951 finished within 16.67 ms.

The [first climb](runs/before-first.csv) and [repeat](runs/before-repeat.csv) before the shadow change measured 19.67 and 13.57 ms at the median while system load changed. That spread is larger than the small differences between settings. The pixel counts above give the more reliable measure of the upload saving.

Keep the compiler’s floating-point settings fixed when comparing grass counts. The seed 9000 CPU test placed 8,665 patches with the Mac Unreal settings and 8,666 with Clang fast math. Both repeated exactly within each build.

To repeat the climb after [building the game](../../Unreal/README.md#build-and-reproduce), run these from the repository root. Each run writes its own CSV, summary and screenshots under `Unreal/Meadow/Saved/ValleyCapture`.

```sh
python3 Unreal/Scripts/valley.py hike --app --startup --height 810 --label Climb
python3 Unreal/Scripts/valley.py hike --app --startup --height 810 --label NoContacts --no-stone-contacts
python3 Unreal/Scripts/valley.py hike --app --startup --height 810 --label NoTufts --no-tufts
python3 Unreal/Scripts/valley.py hike --app --startup --height 810 --label BothOff --no-stone-contacts --no-tufts
python3 Unreal/Scripts/valley.py highlands --app --height 1080 --label Tour --stream
```

## Grass at a tile edge

The [edge test](../../tools/highland_edges.py) moves the camera 2 mm at a time. Of the three steps at each site, only the middle one replaces a grass tile. We checked both directions across the grid at six sites, from the bank to the crags.

The [12 crossings](edges.csv) changed the image by 0.12 to 0.91 levels per channel on average, on a 0–255 scale. The largest increase over the mean of the two adjacent steps was 0.016. The CSV also gives the 99th percentile and maximum change across 16 × 16 pixel blocks. These are settled frames at each position. The [moving camera tests](../valley/continuity/README.md) cover the individual grass mesh transitions.

Run `python3 tools/highland_edges.py` with the Mac game built and NumPy and Pillow installed. Add `--reuse` to measure the same 48 captures again.

## Terrain scans

The baked materials ship with the plugin. These [CC0 scans from Poly Haven](https://polyhaven.com/license) supplied colour, surface relief and normals.

- [Rock Face 04](https://polyhaven.com/a/rock_face_04) by Dimitrios Savva
- [Cliff Side](https://polyhaven.com/a/cliff_side) by Dario Barresi, James Ray Cock and Jenelle van Heerden
- [Grass Ground](https://polyhaven.com/a/grass_ground) by Charlotte Baglioni
- [Rock Ground 02](https://polyhaven.com/a/rock_ground_02), [Aerial Rocks 02](https://polyhaven.com/a/aerial_rocks_02) and [Aerial Grass Rock](https://polyhaven.com/a/aerial_grass_rock) by Rob Tuytel

To rebuild the materials from the original maps, choose a scratch directory outside the repository. The downloader verifies each file against the [texture manifest](../../Unreal/Materials/HighlandTiles.json). The second command rewrites the baked assets in the plugin.

```sh
python3 Unreal/Scripts/fell_sources.py /tmp/HighlandTiles
python3 Unreal/Scripts/meadow.py bake --highlands-only --tiles /tmp/HighlandTiles
```

## Terrain research

[Forming Terrains by Glacial Erosion](https://www.cs.purdue.edu/cgvlab/www/resources/papers/Cordonnier-ToG-2023-forming.pdf) informed the trough and hanging valleys. The generator approximates their shape directly and skips the ice simulation. [ROAM](https://www2.cs.sfu.ca/~haoz/teaching/cmpt464/references/97_Duchaineau_ROAM.pdf) describes the edge splits behind the ridge refinement. Here the splits happen once when the mountain is built. The moving grass grid borrows the idea of reusing strips around the viewer from [Geometry Clipmaps](https://hhoppe.com/proj/geomclipmap/).
