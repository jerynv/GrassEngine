using System;
using System.Numerics;
using static GrassEngine.ValleyMath;

namespace GrassEngine
{
    // Generate both LODs in one traversal. The distant mesh keeps primary scaffold branches
    // and a wider subset of the same leaf sprays, with no additional random draws.
    internal sealed class ValleyGrove
    {
        const float GoldenAngle = 2.39996323f;
        static readonly Vector3 Up = Vector3.UnitY;
        public readonly ValleyMesh Timber = new ValleyMesh(), Leaves = new ValleyMesh();
        public readonly ValleyMesh FarTimber = new ValleyMesh(), FarLeaves = new ValleyMesh();

        GroveRandom random;
        Plant plant;
        ValleyLandscape landscape;
        Vector3 bark, green, lean;
        float angle, height, girth;
        int barkKind;
        bool NeedleTree => plant.Kind == Species.Spruce || plant.Kind == Species.Pine || plant.Kind == Species.Larch;

        public void Build(ValleyLandscape map, int tile)
        {
            Clear();
            landscape = map;
            foreach (var site in map.Tileset[tile]) Grow(site);
            landscape = null;
        }

        public void Clear()
        {
            Timber.Clear(); Leaves.Clear();
            FarTimber.Clear(); FarLeaves.Clear();
        }

        static Vector3 Bearing(float a) => new Vector3(MathF.Cos(a), 0, MathF.Sin(a));

        public void Grow(Plant site)
        {
            plant = site;
            random = new GroveRandom(site.Seed);
            angle = random.Range(-3.14f, 3.14f);
            height = site.Size;
            if (site.Kind == Species.Rock)
            {
                Stone(Timber, 8, 4);
                if (height > 0.28f) Stone(FarTimber, 5, 3);
                return;
            }
            if (site.Kind == Species.Wildflowers || site.Kind == Species.Reeds)
            {
                Patch(site.Kind == Species.Reeds);
                return;
            }

            bool snag = site.Stage >= Growth.Snag;
            bool veteran = site.Stage == Growth.Veteran;
            float radius = site.Kind == Species.Oak || site.Kind == Species.Willow ? 0.027f :
                site.Kind == Species.Maple ? 0.021f : 0.014f;
            girth = height * radius * (veteran || snag ? 1.5f : site.Stage == Growth.Young ? 0.71f : 1);
            barkKind = site.Kind == Species.Birch && !snag ? 3 : 2;
            bark = snag ? new Vector3(0.49f, 0.44f, 0.36f) : barkKind == 3 ?
                new Vector3(0.80f, 0.79f, 0.70f) : new Vector3(0.335f, 0.254f, 0.171f);
            bark *= random.Range(0.82f, 1.15f);
            if (snag && landscape != null)
                bark = Vector3.Lerp(bark, new Vector3(0.061f, 0.052f, 0.044f), landscape.Burn(site.Root.X, site.Root.Z));
            if (site.Kind == Species.Pine) bark *= new Vector3(1.35f, 1.06f, 0.83f);
            if (site.Stage == Growth.Fallen)
            {
                Fallen();
                return;
            }
            lean = Bearing(angle) * height * random.Range(0.022f, veteran ? 0.135f : 0.075f);
            green = site.Kind switch
            {
                Species.Oak => new Vector3(0.31f, 0.46f, 0.125f),
                Species.Birch => new Vector3(0.44f, 0.58f, 0.185f),
                Species.Spruce => new Vector3(0.155f, 0.325f, 0.193f),
                Species.Willow => new Vector3(0.39f, 0.54f, 0.24f),
                Species.Pine => new Vector3(0.225f, 0.387f, 0.208f),
                Species.Maple => new Vector3(0.376f, 0.536f, 0.128f),
                Species.Larch => new Vector3(0.463f, 0.57f, 0.182f),
                Species.Fern => new Vector3(0.249f, 0.462f, 0.166f),
                Species.Dogwood => new Vector3(0.326f, 0.432f, 0.183f),
                _ => new Vector3(0.35f, 0.46f, 0.128f)
            };
            green *= random.Range(0.83f, 1.13f);

            if (site.Kind == Species.Fern) Fern();
            else if (site.Kind >= Species.Hazel) Bush();
            else
            {
                Trunk();
                if (NeedleTree) Conifer();
                else Deciduous();
            }
        }

