using System;
using System.Numerics;
using static GrassEngine.ValleyMath;

namespace GrassEngine
{
    // Eight families across, four seeded arrangements down. Pixel channels store lightness,
    // leaf age, a per-leaf shedding threshold and coverage. No source images or readbacks.
    internal sealed class ValleyAtlas
    {
        public const int Width = 2048, Height = 1024;
        public const int NoiseEdge = 256;
        const int Tile = Height / 4;
        public readonly uint[] Pixels = new uint[Width * Height];
        public readonly byte[] Noise = new byte[NoiseEdge * NoiseEdge];
        GroveRandom random;
        int column, row;
        Species species;

        public ValleyAtlas(int seed, bool highlands = false)
        {
            random = new GroveRandom((uint)seed ^ 0xea4b730du);
            for (int i = 0; i < Noise.Length; i++) Noise[i] = (byte)(random.Next() >> 24);
            for (row = 0; row < 4; row++)
            for (column = 0; column < 8; column++)
            {
                species = column == 7 ? Species.Fern : (Species)column;
                if (highlands && species == Species.Fern) Bracken();
                else Sprig(highlands);
            }
        }

        // Compound, tapering pinnae with gaps between the leaflets. Four
        // independent arrangements fit the existing fern atlas column.
        void Bracken()
        {
            float bend = random.Range(-19, 19);
            Vector2 Joint(float t) => new Vector2(128 + bend * MathF.Sin(t * 4.3f), 4 + 234 * t);
            var stem = Joint(0);
            for (int j = 0; j < 13; j++)
            {
                float t = .106f + j * .069f;
                var start = Joint(t);
                Stroke(stem, start, 2.85f - 1.88f * t, false);
                stem = start;
                for (int side = -1; side <= 1; side += 2)
                {
                    var a = start + Vector2.UnitY * side * 2;
                    float length = random.Range(86, 108) * (1 - .91f * t * t);
                    var b = a + new Vector2(side * length, length * random.Range(.22f, .54f));
                    Stroke(a, b, 1.44f, false);
                    int count = Math.Max(3, (int)(length * .168f));
                    for (int k = 0; k < count; k++)
                    {
                        float f = (k + .5f) / count;
                        var root = Vector2.Lerp(a, b, f);
                        float size = (1 - .49f * t - .29f * f) * random.Range(8.7f, 12.4f);
                        Stroke(root, root + size * new Vector2(.16f * side, 1), 2.46f, true);
                        Stroke(root, root + size * new Vector2(.79f * side, -.56f), 2.82f, true);
                    }
                    Stroke(b, b + new Vector2(7 * side, 2), 2.1f, true);
                }
            }
            Stroke(stem, Joint(1), 2.4f, true);
        }

