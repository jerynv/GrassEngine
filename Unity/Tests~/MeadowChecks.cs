using System;
using System.IO;
using System.Numerics;
using System.Runtime.InteropServices;
using GrassEngine;
using GrassEngine.Samples;

// Execute via dotnet run --project MeadowChecks.csproj. Optional argument exports the Metal fixture.
static class MeadowChecks
{
    static void Require(bool ok, string message)
    {
        if (!ok) throw new Exception(message);
    }

    internal static void Write<T>(string folder, string name, T[] data) where T : struct
    {
        using var file = File.Create(Path.Combine(folder, name + ".bin"));
        file.Write(MemoryMarshal.AsBytes(data.AsSpan()));
    }

    // Compare every deformed ribbon edge with its next coarser segment, including
    // the two edges which meet at a single triangular tip. Use nonzero pressure.
    static void CheckTransition(TuftGeometry fine, TuftGeometry coarse, int segments)
    {
        int stride = 2 * segments + 1, nextStride = segments + 1;
        const float halfWidth = 0.019f, height = 0.72f;
        Vector3 Deform(float x, float y, float z, float ribX, float ribZ, float swing, float lower)
        {
            x = x * height + ribX * halfWidth;
            z = z * height + ribZ * halfWidth;
            return new Vector3(0.8f * x - 0.6f * z + 0.53f * swing * height,
                (y - 0.61f * lower) * height, 0.6f * x + 0.8f * z - 0.43f * swing * height);
        }
        Vector3 Edge(BladeVertex v) => Deform(v.X, v.Y, v.Z, v.AxisX * v.Width * v.Side,
            v.AxisZ * v.Width * v.Side, v.T * v.T, v.T * v.Y);
        float Tip(float t) => t * (1.6f - 0.6f * t);
        int surplus = 0;
        for (int i = 0; i < fine.Vertices.Length; ++i)
        {
            int blade = i / stride, local = i % stride, row = local / 2, side = local & 1;
            var p = fine.Parents[i];
            bool removed = blade * nextStride >= coarse.Vertices.Length;
            Require(removed == (p.TipCorrection < 0), "Incorrect retained-blade mask");
            if (removed) { ++surplus; continue; }
            int Index(int r) => blade * nextStride + Math.Min(2 * r + side, nextStride - 1);
            var a = coarse.Vertices[Index(row / 2)];
            var b = coarse.Vertices[Index((row + 1) / 2)];
            var endpoint = Deform(p.X, p.Y, p.Z, p.RibX, p.RibZ, p.Swing, p.Lower);
            Require(Vector3.Distance(endpoint, 0.5f * (Edge(a) + Edge(b))) < 2e-6f,
                "Deformed edge misses next LOD");
            Require(Math.Abs(Tip(fine.Vertices[i].T) - p.TipCorrection -
                0.5f * (Tip(a.T) + Tip(b.T))) < 2e-6f, "Tip colour changes at handoff");
        }
        Require(surplus == 4 * stride, "Unexpected number of disappearing blades");
    }

