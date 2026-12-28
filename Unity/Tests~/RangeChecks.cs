using System;
using System.Numerics;
using System.Collections.Generic;
using System.Runtime.InteropServices;

namespace GrassEngine
{
    internal static partial class ValleyGeometry
    {
        static void Require(bool valid, string message)
        {
            if (!valid) throw new InvalidOperationException(message);
        }

        // Every seam is joined by triangle edges. Only the innermost square
        // and outermost circle have open edges.
        static void Boundary(ValleyMesh mesh)
        {
            var edges = new HashSet<(int, int)>();
            void Visit(int a, int b)
            {
                if (!edges.Remove((b, a))) Require(edges.Add((a, b)), "Repeated directed edge");
            }
            for (int i = 0; i < mesh.Indices.Count; i += 3)
            {
                int a = mesh.Indices[i], b = mesh.Indices[i + 1], c = mesh.Indices[i + 2];
                Visit(a, b); Visit(b, c); Visit(c, a);
            }
            var last = Ranges[^1];
            Require(edges.Count == Perimeter + last.Count, "Open interior ridge edge");
            for (int i = 0; i < Perimeter; i++)
                Require(edges.Contains((i, (i + 1) % Perimeter)), "Open valley seam");
            for (int i = 0; i < last.Count; i++)
                Require(edges.Contains((last.Start + (i + 1) % last.Count, last.Start + i)), "Open outer seam");
        }

        public static void VerifyRange(ValleyLandscape map, ValleyMesh range, ValleyMesh woods, bool full)
        {
            Require(range.Vertices.Count <= CrestBudget && range.Indices.Count / 3 <= 95744, "Range budget exceeded");
            Require(range.Indices.Count == 3 * (range.Vertices.Count * 2 - Perimeter - Ranges[^1].Count),
                "Incomplete stitches");
            Require(woods.Vertices.Count <= 4 * ValleyWoods.MaxStands, "Timberline budget exceeded");
            Require((woods.Vertices.Count == 0) == (ValleyWoods.Density(map.Climate) == 0), "Wrong forest biome");
            for (int i = 0; i < Perimeter; i++)
                Require(range.Vertices[i].Equals(Border(map, i).Ground), "Land seam changed");
            for (int j = 1; j < Apron.Length && Apron[j] <= 13; j++)
            for (int i = 0; i < Ranges[j].Count; i++)
            {
                var edge = range.Vertices[i * (Perimeter / Ranges[j].Count)];
                var soil = range.Vertices[Ranges[j].Start + i];
                Require(soil.Color == edge.Color && soil.Data.Y == Math.Clamp(edge.Data.Y, 0, 1) &&
                    soil.Data.Z == edge.Data.Z, "Soil or winter cover changed at the valley boundary");
            }
            float maximum = 0;
            foreach (var v in range.Vertices)
            {
                Require(v.Normal.Y > 0 && float.IsFinite(v.Position.LengthSquared()) &&
                    float.IsFinite(v.Data.LengthSquared()) && v.Position.LengthSquared() < 14500 * 14500,
                    "Invalid horizon vertex");
                maximum = Math.Max(maximum, v.Position.Y);
            }
            if (map.Climate == ValleyClimate.LowlandFen) Require(maximum < 600, "Fen blocked by alpine rock");
            if (map.Climate == ValleyClimate.PineHighlands) Require(maximum > 1700, "Missing high peaks");
            for (int i = 0; i < range.Indices.Count; i += 3)
            {
                Vector3 a = range.Vertices[range.Indices[i]].Position;
                Vector3 b = range.Vertices[range.Indices[i+1]].Position;
                Vector3 c = range.Vertices[range.Indices[i+2]].Position;
                Require(Vector3.Cross(b - a, c - a).Y > 0, "Folded annulus");
            }
            if (!full) return;
            Boundary(range);
            var replay = new ValleyMesh();
            var forest = new ValleyMesh();
            Ridge(map, replay, 1, forest);
            static bool Same(ValleyMesh a, ValleyMesh b) =>
                CollectionsMarshal.AsSpan(a.Vertices).SequenceEqual(CollectionsMarshal.AsSpan(b.Vertices)) &&
                CollectionsMarshal.AsSpan(a.Indices).SequenceEqual(CollectionsMarshal.AsSpan(b.Indices));
            Require(Same(replay, range) && Same(forest, woods), "Mountain geometry changed on replay");
            Ridge(map, replay, 0.5f, forest);
            var higher = new ValleyMesh();
            Ridge(map, higher, 1.3f);
            for (int i = 0; i < Ranges[Apron.Length].Start; i++)
                Require(replay.Vertices[i].Equals(higher.Vertices[i]), "Relief moved the river");
            Require(higher.Vertices.Exists(v => v.Position.Y > maximum), "Relief failed to raise a summit");
            Console.WriteLine($"Ridge geometry, seams and replay passed for seed {map.Seed}. Maximum {maximum:F2} m.");
        }

