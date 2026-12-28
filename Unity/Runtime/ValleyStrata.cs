using System;
using static GrassEngine.ValleyMath;

namespace GrassEngine
{
    // One periodic microrelief tile shared across seeds. The geometry and its
    // projected coordinates determine where these fractures meet each face.
    internal static class ValleyStrata
    {
        public const int Size = 128;
        public static readonly uint[] Tile = Build();

        static float Field(float u, float v, int nx, int ny, uint key)
        {
            float x = u * nx, y = v * ny;
            int a = (int)MathF.Floor(x), b = (int)MathF.Floor(y);
            float Cell(int i, int j) => (GroveRandom.Mix(unchecked(
                (uint)(i & (nx - 1)) * 191u + (uint)(j & (ny - 1)) * 507u + key)) >> 8) * (1f / 16777216f);
            return Lerp(Lerp(Cell(a, b), Cell(a + 1, b), x - a),
                Lerp(Cell(a, b + 1), Cell(a + 1, b + 1), x - a), y - b);
        }

        static uint[] Build()
        {
            var field = new float[Size * Size];
            var tile = new uint[field.Length];
            for (int y = 0; y < Size; y++)
            for (int x = 0; x < Size; x++)
            {
                float v = y * (1f / Size), u = x * (1f / Size);
                float warp = Field(u, v, 4, 4, 102) - 0.5f;
                u += 0.09f * warp;
                v += 0.14f * warp;
                float buttress = 1 - Math.Abs(2 * Field(u, v, 8, 4, 83) - 1);
                float smaller = 1 - Math.Abs(2 * Field(u, v, 16, 8, 59) - 1);
                float bedding = Field(u, v, 8, 32, 90);
                float talus = Field(u, v, 64, 64, 152);
                field[y * Size + x] = 0.46f * buttress + 0.28f * smaller + 0.16f * bedding + 0.10f * talus;
            }

            uint Byte(float v) => (uint)(Clamp(v) * 255 + 0.5f);
            float H(int x, int y) => field[(y & (Size - 1)) * Size + (x & (Size - 1))];
            for (int y = 0; y < Size; y++)
            for (int x = 0; x < Size; x++)
            {
                float dx = H(x - 1, y) - H(x + 1, y), dy = H(x, y - 1) - H(x, y + 1);
                float crack = H(x - 1, y) + H(x + 1, y) + H(x, y - 1) + H(x, y + 1) - 4 * H(x, y);
                tile[y * Size + x] = Byte(0.5f + 2.15f * dx) | Byte(0.5f + 2.15f * dy) << 8 |
                    Byte(H(x, y)) << 16 | Byte(0.5f + 3.1f * crack) << 24;
            }
            return tile;
        }
    }
}
