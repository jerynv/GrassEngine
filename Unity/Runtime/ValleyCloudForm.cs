// Ellipsoid recipes and distance encoding adapted from Lovis Odin's Cloud Lab.
// Distances here and in the shaders are kilometres. See Third Party Notices.md.
using System;
using System.Numerics;
using static System.Math;

namespace GrassEngine
{
    public enum CloudFamily
    {
        Automatic, Cumulus, Cumulonimbus, Cirrus, Lenticular, Mammatus,
        Stratocumulus, Supercell, SeaOfClouds, Classic
    }

    internal sealed class ValleyCloudForm
    {
        public const int Width = 112, Height = 80, Depth = 112, Cells = 96;
        public readonly byte[] Data;
        public readonly CloudFamily Family;
        public readonly Vector4 Span, Offset;
        public readonly float Extinction, Altitude, Distance;
        readonly double sx, sy, sz, center;
        uint state;

        public static int WeatherSeed(int landscapeSeed, bool followLandscape, int authoredSeed) =>
            followLandscape ? unchecked(landscapeSeed - 1337 + 18) : authoredSeed;

        // Give storm cells more weight over a warm wet valley. Stable winter air
        // favours wave clouds over a ridge and inversions over the lowlands.
        public static CloudFamily Resolve(CloudFamily choice, int weatherSeed, int landscapeSeed,
            ValleyClimate climate, ValleySeason season)
        {
            if (choice != CloudFamily.Automatic) return choice;
            uint roll = GroveRandom.Mix((uint)weatherSeed ^ GroveRandom.Mix((uint)landscapeSeed)) % 100;
            bool winter = season == ValleySeason.Winter;
            bool wet = climate == ValleyClimate.WetGlen || climate == ValleyClimate.LowlandFen;
            bool ridge = climate == ValleyClimate.PineHighlands || climate == ValleyClimate.RedGorge;
            if (roll < 3 && !winter) return CloudFamily.Supercell;
            if (roll < 8 && !winter) return CloudFamily.Mammatus;
            if (roll < (wet ? 26 : 15) && !winter) return CloudFamily.Cumulonimbus;
            if (roll < (winter ? 23 : 15) || (wet && roll < 35)) return CloudFamily.SeaOfClouds;
            if (ridge && roll < (winter ? 54 : 30)) return CloudFamily.Lenticular;
            if (roll < (winter ? 68 : wet ? 53 : 36)) return CloudFamily.Stratocumulus;
            if (roll < (winter ? 85 : 52)) return CloudFamily.Cirrus;
            return CloudFamily.Cumulus;
        }

        public ValleyCloudForm(CloudFamily family, int seed, byte[] reuse = null)
        {
            const int size = Width * Height * Depth;
            if (reuse != null && reuse.Length != size) throw new ArgumentException("Invalid cloud grid", nameof(reuse));
            Data = reuse ?? new byte[size];
            if (reuse != null) Array.Clear(Data, 0, size);
            Family = family;
            state = (uint)seed;
            Offset = new Vector4((float)Random(), (float)Random(), (float)Random(), (int)family - 1);
            // Cloud Lab's spans, origins and extinction. Adjust the base and
            // stand-off for a ground observer looking across the valley.
            (double x, double y, double z, double oy, float extinction, float altitude, float distance) preset = family switch
            {
                CloudFamily.Cumulus => (11.6, 7.5, 11.6, 2, 36f, 2.21f, 8.7f),
                CloudFamily.Cumulonimbus => (21, 14, 17, 5, 24f, 1.97f, 16.6f),
                CloudFamily.Cirrus => (24, 9, 17, 3, 2.25f, 5.44f, 13.7f),
                CloudFamily.Lenticular => (16, 8, 12, 2, 19f, 2.94f, 10.7f),
                CloudFamily.Mammatus => (21, 9, 21, 2.2, 19f, 2.32f, 10.1f),
                CloudFamily.Stratocumulus => (21, 6, 21, 1.1, 20f, 2.4f, 7.6f),
                CloudFamily.Supercell => (23, 12, 21, 3.3, 27f, 1.65f, 15.3f),
                CloudFamily.SeaOfClouds => (24, 7, 24, 1.3, 21f, 1.6f, 6.9f),
                _ => throw new ArgumentOutOfRangeException(nameof(family))
            };
            var (x, y, z, oy, extinction, altitude, distance) = preset;
            sx = Width / x;
            sy = Height / y;
            sz = Depth / z;
            center = oy;
            Span = new Vector4((float)x, (float)y, (float)z, (float)oy);
            Extinction = extinction;
            Altitude = altitude;
            Distance = distance;
            switch (family)
            {
                case CloudFamily.Cumulus: Cumulus(); break;
                case CloudFamily.Cumulonimbus: Cumulonimbus(); break;
                case CloudFamily.Cirrus: Cirrus(); break;
                case CloudFamily.Lenticular: Lenticular(); break;
                case CloudFamily.Mammatus: Mammatus(); break;
                case CloudFamily.Stratocumulus: Stratocumulus(); break;
                case CloudFamily.Supercell: Supercell(); break;
                case CloudFamily.SeaOfClouds: Sea(); break;
            }
        }

