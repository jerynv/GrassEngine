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

    internal static partial class ValleyGeometry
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
            // The water mesh follows the same decimation as the banks, including
            // the transition triangles. Include one dry cell beyond each wet edge.
            var wet = new bool[Perimeter];
            for (int i = 0; i < Perimeter; i++)
            {
                BorderIndex(i, out int x, out int z);
                if (map.Sites[z, x].Bank >= 0) continue;
                for (int k = -4; k <= 4; k++) wet[(i + k + Perimeter) % Perimeter] = true;
            }
            int[] remap = new int[Ranges[Apron.Length].Start];
            for (int j = 0; j < Apron.Length; j++)
            {
                Ring row = Ranges[j];
                for (int i = 0; i < row.Count; i++)
                {
                    int k = i * (Perimeter / row.Count);
                    if (!wet[k]) continue;
                    Edge edge = Border(map, k);
                    Vector3 p = Rim(map, k, j, edge);
                    float h = map.Water(p.Z);
                    remap[row.Start + i] = output.Vertices.Count;
                    output.Vertices.Add(new ValleyVertex(new Vector3(p.X, h, p.Z), Vector3.UnitY,
                        Vector3.One, 0, new Vector3(edge.Site.Current, h - p.Y)));
                }
                if (j > 0) Join(output, Ranges[j - 1], row, remap);
            }
        }

        const int Side = ValleyLandscape.Cells, Perimeter = Side * 4;
        struct Edge
        {
            public ValleyVertex Ground;
            public ValleyLandscape.Site Site;
        }

        static void BorderIndex(int i, out int x, out int z)
        {
            int edge = i / Side, along = i % Side;
            x = edge == 0 ? along : edge == 1 ? Side : edge == 2 ? Side - along : 0;
            z = edge == 0 ? 0 : edge == 1 ? along : edge == 2 ? Side : Side - along;
        }

        static Edge Border(ValleyLandscape map, int i)
        {
            BorderIndex(i, out int x, out int z);
            return new Edge { Ground = SoilVertex(map, x, z), Site = map.Sites[z, x] };
        }

        static Vector3 Rim(ValleyLandscape map, int i, int j, Edge edge)
        {
            Vector3 border = edge.Ground.Position;
            if (j == 0) return border;
            float distance = Apron[j];
            float stretch = 1 + distance / ValleyLandscape.Half;
            float bend = MathF.Sin((i % Side) * (MathF.PI / Side)) * (1 - Smooth(83, 135, distance)) *
                (12 * MathF.Sin(distance * 0.054f) + 6 * MathF.Sin(distance * 0.035f));
            float u = border.X * stretch, v = border.Z * stretch;
            if (i / Side % 2 == 0) u += bend;
            else v += bend;
            float n1 = map.Noise(u * 0.0083f, v * 0.0083f, 42);
            float n2 = 1 - Math.Abs(2 * map.Noise(u * 0.018f, v * 0.018f, 43) - 1);
            float n3 = map.Noise(u * 0.046f, v * 0.046f, 44);
            float hills = map.Climate == ValleyClimate.LowlandFen ? 0.19f :
                map.Climate == ValleyClimate.ChalkDowns ? 0.53f :
                map.Climate == ValleyClimate.RedGorge ? 1.39f : 1;
            float altitude = hills * (9 + 16 * n1 + 8 * n2 + 5 * n3) * Smooth(0, 136, distance);
            float level = map.Water(v);
            float lifted = border.Y - map.Water(border.Z);
            float valley = Smooth(0, 19, edge.Site.Bank) + Smooth(49, 117, distance);
            // Bend each mouth behind a rising shoulder. The last visible water
            // pinches into rock instead of ending as a broad, flat cap.
            lifted += Smooth(16, 73, distance) * 2.15f * Smooth(-5, -0.1f, edge.Site.Bank);
            float shoulder = Smooth(0.7f, 9, edge.Site.Bank) * (1 - Smooth(16, 34, edge.Site.Bank));
            lifted += 12 * hills * shoulder * Smooth(7, 25, distance) * (1 - Smooth(32, 62, distance));
            float h = level + lifted * (1 - Smooth(12, 123, distance)) + altitude * Clamp(valley);
            return new Vector3(u, h, v);
        }

    }
}
