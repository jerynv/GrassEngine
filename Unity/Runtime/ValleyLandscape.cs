using System;
using System.Collections.Generic;
using System.Numerics;

namespace GrassEngine
{
    public enum ValleySeason { Spring, Summer, Autumn, Winter }
    public enum ValleyView { RiverBank, Watershed, MeadowEdge, ExistingCamera, UpperRiver, Overlook, NorthFace, HighPass, Cloudscape }
    public enum ValleyReach { DeepPool, Rapids, RiverIsland, PointBar }
    public enum ValleyClimate { MixedForest, PineHighlands, WetGlen, SunnyMeadow, ChalkDowns, FireRegrowth, LowlandFen, RedGorge }

    public enum Species
    {
        Oak, Birch, Spruce, Willow, Pine, Maple, Larch,
        Hazel, Hawthorn, Dogwood, Rock, Wildflowers, Reeds, Fern
    }
    public enum Growth { Young, Mature, Veteran, Snag, Fallen }

    // Independent per-site random streams keep individual branching independent of draw order and LOD.
    internal struct GroveRandom
    {
        uint state;

        public GroveRandom(uint seed) => state = seed;

        public static uint Mix(uint x)
        {
            unchecked
            {
                x ^= x >> 16;
                x *= 0x7feb352du;
                x ^= x >> 15;
                x *= 0x846ca68bu;
                return x ^ (x >> 16);
            }
        }

        public uint Next() => Mix(unchecked(state += 0x9e3779b9u));
        public float Unit() => (Next() >> 8) * (1f / 16777216f);
        public float Range(float a, float b) => a + (b - a) * Unit();
    }

    internal readonly struct Plant
    {
        public readonly Vector3 Root;
        public readonly float Size;
        public readonly uint Seed;
        public readonly Species Kind;
        public readonly Growth Stage;

        public Plant(Vector3 root, float size, uint seed, Species kind, Growth stage)
        {
            Root = root;
            Size = size;
            Seed = seed;
            Kind = kind;
            Stage = stage;
        }
    }

    internal static class ValleyMath
    {
        public static float Clamp(float v) => Math.Min(1, Math.Max(0, v));
        public static float Lerp(float a, float b, float t) => a + t * (b - a);
        public static float Smooth(float a, float b, float x)
        {
            float t = Clamp((x - a) / (b - a));
            return t * t * (3 - 2 * t);
        }

        public static float Noise(float x, float z, uint seed)
        {
            int a = (int)Math.Floor(x), b = (int)Math.Floor(z);
            float u = x - a, v = z - b;
            u *= u * (3 - 2 * u);
            v *= v * (3 - 2 * v);
            float Cell(int i, int j) => (GroveRandom.Mix(unchecked((uint)i * 0x51275a1bu +
                (uint)j * 0x73af47b9u + seed)) >> 8) * (1f / 16777216f);
            return Lerp(Lerp(Cell(a, b), Cell(a + 1, b), u), Lerp(Cell(a, b + 1), Cell(a + 1, b + 1), u), v);
        }
    }

    // All coordinates are metres relative to the component. +Z is upstream.
    internal sealed class ValleyLandscape
    {
        public const int Cells = 512, Samples = Cells + 1, Tiles = 4, TileCells = Cells / Tiles;
        public const float Width = 192, Half = Width / 2, Step = Width / Cells, TileSize = Width / Tiles;
        public const int MaxTrees = 300, MaxShrubs = 430, MaxRocks = 1150;
        public const int MaxTreesPerTile = 27, MaxShrubsPerTile = 46, MaxRocksPerTile = 130;
        public const int MaxFlowers = 235, MaxReeds = 205, MaxFerns = 240;
        public const int MaxPatchesPerTile = 86;
        public const float GrassRate = 3.75f, GrassHeight = 0.41f, GrassSlope = 38;

        public readonly int Seed;
        public readonly ValleyClimate Climate;
        public readonly float[,] Heights = new float[Samples, Samples];
        public readonly Site[,] Sites = new Site[Samples, Samples];
        // Compact census for constant-time gameplay queries. Stones only live in the tiles.
        public readonly List<Plant> Census = new List<Plant>(MaxTrees + MaxShrubs + MaxFlowers + MaxReeds + MaxFerns);
        public readonly List<Plant>[] Tileset = new List<Plant>[Tiles * Tiles];
        public readonly float ForkX, ForkZ, ForkSide, FocusZ, Span;
        public readonly ValleyReach Reach;
        public int SnagCount { get; private set; }
        public int LogCount { get; private set; }
        public int TreeCount { get; private set; }
        public int ShrubCount { get; private set; }
        public int RockCount { get; private set; }
        public int FlowerCount { get; private set; }
        public int ReedCount { get; private set; }
        public int FernCount { get; private set; }
        Vector3 flowerView;

