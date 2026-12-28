# Rolling meadow performance · 0.3.1

At 1600 × 900 the adaptive renderer used **60.5% less median whole-frame GPU time** than forcing full detail on every visible clump. At 3840 × 2160 the reduction was **41.2%**. Both use the current code and identical plants. For the cost of adding the transitions, see the [comparison with 0.3.0](valley/continuity/README.md#gpu-cost).

[Interactive comparison](preview.html) · [900p shadows on](evidence/frames.csv) · [Shadows off](evidence/lean-frames.csv) · [Shadows-off statistics](evidence/lean-summary.json) · [Verification](VALIDATION.md)

## Whole-frame measurements

Times are in milliseconds. Lower is faster. The four resolutions use the same 0.64 detail distance scale with grass shadows enabled. Each number summarizes 1,080 timed frames.

| Resolution | Adaptive GPU median | Adaptive GPU p95 | Full GPU median | Full GPU p95 | Ground GPU median | Median reduction |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [1600 × 900](evidence/frames.csv) | **7.33** | 8.01 | 18.56 | 20.63 | 5.69 | [60.5%](evidence/summary.json) |
| [1920 × 1080](evidence/1080p-frames.csv) | **8.67** | 9.04 | 20.21 | 22.44 | 6.49 | [57.1%](evidence/1080p-summary.json) |
| [2560 × 1440](evidence/1440p-frames.csv) | **12.21** | 12.51 | 24.62 | 26.75 | 6.33 | [50.4%](evidence/1440p-summary.json) |
| [3840 × 2160](evidence/2160p-frames.csv) | **22.79** | 23.68 | 38.77 | 41.61 | 13.94 | [41.2%](evidence/2160p-summary.json) |

At 1440p the moving camera had a median elapsed frame time of 12.27 ms and a p95 of 12.63 ms. At 4K these were 22.97 and 23.88 ms. Sustaining 60 fps requires frames of at most 16.67 ms.

### CPU, GPU and shadows at 1600 × 900

| Grass shadows | Geometry | GPU median | GPU p95 | Wall median | Wall p95 | Game thread median | Render thread median |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| On | Adaptive | 7.33 | 8.01 | 8.73 | 13.36 | 0.37 | 8.74 |
| On | Full | 18.56 | 20.63 | 18.65 | 20.71 | 0.40 | 18.62 |
| On | Hidden | 5.69 | 7.81 | 8.56 | 12.38 | 0.33 | 8.53 |
| Off | Adaptive | 6.33 | 7.00 | 8.65 | 12.51 | 0.37 | 8.66 |
| Off | Full | 15.03 | 17.20 | 15.11 | 17.28 | 0.40 | 15.05 |
| Off | Hidden | 6.37 | 7.92 | 8.55 | 12.02 | 0.34 | 8.52 |

With shadows, adaptive GPU medians by pass were 7.47 / 7.32 / 7.30 ms. Full detail measured 18.58 / 18.56 / 18.55 ms. Turning off grass shadows gave 6.33 ms with adaptive detail. GPU and CPU work overlap. Frame pacing and waiting can put measured wall time above GPU time. Ground-only timings changed between runs, and the 900p shadow-free median was close to the ground-only median. Subtracting them cannot identify the cost of individual blades.

### Detail with shadows off

Pressing **V** keeps the same 0.64 detail distance scale. A [separate 0.42 trial](evidence/coarse-frames.csv) measured 6.06 ms instead of 6.33 ms at 900p with shadows off. The largest hillside coverage drop in an 80 × 50 window was 7.65 points at 0.42 and 6.03 points at 0.64. The corresponding overhead losses were 15.50 and 0.35 points. [Coarse statistics](evidence/coarse-summary.json) · [Coarse coverage](evidence/coarse-coverage.json)

The [initial tuning experiments](evidence/tuning/measurements.json) and the [low-battery trace](evidence/tuning/low-battery.csv) came from the earlier 0.2 field. All tables above use new measurements of 0.3.1.

### Scene and method

- Unreal Engine **5.8.3** (CL 58210709), native arm64 Development game, macOS 27.2, Apple M5 Pro, 16 GPU cores, 24 GB unified memory, Metal. Tested offscreen on AC power with 100% screen percentage. Temporal AA, scalability level 3, no motion blur, no dynamic resolution, no VSync and no frame-rate cap.
- 54,000 instances in two batches with GPU detail selection, seed 1337, 85 × 85 m, 8,599 flowering patches. Detail scale 0.64. The sun uses three conventional cascades to 15 m. Shadow-free passes disable grass shadow casting only. The **V** switch applies the same shadow setting in the game.
- A camera travels about 12.35 m and turns 22° while changing height. Wind stays on. Contact tracking is off for repeatable measurements. There is no file capture during the measured passes. The game adds the CSV rows in memory and writes them at the end.
- Each pass uses 90 warmup frames and 360 timed frames. A fixed 60 Hz simulation step aligns the 7.5 s wind cycle across passes. Real frame intervals use the platform clock. The order rotates through hidden/adaptive/full, full/hidden/adaptive and adaptive/full/hidden. This gives 3,240 timed frames per configuration.
- **Full** sets `foliage.ForceLOD 0` and forces the two batches to use the near mesh with morphing off. **Adaptive** restores automatic detail with `-1`. **Hidden** hides both grass components while keeping the terrain, lighting and sky. [Logs](evidence/verification.txt) record the applied values. GPU time uses Unreal's `RHIGetGPUFrameCycles`. Engine counters can lag a few frames. The analysis pools all valid frames, uses the median and nearest-rank p95, and retains per-pass results. The RHI draw and primitive counters returned zero and are marked unavailable in the summaries.

## Does cheaper geometry leave holes?

The geometry masks hold all roots and the camera fixed and disable wind, atmosphere and antialiasing. Coverage is the fraction of 1,440,000 pixels above the white threshold. The local comparison checks every aligned 80 × 50 pixel window. Intersection over union (IoU) measures overlap between the two silhouettes.

| Camera | Adaptive | Full | Difference in percentage points | Largest local drop in points | IoU |
| --- | ---: | ---: | ---: | ---: | ---: |
| Eye level | [71.137%](evidence/coverage-0.png) | [71.240%](evidence/coverage-1.png) | -0.103 | 3.125 | 0.9859 |
| Hillside | [70.235%](evidence/coverage-2.png) | [70.669%](evidence/coverage-3.png) | -0.434 | 6.025 | 0.8125 |
| Overhead | [52.234%](evidence/coverage-4.png) | [52.228%](evidence/coverage-5.png) | +0.005 | 0.350 | 0.9991 |

Total coverage stayed within half a percentage point of forced full detail at every viewpoint. Individual leaves change shape, especially on the hillside. [Raw results](evidence/coverage.json) · [Motion and the end of geometry](valley/continuity/README.md) · [Lit stills and film](VALIDATION.md#look-and-interaction)

## Placement cost

In the extracted sample project, five flat-plane **Rebuild** calls took a median of **4.52 ms** for 12,000 candidates and **28.46 ms** for 54,000. These editor times include the Python call, mesh assignment, transform generation and submission. Asynchronous tree completion and GPU upload happen separately. World-static placement adds a synchronous trace per surviving candidate.

## Repeat the experiment

Run from GrassEngine after [building Meadow](../Unreal/README.md#build-and-reproduce). The command records 19,440 measured frames over six runs and refreshes the captures, tables of raw data and interactive chart.

```sh
python3 tools/collect_evidence.py --capture --extended
```

To inspect one case, run `python3 Unreal/Scripts/meadow.py bench --app` with an optional `--lean`, `--height` or `--detail-scale`. Each capture replaces the working output for its configuration. [Capture code](../Unreal/GrassEngine/Source/GrassEngine/Private/GrassCapture.cpp) · [Geometry model](../Unreal/GrassEngine/Source/GrassEngine/Public/GrassModel.h)

## Unity shader workload

The [standalone Metal experiment](../Unity/Documentation~/Validation.md) kept 46,318 visible tufts while reducing grass triangles from 3,890,712 to 965,492. Projected detail was faster than forced near geometry in all 1,080 matched pairs. The median ratios were 0.491, 0.495 and 0.495. [Per-pair data](../Unity/Documentation~/paired.csv). This fixture excludes the Unity render loop, scene lighting passes, shadows and presentation.
