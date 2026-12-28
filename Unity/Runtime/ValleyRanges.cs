using System;
using System.Numerics;
using static GrassEngine.ValleyMath;

namespace GrassEngine
{
    internal static partial class ValleyGeometry
    {
        // River mouths and land use the same samples until every wet border has closed.
        static readonly float[] Apron = { 0, 1.2f, 3.6f, 7.5f, 13, 21, 33, 50, 73, 101, 135 };

        // The observer stays in a 192 m square. Give the banks and the silhouette the
        // most samples, thin out the intervening slopes, and keep one topology in motion.
        enum Band { Apron, Hill, Face, Back, Divide, Beyond }

        readonly struct Ring
        {
            public readonly int Start, Count;
            public readonly Band Band;
            public readonly float T;
            public Ring(int start, int count, Band band, float t)
            {
                Start = start;
                Count = count;
                Band = band;
                T = t;
            }
        }

        static Ring[] RangeRings()
        {
            var rings = new System.Collections.Generic.List<Ring>();
            int offset = 0;
            void Add(Band band, int count, params float[] samples)
            {
                foreach (float t in samples)
                {
                    rings.Add(new Ring(offset, count, band, t));
                    offset += count;
                }
            }
            for (int i = 0; i < Apron.Length; i++)
                Add(Band.Apron, i < 2 ? Perimeter : i < 4 ? Perimeter / 2 : Perimeter / 4, i);
            Add(Band.Hill, 512, 268, 318, 377, 445, 530, 637, 760, 903, 1072, 1275, 1490, 1760, 2040, 2320);
            Add(Band.Face, 512, 0.11f, 0.21f, 0.31f, 0.40f, 0.49f, 0.57f, 0.64f, 0.70f, 0.75f, 0.80f);
            Add(Band.Face, 1024, 0.84f, 0.875f, 0.91f, 0.94f, 0.96f, 0.978f, 0.991f);
            Add(Band.Face, 2048, 1);
            Add(Band.Back, 1024, 0.11f);
            Add(Band.Back, 512, 0.42f, 0.82f, 1);
            Add(Band.Divide, 512, 0.18f, 0.35f, 0.53f, 0.67f);
            Add(Band.Divide, 1024, 0.77f, 0.87f, 0.94f, 0.975f);
            Add(Band.Divide, 2048, 1);
            Add(Band.Beyond, 1024, 0.39f);
            Add(Band.Beyond, 512, 1);
            return rings.ToArray();
        }
        static readonly Ring[] Ranges = RangeRings();

        // One cross-section, from a point on the original square to the far divide.
        // Angles follow that point's bearing. The two crests wander independently in
        // depth so the same range has real parallax when seen from another bank.
        readonly struct Bearing
        {
            public readonly Vector2 Unit;
            public readonly float Turn, Squareness, Front, Rear, Opening, Foot, FaceTilt, RearTilt;

            public Bearing(ValleyLandscape map, Vector3 border, float head)
            {
                Vector2 ray = new Vector2(border.X, border.Z);
                Squareness = ray.Length() / ValleyLandscape.Half;
                Unit = Vector2.Normalize(ray);
                const float turns = 1 / (2 * MathF.PI);
                Turn = (MathF.Atan2(Unit.X, Unit.Y) - head) * turns;
                float Fold(float scale, uint key) => map.Noise(ray.X * scale, ray.Y * scale, key) - 0.5f;
                Front = 6100 + 1550 * Fold(0.022f, 493) + 580 * Fold(0.087f, 494);
                Rear = 10400 + 2240 * Fold(0.037f, 495) + 740 * Fold(0.089f, 496);
                Opening = Smooth(0.08f, 0.59f, MathF.Abs(Unit.X + 0.27f * Fold(0.03f, 497)));
                Foot = Hill(map, Unit * Toe, Toe, Opening);
                FaceTilt = map.Noise(Unit.X * 4, Unit.Y * 4, 573) - 0.5f;
                RearTilt = map.Noise(Unit.X * 4, Unit.Y * 4, 593) - 0.5f;
            }
        }

        static float Uplift(ValleyClimate climate) => climate switch
        {
            ValleyClimate.PineHighlands => 1,
            ValleyClimate.MixedForest => 0.81f,
            ValleyClimate.SunnyMeadow => 0.62f,
            ValleyClimate.WetGlen => 0.76f,
            ValleyClimate.ChalkDowns => 0.245f,
            ValleyClimate.LowlandFen => 0.102f,
            ValleyClimate.FireRegrowth => 0.94f,
            _ => 0.82f
        };

