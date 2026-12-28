using System;
using UnityEngine;
using UnityEngine.Experimental.Rendering;
using UnityEngine.Rendering;
using Object = UnityEngine.Object;
using V3 = System.Numerics.Vector3;
using V4 = System.Numerics.Vector4;

namespace GrassEngine
{
    // All resources belong to one RiverValley. Weather changes replace the
    // contents of the volumes, not the terrain, plant buffers or materials.
    internal sealed class RiverClouds : IDisposable
    {
        const GraphicsFormat Format = GraphicsFormat.R8G8B8A8_UNorm;
        static readonly int Sun = Shader.PropertyToID("_CloudSun");
        static readonly int ColorId = Shader.PropertyToID("_CloudColor");
        static readonly int Basis = Shader.PropertyToID("_CloudBasis");
        static readonly int Air = Shader.PropertyToID("_CloudAir");
        static readonly int Center = Shader.PropertyToID("_CloudCenter");
        static readonly int Map = Shader.PropertyToID("_CloudMap");
        static readonly int Tile = Shader.PropertyToID("_CloudTile");
        static readonly int Result = Shader.PropertyToID("_CloudResult");
        static readonly int FrameA = Shader.PropertyToID("_CloudA");
        static readonly int FrameB = Shader.PropertyToID("_CloudB");

        public Material Sky { get; private set; }
        public bool Lost => Sky && (!field.IsCreated() || !light.IsCreated() ||
            !frames[clock.A].IsCreated() || !frames[clock.B].IsCreated());
        readonly RenderTexture[] frames = new RenderTexture[3];
        readonly ValleyCloudClock clock = new ValleyCloudClock();
        RenderTexture field, light;
        Texture3D cells, scaffold;
        ComputeShader shader;
        int densityKernel, lightKernel, mapKernel, holdKernel;
        ValleyCloudForm form;
        ValleyCloudSky sky;
        int seed;
        CloudLight live;
        float density, erosion;
        ValleySeason currentSeason;

        static V3 Direction(Vector3 v) => new V3(v.x, v.y, v.z);
        static Vector4 Vector(V4 v) => new Vector4(v.X, v.Y, v.Z, v.W);
        static Vector4 WithTime(V4 v, float time) => new Vector4(v.X, v.Y, v.Z, time);

        static RenderTexture Buffer(string name, int width, int height, int depth = 1)
        {
            var descriptor = new RenderTextureDescriptor(width, height, Format, 0)
            {
                dimension = depth > 1 ? TextureDimension.Tex3D : TextureDimension.Tex2D,
                volumeDepth = depth,
                enableRandomWrite = true,
                useMipMap = depth > 1,
                autoGenerateMips = false,
                msaaSamples = 1
            };
            var texture = new RenderTexture(descriptor)
            {
                name = name, hideFlags = HideFlags.DontSave, wrapMode = TextureWrapMode.Clamp,
                filterMode = depth > 1 ? FilterMode.Trilinear : FilterMode.Bilinear
            };
            if (texture.Create()) return texture;
            Object.Destroy(texture);
            throw new InvalidOperationException("Could not allocate " + name);
        }

