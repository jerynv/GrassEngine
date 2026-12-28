"""Time the previous, full-density and optimized mountain draws after fixture export."""
import argparse
import csv
from pathlib import Path
import statistics
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if not Path("valley/previous.bin").is_file():
        parser.error("Copy the 0.3.1 scene.bin into valley/previous.bin first.")
    with args.output.open("w", newline="") as handle:
        writer = csv.writer(handle, lineterminator="\n")
        writer.writerow(["camera", "round", "previous_ms", "dense_ms", "current_ms"])
        for camera in (0, 5, 6, 7):
            result = subprocess.run(["./ValleyProbe", "1", str(camera), f"study-{camera}.png", "--ranges"],
                                    check=True, capture_output=True, text=True)
            rows = [line.split(",")[1:] for line in result.stdout.splitlines() if line.startswith("RANGE,")]
            assert len(rows) == 90
            assert all(int(row[0]) == camera and int(row[1]) == i and len(row) == 5
                       for i, row in enumerate(rows))
            writer.writerows(rows)
            handle.flush()
            medians = [round(statistics.median(float(row[k]) for row in rows), 4) for k in range(2, 5)]
            print("View", camera, "median ms, previous / dense / current", medians, flush=True)


if __name__ == "__main__":
    main()
