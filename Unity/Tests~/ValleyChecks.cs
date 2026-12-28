using System;
using System.Collections.Generic;
using System.IO;
using System.Numerics;
using System.Runtime.InteropServices;
using GrassEngine;
using static GrassEngine.ValleyLandscape;

static class ValleyChecks
{
    static void Check(bool ok, string label)
    {
        if (!ok) throw new InvalidOperationException(label);
    }

    static void Hydrology(ValleyLandscape map)
    {
        Check(map.Census.Count == map.TreeCount + map.ShrubCount + map.FlowerCount + map.ReedCount + map.FernCount,
            "Incorrect census length");
        int logs = 0, snags = 0;
        foreach (var plant in map.Census)
        {
            Check(plant.Kind != Species.Rock && plant.Root.Y > map.SurfaceWater(plant.Root.Z), $"Submerged {plant.Kind} on seed {map.Seed} at {plant.Root}");
            if (plant.Stage == Growth.Snag) snags++;
            if (plant.Stage == Growth.Fallen) logs++;
        }
        Check(logs == map.LogCount && snags == map.SnagCount, "Deadwood counts");
        var ground = map.Ground(0, 0, 0);
        for (int i = 0; i < 61; i++)
        {
            float x = i * 2.73f - 90, z = 75.4f - i * 2.47f;
            Check(ground.Sample(x, z, out float h, out _, out _) && Math.Abs(h - map.Elevation(x, z)) < 0.0001f,
                "Tuft height disagrees with ground mesh");
        }
        float last = float.MinValue;
        int wet = 0, shoreline = 0, steep = 0;
        for (int j = 0; j <= Cells; j++)
        {
            float z = Position(j), y = map.Water(z);
            Check(map.Elevation(map.MainX(z), z) < y - 0.4f && y > last, "Main channel elevation or flow");
            last = y;
            Check(map.Current(map.MainX(z), z, out var current, out float d) && current.Y < 0 && d > 0, "Missing drift");
            if (map.Reach == ValleyReach.RiverIsland && Math.Abs(z - map.FocusZ) <= map.Span)
                Check(map.Current(map.IslandX(z), z, out var split, out _) && split.Y < 0, "Dry island branch");
            for (int i = 0; i <= Cells; i++)
            {
                var s = map.Sites[j, i];
                Check(Math.Abs(s.Normal.Length() - 1) < 1e-4f, "Invalid terrain normal");
                Check(s.Current.Y < 0 && s.Current.Length() >= 0.199f && s.Current.Length() < 2.18f, "Flow not downhill");
                Check(s.Grass >= 0 && s.Grass <= 1 && s.Wetness >= 0 && s.Wetness <= 1, "Habitat");
                Check((map.Heights[j, i] < y) == (s.Bank < 0), "Unintended dry riverbed or flooded field");
                if (s.Bank < 0)
                {
                    wet++;
                    Check(s.Grass == 0, "Underwater grass mask");
                }
                if (s.Bank > 1.5f && s.Bank < 5 && s.Grass > 0.35f) shoreline++;
                if (s.Normal.Y < 0.7f) steep++;
            }
        }
        if (map.Reach == ValleyReach.RiverIsland)
            Check(map.Elevation(ValleyMath.Lerp(map.MainX(map.FocusZ), map.IslandX(map.FocusZ), .66f), map.FocusZ)
                > map.Water(map.FocusZ), "No dry island");
        Check(wet > 9000 && wet < 36000 && shoreline > 2800, "Terrain balance");
        if (map.Climate == ValleyClimate.LowlandFen || map.Climate == ValleyClimate.ChalkDowns)
            Check(steep < 500, $"Unexpected cliff in low relief terrain {map.Seed}");
        else if (map.Climate == ValleyClimate.RedGorge)
            Check(steep > 21000, "Missing gorge walls");
        else Check(steep > 500, "Missing slopes");
        var open = new Queue<(int x, int z)>();
        var seen = new bool[Samples, Samples];
        void Visit(int x, int z)
        {
            if (x < 0 || x >= Samples || z < 0 || z >= Samples ||
                seen[z, x] || map.Sites[z, x].Bank >= 0) return;
            seen[z, x] = true;
            open.Enqueue((x, z));
        }
        Visit(Nearest(map.MainX(-ValleyLandscape.Half)), 0);
        int reached = 0;
        while (open.TryDequeue(out var cell))
        {
            reached++;
            Visit(cell.x + 1, cell.z); Visit(cell.x - 1, cell.z);
            Visit(cell.x, cell.z + 1); Visit(cell.x, cell.z - 1);
        }
        Check(reached == wet, $"Seed {map.Seed} has {wet - reached} detached wet cells");
        Check(Math.Abs(map.ForkAt(0) - map.ForkZ) < 0.001f && map.MainX(map.ForkZ) == map.ForkX,
            "Disconnected tributary");
        last = float.MinValue;
        for (float t = 0; t < ValleyLandscape.Half - map.ForkSide * map.ForkX; t += 0.1f)
        {
            float x = map.ForkX + map.ForkSide * t, z = map.ForkAt(t), y = map.Water(z);
            Check(z < ValleyLandscape.Half && map.Elevation(x, z) < y - 0.25f && y > last, $"Seed {map.Seed}, fork {t}, depth {y - map.Elevation(x, z)}, grade increment {y-last}");
            last = y;
        }
    }