        // Linear spines meet at a pass with unequal shoulders. A second, displaced
        // family of shorter spurs breaks up their flanks. All indices wrap at one turn.
        static float Crest(float turn, int count, uint seed, bool main)
        {
            float key = turn * count;
            int left = (int)MathF.Floor(key);
            float u = key - left;
            left = (left % count + count) % count;
            uint id = unchecked((uint)left + seed);
            float Unit(uint k) => (GroveRandom.Mix(k) >> 8) * (1f / 16777216f);
            float saddle = 0.135f + 0.073f * Unit(id ^ 7381);
            float pass = 0.24f + 0.52f * Unit(id ^ 313);
            int horn = u < pass ? left : (left + 1) % count;
            float t = u < pass ? 1 - u / pass : (u - pass) / (1 - pass);
            float summit = main && horn == 0 ? 0.375f : 0.194f + 0.168f * Unit(seed + (uint)horn);
            return Lerp(saddle, summit, t * (0.61f + t * 0.39f));
        }

        static float Hill(ValleyLandscape map, Vector2 p, float radius, float opening)
        {
            float n = map.Noise(p.X * 0.0019f, p.Y * 0.0019f, 560);
            float ridge = 1 - Math.Abs(2 * map.Noise(p.X * 0.004f, p.Y * 0.004f, 561) - 1);
            float ripple = map.Noise(p.X * 0.012f, p.Y * 0.012f, 562);
            float first = Math.Abs(radius - (408 + 345 * n)) / 292;
            float second = Math.Abs(radius - (1030 + 638 * n)) / 615;
            float fold = Clamp(1 - Math.Min(first, second));
            return radius * (0.026f + 0.055f * n + 0.036f * ridge + 0.031f * ripple +
                fold * (0.053f + 0.136f * n)) * (0.42f + 0.58f * opening);
        }

        const float Toe = 2320;

        static Vector3 RangePoint(ValleyLandscape map, in Bearing b, in Ring row, float relief)
        {
            float t = row.T;
            if (row.Band == Band.Hill)
            {
                float radius = t * Lerp(b.Squareness, 1, Smooth(231, 655, t));
                Vector2 point = b.Unit * radius;
                float uplift = Lerp(Uplift(map.Climate), relief, Smooth(270, 1000, t));
                return new Vector3(point.X, uplift * Hill(map, point, t, b.Opening), point.Y);
            }
            const float trough = 7860, limit = 13400;
            bool rear = row.Band == Band.Divide || row.Band == Band.Beyond;
            bool back = row.Band == Band.Back || row.Band == Band.Beyond;
            float peak = rear ? b.Rear : b.Front;
            float radius1 = back ? Lerp(peak, rear ? limit : trough, t) : Lerp(rear ? trough : Toe, peak, t);
            Vector2 point1 = b.Unit * radius1;
            if (back) t = 1 - t;
            uint key = rear ? 590u : 570u;
            float Noise(float u, float v, uint salt) => map.Noise(u, v, key + salt) - 0.5f;
            float g = Noise(point1.X * 0.00069f, point1.Y * 0.00069f, 1);
            float cut = Noise(point1.X * 0.00168f, point1.Y * 0.00168f, 2);
            float warp = 0.011f * g + 0.004f * cut;
            float axis = b.Turn + warp + (rear ? 0.104f : 0);
            uint salt = GroveRandom.Mix((uint)map.Seed ^ key);
            float tilt = rear ? b.RearTilt : b.FaceTilt;
            float shear = (1 - t) * (0.122f * tilt + 0.046f * g);
            int peaks = rear ? 12 + (int)((uint)map.Seed % 4) : 8 + (int)((uint)map.Seed % 5);
            float main = Crest(axis + shear, peaks, salt, !rear);
            float spur = Crest(axis + 0.0115f - shear * 0.61f, rear ? 32 : 27, salt ^ 171, false);
            float rock = Noise(point1.X * 0.0047f, point1.Y * 0.0047f, 4);
            float teeth = Noise(point1.X * 0.011f, point1.Y * 0.011f, 5);
            Vector2 crest = b.Unit * (peak * 0.64f) + new Vector2(g * 151 + rock * 32, cut * 137);
            float grooves = Math.Abs(Noise(crest.X * 0.0028f + t * 1.42f, crest.Y * 0.0028f - t * 1.68f, 6));
            float ribs = Math.Abs(Noise(crest.X * 0.0086f - t * 2.7f, crest.Y * 0.0086f + t * 1.94f, 7));
            float rise = main + (spur - 0.21f) * 0.43f + 0.069f * g + 0.065f * cut +
                0.035f * rock + 0.018f * teeth - 0.077f * (grooves - 0.135f) - 0.053f * (ribs - 0.127f);
            // Keep the ridgelines sharp above rounded, glacially scalloped bowls.
            float hollow = Smooth(0.31f, 0.14f, spur) * Smooth(0.39f, 0.17f, main);
            float face = 0.83f + 0.36f * tilt;
            float profile = t * (face + (1 - face) * t) - hollow * t * (1 - t) * 0.84f;
            if (map.Climate == ValleyClimate.ChalkDowns || map.Climate == ValleyClimate.LowlandFen)
                rise = 0.11f + main * 0.33f + 0.11f * g;
            else if (t > 0.88f)
                rise += 0.012f * Smooth(0.88f, 1, t) * Noise(point1.X * 0.026f, point1.Y * 0.026f, 8);
            rise = Math.Max(0.065f, rise);
            float baseY = rear || back ? 725 : b.Foot;
            if (row.Band == Band.Beyond) baseY = 130;
            float height = Lerp(baseY, peak * rise * (rear ? 0.91f : 1), profile);
            // A second set of lower divides cuts across the main wall. Its isolated
            // buttresses and saddles interrupt long vertical faces above the trees.
            if (row.Band == Band.Face && t < 0.64f && map.Climate != ValleyClimate.LowlandFen &&
                map.Climate != ValleyClimate.ChalkDowns)
            {
                float crestT = 0.22f + 0.21f * g + 0.055f * cut;
                float foot = Clamp(t / crestT);
                float flank = Clamp((0.61f - t) / (0.61f - crestT));
                float shoulder = Clamp(0.54f - g * 0.87f + cut * 0.35f + rock * 0.24f - grooves * 0.59f);
                float bench = b.Foot + 123 + 397 * shoulder * (0.51f + 0.98f * shoulder);
                float edge = foot * flank;
                height = Math.Max(height, Lerp(b.Foot, bench, edge));
            }
            if (map.Climate == ValleyClimate.RedGorge)
            {
                // Resistive beds leave horizontal benches on the long inclines.
                float layer = height * 0.011f;
                float ledge = layer - MathF.Floor(layer);
                height += 42 * (Smooth(0.45f, 0.68f, ledge) - ledge);
            }
            return new Vector3(point1.X, height * relief, point1.Y);
        }