    static void Main(string[] args)
    {
        if (args.Length == 2 && args[0] == "--cloud-forms")
        {
            CloudChecks.WriteForms(int.Parse(args[1]));
            return;
        }
        Require(Marshal.SizeOf<Tuft>() == 32 && Marshal.SizeOf<Patch>() == 16 &&
            Marshal.SizeOf<BladeVertex>() == 44 && Marshal.SizeOf<BladeParent>() == 32, "GPU layout mismatch");
        var layout = new MeadowLayout(0, 0, 0, 0, 48, 48, 6, 0.42f, 1337, 45);
        Require(layout.LivingTufts == 82944 && layout.Patches.Length == 1296, "Default density");
        var copy = new MeadowLayout(0, 0, 0, 0, 48, 48, 6, 0.42f, 1337, 45);
        Require(MemoryMarshal.AsBytes(layout.Roots.AsSpan()).SequenceEqual(
            MemoryMarshal.AsBytes(copy.Roots.AsSpan())), "Seed changed after a second bake");
        var rotated = new MeadowLayout(-3.5f, 1, 2, (float)Math.PI / 2, 3.5f, 7.4f, 4, 0.5f, -7, 45);
        Require(rotated.LivingTufts == 420 && rotated.Patches.Length == 8, "Partial tiles");
        for (int i = 0; i < rotated.Roots.Length; ++i)
        {
            var r = rotated.Roots[i];
            if (r.Height <= 0) continue;
            Require(Math.Abs(r.X + 3.5) <= 3.7 && Math.Abs(r.Z - 2) <= 1.75 && r.Y == 1, "Rotation");
            var p = rotated.Patches[i / 64];
            double d2 = Math.Pow(r.X - p.X, 2) + Math.Pow(r.Y - p.Y, 2) + Math.Pow(r.Z - p.Z, 2);
            Require(d2 <= p.Radius * p.Radius + 1e-5, "Patch misses a root");
        }
        var terrain = new MeadowGround(
            new float[,] { { 0, 0.1f, 0.2f }, { 0.2f, 0.3f, 0.4f }, { 0.4f, 0.5f, 0.6f } },
            new bool[,] { { true, false }, { true, true } }, 10, 2, -3, 2, 4, 10);
        Require(terrain.Sample(11, -1, out float y, out float dx, out float dz) &&
            Math.Abs(y - 3.5f) < 1e-5 && Math.Abs(dx - 0.5) < 1e-5 && Math.Abs(dz - 0.5) < 1e-5,
            "Bilinear terrain height or tangent");
        Require(!terrain.Sample(13, -1, out _, out _, out _) &&
            !terrain.Sample(9, -1, out _, out _, out _), "Hole or edge rejection");
        var hill = new MeadowLayout(12, 0, 1, 0, 4, 8, 8, 0.5f, 1337, 40, terrain);
        var steep = new MeadowLayout(12, 0, 1, 0, 4, 8, 8, 0.5f, 1337, 20, terrain);
        var mask = new MeadowLayout(12, 0, 1, 0, 4, 8, 8, 0.5f, 1337, 40, terrain,
            (u, v) => u >= 0.5f ? 0f : 1f);
        Require(hill.LivingTufts == 1536 && steep.LivingTufts == 0 && mask.LivingTufts == 1024,
            "Terrain slope, hole or mask counts");
        foreach (var p in steep.Patches) Require(p.Radius < 0, "Empty patch was not flagged");
        bool rejected = false;
        try { _ = new MeadowLayout(0, 0, 0, 0, 500, 500, 8, 0.42f, 0, 45); }
        catch (ArgumentException) { rejected = true; }
        Require(rejected, "Oversized GPU allocation accepted");

        var meshes = new[] { new TuftGeometry(12, 4), new TuftGeometry(8, 2), new TuftGeometry(4, 1) };
        CheckTransition(meshes[0], meshes[1], 4);
        CheckTransition(meshes[1], meshes[2], 2);
        for (int i = 0; i < meshes.Length; i++)
        {
            var m = meshes[i];
            Require(m.Indices.Length == new[] { 252, 72, 12 }[i], "LOD topology");
            foreach (int index in m.Indices)
                Require(index >= 0 && index < m.Vertices.Length, "Index outside vertex buffer");
            int stride = new[] { 9, 5, 3 }[i];
            for (int b = 0; b * stride < m.Vertices.Length; ++b)
            {
                var root = m.Vertices[b * stride];
                var tip = m.Vertices[b * stride + stride - 1];
                Require(root.Equals(meshes[0].Vertices[b * 9]) && tip.Equals(meshes[0].Vertices[b * 9 + 8]),
                    "LOD broke a retained root or tip");
                Require(root.T == 0 && tip.T == 1 && tip.Width == 0 && tip.Y > 0, "Blade shape");
            }
        }

        int cells = MeadowLandscape.Resolution - 1;
        var solid = new bool[cells, cells];
        for (int z = 0; z < cells; z++)
        for (int x = 0; x < cells; x++) solid[z, x] = true;
        var heights = MeadowLandscape.Heights();
        var landscape = new MeadowGround(heights, solid, -MeadowLandscape.Width / 2, MeadowLandscape.Base,
            -MeadowLandscape.Width / 2, MeadowLandscape.Step, MeadowLandscape.Step, MeadowLandscape.Range);
        var sample = new MeadowLayout(0, 0, 0, 0, 48, 48, 6, 0.42f, 1337, 45, landscape);
        Require(sample.LivingTufts == layout.LivingTufts && sample.MaxY - sample.MinY > 1.5f,
            "Demo terrain missed roots or lacks relief");

        if (args.Length > 0)
        {
            string folder = args[0];
            Directory.CreateDirectory(folder);
            Write(folder, "roots", layout.Roots);
            Write(folder, "patches", layout.Patches);
            Write(folder, "hill-roots", sample.Roots);
            Write(folder, "hill-patches", sample.Patches);
            var samples = new float[heights.Length];
            Buffer.BlockCopy(heights, 0, samples, 0, 4 * heights.Length);
            Write(folder, "heightmap", samples);
            for (int i = 0; i < meshes.Length; i++)
            {
                Write(folder, "vertices" + i, meshes[i].Vertices);
                Write(folder, "parents" + i, meshes[i].Parents);
                Write(folder, "indices" + i, meshes[i].Indices);
            }
        }
        Console.WriteLine("Passed layout, terrain, mask, bounds, LOD edge, tip colour and GPU stride checks.");
        int seed = args.Length > 2 ? int.Parse(args[2]) : 1337;
        if (args.Length > 1 && args[1] == "highlands") HighlandChecks.Run("highlands", seed);
        else
        {
            ValleyChecks.Run(args.Length > 1 ? args[1] : null, seed);
            if (args.Length == 0) HighlandChecks.Run(null, seed);
        }
    }
}