        void Fallen()
        {
            Vector3 dir = Bearing(angle), side = Bearing(angle + MathF.PI * 0.5f);
            Vector3 Point(int j)
            {
                Vector3 p = plant.Root + dir * (height * (0.082f * j));
                p.Y = (landscape?.Elevation(p.X, p.Z) ?? plant.Root.Y) + girth * (0.64f - 0.063f * j);
                return p;
            }
            Vector3 start = Point(0);
            float radius = girth;
            for (int j = 1; j <= 6; j++)
            {
                Vector3 end = Point(j);
                float tip = girth * (1 - j * 0.087f);
                Branch(start, end, radius, tip, 10, 5);
                if (j != 6)
                {
                    Vector3 spur = (side * (j % 2 == 0 ? 1 : -1) + Up * random.Range(0.23f, 1.75f)) * girth;
                    Branch(end, end + spur * 1.76f, girth * 0.34f, girth * 0.091f, 5, 3);
                }
                start = end;
                radius = tip;
            }
            for (int j = 0; j < 6; j++)
            {
                Vector3 r = side * MathF.Cos(j * 1.0472f) + Up * MathF.Sin(j * 1.0472f);
                Branch(start + r * radius * 0.55f, start + r * radius + dir * random.Range(0.12f, 0.42f),
                    radius * 0.52f, 0.006f, 5, 0);
            }
            // End grain closes the two cut surfaces in both levels of detail.
            void Cap(ValleyMesh mesh, Vector3 centre, Vector3 axis, float size, int edges)
            {
                int first = mesh.Vertices.Count;
                void Vertex(Vector3 p) => mesh.Vertices.Add(new ValleyVertex(p, axis,
                    bark * new Vector3(1.32f, 1.12f, 0.95f), 2, Vector3.Zero));
                Vertex(centre);
                for (int i = 0; i < edges; i++)
                {
                    float t = i * 2 * MathF.PI / edges;
                    Vertex(centre + size * (side * MathF.Cos(t) + Vector3.Cross(axis, side) * MathF.Sin(t)));
                    mesh.Indices.Add(first); mesh.Indices.Add(first + i + 1);
                    mesh.Indices.Add(first + 1 + (i + 1) % edges);
                }
            }
            foreach (var mesh in new[] { Timber, FarTimber })
            {
                int edges = mesh == Timber ? 10 : 5;
                Cap(mesh, Point(0) - dir * girth * 0.34f, -dir, girth, edges);
                Cap(mesh, start + dir * radius * 0.28f, dir, radius, edges);
            }
        }

        Vector3 Axis(float t)
        {
            // Small progressive bends, strongest in veteran broadleaves and almost absent in spruce.
            float wave = (NeedleTree ? 0.004f : 0.015f) * height * MathF.Sin(t * 12);
            return plant.Root + Up * (height * t) + lean * (t * t) + Bearing(angle + 1.5f * t) * wave;
        }

        void Trunk()
        {
            bool snag = plant.Stage == Growth.Snag;
            float top = snag ? 0.78f : NeedleTree ? 0.99f :
                plant.Kind == Species.Birch ? 0.88f : plant.Kind == Species.Willow ? 0.63f : 0.74f;
            const int sections = 9;
            Vector3 a = plant.Root - Up * (0.13f + girth);
            float r0 = girth * 1.68f;
            for (int j = 1; j <= sections; j++)
            {
                float f = (float)j / sections;
                Vector3 b = Axis(f * top);
                float r1 = girth * (1.04f - (snag ? 0.73f : 1.015f) * f);
                Branch(a, b, r0, r1, 9, 5);
                a = b;
                r0 = r1;
            }
            for (int j = 0; j < 5; j++)
            {
                Vector3 dir = Bearing(angle + j * 1.256637f);
                Vector3 toe = plant.Root + girth * dir * random.Range(1.8f, 3.6f);
                toe.Y = (landscape?.Elevation(toe.X, toe.Z) ?? plant.Root.Y) - 0.57f * girth;
                Vector3 knee = Vector3.Lerp(Axis(0.07f), toe, 0.48f) - Up * girth * 0.32f;
                Branch(Axis(0.094f), knee, girth * 0.65f, girth * 0.37f, 5, 0);
                Branch(knee, toe, girth * 0.39f, girth * 0.115f, 4, 0);
                if (snag)
                    Branch(a + dir * r0 * 0.38f, a + dir * r0 +
                        Up * random.Range(0.1f, 0.52f), r0 * 0.72f, 0.005f, 4, 3);
            }
        }

