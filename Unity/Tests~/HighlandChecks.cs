using System;
using System.Diagnostics;
using System.IO;
using System.Numerics;
using System.Runtime.InteropServices;
using GrassEngine;
using static GrassEngine.ValleyHighlands;
using static ValleyChecks;

static class HighlandChecks
{
    static readonly ValleyView[] Stops =
        { ValleyView.RiverBank, ValleyView.Watershed, ValleyView.MeadowEdge, ValleyView.UpperRiver };

    static void Check(bool condition, string message)
    {
        if (!condition) throw new Exception(message);
    }

    static void Survey(ValleyHighlands map)
    {
        Check(map.Contains(West, South) && map.Contains(East, North) &&
            !map.Contains(East + .1f, 0) && !map.Contains(float.NaN, 0), "Highland bounds");
        Check(map.Elevation(West, South) > 0 && map.Elevation(East, North) > 0, "Missing divide");
        Check(map.TreeCount > 50 && map.FernCount > 100 && map.ShrubCount > 5, "No shelter belt");
        Check(map.Elevation(-500, 0) < -30 && map.Elevation(-510, 2900) < -3, "Missing glacial lake");
        var a = map.Route(0);
        float gain = 0, steepest = 0, length = 0, at = 0;
        for (int i = 1; i <= 4096; i++)
        {
            var b = map.Route(i / 4096f);
            var d = b - a;
            gain += Math.Max(0, d.Y);
            length += d.Length();
            float slope = Math.Abs(d.Y) / MathF.Sqrt(d.X * d.X + d.Z * d.Z);
            if (slope > steepest) { steepest = slope; at = b.X; }
            Check(map.Contains(b.X, b.Z) && b.Y > 0 && b.Y == map.Elevation(b.X, b.Z), "Unsound trail");
            a = b;
        }
        Console.WriteLine($"HIGHLAND,{map.Seed},{map.Relief},{a.Y:F2},{gain:F2},{length:F2}," +
            $"{steepest:F3},{at:F2},{map.TreeCount},{map.ShrubCount},{map.FernCount}");
        Check(a.Y > 280 && gain > 300 && length > Ridge, "Missing mountain ascent");
        Check(steepest < 1, "Unwalkable pitch on the marked route");
        foreach (var view in Stops)
        {
            map.Camera(view, out var eye, out var target);
            float clearance = eye.Y - map.Elevation(eye.X, eye.Z);
            Check(Math.Abs(clearance - 1.75f) < .001f && target.Z > eye.Z, "View off the trail");
        }
        foreach (var p in map.Census)
            Check(p.Root.Y > 0 && p.Root.Y == map.Elevation(p.Root.X, p.Root.Z), "Floating vegetation");
    }

