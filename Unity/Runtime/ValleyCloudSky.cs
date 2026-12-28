using System;
using System.Numerics;
using System.Runtime.InteropServices;

namespace GrassEngine
{
    // Also exported by the offscreen fixture. Keep the order in sync with
    // UnityPerMaterial in ValleyClouds.hlsl.
    [StructLayout(LayoutKind.Sequential)]
    internal readonly struct ValleyCloudSky
    {
        public readonly Vector4 Span, Offset, Sun, Flow, Center, Basis, Color, Air, Map;

        public static readonly Vector3 Daylight = Vector3.Normalize(new Vector3(.625f, .485f, .61f));
        public static readonly Vector3 Spectrum = new Vector3(1.42f, 1.246f, .969f);
        static readonly Vector3 Direct = new Vector3(1.93f, 2.026f, 2.35f);

        // The preview owns its key light. Existing Camera keeps scene lighting.
        public static float Transmission(CloudFamily family) => family switch
        {
            CloudFamily.Supercell => .55f,
            CloudFamily.Mammatus => .73f,
            CloudFamily.Stratocumulus => .88f,
            CloudFamily.SeaOfClouds => .64f,
            CloudFamily.Cumulonimbus => .92f,
            _ => 1
        };

        public const int FieldWidth = 160, FieldHeight = 112, LightWidth = 96, LightHeight = 72;
        public const float Fov = 47;
        public const int Slices = 32;
        public bool Panorama => Map.Z > 3;
        public int MapWidth => Panorama ? 2048 : 1792;
        public int MapHeight => Panorama ? 512 : 768;

        public Vector4 AirAt(ValleySeason season) => new Vector4((int)season, Air.Y, Air.Z, Air.W);

        static Vector4 LocalSun(Vector4 basis, Vector3 direction, float extinction) => new Vector4(
            Vector3.Dot(direction, new Vector3(basis.X, 0, basis.Y)), direction.Y,
            Vector3.Dot(direction, new Vector3(basis.Z, 0, basis.W)), extinction);

        public Vector4 SunAt(Vector3 direction) => LocalSun(Basis, direction, Sun.W);
        public Vector4 ColorAt(Vector3 spectrum) => new Vector4(spectrum * Direct, Color.W);

        public ValleyCloudSky(ValleyCloudForm form, ValleyLandscape map, ValleySeason season,
            Vector3 origin, Vector3 direction, Vector3 color, float density, float erosion)
            : this(form, map.RangeYaw, map.Climate, season, origin, direction, color, density, erosion) { }

        public ValleyCloudSky(ValleyCloudForm form, float yaw, ValleyClimate climate, ValleySeason season,
            Vector3 origin, Vector3 direction, Vector3 color, float density, float erosion)
        {
            Span = form.Span;
            Offset = form.Offset;
            float s = MathF.Sin(yaw), c = MathF.Cos(yaw);
            Basis = new Vector4(c, -s, s, c);
            var forward = new Vector3(s, 0, c);
            Sun = LocalSun(Basis, direction, form.Extinction * density);
            Flow = new Vector4(.36f, .55f, .32f, erosion);
            Vector3 anchor = forward * form.Distance + Vector3.UnitY * form.Altitude;
            Center = new Vector4(origin + 1000 * anchor, 0);
            Color = new Vector4(color * Direct, .045f);
            Air = new Vector4((int)season, (int)climate, 1.52f, 1);
            bool allAround = form.Family == CloudFamily.Mammatus || form.Family == CloudFamily.Stratocumulus ||
                form.Family == CloudFamily.SeaOfClouds;
            Map = new Vector4(form.Altitude, form.Distance, allAround ? MathF.PI : 1.55f, 0);
        }
    }

