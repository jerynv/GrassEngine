"""Run beside ValleyProbe and the seed 1337 fixture. Outputs stay in scratch."""
import argparse
import csv
from pathlib import Path
from statistics import median
import subprocess

FAMILIES = ("cumulus", "cumulonimbus", "cirrus", "lenticular", "mammatus",
            "stratocumulus", "supercell", "sea")
TIMINGS = ("bake", "classic", "direct", "cached", "animated", "projection")


def probe(kind, mode="", seconds=2, season=1, camera=8):
    suffix = "-winter" if season == 3 else ""
    if camera == 0:
        suffix += "-river"
    filename = Path(f"cloud-{FAMILIES[kind]}{mode}{suffix}-{seconds}.png")
    result = subprocess.run(["./ValleyProbe", str(season), str(camera), str(filename), "--cloud" + mode,
                             str(kind), str(seconds)], check=True, stdout=subprocess.PIPE, text=True)
    return filename, result.stdout.splitlines()


def compare():
    # Pillow is only needed to measure pixel errors in the sky above the tallest peak.
    from PIL import Image, ImageChops, ImageStat

    def error(a, b, crop=(0, 0, 1600, 430)):
        with Image.open(a) as first, Image.open(b) as second:
            assert first.size == second.size == (1600, 900)
            difference = ImageChops.difference(first, second).crop(crop).convert("RGB")
            channels = ImageStat.Stat(difference)
            return sum(channels.mean) / 3, (sum(x*x for x in channels.rms) / 3) ** .5

    for camera, crop in [(8, (0, 0, 1600, 430)), (0, (0, 560, 1600, 900))]:
        before, _ = probe(0, camera=camera)
        rotated, _ = probe(0, "-rotate", camera=camera)
        paused, _ = probe(0, "-hold", camera=camera)
        change, _ = error(before, rotated, crop)
        deviation, _ = error(rotated, paused, crop)
        if change < .1 or deviation > .1:
            raise RuntimeError("light did not update or the pause copy changed the displayed blend")
        print(f"Camera {camera}, changed light MAE {change:.5f}, pause copy error {deviation:.5f}")

    with open("cloud-quality.csv", "w", newline="") as file:
        writer = csv.writer(file, lineterminator="\n")
        writer.writerow(("family", "projection_mae", "projection_rmse", "blend_mae", "blend_rmse"))
        for index, name in enumerate(FAMILIES):
            full, _ = probe(index)
            sliced, _ = probe(index, "-slices")
            if full.read_bytes() != sliced.read_bytes():
                raise RuntimeError(name + " changed between full and sliced dispatch")
            if index == 0:
                moved, _ = probe(index, "-shift")
                winter, _ = probe(index, season=3)
                updated, _ = probe(index, "-season", season=3)
                if winter.read_bytes() != updated.read_bytes() or winter.read_bytes() == full.read_bytes():
                    raise RuntimeError("updating the season on a fixed volume did not match a fresh winter frame")
                translation, _ = error(moved, full)
                if translation > .01:
                    raise RuntimeError("translated camera changed the sky")
                print("Season update matched winter, translation MAE", f"{translation:.6f}")
            direct, _ = probe(index, "-direct")
            blend, _ = probe(index, "-blend")
            middle, _ = probe(index, seconds=2 + 16 / 60)
            later, _ = probe(index, seconds=46)
            if full.read_bytes() == later.read_bytes():
                raise RuntimeError(name + " did not move")
            values = [f"{n:.5f}" for n in (*error(full, direct), *error(blend, middle))]
            writer.writerow((name, *values))
            print(name, "matched sliced frame and moved at 46s, pixel errors", *values, flush=True)


def measure():
    with open("cloud-gpu.csv", "w", newline="") as file:
        writer = csv.writer(file, lineterminator="\n")
        writer.writerow(("family", "round", *(label + "_ms" for label in TIMINGS)))
        print("Median milliseconds for", *TIMINGS, flush=True)
        for index, name in enumerate(FAMILIES):
            _, lines = probe(index, "-cost")
            rounds = [line.split(",") for line in lines if line.startswith("CLOUD,")]
            if len(rounds) != 96:
                raise RuntimeError("incomplete measurements")
            for i, row in enumerate(rounds):
                if row[1:4] != ["8", str(index), str(i)] or len(row) != 10:
                    raise RuntimeError("unexpected sample order")
                writer.writerow((name, *row[3:]))
            file.flush()
            times = [median(float(row[k]) for row in rounds) for k in range(4, 10)]
            print(name, *(f"{n:.4f}" for n in times), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--measure", action="store_true", help="profile GPU time instead of comparing images")
    if Path.cwd().is_relative_to(Path(__file__).resolve().parents[2]):
        parser.error("Run in the working directory of the compiled offscreen probe")
    options = parser.parse_args()
    if options.measure:
        measure()
    else:
        compare()
