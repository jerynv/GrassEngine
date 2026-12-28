using System;
using System.Collections.Generic;
using System.IO;
using System.Numerics;
using System.Runtime.InteropServices;
using GrassEngine;

static class CloudChecks
{
    static void Check(bool ok, string label)
    {
        if (!ok) throw new InvalidOperationException(label);
    }

    // FNV-1a on the eight raw grids from Cloud Lab's buildForm(id, 18).
    static readonly uint[] Reference = {
        0x09ea7cf8, 0x3baa76f6, 0xe4810412, 0x711a1e49,
        0xa6bc3ca9, 0x291da479, 0xe69d65fe, 0x5fa9ada7
    };

    public static void WriteForms(int seed)
    {
        using var stdout = new BinaryWriter(Console.OpenStandardOutput());
        for (int i = 0; i < 8; i++)
        {
            var form = new ValleyCloudForm((CloudFamily)(i + 1), seed);
            foreach (float value in new[] { form.Span.X, form.Span.Y, form.Span.Z, form.Span.W, form.Extinction,
                form.Offset.X, form.Offset.Y, form.Offset.Z })
                stdout.Write(value);
            stdout.Write(form.Data);
        }
    }

    static readonly CloudLight Day = new CloudLight(ValleyCloudSky.Daylight, ValleyCloudSky.Spectrum);

    static void Clock()
    {
        var clock = new ValleyCloudClock();
        const int slices = ValleyCloudSky.Slices;
        clock.Tick(2, false, 1, 0, true, true, Day);
        Check(clock.Target == 0 && clock.Count == slices && clock.Time == 2, "No initial sky");
        var next = new int[3];
        var time = new[] { 2f, float.NaN, float.NaN };
        for (int i = 0; i < 480; i++)
        {
            float previous = clock.Time;
            int a = clock.A, b = clock.B;
            float dt = i % 11 == 0 ? 0 : i % 67 == 0 ? .45f : 1f / (34 + i % 117);
            clock.Tick(2, false, 1, dt, false, false, Day);
            if (dt == 0) Check(clock.Count == 0 && previous == clock.Time, "Paused cloud moved");
            if (clock.Count > 0)
            {
                int target = clock.Target;
                Check(target != a && target != b && clock.First == next[target], "Cloud frame overwritten or skipped");
                next[target] += clock.Count;
                if (next[target] == slices)
                {
                    time[target] = clock.BakeTime;
                    next[target] = 0;
                }
            }
            Check(next[clock.A] == 0 && next[clock.B] == 0 && clock.Blend >= 0 && clock.Blend < 1,
                "Displaying an incomplete sky");
            float presentation = time[clock.A] + (time[clock.B] - time[clock.A]) * clock.Blend;
            Check(previous <= clock.Time && Math.Abs(presentation - clock.Time) < 1e-5f, "Cloud clock discontinuity");
        }
        Check(clock.Time > 6, "Animation stalled");
        clock.Tick(17, false, 1, 0, true, true, Day);
        for (int i = 0; i < 1024; i++)
        {
            clock.Tick(17, false, 1, 1f / 60, false, false, Day);
            Check(clock.Count == 1 && clock.First == i % slices, "Unexpected work at 60 Hz");
        }
        clock.Tick(17, false, 1, 0, true, true, Day);
        Check(clock.A == 0 && clock.B == 0 && clock.Time == 17 && clock.Count == slices, "Failed to seek");
    }

    static void Playback()
    {
        var clock = new ValleyCloudClock();
        const float dt = 1f / 60;
        clock.Tick(2, false, 1, dt, true, true, Day);
        for (int i = 0; i < 50; i++) clock.Tick(2, false, 1, dt, false, false, Day);
        float held = clock.Time, blend = clock.Blend;
        Check(held > 2 && blend > 0, "Expected a moving cloud");
        for (int i = 0; i < 100; i++)
        {
            clock.Tick(2, false, 0, dt, false, false, Day);
            Check(clock.Count == 0 && held == clock.Time && blend == clock.Blend, "Wind zero changed the view");
        }
        clock.Tick(2, false, 0, dt, false, true, Day);
        Check(clock.Time == held && clock.BakeTime == held, "Relighting advanced paused weather");
        clock.Tick(2, true, 2, dt, false, false, Day);
        Check(clock.Time == 2 && clock.BakeTime == 2, "Freeze did not seek to the authored instant");
        clock.Tick(46, true, 2, dt, false, false, Day);
        Check(clock.Time == 46 && clock.BakeTime == 46, "Frozen seek ignored");
        for (int i = 0; i < 60; i++)
        {
            clock.Tick(46, true, 2, dt, false, i == 30, Day);
            Check(clock.Time == 46 && clock.Count == (i == 30 ? 32 : 0), "Frozen clock moved");
        }
    }