        // Survey the skyline from the valley and from above the trees. The
        // two slopes bound most views in the demo without a per-frame pass.
        const int Bearings = Perimeter / 2;
        const int CrestBudget = 49152;
        static Vector3 Unpack(uint c) => new Vector3(c & 255, (c >> 8) & 255, (c >> 16) & 255) / 255;

        static Vector2 AngularHeight(Vector3 p)
        {
            float inverse = 1 / MathF.Sqrt(p.X * p.X + p.Z * p.Z);
            return new Vector2(p.Y - 36, p.Y - 396) * inverse;
        }

        static ushort[] Sharpen(ValleyLandscape map, ValleyMesh mesh, Bearing[] rays, float relief,
            Vector3[] points, Vector2[] sky)
        {
            var splits = new ushort[mesh.Vertices.Count];
            for (int j = Apron.Length; j < Ranges.Length - 1; j++)
            {
                var row = Ranges[j];
                int stride = Perimeter / row.Count;
                if (stride == 1) continue;
                int step = stride / 2;
                // Subdivide when either end is close to the skyline. Far divides
                // span more metres per sample, so allow more room for hidden spurs.
                float margin = relief * (row.Band == Band.Divide ? 0.015f : 0.008f);
                bool previous = false;
                for (int k = 0; k <= row.Count; k++)
                {
                    int next = k == row.Count ? 0 : k;
                    var angle = AngularHeight(points[row.Start + next]);
                    var limit = sky[next * step];
                    bool close = angle.X >= limit.X - margin || angle.Y >= limit.Y - 0.004f * relief;
                    if (k > 0 && (previous || close))
                    {
                        int index = row.Start + k - 1;
                        if (mesh.Vertices.Count + stride - 1 > CrestBudget) return splits;
                        splits[index] = (ushort)mesh.Vertices.Count;
                        var a = mesh.Vertices[index];
                        var b = mesh.Vertices[row.Start + next];
                        Vector3 start = Unpack(a.Color), finish = Unpack(b.Color);
                        for (int m = 1; m < stride; m++)
                        {
                            var p = RangePoint(map, rays[(k - 1) * stride + m], row, relief);
                            float t = (float)m / stride;
                            var n = Vector3.Normalize(Vector3.Lerp(a.Normal, b.Normal, t));
                            var color = Vector3.Lerp(start, finish, t);
                            mesh.Vertices.Add(new ValleyVertex(p, n, color, 9, Vector3.Lerp(a.Data, b.Data, t)));
                        }
                    }
                    previous = close;
                }
            }
            return splits;
        }