    internal static void VerifyMesh(ValleyMesh mesh)
    {
        Check(mesh.Indices.Count % 3 == 0, "Triangle packing");
        foreach (var v in mesh.Vertices)
        {
            Check(float.IsFinite(v.Position.LengthSquared()) && float.IsFinite(v.Data.LengthSquared()) &&
                Math.Abs(v.Normal.Length() - 1) < 1e-4f, "Non-finite vertex or unnormalized normal");
        }
        foreach (int i in mesh.Indices) Check(i >= 0 && i < mesh.Vertices.Count, "Out-of-range index");
        for (int k = 0; k < mesh.Indices.Count; k += 3)
        {
            var a = mesh.Vertices[mesh.Indices[k]].Position;
            var b = mesh.Vertices[mesh.Indices[k + 1]].Position;
            var c = mesh.Vertices[mesh.Indices[k + 2]].Position;
            Check(Vector3.Cross(a - b, a - c).LengthSquared() > 0, "Degenerate triangle");
        }
    }

    internal static void WriteList<T>(BinaryWriter file, List<T> list) where T : struct
    {
        file.Write(list.Count);
        file.Write(MemoryMarshal.AsBytes(CollectionsMarshal.AsSpan(list)));
    }

    internal static void WriteVector(BinaryWriter file, Vector3 vector)
    {
        file.Write(vector.X); file.Write(vector.Y); file.Write(vector.Z);
    }

