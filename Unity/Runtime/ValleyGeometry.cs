using System;
using System.Collections.Generic;
using System.Numerics;
using System.Runtime.InteropServices;
using static GrassEngine.ValleyMath;

namespace GrassEngine
{
    [StructLayout(LayoutKind.Sequential)]
    internal readonly struct ValleyVertex
    {
        public readonly Vector3 Position, Normal;
        public readonly uint Color;
        public readonly Vector3 Data;

        public ValleyVertex(Vector3 position, Vector3 normal, Vector3 pigment, int kind, Vector3 data)
        {
            Position = position;
            Normal = normal;
            uint Byte(float channel) => (uint)(Clamp(channel) * 255 + 0.5f);
            Color = Byte(pigment.X) | Byte(pigment.Y) << 8 | Byte(pigment.Z) << 16 | (uint)kind << 24;
            Data = data;
        }
    }

    internal sealed class ValleyMesh
    {
        public readonly List<ValleyVertex> Vertices = new List<ValleyVertex>();
        public readonly List<int> Indices = new List<int>();

        public void Clear()
        {
            Vertices.Clear();
            Indices.Clear();
        }

        public void Quad(int a, int b, int c, int d)
        {
            Indices.Add(a); Indices.Add(b); Indices.Add(c);
            Indices.Add(c); Indices.Add(b); Indices.Add(d);
        }

        public void Grid(int columns, int rows)
        {
            for (int j = 0; j < rows - 1; j++)
            for (int i = 0; i < columns - 1; i++)
            {
                int k = i + columns * j;
                Quad(k, k + columns, k + 1, k + columns + 1);
            }
        }
    }

    internal static class ValleyGeometry
    {
        // One 1 MiB height texture for short reflected rays. R stores ground or stone,
        // GB the vertical extent of the highest crown and A its seasonal class.
        public static uint[] ReflectionMap(ValleyLandscape map)
        {
            const int cells = ValleyLandscape.Cells;
            uint Encode(float y) => (uint)(Clamp((y + 8) / 64) * 255 + 0.5f);
            uint[] data = new uint[cells * cells];
            for (int j = 0; j < cells; j++)
            for (int i = 0; i < cells; i++)
                data[j * cells + i] = Encode((map.Heights[j, i] + map.Heights[j + 1, i + 1]) * 0.5f);

            foreach (var tile in map.Tileset)
            foreach (var plant in tile)
            {
                bool rock = plant.Kind == Species.Rock;
                if (plant.Kind > Species.Rock || plant.Stage >= Growth.Snag) continue;
                Vector3 root = plant.Root;
                float radius = rock ? plant.Size : ValleyLandscape.Crown(plant.Kind, plant.Size);
                int i0 = ValleyLandscape.Nearest(root.X - radius), i1 = ValleyLandscape.Nearest(root.X + radius);
                int j0 = ValleyLandscape.Nearest(root.Z - radius), j1 = ValleyLandscape.Nearest(root.Z + radius);
                for (int j = j0; j < j1; j++)
                for (int i = i0; i < i1; i++)
                {
                    float dx = ValleyLandscape.Position(i) + 0.5f * ValleyLandscape.Step - root.X;
                    float dz = ValleyLandscape.Position(j) + 0.5f * ValleyLandscape.Step - root.Z;
                    float d = (dx * dx + dz * dz) / (radius * radius);
                    if (d > 1) continue;
                    int k = j * cells + i;
                    uint ground = data[k] & 255;
                    if (rock)
                    {
                        uint top = Encode(root.Y + plant.Size * 0.69f * MathF.Sqrt(1 - d));
                        data[k] = (data[k] & 0xffffff00u) | Math.Max(top, ground);
                        continue;
                    }
                    bool evergreen = plant.Kind == Species.Spruce || plant.Kind == Species.Pine;
                    float baseFraction = plant.Kind == Species.Pine ? 0.46f :
                        plant.Kind == Species.Willow || plant.Kind == Species.Spruce || plant.Kind >= Species.Hazel ? 0.13f : 0.32f;
                    uint low = Encode(root.Y + plant.Size * baseFraction);
                    uint high = Encode(root.Y + plant.Size * (1 - d * (evergreen ? 0.44f : 0.23f)));
                    if (((data[k] >> 16) & 255) < high)
                        data[k] = ground | low << 8 | high << 16 | (evergreen ? 0xff000000u : 0x80000000u);
                }
            }
            return data;
        }

        public static void Soil(ValleyLandscape map, int tile, ValleyMesh output)
        {
            output.Clear();
            const int n = ValleyLandscape.TileCells;
            int left = tile % ValleyLandscape.Tiles * n, top = tile / ValleyLandscape.Tiles * n;
            for (int j = top; j <= top + n; j++)
            for (int i = left; i <= left + n; i++)
                output.Vertices.Add(SoilVertex(map, i, j));
            output.Grid(n + 1, n + 1);
        }

