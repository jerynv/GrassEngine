# Grass Engine

Procedural grass for Unreal Engine 5.8 and Unity 6 URP. Plant it on your own terrain or use a seed to generate a river valley, a mountain range or a Highland loch.

![Looking down the path to the loch in Unreal, seed 1337](docs/highlands/fields.webp)

[Walk up from the loch](docs/highlands/README.md) · [18-second tour](docs/highlands/Highlands.mp4) · [Unity views](Unity/Documentation~/Highlands.md)

## Unreal

Copy [Unreal/GrassEngine](Unreal/GrassEngine) into your project's `Plugins` folder and rebuild. Enable **Grass Engine**. Place a **Grass Field** on existing ground or a **River Valley** to generate the whole landscape. **Grass Cloud Sky** works on its own in a lit level.

On a Mac with Unreal 5.8 and Xcode, run these from the repo root to try the sample.

```sh
python3 Unreal/Scripts/meadow.py package
python3 Unreal/Scripts/valley.py play --view 16 --seed 1337
```

After the first build, [Play Highlands](Play%20Highlands.command) opens on the path above the fields. Press **5** and hold **W** to climb from the lower gate. **A** or **D** takes you off the path. **1–4** jump to the shore, fields, moor and crags. **I** plays the tour.

**Tab** takes you back to the river. Press **End** to visit the foothills, upper slope and summit. **G** lets you type another seed. Try `9000` for the snowfields, `206` for a gorge or `12` for a marsh.

[Play Clouds](Play%20Clouds.command) starts above the valley. Press **Enter** for the sky tour, **Z** to change the weather and **K** to move the sun. The [controls](Unreal/Meadow/PLAY.md) cover the rest.

## Unity

In Package Manager choose **Install package from disk** and select [Unity/package.json](Unity/package.json). Import the **River Valley** sample, add **River Valley Demo** to an empty GameObject and press Play. **H** switches to the Highlands, **T** follows the trail and **WASD** lets you walk freely. The two engines generate their own layouts, so the same seed gives different walks.

[Unreal guide](Unreal/README.md) · [Unity guide](Unity/README.md) · [Grass transitions](docs/valley/continuity/README.md) · [Mountain flight](docs/mountains/Mountains.mp4) · [Terrain timings](docs/mountains/measurements.md) · [Sky tour](docs/clouds/Clouds.mp4) · [Cloud timings](docs/clouds/README.md)

Both skies use the cloud shapes and lighting model from [Cloud Lab](https://github.com/lovisdotio/cloud-lab) by Lovis Odin, under the [MIT license](Unreal/GrassEngine/CloudLab-LICENSE.txt). The Highlands use [CC0 terrain scans from Poly Haven](docs/highlands/README.md#terrain-scans).
