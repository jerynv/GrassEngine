# Grass Engine

Procedural grass for Unreal Engine 5.8 and Unity 6 URP. Plant it on your own terrain or generate a river valley from a seed.

![Wildflowers and grass along the river in the Unreal demo, seed 1337](docs/valley/photos/bank.webp)

## Unreal

Copy [Unreal/GrassEngine](Unreal/GrassEngine) into your project's `Plugins` folder and rebuild. Enable **Grass Engine**, then place a **Grass Field** or **River Valley** actor.

On macOS with Unreal 5.8 and Xcode installed, you can launch the [demo](Unreal/Meadow/PLAY.md) from the repo root.

```sh
python3 Unreal/Scripts/meadow.py package
python3 Unreal/Scripts/valley.py play
```

Press **U** for a tour or **G** to enter a seed. Try `12` for a marsh or `2` for a forest growing back after a fire.

## Unity

In Package Manager, choose **Install package from disk** and select [Unity/package.json](Unity/package.json). Import the **River Valley** sample, add **River Valley Demo** to an empty GameObject and press Play.

[Unreal guide](Unreal/README.md) · [Unity guide](Unity/README.md) · [Before and after](docs/valley/continuity/README.md) · [Frame times](docs/valley/measurements/README.md)