        void Deciduous()
        {
            bool birch = plant.Kind == Species.Birch, willow = plant.Kind == Species.Willow;
            bool maple = plant.Kind == Species.Maple;
            bool snag = plant.Stage == Growth.Snag;
            bool veteran = plant.Stage == Growth.Veteran;
            int limbs = snag ? 8 : plant.Stage == Growth.Young ? 9 : birch ? 15 : 13;
            for (int i = 0; i < limbs; i++)
            {
                float t = (i + 0.5f) / limbs;
                float azimuth = angle + i * GoldenAngle + random.Range(-0.39f, 0.39f);
                Vector3 outwards = Bearing(azimuth);
                Vector3 side = Vector3.Cross(outwards, Up);
                float start = Lerp(veteran ? 0.18f : 0.285f, birch && !snag ? 0.84f : willow ? 0.59f : 0.71f, t);
                float reach = height * (birch ? 0.165f : maple ? 0.26f : 0.305f) * (1 - 0.46f * t * t) *
                    random.Range(0.75f, 1.22f);
                float rise = height * (birch ? 0.15f : 0.235f) * random.Range(0.58f, 1.1f) * (1 - 0.26f * t);
                if (maple) rise *= 1.25f - 0.26f * t;
                bool broken = snag || veteran && random.Unit() < 0.17f;
                if (broken) { reach *= random.Range(0.33f, 0.69f); rise *= 0.61f; }
                Vector3 a = Axis(start);
                Vector3 b = a + outwards * (reach * (maple ? 0.29f : 0.42f)) + Up * (rise * (willow ? 0.86f : 0.48f));
                Vector3 c = a + outwards * (reach * 0.81f) + Up * (rise * (willow ? 1.15f : 0.67f)) +
                    side * (reach * random.Range(-0.24f, 0.24f));
                Vector3 d = c + outwards * (reach * 0.19f) + Up * (rise * (willow ? -0.15f : 0.33f));
                float thickness = girth * (0.49f - 0.23f * t);
                Branch(a, b, thickness, thickness * 0.79f, 6, 4);
                Branch(b, c, thickness * 0.82f, thickness * 0.45f, 5, 3);
                Branch(c, d, thickness * 0.48f, thickness * (broken ? 0.24f : 0.09f), 4, 3);
                if (broken) continue;

                // Upright forks in oak, finer ascending fans in birch, descending curtains in willow.
                for (int k = 0; k < 5; k++)
                {
                    float sign = k % 2 == 0 ? 1 : -1;
                    Vector3 joint = k < 2 ? b : k < 4 ? c : d;
                    Vector3 direction = Vector3.Normalize(outwards * random.Range(0.2f, 0.7f) +
                        side * sign * random.Range(0.3f, 1.35f) + Up * random.Range(0.38f, 1.3f));
                    float length = height * random.Range(0.068f, birch ? 0.126f : 0.17f);
                    Vector3 fork = joint + direction * length;
                    Branch(joint, fork, thickness * 0.31f, thickness * 0.072f, 4, k % 2 == 0 ? 3 : 0);
                    for (int twig = 0; twig < 2; twig++)
                    {
                        Vector3 end = fork + (side * (twig == 0 ? -0.29f : 0.29f) +
                            direction * 0.31f + Up * (willow ? -0.57f : 0.23f)) * length;
                        Branch(fork, end, thickness * 0.089f, 0.0025f, 3, 0);
                    }
                    if (willow)
                    {
                        for (int j = 0; j < 4; j++)
                        {
                            Vector3 across = Bearing(azimuth + random.Range(-1.56f, 1.56f));
                            Vector3 tip = Vector3.Lerp(joint, fork, j * 0.24f + 0.21f) +
                                across * height * random.Range(0.04f, 0.103f);
                            float drop = height * random.Range(0.195f, 0.465f);
                            Vector3 end = tip - Up * drop + across * 0.19f;
                            end.Y = Math.Max(end.Y, plant.Root.Y + 0.34f);
                            Spray(joint, tip, 0.114f * height, j == 1);
                            Spray(tip, end, height * random.Range(0.062f, 0.12f), j % 2 == 0);
                        }
                    }
                    else
                    {
                        for (int j = 0; j < 4; j++)
                        {
                            Vector3 sprayAxis = Bearing(azimuth + j * 1.65f);
                            Vector3 shoot = Vector3.Normalize(sprayAxis + Up * random.Range(-0.48f, 1.2f) + direction);
                            float span = height * random.Range(0.094f, birch ? 0.151f : 0.181f);
                            Vector3 basePoint = Vector3.Lerp(joint, fork, 0.32f + j * 0.22f);
                            Vector3 tip = basePoint + shoot * span;
                            Spray(basePoint, tip, span * random.Range(0.79f, 1.29f), j == 0 || j == 3);
                        }
                    }
                }
            }
        }

