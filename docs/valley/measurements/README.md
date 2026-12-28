# River Valley frame times

Unreal Engine 5.8.3 Development game on Apple M5 Pro with macOS 27.2 (26B5091g) and METAL_SM6. The 19 runs recorded 61,560 timed frames. Each value below is in milliseconds. Each scene has three passes of 360 measured frames after 80 warm-up frames per pass.

[Interactive chart](../index.html) · [Capture method](../../VALLEY.md#performance-method) · [Per-pass and pooled statistics](summary.json)

## Habitats at 1600 × 900

The seed link opens its raw CSV. The terrain pass includes the sky and river. The lean pass keeps the vegetation and disables grass shadow casting. The full pass uses the sample defaults. Both full columns on the right measure elapsed frame time on the host.

| Habitat | Seed | Terrain GPU median | Lean GPU median | Full GPU median | Full GPU P95 | Full wall median | Full wall P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Floodplain | [1337](seed-1337-900.csv) | 6.35 | 11.52 | 12.58 | 12.80 | 12.62 | 12.93 |
| Alpine meadow | [9000](seed-9000-900.csv) | 6.25 | 11.08 | 11.90 | 12.11 | 11.93 | 12.26 |
| River gorge | [0](seed-0-900.csv) | 5.99 | 9.73 | 10.62 | 10.83 | 10.64 | 10.99 |
| Chalk downs | [5](seed-5-900.csv) | 6.62 | 10.66 | 12.05 | 12.36 | 12.11 | 12.48 |
| Lowland fen | [12](seed-12-900.csv) | 6.35 | 11.38 | 12.60 | 13.43 | 12.68 | 13.56 |
| Fire regrowth | [2](seed-2-900.csv) | 5.63 | 12.49 | 13.51 | 14.12 | 13.60 | 14.22 |
| Boreal forest | [1](seed-1-900.csv) | 6.37 | 13.36 | 15.34 | 15.72 | 15.42 | 15.86 |
| Hardwood forest | [17](seed-17-900.csv) | 6.13 | 14.07 | 15.48 | 15.77 | 15.53 | 15.90 |

## Default window at 1440 × 810

These offscreen measurements use the dimensions configured for the Mac game’s default window. Desktop compositing, active applications and the display refresh rate can affect interactive play.

| Habitat | Seed | Terrain GPU median | Lean GPU median | Full GPU median | Full GPU P95 | Full wall median | Full wall P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Floodplain | [1337](seed-1337-810.csv) | 6.61 | 10.60 | 11.63 | 11.86 | 11.67 | 11.99 |
| Alpine meadow | [9000](seed-9000-810.csv) | 6.44 | 10.46 | 11.25 | 11.47 | 11.30 | 11.62 |
| River gorge | [0](seed-0-810.csv) | 6.07 | 9.10 | 10.08 | 10.47 | 10.14 | 10.62 |
| Chalk downs | [5](seed-5-810.csv) | 6.30 | 7.86 | 9.11 | 9.37 | 9.12 | 9.52 |
| Lowland fen | [12](seed-12-810.csv) | 6.10 | 9.12 | 9.99 | 10.21 | 9.99 | 10.35 |
| Fire regrowth | [2](seed-2-810.csv) | 6.11 | 10.87 | 11.64 | 11.95 | 11.70 | 12.09 |
| Boreal forest | [1](seed-1-810.csv) | 6.41 | 12.36 | 13.31 | 13.52 | 13.36 | 13.65 |
| Hardwood forest | [17](seed-17-810.csv) | 6.19 | 13.24 | 14.13 | 14.34 | 14.18 | 14.46 |

## Floodplain by resolution

| Viewport | Seed | Terrain GPU median | Lean GPU median | Full GPU median | Full GPU P95 | Full wall median | Full wall P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1440 × 810 | [1337](seed-1337-810.csv) | 6.61 | 10.60 | 11.63 | 11.86 | 11.67 | 11.99 |
| 1600 × 900 | [1337](seed-1337-900.csv) | 6.35 | 11.52 | 12.58 | 12.80 | 12.62 | 12.93 |
| 1920 × 1080 | [1337](seed-1337-1080.csv) | 6.23 | 13.41 | 14.52 | 14.97 | 14.56 | 15.07 |
| 2560 × 1440 | [1337](seed-1337-1440.csv) | 10.68 | 18.84 | 20.08 | 20.86 | 20.18 | 20.99 |
| 3840 × 2160 | [1337](seed-1337-2160.csv) | 22.30 | 31.09 | 32.64 | 33.52 | 32.72 | 33.57 |

## Population by habitat

Counts describe each entire generated world. The renderer culls individual clusters and selects mesh detail by distance. Deadwood is included in the tree count. Herbs include flowers, ferns and bulrushes. A grass patch contains multiple blade roots.

| Habitat | Seed | Trees | Deadwood | Shrubs | Herbs | Stones | Grass patches |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Floodplain | 1,337 | 5,803 | 322 | 2,186 | 12,442 | 1,752 | 223,896 |
| Alpine meadow | 9,000 | 2,533 | 122 | 825 | 11,758 | 2,783 | 236,074 |
| River gorge | 0 | 2,114 | 114 | 1,212 | 8,058 | 5,330 | 163,989 |
| Chalk downs | 5 | 2,988 | 187 | 1,215 | 12,248 | 1,691 | 265,801 |
| Lowland fen | 12 | 4,695 | 245 | 2,824 | 9,895 | 1,506 | 220,795 |
| Fire regrowth | 2 | 5,400 | 2,003 | 988 | 10,433 | 2,390 | 165,952 |
| Boreal forest | 1 | 6,369 | 351 | 2,116 | 8,418 | 1,790 | 221,233 |
| Hardwood forest | 17 | 6,277 | 338 | 2,545 | 10,176 | 1,717 | 208,936 |

## Variation between passes

GPU medians in the full scene, in milliseconds. The treatment order rotates each pass. The three passes cover the same moving camera path in one process. They are correlated measurements.

| Seed | Height | Pass 1 | Pass 2 | Pass 3 |
| ---: | ---: | ---: | ---: | ---: |
| 1337 | 900 | 12.63 | 12.61 | 12.52 |
| 9000 | 900 | 11.94 | 11.91 | 11.86 |
| 0 | 900 | 10.61 | 10.62 | 10.62 |
| 5 | 900 | 12.05 | 12.00 | 12.12 |
| 12 | 900 | 13.04 | 12.73 | 12.00 |
| 2 | 900 | 13.91 | 13.64 | 13.19 |
| 1 | 900 | 15.55 | 15.40 | 15.16 |
| 17 | 900 | 14.90 | 15.63 | 15.52 |
| 1337 | 1080 | 13.95 | 14.61 | 14.77 |
| 1337 | 1440 | 20.07 | 20.12 | 20.04 |
| 1337 | 2160 | 33.20 | 32.65 | 31.90 |
| 1337 | 810 | 11.66 | 11.62 | 11.62 |
| 9000 | 810 | 11.27 | 11.26 | 11.24 |
| 0 | 810 | 10.27 | 10.26 | 9.99 |
| 5 | 810 | 9.15 | 9.13 | 9.08 |
| 12 | 810 | 10.03 | 10.02 | 9.92 |
| 2 | 810 | 11.63 | 11.65 | 11.65 |
| 1 | 810 | 13.31 | 13.33 | 13.29 |
| 17 | 810 | 14.15 | 14.11 | 14.14 |