        public struct Site
        {
            public Vector3 Normal;
            public Vector2 Current;
            public float Bank, Wetness, Wood, Grass, Shade;
        }

        readonly float p, q, r, s, bend;
        readonly uint noiseSeed;

        static readonly ValleyClimate[] Regions = {
            ValleyClimate.PineHighlands, ValleyClimate.MixedForest, ValleyClimate.ChalkDowns, ValleyClimate.WetGlen,
            ValleyClimate.FireRegrowth, ValleyClimate.LowlandFen, ValleyClimate.SunnyMeadow, ValleyClimate.RedGorge
        };

        public static ValleyClimate ClimateFor(int seed) => Regions[GroveRandom.Mix(unchecked((uint)seed) ^ 5u) % Regions.Length];

        public static int NextHabitat(int seed)
        {
            var next = (ValleyClimate)(((int)ClimateFor(seed) + 1) % Regions.Length);
            do { seed = unchecked(seed + 1); } while (ClimateFor(seed) != next);
            return seed;
        }

        // One disturbance field connects charred soil, standing deadwood,
        // pioneer saplings and flower colour in gaps between surviving trees.
        public float Burn(float x, float z)
        {
            if (Climate != ValleyClimate.FireRegrowth) return 0;
            float bank = Sites[Nearest(z), Nearest(x)].Bank;
            return ValleyMath.Smooth(0.7f, 6, bank) * ValleyMath.Smooth(0.31f, 0.68f,
                0.73f * Noise(x * 0.043f, z * 0.043f, 506) + 0.27f * Noise(x * 0.134f, z * 0.134f, 507));
        }

        public ValleyLandscape(int seed)
        {
            Seed = seed;
            Climate = ClimateFor(seed);
            var random = new GroveRandom((uint)seed);
            noiseSeed = random.Next();
            p = random.Range(-3.14f, 3.14f);
            q = random.Range(-3.14f, 3.14f);
            r = random.Range(-3.14f, 3.14f);
            s = random.Range(-3.14f, 3.14f);
            bend = random.Range(0.88f, 1.14f);
            ForkZ = random.Range(-13, 5);
            ForkX = MainX(ForkZ);
            ForkSide = random.Unit() < 0.5f ? -1 : 1;
            var reach = new GroveRandom(noiseSeed ^ 0x379e54u);
            Reach = Climate switch
            {
                ValleyClimate.PineHighlands => ValleyReach.Rapids,
                ValleyClimate.WetGlen => ValleyReach.RiverIsland,
                ValleyClimate.SunnyMeadow => ValleyReach.PointBar,
                ValleyClimate.ChalkDowns => ValleyReach.PointBar,
                ValleyClimate.FireRegrowth => ValleyReach.RiverIsland,
                ValleyClimate.RedGorge => ValleyReach.Rapids,
                _ => ValleyReach.DeepPool
            };
            FocusZ = reach.Range(43, 57);
            Span = reach.Range(17, 22);

            for (int i = 0; i < Tileset.Length; i++) Tileset[i] = new List<Plant>(140);
            Terrain();
            Populate(new GroveRandom(random.Next()));
            Understory(new GroveRandom(random.Next()));
            foreach (var tile in Tileset)
            foreach (var plant in tile) if (plant.Kind != Species.Rock) Census.Add(plant);
        }

        public static float Position(int i) => i * Step - Half;
        public static int Nearest(float x) => Math.Max(0, Math.Min(Cells, (int)((x + Half) / Step + 0.5f)));
        public float Noise(float x, float z, uint salt = 0) => ValleyMath.Noise(x, z, noiseSeed ^ salt);

        public float MainX(float z) => bend * (8.7f * MathF.Sin(z * 0.067f + p) +
            6.9f * MathF.Sin(z * 0.033f + q) + 1.55f * MathF.Sin(z * 0.149f + r));