        // Same unsigned wrapping and draw order as engine/forms.mjs.
        double Random()
        {
            unchecked
            {
                uint n = state += 0x6D2B79F5u;
                uint v = (n ^ (n >> 15)) * (1 | n);
                v ^= v + (v ^ (v >> 7)) * (61 | v);
                return (v ^ (v >> 14)) / 4294967296.0;
            }
        }

        double Jitter(double amount) => (2 * Random() - 1) * amount;
        static double Square(double x) => x * x;

        void Puff(double x, double y, double z, double rx, double ry, double rz, double k = .095)
        {
            const double gain = 127.5 / .84;
            double r = Min(rx, Min(ry, rz)), rel = 1 + Min(.86, .49 / r);
            double cx = x * sx + Width * .5 - .5, cy = (y - center) * sy + Height * .5 - .5;
            double cz = z * sz + Depth * .5 - .5;
            double ax = rx * sx, ay = ry * sy, az = rz * sz;
            int x0 = Max(0, (int)Floor(cx - ax * rel)), x1 = Min(Width, (int)Ceiling(cx + ax * rel) + 1);
            int y0 = Max(0, (int)Floor(cy - ay * rel)), y1 = Min(Height, (int)Ceiling(cy + ay * rel) + 1);
            int z0 = Max(0, (int)Floor(cz - az * rel)), z1 = Min(Depth, (int)Ceiling(cz + az * rel) + 1);
            double width = k * gain;
            for (int l = z0; l < z1; l++)
            {
                double dz = Square((l - cz) / az);
                for (int j = y0; j < y1; j++)
                {
                    double d = dz + Square((j - cy) / ay);
                    if (d > rel * rel) continue;
                    int index = (l * Height + j) * Width + x0;
                    for (int m = x0; m < x1; m++, index++)
                    {
                        double dist = d + Square((m - cx) / ax);
                        if (dist > rel * rel) continue;
                        double v = 127.5 + gain * r * (1 - Sqrt(dist));
                        byte b = Data[index];
                        double t = Max(0, width - Abs(b - v));
                        Data[index] = (byte)Min(255, Max(v, b) + .25 * t * t / width + .5);
                    }
                }
            }
        }

        void Cumulus()
        {
            double tilt = Jitter(.17), crown = Jitter(.42);
            void Head(double x, double y, double z, double r, double h, double d, int n)
            {
                double s = 1 + Jitter(.135);
                x += Jitter(.23);
                x += tilt * y;
                double age = Max(0, y - 1);
                y += Jitter(.15);
                y += crown * age * .5;
                z += Jitter(.26);
                r *= s;
                h *= s;
                d *= s;
                Puff(x, y, z, r, h, d);
                for (int i = 0; i < n; i++)
                {
                    double a = Random() * PI * 2, v = Random() * 1.44 - .52, u = Sqrt(1 - v * v);
                    double size = .19 + Random() * .34, spread = 1 - size * .67 + Random() * .23;
                    double b = r * size;
                    Puff(x + r * spread * u * Cos(a), y + h * v * spread, z + d * u * Sin(a) * spread,
                        b, b * (.78 + Random() * .51), b * (.84 + Random() * .3), .063);
                }
            }

            Puff(0, .48, .05, 2.9, .63, 1.63);
            for (int i = 0; i < 23; i++)
            {
                double x = Jitter(3.12), r = .38 + Random() * .65;
                double z = Jitter(1.35) * Sqrt(1 - Square(x / 3.5));
                Puff(x, .32 + Random() * .28, z, r * 1.33, .36 + r * .25, r * .96);
            }
            Head(-2.47, .84, .07, .83, .68, .83, 13);
            Head(-1.84, 1.27, .35, .85, .84, .89, 12);
            Head(-1.25, 1.18, -.61, .77, .90, .83, 13);
            Head(-.72, 1.87, .11, 1.16, 1.46, 1.15, 19);
            Head(-.58, 3, .22, 1.02, 1.12, .97, 18);
            Head(.47, 1.85, .43, 1.27, 1.54, 1.34, 18);
            Head(.75, 2.78, .53, .86, .91, .98, 15);
            Head(.17, 1.21, -1.03, 1.03, 1.14, .89, 17);
            Head(1.51, 1.5, -.44, 1.06, 1.11, .96, 17);
            Head(2.3, 1, .3, .88, .89, .72, 14);
            Head(3.1, .6, .25, .62, .48, .57, 8);
            for (int i = 0; i < 26; i++)
            {
                double a = Random() * PI * 2, b = .16 + .43 * Random();
                Puff(3.57 * Cos(a) + Jitter(.46), Random() * .76, 1.92 * Sin(a) + Jitter(.32), b, .47 * b, b * .7);
            }
        }

