# Grass Engine

Procedural grass for Unreal Engine 5.8 and Unity 6 URP. Plant it on your terrain or generate a valley with a river, forests, mountains and weather from a seed.

![Morning over the river in Unreal, valley 1337 and cloud seed 114](docs/clouds/valley.webp)

[Sky tour](docs/clouds/Clouds.mp4) · [Clouds and frame times](docs/clouds/README.md) · [Mountain flight](docs/mountains/Mountains.mp4) · [Terrain comparison](docs/mountains/README.md) · [Terrain timings](docs/mountains/measurements.md) · [Grass transitions](docs/valley/continuity/README.md)

## Unreal

Copy [Unreal/GrassEngine](Unreal/GrassEngine) into your project's `Plugins` folder and rebuild. Enable **Grass Engine**, then place a **Grass Field** or **River Valley** actor. **Grass Cloud Sky** works on its own in a lit level.

On a Mac with Unreal 5.8 and Xcode installed, run these from the repo root to try the [demo](Unreal/Meadow/PLAY.md).

```sh
python3 Unreal/Scripts/meadow.py package
python3 Unreal/Scripts/valley.py play
```

After the first build, double-click [Play Clouds](Play%20Clouds.command) to start above the valley. Press **Enter** for the sky tour. **Space** frames the clouds, **Z** changes the weather and **K** moves the sun. Hold **backslash** to see the original sky.

Use **comma** and **period** to try other shapes in the same family. **B** pauses the wind. **Shift Z** brings back the weather for that seed and season.

Press **O** to change the view or **I** to fly over the valley. Use **−** and **=** to lower and raise the mountains. **G** lets you enter a seed. Try `9000` for the high peaks, `206` for the gorge or `12` for a marsh.

## Unity

In Package Manager, choose **Install package from disk** and select [Unity/package.json](Unity/package.json). Import the **River Valley** sample, add **River Valley Demo** to an empty GameObject and press Play. **C** frames the sky, **Z** changes the clouds and **O** visits the mountain views.

[Unreal guide](Unreal/README.md) · [Unity guide](Unity/README.md) · [Unity clouds](Unity/Documentation~/Clouds.md) · [Unity mountain views](Unity/Documentation~/MountainRanges.md)

Both skies use the cloud shapes and lighting model from [Cloud Lab](https://github.com/lovisdotio/cloud-lab) by Lovis Odin, under the [MIT license](Unreal/GrassEngine/CloudLab-LICENSE.txt).
