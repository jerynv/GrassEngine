# Grass Engine

Procedural grass for Unreal Engine 5.8 and Unity 6 URP. Plant it on your own terrain or generate a river, forests and mountains from a seed.

![The river and the mountains above it in Unreal, seed 1337](docs/mountains/overlook.webp)

[Mountain flight](docs/mountains/Mountains.mp4) · [Terrain comparison](docs/mountains/README.md) · [Frame times](docs/mountains/measurements.md) · [Grass transitions](docs/valley/continuity/README.md)

## Unreal

Copy [Unreal/GrassEngine](Unreal/GrassEngine) into your project's `Plugins` folder and rebuild. Enable **Grass Engine**, then place a **Grass Field** or **River Valley** actor.

On a Mac with Unreal 5.8 and Xcode installed, run these from the repo root to try the [demo](Unreal/Meadow/PLAY.md).

```sh
python3 Unreal/Scripts/meadow.py package
python3 Unreal/Scripts/valley.py play
```

Press **O** to change the view or **I** to fly over the valley. Use **−** and **=** to lower and raise the mountains. **G** lets you enter a seed. Try `9000` for the high peaks, `206` for the gorge or `12` for a marsh.

## Unity

In Package Manager, choose **Install package from disk** and select [Unity/package.json](Unity/package.json). Import the **River Valley** sample, add **River Valley Demo** to an empty GameObject and press Play. Press **O** to visit the overlook, north face and high pass.

[Unreal guide](Unreal/README.md) · [Unity guide](Unity/README.md) · [Unity mountain views](Unity/Documentation~/MountainRanges.md)