        // The minimum derivative of ForkAt is 0.099, so there are no upstream steps toward the mouth.
        public float ForkAt(float t) => ForkZ + 0.57f * t +
            2.7f * (MathF.Sin(t * 0.11f + q) - MathF.Sin(q)) +
            1.0f * (MathF.Sin(t * 0.174f + p) - MathF.Sin(p));

        // One head at junctions and around both sides of the dry island.
        float Grade(float z) => (Climate == ValleyClimate.LowlandFen ? 0.36f : Climate == ValleyClimate.RedGorge ? 1.46f : 1) *
            (0.031f * z + 0.1f * MathF.Sin(0.142f * z + s));
        public float Water(float z)
        {
            float level = Grade(z);
            if (Reach == ValleyReach.DeepPool)
                return level - 0.78f * (Grade(Math.Max(FocusZ - Span, Math.Min(FocusZ + Span, z))) - Grade(FocusZ - Span));
            if (Reach != ValleyReach.Rapids) return level;
            float d = z - FocusZ;
            return level + 0.31f * (ValleyMath.Smooth(-10, -7, d) + ValleyMath.Smooth(-1, 2, d) +
                ValleyMath.Smooth(8, 11, d));
        }

        float Profile(float z)
        {
            float ratio = ValleyMath.Clamp(0.5f + (z - FocusZ) / (2 * Span));
            float wave = MathF.Sin(MathF.PI * ratio);
            return wave * wave;
        }

        public float IslandX(float z) => MainX(z) - ForkSide * 13.9f * Profile(z);