    internal readonly struct CloudLight
    {
        public readonly Vector3 Direction, Spectrum;

        public CloudLight(Vector3 direction, Vector3 spectrum)
        {
            Direction = direction;
            Spectrum = spectrum;
        }

        public bool Matches(CloudLight other) => Vector3.Dot(Direction, other.Direction) >= .99995f &&
            Vector3.DistanceSquared(Spectrum, other.Spectrum) <= .0001f;
    }

    // Three maps. The sky and river blend two complete images. Only the
    // third is writable. Its simulation time and illumination stay fixed
    // from the first slice through the last, even if the scene sun moves.
    internal sealed class ValleyCloudClock
    {
        const int Slices = ValleyCloudSky.Slices;
        const double Interval = Slices / 60.0;
        readonly double[] times = new double[3];
        readonly CloudLight[] lights = new CloudLight[3];
        double phase, progress;
        int completed;
        float offset;
        bool holding;

        public int A { get; private set; }
        public int B { get; private set; }
        public int Target { get; private set; }
        public int Preserve { get; private set; }
        public int First { get; private set; }
        public int Count { get; private set; }
        public float BakeTime => (float)times[Target];
        public float Blend => A == B ? 0 : (float)phase;
        public float Time => (float)(times[A] + (times[B] - times[A]) * Blend);
        public CloudLight Lighting { get; private set; }
        public bool LightChanged { get; private set; }
        public bool BakeVisibility { get; private set; }

        void Capture(CloudLight key, bool force)
        {
            LightChanged = force || !Lighting.Matches(key);
            BakeVisibility = force || Vector3.Dot(Lighting.Direction, key.Direction) < .99995f;
            if (LightChanged) Lighting = new CloudLight(
                BakeVisibility ? key.Direction : Lighting.Direction, key.Spectrum);
            lights[Target] = Lighting;
        }

        // Return true only for an authored cut. Sun motion always goes
        // through the incremental path, including while advection is paused.
        public bool Tick(float start, bool freeze, float wind, float dt, bool newForm, bool edit, CloudLight key)
        {
            First = Count = 0;
            Preserve = -1;
            LightChanged = BakeVisibility = false;
            bool seek = newForm || offset != start || (freeze && !holding);
            offset = start;
            holding = freeze;
            if (seek || edit)
            {
                double instant = seek ? start : Time;
                A = B = Target = completed = 0;
                phase = progress = 0;
                times[Target] = instant;
                Count = Slices;
                Capture(key, newForm || edit);
                return true;
            }
            if (dt <= 0) return false;

            float speed = freeze ? 0 : Math.Clamp(wind, 0, 2);
            bool changed = !lights[B].Matches(key);
            if (speed == 0 && (times[A] != times[B] || (completed > 0 && times[Target] != times[B])))
            {
                if (!changed && lights[A].Matches(key) && Lighting.Matches(key)) return false;
                // Paused halfway through a moving pair. Retain the exact
                // displayed blend in the spare slot before reusing either
                // endpoint. The next maps relight this same instant.
                double instant = Time;
                if (A != B) A = B = Preserve = (B + 1) % 3;
                times[B] = instant;
                lights[B] = default;
                phase = progress = 0;
                completed = 0;
                changed = true;
            }

            double step = Math.Min(.25, dt * Math.Max(1, speed) / Interval);
            if (A != B) phase = Math.Min(1, phase + step);
            if (speed == 0 && !changed && completed == 0)
            {
                // Finish the last light transition without starting another.
                if (phase >= 1) { A = B; phase = 0; }
                progress = 0;
                return false;
            }

            progress += step;
            First = completed;
            completed = Math.Min(Slices, (int)(progress * Slices));
            Count = completed - First;
            if (Count == 0) return false;
            if (First == 0)
            {
                Target = (B + 1) % 3;
                times[Target] = times[B] + Interval * Math.Min(1, speed);
                Capture(key, false);
            }
            if (completed == Slices)
            {
                A = B;
                B = Target;
                completed = 0;
                progress -= 1;
                phase = progress;
            }
            return false;
        }
    }
}
