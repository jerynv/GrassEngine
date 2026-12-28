using System;

namespace GrassEngine.Samples
{
    // Also used by the standalone rendering fixture. Heights are normalized for Unity Terrain.
    public static class MeadowLandscape
    {
        public const int Resolution = 257;
        public const float Width = 64;
        public const float Base = -2;
        public const float Range = 6;
        public const float Step = Width / (Resolution - 1);

        public static float[,] Heights()
        {
            var heights = new float[Resolution, Resolution];
            for (int iz = 0; iz < Resolution; iz++)
            for (int ix = 0; ix < Resolution; ix++)
            {
                double x = ix * Step - Width / 2;
                double z = iz * Step - Width / 2;
                double slope = Math.Max(0, Math.Min(1, (z + 13) / 27));
                slope = slope * slope * (3 - 2 * slope);
                double ridge = 1.65 * Math.Exp(-((x + 8) * (x + 8) / 59 + (z - 4) * (z - 4) / 102)) +
                    0.82 * Math.Exp(-((x - 12) * (x - 12) / 49 + (z + 1) * (z + 1) / 76));
                double rolling = 0.12 * Math.Sin(0.52 * x + 0.26 * z) +
                    0.07 * Math.Sin(0.85 * z - 0.43 * x) + 0.29 * Math.Sin(0.26 * x + 0.14 * z);
                double horizon = slope * (0.82 + 0.58 * Math.Sin(0.2 * x + 0.11 * z)
                    + 0.23 * Math.Cos(0.32 * x - 0.27 * z));
                heights[iz, ix] = (float)((ridge + rolling + horizon - Base) / Range);
            }
            return heights;
        }
    }
}