        void Terrain()
        {
            // Sample each centreline only once per cross section. Distances are corrected for
            // tangent angle so bends keep their physical width instead of becoming pinched.
            var fork = new Vector4[Samples];
            for (int x = 0; x <= Cells; x++)
            {
                float t = (Position(x) - ForkX) * ForkSide;
                float slope = ForkAt(t + 0.5f) - ForkAt(t - 0.5f);
                float w = 1.8f + 0.34f * MathF.Sin(0.21f * t + s);
                fork[x] = new Vector4(ForkAt(Math.Max(t, 0)), slope, w, t);
            }
            for (int z = 0; z <= Cells; z++)
            {
                float v = Position(z);
                float main = MainX(v);
                float slope = MainX(v + 0.5f) - MainX(v - 0.5f);
                float factor = 1 / MathF.Sqrt(1 + slope * slope);
                float radius = 4.3f + 0.84f * MathF.Sin(v * 0.107f + s) +
                    0.45f * MathF.Cos(v * 0.198f + p) + 0.7f * ValleyMath.Smooth(7, -3, v - ForkZ);
                float profile = Profile(v);
                float split = IslandX(v), thread = IslandX(v + 0.5f) - IslandX(v - 0.5f);
                float threadFactor = 1 / MathF.Sqrt(1 + thread * thread);
                if (Reach == ValleyReach.DeepPool) radius += profile * 9.6f;
                else if (Reach == ValleyReach.RiverIsland || Reach == ValleyReach.Rapids) radius *= 1 - profile * 0.17f;
                else radius += profile * 3.82f;
                float level = Water(v);
                for (int x = 0; x <= Cells; x++)
                {
                    float u = Position(x);
                    float coarse = Noise(u * 0.043f, v * 0.043f, 1);
                    float rocks = Noise(u * 0.15f, v * 0.15f, 2);
                    float detail = Noise(u * 0.57f, v * 0.57f, 3);
                    float roughness = 0.85f * (rocks - 0.5f) + 0.34f * (detail - 0.5f);
                    float a = Math.Abs(u - main) * factor - radius + roughness;
                    float splitMix = 0;
                    if (Reach == ValleyReach.RiverIsland && profile > 0.001f)
                    {
                        float side = Math.Abs(u - split) * threadFactor + 0.48f * roughness -
                            1.93f * ValleyMath.Smooth(0.01f, 0.28f, profile);
                        splitMix = ValleyMath.Smooth(-1.6f, 1.6f, a - side);
                        a = Math.Min(a, side);
                    }
                    if (Reach == ValleyReach.PointBar)
                        a -= profile * ForkSide * Math.Max(-2.3f, Math.Min(2.3f, (u - main) * 0.52f));
                    var f = fork[x];
                    float b = (f.W >= 0 ? Math.Abs(v - f.X) / MathF.Sqrt(1 + f.Y * f.Y) :
                        MathF.Sqrt((v - f.X) * (v - f.X) + f.W * f.W)) - f.Z + roughness * 0.55f;
                    // A narrow side valley extends up the tributary between the ridges.
                    float bank = Math.Min(a, b);
                    float valley = Math.Min(0.24f * a + 0.76f * Math.Abs(u - 0.49f * main) - 3,
                        b * 1.92f + 4);
                    float ridge = ValleyMath.Smooth(15, 94, valley + 6 * coarse);
                    float crags = 1 - Math.Abs(2 * Noise(u * 0.023f, v * 0.023f, 4) - 1);
                    float rim = ridge * (9 + 15 * crags + 8 * coarse + 2.3f * rocks);
                    float floor = ValleyMath.Smooth(0, 3.5f, bank) * (0.33f + 0.42f * rocks) +
                        ValleyMath.Smooth(1, 22, bank) * (0.32f + 3.3f * coarse + 0.34f * rocks);
                    float edge = Math.Min(bank, 2.35f) * (0.13f + 0.12f * rocks + 0.08f * detail);
                    float bed = Math.Max(-1.57f, bank * (a < b ? 0.36f : 0.48f));
                    // A bar or rapid belongs to the trunk stream only. Respect the
                    // tributary's own minimum depth at the same elevation.
                    float influence = profile * ValleyMath.Smooth(-1.8f, 1.8f, b - a);
                    if (Reach == ValleyReach.DeepPool) bed *= 1 + 0.91f * influence;
                    else if (Reach == ValleyReach.Rapids) bed *= 1 - 0.28f * influence;
                    else if (Reach == ValleyReach.PointBar)
                        bed *= 1 - influence * ValleyMath.Smooth(1, 6, ForkSide * (u - main)) * 0.73f;
                    if (Climate == ValleyClimate.ChalkDowns)
                    {
                        rim = ridge * (3.6f + 10 * Noise(u * 0.016f, v * 0.008f, 27));
                        floor *= 0.64f;
                    }
                    else if (Climate == ValleyClimate.LowlandFen)
                    {
                        rim *= 0.13f;
                        edge *= 0.57f;
                        floor *= 0.22f;
                    }
                    else if (Climate == ValleyClimate.RedGorge)
                    {
                        // Two benches in the outer bend. The narrow drainage
                        // corridors remain open all the way to the horizon.
                        float scarp = bank + 2.32f * coarse + rocks;
                        rim += ValleyMath.Smooth(13, 20, scarp) * (7 + 4 * crags) +
                            ValleyMath.Smooth(29, 38, scarp) * (7 + 9 * crags);
                    }
                    Heights[z, x] = level + (bank < 0 ? bed : edge + floor + rim);
                    float climateWet = Climate == ValleyClimate.WetGlen ? 0.155f :
                        Climate == ValleyClimate.SunnyMeadow ? -0.09f : Climate == ValleyClimate.ChalkDowns ? -0.15f :
                        Climate == ValleyClimate.LowlandFen ? 0.25f : Climate == ValleyClimate.RedGorge ? -0.06f : 0;
                    float wetness = ValleyMath.Clamp(0.94f - ValleyMath.Smooth(-1, 18, bank) * 0.69f + climateWet +
                        0.37f * (coarse - 0.45f) + 0.1f * (detail - 0.5f) - 0.2f * ridge);
                    float canopy = Climate == ValleyClimate.SunnyMeadow ? -0.085f :
                        Climate == ValleyClimate.PineHighlands ? 0.081f : Climate == ValleyClimate.ChalkDowns ? -0.12f : 0;
                    float wood = ValleyMath.Clamp(canopy + 0.73f * Noise(u * 0.049f, v * 0.049f, 5) +
                        0.27f * Noise(u * 0.125f, v * 0.125f, 6) + 0.08f * ridge);
                    float mix = ValleyMath.Smooth(-1.4f, 1.4f, a - b);
                    Vector2 flow = Vector2.Normalize(Vector2.Lerp(new Vector2(-ValleyMath.Lerp(slope, thread, splitMix), -1),
                        new Vector2(-ForkSide, -f.Y), mix));
                    if (Reach == ValleyReach.DeepPool) flow *= 1 - 0.8f * influence;
                    else if (Reach == ValleyReach.Rapids) flow *= 1 + 1.17f * influence;
                    Sites[z, x] = new Site { Bank = bank, Wetness = wetness, Wood = wood, Current = flow };
                }
            }

            for (int z = 0; z <= Cells; z++)
            for (int x = 0; x <= Cells; x++)
            {
                int a = Math.Max(x - 1, 0), b = Math.Min(x + 1, Cells);
                int c = Math.Max(z - 1, 0), d = Math.Min(z + 1, Cells);
                float dx = (Heights[z, b] - Heights[z, a]) / ((b - a) * Step);
                float dz = (Heights[d, x] - Heights[c, x]) / ((d - c) * Step);
                ref Site site = ref Sites[z, x];
                site.Normal = Vector3.Normalize(new Vector3(-dx, 1, -dz));
                // Include a border wider than the jittered tuft footprint and terrain interpolation.
                site.Grass = ValleyMath.Smooth(0.64f, 1.48f, site.Bank) *
                    ValleyMath.Smooth(0.72f, 0.95f, site.Normal.Y) *
                    (1 - 0.73f * ValleyMath.Smooth(0.55f, 0.85f, site.Wood)) *
                    (0.68f + 0.32f * site.Wetness) * (1 - 0.49f * Burn(Position(x), Position(z)));
            }
        }

