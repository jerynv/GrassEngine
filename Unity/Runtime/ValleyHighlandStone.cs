using System;
using System.Collections.Generic;
using System.Numerics;
using static GrassEngine.ValleyMath;
using static System.MathF;

namespace GrassEngine
{
    internal sealed partial class ValleyHighlands
    {
        // A slab has its own fracture plane, aligned with the next slab along
        // strike. Bury the lower edge to meet the actual local slope.
        void Slab(ValleyMesh mesh, ref GroveRandom rng, Vector3 p, float strike,
            float length, float width, float rise, float tilt, bool wall = false)
        {
            bool gravel = length < .37f;
            int count = wall ? 4 : 6;
            var a = new Vector3(Cos(strike), 0, Sin(strike));
            var b = new Vector3(-a.Z, 0, a.X);
            var color = Vector3.Lerp(new Vector3(.214f, .223f, .24f), new Vector3(.671f, .643f, .609f), rng.Unit());
            if (wall) color *= .61f;
            float cant = rng.Range(-.19f, .19f);
            float thickness = wall ? rise : rise + .69f * length;
            var top = p + new Vector3(0, rise, 0);
            Span<Vector3> ridge = stackalloc Vector3[6];
            Span<Vector3> baseRing = stackalloc Vector3[6];
            Span<Vector3> shoulder = stackalloc Vector3[6];
            for (int k = 0; k < count; k++)
            {
                float angle = 6.283185f * (k + .5f) / count;
                float x = wall ? (Cos(angle) < 0 ? -length : length) : Cos(angle) * length * rng.Range(.81f, 1.14f);
                float z = wall ? (Sin(angle) < 0 ? -width : width) : Sin(angle) * width * rng.Range(.8f, 1.12f);
                var offset = a * x + b * z;
                float slope = wall ? 0 : x * cant + z * tilt;
                float trim = wall ? 1 : gravel ? rng.Range(.38f, .76f) : rng.Range(.51f, .93f);
                ridge[k] = top + offset * trim + Vector3.UnitY * (slope - rise * rng.Range(.08f, .39f));
                shoulder[k] = p + offset * rng.Range(.84f, 1.13f) +
                    Vector3.UnitY * (rise * rng.Range(.05f, .47f) + .27f * slope) + b * (.2f * rise * tilt);
                baseRing[k] = p + offset * (wall ? 1.05f : gravel ? .96f : 1.31f) -
                    Vector3.UnitY * thickness + b * rise * tilt;
            }
            // Share the edge rings. The shader restores the flat fracture
            // normals from position derivatives, retaining the bevel normals
            // here for shadow bias and the camera's normals pass.
            int first = mesh.Vertices.Count;
            var cap = Vector3.Normalize(Vector3.UnitY - a * cant - b * tilt);
            var material = new Vector3(0, 0, -1);
            mesh.Vertices.Add(new ValleyVertex(top, cap, color, 1, material));
            for (int k = 0; k < count; k++)
            {
                int j = (k + 1) % count;
                var across = ridge[j] - ridge[(k + count - 1) % count];
                var facing = Vector3.Normalize(new Vector3(across.Z, 0, -across.X));
                var rim = Vector3.Normalize(cap + facing);
                mesh.Vertices.Add(new ValleyVertex(ridge[k], rim, color, 1, material));
                if (!wall) mesh.Vertices.Add(new ValleyVertex(shoulder[k], facing, color * .87f, 1, material));
                mesh.Vertices.Add(new ValleyVertex(baseRing[k], facing, color * .46f, 1, material));
                int step = wall ? 2 : 3;
                int i0 = first + 1 + k * step, i1 = first + 1 + j * step;
                mesh.Indices.Add(first); mesh.Indices.Add(i1); mesh.Indices.Add(i0);
                mesh.Quad(i0, i1, i0 + 1, i1 + 1);
                if (!wall) mesh.Quad(i0 + 1, i1 + 1, i0 + 2, i1 + 2);
            }
            StoneCount++;
        }

        // A low, jointed seam below the crest. Each ledge follows one
        // bedding angle and splits into narrower, shingled plates.
        void Crags(ValleyMesh mesh, ref GroveRandom rng)
        {
            for (int cluster = 0; cluster < 210; cluster++)
            {
                bool rim = cluster >= 137;
                float x0 = rim ? 1614 + (cluster - 137) * 3.75f : rng.Range(1510, 1900);
                float z0 = TrailZ(x0) + (rim ? 6.5f + 1.32f * Sin(.183f * x0 + phase) : rng.Range(8, 41));
                float strike = .84f + .13f * S(x0 / 74, z0 / 79, 55);
                float u = Cos(strike), v = Sin(strike);
                float size = rim ? rng.Range(1.25f, 2.77f) : rng.Range(.32f, 2.49f);
                float dip = rng.Range(.28f, .76f);
                for (int j = 0; j < 8; j++)
                {
                    float along = rng.Range(-.52f, .52f);
                    float depth = j * .337f;
                    float x = x0 + (along * u - depth * v) * size;
                    float z = z0 + (along * v + depth * u) * size;
                    float radius = size * rng.Range(.59f, 1.27f);
                    if (z - TrailZ(x) < 1.72f * radius + 1.8f) continue;
                    var p = new Vector3(x, Elevation(x, z), z);
                    Slab(mesh, ref rng, p, strike + rng.Range(-.12f, .12f), radius,
                        size * rng.Range(.15f, .28f), size * rng.Range(.56f, 1.11f), dip);
                }
            }
        }

