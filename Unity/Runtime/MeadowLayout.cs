using System;
using System.Runtime.InteropServices;

namespace GrassEngine
{
    // Pure C# baking. Both layouts below are read directly by GrassCull.compute.
    [StructLayout(LayoutKind.Sequential)]
    internal struct Tuft
    {
        public float X, Y, Z, Height;
        public float Cos, Sin, PackedSlope, Fertility;

        // Store two signed gradients as a 22-bit integer exactly representable by float.
        public static float EncodeSlope(float dx, float dz)
        {
            int Encode(float d) => 1023 + (int)Math.Round(d * 341.0);
            return Encode(dx) + 2048 * Encode(dz);
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct Patch
    {
        public float X, Y, Z, Radius;
    }

    // A cropped terrain sample window. Heights include one more row/column than holes.
    internal sealed class MeadowGround
    {
        readonly float[,] heights;
        readonly bool[,] surface;
        readonly bool triangles;
        readonly float x, y, z, stepX, stepZ, range;

        public MeadowGround(float[,] heights, bool[,] surface, float x, float y, float z,
            float stepX, float stepZ, float range, bool triangles = false)
        {
            this.triangles = triangles;
            this.heights = heights;
            this.surface = surface;
            this.x = x;
            this.y = y;
            this.z = z;
            this.stepX = stepX;
            this.stepZ = stepZ;
            this.range = range;
        }

        internal static float Triangle(float a, float b, float c, float d, float u, float v) =>
            u + v <= 1 ? a + (b - a) * u + (c - a) * v : d + (c - d) * (1 - u) + (b - d) * (1 - v);

        public bool Sample(float wx, float wz, out float wy, out float dx, out float dz)
        {
            wy = dx = dz = 0;
            float u = (wx - x) / stepX, v = (wz - z) / stepZ;
            if (u < 0 || v < 0 || u >= heights.GetLength(1) - 1 || v >= heights.GetLength(0) - 1)
                return false;

            int ix = (int)u, iz = (int)v;
            if (surface != null && !surface[iz, ix]) return false;
            float a = heights[iz, ix], b = heights[iz, ix + 1];
            float c = heights[iz + 1, ix], d = heights[iz + 1, ix + 1];
            float s = u - ix, t = v - iz;
            if (triangles)
            {
                // Valley meshes split each cell between (+x,0) and (0,+z).
                wy = y + range * Triangle(a, b, c, d, s, t);
                dx = range * (s + t <= 1 ? b - a : d - c) / stepX;
                dz = range * (s + t <= 1 ? c - a : d - b) / stepZ;
                return true;
            }
            float x0 = a + (b - a) * s, x1 = c + (d - c) * s;
            wy = y + range * (x0 + (x1 - x0) * t);
            dx = range * ((b - a) + (d - c - b + a) * t) / stepX;
            dz = range * (x1 - x0) / stepZ;
            return true;
        }
    }

    internal sealed class MeadowLayout
    {
        public const int Edge = 8;
        public const int MaxPatches = 16384;
        public const int BladesPerTuft = 12;
        public readonly Tuft[] Roots;
        public readonly Patch[] Patches;
        public readonly float Pitch;
        public readonly int LivingTufts;
        public readonly float MinX, MaxX, MinY, MaxY, MinZ, MaxZ;

        // Streaming fields reserve capacity once. The moving window supplies
        // live counts, bounds and the initial contents before the first draw.
        internal MeadowLayout(float pitch, int patches)
        {
            if (patches <= 0 || patches > MaxPatches) throw new ArgumentOutOfRangeException(nameof(patches));
            Pitch = pitch;
            Patches = new Patch[patches];
            Roots = new Tuft[patches * Edge * Edge];
        }

        public MeadowLayout(float originX, float originY, float originZ, float yawRadians,
            float width, float length, float rate, float height, int seed, float maxSlopeDegrees,
            MeadowGround ground = null, Func<float, float, float> mask = null)
        {
            if (!(width > 0 && length > 0 && rate > 0 && height > 0 &&
                  maxSlopeDegrees >= 0 && maxSlopeDegrees <= 70))
                throw new ArgumentOutOfRangeException(nameof(width), "Check dimensions, density and slope.");

            double nx = Math.Ceiling((double)width * rate), nz = Math.Ceiling((double)length * rate);
            if (Math.Ceiling(nx / Edge) * Math.Ceiling(nz / Edge) > MaxPatches)
                throw new ArgumentException("Field exceeds 16,384 patches. Reduce size or tufts per metre.");

            int cols = (int)nx, rows = (int)nz;
            int tilesX = (cols + Edge - 1) / Edge, tilesZ = (rows + Edge - 1) / Edge;
            Patches = new Patch[tilesX * tilesZ];
            Roots = new Tuft[Patches.Length * Edge * Edge];
            Pitch = Math.Min(width / cols, length / rows);
            float cs = (float)Math.Cos(yawRadians), sn = (float)Math.Sin(yawRadians);
            float slope = (float)Math.Tan(maxSlopeDegrees * Math.PI / 180.0);
            MinX = MinY = MinZ = float.PositiveInfinity;
            MaxX = MaxY = MaxZ = float.NegativeInfinity;

            for (int tile = 0; tile < Patches.Length; tile++)
            {
                float minX = float.PositiveInfinity, minY = minX, minZ = minX;
                float maxX = float.NegativeInfinity, maxY = maxX, maxZ = maxX;
                for (int lane = 0; lane < Edge * Edge; lane++)
                {
                    int ix = (tile % tilesX) * Edge + lane % Edge;
                    int iz = (tile / tilesX) * Edge + lane / Edge;
                    if (ix >= cols || iz >= rows) continue;

                    uint h = Hash((uint)seed ^ Hash((uint)ix) ^ Hash((uint)iz + 0x24d2e3u));
                    float u = (ix + 0.08f + 0.84f * Rand(h)) / cols;
                    float v = (iz + 0.08f + 0.84f * Rand(h + 1)) / rows;
                    if (mask != null && Rand(h + 2) >= mask(u, v)) continue;

                    float lx = (u - 0.5f) * width, lz = (v - 0.5f) * length;
                    float x = originX + cs * lx + sn * lz;
                    float z = originZ + cs * lz - sn * lx;
                    float y = originY, dx = 0, dz = 0;
                    if (ground != null && (!ground.Sample(x, z, out y, out dx, out dz) ||
                        dx * dx + dz * dz > slope * slope)) continue;

                    // Some mature stands grow tall and golden together. Keep small-scale tone noise
                    // independent of the cell jitter to avoid visible rows or repeated stripes.
                    float growth = Noise(lx * 0.24f, lz * 0.24f, (uint)seed);
                    float detail = Noise(lx * 1.11f, lz * 1.11f, (uint)seed ^ 0x9e3779b9u);
                    float stand = Noise(lx * 0.31f, lz * 0.31f, (uint)seed ^ 0x874dc31u);
                    stand = Math.Max(0, Math.Min(1, (stand - 0.62f) * 4.2f));
                    stand = stand * stand * (3 - 2 * stand);
                    float fertility = Math.Max(0, 0.64f * growth + 0.36f * detail - 0.48f * stand);
                    float angle = Rand(h + 3) * 6.2831853f;
                    Roots[tile * Edge * Edge + lane] = new Tuft
                    {
                        X = x, Y = y, Z = z,
                        Height = height * (0.52f + 0.52f * growth + 0.14f * detail +
                            0.21f * Rand(h + 4) + 0.31f * stand),
                        Cos = (float)Math.Cos(angle), Sin = (float)Math.Sin(angle),
                        PackedSlope = Tuft.EncodeSlope(dx, dz), Fertility = fertility
                    };
                    LivingTufts++;
                    minX = Math.Min(minX, x); minY = Math.Min(minY, y); minZ = Math.Min(minZ, z);
                    maxX = Math.Max(maxX, x); maxY = Math.Max(maxY, y); maxZ = Math.Max(maxZ, z);
                }

                if (minX > maxX)
                {
                    Patches[tile].Radius = -1;
                    continue;
                }
                MinX = Math.Min(MinX, minX); MinY = Math.Min(MinY, minY); MinZ = Math.Min(MinZ, minZ);
                MaxX = Math.Max(MaxX, maxX); MaxY = Math.Max(MaxY, maxY); MaxZ = Math.Max(MaxZ, maxZ);
                float sx = maxX - minX, sy = maxY - minY, sz = maxZ - minZ;
                Patches[tile] = new Patch
                {
                    X = 0.5f * (minX + maxX), Y = 0.5f * (minY + maxY), Z = 0.5f * (minZ + maxZ),
                    Radius = 0.5f * (float)Math.Sqrt(sx * sx + sy * sy + sz * sz)
                };
            }
        }

        static uint Hash(uint x)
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

        static float Rand(uint x) => (Hash(x) >> 8) * (1f / 16777216f);

        static float Noise(float x, float z, uint seed)
        {
            int a = (int)Math.Floor(x), b = (int)Math.Floor(z);
            float u = x - a, v = z - b;
            u *= u * (3 - 2 * u); v *= v * (3 - 2 * v);
            float Cell(int i, int j) => Rand(unchecked((uint)i * 0x51275a1bu + (uint)j * 0x73af47b9u + seed));
            float s = Cell(a, b), t = Cell(a, b + 1);
            return (s + u * (Cell(a + 1, b) - s)) * (1 - v) + (t + u * (Cell(a + 1, b + 1) - t)) * v;
        }
    }
}