        public float Elevation(float x, float z)
        {
            float u = ValleyMath.Clamp((x + Half) / Width) * Cells;
            float v = ValleyMath.Clamp((z + Half) / Width) * Cells;
            int i = Math.Min((int)u, Cells - 1), j = Math.Min((int)v, Cells - 1);
            return MeadowGround.Triangle(Heights[j, i], Heights[j, i + 1], Heights[j + 1, i],
                Heights[j + 1, i + 1], u - i, v - j);
        }

        public bool OnDryBank(float y, float z)
        {
            // The drawn water follows chords of the analytic profile. At the
            // foot of a rapid, either of these two surfaces can be higher.
            return y > Math.Max(Water(z), SurfaceWater(z)) + 0.001f;
        }

        public float SurfaceWater(float z)
        {
            float v = Math.Clamp((z + Half) / Step, 0, Cells);
            int j = Math.Min((int)v, Cells - 1);
            return ValleyMath.Lerp(Water(Position(j)), Water(Position(j + 1)), v - j);
        }

        public bool Current(float x, float z, out Vector2 velocity, out float depth)
        {
            velocity = default;
            depth = 0;
            if (!(Math.Abs(x) <= Half && Math.Abs(z) <= Half)) return false;
            float u = (x + Half) / Step, v = (z + Half) / Step;
            int i = Math.Min((int)u, Cells - 1), j = Math.Min((int)v, Cells - 1);
            u -= i;
            v -= j;
            depth = Math.Max(0, SurfaceWater(z) - Elevation(x, z));
            if (depth <= 0) return false;
            var p = Sites[j, i].Current;
            var q = Sites[j, i + 1].Current;
            var r1 = Sites[j + 1, i].Current;
            var end = Sites[j + 1, i + 1].Current;
            Vector2 flow = u + v <= 1 ? p + (q - p) * u + (r1 - p) * v :
                end + (r1 - end) * (1 - u) + (q - end) * (1 - v);
            velocity = flow * (0.39f * (1.08f + 0.82f * ValleyMath.Clamp(depth)));
            return true;
        }

        public float Mask(float u, float v)
        {
            int i = Math.Min(Cells, (int)(ValleyMath.Clamp(u) * Cells + 0.5f));
            int j = Math.Min(Cells, (int)(ValleyMath.Clamp(v) * Cells + 0.5f));
            return Sites[j, i].Grass;
        }

        public MeadowGround Ground(float x, float y, float z) =>
            new MeadowGround(Heights, null, x - Half, y, z - Half, Step, Step, 1, triangles: true);

        public float RangeYaw => MathF.Atan2(MainX(-32) - MainX(-53), 21);