        // Small openings at trail crossings keep the path clear. Gaps in
        // the headland wall also leave a way down to the water.
        void Enclosures(ValleyMesh mesh, ref GroveRandom rng)
        {
            for (int row = 0; row < 2; row++)
            for (int line = row == 0 ? -1 : -3; line < (row == 0 ? 4 : 10); line++)
            {
                var previous = Vector3.Zero;
                bool connected = false;
                for (float t = row == 0 ? -440 : -142; t < (row == 0 ? 1470 : 468); t += 2.25f)
                {
                    float x = row == 0 ? 64 + 96 * line - GrassLine(0, t) : t;
                    float z = row == 0 ? t : 45 + 128 * line - CrossLine(t, 0);
                    float y = Elevation(x, z);
                    if (y < 3.45f || y > 28 + 4 * Sin(z * .03f) || Abs(z - TrailZ(x)) < 2.87f ||
                        N(x / 15, z / 19, 59) < .081f)
                    {
                        connected = false;
                        continue;
                    }
                    var next = new Vector3(x, y, z);
                    if (connected)
                    {
                        var span = next - previous;
                        var p = (next + previous) * .5f;
                        Slab(mesh, ref rng, p, Atan2(span.Z, span.X), span.Length() * .515f,
                            rng.Range(.29f, .46f), rng.Range(1.0f, 1.27f), 0, true);
                    }
                    previous = next;
                    connected = true;
                }
            }
        }

        void Outcrops(ValleyMesh mesh, ref GroveRandom rng, float x, float z, float size, int blocks)
        {
            float strike = 1.18f + .23f * S(x / 98, z / 142, 90);
            float tilt = .54f + .16f * S(x / 79, z / 86, 91);
            for (int l = 0; l < blocks; l++)
            {
                float u = x + size * (l * .46f + rng.Range(-.19f, .19f));
                float v = z + size * (.48f * l + rng.Range(-1.8f, 1.8f));
                float radius = size * rng.Range(.38f, 1.24f);
                if (Abs(v - TrailZ(u)) < 2.8f * radius + 2) continue;
                float y = Elevation(u, v);
                if (y < 2.85f) continue;
                float h = radius * rng.Range(.28f, .68f);
                var p = new Vector3(u, y, v);
                Slab(mesh, ref rng, p, strike + rng.Range(-.17f, .17f), radius,
                    radius * rng.Range(.28f, .67f), h, tilt);
            }
        }

        public void Stone(ValleyMesh mesh)
        {
            mesh.Clear();
            StoneCount = 0;
            var rng = new GroveRandom(key ^ 0xd5d042u);
            Enclosures(mesh, ref rng);
            for (int i = 0; i < 1280; i++)
            {
                float x = rng.Range(559, 2010);
                float z = TrailZ(x) + rng.Range(-418, 561);
                float y = Sample(x, z, out float dx, out float dz);
                float grade = Sqrt(dx * dx + dz * dz);
                if (rng.Unit() > Exposure(x, y, z, grade) + .024f) continue;
                Outcrops(mesh, ref rng, x, z, rng.Range(1.8f, 9.5f), 7);
            }
            // Fallen fragments at the shoulders of the winding path.
            for (int i = 0; i < 1574; i++)
            {
                float x = rng.Range(287, 1940);
                float z = TrailZ(x) + rng.Range(-37, 47);
                Outcrops(mesh, ref rng, x, z, rng.Range(.093f, 1.35f), 2);
            }
            // Broken ledges beside the final traverse.
            for (int i = 0; i < 111; i++)
            {
                float x = rng.Range(1470, 1880);
                float z = TrailZ(x) + rng.Range(7, 28);
                Outcrops(mesh, ref rng, x, z, rng.Range(.66f, 3.4f), 5);
            }
            Crags(mesh, ref rng);
            for (int i = 0; i < 3420; i++)
            {
                float z = rng.Range(-35, 86);
                int j = Along.Index(z);
                float bank = Lerp(shore[j], shore[j + 1], (z - Z[j]) / (Z[j + 1] - Z[j]));
                float x = bank + rng.Range(-1.3f, i < 1690 ? 2.4f : 12);
                float y = Elevation(x, z);
                if (y > 1 || y < -.17f) continue;
                float r = rng.Range(.033f, .116f) * (rng.Unit() < .094f ? 2.45f : 1);
                Slab(mesh, ref rng, new Vector3(x, y, z), rng.Range(0, 6.28f), r, .72f * r, r * .49f, .08f);
            }
        }

