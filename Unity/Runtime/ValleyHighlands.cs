using System;
using System.Collections.Generic;
using System.Numerics;
using static GrassEngine.ValleyMath;
using static System.MathF;

namespace GrassEngine
{
    public enum ValleyLandform { RiverValley, Highlands }

    // The lake surface is local y = 0. X increases uphill from the landing.
    // Both axes get finer through the traversed area. The same shared grid
    // carries the far shore, lake bed, pasture, escarpment and plateau.
    internal sealed partial class ValleyHighlands
    {
        public const float West = -6400, East = 6400, South = -5700, North = 8800;
        public const float Landing = 5, Pasture = 468, Bracken = 809, Ridge = 1810;
        public const float SkyYaw = -.81f;
        public const float GrassSlope = 52;
        public const ValleyClimate Climate = ValleyClimate.PineHighlands;
        public static readonly Vector3 Daylight = Vector3.Normalize(new Vector3(-.22f, .284f, 1));

        public readonly int Seed;
        public readonly float Relief;
        readonly uint key;
        readonly float bend, pitch, phase, landingOffset;
        readonly float[] heights;
        readonly float[] trail;
        readonly float[] shore;
        readonly float[] westBank;

        // Aligned, integer-metre coordinates allow constant-time inverse
        // lookup even for thousands of grass roots on a newly exposed strip.
        sealed class Axis
        {
            public readonly float[] Grid;
            readonly ushort[] cells;

            public Axis(int min, params (int max, int spacing)[] spans)
            {
                var p = new List<float> { min };
                cells = new ushort[spans[spans.Length - 1].max - min + 1];
                int x = min;
                foreach (var span in spans)
                while (x < span.max)
                {
                    int next = Math.Min(x + span.spacing, span.max);
                    while (x < next) cells[x++ - min] = (ushort)(p.Count - 1);
                    p.Add(x);
                }
                Grid = p.ToArray();
                cells[cells.Length - 1] = (ushort)(Grid.Length - 2);
            }

            public int Index(float x) => cells[(int)Floor(x) - (int)Grid[0]];
        }

        static readonly Axis Across = new Axis((int)West,
            (-2950, 94), (-890, 26), (-102, 44), (-26, 6), (42, 1), (422, 5),
            (502, 2), (1730, 6), (1876, 2), (2032, 6), (2450, 15), (3320, 32), ((int)East, 92));
        static readonly Axis Along = new Axis((int)South,
            (-2450, 88), (-880, 37), (-255, 21), (-96, 8), (-22, 4), (51, 1),
            (325, 3), (640, 10), (1360, 17), (3180, 31), (5600, 60), ((int)North, 104));
        static readonly float[] X = Across.Grid, Z = Along.Grid;
        static readonly int Width = X.Length, Height = Z.Length;

        public ValleyHighlands(int seed, float relief = 1)
        {
            Seed = seed;
            key = GroveRandom.Mix((uint)seed ^ 0x37d46cf1u);
            var random = new GroveRandom(key);
            Relief = Math.Clamp(relief, .5f, 1.3f);
            bend = random.Range(.8f, 1.1f);
            pitch = random.Range(.925f, 1.056f);
            phase = random.Range(-3.14f, 3.14f);
            landingOffset = Footpath(Landing);
            trail = new float[Width];
            for (int x = 0; x < Width; x++) trail[x] = Footpath(X[x]) - landingOffset;
            heights = new float[Width * Height];
            shore = new float[Height];
            westBank = new float[Height];
            for (int j = 0; j < Height; j++)
            {
                Banks(Z[j], out shore[j], out westBank[j]);
                for (int i = 0; i < Width; i++)
                    heights[j * Width + i] = Carve(X[i], Z[j], shore[j], westBank[j], trail[i]);
            }
            EaseTrail();
            Populate();
        }

        float N(float x, float z, uint salt) => Noise(x, z, unchecked(key + salt));
        float S(float x, float z, uint salt) => N(x, z, salt) * 2 - 1;

        float Footpath(float x) => .116f * x + bend * (57 * Sin(x * .0083f) + 13 * Sin(x * .0203f)) +
            3.7f * Sin(x * .059f + phase);

        // Interpolate the signed distance just as the surface shader does.
        public float TrailZ(float x)
        {
            int i = Across.Index(x);
            return Lerp(trail[i], trail[i + 1], (x - X[i]) / (X[i + 1] - X[i]));
        }

        public Vector3 Route(float t)
        {
            float x = Lerp(Landing, Ridge, Clamp(t)), z = TrailZ(x);
            return new Vector3(x, Elevation(x, z), z);
        }