        // Walk both edges in bearing order. Adjacent rows can opt into
        // finer sampling independently without leaving T-junctions.
        static void Bridge(ValleyMesh mesh, ushort[] splits, int a, int b, int stopA, int stopB,
            int strideA, int strideB)
        {
            int last = Math.Max(strideA, strideB);
            int Step(int start, int stop, int stride, int i)
            {
                if (i == last) return stop;
                int baseIndex = start + i / stride;
                int substep = i % stride;
                if (substep == 0) return baseIndex;
                int first = splits[baseIndex];
                return first == 0 ? -1 : first + substep - 1;
            }
            int u = a, v = b;
            for (int i = 1; i <= last; i++)
            {
                int x = Step(a, stopA, strideA, i);
                int y = Step(b, stopB, strideB, i);
                if (x >= 0)
                {
                    mesh.Indices.Add(u); mesh.Indices.Add(x); mesh.Indices.Add(v);
                    u = x;
                }
                if (y >= 0)
                {
                    mesh.Indices.Add(v); mesh.Indices.Add(u); mesh.Indices.Add(y);
                    v = y;
                }
            }
        }

        // Pair each short edge to a single long edge with three triangles.
        // The optional remap selects only the narrow strips under the river.
        static void Join(ValleyMesh mesh, in Ring inner, in Ring outer, int[] remap = null,
            int sector = 0, int sectors = 1, ushort[] splits = null)
        {
            int cells = Math.Min(inner.Count, outer.Count);
            int a = inner.Start, b = outer.Start;
            int da = inner.Count / cells, db = outer.Count / cells;
            for (int i = sector * cells / sectors, end = (sector + 1) * cells / sectors; i < end; i++)
            {
                int next = (i + 1) % cells;
                int i0 = a + da * i, i1 = a + da * next;
                int j0 = b + db * i, j1 = b + db * next;
                int mid = da > db ? i0 + 1 : j0 + 1;
                if (remap != null)
                {
                    i0 = remap[i0]; i1 = remap[i1]; j0 = remap[j0]; j1 = remap[j1];
                    if (i0 == 0 || i1 == 0 || j0 == 0 || j1 == 0) continue;
                    if (da != db && (mid = remap[mid]) == 0) continue;
                }
                if (splits != null && (splits[i0] != 0 || splits[j0] != 0 || (da != db && splits[mid] != 0)))
                {
                    Bridge(mesh, splits, i0, j0, i1, j1, Perimeter / inner.Count, Perimeter / outer.Count);
                }
                else if (da == db) mesh.Quad(i0, i1, j0, j1);
                else if (da > db)
                {
                    mesh.Quad(i0, mid, j0, j1);
                    mesh.Indices.Add(mid); mesh.Indices.Add(i1); mesh.Indices.Add(j1);
                }
                else
                {
                    mesh.Quad(i0, i1, j0, mid);
                    mesh.Indices.Add(mid); mesh.Indices.Add(i1); mesh.Indices.Add(j1);
                }
            }
        }

        static Vector3 Across(Vector3[] points, in Ring row, int i, int from)
        {
            int k = i * row.Count / from;
            if (from <= row.Count || (i & 1) == 0) return points[row.Start + k];
            return 0.5f * (points[row.Start + k] + points[row.Start + (k + 1) % row.Count]);
        }

        public static void Ridge(ValleyLandscape map, ValleyMesh output, float mountainRelief = 1,
            ValleyMesh woods = null)
            => BuildRanges(map, output, mountainRelief, woods, Ranges);