        static ValleyVertex SoilVertex(ValleyLandscape map, int x, int z)
        {
            float u = ValleyLandscape.Position(x), v = ValleyLandscape.Position(z);
            var site = map.Sites[z, x];
            float variation = map.Noise(u * 0.37f, v * 0.37f, 88);
            float stone = 1 - Smooth(0.58f, 0.91f, site.Normal.Y + 0.12f * (variation - 0.5f));
            Vector3 grass = Vector3.Lerp(new Vector3(0.41f, 0.40f, 0.20f),
                new Vector3(0.24f, 0.31f, 0.10f), site.Wetness);
            grass = Vector3.Lerp(grass, new Vector3(0.21f, 0.23f, 0.115f), 0.82f * site.Wood);
            Vector3 sand = Vector3.Lerp(new Vector3(0.30f, 0.26f, 0.20f),
                new Vector3(0.66f, 0.58f, 0.43f), Smooth(0, 0.73f, site.Bank));
            if (map.Climate == ValleyClimate.ChalkDowns)
            {
                grass = Vector3.Lerp(grass, new Vector3(0.58f, 0.51f, 0.255f), 0.61f * (1 - site.Wetness));
                sand *= 1.22f;
            }
            grass = Vector3.Lerp(grass, new Vector3(0.077f, 0.071f, 0.061f), map.Burn(u, v) * 0.89f);
            Vector3 color = Vector3.Lerp(sand, grass, Smooth(0.54f, 1.37f, site.Bank + 0.3f * variation));
            var cliff = map.Climate == ValleyClimate.RedGorge ?
                new Vector3(0.54f, 0.282f, 0.177f) * (0.87f + 0.12f * MathF.Sin(3.5f * map.Heights[z, x] + variation)) :
                new Vector3(0.44f, 0.432f, 0.41f);
            color = Vector3.Lerp(color, cliff, stone);
            color *= (0.83f + 0.32f * variation) * (1 - site.Shade);
            return new ValleyVertex(new Vector3(u, map.Heights[z, x], v), site.Normal, color, 0,
                // Negative values carry the actual post-occlusion meadow mask. Positive
                // values in the same channel are reserved for moving foliage.
                new Vector3(site.Wetness, site.Bank, -site.Grass));
        }

        // Use one grade and the exact terrain triangulation under both channels. Dry corners
        // extend into the bank and the depth test trims the water against the same triangles.
        public static void Channel(ValleyLandscape map, ValleyMesh output)
        {
            output.Clear();
            const int samples = ValleyLandscape.Samples;
            int[] index = new int[samples * samples];
            int Corner(int i, int j)
            {
                int k = i + samples * j;
                if (index[k] != 0) return index[k] - 1;
                float u = ValleyLandscape.Position(i), v = ValleyLandscape.Position(j);
                float y = map.Water(v);
                Vector2 flow = map.Sites[j, i].Current;
                Vector3 normal = Vector3.Normalize(new Vector3(0, 1, map.Water(v - 0.5f) - map.Water(v + 0.5f)));
                output.Vertices.Add(new ValleyVertex(new Vector3(u, y, v), normal, Vector3.One, 0,
                    new Vector3(flow, y - map.Heights[j, i])));
                index[k] = output.Vertices.Count;
                return index[k] - 1;
            }

            for (int j = 0; j < samples - 1; j++)
            for (int i = 0; i < samples - 1; i++)
            {
                if (map.Sites[j, i].Bank >= 0 && map.Sites[j + 1, i].Bank >= 0 &&
                    map.Sites[j, i + 1].Bank >= 0 && map.Sites[j + 1, i + 1].Bank >= 0) continue;
                output.Quad(Corner(i, j), Corner(i, j + 1), Corner(i + 1, j), Corner(i + 1, j + 1));
            }
            // Continue each mouth beyond the game square, using the same ring vertices as
            // the horizon. End the water under the valley wall to avoid a visible square cut.
            for (int i = 0; i < Perimeter; i++)
            {
                int next = (i + 1) % Perimeter;
                var left = Border(map, i);
                var right = Border(map, next);
                if (left.Site.Bank >= 0 && right.Site.Bank >= 0) continue;
                int first = output.Vertices.Count;
                void RiverCorner(int k, int j, Edge entry)
                {
                    Vector3 p = Rim(map, k, j, entry);
                    float h = map.Water(p.Z);
                    output.Vertices.Add(new ValleyVertex(new Vector3(p.X, h, p.Z), Vector3.UnitY,
                        Vector3.One, 0, new Vector3(entry.Site.Current, h - p.Y)));
                }
                for (int j = 0; j <= 22; j++)
                {
                    RiverCorner(i, j, left);
                    RiverCorner(next, j, right);
                    if (j == 0) continue;
                    int k = first + 2 * (j - 1);
                    output.Quad(k, k + 1, k + 2, k + 3);
                }
            }
        }

