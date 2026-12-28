using System;
using System.Numerics;
using static GrassEngine.ValleyMath;

namespace GrassEngine
{
    // Groups of trees on the foothills have a fixed orientation towards the playable
    // valley. They never turn to follow the viewer or switch to another representation.
    internal static class ValleyWoods
    {
        public const int Size = 128, Groups = 4, MaxStands = 3560;
        public static readonly uint[] Canopy = Grow();

        static uint[] Grow()
        {
            var pixels = new uint[Size * Size * Groups];
            var rng = new GroveRandom(191624);
            for (int block = 0; block < Groups; block++)
            {
                int trees = 3 + block % 3;
                for (int layer = 0; layer < 2; layer++)
                for (int i = 0; i < trees; i++)
                {
                    float centre = (0.5f + i + rng.Range(-0.29f, 0.29f)) * (Size - 16) / trees + 8;
                    float top = rng.Range(70, 124) - 19 * layer;
                    float extent = rng.Range(12, 20);
                    float lean = rng.Range(-4, 4);
                    float exposure = rng.Range(0.71f, 1.21f);
                    int tiers = (int)rng.Range(8, 18);
                    for (int y = 0; y < top; y++)
                    {
                        float t = y / top;
                        int cx = (int)(centre + lean * t);
                        float width = extent * Smooth(0.06f, 0.28f, t) * MathF.Sqrt(1 - t * t) *
                            (0.21f + 0.79f * Smooth(1, 0.29f, t));
                        float branch = t * tiers + 0.24f * rng.Unit();
                        int a = Math.Max(2, cx - (int)width), b = Math.Min(Size - 3, cx + (int)width);
                        for (int x = a; x <= b; x++)
                        {
                            float side = (x - cx) / Math.Max(1, width);
                            float whorl = branch + 0.91f * Math.Abs(side) + rng.Range(-0.25f, 0.23f);
                            float q = whorl - MathF.Floor(whorl);
                            if (x != cx && Math.Abs(side) > 0.49f + 0.45f * q + rng.Range(-0.36f, 0.16f)) continue;
                            float light = exposure * (0.08f + 0.49f * t + 0.34f * q + rng.Range(-0.18f, 0.16f));
                            uint Encode(float value) => (uint)(255 * Clamp(value));
                            pixels[Size * (Groups * y + block) + x] = Encode(light) | Encode(0.5f + 0.5f * side) << 8 |
                                Encode(0.41f * q + 0.39f * t + 0.2f * rng.Unit()) << 16 | 0xff000000;
                        }
                    }
                }
            }
            return pixels;
        }

        public static float Density(ValleyClimate climate) => climate switch
        {
            ValleyClimate.LowlandFen => 0,
            ValleyClimate.ChalkDowns => 0,
            ValleyClimate.PineHighlands => 1,
            ValleyClimate.RedGorge => 0.27f,
            ValleyClimate.SunnyMeadow => 0.43f,
            _ => 0.78f
        };

        // Anchor both sides to actual inter-ring edges. Plant the bases below the
        // lowest intervening sample, even where a gully cuts across the stand.
        public static void Scatter(ValleyLandscape map, ValleyMesh rock, ValleyMesh trees, int start, int end,
            int stride)
        {
            trees.Clear();
            float density = Density(map.Climate);
            if (density == 0) return;
            var random = new GroveRandom((uint)map.Seed ^ 376251u);
            for (int index = start; index < end; index++)
            {
                var v = rock.Vertices[index];
                Vector3 p = v.Position;
                float chance = (0.10f + 0.73f * v.Data.Z) *
                    Lerp(0.42f, 1, Smooth(185, 812, p.Length())) * density;
                if (Math.Abs(p.X) < 40 && Math.Abs(p.Z) < 192) chance = Math.Max(chance, 0.69f * density);
                if (random.Unit() > chance || v.Normal.Y < 0.76f) continue;
                int along = (index - start) % stride;
                float fraction = random.Unit();
                Vector3 At(int k)
                {
                    int id = index - along + (along + stride + k) % stride;
                    return Vector3.Lerp(rock.Vertices[id].Position, rock.Vertices[id + stride].Position, fraction);
                }
                p = At(0);
                if (Math.Abs(p.X) < 246 && Math.Abs(p.Z) < 246 && p.Y <= map.Water(p.Z) + 1.4f) continue;
                float height = random.Range(14, 25) * (0.84f + 0.26f * v.Data.Z);
                float step = Vector3.Distance(At(1), p);
                int span = Math.Clamp((int)MathF.Round(height * random.Range(0.81f, 1.42f) / step), 1, 22);
                int first = -(span / 2);
                var left = At(first);
                var right = At(first + span);
                float depth = 0;
                for (int k = 1; k < span; k++)
                    depth = Math.Max(depth, Lerp(left.Y, right.Y, (float)k / span) - At(first + k).Y);
                if (depth > height * 0.37f || Math.Abs(left.Y - right.Y) > height * 0.52f) continue;
                float sink = depth + height * 0.21f;
                left.Y -= sink;
                right.Y -= sink;
                Vector3 inward = Vector3.Normalize(new Vector3(-p.X, 0, -p.Z));
                var normal = Vector3.Normalize(inward + Vector3.UnitY * 1.04f);
                float tint = random.Unit();
                Vector3 color = Vector3.Lerp(new Vector3(0.087f, 0.177f, 0.145f), new Vector3(0.192f, 0.263f, 0.119f), tint);
                float tile = (int)(random.Unit() * Groups);
                int id = trees.Vertices.Count;
                void Corner(Vector3 point, float x, float y) => trees.Vertices.Add(new ValleyVertex(
                    point, normal, color, 9, new Vector3((tile + x) / Groups, y, 0)));
                // The perimeter order runs right to left in the valley's view.
                Corner(right, 0, 0);
                Corner(right + Vector3.UnitY * height, 0, 1);
                Corner(left, 1, 0);
                Corner(left + Vector3.UnitY * height, 1, 1);
                trees.Quad(id, id + 1, id + 2, id + 3);
                if (trees.Vertices.Count >= MaxStands * 4) break;
            }
        }
    }
}
