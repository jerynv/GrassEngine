"""Render the four stops using the highlands fixture. Run in a scratch directory."""
import argparse
import csv
from math import ceil
from pathlib import Path
from statistics import median
import subprocess


def run(timed, reverse):
    option = "--highlands-cost" if timed else "--highlands-check"
    timings = []
    stops = list(enumerate(("bank", "pasture", "bracken", "ridge")))
    if reverse:
        stops.reverse()
    for camera, stop in stops:
        args = ["./ValleyProbe", "1", str(camera), f"highlands-{stop}.png", option, "0", "2"]
        output = subprocess.check_output(args, text=True)
        blocks = []
        for line in output.splitlines():
            if line.startswith("HIGHLAND_GPU,"):
                _, number, block, selective, reference = line.split(",")
                if int(number) != camera or int(block) != len(blocks):
                    raise RuntimeError("Invalid trial sequence")
                blocks.append((float(selective), float(reference)))
                timings.append((stop, block, selective, reference))
            else:
                print(line)
        if timed:
            if len(blocks) != 36:
                raise RuntimeError("Missing GPU trials")
            active, full = zip(*blocks)
            p95 = sorted(active)[ceil(len(active) * .95) - 1]
            reduction = 100 * (1 - median(active) / median(full))
            print(f"{stop} · all layers {median(full):.4f} ms · selective {median(active):.4f} ms "
                  f"· p95 {p95:.4f} ms · {reduction:.1f}% reduction")
    if timed:
        name = "highlands-reverse-cost.csv" if reverse else "highlands-cost.csv"
        with open(name, "w", newline="") as file:
            writer = csv.writer(file, lineterminator="\n")
            writer.writerow(("stop", "block", "selective_ms", "all_layers_ms"))
            writer.writerows(timings)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--time", action="store_true", help="Time the terrain and stone passes on the GPU")
    if not Path("highlands/scene.bin").is_file():
        parser.error("Generate the highlands fixture and run in the same folder as ValleyProbe.")
    parser.add_argument("--reverse", action="store_true", help="Start on the ridge to check ordering effects")
    args = parser.parse_args()
    run(args.time, args.reverse)
