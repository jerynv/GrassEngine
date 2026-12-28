# Grass Engine 0.3.1 verification

For the mountain update, see [0.4.0 terrain measurements](mountains/measurements.md) and [Unity mountain checks](../Unity/Documentation~/MountainRanges.md).

27 December 2026 · Apple M5 Pro · macOS 27.2 · Unreal Engine 5.8

[Matched winter replay](valley/continuity/index.html) · [Grass transition measurements](valley/continuity/README.md) · [Valley validation](VALLEY.md#verification)

## Unreal release

| Check | Observed result |
| --- | --- |
| Standalone geometry | Optimized C++17 and AddressSanitizer plus UndefinedBehaviorSanitizer runs passed deterministic counts through 500,000 candidates, extreme aspect ratios, filtering, arc length, triangle area, normals, tangents, root correspondence, bounds and recovery at 30, 60 and 120 Hz. |
| Plugin build | Unreal BuildPlugin compiled both editor modules, along with game Development and Shipping targets on Mac. The two editor libraries each contain arm64 and x86_64. Game rendering was exercised on Apple silicon. |
| Asset generation | Both meshes baked with four levels and seven UV channels. The sample saved 54,000 patches, of which 8,599 carry flowering stalks. Material, triangular faces, hill alignment and collision state passed inspection in a second Unreal process. |
| Blank map | The plugin placed 12,000 patches immediately. Fixed-seed rebuilds reproduced the same transforms. New seeds changed them. Switching species, removing and restoring meshes, and black, white and cleared masks all produced the expected counts. |
| Terrain | In a temporary map, no ground gave zero hits. A collision box gave 100 placements at 30 cm. A 36° surface gave zero at a 25° limit and 100 at a 45° limit. The sample map was never overwritten by the test. |
| Distribution | The Unreal project and plugin zip files passed CRC and content comparison. The extracted project contained a real plugin directory and executable launcher. Unreal re-ran the integration tests from this extracted copy. The Unity tarball matched all 90 package files. |
| Distance changes | The signed app and editor produced identical transition summaries. All six clumps settled before each of three detail changes and the final removal in the fixed-view fixture. The previous-version map kept its 54,000 patches and ran the new renderer. |
| Saved terrain | The [upgrade fixture](../tests/saved_field.py) saved 113 patches on a slope in 0.3.0, removed the ground and compared the two instance streams after upgrade and a second save and reload. World transforms, custom data, assets, culling and shadows matched. |
| Landscape function | The editor validated the five inputs, default mask, 7,200 cm cull and projected texture in `MF_GrassCover`. The cooked rolling meadow uses it in `M_Soil`. |
| Motion | [Two types of tuft](valley/continuity/README.md#moving-camera) traversed all four distance bands in both directions in the editor game renderer. The primary GPU path repeated every silhouette in reverse and held steady for 320 stationary frames. A separate hierarchical fallback run passed the fixed-view sweeps. |
| Lens and terrain | The [zoom fixture](valley/continuity/README.md#changing-the-lens) retraced all 1,026 lens positions exactly. All eight [coverage checks](valley/continuity/field.csv) matched the corresponding patch counts in the game. |
| GPU comparison | [Two local builds](valley/continuity/README.md#gpu-cost) ran in balanced order for 24 launches and 77,760 frames. The comparison retains every launch and its original frame times. |
| Blade shading | The asset check read the final packed normal values from both static meshes. [A second render](valley/continuity/README.md#shaded-blades) used the summer foliage material and the same camera to test for lighting flashes on the six clumps. |
| Native app | A clean UE cook, Xcode bundle step, staging, compression, local signing and strict code signature verification succeeded. The arm64 Development game ran the controller fixture and produced the visual and timing evidence. |

[Selected log lines from the runs](evidence/verification.txt) · [Unreal integration script](../Unreal/Scripts/check_meadow.py) · [Release checks](../tools/check_release.py)

## Look and interaction

The [12-second walkthrough](evidence/Meadow.mp4) shows the wind, a moving eye-level view and an overhead pass with a tracked contact. It was encoded from 360 game frames at 1600 × 900, 30 fps. All frames decoded and all 359 adjacent pairs changed. This fixed-step recording illustrates movement. Use the [benchmark](BENCHMARK.md) for real frame times.

- [Eye level](evidence/meadow.png) · [Blade detail](evidence/blades.png) · [Hillside](evidence/hills.png) · [Overhead](evidence/overhead.png) · [Forced full detail](evidence/full.png)
- [Wind off](evidence/still.png) · [Contact in the same pose](evidence/contact.png). The mean absolute 8-bit RGB change inside a 280 px radius was 20.57. Beyond 610 px it was 0.69. This tests whether the bend is localized. The camera is stationary and the contact radius is 95 cm.
- [Playable view](evidence/walk.png) · [Control overlay](evidence/controls.png) · [During a step](evidence/footstep.png). The controller test feeds simulated events to Unreal's own input API. It changes height and heading, walks about 3.39 m, opens and closes the controls, checks overhead view, switches the breeze, tracking and shadow setting, and verifies the reset position. It also checks that toggling shadows retains the detail scale of both components.

The PNGs are game outputs. The white-on-black coverage renders use separate unlit materials for geometry measurement. [Media checks](evidence/media.json) include a coarse color test that would catch a blank screen or missing shader. It does not score artistic quality.

## Unity

The Unity runtime and sample scripts compiled against Unity assembly references. CPU checks ran outside the editor. The shaders were checked against URP 17.0.3 and 17.0.4. An Apple Metal harness exercised the actual compute, forward, shadow and motion paths, including a [rolling field](../Unity/Documentation~/landscape.png), [pressed grass](../Unity/Documentation~/landscape-contact.png) and [winter ridge](../Unity/Documentation~/winter-ridge-smooth.png). [Unity validation and paired timings](../Unity/Documentation~/Validation.md) describe the exact harness and its limits.

No Unity Editor installation was available to exercise Package Manager import, ShaderLab parsing, resource loading or URP pass scheduling. The probe uses the package's actual shader entry points and supplies its own camera, lighting and ground. Its GPU time cannot be compared directly with the Unreal game.

## Reproduce

Use [the Unreal build guide](../Unreal/README.md#build-and-reproduce) first. Run these commands from the GrassEngine folder. The media checks require Python 3, NumPy, Pillow, ffmpeg and ffprobe. The collector runs the benchmark captures before writing the evidence.

```sh
python3 tools/test_models.py --seeds 1024
python3 tools/test_models.py --sanitize --seeds 8
python3 -m unittest discover -s tests -v
node tests/test_map.js
python3 tools/pack_unity.py
python3 tools/check_release.py
codesign --verify --deep --strict Dist/Meadow.app
python3 Unreal/Scripts/meadow.py continuity --app
python3 Unreal/Scripts/measure_transitions.py Unreal/Meadow/Saved/GrassCapture/Packaged \
  --reference docs/valley/continuity/before.npz
python3 tools/collect_evidence.py --capture --extended
```

The collector runs the controls, stills, masks and movie checks before the timing passes. It checks freshness during each capture, validates the comparisons and copies original media, selected log lines and CSVs into `docs/evidence`. It includes the bake log when available. Omit `--capture` to verify existing working outputs. Omit `--extended` to run just the two primary configurations at 900p. To run one individual operation use e.g. `python3 Unreal/Scripts/meadow.py walk --app`. Without `--app` this uses the editor executable and writes to a separate folder.

Unity's [reproduction notes](../Unity/Tests~/README.md) cover the C# fixture and GPU harness. Other engine versions, Windows, consoles, mobile and XR have no runtime measurements here.
