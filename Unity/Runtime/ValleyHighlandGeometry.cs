using System;
using System.Collections.Generic;
using System.Numerics;
using static GrassEngine.ValleyMath;
using static System.MathF;

namespace GrassEngine
{
    internal sealed partial class ValleyHighlands
    {
        const int Span = 96;
        static int TilesX => (Width + Span - 2) / Span;
        public static int TileCount => TilesX * ((Height + Span - 2) / Span);
        public int StoneCount { get; private set; }
        public int FernCount { get; private set; }
        public int ShrubCount { get; private set; }
        public int TreeCount => Census.Count - FernCount - ShrubCount;
        public readonly List<Plant> Census = new List<Plant>();
        public readonly Dictionary<(int x, int z), List<Plant>> Stands =
            new Dictionary<(int, int), List<Plant>>();

        static float GrassLine(float x, float z) => x - .17f * z + 6 * Sin(z * .009f);
        static float CrossLine(float x, float z) => z + .23f * x + 4 * Sin(x * .013f);
        static float ToWall(float x, float z)
        {
            float a = (GrassLine(x, z) - 64) / 96, b = (CrossLine(x, z) - 45) / 128;
            return Min(Abs(a - Round(a)) * 96, Abs(b - Round(b)) * 128);
        }

        float Heath(float x, float y, float z)
        {
            float gorse = .51f * N(x / 24, z / 32, 17) + .32f * N(x / 8, z / 9, 18) + .17f * N(x, z, 142);
            return Smooth(67, 184, y) * (.27f + .73f * Smooth(.27f, .67f, gorse)) *
                (1 - .52f * Smooth(414, 790, y));
        }

        float Exposure(float x, float y, float z, float gradient)
        {
            float band = S((x - .27f * z) / 58, z / 122, 173);
            float broken = S(x / 14, z / 17, 177);
            float bare = .48f * Smooth(384, 980, y) * (.32f + .46f * band + .36f * broken);
            return Smooth(.57f, 1.14f, gradient + bare + .146f * broken);
        }

        // All distances are in terrain metres, including the little grass-free
        // strip on the trail. Slope and wetness are sampled under each root.
        public float Cover(float x, float y, float z, float dx, float dz, out float dry, out float rock)
        {
            dry = Heath(x, y, z);
            float slope = Sqrt(dx * dx + dz * dz);
            rock = Exposure(x, y, z, slope);
            float mottling = N(x * .48f, z * .41f, 176);
            float bank = Smooth(.4f, .94f, y + (mottling - .5f) * 1.28f);
            float trailMask = x >= Landing && x <= Ridge ? Smooth(.49f, 1.32f, Abs(z - TrailZ(x)) +
                (mottling - .5f) * .6f) : 1;
            return bank * (1 - rock) * (1 - Smooth(.79f, 1.267f, slope)) * trailMask *
                (.823f + .168f * mottling - .115f * dry);
        }

        public ValleyVertex GroundVertex(int i, int j)
        {
            float x = X[i], z = Z[j], y = heights[j * Width + i];
            int l = Math.Max(0, i - 1), r = Math.Min(Width - 1, i + 1);
            int d = Math.Max(0, j - 1), u = Math.Min(Height - 1, j + 1);
            float west = heights[j * Width + l], east = heights[j * Width + r];
            float south = heights[d * Width + i], north = heights[u * Width + i];
            float dx = (east - west) / (X[r] - X[l]), dz = (north - south) / (Z[u] - Z[d]);
            float bendX = Lerp(west, east, (x - X[l]) / (X[r] - X[l])) - y;
            float bendZ = Lerp(south, north, (z - Z[d]) / (Z[u] - Z[d])) - y;
            float shelter = Clamp(3 * (bendX / (X[r] - X[l]) + bendZ / (Z[u] - Z[d])));
            var n = Vector3.Normalize(new Vector3(-dx, 1, -dz));
            float mottling = .57f * N(x / 210, z / 143, 151) + .27f * N(x / 68, z / 48, 152) +
                .16f * N(x / 13, z / 22, 153);
            float field = N(Floor((GrassLine(x, z) - 64) / 96), Floor((CrossLine(x, z) - 45) / 128), 12);
            float cultivation = Smooth(2, 5, y) * (1 - Smooth(29, 46, y)) *
                (1 - Smooth(1130, 1490, Abs(z))) * Smooth(-190, -30, x);
            var green = Vector3.Lerp(new Vector3(.197f, .28f, .137f), new Vector3(.493f, .482f, .251f), mottling);
            var crop = Vector3.Lerp(new Vector3(.185f, .354f, .127f), new Vector3(.645f, .684f, .285f), field);
            green = Vector3.Lerp(green, crop * (.86f + .28f * mottling), cultivation);
            float dry = Heath(x, y, z);
            var heath = Vector3.Lerp(new Vector3(.365f, .352f, .165f), new Vector3(.624f, .42f, .216f), mottling);
            float grade = Sqrt(dx * dx + dz * dz);
            float bare = Exposure(x, y, z, grade);
            float woods = x > -250 && x < 820 ? Woodland(x, y, z, x - shore[j]) : 0;
            var pigment = Vector3.Lerp(green, heath, dry);
            pigment *= (1 - .28f * shelter) * (1 - .36f * woods);
            if (cultivation > 0) pigment *= 1 - .49f * (1 - Smooth(.7f, 4.5f, ToWall(x, z))) * cultivation;
            return new ValleyVertex(new Vector3(x, y, z), n, pigment, 0,
                new Vector3(z - trail[i], dry, -bare));
        }