    static void Stream(ValleyHighlands map)
    {
        var origin = new Vector3(347, 118, -781);
        var cache = new ValleySward(map, origin, 3.75f, .41f, GrassSlope);
        var p = origin + map.Route(.38f);
        Check(cache.Move(p.X, p.Z) && cache.Count > 1000, "No grass after a teleport");
        Check(!cache.KeepMotion, "New window has no motion history");
        var roots = cache.Layout.Roots;
        var original = (Tuft[])roots.Clone();
        var blocks = cache.Layout.Patches;
        Check(!cache.Move(p.X, p.Z) && cache.Written == 0, "Static camera writes to the GPU");
        int changed = 0;
        void Upload(MeadowLayout layout, int offset, int count)
        {
            Check(layout == cache.Layout && count > 0 && offset >= 0 && offset + count <= blocks.Length,
                "Wrong streaming upload range");
            changed += count;
        }
        int stride = 64;
        cache.Move(p.X + 5, p.Z, Upload);
        Check(cache.KeepMotion, "Ordinary travel discarded motion history");
        Check(changed == cache.Written && changed > 0 && changed < blocks.Length / 8, "Excessive streaming traffic");
        int living = 0;
        for (int k = 0; k < roots.Length; k++)
        {
            var root = roots[k];
            var old = original[k];
            if (root.Height > 0)
            {
                living++;
                var pos = new Vector3(root.X, root.Y, root.Z) - origin;
                float ground = map.Elevation(pos.X, pos.Z);
                Check(ground > .26f && Math.Abs(ground - pos.Y) < .002f, "Grass detached from a triangle");
                var patch = blocks[k / stride];
                var center = new Vector3(patch.X, patch.Y, patch.Z);
                Check(Vector3.Distance(center, pos + origin) <= patch.Radius + .001f, "Root outside patch");
            }
            if (old.Height <= 0 || Vector3.Distance(p, new Vector3(old.X, old.Y, old.Z)) > 54) continue;
            Check(old.Equals(root), "Entering a new patch disturbed the visible turf");
        }
        Check(living == cache.Count, "Living count drift");
        cache.Move(origin.X + 4100, origin.Z + 100);
        cache.Move(p.X, p.Z);
        Check(!cache.KeepMotion, "Teleport reused the previous hillside's motion");
        Check(MemoryMarshal.AsBytes(original.AsSpan()).SequenceEqual(MemoryMarshal.AsBytes(roots.AsSpan())),
            "Traversal changed root IDs");
        var watch = new Stopwatch();
        double[] times = new double[240];
        long updates = 0, allocated = 0;
        for (int i = 0; i < 256; i++)
        {
            float x = 307 + i * 4.266667f;
            long before = GC.GetAllocatedBytesForCurrentThread();
            watch.Restart();
            cache.Move(origin.X + x, origin.Z + map.TrailZ(x));
            watch.Stop();
            long bytes = GC.GetAllocatedBytesForCurrentThread() - before;
            if (i < 16) continue;
            allocated += bytes;
            times[i - 16] = watch.Elapsed.TotalMilliseconds;
            updates += cache.Written;
        }
        Array.Sort(times);
        Console.WriteLine($"SWARD,{roots.Length},{blocks.Length},{.5 * (times[119] + times[120]):F3},{times[227]:F3}," +
            $"{updates * (16 + 32 * stride) / times.Length},{allocated}");
        Check(allocated == 0, "Allocating on a grass strip refresh");
    }

    static void Sky(ValleyHighlands map, string output)
    {
        map.Camera(ValleyView.Cloudscape, out var eye, out var target);
        using var camera = new BinaryWriter(File.Create(Path.Combine(output, "cloud-view.bin")));
        WriteVector(camera, eye);
        WriteVector(camera, target);
        camera.Write(ValleyCloudSky.Fov);
        camera.Write(ValleyCloudSky.FieldWidth);
        camera.Write(ValleyCloudSky.FieldHeight);
        camera.Write(ValleyCloudSky.LightWidth);
        camera.Write(ValleyCloudSky.LightHeight);
        int seed = ValleyCloudForm.WeatherSeed(map.Seed, true, 0);
        byte[] reuse = null;
        for (int i = 0; i < 8; i++)
        {
            var family = (CloudFamily)(i + 1);
            var form = new ValleyCloudForm(family, seed, reuse);
            reuse = form.Data;
            float transmission = ValleyCloudSky.Transmission(family);
            var sky = new ValleyCloudSky(form, SkyYaw, Climate, ValleySeason.Summer, Vector3.Zero,
                Daylight, ValleyCloudSky.Spectrum * transmission, 1, 1.38f);
            using var file = File.Create(Path.Combine(output, $"cloud{i}.bin"));
            file.Write(MemoryMarshal.AsBytes(new[] { sky }.AsSpan()));
            file.Write(MemoryMarshal.AsBytes(new[] { sky.MapWidth, sky.MapHeight }.AsSpan()));
            file.Write(MemoryMarshal.AsBytes(new[] { transmission }.AsSpan()));
            file.Write(form.Data);
        }
    }

    static void Fixtures(ValleyHighlands map, string output, BinaryWriter scene)
    {
        var atlas = new ValleyAtlas(map.Seed, true);
        MeadowChecks.Write(output, "atlas", atlas.Pixels);
        MeadowChecks.Write(output, "noise", atlas.Noise);
        MeadowChecks.Write(output, "reflection", map.ReflectionMap());
        Sky(map, output);
        using var views = new BinaryWriter(File.Create(Path.Combine(output, "views.bin")));
        WriteVector(views, Daylight);
        var sward = new ValleySward(map, Vector3.Zero, ValleyLandscape.GrassRate, ValleyLandscape.GrassHeight, GrassSlope);
        for (int i = 0; i < Stops.Length; i++)
        {
            map.Camera(Stops[i], out var eye, out var target);
            WriteVector(scene, eye);
            WriteVector(scene, target);
            views.Write(Fov(Stops[i]));
            sward.Move(eye.X, eye.Z);
            MeadowChecks.Write(output, $"roots{i}", sward.Layout.Roots);
            MeadowChecks.Write(output, $"patches{i}", sward.Layout.Patches);
        }
        scene.Write(8);
    }