        static void Fronds(ValleyMesh mesh, Plant plant)
        {
            var rng = new GroveRandom(plant.Seed);
            float angle = rng.Unit() * 6.283185f;
            var pigment = Vector3.Lerp(new Vector3(.313f, .208f, .094f),
                new Vector3(.719f, .472f, .261f), rng.Unit());
            for (int arm = 0; arm < 6; arm++)
            {
                angle += 2.4f;
                var dir = new Vector3(Cos(angle), 0, Sin(angle));
                var side = new Vector3(-dir.Z, 0, dir.X);
                float row = rng.Next() % 4;
                float height = plant.Size * rng.Range(.71f, 1.23f);
                var up = Vector3.UnitY * height;
                var normal = Vector3.Normalize(Vector3.UnitY + dir * .51f);
                var axis = dir * (height * rng.Range(.38f, .94f));
                var width = side * (height * rng.Range(.21f, .32f));
                var end = plant.Root + up * rng.Range(.4f, .88f) + axis;
                int k = mesh.Vertices.Count;
                for (int step = 0; step < 3; step++)
                {
                    var p = step == 0 ? plant.Root - .032f * Vector3.UnitY :
                        step == 1 ? plant.Root + .54f * up + .35f * axis : end;
                    var shade = pigment * (.53f + .238f * step);
                    for (int i = 0; i < 2; i++)
                    {
                        var uv = new Vector3((7f + i) * .125f, (row + .5f * step) * .25f, .017f * step);
                        mesh.Vertices.Add(new ValleyVertex(p + width * (i * 2 - 1), normal, shade, 17, uv));
                    }
                }
                mesh.Quad(k, k + 1, k + 2, k + 3);
                mesh.Quad(k + 2, k + 3, k + 4, k + 5);
            }
        }

        // Branching trees by the trail, crossed crown layers on the remote banks.
        public void Grove(ValleyGrove grove, List<Plant> plants)
        {
            grove.Clear();
            foreach (var p in plants)
            {
                if (p.Kind == Species.Fern)
                {
                    Fronds(grove.Leaves, p);
                    continue;
                }
                if (p.Kind >= Species.Hazel || Abs(p.Root.Z - TrailZ(p.Root.X)) < 69)
                {
                    grove.Grow(p);
                    continue;
                }
                var rng = new GroveRandom(p.Seed);
                float size = p.Size, radius = size * rng.Range(.22f, .315f);
                var bark = new Vector3(.188f, .176f, .116f);
                var leaves = Vector3.Lerp(new Vector3(.127f, .231f, .063f), new Vector3(.392f, .481f, .157f), rng.Unit());
                var center = p.Root + Vector3.UnitY * size * .66f;
                var up = Vector3.UnitY * size;
                bool needle = p.Kind == Species.Pine;
                if (needle) leaves *= new Vector3(.61f, .72f, .94f);
                for (int k = 0; k < 6; k++)
                {
                    float angle = k * 1.0471975f + (p.Seed % 100) * .071f;
                    var n = new Vector3(Cos(angle), 0, Sin(angle));
                    var side = new Vector3(-n.Z, 0, n.X);
                    if (k < 2)
                    {
                        int index = grove.Timber.Vertices.Count;
                        float spread = size * .018f;
                        for (int j = -1; j <= 1; j += 2)
                        {
                            grove.Timber.Vertices.Add(new ValleyVertex(p.Root + side * (j * spread) - .02f * up,
                                n, bark, 2, Vector3.Zero));
                            grove.Timber.Vertices.Add(new ValleyVertex(center + side * (j * spread * .36f),
                                n, bark, 2, Vector3.Zero));
                        }
                        grove.Timber.Quad(index, index + 1, index + 2, index + 3);
                    }
                    for (int layer = 0; layer < 3; layer++)
                    {
                        float reach = layer == 2 ? .37f : layer == 0 ? .52f : .72f;
                        var c = center + n * (radius * reach) + up * ((layer - 1) * .135f + rng.Range(-.048f, .048f));
                        var a = side * (radius * rng.Range(.74f, 1.13f));
                        var b = up * rng.Range(.147f, .223f) + n * (radius * rng.Range(-.54f, .23f));
                        var normal = Vector3.Normalize(n + Vector3.UnitY);
                        int start = grove.Leaves.Vertices.Count;
                        for (int corner = 0; corner < 4; corner++)
                        {
                            float u = corner % 2, v = corner / 2;
                            var q = c + a * (2 * u - 1) + b * (2 * v - 1);
                            grove.Leaves.Vertices.Add(new ValleyVertex(q, normal, leaves * (.67f + .4f * v),
                                4 + (int)p.Kind, new Vector3(((int)p.Kind + u) / 8, (layer + v) / 4, v * .075f)));
                        }
                        grove.Leaves.Quad(start, start + 1, start + 2, start + 3);
                    }
                }
            }
        }
    }
}