        public void Camera(ValleyView view, out Vector3 eye, out Vector3 target)
        {
            if (view == ValleyView.Overlook || view == ValleyView.NorthFace || view == ValleyView.HighPass ||
                view == ValleyView.Cloudscape)
            {
                float yaw = RangeYaw;
                float east = MathF.Sin(yaw), north = MathF.Cos(yaw);
                Vector3 forward = new Vector3(east, 0, north), right = new Vector3(north, 0, -east);
                if (view == ValleyView.Cloudscape)
                {
                    eye = new Vector3(0, 42, -78);
                    target = eye + 1000 * (forward + right * .055f + Vector3.UnitY * .413f);
                    return;
                }
                eye = view == ValleyView.Overlook ? new Vector3(0, 42, -78) :
                    view == ValleyView.NorthFace ? new Vector3(22 * ForkSide, 67, 48) :
                    new Vector3(-36 * ForkSide, 453, -53);
                float tilt = view == ValleyView.Overlook ? 0.014f : view == ValleyView.HighPass ? 0.137f : 0.276f;
                if (Climate == ValleyClimate.ChalkDowns || Climate == ValleyClimate.LowlandFen) tilt *= 0.22f;
                float sideLook = view == ValleyView.Overlook ? 0.084f :
                    view == ValleyView.NorthFace ? -0.015f : 0.35f * ForkSide;
                target = eye + 1000 * (forward + right * sideLook + Vector3.UnitY * tilt);
                return;
            }
            if (view == ValleyView.UpperRiver)
            {
                float z = FocusZ - 24;
                float high = Reach == ValleyReach.Rapids ? 6 : Reach == ValleyReach.RiverIsland ? 24 : 14;
                float shift = Reach == ValleyReach.RiverIsland ? -ForkSide * 6.4f : 0;
                eye = new Vector3(MainX(z), Water(FocusZ) + high, z);
                target = new Vector3(MainX(FocusZ) + shift, Water(FocusZ) + 1.1f, FocusZ);
                return;
            }
            if (view == ValleyView.Watershed)
            {
                eye = new Vector3(-28 * ForkSide, 53, -89);
                target = new Vector3(ForkSide * 7, 5, 4);
                return;
            }
            if (view == ValleyView.MeadowEdge)
            {
                float direction = flowerView.X > MainX(flowerView.Z) ? 1 : -1;
                float cx = flowerView.X + direction * 1.32f, cz = flowerView.Z - 2.7f;
                eye = new Vector3(cx, Elevation(cx, cz) + 1.04f, cz);
                target = flowerView + new Vector3(-direction * 0.29f, 0.71f, 0.61f);
                return;
            }
            const float front = -53;
            float side = MainX(front + 21) > MainX(front) ? 1 : -1;
            float x = MainX(front) + side * 2.4f;
            eye = new Vector3(x, Water(front) + 2.15f, front);
            target = new Vector3(MainX(front + 21) + 0.6f * side, Water(front + 21) + 0.2f, front + 21);
        }