        static float Ramp(float x, float a, float b)
        {
            if (x >= b) return x - .5f * (a + b);
            float d = Max(x - a, 0);
            return d * d * (.5f / (b - a));
        }

        void Banks(float z, out float near, out float far)
        {
            float extent = Abs(z - 750);
            float reach = 1 - Smooth(2700, 4820, extent);
            float shift = Smooth(62, 890, Abs(z));
            float head = Max(0, extent - 4820);
            float bends = 146 * S(2, z * .00115f, 41) + 68 * Sin(z * .0045f + phase);
            float bar = -13 * Exp(-.0038f * (z - 28) * (z - 28)) + 6 * Sin(.135f * z);
            float ragged = 24 * S(1, z * .009f, 33) + 8 * S(9, z * .042f, 66) + 1.8f * S(4, z * .18f, 67);
            near = -515 * (1 - reach) + Lerp(bar, bends + ragged, Smooth(22, 145, Abs(z))) -
                .32f * head + (1 - shift) * S(5, z * .22f, 1);
            far = -515 * (1 + reach) + 130 * S(1, z * .0018f, 5) +
                71 * Sin(.0037f * z + phase) + 18 * S(1, z * .011f, 91) + .52f * head;
        }

        // A glacial trough with a wider shelf on the sunlit side. Soft grade
        // changes keep the trail passable. The shoulders break into tilted
        // strata and V-shaped hanging valleys cut across the slope.
        float Carve(float x, float z, float edge, float far, float pathZ)
        {
            float east = x - edge, west = far - x;
            float toe = Max(east, west);
            float sediment = .09f * S(x * .29f, z * .35f, 93) + .21f * S(x * .076f, z * .077f, 94);
            if (toe <= 0) return Max(-127, toe * (.105f - .00057f * toe)) + sediment * .58f;
            float path = Abs(z - pathZ);
            float coast = .093f * toe + sediment;
            if (toe < 10) return coast;
            float warp = 65 * S(x / 370, z / 488, 7) + 19 * S(x / 132, z / 89, 12);
            float along = z + x * .29f + warp;
            float spur = S(x / 770, along / 325, 16);
            float flank = S(x / 244, along / 109, 24);
            float fall = 1 - Abs(S(x / 315, along / 203, 36));
            float joint = Abs(S(x / 83, (along - x * .115f) / 41, 37));
            float block = S(x / 27, along / 17, 38);
            float cleft = 41 * flank - 77 * fall * fall + 26 * joint + 5.8f * block + 2.95f * S(x / 9, z / 12, 39);
            float altitude;
            if (west > east)
            {
                // The opposite wall is scoured nearly to the water line.
                float d = Lerp(west, -1030 - x + 114 * Sin(z / 610 + phase), Smooth(50, 808, west));
                float bench = .35f * d + .25f * Ramp(d, 120, 562) - .678f * Ramp(d, 1080, 1690) +
                    .14f * Ramp(d, 1970, 3770);
                altitude = Max(0, bench + Smooth(0, 770, d) * (94 * spur + 37 * Sin(z * .0035f) +
                    91 * S(x / 855, z / 1220, 3)) + .67f * Smooth(0, 490, d) * cleft);
                altitude *= Relief * (1 - .62f * Smooth(560, 4180, z));
            }
            else
            {
                float shelf = 1 - Smooth(500, 1520, Abs(z - 280));
                float d = Lerp(east, x, Smooth(5, 294, east) * shelf);
                float local = 1 - Smooth(400, 1930, Abs(z));
                float grade = .048f * d + .409f * Ramp(d, 211, 343) - .194f * Ramp(d, 469, 661) +
                    .35f * Ramp(d, 702, 965) - .572f * Ramp(d, 1700, 1980) - .101f * Ramp(d, 2490, 3180);
                float grassland = 1.93f * S(x / 57, z / 71, 46) + 4.5f * Sin(.012f * x + .004f * z + phase) +
                    .36f * S(x / 10, z / 20, 53);
                float saddle = Smooth(230, 1630, d);
                float valley = 1 - .52f * Smooth(270, 1350, z) + .25f * Smooth(1100, 2220, z);
                float moraine = 21 * S(x / 140, z / 155, 54) + 8.6f * flank;
                float ravine = (156 * spur + 121 * S(x / 789, z / 562, 55) + 1.3f * cleft) * saddle;
                float ledge = 19 * Abs(S((x - .24f * along) / 41, z / 166, 61)) +
                    23 * S((x + .12f * along) / 145, z / 101, 62);
                // Attenuate only ruggedness close to the trail. Never stamp
                // a flat ribbon across the mountain or change it on approach.
                float beside = Smooth(3, 41, path);
                float away = Smooth(12, 133 + 172 * saddle, path);
                float hummock = 2.4f * S(x / 28, z / 41, 59) + .49f * block + .28f * S(x / 5, z / 6, 60);
                float undulation = grassland * Smooth(8, 118, d) + Smooth(136, 450, d) *
                    (moraine * Smooth(5, 133, path) + hummock * beside) +
                    Smooth(620, 1250, d) * ledge * Smooth(6, 98, path) + ravine * away;
                // A projecting shoulder above the loch breaks off toward
                // the north. Walk onto its crest before the plateau rolls on.
                float crest = Smooth(1310, 1720, d) * (1 - Smooth(1930, 2490, d));
                float lip = Smooth(4, 25, z - pathZ) - Smooth(142, 337, z - pathZ);
                undulation -= crest * (131 * Smooth(-24, 205, z - pathZ) - 59 * Smooth(220, 655, z - pathZ) +
                    lip * (9 + 4.3f * joint + 1.33f * block));
                float drainage = Lerp(1, valley, Smooth(270, 1050, d));
                altitude = Max(.023f * east, (grade * drainage + undulation +
                    (1 - local) * Smooth(110, 570, d) * (108 + 47 * flank)) *
                    Lerp(1, pitch * Relief, Smooth(28, 420, d)));
                altitude *= 1 - .47f * Smooth(1310, 5120, z);
            }
            float divide = Smooth(3510, 5960, Abs(z - 750));
            float headwall = Max(0, toe * .28f + cleft * .41f + 58 * spur);
            altitude = Lerp(altitude, headwall * Relief, divide * (1 - Smooth(640, 2870, Abs(x + 515))));
            return Lerp(coast, Max(.8f, altitude), Smooth(10, 66, toe));
        }