    static void MovingSun()
    {
        const int n = ValleyCloudSky.Slices;
        const float dt = 1f / 60;
        var moving = new ValleyCloudClock();
        var fixedLight = new ValleyCloudClock();
        moving.Tick(2, false, 1, 0, true, true, Day);
        fixedLight.Tick(2, false, 1, 0, true, true, Day);
        CloudLight Rotate(int frame) => new CloudLight(Vector3.Normalize(
            new Vector3(MathF.Cos(frame * .025f), .5f, MathF.Sin(frame * .025f))), Day.Spectrum);
        int relights = 0;
        CloudLight latched = Day;
        for (int i = 0; i < 10 * n + 11; i++)
        {
            var key = Rotate(i);
            int a = moving.A, b = moving.B;
            moving.Tick(2, false, 1, dt, false, false, key);
            fixedLight.Tick(2, false, 1, dt, false, false, Day);
            if (moving.BakeVisibility) relights++;
            if (i % n == 0) latched = key;
            Check(!fixedLight.LightChanged && moving.LightChanged == (i % n == 0) &&
                moving.Lighting.Direction == latched.Direction, "Sun changed partway through a projection");
            Check(moving.Count == 1 && moving.First == i % n && moving.Preserve < 0 &&
                a != moving.Target && b != moving.Target, "Moving sun overwrote a visible map");
            Check(moving.Time == fixedLight.Time && moving.Blend == fixedLight.Blend &&
                moving.A == fixedLight.A && moving.B == fixedLight.B, "Moving sun changed the wind clock");
        }
        Check(relights == 11, "Expected one visibility bake per started projection");

        // Stop in the middle of a moving pair. Retain that blend once, then
        // relight at the same simulation time without any more full copies.
        float held = moving.Time;
        int front = moving.A, back = moving.B;
        Check(front != back && moving.Blend > 0, "Expected two visible maps");
        for (int i = 0; i < 4 * n; i++)
        {
            moving.Tick(2, false, 0, dt, false, false, Rotate(500 + i));
            Check(moving.Count == 1 && moving.Time == held && moving.BakeTime == held,
                "Relighting moved a paused cloud");
            Check(i == 0 ? moving.Preserve >= 0 && moving.Preserve != front && moving.Preserve != back :
                moving.Preserve == -1, "Paused pair copied more than once");
        }

        // Light-only motion still blends with fixed cloud time. When it
        // stops, finish the pending transition and stop dispatching.
        moving.Tick(37, true, 2, dt, false, false, Day);
        int colorChanges = 0;
        var last = Day;
        for (int i = 0; i < 3 * n; i++)
        {
            last = new CloudLight(Day.Direction, Day.Spectrum * (.45f + .002f * i));
            moving.Tick(37, true, 2, dt, false, false, last);
            if (moving.LightChanged) colorChanges++;
            Check(!moving.BakeVisibility && moving.Time == 37 && moving.Count == 1,
                "Changing only colour rebaked visibility or moved the cloud");
        }
        Check(colorChanges == 3, "Expected three colour snapshots");
        for (int i = 0; i < 3 * n; i++) moving.Tick(37, true, 2, dt, false, false, last);
        Check(moving.Count == 0 && moving.A == moving.B && moving.Time == 37 && !moving.LightChanged,
            "A fixed sun kept triggering GPU work");
        moving.Tick(37, false, 1, dt, false, false, last);
        Check(moving.Count == 1 && moving.Time == 37, "Resuming wind jumped in time");
        Console.WriteLine("Rotating sun: 11 visibility bakes for 331 frames, paused and frozen relights passed.");

        // Changes in frame rate, wind and light must never expose an unfinished tile.
        var filled = new[] { n, n, n };
        var rates = new[] { 0f, .12f, 1.8f, 1, .5f, 0f, 2f };
        float stamp = 0;
        moving.Tick(0, false, 1, 0, true, true, Day);
        for (int i = 0; i < 4096; i++)
        {
            float speed = rates[i / 77 % rates.Length];
            float previous = moving.Time;
            int a = moving.A, b = moving.B;
            moving.Tick(0, false, speed, i % 43 == 0 ? .3f : 1f / (29 + i % 131), false, false, Rotate(i));
            if (moving.Preserve >= 0) filled[moving.Preserve] = n;
            if (moving.Count != 0)
            {
                Check(moving.Count < n && (moving.Preserve >= 0 || (moving.Target != a && moving.Target != b)),
                    "Relighting forced a full march or wrote into the displayed pair");
                if (moving.First == 0)
                {
                    filled[moving.Target] = 0;
                    stamp = moving.BakeTime;
                    latched = moving.Lighting;
                }
                Check(filled[moving.Target] == moving.First && moving.BakeTime == stamp &&
                    moving.Lighting.Direction == latched.Direction, "Projection did not retain its snapshot");
                filled[moving.Target] += moving.Count;
            }
            Check(filled[moving.A] == n && filled[moving.B] == n &&
                (speed == 0 ? previous == moving.Time : previous <= moving.Time), "Paused pose or completed pair lost");
        }
    }

