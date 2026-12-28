using System;
using UnityEngine;

namespace GrassEngine
{
    /// <summary>Static world-space meadow. Rebuild after editing terrain, footprint or density.</summary>
    [DisallowMultipleComponent, DefaultExecutionOrder(1000)]
    public sealed class GrassField : MonoBehaviour
    {
        [Header("Field • metres, baked on Rebuild")]
        public Vector2 size = new Vector2(48, 48);
        [Range(1, 12)] public float tuftsPerMetre = 6;
        [Range(0.05f, 1.6f)] public float bladeHeight = 0.42f;
        [Range(0.003f, 0.05f)] public float bladeWidth = 0.014f;
        public int seed = 1337;
        public Terrain ground;
        [Range(0, 70)] public float maxSlope = 45;
        [Tooltip("Readable texture. Red controls density in field UV coordinates.")]
        public Texture2D densityMask;

        [Header("Visibility")]
        [Tooltip("One non-XR camera. Uses the MainCamera tag if empty.")]
        public Camera viewCamera;
        [Tooltip("Maximum distance in metres. Individual tufts taper across the outer part of this range.")]
        [Min(1)] public float drawDistance = 65;
        [Tooltip("Nearby off-screen casters fade independently. Set to zero to skip the shadow draw.")]
        [Min(0)] public float shadowDistance = 12;
        [Tooltip("Projected tuft height in pixels where the near mesh finishes changing into the mid mesh.")]
        [Min(1)] public float nearPixels = 38;
        [Tooltip("Projected tuft height in pixels where the mid mesh finishes changing into the far mesh.")]
        [Min(1)] public float midPixels = 13;

        [Header("Wind and footsteps")]
        public Vector2 windDirection = new Vector2(1, 0.35f);
        [Range(0, 0.7f)] public float windStrength = 0.24f;
        [Min(0)] public float windSpeed = 2.4f;
        [Tooltip("A point near the feet. Move it through the field to leave a recovering track.")]
        public Transform interactor;
        [Min(0.05f)] public float interactionRadius = 0.48f;
        [Range(0, 5)] public float recoverySeconds = 1.45f;

        [Header("Optional overrides")]
        public Material material;
        public ComputeShader culling;

        public int TuftCount { get; private set; }
        public int PatchCount { get; private set; }
        public int CandidateBlades => TuftCount * MeadowLayout.BladesPerTuft;

        MeadowRenderer rendererState;
        ValleySward sward;
        readonly MeadowTrail trail = new MeadowTrail();

        // Runtime procedural fields share the original CPU data. Avoid a texture upload and
        // per-root native readback for a mask that already exists in managed memory.
        internal MeadowGround GeneratedGround { get; set; }
        internal ValleyHighlands Highlands { get; set; }
        internal Func<float, float, float> GeneratedMask { get; set; }
        internal Material InstanceMaterial => rendererState?.InstanceMaterial;

        void OnEnable() => Rebuild();

        [ContextMenu("Rebuild")]
        public void Rebuild()
        {
            Release();
            if (!isActiveAndEnabled || !Application.isPlaying) return;
            if (!SystemInfo.supportsComputeShaders || !SystemInfo.supportsInstancing ||
                !SystemInfo.supportsIndirectArgumentsBuffer)
            {
                Debug.LogError("Grass Engine needs compute shaders, instancing and indirect arguments.", this);
                return;
            }

            try
            {
                var kernel = culling ? culling : Resources.Load<ComputeShader>("GrassEngine/GrassCull");
                var shader = material ? material.shader : Resources.Load<Shader>("GrassEngine/Grass");
                if (!kernel || !shader || !shader.isSupported)
                    throw new InvalidOperationException("Grass resources unavailable. Use a Unity 6 URP project.");
                if (densityMask && !densityMask.isReadable)
                    throw new InvalidOperationException("Enable Read/Write on the density mask.");

                Vector3 p = transform.position;
                float yaw = transform.eulerAngles.y * Mathf.Deg2Rad;
                var terrain = ground ? SampleWindow(ground, p, yaw, size) : GeneratedGround;
                float height = Mathf.Clamp(bladeHeight, 0.05f, 1.6f);
                float width = Mathf.Clamp(bladeWidth, 0.003f, 0.05f);
                if (Highlands != null)
                {
                    sward = new ValleySward(Highlands, new System.Numerics.Vector3(p.x, p.y, p.z),
                        Mathf.Clamp(tuftsPerMetre, 1, 5), height, Mathf.Clamp(maxSlope, 0, 70));
                    Camera camera = viewCamera ? viewCamera : Camera.main;
                    var eye = camera ? camera.transform.position : p;
                    sward.Move(eye.x, eye.z);
                }
                var layout = sward?.Layout ?? new MeadowLayout(p.x, p.y, p.z, yaw, size.x, size.y,
                    Mathf.Clamp(tuftsPerMetre, 1, 12), height, seed, Mathf.Clamp(maxSlope, 0, 70),
                    terrain, densityMask ? (Func<float, float, float>)SampleMask : GeneratedMask);
                TuftCount = sward?.Count ?? layout.LivingTufts;
                PatchCount = layout.Patches.Length;
                if (TuftCount == 0 && sward == null) return;

                // Keep a reference even if allocation fails partway through.
                rendererState = new MeadowRenderer();
                rendererState.Build(layout, kernel, shader, material, height, width, sward);
            }
            catch (Exception ex)
            {
                Release();
                Debug.LogException(ex, this);
            }
        }