        void Conifer()
        {
            bool snag = plant.Stage == Growth.Snag;
            bool pine = plant.Kind == Species.Pine, larch = plant.Kind == Species.Larch;
            int tiers = snag ? 8 : pine ? 8 : plant.Stage == Growth.Young ? 9 : larch ? 12 : 14;
            for (int i = 0; i < tiers; i++)
            {
                float t = (i + 0.35f) / tiers;
                float level = Lerp(pine ? 0.47f : plant.Stage == Growth.Veteran ? 0.2f : 0.13f,
                    snag ? 0.74f : 0.985f, t);
                int count = i % 3 + (pine || larch ? 4 : 5);
                for (int k = 0; k < count; k++)
                {
                    Vector3 dir = Bearing(angle + i * GoldenAngle + k * 6.283185f / count + random.Range(-0.2f, 0.2f));
                    Vector3 side = Vector3.Cross(Up, dir);
                    float length = height * (0.18f - 0.146f * t) * random.Range(0.73f, 1.15f);
                    if (pine) length = height * (0.137f + 0.048f * MathF.Sin(t * 4.7f)) * random.Range(0.78f, 1.3f);
                    if (larch) length *= 0.93f;
                    if (snag) length *= random.Range(0.11f, 0.43f);
                    Vector3 a = Axis(level + random.Range(-0.014f, 0.014f));
                    Vector3 b = a + (dir * 0.54f + Up * (0.41f * t - 0.22f)) * length;
                    if (pine) b += Up * (0.24f * length);
                    if (larch) b -= Up * (0.11f * length);
                    Vector3 c = b + (dir * 0.46f + Up * (0.115f + 0.1f * t)) * length;
                    float radius = girth * (0.189f - 0.112f * t);
                    Branch(a, b, radius, radius * 0.61f, 4, 0);
                    Branch(b, c, radius * 0.67f, radius * 0.11f, 3, 0);
                    if (snag) continue;
                    Spray(pine ? b : a, c, length * (larch ? 0.63f : 0.77f), true);
                    for (int j = 0; j < 4; j++)
                    {
                        Vector3 basePoint = Vector3.Lerp(a, b, (pine ? 0.69f : 0.38f) + 0.18f * j);
                        Vector3 trail = dir * 0.57f + side * (j % 2 == 0 ? 0.28f : -0.28f) +
                            Up * random.Range(-0.36f, 0.16f);
                        if (pine) trail.Y += 0.29f;
                        if (larch) trail.Y -= 0.17f;
                        Spray(basePoint, basePoint + trail * length, length * 0.46f, j == 1);
                    }
                }
            }
            if (!snag)
                for (int i = 0; i < 3; i++)
                    Spray(Axis(0.897f), Axis(1.02f) + Bearing(angle + i * GoldenAngle) * 0.18f,
                        height * 0.044f, true);
        }