        public void Terrain(int tile, ValleyMesh mesh)
        {
            mesh.Clear();
            int x0 = tile % TilesX * Span, z0 = tile / TilesX * Span;
            int x1 = Math.Min(x0 + Span, Width - 1), z1 = Math.Min(z0 + Span, Height - 1);
            for (int j = z0; j <= z1; j++)
            for (int i = x0; i <= x1; i++) mesh.Vertices.Add(GroundVertex(i, j));
            mesh.Grid(x1 - x0 + 1, z1 - z0 + 1);
        }

        public void Lake(ValleyMesh mesh)
        {
            mesh.Clear();
            int[] vertices = new int[heights.Length];
            int Corner(int i, int j)
            {
                int k = j * Width + i;
                if (vertices[k] != 0) return vertices[k] - 1;
                mesh.Vertices.Add(new ValleyVertex(new Vector3(X[i], 0, Z[j]), Vector3.UnitY,
                    Vector3.One, 0, new Vector3(0, 0, -heights[k])));
                vertices[k] = mesh.Vertices.Count;
                return vertices[k] - 1;
            }
            for (int j = 0; j < Height - 1; j++)
            for (int i = 0; i < Width - 1; i++)
            {
                int k = j * Width + i;
                if (heights[k] >= 0 && heights[k + 1] >= 0 && heights[k + Width] >= 0 &&
                    heights[k + Width + 1] >= 0) continue;
                mesh.Quad(Corner(i, j), Corner(i, j + 1), Corner(i + 1, j), Corner(i + 1, j + 1));
            }
        }

        // Orthographic height and shade of the actual shoreline and hills.
        // Square-root encoding preserves low relief at the water line.
        public uint[] ReflectionMap()
        {
            const int size = 512;
            uint Encode(float y) => (uint)(255 * Sqrt(Clamp(y / 2048)) + .5f);
            var result = new uint[size * size];
            for (int j = 0; j < size; j++)
            for (int i = 0; i < size; i++)
            {
                float x = (i - 255.5f) * 16, z = (j - 255.5f) * 20;
                float h = Sample(x, z, out float dx, out float dz);
                float tone = .42f + .19f * dx - .11f * dz + .18f * S(x / 127, z / 117, 86);
                result[j * size + i] = Encode(h) | (uint)(255 * Clamp(tone)) << 8;
            }
            foreach (var site in Census)
            {
                if (site.Kind >= Species.Hazel) continue;
                int i = (int)Floor(256 + site.Root.X / 16), j = (int)Floor(256 + site.Root.Z / 20);
                if (i < 0 || j < 0 || i >= size || j >= size) continue;
                int k = j * size + i;
                result[k] = (result[k] & 0xffffu) | Math.Max(result[k] >> 16, Encode(site.Root.Y + site.Size)) << 16;
            }
            return result;
        }

        float Woodland(float x, float y, float z, float edge)
        {
            if (y < 1 || y > 180) return 0;
            float lower = 1 - Smooth(9, 41, Abs(edge - (26 + 15 * Sin(.012f * z))));
            // Birch thrives on sheltered spurs, leaving exposed sections
            // bare. The shore should read as a series of small copses.
            float island = Smooth(.32f, .72f, N(x / 92, z / 113, 411) + .19f * S(x / 32, z / 38, 413));
            lower *= Lerp(1, .06f + .93f * island, Smooth(114, 188, Abs(z)));
            float upper = 1 - Smooth(7, 33, Abs(x - (285 + 37 * Sin(.016f * z + phase))));
            float gully = Smooth(.59f, .84f, N(x / 91, z / 117, 152)) * Smooth(355, 458, x);
            gully *= Smooth(131, 204, Abs(z - 86));
            float shelter = (1 - Smooth(7, 34, Abs(x - (394 + 12 * Sin(.052f * z + phase))))) *
                (1 - Smooth(103, 265, Abs(z - 71)));
            float mass = Max(Max(lower, shelter), Max(upper, gully)) * (.33f + .77f * N(x / 51, z / 35, 155));
            return Clamp(mass) * Smooth(1, 2, y) * (1 - Smooth(84, 172, y));
        }

