using System;
using UnityEngine;
using UnityEngine.Rendering;
using Object = UnityEngine.Object;

namespace GrassEngine
{
    // Static fields only update camera and trail uniforms. A moving highland
    // field also updates blocks that enter its cache beyond the visible range.
    internal sealed class MeadowRenderer : IDisposable
    {
        const int Near = 0, Mid = 1, Far = 2, Shadow = 3;
        static readonly int Roots = Shader.PropertyToID("_Roots");
        static readonly int Motion = Shader.PropertyToID("_Motion");
        static readonly int PreviousMotion = Shader.PropertyToID("_PreviousMotion");
        static readonly int Blend = Shader.PropertyToID("_Blend");
        static readonly int PreviousBlend = Shader.PropertyToID("_PreviousBlend");
        static readonly int PreviousTag = Shader.PropertyToID("_PreviousTag");
        static readonly int Visible = Shader.PropertyToID("_Visible");
        static readonly int Profile = Shader.PropertyToID("_Profile");
        static readonly int Viewer = Shader.PropertyToID("_Viewer");
        static readonly int Forward = Shader.PropertyToID("_Forward");
        static readonly int Planes = Shader.PropertyToID("_Planes");
        static readonly int Limits = Shader.PropertyToID("_Limits");
        static readonly int Lod = Shader.PropertyToID("_Lod");
        static readonly int Wind = Shader.PropertyToID("_Wind");
        static readonly int Trail = Shader.PropertyToID("_Trail");
        static readonly int TrailBounds = Shader.PropertyToID("_TrailBounds");
        static readonly int PrintCount = Shader.PropertyToID("_PrintCount");

        readonly Plane[] planes = new Plane[6];
        readonly Vector4[] packed = new Vector4[6];
        readonly Mesh[] meshes = new Mesh[3];
        readonly GraphicsBuffer[] lists = new GraphicsBuffer[4];
        readonly GraphicsBuffer[] draws = new GraphicsBuffer[4];
        readonly MaterialPropertyBlock[] blocks = new MaterialPropertyBlock[4];

        GraphicsBuffer roots, patches, accepted, dispatch, current, previous;
        GraphicsBuffer shape, previousShape;
        bool continuous;
        Material material;
        internal Material InstanceMaterial => material;
        ComputeShader compute;
        int patchKernel, tuftKernel, groupCount;
        float radius;
        Bounds bounds;
        ValleySward sward;
        Action<MeadowLayout, int, int> write;