    static void Placement(ValleyCloudForm form, ValleyLandscape map, ValleyCloudSky original, Vector3 eye)
    {
        // Use the same coordinate change as the skybox and water shaders.
        static Vector3 Local(ValleyCloudSky sky, Vector3 p)
        {
            Vector3 v = (p - new Vector3(sky.Center.X, sky.Center.Y, sky.Center.Z)) * .001f;
            return new Vector3(v.X * sky.Basis.X + v.Z * sky.Basis.Y,
                v.Y, v.X * sky.Basis.Z + v.Z * sky.Basis.W);
        }
        var river = new Vector3(map.MainX(-12), map.Water(-12), -12);
        Vector3 spectrum = ValleyCloudSky.Spectrum * ValleyCloudSky.Transmission(form.Family);
        Check(original.SunAt(Day.Direction) == original.Sun && original.ColorAt(spectrum) == original.Color,
            "Live lighting differs from the fixed reference");
        foreach (var shift in new[] { new Vector3(4096, 512, -8192), new Vector3(-65536, -23, 65536) })
        {
            var moved = new ValleyCloudSky(form, map, ValleySeason.Winter, shift,
                ValleyCloudSky.Daylight, spectrum, 1, 1.38f);
            Check(Vector3.Distance(Local(original, eye), Local(moved, eye + shift)) < .00001f &&
                Vector3.Distance(Local(original, river), Local(moved, river + shift)) < .00001f,
                "Changing the valley origin moved the sky relative to the camera or water");
            Check(original.AirAt(ValleySeason.Winter) == moved.Air && moved.Air != original.Air &&
                original.Offset == moved.Offset && original.Sun == moved.Sun && original.Map == moved.Map,
                "Same-family season update changed the volume or failed to update the atmosphere");
        }
    }

    // Examples from the guide. Only the landscape seed and season change.
    static void SeasonalSkies()
    {
        var examples = new[] {
            (1337, CloudFamily.Cumulus, CloudFamily.Cirrus),
            (1336, CloudFamily.Lenticular, CloudFamily.SeaOfClouds),
            (1345, CloudFamily.Cirrus, CloudFamily.Stratocumulus),
            (12, CloudFamily.Stratocumulus, CloudFamily.Stratocumulus),
            (133, CloudFamily.SeaOfClouds, CloudFamily.SeaOfClouds),
            (7, CloudFamily.Cumulonimbus, CloudFamily.SeaOfClouds),
            (4, CloudFamily.Mammatus, CloudFamily.SeaOfClouds),
            (0, CloudFamily.Supercell, CloudFamily.SeaOfClouds)
        };
        foreach (var (seed, summer, winter) in examples)
        {
            var climate = ValleyLandscape.ClimateFor(seed);
            int shape = ValleyCloudForm.WeatherSeed(seed, true, 0);
            CloudFamily Family(ValleySeason season) =>
                ValleyCloudForm.Resolve(CloudFamily.Automatic, shape, seed, climate, season);
            Check(Family(ValleySeason.Summer) == summer && Family(ValleySeason.Winter) == winter,
                $"Automatic weather changed for valley {seed}");
        }
    }