        void Initialize()
        {
            if (!SystemInfo.supportsComputeShaders || !SystemInfo.supports3DTextures ||
                !SystemInfo.supports3DRenderTextures || !SystemInfo.IsFormatSupported(Format, GraphicsFormatUsage.LoadStore))
                throw new NotSupportedException("Requires writable RGBA8 volumes");
            var program = Resources.Load<ComputeShader>("GrassEngine/ValleyCloudBake");
            var skyShader = Resources.Load<Shader>("GrassEngine/ValleyCloudSky");
            var bytes = Resources.Load<TextAsset>("GrassEngine/CloudCells");
            const int n = ValleyCloudForm.Cells;
            if (!program || !skyShader || !skyShader.isSupported || !bytes || bytes.dataSize != n * n * n * 4)
                throw new InvalidOperationException("Missing sky shader or cellular noise tile");
            Sky = new Material(skyShader) { name = "Valley sky", hideFlags = HideFlags.DontSave };
            shader = Object.Instantiate(program);
            shader.hideFlags = HideFlags.DontSave;
            densityKernel = shader.FindKernel("CloudDensityBake");
            lightKernel = shader.FindKernel("CloudLightBake");
            mapKernel = shader.FindKernel("CloudMapBake");
            holdKernel = shader.FindKernel("CloudHold");

            cells = new Texture3D(n, n, n, Format, TextureCreationFlags.None)
            {
                name = "Cloud cells", hideFlags = HideFlags.DontSave,
                wrapMode = TextureWrapMode.Repeat, filterMode = FilterMode.Bilinear
            };
            cells.SetPixelData(bytes.GetData<byte>(), 0);
            cells.Apply(false, true);
            scaffold = new Texture3D(ValleyCloudForm.Width, ValleyCloudForm.Height, ValleyCloudForm.Depth,
                GraphicsFormat.R8_UNorm, TextureCreationFlags.None)
            {
                name = "Cloud scaffold", hideFlags = HideFlags.DontSave,
                wrapMode = TextureWrapMode.Clamp, filterMode = FilterMode.Bilinear
            };
            field = Buffer("Cloud density", ValleyCloudSky.FieldWidth,
                ValleyCloudSky.FieldHeight, ValleyCloudSky.FieldWidth);
            light = Buffer("Cloud visibility", ValleyCloudSky.LightWidth,
                ValleyCloudSky.LightHeight, ValleyCloudSky.LightWidth);
            shader.SetTexture(densityKernel, "_CloudForm", scaffold);
            shader.SetTexture(densityKernel, "_CloudCells", cells);
            shader.SetTexture(densityKernel, "_CloudOutput", field);
            shader.SetTexture(lightKernel, "_CloudField", field);
            shader.SetTexture(lightKernel, "_CloudOutput", light);
            shader.SetTexture(mapKernel, "_CloudCells", cells);
            shader.SetTexture(mapKernel, "_CloudField", field);
            shader.SetTexture(mapKernel, "_CloudLight", light);
            Sky.SetTexture("_CloudCells", cells);
        }

        void UploadForm(CloudFamily family, int weatherSeed)
        {
            seed = weatherSeed;
            form = new ValleyCloudForm(family, seed, form?.Data);
            bool blanket = family == CloudFamily.SeaOfClouds || family == CloudFamily.Stratocumulus;
            var wrap = blanket ? TextureWrapMode.Repeat : TextureWrapMode.Clamp;
            scaffold.wrapModeU = scaffold.wrapModeW = wrap;
            field.wrapModeU = field.wrapModeW = wrap;
            light.wrapModeU = light.wrapModeW = wrap;
            scaffold.SetPixelData(form.Data, 0);
            scaffold.Apply(false, false);
        }

        void Bake(int kernel, RenderTexture target)
        {
            shader.SetVector("_CloudVoxel", new Vector4(1f / target.width, 1f / target.height,
                1f / target.volumeDepth, 0));
            shader.Dispatch(kernel, target.width / 4, target.height / 4, target.volumeDepth / 4);
            target.GenerateMips();
        }

        RenderTexture Frame(int index)
        {
            if (!frames[index] || !frames[index].IsCreated() || frames[index].width != sky.MapWidth)
            {
                if (frames[index]) Object.Destroy(frames[index]);
                frames[index] = Buffer("Cloud sky " + index, sky.MapWidth, sky.MapHeight);
                frames[index].wrapModeU = TextureWrapMode.Repeat;
            }
            return frames[index];
        }

        void Preserve(int first, int second, float blend)
        {
            shader.SetTexture(holdKernel, FrameA, frames[first]);
            shader.SetTexture(holdKernel, FrameB, frames[second]);
            shader.SetTexture(holdKernel, Result, Frame(clock.Preserve));
            shader.SetVector(Tile, new Vector4(0, 0, 0, blend));
            shader.Dispatch(holdKernel, sky.MapWidth / 8, sky.MapHeight / 8, 1);
        }