        const int Side = ValleyLandscape.Cells, Perimeter = Side * 4, Rings = 40;
        struct Edge
        {
            public ValleyVertex Ground;
            public ValleyLandscape.Site Site;
        }

        static Edge Border(ValleyLandscape map, int i)
        {
            int edge = i / Side, along = i % Side;
            int x = edge == 0 ? along : edge == 1 ? Side : edge == 2 ? Side - along : 0;
            int z = edge == 0 ? 0 : edge == 1 ? along : edge == 2 ? Side : Side - along;
            return new Edge { Ground = SoilVertex(map, x, z), Site = map.Sites[z, x] };
        }

        static Vector3 Rim(ValleyLandscape map, int i, int j, Edge edge)
        {
            Vector3 border = edge.Ground.Position;
            if (j == 0) return border;
            float distance = j * (0.73f + 0.19f * j);
            float stretch = 1 + distance / ValleyLandscape.Half;
            float bend = MathF.Sin((i % Side) * (MathF.PI / Side)) *
                (8 * MathF.Sin(distance * 0.061f) + 4 * MathF.Sin(distance * 0.137f));
            float u = border.X * stretch, v = border.Z * stretch;
            if (i / Side % 2 == 0) u += bend;
            else v += bend;
            float n1 = map.Noise(u * 0.0083f, v * 0.0083f, 42);
            float n2 = 1 - Math.Abs(2 * map.Noise(u * 0.018f, v * 0.018f, 43) - 1);
            float n3 = map.Noise(u * 0.046f, v * 0.046f, 44);
            float n4 = map.Noise(u * 0.083f, v * 0.083f, 45);
            float peaks = 19 + 49 * n1 + 22 * n2 + 12 * n3 + 5 * n4;
            float altitude = peaks * Smooth(0, 196, distance) + (6 + 11 * n3) * Smooth(0, 86, distance);
            if (map.Climate == ValleyClimate.ChalkDowns || map.Climate == ValleyClimate.LowlandFen)
                altitude = (map.Climate == ValleyClimate.LowlandFen ? 0.31f : 1) *
                    (12 + 21 * n1 + 4 * n2) * Smooth(0, 143, distance);
            float level = map.Water(v);
            float lifted = border.Y - map.Water(border.Z);
            float valley = Smooth(0, 19, edge.Site.Bank) + Smooth(42, 115, distance);
            float h = level + lifted * (1 - Smooth(12, 123, distance)) + altitude * Clamp(valley);
            return new Vector3(u, h, v);
        }

        // The first row shares every terrain border vertex. Geometric normals are derived
        // from neighbouring samples on the expanding mesh, including the carved mouths.
        public static void Ridge(ValleyLandscape map, ValleyMesh output)
        {
            output.Clear();
            var positions = new Vector3[(Rings + 1) * Perimeter];
            var edges = new Edge[Perimeter];
            for (int i = 0; i < Perimeter; i++)
            {
                edges[i] = Border(map, i);
                for (int j = 0; j <= Rings; j++) positions[i + j * Perimeter] = Rim(map, i, j, edges[i]);
            }
            for (int j = 0; j <= Rings; j++)
            for (int i = 0; i < Perimeter; i++)
            {
                int index = i + j * Perimeter;
                int next = (i + 1) % Perimeter + j * Perimeter;
                if (j < Rings) output.Quad(index, next, index + Perimeter, next + Perimeter);
                if (j == 0)
                {
                    output.Vertices.Add(edges[i].Ground);
                    continue;
                }
                Vector3 p = positions[index];
                Vector3 tangent = positions[next] - positions[(i + Perimeter - 1) % Perimeter + j * Perimeter];
                Vector3 outward = positions[i + Math.Min(Rings, j + 1) * Perimeter] - positions[index - Perimeter];
                Vector3 n = Vector3.Normalize(Vector3.Cross(tangent, outward));
                if (n.Y < 0) n = -n;
                float snow = Smooth(83, 101, p.Y + 7 * n.Y + 8 * map.Noise(p.X * 0.073f, p.Z * 0.073f, 17));
                float slope = Smooth(0.84f, 0.41f, n.Y);
                float shade = 0.79f + 0.44f * map.Noise(p.X * 0.117f, p.Z * 0.117f, 26);
                var green = new Vector3(0.215f, 0.301f, 0.151f) * shade;
                if (map.Climate == ValleyClimate.ChalkDowns) green *= new Vector3(1.84f, 1.29f, 0.97f);
                var stone = (map.Climate == ValleyClimate.RedGorge ? new Vector3(0.477f, 0.281f, 0.183f) :
                    new Vector3(0.422f, 0.418f, 0.411f)) * shade;
                var rock = Vector3.Lerp(green, stone, Math.Max(0.72f * slope, Smooth(27, 66, p.Y)));
                Vector3 color = Vector3.Lerp(rock, new Vector3(0.925f, 0.949f, 0.978f), snow);
                output.Vertices.Add(new ValleyVertex(p, n, color, 9, Vector3.Zero));
            }
        }
    }
}