        void Populate(GroveRandom rng)
        {
            int[] trees = new int[Tileset.Length], shrubs = new int[Tileset.Length], rocks = new int[Tileset.Length];
            for (int pass = 0; pass < 3; pass++)
            {
                int tries = pass == 0 ? 2100 : pass == 1 ? 2650 : 5500;
                for (int i = 0; i < tries; i++)
                {
                    float x = rng.Range(-Half + 1, Half - 1), z = rng.Range(-Half + 1, Half - 1);
                    int column = (int)((x + Half) / TileSize), row = (int)((z + Half) / TileSize);
                    int tile = column + Tiles * row;
                    var site = Sites[Nearest(z), Nearest(x)];
                    bool shore = site.Bank < 2.8f;
                    float upland = ValleyMath.Smooth(20, 58, site.Bank);
                    float habitat = ValleyMath.Smooth(0.32f, 0.71f, site.Wood);
                    float size;
                    Species kind;
                    Growth stage = Growth.Mature;
                    if (pass == 0)
                    {
                        if (TreeCount == (Climate == ValleyClimate.SunnyMeadow ? 225 : Climate == ValleyClimate.ChalkDowns ? 163 :
                            Climate == ValleyClimate.LowlandFen ? 234 : MaxTrees)) break;
                        if (trees[tile] >= MaxTreesPerTile || site.Bank < 1.25f || site.Normal.Y < 0.74f ||
                            rng.Unit() > 0.04f + 0.55f * habitat + (shore ? 0.17f : 0)) continue;
                        float choice = rng.Unit();
                        float stand = Noise(x * 0.031f, z * 0.031f, 131);
                        float highland = Climate == ValleyClimate.PineHighlands ? 0.24f :
                            Climate == ValleyClimate.FireRegrowth ? 0.17f : Climate == ValleyClimate.LowlandFen ? -0.12f : 0;
                        if (site.Wetness > 0.68f && choice < 0.68f) kind = Species.Willow;
                        else if (choice < 0.16f + 0.63f * upland + highland)
                        {
                            float local = 0.58f * stand + 0.42f * rng.Unit() - highland * 0.27f;
                            kind = local < 0.407f ? Species.Pine : local < 0.634f ? Species.Spruce : Species.Larch;
                        }
                        else
                        {
                            float local = 0.56f * Noise(x * 0.048f, z * 0.048f, 132) + 0.44f * rng.Unit();
                            kind = local < 0.393f ? Species.Maple :
                                local < 0.61f - 0.11f * site.Wetness ? Species.Oak : Species.Birch;
                        }

                        float roll = rng.Unit();
                        stage = roll < 0.24f ? Growth.Young : roll < 0.79f ? Growth.Mature :
                            roll < 0.94f ? Growth.Veteran : Growth.Snag;
                        if (Climate == ValleyClimate.FireRegrowth)
                        {
                            float burn = Burn(x, z);
                            if (rng.Unit() < 0.69f * burn) stage = Growth.Snag;
                            else if (rng.Unit() < 0.94f * burn) { stage = Growth.Young; kind = Species.Birch; }
                        }
                        float h = kind switch
                        {
                            Species.Spruce => 17, Species.Pine => 18.3f, Species.Larch => 16.2f,
                            Species.Birch => 12, Species.Oak => 11, Species.Maple => 10.4f, _ => 8.3f
                        };
                        size = h * rng.Range(0.77f, 1.23f) * (stage == Growth.Young ? 0.52f :
                            stage == Growth.Veteran ? 1.16f : stage == Growth.Snag ? 0.81f : 1);
                        if (Crowded(column, row, x, z, Crown(kind, size))) continue;
                        trees[tile]++;
                        TreeCount++;
                    }
                    else if (pass == 1)
                    {
                        if (ShrubCount == MaxShrubs) break;
                        if (shrubs[tile] >= MaxShrubsPerTile || site.Bank < 0.82f || site.Normal.Y < 0.7f ||
                            rng.Unit() > 0.06f + 0.25f * habitat + 0.25f * site.Wetness) continue;
                        float understory = Noise(x * 0.091f, z * 0.091f, 133) + 0.29f * site.Wetness;
                        kind = understory < 0.48f ? Species.Hazel :
                            understory < 0.792f ? Species.Hawthorn : Species.Dogwood;
                        size = rng.Range(0.52f, kind == Species.Hazel ? 2.12f : 1.64f);
                        if (Crowded(column, row, x, z, size * 0.5f, true)) continue;
                        shrubs[tile]++;
                        ShrubCount++;
                    }
                    else
                    {
                        if (RockCount == MaxRocks) break;
                        if (rocks[tile] >= MaxRocksPerTile || site.Bank < -1.85f ||
                            rng.Unit() > 0.048f + (shore ? 0.87f : 0) + 0.73f * (1 - site.Normal.Y)) continue;
                        kind = Species.Rock;
                        float t = rng.Unit();
                        size = 0.085f + t * t * t * (shore ? 0.92f : 0.65f + 2.0f * upland);
                        rocks[tile]++;
                        RockCount++;
                    }
                    var root = new Vector3(x, Elevation(x, z), z);
                    uint key = rng.Next();
                    if (stage == Growth.Snag)
                    {
                        // Keep a log only if every section can rest on dry, gentle ground.
                        var azimuth = new GroveRandom(key);
                        float angle = azimuth.Range(-3.14f, 3.14f);
                        float sx = size * 0.082f * MathF.Cos(angle), sz = size * 0.082f * MathF.Sin(angle);
                        bool supported = azimuth.Unit() < 0.53f;
                        float last = root.Y;
                        for (int j = 1; j <= 6 && supported; j++)
                        {
                            float u = x + sx * j, v = z + sz * j;
                            float level = Elevation(u, v);
                            supported = Math.Max(Math.Abs(u), Math.Abs(v)) < Half - 0.5f &&
                                OnDryBank(level - 0.18f, v) && Math.Abs(level - last) < size * 0.036f;
                            last = level;
                        }
                        if (supported)
                        {
                            stage = Growth.Fallen;
                            LogCount++;
                            for (int j = 0; j <= 6; j++) Occlude(x + j * sx, z + j * sz, 0.41f, true);
                        }
                        else SnagCount++;
                    }
                    Tileset[tile].Add(new Plant(root, size, key, kind, stage));
                    if (stage >= Growth.Snag) { Occlude(x, z, 0.5f, false); continue; }
                    if (kind != Species.Rock || size > 0.21f)
                        Occlude(x, z, kind == Species.Rock ? size : Crown(kind, size), kind == Species.Rock);
                }
            }
        }