        void Bush()
        {
            for (int i = 0; i < 8; i++)
            {
                Vector3 dir = Bearing(angle + GoldenAngle * i);
                Vector3 a = plant.Root - 0.12f * Up;
                Vector3 b = plant.Root + (dir * 0.32f + Up * random.Range(0.32f, 0.72f)) * height;
                Branch(a, b, girth * 1.24f, girth * 0.37f, 4, 0);
                for (int k = 0; k < 4; k++)
                {
                    Vector3 side = Bearing(angle + GoldenAngle * i + k * 1.65f);
                    Vector3 basePoint = Vector3.Lerp(a, b, 0.52f + 0.16f * k);
                    Vector3 tip = basePoint + height * (side * 0.29f + Up * random.Range(0.24f, 0.58f));
                    Spray(basePoint, tip, height * random.Range(0.39f, 0.65f), k == 0 || k == 3);
                    if (plant.Kind != Species.Hazel && k >= 2)
                    {
                        Vector3 blossom = plant.Kind == Species.Dogwood ? new Vector3(1, 0.68f, 0.73f) :
                            new Vector3(1, 0.946f, 0.84f);
                        Flower(tip, random.Range(0.045f, 0.085f), blossom, plant.Kind == Species.Hawthorn ? 5 : 4);
                    }
                }
            }
        }

        void Fern()
        {
            for (int i = 0; i < 9; i++)
            {
                Vector3 dir = Bearing(angle + i * GoldenAngle);
                Vector3 origin = plant.Root - Up * 0.042f;
                Vector3 tip = origin + (dir * random.Range(0.36f, 0.86f) + Up * random.Range(0.46f, 0.92f)) * height;
                Spray(origin, tip, height * random.Range(0.26f, 0.49f), i % 3 == 0);
            }
        }

        void Patch(bool reeds)
        {
            uint palette = random.Next() % 5;
            if (!reeds && landscape != null && landscape.Burn(plant.Root.X, plant.Root.Z) > 0.31f) palette = 3;
            Vector3 color = palette switch
            {
                0 => new Vector3(0.96f, 0.751f, 0.159f), 1 => new Vector3(0.539f, 0.483f, 0.83f),
                2 => new Vector3(0.871f, 0.277f, 0.17f), 3 => new Vector3(0.848f, 0.57f, 0.734f),
                _ => new Vector3(0.986f, 0.966f, 0.88f)
            };
            int count = reeds ? 12 : 19;
            for (int i = 0; i < count; i++)
            {
                Vector3 dir = Bearing(angle + i * GoldenAngle);
                Vector3 root = plant.Root + dir * (MathF.Sqrt((i + 0.21f) / count) *
                    (reeds ? 0.415f : height) * random.Range(0.67f, 1.17f));
                if (landscape != null)
                {
                    root.Y = landscape.Elevation(root.X, root.Z);
                    if (!landscape.OnDryBank(root.Y, root.Z)) continue;
                }
                root.Y -= 0.026f;
                Vector3 greenStem = reeds ? new Vector3(0.394f, 0.482f, 0.174f) : new Vector3(0.267f, 0.41f, 0.115f);
                float length = reeds ? height * random.Range(0.62f, 1.1f) : random.Range(0.416f, 0.792f);
                Vector3 tip = root + length * (Up + dir * random.Range(0.017f, 0.19f));
                ReedBlade(root, tip, 0.008f, 0.003f, greenStem, reeds ? 15 : 14);
                if (reeds)
                {
                    for (int k = 0; k < 4; k++)
                    {
                        Vector3 reach = Bearing(angle + GoldenAngle * i + 2.18f * k);
                        Vector3 joint = root + length * (Up * 0.41f + reach * random.Range(0.04f, 0.152f));
                        Vector3 mid = joint + length * (Up * random.Range(0.16f, 0.32f) + reach * 0.17f);
                        Vector3 end = mid + length * (Up * random.Range(-0.12f, 0.134f) + reach * 0.18f);
                        Vector3 side = Vector3.Cross(Up, reach);
                        ReedBlade(root, joint, 0.016f, 0.014f, greenStem, 15, side);
                        ReedBlade(joint, mid, 0.014f, 0.011f, greenStem * 1.15f, 15, side);
                        ReedBlade(mid, end, 0.011f, 0.0007f, greenStem * 1.26f, 15, side);
                    }
                    if (i % 3 == 0)
                    {
                        SeedSpike(tip, tip - root);
                    }
                }
                else
                {
                    Vector3 leaf = Vector3.Lerp(root, tip, 0.41f);
                    ReedBlade(leaf, leaf + (dir + Up) * 0.134f, 0.025f, 0.002f, greenStem, 14);
                    Flower(tip, random.Range(0.029f, 0.062f), color, palette == 2 ? 5 : 8);
                }
            }
        }