    static void Geometry(ValleyLandscape map, string output)
    {
        if (output != null) Directory.CreateDirectory(output);
        using var file = output == null ? null : new BinaryWriter(File.Create(Path.Combine(output, "scene.bin")));
        if (file != null)
        {
            foreach (var view in new[] { ValleyView.RiverBank, ValleyView.Watershed, ValleyView.MeadowEdge, ValleyView.UpperRiver })
            {
                map.Camera(view, out var eye, out var target);
                WriteVector(file, eye);
                WriteVector(file, target);
            }
            file.Write((int)map.Climate);
            using var mountainViews = new BinaryWriter(File.Create(Path.Combine(output, "views.bin")));
            foreach (var view in new[] { ValleyView.Overlook, ValleyView.NorthFace, ValleyView.HighPass })
            {
                map.Camera(view, out var eye, out var target);
                WriteVector(mountainViews, eye);
                WriteVector(mountainViews, target);
            }
        }
        void Batch(ValleyMesh mesh, int kind)
        {
            VerifyMesh(mesh);
            if (file == null) return;
            file.Write(kind);
            WriteList(file, mesh.Vertices);
            WriteList(file, mesh.Indices);
        }

        var terrain = new ValleyMesh();
        var grove = new ValleyGrove();
        int near = 0, far = 0;
        for (int tile = 0; tile < map.Tileset.Length; tile++)
        {
            ValleyGeometry.Soil(map, tile, terrain);
            foreach (var v in terrain.Vertices)
            {
                var site = map.Sites[Nearest(v.Position.Z), Nearest(v.Position.X)];
                Check(v.Data.Z == -site.Grass && v.Data.Z >= -1 && v.Data.Z <= 0,
                    "Ground cover diverged from the planted mask or would trigger sway");
                Check(site.Bank > 0 || v.Data.Z == 0, "Ground cover in a channel");
            }
            Batch(terrain, 0);
            grove.Build(map, tile);
            Batch(grove.Timber, 0); Batch(grove.Leaves, 1);
            VerifyMesh(grove.FarTimber); VerifyMesh(grove.FarLeaves);
            near += (grove.Timber.Indices.Count + grove.Leaves.Indices.Count) / 3;
            far += (grove.FarTimber.Indices.Count + grove.FarLeaves.Indices.Count) / 3;
        }
        ValleyGeometry.Channel(map, terrain);
        int water = terrain.Indices.Count / 3;
        Batch(terrain, 2);
        ValleyGeometry.Ridge(map, terrain, 1, grove.FarLeaves);
        Batch(terrain, 3);
        Batch(grove.FarLeaves, 4);
        ValleyGeometry.VerifyRange(map, terrain, grove.FarLeaves, true);
        if (output != null)
        {
            var dense = ValleyGeometry.DenseReference(map, terrain);
            VerifyMesh(dense);
            using var reference = new BinaryWriter(File.Create(Path.Combine(output, "dense.bin")));
            WriteList(reference, dense.Vertices);
            WriteList(reference, dense.Indices);
        }
        Console.WriteLine($"Ranges {terrain.Vertices.Count:N0} vertices, {terrain.Indices.Count/3:N0} triangles, {grove.FarLeaves.Vertices.Count/4:N0} stands.");
        Check(near < 1800000 && far < 0.5 * near && water < 75000, "Unbounded geometry");
        Console.WriteLine($"Valley {map.Seed} • {near:N0}/{far:N0} near/far plant + rock triangles, {water:N0} water triangles");
    }

    static void Plants(ValleyLandscape map)
    {
        Check(map.TreeCount > 140 && map.TreeCount <= MaxTrees && map.ShrubCount > 180 &&
            map.ShrubCount <= MaxShrubs && map.RockCount > 320 && map.RockCount <= MaxRocks, "Cover budget");
        var species = new int[(int)Species.Fern + 1];
        var stages = new int[5];
        foreach (var tile in map.Tileset)
        {
            int trees = 0, shrubs = 0, rocks = 0, patches = 0;
            foreach (var p in tile)
            {
                species[(int)p.Kind]++;
                if (p.Kind == Species.Rock) { rocks++; continue; }
                Check(p.Root.Y > map.Water(p.Root.Z) && p.Root.Y == map.Elevation(p.Root.X, p.Root.Z),
                    "Root submerged or off terrain");
                if (p.Kind >= Species.Wildflowers) { patches++; continue; }
                if (p.Kind >= Species.Hazel) { shrubs++; continue; }
                stages[(int)p.Stage]++;
                trees++;
                if (p.Kind == Species.Willow)
                    Check(map.Sites[Nearest(p.Root.Z), Nearest(p.Root.X)].Wetness > 0.68f, "Willow on dry site");
            }
            Check(trees <= MaxTreesPerTile && shrubs <= MaxShrubsPerTile && rocks <= MaxRocksPerTile && patches <= MaxPatchesPerTile,
                "Per-tile vegetation budget");
        }
        foreach (int count in species) Check(count > 0, "Missing family");
        foreach (int count in stages) Check(count > 0, "Missing age or snag");
        Check(map.FlowerCount > 0 && map.FlowerCount <= MaxFlowers && map.ReedCount > 0 &&
            map.ReedCount <= MaxReeds && map.FernCount > 0 && map.FernCount <= MaxFerns, "Understory budgets");
        Console.WriteLine($"Seed {map.Seed} • {map.Climate} • families {string.Join("/", species)}, " +
            $"young/mature/veteran/snag/fallen {string.Join("/", stages)}");
    }