        float SampleMask(float u, float v) => Mathf.Clamp01(densityMask.GetPixelBilinear(u, v).r);

        // Extract only the overlapped height samples and cells, even on large terrains.
        static MeadowGround SampleWindow(Terrain terrain, Vector3 center, float yaw, Vector2 dimensions)
        {
            TerrainData data = terrain.terrainData;
            if (!data) throw new InvalidOperationException("The assigned Terrain has no TerrainData.");
            Vector3 origin = terrain.GetPosition();
            Vector3 step = data.heightmapScale;
            int cells = data.heightmapResolution - 1;
            if (data.holesResolution != cells || step.x <= 0 || step.z <= 0)
                throw new InvalidOperationException("Invalid terrain resolution or dimensions.");
            float c = Mathf.Abs(Mathf.Cos(yaw)), s = Mathf.Abs(Mathf.Sin(yaw));
            float ex = 0.5f * (dimensions.x * c + dimensions.y * s);
            float ez = 0.5f * (dimensions.y * c + dimensions.x * s);
            int x0 = Mathf.Clamp(Mathf.FloorToInt((center.x - origin.x - ex) / step.x), 0, cells);
            int z0 = Mathf.Clamp(Mathf.FloorToInt((center.z - origin.z - ez) / step.z), 0, cells);
            int x1 = Mathf.Clamp(Mathf.CeilToInt((center.x - origin.x + ex) / step.x), 0, cells);
            int z1 = Mathf.Clamp(Mathf.CeilToInt((center.z - origin.z + ez) / step.z), 0, cells);
            if (x1 <= x0 || z1 <= z0)
                throw new InvalidOperationException("Move the grass field over its assigned Terrain.");
            return new MeadowGround(data.GetHeights(x0, z0, x1 - x0 + 1, z1 - z0 + 1),
                data.GetHoles(x0, z0, x1 - x0, z1 - z0),
                origin.x + x0 * step.x, origin.y, origin.z + z0 * step.z, step.x, step.z, data.size.y);
        }

        void LateUpdate()
        {
            if (rendererState == null) return;
            trail.Update(interactor, interactionRadius, recoverySeconds, Time.deltaTime);
            Camera camera = viewCamera ? viewCamera : Camera.main;
            if (!camera || !camera.isActiveAndEnabled || camera.stereoEnabled ||
                (camera.cullingMask & (1 << gameObject.layer)) == 0) return;
            rendererState.Submit(this, camera, trail);
            if (sward != null) TuftCount = sward.Count;
        }

        void OnDisable() => Release();

        void Release()
        {
            rendererState?.Dispose();
            rendererState = null;
            sward = null;
            TuftCount = PatchCount = 0;
            trail.Clear();
        }

        void OnDrawGizmosSelected()
        {
            Color oldColor = Gizmos.color;
            Matrix4x4 old = Gizmos.matrix;
            Gizmos.color = new Color(0.62f, 0.9f, 0.28f, 1);
            Gizmos.matrix = Matrix4x4.TRS(transform.position,
                Quaternion.Euler(0, transform.eulerAngles.y, 0), Vector3.one);
            Gizmos.DrawWireCube(new Vector3(0, bladeHeight * 0.5f, 0),
                new Vector3(size.x, bladeHeight, size.y));
            Gizmos.matrix = old;
            Gizmos.color = oldColor;
        }
    }

    internal sealed class MeadowTrail
    {
        public readonly Vector4[] Points = new Vector4[16];
        public int Count { get; private set; }
        public Vector4 Bounds { get; private set; }
        float untilNext;

        public void Clear()
        {
            Count = 0;
            untilNext = 0;
        }

        public void Update(Transform contact, float radius, float lifetime, float dt)
        {
            untilNext -= dt;
            int kept = 0;
            if (lifetime > 0)
            {
                float decay = dt / lifetime;
                for (int i = 0; i < Count; i++)
                {
                    Vector4 p = Points[i];
                    p.w -= decay;
                    if (p.w > 0) Points[kept++] = p;
                }
            }
            Count = kept;
            if (contact)
            {
                if (Count == 0 || untilNext <= 0)
                {
                    Count = Mathf.Min(Count + 1, Points.Length);
                    for (int i = Count - 1; i > 0; i--) Points[i] = Points[i - 1];
                    untilNext = lifetime / (Points.Length - 1);
                }
                Vector3 p = contact.position;
                Points[0] = new Vector4(p.x, p.y, p.z, 1);
            }
            if (Count == 0) return;
            float x0 = Points[0].x, z0 = Points[0].z, x1 = x0, z1 = z0;
            for (int i = 1; i < Count; i++)
            {
                x0 = Mathf.Min(x0, Points[i].x); z0 = Mathf.Min(z0, Points[i].z);
                x1 = Mathf.Max(x1, Points[i].x); z1 = Mathf.Max(z1, Points[i].z);
            }
            float r = Mathf.Max(0.05f, radius);
            Bounds = new Vector4(x0 - r, z0 - r, x1 + r, z1 + r);
        }
    }
}