        void Sprig(bool highlands)
        {
            bool fir = species == Species.Spruce || species == Species.Larch || species == Species.Pine;
            bool fern = species == Species.Fern;
            bool willow = species == Species.Willow;
            float bend = random.Range(-17, 17);
            Vector2 Stem(float t) => new Vector2(128 + bend * MathF.Sin(t * 4.9f), 3 + 221 * t);

            int levels = fir ? 14 : fern ? 17 : willow ? 9 : 11;
            Vector2 last = Stem(0);
            for (int i = 0; i < levels; i++)
            {
                float t = (i + 0.38f) / levels;
                Vector2 joint = Stem(t);
                Stroke(last, joint, Lerp(2.8f, 0.95f, t), false);
                last = joint;
                for (int sign = -1; sign <= 1; sign += 2)
                {
                    float span = (1 - t * t) * random.Range(74, 101) * (fern ? 0.78f : 1);
                    float rise = random.Range(26, 55) * (1 - t * 0.53f);
                    Vector2 end = joint + new Vector2(sign * span, rise);
                    end.X = Math.Min(229, Math.Max(27, end.X));
                    Vector2 direction = Vector2.Normalize(end - joint);
                    Vector2 perpendicular = new Vector2(-direction.Y, direction.X);
                    Stroke(joint, end, fir ? 1.55f : 1.15f, false);
                    int leaves = Math.Max(2, (int)((end - joint).Length() / (fir || fern ? 4.4f : 10.5f)));
                    for (int k = 0; k < leaves; k++)
                    for (int side = -1; side <= 1; side += 2)
                    {
                        float u = (k + random.Range(0.11f, 0.87f)) / leaves;
                        Vector2 start = Vector2.Lerp(joint, end, u);
                        Vector2 dir = direction + perpendicular * side * random.Range(0.72f, 2.46f);
                        if (willow) dir.Y += 2.65f;
                        float length = fern ? random.Range(5, 9) : fir ? random.Range(10, 19) : willow ? random.Range(19, 32) :
                            random.Range(13, 23);
                        if (species == Species.Pine) length *= 1.46f;
                        if (species == Species.Larch) length *= 0.72f;
                        float width = fir ? 1.9f : fern ? 2.63f : willow ? 3.8f : species == Species.Oak ? 7.6f : 6.2f;
                        if (highlands) { length *= .84f; width *= .72f; }
                        Stroke(start, start + Vector2.Normalize(dir) * length, width, true);
                    }
                    Stroke(end - direction * 2, end + direction * 18, fir ? 2 : willow ? 4 : 7, true);
                }
            }
            Stroke(last, Stem(1), 1.0f, false);
            Stroke(Stem(1), Stem(1) + Vector2.UnitY * 20, fir ? 3 : 6, true);
        }

        void Stroke(Vector2 start, Vector2 end, float radius, bool leaf)
        {
            Vector2 d = end - start;
            float length = d.Length(), inverse = 1 / length;
            Vector2 axis = d * inverse;
            int x0 = Math.Max(4, (int)(Math.Min(start.X, end.X) - radius - 1));
            int x1 = Math.Min(Tile - 5, (int)(Math.Max(start.X, end.X) + radius + 1));
            int y0 = Math.Max(2, (int)(Math.Min(start.Y, end.Y) - radius - 1));
            int y1 = Math.Min(Tile - 5, (int)(Math.Max(start.Y, end.Y) + radius + 1));
            float value = leaf ? random.Range(0.56f, 0.87f) : 0.31f;
            float age = random.Unit(), fall = leaf ? random.Unit() : 1;
            uint traits = (uint)(age * 255) << 8 | (uint)(fall * 255) << 16 | 0xff000000u;
            for (int j = y0; j <= y1; j++)
            for (int i = x0; i <= x1; i++)
            {
                float u = i - start.X, v = j - start.Y;
                float t = (u * axis.X + v * axis.Y) * inverse;
                if (t < 0 || t > 1) continue;
                float side = (v * axis.X - u * axis.Y) / radius;
                float profile = 1 - 0.65f * t;
                if (leaf)
                {
                    float wave = 4 * t * (1 - t);
                    profile = species switch
                    {
                        Species.Oak => MathF.Sqrt(wave) * (0.83f + 0.17f * MathF.Sin(29 * t + side)),
                        Species.Birch => (1 - Math.Abs(t - 0.42f) * 1.67f) * (0.96f + 0.04f * MathF.Sin(51 * t)),
                        Species.Spruce or Species.Pine or Species.Larch => 1 - 0.75f * t,
                        Species.Maple => MathF.Sqrt(wave) * (0.78f + 0.38f * MathF.Sin(15 * t)),
                        _ => wave * (1.15f - 0.49f * t)
                    };
                }
                if (Math.Abs(side) > profile) continue;
                float vein = Math.Abs(side) < 0.114f ? 0.14f : 0;
                float color = Clamp(value + 0.125f * side + 0.086f * t + vein);
                Pixels[column * Tile + i + (row * Tile + j) * Width] = traits | (uint)(color * 255);
            }
        }
    }
}