        public void Build(MeadowLayout layout, ComputeShader kernels, Shader shader,
            Material source, float height, float width, ValleySward moving = null)
        {
            sward = moving;
            if (sward != null) write = WriteBlocks;
            compute = Object.Instantiate(kernels);
            compute.hideFlags = HideFlags.HideAndDontSave;
            patchKernel = compute.FindKernel("CullPatches");
            continuous = compute.HasKernel("CullTuftsSmooth");
            tuftKernel = compute.FindKernel(continuous ? "CullTuftsSmooth" : "CullTufts");
            material = source ? new Material(source) : new Material(shader);
            material.hideFlags = HideFlags.HideAndDontSave;
            material.enableInstancing = true;

            // Root offsets follow the terrain tangent. Allow gradients up to tan(70 degrees),
            // the full moving crown and the widest far blade under any legal configuration.
            radius = 3 * height + 1.5f * layout.Pitch + 2 * width + 0.02f;
            if (sward == null)
            {
                bounds.SetMinMax(new Vector3(layout.MinX, layout.MinY, layout.MinZ),
                    new Vector3(layout.MaxX, layout.MaxY, layout.MaxZ));
                bounds.Expand(2 * radius);
            }
            else UpdateBounds();

            int count = layout.Roots.Length;
            roots = new GraphicsBuffer(GraphicsBuffer.Target.Structured, count, 32);
            roots.SetData(layout.Roots);
            patches = new GraphicsBuffer(GraphicsBuffer.Target.Structured, layout.Patches.Length, 16);
            patches.SetData(layout.Patches);
            accepted = new GraphicsBuffer(GraphicsBuffer.Target.Append, layout.Patches.Length, 4);
            dispatch = new GraphicsBuffer(GraphicsBuffer.Target.IndirectArguments, 3, sizeof(uint));
            dispatch.SetData(new uint[] { 0, 1, 1 });
            var initial = new Vector4[count];
            current = new GraphicsBuffer(GraphicsBuffer.Target.Structured, count, 16);
            current.SetData(initial);
            previous = new GraphicsBuffer(GraphicsBuffer.Target.Structured, count, 16);
            previous.SetData(initial);
            // The original custom kernel contract remains usable. In that case both draws
            // read a single full-size placeholder and keep the old list-based handoff.
            int blendCount = continuous ? count : 1;
            shape = new GraphicsBuffer(GraphicsBuffer.Target.Structured, blendCount, 4);
            previousShape = new GraphicsBuffer(GraphicsBuffer.Target.Structured, blendCount, 4);
            if (!continuous)
            {
                var full = new uint[] { 0xfffffc00u };
                shape.SetData(full);
                previousShape.SetData(full);
            }

            groupCount = (layout.Patches.Length + 63) / 64;
            compute.SetInt("_PatchCount", layout.Patches.Length);
            compute.SetBuffer(patchKernel, "_Patches", patches);
            compute.SetBuffer(patchKernel, "_AcceptedPatches", accepted);
            compute.SetBuffer(tuftKernel, "_PatchIds", accepted);
            compute.SetBuffer(tuftKernel, Roots, roots);

            meshes[Near] = BuildMesh(MeadowLayout.BladesPerTuft, 4);
            meshes[Mid] = BuildMesh(8, 2);
            meshes[Far] = BuildMesh(4, 1);
            SetupDraw(Near, "_NearIds", 1);
            SetupDraw(Mid, "_MidIds", 1.36f);
            SetupDraw(Far, "_FarIds", 2.45f);
            SetupDraw(Shadow, "_ShadowIds", 1.36f);

            void SetupDraw(int slot, string name, float compensation)
            {
                lists[slot] = new GraphicsBuffer(GraphicsBuffer.Target.Append, sward == null ? layout.LivingTufts : count, 4);
                compute.SetBuffer(tuftKernel, name, lists[slot]);
                draws[slot] = new GraphicsBuffer(GraphicsBuffer.Target.IndirectArguments, 1,
                    GraphicsBuffer.IndirectDrawIndexedArgs.size);
                draws[slot].SetData(new[]
                {
                    new GraphicsBuffer.IndirectDrawIndexedArgs
                    {
                        indexCountPerInstance = meshes[slot == Shadow ? Mid : slot].GetIndexCount(0)
                    }
                });
                blocks[slot] = new MaterialPropertyBlock();
                blocks[slot].SetBuffer(Roots, roots);
                blocks[slot].SetBuffer(Visible, lists[slot]);
                blocks[slot].SetVector(Profile, new Vector4(layout.Pitch, width * 0.5f * compensation,
                    slot == Far ? 0.68f : 0.28f, continuous ? slot + 1 : 0));
            }
        }

        static Mesh BuildMesh(int blades, int segments)
        {
            var data = new TuftGeometry(blades, segments);
            var mesh = new Mesh { name = $"Meadow • {blades} blades × {segments} segments",
                hideFlags = HideFlags.HideAndDontSave };
            mesh.SetVertexBufferParams(data.Vertices.Length,
                new VertexAttributeDescriptor(VertexAttribute.Position, VertexAttributeFormat.Float32, 3),
                new VertexAttributeDescriptor(VertexAttribute.TexCoord0, VertexAttributeFormat.Float32, 2),
                new VertexAttributeDescriptor(VertexAttribute.TexCoord1, VertexAttributeFormat.Float32, 4),
                new VertexAttributeDescriptor(VertexAttribute.TexCoord2, VertexAttributeFormat.Float32, 2),
                new VertexAttributeDescriptor(VertexAttribute.TexCoord3, VertexAttributeFormat.Float32, 4, 1),
                new VertexAttributeDescriptor(VertexAttribute.TexCoord4, VertexAttributeFormat.Float32, 4, 1));
            mesh.SetVertexBufferData(data.Vertices, 0, 0, data.Vertices.Length);
            mesh.SetVertexBufferData(data.Parents, 0, 0, data.Parents.Length, 1);
            mesh.SetTriangles(data.Indices, 0);
            mesh.UploadMeshData(true);
            return mesh;
        }

        void WriteBlocks(MeadowLayout layout, int first, int count)
        {
            const int lanes = MeadowLayout.Edge * MeadowLayout.Edge;
            patches.SetData(layout.Patches, first, first, count);
            roots.SetData(layout.Roots, first * lanes, first * lanes, count * lanes);
        }

        void UpdateBounds()
        {
            var lo = sward.Low;
            var hi = sward.High;
            bounds.SetMinMax(new Vector3(lo.X, lo.Y, lo.Z), new Vector3(hi.X, hi.Y, hi.Z));
            bounds.Expand(2 * radius);
        }