        static ushort[] BuildRanges(ValleyLandscape map, ValleyMesh output, float mountainRelief,
            ValleyMesh woods, Ring[] rows)
        {
            output.Clear();
            var last = rows[rows.Length - 1];
            int vertices = last.Start + last.Count;
            var points = new Vector3[vertices];
            var rays = new Bearing[Perimeter];
            var sky = rows == Ranges ? new Vector2[Bearings] : null;
            float head = MathF.Atan2(map.MainX(-32) - map.MainX(-53), 21);
            float scale = Clamp((mountainRelief - 0.5f) / 0.8f) * 0.8f + 0.5f;
            float relief = scale * Uplift(map.Climate);
            int capacity = rows == Ranges ? CrestBudget : vertices;
            if (output.Vertices.Capacity < capacity) output.Vertices.Capacity = capacity;
            int indices = 3 * (capacity * 2 - Perimeter - last.Count);
            if (output.Indices.Capacity < indices) output.Indices.Capacity = indices;
            for (int i = 0; i < Perimeter; i++)
            {
                var edge = Border(map, i);
                output.Vertices.Add(edge.Ground);
                rays[i] = new Bearing(map, edge.Ground.Position, head);
                for (int j = 0; j < Apron.Length; j++)
                {
                    int stride = Perimeter / rows[j].Count;
                    if (i % stride != 0) break;
                    points[rows[j].Start + i / stride] = Rim(map, i, j, edge);
                }
            }
            for (int j = Apron.Length; j < rows.Length; j++)
            {
                var row = rows[j];
                int stride = Perimeter / row.Count;
                for (int i = 0; i < row.Count; i++)
                {
                    int ray = i * stride;
                    var p = RangePoint(map, rays[ray], row, relief);
                    points[row.Start + i] = p;
                    if (sky != null && (ray & 1) == 0)
                        sky[ray / 2] = Vector2.Max(sky[ray / 2], AngularHeight(p));
                }
            }
            for (int j = 1; j < rows.Length; j++)
            {
                var row = rows[j];
                for (int i = 0; i < row.Count; i++)
                {
                    Vector3 p = points[row.Start + i];
                    Vector3 left = points[row.Start + (i + row.Count - 1) % row.Count];
                    Vector3 right = points[row.Start + (i + 1) % row.Count];
                    Vector3 lower = Across(points, rows[j - 1], i, row.Count);
                    Vector3 higher = j + 1 < rows.Length ? Across(points, rows[j + 1], i, row.Count) : p;
                    Vector3 tangent = right - left, outward = higher - lower;
                    Vector3 n = Vector3.Normalize(Vector3.Cross(tangent, outward));
                    float cave = Vector3.Dot(n, left + right + lower + higher - 4 * p) /
                        MathF.Sqrt(tangent.LengthSquared() + 0.16f * outward.LengthSquared());
                    float slope = Smooth(0.93f, 0.41f, n.Y);
                    // Carry each bank's soil, meadow cover and snow mask across
                    // the first 13 m. The shader blends into the hills over 18 m.
                    if (j < 5)
                    {
                        var edge = output.Vertices[i * (Perimeter / row.Count)];
                        output.Vertices.Add(new ValleyVertex(p, n, Unpack(edge.Color), 0,
                            new Vector3(cave, Clamp(edge.Data.Y), edge.Data.Z)));
                        continue;
                    }
                    float variation = map.Noise(p.X * 0.002f, p.Z * 0.002f, 26);
                    float timber = row.Band == Band.Hill || row.Band == Band.Apron ?
                        Smooth(0.19f, 0.76f, map.Noise(p.X * 0.0068f, p.Z * 0.0068f, 1940)) *
                        ValleyWoods.Density(map.Climate) : 0;
                    float high = Smooth(198, 854, p.Y + 318 * (variation - 0.5f));
                    float stone = Clamp(0.85f * slope + high);
                    var green = new Vector3(0.179f, 0.255f, 0.143f);
                    if (map.Climate == ValleyClimate.ChalkDowns) green *= new Vector3(1.84f, 1.29f, 0.97f);
                    var rock = map.Climate == ValleyClimate.RedGorge ? new Vector3(0.54f, 0.28f, 0.17f) :
                        new Vector3(0.418f, 0.392f, 0.358f);
                    var color = Vector3.Lerp(green, rock, stone);
                    color *= (0.82f + 0.34f * variation) * (1 - 0.27f * Clamp(cave));
                    output.Vertices.Add(new ValleyVertex(p, n, color, 9, new Vector3(cave, stone, timber)));
                }
            }
            var splits = rows == Ranges ? Sharpen(map, output, rays, relief, points, sky) : null;
            // Narrow strips keep shared vertices near each other in the index
            // buffer for post-transform cache reuse. One draw covers all strips.
            const int sectors = 128;
            for (int sector = 0; sector < sectors; sector++)
            for (int j = 1; j < rows.Length; j++)
                Join(output, rows[j - 1], rows[j], null, sector, sectors, splits);
            if (woods != null)
            {
                int lastHill = Apron.Length;
                while (rows[lastHill + 1].Band == Band.Hill) lastHill++;
                ValleyWoods.Scatter(map, output, woods, rows[5].Start, rows[lastHill].Start, rows[5].Count);
            }
            return splits;
        }
    }
}