        // High relief can make a short pitch steeper than the rest of
        // the climb. Cut only the excess rise, feathered into both flanks,
        // before creating any triangle, root, water or collision data.
        void EaseTrail()
        {
            int start = Across.Index(180);
            float last = Elevation(X[start], trail[start]);
            for (int i = start + 1; X[i] < 2160; i++)
            {
                float dx = X[i] - X[i - 1], dz = trail[i] - trail[i - 1];
                float y = Elevation(X[i], trail[i]);
                float cut = y - last - .713f * Sqrt(dx * dx + dz * dz);
                last = y;
                if (cut <= 0) continue;
                last -= cut;
                for (int j = 0; j < Height; j++)
                    heights[j * Width + i] -= cut * (1 - Smooth(12, 136, Abs(Z[j] - trail[i])));
            }
        }

        public bool Contains(float x, float z) => x >= West && z >= South && x <= East && z <= North;

        public float Elevation(float x, float z) => Sample(x, z, out _, out _);

        public float Sample(float x, float z, out float dx, out float dz)
        {
            int i = Across.Index(x), j = Along.Index(z), k = j * Width + i;
            float w = X[i + 1] - X[i], h = Z[j + 1] - Z[j];
            float u = (x - X[i]) / w, v = (z - Z[j]) / h;
            float a = heights[k], b = heights[k + 1], c = heights[k + Width], d = heights[k + Width + 1];
            dx = (u + v <= 1 ? b - a : d - c) / w;
            dz = (u + v <= 1 ? c - a : d - b) / h;
            return MeadowGround.Triangle(a, b, c, d, u, v);
        }

        public static float Fov(ValleyView view) => view == ValleyView.Cloudscape ? ValleyCloudSky.Fov :
            view == ValleyView.Watershed ? 46 : view == ValleyView.UpperRiver ? 53 :
            view == ValleyView.NorthFace ? 36 : 49;

        public void Camera(ValleyView view, out Vector3 eye, out Vector3 target)
        {
            var (x, yaw, down, lift) = view switch
            {
                ValleyView.Watershed => (Pasture, -49f, 10.5f, 1.75f),
                ValleyView.MeadowEdge => (Bracken, -34f, 11f, 1.75f),
                ValleyView.UpperRiver => (Ridge, -22f, 20f, 1.75f),
                ValleyView.Overlook => (Pasture, -33f, 13f, 118f),
                ValleyView.NorthFace => (Bracken, -71f, 1f, 32f),
                ValleyView.HighPass => (Ridge, -61f, 26f, 172f),
                ValleyView.Cloudscape => (Landing, SkyYaw * 57.29578f, -22f, 1.75f),
                _ => (Landing, -19f, 7f, 1.75f)
            };
            float z = TrailZ(x);
            eye = new Vector3(x, Elevation(x, z) + lift, z);
            yaw *= PI / 180;
            target = eye + new Vector3(Sin(yaw), -Tan(down * PI / 180), Cos(yaw)) * 50;
        }
    }
}