        public ValleyLandscape.Site RootSite(Vector3 p)
        {
            int j = Along.Index(p.Z);
            float edge = p.X - Lerp(shore[j], shore[j + 1], (p.Z - Z[j]) / (Z[j + 1] - Z[j]));
            return new ValleyLandscape.Site
            {
                Wetness = 1 - Smooth(1, 105, p.Y),
                Shade = Woodland(p.X, p.Y, p.Z, edge) * .62f
            };
        }

        void Add(Plant p)
        {
            Census.Add(p);
            var tile = ((int)Floor(p.Root.X / 144), (int)Floor(p.Root.Z / 144));
            if (!Stands.TryGetValue(tile, out var list)) Stands.Add(tile, list = new List<Plant>());
            list.Add(p);
            if (p.Kind == Species.Fern) FernCount++;
            else if (p.Kind >= Species.Hazel) ShrubCount++;
        }

        void Populate()
        {
            var rng = new GroveRandom(key ^ 0xa5445811u);
            for (float z0 = -678; z0 < 2030; z0 += 8)
            for (float x0 = -195; x0 < 734; x0 += 8)
            {
                float x = x0 + rng.Range(-3.8f, 3.8f), z = z0 + rng.Range(-3.8f, 3.8f);
                float y = Sample(x, z, out float dx, out float dz);
                if (y < 1.2f || y > 180 || dx * dx + dz * dz > .355f ||
                    (x > 0 && Abs(z - TrailZ(x)) < 6) || (x < 26 && Abs(z) < 29)) continue;
                int j = Along.Index(z);
                float edge = x - Lerp(shore[j], shore[j + 1], (z - Z[j]) / (Z[j + 1] - Z[j]));
                if (rng.Unit() > Woodland(x, y, z, edge) * (Abs(z) < 620 ? .67f : .37f)) continue;
                bool young = rng.Unit() < .25f;
                var kind = rng.Unit() < .48f ? Species.Birch : y < 5 && rng.Unit() < .12f ? Species.Willow :
                    rng.Unit() < .23f ? Species.Pine : Species.Oak;
                float size = young ? rng.Range(4.1f, 8.7f) : rng.Range(8, 14.7f);
                var p = new Vector3(x, y, z);
                Add(new Plant(p, size, rng.Next(), kind, young ? Growth.Young : Growth.Mature));
                if (Abs(z) > 610 || rng.Unit() > .34f) continue;
                p.X += rng.Range(-4, 4);
                p.Z += rng.Range(-4, 4);
                p.Y = Elevation(p.X, p.Z);
                if (p.Y > .68f) Add(new Plant(p, rng.Range(.8f, 2.9f), rng.Next(), Species.Hazel, Growth.Mature));
            }
            var saplings = new GroveRandom(key ^ 0x74f6e4ba);
            int mature = Census.Count;
            for (int i = 0; i < mature; i++)
            {
                var p = Census[i];
                if (p.Kind >= Species.Hazel || Abs(p.Root.Z) < 158 || p.Root.X - shore[Along.Index(p.Root.Z)] > 64)
                    continue;
                int neighbors = (int)saplings.Range(1, 5);
                for (int j = 0; j < neighbors; j++)
                {
                    float x = p.Root.X + saplings.Range(-17, 21), z = p.Root.Z + saplings.Range(-16, 16);
                    float y = Elevation(x, z);
                    if (y < .7f || y > 10) continue;
                    float height = p.Size * saplings.Range(.38f, 1.24f);
                    Add(new Plant(new Vector3(x, y, z), height, saplings.Next(), Species.Birch,
                        height < 8 ? Growth.Young : Growth.Mature));
                }
            }
            // Young birch and hazel thickets break the tree line near the strand.
            for (int i = 0; i < 160; i++)
            {
                float z = rng.Range(-124, 376);
                int k = Along.Index(z);
                float x = shore[k] + rng.Range(10, 38);
                float y = Elevation(x, z);
                if (y < .62f || Abs(z - TrailZ(x)) < 6 || Abs(z) < 18) continue;
                Add(new Plant(new Vector3(x, y, z), rng.Range(.84f, 2.8f), rng.Next(), Species.Hazel, Growth.Young));
            }
            // Wind-dried bracken runs through the grass in irregular colonies.
            for (int group = 0; group < 3990; group++)
            {
                float x0 = group < 1660 ? rng.Range(390, 1190) : rng.Range(681, 893);
                float z0 = TrailZ(x0) + (group < 1660 ? rng.Range(-61, 78) : rng.Range(-11, 28));
                for (int plant = 0; plant < 6; plant++)
                {
                    float x = x0 + rng.Range(-5, 5), z = z0 + rng.Range(-5, 5);
                    float y = Sample(x, z, out float dx, out float dz);
                    if (Abs(z - TrailZ(x)) < 1.13f) continue;
                    if (Cover(x, y, z, dx, dz, out float dry, out _) < .29f || rng.Unit() >= dry * .87f) continue;
                    Add(new Plant(new Vector3(x, y, z), rng.Range(.38f, .88f), rng.Next(), Species.Fern, Growth.Mature));
                }
            }
        }
    }
}