        // Test-only control. Match all radial stations, uplift and climate, sampling
        // every station at the angular resolution of the bank and principal summit.
        public static ValleyMesh DenseReference(ValleyLandscape map, ValleyMesh optimized,
            List<float> sweep = null)
        {
            var rows = new Ring[Ranges.Length];
            for (int i = 0; i < rows.Length; i++)
                rows[i] = new Ring(i * Perimeter, Perimeter, Ranges[i].Band, Ranges[i].T);
            var dense = new ValleyMesh();
            BuildRanges(map, dense, 1, null, rows);

            var replay = new ValleyMesh();
            var splits = BuildRanges(map, replay, 1, null, Ranges);
            Require(replay.Vertices.Count == optimized.Vertices.Count, "Inconsistent refinement map");
            // Compare the highest projected ring crossing on 2048 rays from an
            // observer 42 m over the origin. Match the 900 px, 51 degree overview.
            var errors = new float[Perimeter];
            for (int i = 0; i < Perimeter; i++)
            {
                float Projection(Vector3 p) => (p.Y - 42) / MathF.Sqrt(p.X * p.X + p.Z * p.Z);
                float reference = -10, measured = -10;
                for (int j = Apron.Length; j < rows.Length; j++)
                {
                    Vector3 exact = dense.Vertices[rows[j].Start + i].Position;
                    reference = Math.Max(reference, Projection(exact));
                    var ring = Ranges[j];
                    int stride = Perimeter / ring.Count, cell = i / stride;
                    Vector3 a = optimized.Vertices[ring.Start + cell].Position;
                    Vector3 b = optimized.Vertices[ring.Start + (cell + 1) % ring.Count].Position;
                    int split = splits[ring.Start + cell];
                    if (split != 0)
                    {
                        var refined = i % stride == 0 ? a : optimized.Vertices[split + i % stride - 1].Position;
                        measured = Math.Max(measured, Projection(refined));
                        continue;
                    }
                    float alongA = a.X * exact.Z - a.Z * exact.X;
                    float alongB = b.X * exact.Z - b.Z * exact.X;
                    float t = alongA / (alongA - alongB);
                    measured = Math.Max(measured, Projection(Vector3.Lerp(a, b, t)));
                }
                errors[i] = Math.Abs(measured - reference) * 450 / MathF.Tan(51 * MathF.PI / 360);
            }
            Array.Sort(errors);
            Require(float.IsFinite(errors[^1]), "Invalid envelope estimate");
            if (sweep != null)
            {
                sweep.AddRange(errors);
                return dense;
            }
            Console.WriteLine($"Full angular sampling: {dense.Indices.Count / 3} triangles. Ring envelope error at 900p " +
                $"median {errors[Perimeter/2]:F3} px, p95 {errors[Perimeter*95/100]:F3} px, max {errors[Perimeter-1]:F3} px.");
            return dense;
        }
    }
}