    public static void Run(ValleyLandscape map, string output)
    {
        Clock();
        Playback();
        MovingSun();
        SeasonalSkies();
        Check(ValleyCloudForm.WeatherSeed(1337, true, -2) == 18 &&
            ValleyCloudForm.WeatherSeed(int.MinValue, true, 0) == unchecked(int.MinValue - 1319) &&
            ValleyCloudForm.WeatherSeed(-1, false, int.MinValue) == int.MinValue, "Weather seed changed");
        var requestedSeed = Environment.GetEnvironmentVariable("CLOUD_SEED");
        int seed = requestedSeed != null ? int.Parse(requestedSeed) : ValleyCloudForm.WeatherSeed(map.Seed, true, 0);
        var families = new HashSet<CloudFamily>();
        foreach (ValleyClimate climate in Enum.GetValues(typeof(ValleyClimate)))
        foreach (ValleySeason season in Enum.GetValues(typeof(ValleySeason)))
        for (int i = 0; i < 256; i++)
        {
            var family = ValleyCloudForm.Resolve(CloudFamily.Automatic, i, 1337, climate, season);
            Check(family > CloudFamily.Automatic && family < CloudFamily.Classic, "No automatic sky");
            families.Add(family);
            Check(family == ValleyCloudForm.Resolve(family, -1, -1, climate, season), "Preset changed on another seed");
        }
        Check(families.Count == 8, "An automatic weather family is unreachable");
        Check(Marshal.SizeOf<ValleyCloudSky>() == 9 * 16, "Cloud constants must fit nine float4s");

        map.Camera(ValleyView.Cloudscape, out var eye, out var target);
        using var camera = new BinaryWriter(output == null ? Stream.Null :
            File.Create(Path.Combine(output, "cloud-view.bin")));
        foreach (var p in new[] { eye, target }) { camera.Write(p.X); camera.Write(p.Y); camera.Write(p.Z); }
        camera.Write(ValleyCloudSky.Fov);
        camera.Write(ValleyCloudSky.FieldWidth);
        camera.Write(ValleyCloudSky.FieldHeight);
        camera.Write(ValleyCloudSky.LightWidth);
        camera.Write(ValleyCloudSky.LightHeight);
        byte[] reuse = null;
        for (int i = 0; i < 8; i++)
        {
            var family = (CloudFamily)(i + 1);
            var form = new ValleyCloudForm(family, 18, reuse);
            reuse = form.Data;
            uint h = 2166136261;
            foreach (byte b in form.Data) h = unchecked((h ^ b) * 16777619);
            Check(h == Reference[i], "Cloud Lab scaffold differs for " + family);
            if (seed != 18) form = new ValleyCloudForm(family, seed, reuse);
            var sky = new ValleyCloudSky(form, map, ValleySeason.Summer, Vector3.Zero, ValleyCloudSky.Daylight,
                ValleyCloudSky.Spectrum * ValleyCloudSky.Transmission(family), 1, 1.38f);
            Check(sky.Offset.W == i && sky.Sun.W == form.Extinction &&
                Math.Abs(new Vector3(sky.Sun.X, sky.Sun.Y, sky.Sun.Z).Length() - 1) < 1e-5f,
                "Invalid local cloud sun or recipe index");
            Placement(form, map, sky, eye);
            Check(sky.MapWidth % 8 == 0 && sky.MapHeight % (8 * ValleyCloudSky.Slices) == 0, "Invalid tile geometry");
            if (output == null) continue;
            using var file = File.Create(Path.Combine(output, $"cloud{i}.bin"));
            file.Write(MemoryMarshal.AsBytes(new[] { sky }.AsSpan()));
            file.Write(MemoryMarshal.AsBytes(new[] { sky.MapWidth, sky.MapHeight }.AsSpan()));
            file.Write(MemoryMarshal.AsBytes(new[] { ValleyCloudSky.Transmission(family) }.AsSpan()));
            file.Write(form.Data);
        }
        Console.WriteLine($"Matched all eight Cloud Lab grids and replayed the cloud clock. Weather seed {seed}.");
    }
}