        public void Submit(GrassField field, Camera camera, MeadowTrail trail)
        {
            float distance = Mathf.Max(1, field.drawDistance);
            Vector3 eye = camera.transform.position;
            if (sward != null)
            {
                if (sward.Move(eye.x, eye.z, write)) UpdateBounds();
                if (sward.Count == 0) return;
                distance = Mathf.Min(distance, ValleySward.Distance);
            }
            if (bounds.SqrDistance(eye) > distance * distance) return;
            float shadows = Mathf.Clamp(field.shadowDistance, 0, distance * 0.8f);
            GeometryUtility.CalculateFrustumPlanes(camera, planes);
            if (!GeometryUtility.TestPlanesAABB(planes, bounds) &&
                (shadows == 0 || bounds.SqrDistance(eye) > shadows * shadows)) return;

            for (int i = 0; i < planes.Length; i++)
            {
                Vector3 n = planes[i].normal;
                packed[i] = new Vector4(n.x, n.y, n.z, planes[i].distance);
            }

            Vector3 look = camera.transform.forward;
            float projection = 0.5f * camera.scaledPixelHeight * Mathf.Abs(camera.projectionMatrix.m11);
            Vector2 wind = field.windDirection.normalized;
            int tag = (Time.frameCount & 0x7fffff) + 1;
            float mid = Mathf.Max(1, field.midPixels);
            compute.SetVectorArray(Planes, packed);
            compute.SetVector(Viewer, new Vector4(eye.x, eye.y, eye.z, distance));
            compute.SetVector(Forward, new Vector4(look.x, look.y, look.z, projection));
            compute.SetVector(Lod, new Vector4(Mathf.Max(mid + 1, field.nearPixels), mid,
                camera.orthographic ? 1 : 0, Mathf.Clamp(field.windStrength, 0, 0.7f)));
            compute.SetVector(Limits, new Vector4(radius, shadows, tag,
                Mathf.Max(0.05f, field.interactionRadius)));
            compute.SetVector(Wind, new Vector4(wind.x, wind.y, Time.time, Mathf.Max(0, field.windSpeed)));
            compute.SetInt(PrintCount, trail.Count);
            compute.SetVector(TrailBounds, trail.Bounds);
            compute.SetVectorArray(Trail, trail.Points);

            (current, previous) = (previous, current);
            (shape, previousShape) = (previousShape, shape);
            compute.SetBuffer(tuftKernel, Motion, current);
            if (continuous) compute.SetBuffer(tuftKernel, Blend, shape);
            accepted.SetCounterValue(0);
            for (int i = 0; i < lists.Length; i++) lists[i].SetCounterValue(0);
            compute.Dispatch(patchKernel, groupCount, 1, 1);
            GraphicsBuffer.CopyCount(accepted, dispatch, 0);
            compute.DispatchIndirect(tuftKernel, dispatch);

            var rp = new RenderParams(material)
            {
                camera = camera, worldBounds = bounds, layer = field.gameObject.layer,
                receiveShadows = true, motionVectorMode = MotionVectorGenerationMode.Object
            };
            int prior = tag > 1 && (sward == null || sward.KeepMotion) ? tag - 1 : -1;
            for (int slot = Near; slot <= (shadows > 0 ? Shadow : Far); slot++)
            {
                // Unity 6 indexed indirect arguments place instanceCount after indexCountPerInstance.
                GraphicsBuffer.CopyCount(lists[slot], draws[slot], sizeof(uint));
                var block = blocks[slot];
                block.SetBuffer(Motion, current);
                block.SetBuffer(PreviousMotion, previous);
                block.SetBuffer(Blend, shape);
                block.SetBuffer(PreviousBlend, previousShape);
                block.SetFloat(PreviousTag, prior);
                rp.matProps = block;
                rp.shadowCastingMode = slot == Shadow ? ShadowCastingMode.ShadowsOnly : ShadowCastingMode.Off;
                Graphics.RenderMeshIndirect(rp, meshes[slot == Shadow ? Mid : slot], draws[slot]);
            }
        }

        public void Dispose()
        {
            roots?.Dispose(); patches?.Dispose(); accepted?.Dispose(); dispatch?.Dispose();
            current?.Dispose(); previous?.Dispose();
            shape?.Dispose(); previousShape?.Dispose();
            foreach (var buffer in lists) buffer?.Dispose();
            foreach (var buffer in draws) buffer?.Dispose();
            foreach (var mesh in meshes) if (mesh) Object.Destroy(mesh);
            if (material) Object.Destroy(material);
            if (compute) Object.Destroy(compute);
        }
    }
}