        internal static float Crown(Species kind, float height) => height * (kind == Species.Spruce ||
            kind == Species.Pine || kind == Species.Larch ? 0.15f :
            kind == Species.Birch ? 0.19f : kind >= Species.Hazel ? 0.55f : 0.33f);

        bool Crowded(int column, int row, float x, float z, float radius, bool understory = false)
        {
            for (int j = Math.Max(0, row - 1); j <= Math.Min(Tiles - 1, row + 1); j++)
            for (int i = Math.Max(0, column - 1); i <= Math.Min(Tiles - 1, column + 1); i++)
            foreach (var plant in Tileset[i + Tiles * j])
            {
                float other = Crown(plant.Kind, plant.Size);
                if (understory && plant.Kind < Species.Hazel) other *= 0.21f;
                float gap = (radius + other) * 0.84f;
                float dx = x - plant.Root.X, dz = z - plant.Root.Z;
                if (dx * dx + dz * dz < gap * gap) return true;
            }
            return false;
        }

        void Understory(GroveRandom rng)
        {
            int[] counts = new int[Tileset.Length];
            float best = float.MaxValue;
            for (int i = 0; i < 18500; i++)
            {
                float x = rng.Range(-Half + 2, Half - 2), z = rng.Range(-Half + 2, Half - 2);
                int tile = (int)((x + Half) / TileSize) + Tiles * (int)((z + Half) / TileSize);
                if (counts[tile] >= MaxPatchesPerTile) continue;
                Site site = Sites[Nearest(z), Nearest(x)];
                float elevation = Elevation(x, z);
                if (!OnDryBank(elevation, z)) continue;
                float stand = Noise(x * 0.082f, z * 0.082f, 137);
                Species kind;
                float size;
                if (site.Bank > 0.15f && site.Bank < 1.28f && stand > 0.33f && ReedCount < MaxReeds)
                {
                    kind = Species.Reeds;
                    size = rng.Range(0.68f, 1.61f) * (Climate == ValleyClimate.LowlandFen ? 1.24f : 1);
                    ReedCount++;
                }
                else if (site.Wood > 0.48f && site.Wetness > 0.28f && site.Bank > 1.41f &&
                    site.Normal.Y > 0.82f && (site.Shade > 0.05f || site.Wood > 0.655f) && FernCount < MaxFerns)
                {
                    kind = Species.Fern;
                    size = rng.Range(0.38f, 0.97f);
                    FernCount++;
                }
                else if (site.Grass > 0.54f && site.Shade < 0.1f && site.Bank > 2.32f && stand > 0.51f &&
                    FlowerCount < MaxFlowers && site.Normal.Y > 0.932f)
                {
                    kind = Species.Wildflowers;
                    size = rng.Range(0.67f, 1.59f);
                    FlowerCount++;
                }
                else continue;
                var root = new Vector3(x, elevation, z);
                counts[tile]++;
                Tileset[tile].Add(new Plant(root, size, rng.Next(), kind, Growth.Mature));
                if (kind == Species.Wildflowers)
                {
                    float score = Math.Abs(site.Bank - 4) + 0.17f * Math.Abs(z + 36) + 8 * (1 - site.Normal.Y);
                    if (score < best) { best = score; flowerView = root; }
                }
            }
        }

        void Occlude(float x, float z, float radius, bool rock)
        {
            float cover = radius * 1.28f + 0.17f;
            for (int j = Nearest(z - cover); j <= Nearest(z + cover); j++)
            for (int i = Nearest(x - cover); i <= Nearest(x + cover); i++)
            {
                float dx = x - Position(i), dz = z - Position(j);
                float t = MathF.Sqrt(dx * dx + dz * dz) / cover;
                ref var s = ref Sites[j, i];
                s.Shade = Math.Max(s.Shade, (1 - ValleyMath.Smooth(0, 1, t)) * (rock ? 0.66f : 0.55f));
                s.Grass *= ValleyMath.Smooth(0.14f, rock ? 0.95f : 0.68f, t);
            }
        }
    }
}