        void Cumulonimbus()
        {
            double shear = .86 + Jitter(.58);
            Puff(-.72, .91, 0, 5.08, 1.19, 3.02);
            for (int i = 0; i < 34; i++)
            {
                double x = Jitter(4.6), z = Jitter(1.96), h = .75 + Square(Random()) * 3.57;
                Puff(x, .61 * h, z, .72 + Random(), .63 * h, .67 + Random());
            }
            for (int i = 0; i < 17; i++)
            {
                double a = i * 2.399, w = Random() * 2.37;
                double x = -1.9 + w * Cos(a), z = w * Sin(a);
                double h = 8.69 - w * .84 + Jitter(1.26), r = 1.03 + Jitter(.34);
                Puff(x + shear * .5, h * .51, z, r, h * .51, r);
                for (int j = 0; j < 14; j++)
                {
                    double y = 1.06 + Random() * (h - .72), b = .46 + Random() * .69;
                    Puff(x + shear * y * .137 + Jitter(r), y, z + Jitter(r), b, b * 1.21, b, .17);
                }
            }
            Puff(.67, 8.3, .49, 7.12, 1.07, 3.6, .2);
            for (int i = 0; i < 26; i++)
            {
                double x = Jitter(5.86) + .78, r = Random() * .91 + .53;
                Puff(x, 8.26 + Jitter(.42), Jitter(2.18), r * 2, r * .58, r, .14);
            }
            Puff(-1.33, 9.03, -.35, 2.3, 1.23, 1.74);
        }

        void Cirrus()
        {
            for (int i = 0; i < 17; i++)
            {
                double x = Jitter(4.1), y = 3 + Jitter(1.51), z = Jitter(4.2), l = 2.24 + Random() * 3.7;
                Puff(x, y, z, l, .27 + Random() * .24, .57 + Random() * 1.51);
                Puff(x - l * .64, y - .04, z, l * .62, .24, .6);
            }
        }

        void Lenticular()
        {
            int layers = 4 + (int)(2 * Random());
            double shift = Jitter(.62);
            for (int i = 0; i < layers; i++)
            {
                double t = (double)i / (layers - 1);
                double r = 4.2 - t * 1.17 + .79 * Sin(t * 4.64) + Jitter(.31);
                double y = 1.02 + 2.41 * t, x = shift * (i - 1) + Jitter(.28);
                Puff(x, y, Jitter(.24), r, .25 + (1 - t) * .16, r * .67);
                Puff(x + .12, y - .12, Jitter(.15), r * .84, .21, r * .56);
            }
        }

        void Mammatus()
        {
            Puff(0, 4.23, 1.44, 8.82, 1.10, 7.42);
            for (int j = -3; j <= 6; j++)
            for (int i = -5; i <= 5; i++)
            {
                double x = 1.57 * (i + .5 * (j & 1)) + Jitter(.34), z = j * 1.42 + Jitter(.39);
                if (Sqrt(Square(x * .93) + Square(z - 1.7)) > 7.95 + Jitter(.8)) continue;
                double r = .70 + Random() * .4, h = 1.17 + Random() * 1.09 + .18 * Sin(i * .9 + j * .64);
                Puff(x, 3.29 + Jitter(.23), z, r, h, r * .96, .14);
                if (Random() < .32) Puff(x + .57, 3.18, z - .51, r * .58, h * .78, r * .52, .15);
            }
        }

        void Stratocumulus()
        {
            for (int i = -5; i <= 5; i++)
            for (int j = -6; j <= 6; j++)
            {
                if (Random() < .21) continue;
                double x = i * 2.12 + Jitter(.73), z = j * 1.86 + .48 * Sin(x * .92 + j * .8) + Jitter(.23);
                double r = .66 + Random() * .84;
                Puff(x, .83 + Jitter(.13), z, 1.36 * r, .54 * r, .75 * r, .14);
                Puff(x - .63, .94 + Jitter(.24), z + .16, r, .47 * r, .57 * r);
            }
        }

        void Supercell()
        {
            Puff(-.53, 3.7, 0, 3.9, 3, 3.7);
            Puff(.24, 6.3, .34, 8.64, 1.45, 6.23);
            Puff(-1.21, 1.23, -.6, 2.07, 1.14, 1.86);
            for (int i = 0; i < 90; i++)
            {
                double a = i * .37, h = .5 + Random() * 5.32;
                double w = 1.19 + h * .9 + Jitter(.43), b = .51 + Random() * 1.04;
                Puff(-1 + h * .22 + Cos(a) * w, h, Sin(a) * w * .83, b * 1.36, b * .53, b * 1.23, .12);
            }
            for (int i = 0; i < 22; i++)
            {
                double a = i * .22;
                Puff(-.48 + 2.97 * Cos(a), 1.15 + Jitter(.43), 2.67 * Sin(a), .77, .46 + Random() * .51, .81);
            }
        }

        void Sea()
        {
            for (int i = 0; i < 138; i++)
            {
                double x = Jitter(12), z = Jitter(12), r = .34 + Random() * 1.42;
                double h = .52 + Pow(Random(), 3) * 1.74;
                Puff(x, 1.05, z, r, h, r, .21);
                Puff(x + .59, 1.08 + h * .35, z + .34, r * .61, h * .59, r * .6);
            }
        }
    }
}
