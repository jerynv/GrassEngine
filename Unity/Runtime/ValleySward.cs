using System;
using System.Numerics;
using static GrassEngine.ValleyMath;
using static System.MathF;

namespace GrassEngine
{
    // Toroidal cache of 2x2 patch blocks. Roots have global integer addresses.
    // The same lane, wind history and blade geometry survive every overlap.
    internal sealed class ValleySward
    {
        public const int Block = 2;
        const int Edge = MeadowLayout.Edge, Lanes = Edge * Edge;
        public const float Distance = 56;
        public readonly MeadowLayout Layout;
        readonly ValleyHighlands land;
        readonly float blockSize, height, slope;
        readonly Vector3 origin;
        readonly int half, side;
        readonly int[] counts;
        int lastX, lastZ;
        bool ready;
        public int Count { get; private set; }
        public int Written { get; private set; }
        public bool KeepMotion { get; private set; }
        public Vector3 Low { get; private set; }
        public Vector3 High { get; private set; }

        public ValleySward(ValleyHighlands land, Vector3 origin, float rate, float height, float slopeDegrees)
        {
            this.land = land;
            this.origin = origin;
            this.height = height;
            slope = Tan(slopeDegrees * (PI / 180));
            blockSize = Edge * Block / rate;
            // Keep the hidden boundary beyond the culler including its radius.
            half = (int)Ceiling((Distance + 4) / blockSize);
            side = half * 2 + 1;
            counts = new int[side * side];
            Layout = new MeadowLayout(1 / rate, counts.Length * Block * Block);
        }

        // Invoked after the camera moves, before compute culling. Upload only
        // contiguous groups of dirty blocks. A teleport replaces all at once.
        public bool Move(float worldX, float worldZ, Action<MeadowLayout, int, int> upload = null)
        {
            int x = (int)Floor((worldX - origin.X) / blockSize);
            int z = (int)Floor((worldZ - origin.Z) / blockSize);
            Written = 0;
            // The same slot can describe two different visible roots after a
            // long jump. Discard history when the intervening gap might be
            // smaller than the combined draw radii, allowing for block phase.
            int shift = Math.Max(Math.Abs(x - lastX), Math.Abs(z - lastZ));
            KeepMotion = ready && (2 * half - shift) * blockSize >= 2 * Distance;
            if (ready && shift == 0) return false;
            int from = -1;
            int Wrap(int i) => (i % side + side) % side;
            for (int k = 0; k < counts.Length; k++)
            {
                int bx = x - half + Wrap(k % side - x + half);
                int bz = z - half + Wrap(k / side - z + half);
                if (ready && Abs(bx - lastX) <= half && Abs(bz - lastZ) <= half)
                {
                    Flush(k);
                    continue;
                }
                if (from < 0) from = k;
                Count -= counts[k];
                int living = 0;
                for (int dz = 0; dz < Block; dz++)
                for (int dx = 0; dx < Block; dx++)
                    living += Fill(k * Block * Block + dz * Block + dx, bx * Block + dx, bz * Block + dz);
                counts[k] = living;
                Count += living;
            }
            Flush(counts.Length);
            void Flush(int to)
            {
                if (from < 0) return;
                int n = (to - from) * Block * Block;
                Written += n;
                upload?.Invoke(Layout, from * Block * Block, n);
                from = -1;
            }
            lastX = x;
            lastZ = z;
            ready = true;
            Low = origin + new Vector3((x - half) * blockSize, 0, (z - half) * blockSize);
            High = origin + new Vector3((x + half + 1) * blockSize, 0, (z + half + 1) * blockSize);
            if (Count > 0)
            {
                float min = float.MaxValue, max = float.MinValue;
                foreach (var p in Layout.Patches)
                {
                    if (p.Radius < 0) continue;
                    min = Min(min, p.Y - p.Radius);
                    max = Max(max, p.Y + p.Radius);
                }
                Low = new Vector3(Low.X, min, Low.Z);
                High = new Vector3(High.X, max, High.Z);
            }
            return true;
        }

        int Fill(int index, int patchX, int patchZ)
        {
            int start = index * Lanes;
            Array.Clear(Layout.Roots, start, Lanes);
            int live = 0;
            var min = new Vector3(float.PositiveInfinity);
            var max = new Vector3(float.NegativeInfinity);
            uint seed = (uint)land.Seed;
            for (int lane = 0; lane < Lanes; lane++)
            {
                int ix = patchX * Edge + lane % Edge, iz = patchZ * Edge + lane / Edge;
                var random = new GroveRandom(unchecked(seed ^ (uint)ix * 0x7dbcc7b7u ^ (uint)iz * 0x35d0c96fu));
                float x = (ix + random.Range(.08f, .92f)) * Layout.Pitch;
                float z = (iz + random.Range(.08f, .92f)) * Layout.Pitch;
                if (!land.Contains(x, z)) continue;
                float y = land.Sample(x, z, out float dx, out float dz);
                if (y <= .28f || dx * dx + dz * dz > slope * slope) continue;
                float mask = land.Cover(x, y, z, dx, dz, out float dry, out _);
                if (random.Unit() >= mask) continue;
                float growth = Noise(x * .46f, z * .46f, seed);
                float angle = random.Unit() * 6.283185f;
                var p = origin + new Vector3(x, y, z);
                Layout.Roots[start + lane] = new Tuft
                {
                    X = p.X, Y = p.Y, Z = p.Z,
                    Height = height * (.19f + .65f * growth + random.Range(0, .31f) + .21f * dry),
                    Cos = Cos(angle), Sin = Sin(angle), PackedSlope = Tuft.EncodeSlope(dx, dz),
                    Fertility = Clamp(.466f + .38f * growth - .91f * dry + random.Range(-.28f, .28f))
                };
                live++;
                min = Vector3.Min(min, p);
                max = Vector3.Max(max, p);
            }
            var c = live > 0 ? (min + max) * .5f : Vector3.Zero;
            Layout.Patches[index] = new Patch
            {
                X = c.X, Y = c.Y, Z = c.Z, Radius = live > 0 ? (max - min).Length() * .5f : -1
            };
            return live;
        }
    }
}