    static void Families()
    {
        var a = new ValleyGrove();
        var b = new ValleyGrove();
        for (int kind = 0; kind <= (int)Species.Larch; kind++)
        for (int stage = 0; stage < 5; stage++)
        {
            var tree = new Plant(Vector3.Zero, 11, 145, (Species)kind, (Growth)stage);
            a.Clear(); a.Grow(tree);
            b.Clear(); b.Grow(tree);
            VerifyMesh(a.Timber); VerifyMesh(a.Leaves);
            Check(a.Timber.Vertices.Count > 100 && a.FarTimber.Vertices.Count > 0, "Missing scaffolds");
            Check((a.Leaves.Vertices.Count == 0) == (tree.Stage >= Growth.Snag) &&
                (a.FarLeaves.Vertices.Count == 0) == (tree.Stage >= Growth.Snag), "Snag retained foliage");
            Check(CollectionsMarshal.AsSpan(a.Timber.Vertices).SequenceEqual(CollectionsMarshal.AsSpan(b.Timber.Vertices)) &&
                CollectionsMarshal.AsSpan(a.Leaves.Vertices).SequenceEqual(CollectionsMarshal.AsSpan(b.Leaves.Vertices)),
                "Non-repeatable branch geometry");
        }
    }

    public static void Run(string output, int fixtureSeed)
    {
        Check(Marshal.SizeOf<ValleyVertex>() == 40, "Valley vertex stride");
        Families();
        var atlas = new ValleyAtlas(fixtureSeed);
        var identical = new ValleyAtlas(fixtureSeed);
        Check(atlas.Pixels.AsSpan().SequenceEqual(identical.Pixels) &&
            atlas.Noise.AsSpan().SequenceEqual(identical.Noise), "Seeded atlas repeatability");
        const int tile = ValleyAtlas.Height / 4;
        for (int sprite = 0; sprite < 32; sprite++)
        {
            int covered = 0, remaining = 0;
            for (int y = 0; y < tile; y++)
            for (int x = 0; x < tile; x++)
            {
                int k = x + (sprite % 8) * tile + (y + sprite / 8 * tile) * ValleyAtlas.Width;
                uint pixel = atlas.Pixels[k];
                if (pixel == 0) continue;
                Check(x > 0 && y > 0 && x < tile - 1 && y < tile - 1, "Cutout grazes atlas edge");
                covered++;
                if (((pixel >> 16) & 255) > 65) remaining++;
            }
            Check(covered > 7000 && covered < 51000 && remaining < covered * 0.93f,
                $"Atlas sprite {sprite}, coverage {covered}, remaining {remaining}");
        }
        var baseline = new ValleyLandscape(fixtureSeed);
        var copy = new ValleyLandscape(fixtureSeed);
        var reflection = ValleyGeometry.ReflectionMap(baseline);
        Check(reflection.AsSpan().SequenceEqual(ValleyGeometry.ReflectionMap(copy)), "Reflection repeatability");
        int evergreen = 0, deciduous = 0;
        foreach (uint cell in reflection)
        {
            if (cell >> 24 == 255) evergreen++;
            if (cell >> 24 == 128) deciduous++;
            Check(((cell >> 8) & 255) <= ((cell >> 16) & 255), "Inverted crown heights");
        }
        Check(evergreen > 1000 && deciduous > 1000, "Reflection canopy missing");
        for (int i = 0; i < baseline.Tileset.Length; i++)
            Check(CollectionsMarshal.AsSpan(baseline.Tileset[i]).SequenceEqual(CollectionsMarshal.AsSpan(copy.Tileset[i])),
                "Site repeatability");
        for (int j = 0; j <= Cells; j++)
        for (int i = 0; i <= Cells; i++)
            Check(baseline.Heights[j, i] == copy.Heights[j, i] && baseline.Sites[j, i].Equals(copy.Sites[j, i]),
                "Height or habitat repeatability");
        var climates = new HashSet<ValleyClimate>();
        foreach (int seed in new[] { 1337, 0, -1, 76081, 6, 9, 10, 13, int.MinValue, int.MaxValue })
        {
            var map = seed == fixtureSeed ? baseline : new ValleyLandscape(seed);
            if (seed != fixtureSeed) Check(baseline.MainX(0) != map.MainX(0), "Seed ignored");
            Hydrology(map);
            Plants(map);
            climates.Add(map.Climate);
            foreach (var view in new[] { ValleyView.RiverBank, ValleyView.MeadowEdge, ValleyView.Watershed, ValleyView.UpperRiver,
                ValleyView.Overlook, ValleyView.NorthFace, ValleyView.HighPass, ValleyView.Cloudscape })
            {
                map.Camera(view, out var eye, out var target);
                Check(eye.Y > map.Elevation(eye.X, eye.Z) && eye.Y > map.Water(eye.Z) &&
                    Vector3.Distance(eye, target) > 1, "Camera below terrain or water");
            }
            if ((seed == 1337 || seed == -1) && seed != fixtureSeed) Geometry(map, null);
        }
        Hydrology(new ValleyLandscape(-1358702373)); // reed at a sharply curving rapid
        Check(climates.Count == Enum.GetValues(typeof(ValleyClimate)).Length, "Seed ensemble missed a climate");
        int visit = int.MaxValue;
        for (int i = 0; i < climates.Count; ++i)
        {
            int next = NextHabitat(visit);
            Check((int)ClimateFor(next) == ((int)ClimateFor(visit) + 1) % climates.Count, "Habitat navigation");
            visit = next;
        }
        if (int.TryParse(Environment.GetEnvironmentVariable("VALLEY_SWEEP"), out int rounds) && rounds > 0)
        {
            var reaches = new int[4];
            var envelope = new List<float>();
            var ridge = new ValleyMesh();
            var woods = new ValleyMesh();
            for (uint i = 0; i < rounds; i++)
            {
                int seed = unchecked((int)GroveRandom.Mix(i + 75123));
                var map = new ValleyLandscape(seed);
                try
                {
                    Hydrology(map);
                    ValleyGeometry.Ridge(map, ridge, 1, woods);
                    ValleyGeometry.VerifyRange(map, ridge, woods, false);
                    if (i < 48) ValleyGeometry.DenseReference(map, ridge, envelope);
                }
                catch (InvalidOperationException ex) { throw new InvalidOperationException($"Seed {seed} {map.Reach}", ex); }
                reaches[(int)map.Reach]++;
            }
            envelope.Sort();
            Console.WriteLine($"Skyline across {Math.Min(rounds, 48)} additional seeds, {envelope.Count} rays. " +
                $"p95 {envelope[envelope.Count * 95 / 100]:F3} px, p99 {envelope[envelope.Count * 99 / 100]:F3} px, " +
                $"max {envelope[^1]:F3} px, {envelope.FindAll(error => error > 1).Count} over one pixel.");
            Console.WriteLine($"Passed hydrology and census for {rounds} additional seeds • {string.Join("/", reaches)}");
        }
        Geometry(baseline, output);
        CloudChecks.Run(baseline, output);
        var layout = new MeadowLayout(0, 0, 0, 0, Width, Width, GrassRate, GrassHeight,
            fixtureSeed, GrassSlope, baseline.Ground(0, 0, 0), baseline.Mask);
        Check(layout.LivingTufts > 72000 && layout.Patches.Length == 8100, "Valley grass coverage");
        foreach (var t in layout.Roots)
            if (t.Height > 0) Check(t.Y > baseline.Water(t.Z), "Submerged tuft");
        if (output != null)
        {
            File.WriteAllBytes(Path.Combine(output, "atlas.bin"), MemoryMarshal.AsBytes(atlas.Pixels.AsSpan()).ToArray());
            File.WriteAllBytes(Path.Combine(output, "noise.bin"), atlas.Noise);
            File.WriteAllBytes(Path.Combine(output, "woods.bin"), MemoryMarshal.AsBytes(ValleyWoods.Canopy.AsSpan()).ToArray());
            File.WriteAllBytes(Path.Combine(output, "strata.bin"), MemoryMarshal.AsBytes(ValleyStrata.Tile.AsSpan()).ToArray());
            File.WriteAllBytes(Path.Combine(output, "reflection.bin"), MemoryMarshal.AsBytes(reflection.AsSpan()).ToArray());
            File.WriteAllBytes(Path.Combine(output, "roots.bin"), MemoryMarshal.AsBytes(layout.Roots.AsSpan()).ToArray());
            File.WriteAllBytes(Path.Combine(output, "patches.bin"), MemoryMarshal.AsBytes(layout.Patches.AsSpan()).ToArray());
        }
        Console.WriteLine($"Passed valley hydrology, plant families, mesh and mask checks • {layout.LivingTufts:N0} grass tufts");
    }
}