        void SeedSpike(Vector3 basePoint, Vector3 shaft)
        {
            int start = Timber.Vertices.Count;
            const int sides = 5;
            for (int j = 0; j < 4; j++)
            {
                float t = j == 0 ? 0 : j == 1 ? 0.021f : j == 2 ? 0.147f : 0.17f;
                float radius = j == 0 || j == 3 ? 0.006f : 0.016f;
                Vector3 centre = basePoint + shaft * t;
                for (int i = 0; i < sides; i++)
                {
                    Vector3 n = Bearing(angle + i * 6.283185f / sides);
                    Vector3 pigment = new Vector3(0.439f, 0.28f, 0.153f) * (0.83f + j * 0.07f);
                    Timber.Vertices.Add(new ValleyVertex(centre + n * radius, n, pigment, 19, Vector3.UnitZ * Bend(centre)));
                    if (j == 0) continue;
                    int k = start + j * sides + i;
                    int next = start + j * sides + (i + 1) % sides;
                    Timber.Quad(k - sides, next - sides, k, next);
                }
            }
            ReedBlade(basePoint + shaft * 0.16f, basePoint + shaft * 0.24f, 0.002f, 0.0004f,
                new Vector3(0.568f, 0.427f, 0.275f), 19);
        }

        void ReedBlade(Vector3 a, Vector3 b, float w0, float w1, Vector3 color, int tag, Vector3 side = default)
        {
            if (side == Vector3.Zero) side = Bearing(random.Range(-3.14f, 3.14f));
            Vector3 n = Vector3.Normalize(Up + Vector3.Cross(side, b - a));
            int k = Timber.Vertices.Count;
            Timber.Vertices.Add(new ValleyVertex(a - side * w0, n, color * 0.72f, tag, Vector3.UnitZ * Bend(a)));
            Timber.Vertices.Add(new ValleyVertex(a + side * w0, n, color * 0.72f, tag, Vector3.UnitZ * Bend(a)));
            Timber.Vertices.Add(new ValleyVertex(b - side * w1, n, color, tag, Vector3.UnitZ * Bend(b)));
            Timber.Vertices.Add(new ValleyVertex(b + side * w1, n, color, tag, Vector3.UnitZ * Bend(b)));
            Timber.Quad(k, k + 1, k + 2, k + 3);
        }