        void Project()
        {
            shader.SetVector(Center, WithTime(sky.Center, clock.BakeTime));
            shader.SetVector(Tile, new Vector4(1f / sky.MapWidth, 1f / sky.MapHeight, clock.First, clock.Count));
            shader.SetTexture(mapKernel, Result, Frame(clock.Target));
            shader.Dispatch(mapKernel, sky.MapWidth / 8, sky.MapHeight / 8 / ValleyCloudSky.Slices * clock.Count, 1);
        }

        public void Tick(RiverValley settings, float yaw, Vector3 origin, Light key, Material water, float dt)
        {
            if (!Sky) Initialize();
            var direction = key ? Direction(-key.transform.forward) : ValleyCloudSky.Daylight;
            Color color = key ? key.color.linear * key.intensity : Color.white;
            var rgb = key ? new V3(color.r, color.g, color.b) : ValleyCloudSky.Spectrum;
            int weatherSeed = settings.EffectiveWeatherSeed;
            CloudFamily family = settings.ResolvedCloudFamily;
            bool geometry = form == null || form.Family != family || seed != weatherSeed;
            if (geometry) UploadForm(family, weatherSeed);
            bool rebuild = geometry || settings.cloudErosion != erosion;
            bool edit = rebuild || settings.cloudDensity != density;
            int first = clock.A, second = clock.B;
            float previousBlend = clock.Blend;
            var daylight = new CloudLight(direction, rgb);
            bool reset = clock.Tick(settings.cloudTime, settings.freezeClouds, settings.wind, dt, geometry, edit, daylight);
            if (reset)
            {
                density = settings.cloudDensity;
                erosion = settings.cloudErosion;
                sky = new ValleyCloudSky(form, yaw, settings.Climate, settings.season, Direction(origin), direction, rgb,
                    Mathf.Clamp(density, .1f, 2), Mathf.Clamp(erosion, 0, 2));
                shader.SetVector("_CloudSpan", Vector(sky.Span));
                shader.SetVector("_CloudOffset", Vector(sky.Offset));
                shader.SetVector("_CloudFlow", Vector(sky.Flow));
                shader.SetVector(Air, Vector(sky.Air));
                shader.SetVector(Map, Vector(sky.Map));
                Sky.SetVector("_CloudOffset", Vector(sky.Offset));
            }

            // The solar disc tracks the scene continuously. The light cone
            // and scattering constants stay fixed for each projected image.
            if (reset || live.Direction != direction || live.Spectrum != rgb)
            {
                live = daylight;
                Sky.SetVector(Sun, Vector(sky.SunAt(direction)));
                Sky.SetVector(ColorId, Vector(sky.ColorAt(rgb)));
            }
            if (clock.LightChanged)
            {
                shader.SetVector(Sun, Vector(sky.SunAt(clock.Lighting.Direction)));
                shader.SetVector(ColorId, Vector(sky.ColorAt(clock.Lighting.Spectrum)));
            }
            if (rebuild) Bake(densityKernel, field);
            if (clock.BakeVisibility) Bake(lightKernel, light);
            if (clock.Preserve >= 0) Preserve(first, second, previousBlend);
            if (clock.Count > 0) Project();

            bool swap = reset || first != clock.A || second != clock.B;
            if (!swap && clock.Blend == previousBlend && settings.season == currentSeason) return;
            currentSeason = settings.season;
            Bind(Sky);
            Bind(water);
            void Bind(Material material)
            {
                if (swap)
                {
                    material.SetTexture(FrameA, frames[clock.A]);
                    material.SetTexture(FrameB, frames[clock.B]);
                    material.SetVector(Basis, Vector(sky.Basis));
                }
                material.SetVector(Center, WithTime(sky.Center, clock.Time));
                material.SetVector(Map, WithTime(sky.Map, clock.Blend));
            }
            Sky.SetVector(Air, Vector(sky.AirAt(currentSeason)));
        }

        public void Dispose()
        {
            foreach (var frame in frames) if (frame) Object.Destroy(frame);
            if (field) Object.Destroy(field);
            if (light) Object.Destroy(light);
            if (cells) Object.Destroy(cells);
            if (scaffold) Object.Destroy(scaffold);
            if (shader) Object.Destroy(shader);
            if (Sky) Object.Destroy(Sky);
        }
    }
}
