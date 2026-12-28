"""Build a paired CPU comparison against an unpacked 0.3.1 Unity source folder."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parents[1]
PROJECT = """<Project Sdk="Microsoft.NET.Sdk">
<PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net8.0</TargetFramework>
    <TreatWarningsAsErrors>true</TreatWarningsAsErrors>
</PropertyGroup>
</Project>
"""
DRIVER = r"""
using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using Current = GrassEngine;

CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
using var csv = new StreamWriter(args[0]);
csv.WriteLine("seed,round,first,previous_ms,current_ms,previous_bytes,current_bytes");
foreach (int seed in new[] {1337, 0, -1, 76081, 6, 9, 10, 13})
{
    var before = new Previous.ValleyLandscape(seed);
    var after = new Current.ValleyLandscape(seed);
    var oldMesh = new Previous.ValleyMesh();
    var newMesh = new Current.ValleyMesh();
    var timber = new Current.ValleyMesh();
    (double ms, long bytes) Measure(bool updated)
    {
        long bytes = GC.GetAllocatedBytesForCurrentThread();
        long start = Stopwatch.GetTimestamp();
        if (updated) Current.ValleyGeometry.Ridge(after, newMesh, 1, timber);
        else Previous.ValleyGeometry.Ridge(before, oldMesh);
        double ms = Stopwatch.GetElapsedTime(start).TotalMilliseconds;
        return (ms, GC.GetAllocatedBytesForCurrentThread() - bytes);
    }
    for (int i = -8; i < 40; i++)
    {
        bool currentFirst = (i & 1) != 0;
        var a = Measure(currentFirst);
        var b = Measure(!currentFirst);
        if (i < 0) continue;
        string first = currentFirst ? "current" : "previous";
        if (currentFirst) (a, b) = (b, a);
        csv.WriteLine($"{seed},{i},{first},{a.ms:F5},{b.ms:F5},{a.bytes},{b.bytes}");
    }
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("previous", type=Path, help="Unity folder from commit b3e95be")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="RangeCost-") as temp:
        root = Path(temp)
        # Build the two implementations into the same process and assembly. Rename
        # only the old package namespace so each run can alternate the order.
        for source, name in ((args.previous, "Previous"), (HERE, "GrassEngine")):
            runtime = source / "Runtime"
            paths = [runtime / "TuftGeometry.cs", runtime / "MeadowLayout.cs", *runtime.glob("Valley*.cs")]
            for path in paths:
                content = path.read_text().replace("namespace GrassEngine", f"namespace {name}")
                content = content.replace("using static GrassEngine.", f"using static {name}.")
                (root / (name + path.name)).write_text(content)
        (root / "Cost.csproj").write_text(PROJECT)
        (root / "Cost.cs").write_text(DRIVER)
        subprocess.run(["dotnet", "build", "-c", "Release", "-p:UseSharedCompilation=false"],
                       cwd=root, check=True)
        subprocess.run(["dotnet", "bin/Release/net8.0/Cost.dll", args.output.resolve()],
                       cwd=root, check=True, env={**os.environ, "DOTNET_TieredCompilation": "0"})


if __name__ == "__main__":
    main()