        void Flower(Vector3 centre, float radius, Vector3 color, int petals)
        {
            Vector3 normal = Vector3.Normalize(Up + Bearing(random.Range(-3.14f, 3.14f)) * random.Range(0.37f, 1.69f));
            Vector3 x = Vector3.Normalize(Vector3.Cross(normal, Up)), y = Vector3.Cross(normal, x);
            Vector3 data = Vector3.UnitZ * Bend(centre);
            int k = Timber.Vertices.Count;
            Vector3 pollen = color.X > 0.8f && color.Y < 0.36f ? new Vector3(0.173f, 0.077f, 0.032f) :
                new Vector3(0.839f, 0.512f, 0.052f);
            Timber.Vertices.Add(new ValleyVertex(centre + normal * radius * 0.21f, normal, pollen, 20, data));
            for (int j = 0; j < petals; j++)
            {
                float t = j * 6.283185f / petals;
                Vector3 outwards = MathF.Cos(t) * x + MathF.Sin(t) * y;
                Vector3 side = Vector3.Cross(normal, outwards) * radius * (petals < 7 ? 0.45f : 0.258f);
                Vector3 middle = centre + outwards * radius * 0.65f;
                Vector3 end = centre + (outwards * random.Range(0.882f, 1.12f) + normal * random.Range(0.11f, 0.47f)) * radius;
                int p = Timber.Vertices.Count;
                void Add(Vector3 point, Vector3 value, float tilt) => Timber.Vertices.Add(new ValleyVertex(point,
                    Vector3.Normalize(normal + outwards * tilt), value, 20, data));
                Add(centre + outwards * radius * 0.273f, pollen * 0.76f, 0.4f);
                Add(middle - side, color * 0.914f, -0.129f);
                Add(middle + side, color * 0.986f, -0.129f);
                Add(end - side * 0.56f, color, -0.37f);
                Add(end + side * 0.56f, color * 1.107f, -0.37f);
                Add(end + outwards * radius * 0.095f, color * 1.071f, -0.52f);
                Timber.Indices.Add(k); Timber.Indices.Add(p); Timber.Indices.Add(k + 1 + ((j + 1) % petals) * 6);
                Timber.Indices.Add(p); Timber.Indices.Add(p + 1); Timber.Indices.Add(p + 2);
                Timber.Quad(p + 1, p + 2, p + 3, p + 4);
                Timber.Indices.Add(p + 3); Timber.Indices.Add(p + 4); Timber.Indices.Add(p + 5);
            }
        }

        float Bend(Vector3 point) => plant.Stage >= Growth.Snag ? 0 : Clamp((point.Y - plant.Root.Y) / height) * Math.Min(height * 0.015f, 0.18f);

        void Branch(Vector3 a, Vector3 b, float baseRadius, float tipRadius, int nearSides, int farSides)
        {
            Vector3 delta = b - a;
            Vector3 axis = Vector3.Normalize(delta);
            Vector3 x = Vector3.Normalize(Vector3.Cross(axis, Math.Abs(axis.Y) > 0.84f ? Vector3.UnitX : Up));
            Vector3 y = Vector3.Cross(axis, x);
            Vector3 wood = bark * random.Range(0.87f, 1.08f);
            float pitch = delta.Length();
            float u0 = Math.Max(baseRadius * 6.28f, 0.28f);
            void Tube(ValleyMesh mesh, int sides)
            {
                int start = mesh.Vertices.Count;
                for (int i = 0; i < sides; i++)
                {
                    float t = i * 6.283185f / sides;
                    Vector3 normal = MathF.Cos(t) * x + MathF.Sin(t) * y;
                    float bulge = 1 + 0.071f * MathF.Sin(3 * t + angle);
                    Vector3 n = Vector3.Normalize(normal + axis * ((baseRadius - tipRadius) / pitch));
                    Vector3 low = a + normal * baseRadius * bulge - axis * (baseRadius * 0.38f);
                    Vector3 high = b + normal * tipRadius * bulge + axis * (tipRadius * 0.32f);
                    float u = u0 * i / sides;
                    mesh.Vertices.Add(new ValleyVertex(low, n, wood, barkKind, new Vector3(u, 0, Bend(a))));
                    mesh.Vertices.Add(new ValleyVertex(high, n, wood, barkKind, new Vector3(u, pitch, Bend(b))));
                    int j = start + 2 * i, k = start + 2 * ((i + 1) % sides);
                    mesh.Quad(j, k, j + 1, k + 1);
                }
            }
            Tube(Timber, nearSides);
            if (farSides > 0) Tube(FarTimber, farSides);
        }