    public static void Run(string output, int seed)
    {
        var start = Stopwatch.StartNew();
        var map = new ValleyHighlands(seed);
        Console.WriteLine($"Highlands terrain and vegetation {start.Elapsed.TotalMilliseconds:F2} ms");
        Survey(map);
        Stream(map);
        var replay = new ValleyHighlands(seed);
        var changed = new ValleyHighlands(unchecked(seed + 1));
        Check(map.Census.Count == replay.Census.Count && map.Route(.45f) == replay.Route(.45f) &&
            map.Route(.95f) == replay.Route(.95f), "Replay changed the ridge or population");
        Check(map.Route(.45f) != changed.Route(.45f), "Landscape seed ignored");
        foreach (float rate in new[] { 1, 5 })
        {
            var sward = new ValleySward(map, Vector3.Zero, rate, .41f, GrassSlope);
            Check(sward.Move(-500, 0) && sward.Count == 0, "Submerged roots");
            Check(sward.Move(Ridge, map.TrailZ(Ridge)), "Dry ground did not invalidate the lake window");
            Check(sward.Layout.Patches.Length <= MeadowLayout.MaxPatches, "Moving patch overflow");
        }
        int sweep = int.TryParse(Environment.GetEnvironmentVariable("HIGHLANDS_SWEEP"), out int n) ? n : 0;
        for (int i = 0; i < sweep; i++)
        {
            int other = i == 0 ? int.MinValue : i == 1 ? int.MaxValue : unchecked((int)GroveRandom.Mix((uint)i));
            Survey(new ValleyHighlands(other, i % 3 == 0 ? .5f : i % 3 == 1 ? 1.3f : 1));
        }
        if (output != null) Directory.CreateDirectory(output);
        using var scene = output == null ? null : new BinaryWriter(File.Create(Path.Combine(output, "scene.bin")));
        if (scene != null) Fixtures(map, output, scene);
        int[] counts = new int[4];
        void Batch(ValleyMesh mesh, int kind)
        {
            VerifyMesh(mesh);
            counts[kind] += mesh.Indices.Count / 3;
            if (scene == null || mesh.Indices.Count == 0) return;
            scene.Write(kind);
            WriteList(scene, mesh.Vertices);
            WriteList(scene, mesh.Indices);
        }

        var terrain = new ValleyMesh();
        Check(TileCount > 0, "Missing terrain tiles");
        for (int i = 0; i < TileCount; i++)
        {
            map.Terrain(i, terrain);
            Batch(terrain, 3);
            for (int j = 0; j < terrain.Indices.Count; j += 69)
            {
                Vector3 Point(int k) => terrain.Vertices[terrain.Indices[j + k]].Position;
                var p = .22f * Point(0) + .31f * Point(1) + .47f * Point(2);
                Check(Math.Abs(map.Elevation(p.X, p.Z) - p.Y) < .01f, "Terrain query misses its mesh");
            }
        }
        map.Stone(terrain);
        Batch(terrain, 3);
        Console.WriteLine($"Stone mesh {terrain.Vertices.Count:N0} vertices, {terrain.Indices.Count:N0} indices");
        foreach (var v in terrain.Vertices)
        {
            var p = v.Position;
            if (p.X < Landing || p.X > Ridge || Math.Abs(p.Z - map.TrailZ(p.X)) > .61f) continue;
            Check(p.Y < map.Elevation(p.X, p.Z) + .23f, $"Stone in trail at {p.X}, {p.Z}");
        }
        var grove = new ValleyGrove();
        foreach (var stand in map.Stands.Values)
        {
            map.Grove(grove, stand);
            Batch(grove.Timber, 0);
            Batch(grove.Leaves, 1);
        }
        map.Lake(terrain);
        Batch(terrain, 2);
        foreach (var v in terrain.Vertices)
            Check(v.Position.Y == 0 && v.Data.Z == -map.Elevation(v.Position.X, v.Position.Z), "Lake bed seam");
        Console.WriteLine($"Highlands • timber {counts[0]:N0}, crowns {counts[1]:N0}, lake {counts[2]:N0}, " +
            $"ground and rock {counts[3]:N0} triangles across {TileCount} terrain tiles. {map.StoneCount:N0} stones.");
    }
}
