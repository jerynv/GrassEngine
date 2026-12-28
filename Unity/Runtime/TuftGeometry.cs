using System;
using System.Runtime.InteropServices;

namespace GrassEngine
{
    [StructLayout(LayoutKind.Sequential)]
    internal struct BladeVertex
    {
        public float X, Y, Z;                       // Curved centre line in units of tuft height.
        public float Side, T;                       // UV0
        public float AxisX, AxisZ, Width, Pigment;  // UV1
        public float OffsetX, OffsetZ;              // UV2, in units of root spacing.
    }

    // A second, static stream identifies the point on the next coarser blade. The original
    // vertex data is unchanged. Signed widths and both wind coefficients interpolate linearly.
    [StructLayout(LayoutKind.Sequential)]
    internal struct BladeParent
    {
        public float X, Y, Z, TipCorrection; // A negative correction removes this blade.
        public float RibX, RibZ, Swing, Lower;
    }

    internal sealed class TuftGeometry
    {
        public readonly BladeVertex[] Vertices;
        public readonly BladeParent[] Parents;
        public readonly int[] Indices;

        // Each coarser mesh keeps a prefix of the same spiral and its exact root and tip positions.
        public TuftGeometry(int blades, int segments)
        {
            Vertices = new BladeVertex[blades * (2 * segments + 1)];
            Parents = new BladeParent[Vertices.Length];
            Indices = new int[blades * (2 * segments - 1) * 3];
            int vertex = 0, index = 0;

            for (int blade = 0; blade < blades; blade++)
            {
                double phi = 2.399963229728653 * blade;
                float rootDistance = 0.5f * (float)Math.Sqrt(Fract(0.37 + blade * 0.754877666));
                float ox = rootDistance * (float)Math.Cos(phi);
                float oz = rootDistance * (float)Math.Sin(phi);
                double lean = phi + (Fract(0.235 + blade * 0.56984) - 0.5) * 1.35;
                float reach = 0.17f + 0.34f * Fract(0.23 + blade * 0.414214);
                float height = 0.68f + 0.53f * Fract(0.73 + blade * 0.618034);
                float width = 0.70f + 0.55f * Fract(0.43 + blade * 0.434294);
                float twist = 1.5f * (Fract(0.77 + blade * 0.315287) - 0.5f);
                int first = vertex;

                for (int row = 0; row <= segments; row++)
                {
                    float t = (float)row / segments;
                    float bend = t * (0.15f + 0.85f * t) * reach;
                    double angle = lean + twist * t;
                    bool tip = row == segments;
                    for (int side = 0; side < (tip ? 1 : 2); side++)
                    {
                        Vertices[vertex++] = new BladeVertex
                        {
                            X = (float)Math.Cos(lean) * bend,
                            Y = height * t * (1 - 0.29f * reach * t * t),
                            Z = (float)Math.Sin(lean) * bend,
                            Side = tip ? 0 : side * 2 - 1,
                            T = t, AxisX = -(float)Math.Sin(angle), AxisZ = (float)Math.Cos(angle),
                            Width = width * (1 - t * t) * (0.83f + 0.35f * t),
                            Pigment = Fract(0.52 + blade * 0.732051),
                            OffsetX = ox, OffsetZ = oz
                        };
                    }
                }

                for (int row = 0; row < segments; row++)
                {
                    int a = first + row * 2;
                    Indices[index++] = a;     Indices[index++] = a + 2; Indices[index++] = a + 1;
                    if (row + 1 == segments) break;
                    Indices[index++] = a + 1; Indices[index++] = a + 2; Indices[index++] = a + 3;
                }

                // Even rows are shared. Odd rows move onto the coarse edge, including the
                // final triangular tip. The midpoint of edge endpoints also matches under wind.
                bool removed = segments > 1 && blade >= blades - 4;
                for (int i = first; i < vertex; i++)
                {
                    int row = (i - first) / 2;
                    bool split = segments > 1 && (row & 1) != 0;
                    var a = Vertices[split ? i - 2 : i];
                    var b = Vertices[split ? Math.Min(i + 2, vertex - 1) : i];
                    float wa = a.Side * a.Width, wb = b.Side * b.Width;
                    Parents[i] = new BladeParent
                    {
                        X = (a.X + b.X) * 0.5f, Y = (a.Y + b.Y) * 0.5f, Z = (a.Z + b.Z) * 0.5f,
                        TipCorrection = removed ? -1 : split ? 0.6f / (segments * segments) : 0,
                        RibX = (a.AxisX * wa + b.AxisX * wb) * 0.5f,
                        RibZ = (a.AxisZ * wa + b.AxisZ * wb) * 0.5f,
                        Swing = (a.T * a.T + b.T * b.T) * 0.5f,
                        Lower = (a.T * a.Y + b.T * b.Y) * 0.5f
                    };
                }
            }
        }

        static float Fract(double x) => (float)(x - Math.Floor(x));
    }
}