        void Spray(Vector3 a, Vector3 b, float width, bool keep)
        {
            Vector3 delta = b - a;
            Vector3 axis = Vector3.Normalize(delta);
            Vector3 guide = Bearing(random.Range(-3.14f, 3.14f)) + Up * random.Range(-0.67f, 0.67f);
            Vector3 across = Vector3.Normalize(Vector3.Cross(axis, guide));
            Vector3 outward = Vector3.Normalize(b - plant.Root - Up * height * 0.49f);
            Vector3 normal = Vector3.Normalize(Up * 0.94f + outward * 0.60f +
                Vector3.Cross(across, axis) * 0.32f);
            int kind = (int)plant.Kind + 4;
            int column = plant.Kind switch
            {
                Species.Hazel => 1, Species.Hawthorn => 0, Species.Dogwood => 5, Species.Fern => 7,
                _ => (int)plant.Kind
            };
            int row = (int)(random.Unit() * 4);
            float u = column * 0.125f, v = row * 0.25f;
            Vector3 pigment = green * random.Range(0.83f, 1.16f);
            float bottom = Bend(a), tip = Bend(b) + Math.Min(0.087f, height * 0.024f);

            void Card(ValleyMesh mesh, float scale)
            {
                int k = mesh.Vertices.Count;
                Vector3 h = across * (width * scale * 0.5f);
                Vector3 end = a + delta * Math.Min(scale, 1.095f);
                mesh.Vertices.Add(new ValleyVertex(a - h, normal, pigment * 0.72f, kind, new Vector3(u, v, bottom)));
                mesh.Vertices.Add(new ValleyVertex(a + h, normal, pigment * 0.72f, kind, new Vector3(u + 0.125f, v, bottom)));
                mesh.Vertices.Add(new ValleyVertex(end - h, normal, pigment, kind, new Vector3(u, v + 0.25f, tip)));
                mesh.Vertices.Add(new ValleyVertex(end + h, normal, pigment, kind, new Vector3(u + 0.125f, v + 0.25f, tip)));
                mesh.Quad(k, k + 1, k + 2, k + 3);
            }
            Card(Leaves, 1);
            if (keep) Card(FarLeaves, 1.37f);
        }

        void Stone(ValleyMesh mesh, int sides, int rings)
        {
            var source = new GroveRandom(plant.Seed);
            Vector3 rock = Vector3.Lerp(new Vector3(0.315f, 0.303f, 0.269f),
                new Vector3(0.573f, 0.549f, 0.52f), source.Unit());
            Vector3 x = Bearing(angle), z = Vector3.Cross(x, Up);
            float stretch = source.Range(0.56f, 0.93f), rise = source.Range(0.39f, 0.93f);
            int start = mesh.Vertices.Count;
            for (int j = 0; j <= rings; j++)
            {
                float f = (float)j / rings;
                float radius = 1 - 0.83f * f * f * f - 0.155f * (1 - f);
                float offset = (f - 0.43f) * rise * 1.77f;
                for (int i = 0; i < sides; i++)
                {
                    float a = i * 6.283185f / sides;
                    Vector3 radii = x * MathF.Cos(a) + z * (stretch * MathF.Sin(a));
                    Vector3 p = radius * radii * source.Range(0.73f, 1.1f) +
                        Up * (offset + source.Range(-0.07f, 0.07f)) + x * f * 0.18f;
                    Vector3 normal = Vector3.Normalize(radii * radius + Up * (f * 1.55f - 0.38f));
                    Vector3 color = rock * (0.56f + 0.47f * f) * source.Range(0.82f, 1.14f);
                    mesh.Vertices.Add(new ValleyVertex(plant.Root + p * height, normal, color, 1, Vector3.Zero));
                    if (j == rings) continue;
                    int k = start + i + j * sides, next = start + (i + 1) % sides + j * sides;
                    mesh.Quad(k, k + sides, next, next + sides);
                }
            }
            int cap = start + rings * sides;
            for (int i = 1; i < sides - 1; i++)
            {
                mesh.Indices.Add(cap); mesh.Indices.Add(cap + i + 1); mesh.Indices.Add(cap + i);
            }
        }
    }
}
