using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;
using Object = UnityEngine.Object;

namespace GrassEngine
{
    /// <summary>A snapshot of one plant in the generated population, in world metres.</summary>
    public readonly struct ValleyPlant
    {
        public readonly Species Family;
        public readonly Growth Stage;
        public readonly Vector3 Root;
        public readonly float Size, Moisture, Shade;

        internal ValleyPlant(Plant plant, Vector3 origin, ValleyLandscape.Site site)
        {
            Family = plant.Kind;
            Stage = plant.Stage;
            Root = origin + new Vector3(plant.Root.X, plant.Root.Y, plant.Root.Z);
            Size = plant.Size;
            Moisture = site.Wetness;
            Shade = site.Shade;
        }
    }

    /// <summary>Runtime-only procedural valley. The component's world position anchors the square.</summary>
    [DisallowMultipleComponent, AddComponentMenu("Grass Engine/River Valley")]
    public sealed class RiverValley : MonoBehaviour
    {
        [Tooltip("River Valley keeps the original 192 m meadow. Highlands builds a traversable lake and mountain pass.")]
        public ValleyLandform landform;
        [Tooltip("Changing the seed replaces the entire landscape during Play.")]
        public int seed = 1337;
        public ValleySeason season = ValleySeason.Summer;
        [Tooltip("The preview views temporarily frame and light the valley. Existing Camera leaves the scene setup alone.")]
        public ValleyView view = ValleyView.RiverBank;
        [Tooltip("Uses MainCamera if empty. Preview views create a camera if needed.")]
        public Camera viewCamera;
        [Tooltip("Build collision on the playable terrain. Change with Rebuild.")]
        public bool groundCollision = true;
        [Tooltip("Tufts per metre on each axis. Change with Rebuild.")]
        [Range(1, 5)] public float grassDensity = ValleyLandscape.GrassRate;
        [Tooltip("Relief beyond the original meadow or across the Highlands. Apply with Rebuild.")]
        [Range(0.5f, 1.3f)] public float mountainRelief = 1;
        [Range(0, 2)] public float wind = 1;
        [Tooltip("Optional contact at the feet, in the same world coordinates as the meadow.")]
        public Transform interactor;

        [Header("Clouds")]
        [Tooltip("Automatic uses climate and season. Classic restores the lightweight sky.")]
        public CloudFamily clouds = CloudFamily.Automatic;
        [Tooltip("Use a different Cloud Lab seed for each landscape. Turn off to specify Weather Seed directly.")]
        public bool followLandscapeSeed = true;
        public int weatherSeed = 18;
        [Range(.1f, 2)] public float cloudDensity = 1;
        [Range(0, 2)] public float cloudErosion = 1.38f;
        [Tooltip("Hold the sky at Cloud Time. Wind controls playback when this is off.")]
        public bool freezeClouds;
        [Tooltip("Cloud simulation time in seconds. Changing it starts playback at that instant.")]
        public float cloudTime = 2;
        [Tooltip("Also supply a skybox in Existing Camera mode. Keeps your scene lights and camera settings.")]
        public bool replaceExistingSky;

        public int EffectiveWeatherSeed => ValleyCloudForm.WeatherSeed(seed, followLandscapeSeed, weatherSeed);
        public CloudFamily ResolvedCloudFamily => ValleyCloudForm.Resolve(clouds, EffectiveWeatherSeed, seed, Climate, season);

        public ValleyReach Reach => map?.Reach ?? ValleyReach.DeepPool;
        public int SnagCount => map?.SnagCount ?? 0;
        public int FallenCount => map?.LogCount ?? 0;
        public int PlantCount => highlands?.Census.Count ?? map?.Census.Count ?? 0;
        public int TreeCount => highlands?.TreeCount ?? map?.TreeCount ?? 0;
        public int ShrubCount => highlands?.ShrubCount ?? map?.ShrubCount ?? 0;
        public int RockCount => highlands?.StoneCount ?? map?.RockCount ?? 0;
        public int FlowerPatches => map?.FlowerCount ?? 0;
        public int ReedPatches => map?.ReedCount ?? 0;
        public int FernCount => highlands?.FernCount ?? map?.FernCount ?? 0;
        /// <summary>Find the next signed seed belonging to the next habitat, without building a map.</summary>
        public static int NextHabitat(int seed) => ValleyLandscape.NextHabitat(seed);

        public ValleyClimate Climate => highlands != null ? ValleyHighlands.Climate : map?.Climate ?? ValleyClimate.MixedForest;
        public bool IsHighlands => highlands != null;
        /// <summary>Horizontal limits of the actual terrain, in world X/Z metres.</summary>
        public Rect GroundBounds => highlands != null ?
            Rect.MinMaxRect(origin.x + ValleyHighlands.West, origin.z + ValleyHighlands.South,
                origin.x + ValleyHighlands.East, origin.z + ValleyHighlands.North) :
            new Rect(origin.x - Width / 2, origin.z - Width / 2, Width, Width);

        /// <summary>Walk from the landing (0) to the ridge (1). The parameter measures eastward progress.</summary>
        public bool TryHighlandTrail(float progress, out Vector3 point)
        {
            point = default;
            if (highlands == null || float.IsNaN(progress)) return false;
            var p = highlands.Route(progress);
            point = origin + new Vector3(p.X, p.Y, p.Z);
            return true;
        }

        public const float TrailStart = ValleyHighlands.Landing;
        public const float TrailEnd = ValleyHighlands.Ridge;
        public GrassField Field { get; private set; }
        public const float Width = ValleyLandscape.Width;
        /// <summary>Includes the far divide from anywhere in the demo square.</summary>
        public const float RecommendedFarClip = 15000;

        /// <summary>Plant indices remain stable across seasons. Rock and grass batches are excluded.</summary>
        public bool TryPlant(int index, out ValleyPlant plant)
        {
            plant = default;
            if (index < 0 || index >= PlantCount) return false;
            if (highlands != null)
            {
                var root = highlands.Census[index];
                plant = new ValleyPlant(root, origin, highlands.RootSite(root.Root));
                return true;
            }
            var p = map.Census[index];
            var site = map.Sites[ValleyLandscape.Nearest(p.Root.Z), ValleyLandscape.Nearest(p.Root.X)];
            plant = new ValleyPlant(p, origin, site);
            return true;
        }

        /// <summary>Returns the material's drift in m/s and depth in m. False on dry ground.</summary>
        public bool TryCurrent(Vector3 position, out Vector3 velocity, out float depth)
        {
            velocity = default;
            depth = 0;
            Vector3 local = position - origin;
            if (highlands != null)
            {
                if (!highlands.Contains(local.x, local.z)) return false;
                depth = Mathf.Max(0, -highlands.Elevation(local.x, local.z));
                return depth > 0;
            }
            if (map == null || !map.Current(local.x, local.z, out var v, out depth)) return false;
            velocity = new Vector3(v.X, 0, v.Y);
            return true;
        }

        /// <summary>World position on the main channel. Zero is downstream and one upstream.</summary>
        public bool TryRiverPoint(float progress, out Vector3 point)
        {
            point = default;
            if (map == null) return false;
            float z = (Mathf.Clamp01(progress) - 0.5f) * Width;
            point = origin + new Vector3(map.MainX(z), map.SurfaceWater(z), z);
            return true;
        }

        /// <summary>Sample the terrain in world space, optionally stopping at the river surface.</summary>
        public bool TrySurface(Vector3 position, out float worldY, bool includeWater = true)
        {
            worldY = 0;
            Vector3 local = position - origin;
            if (highlands != null)
            {
                if (!highlands.Contains(local.x, local.z)) return false;
                float y = highlands.Elevation(local.x, local.z);
                worldY = origin.y + (includeWater ? Mathf.Max(0, y) : y);
                return true;
            }
            if (map == null || !(Mathf.Abs(local.x) <= Width * 0.5f && Mathf.Abs(local.z) <= Width * 0.5f))
                return false;
            float terrain = map.Elevation(local.x, local.z);
            worldY = origin.y + (includeWater ? Mathf.Max(terrain, map.SurfaceWater(local.z)) : terrain);
            return true;
        }

        /// <summary>Surface for a walker, also accounting for Highland outcrops
        /// and stone walls when ground collision is enabled.</summary>
        public bool TryWalkingSurface(Vector3 position, out float worldY)
        {
            if (!TrySurface(position, out worldY)) return false;
            if (!outcrops) return true;
            float top = outcrops.bounds.max.y + 1;
            if (worldY >= top) return true;
            position.y = top;
            if (outcrops.Raycast(new Ray(position, Vector3.down), out var hit, top - worldY))
                worldY = hit.point.y;
            return true;
        }

        public void ResetView()
        {
            if (preview && viewer && view != ValleyView.ExistingCamera) PoseCamera();
        }

        static readonly VertexAttributeDescriptor[] Format =
        {
            new VertexAttributeDescriptor(VertexAttribute.Position, VertexAttributeFormat.Float32, 3),
            new VertexAttributeDescriptor(VertexAttribute.Normal, VertexAttributeFormat.Float32, 3),
            new VertexAttributeDescriptor(VertexAttribute.Color, VertexAttributeFormat.UNorm8, 4),
            new VertexAttributeDescriptor(VertexAttribute.TexCoord0, VertexAttributeFormat.Float32, 3)
        };

        readonly List<Object> generated = new List<Object>(98);
        GameObject scene;
        ValleyLandscape map;
        ValleyHighlands highlands;
        MeshCollider outcrops;
        RiverClouds cloudSky;
        CloudFamily litFamily;
        bool skyUnavailable;
        Material surface, foliage, channel, atmosphere, ranges, woods, appliedGrass;
        Camera viewer;
        Light sun;
        Vector3 origin, originalPosition;
        Quaternion originalRotation, originalSunRotation;
        CameraClearFlags originalClear;
        Color originalSunColor;
        LightShadows originalShadows;
        float originalNear, originalFar, originalFov, originalIntensity;
        bool originalOrtho, borrowedCamera, borrowedSun, preview;
        Material originalSky;
        int appliedSeed;
        ValleyView appliedView;
        ValleySeason appliedSeason;
        float appliedWind;
        float appliedRange, cloudYaw;

        void OnEnable() => Rebuild();
        void OnDisable() => Release();

        [ContextMenu("Rebuild")]
        public void Rebuild()
        {
            Release();
            if (!isActiveAndEnabled || !Application.isPlaying) return;
            try
            {
                appliedSeed = seed;
                appliedView = view;
                origin = transform.position;
                scene = new GameObject("Grass Engine • River Valley " + seed);
                scene.SetActive(false);
                scene.transform.position = origin;
                if (landform == ValleyLandform.Highlands) highlands = new ValleyHighlands(seed, mountainRelief);
                else map = new ValleyLandscape(seed);
                cloudYaw = highlands == null ? map.RangeYaw : ValleyHighlands.SkyYaw;
                BuildMaterials();
                if (highlands != null) BuildHighlands();
                else BuildGeometry();
                FrameView();
                PlantGrass();
                scene.SetActive(true);
                ApplyWeather();
                UpdateClouds(0);
            }
            catch (Exception exception)
            {
                Release();
                Debug.LogException(exception, this);
            }
        }

        T Own<T>(T asset) where T : Object
        {
            asset.hideFlags = HideFlags.DontSave;
            generated.Add(asset);
            return asset;
        }

        GameObject Child(string label, Transform parent = null)
        {
            var go = new GameObject(label) { layer = gameObject.layer };
            go.transform.SetParent(parent ? parent : scene.transform, false);
            return go;
        }

        void BuildMaterials()
        {
            var atlas = new ValleyAtlas(seed, highlands != null);
            var leaves = Own(new Texture2D(ValleyAtlas.Width, ValleyAtlas.Height, TextureFormat.RGBA32, true, true)
            {
                name = "Branch sprays", wrapMode = TextureWrapMode.Clamp, filterMode = FilterMode.Trilinear
            });
            leaves.SetPixelData(atlas.Pixels, 0);
            leaves.Apply(true, true);
            var grain = Own(new Texture2D(ValleyAtlas.NoiseEdge, ValleyAtlas.NoiseEdge, TextureFormat.R8, true, true)
            {
                name = "Valley grain", wrapMode = TextureWrapMode.Repeat, filterMode = FilterMode.Trilinear
            });
            grain.SetPixelData(atlas.Noise, 0);
            grain.Apply(true, true);

            Material MaterialFor(string name)
            {
                Shader shader = Resources.Load<Shader>("GrassEngine/" + name);
                if (!shader || !shader.isSupported)
                    throw new InvalidOperationException("Grass Engine requires Unity 6 URP shader " + name);
                var material = Own(new Material(shader) { name = name });
                material.SetTexture("_Grain", grain);
                return material;
            }
            ranges = MaterialFor(highlands == null ? "ValleyRanges" : "ValleyHighlands");
            if (highlands != null)
            {
                string[] scans = { "Turf", "TurfNormal", "Shingle", "ShingleNormal", "Crag", "CragNormal", "Schist", "Moor" };
                foreach (string name in scans)
                {
                    var scan = Resources.Load<Texture2D>("GrassEngine/Fells/" + name);
                    if (!scan) throw new InvalidOperationException("Missing Highland texture " + name);
                    ranges.SetTexture("_" + name, scan);
                }
            }
            else
            {
                var scree = Own(new Texture2D(ValleyStrata.Size, ValleyStrata.Size, TextureFormat.RGBA32, true, true)
                {
                    name = "Eroded bedrock", wrapMode = TextureWrapMode.Repeat, filterMode = FilterMode.Trilinear
                });
                scree.SetPixelData(ValleyStrata.Tile, 0);
                scree.Apply(true, true);
                ranges.SetTexture("_Strata", scree);
            }
            if (highlands == null && ValleyWoods.Density(map.Climate) > 0)
            {
                var stands = Own(new Texture2D(ValleyWoods.Size * ValleyWoods.Groups, ValleyWoods.Size,
                    TextureFormat.RGBA32, true, true)
                {
                    name = "Timberline", wrapMode = TextureWrapMode.Clamp, filterMode = FilterMode.Trilinear
                });
                stands.SetPixelData(ValleyWoods.Canopy, 0);
                stands.Apply(true, true);
                woods = MaterialFor("ValleyRanges");
                woods.SetTexture("_Strata", stands);
                woods.EnableKeyword("VALLEY_WOODS");
                woods.renderQueue = (int)RenderQueue.AlphaTest;
            }
            surface = MaterialFor("Valley");
            foliage = MaterialFor("Valley");
            foliage.SetTexture("_Leaves", leaves);
            foliage.EnableKeyword("VALLEY_LEAVES");
            foliage.renderQueue = (int)RenderQueue.AlphaTest;
            channel = MaterialFor("ValleyWater");
            if (highlands != null)
            {
                channel.EnableKeyword("VALLEY_LOCH");
                channel.SetTexture("_Shingle", ranges.GetTexture("_Shingle"));
            }
            channel.SetVector("_CloudMap", Vector4.zero);
            var canopy = Own(new Texture2D(ValleyLandscape.Cells, ValleyLandscape.Cells,
                TextureFormat.RGBA32, false, true)
            {
                name = "Reflected terrain and crowns", wrapMode = TextureWrapMode.Clamp, filterMode = FilterMode.Bilinear
            });
            canopy.SetPixelData(highlands != null ? highlands.ReflectionMap() : ValleyGeometry.ReflectionMap(map), 0);
            canopy.Apply(false, true);
            channel.SetTexture("_Canopy", canopy);
            atmosphere = MaterialFor("ValleySky");
        }

        MeshRenderer Batch(string label, Transform parent, ValleyMesh source, Material material,
            bool casts = true, bool collision = false)
        {
            if (source.Vertices.Count == 0) return null;
            GameObject go = Child(label, parent);
            var mesh = Own(new Mesh
            {
                name = label,
                indexFormat = source.Vertices.Count > 65535 ? IndexFormat.UInt32 : IndexFormat.UInt16
            });
            mesh.SetVertexBufferParams(source.Vertices.Count, Format);
            mesh.SetVertexBufferData(source.Vertices, 0, 0, source.Vertices.Count);
            mesh.SetTriangles(source.Indices, 0, true);
            Bounds bounds = mesh.bounds;
            bounds.Expand(0.85f);
            mesh.bounds = bounds;
            go.AddComponent<MeshFilter>().sharedMesh = mesh;
            var renderer = go.AddComponent<MeshRenderer>();
            renderer.sharedMaterial = material;
            renderer.shadowCastingMode = casts ? ShadowCastingMode.On : ShadowCastingMode.Off;
            renderer.motionVectorGenerationMode = material == channel || material == ranges || material == woods ?
                MotionVectorGenerationMode.Camera : MotionVectorGenerationMode.Object;
            if (collision) go.AddComponent<MeshCollider>().sharedMesh = mesh;
            mesh.UploadMeshData(true);
            return renderer;
        }

        void BuildGeometry()
        {
            var mesh = new ValleyMesh();
            var grove = new ValleyGrove();
            var near = new List<Renderer>(2);
            var far = new List<Renderer>(2);
            for (int tile = 0; tile < map.Tileset.Length; tile++)
            {
                Transform chunk = Child("Tile " + tile).transform;
                ValleyGeometry.Soil(map, tile, mesh);
                Batch("Ground", chunk, mesh, surface, true, groundCollision);
                grove.Build(map, tile);
                near.Clear();
                far.Clear();
                void Add(List<Renderer> list, string label, ValleyMesh data, Material mat)
                {
                    var draw = Batch(label, chunk, data, mat);
                    if (draw) list.Add(draw);
                }
                Add(near, "Wood and stone", grove.Timber, surface);
                Add(near, "Leaf sprays", grove.Leaves, foliage);
                Add(far, "Distant wood and stone", grove.FarTimber, surface);
                Add(far, "Distant crowns", grove.FarLeaves, foliage);
                if (near.Count == 0 || far.Count == 0) continue;
                var lod = chunk.gameObject.AddComponent<LODGroup>();
                lod.fadeMode = LODFadeMode.CrossFade;
                lod.animateCrossFading = false;
                lod.SetLODs(new[]
                {
                    new LOD(0.65f, near.ToArray()) { fadeTransitionWidth = 0.23f },
                    new LOD(0.01f, far.ToArray()) { fadeTransitionWidth = 0.025f }
                });
                float x = (tile % ValleyLandscape.Tiles + 0.5f) * ValleyLandscape.TileSize - ValleyLandscape.Half;
                float z = (tile / ValleyLandscape.Tiles + 0.5f) * ValleyLandscape.TileSize - ValleyLandscape.Half;
                lod.localReferencePoint = new Vector3(x, map.Elevation(x, z) + 4, z);
                lod.size = ValleyLandscape.TileSize;
            }
            ValleyGeometry.Channel(map, mesh);
            Batch("River and tributary", null, mesh, channel, false);
            ValleyGeometry.Ridge(map, mesh, mountainRelief, grove.FarLeaves);
            Batch("Mountain ranges", null, mesh, ranges, false);
            if (woods) Batch("Timberline", null, grove.FarLeaves, woods, false);
        }

        void BuildHighlands()
        {
            var mesh = new ValleyMesh();
            for (int i = 0; i < ValleyHighlands.TileCount; i++)
            {
                highlands.Terrain(i, mesh);
                Batch("Highland terrain " + i, null, mesh, ranges, true, groundCollision);
            }
            var grove = new ValleyGrove();
            foreach (var stand in highlands.Stands.Values)
            {
                highlands.Grove(grove, stand);
                Batch("Shelter belt", null, grove.Timber, surface);
                Batch("Crowns and bracken", null, grove.Leaves, foliage);
            }
            highlands.Stone(mesh);
            var rocks = Batch("Outcrops, dykes and shingle", null, mesh, ranges, true, groundCollision);
            if (groundCollision) outcrops = rocks.GetComponent<MeshCollider>();
            highlands.Lake(mesh);
            Batch("Loch", null, mesh, channel, false);
        }

        void PlantGrass()
        {
            Field = Child(highlands == null ? "Riparian grass" : "Highland sward").AddComponent<GrassField>();
            Field.Highlands = highlands;
            if (highlands == null)
            {
                Field.GeneratedGround = map.Ground(origin.x, origin.y, origin.z);
                Field.GeneratedMask = map.Mask;
            }
            Field.seed = seed;
            Field.size = Vector2.one * (highlands == null ? ValleyLandscape.Width : ValleySward.Distance * 2);
            Field.tuftsPerMetre = Mathf.Clamp(grassDensity, 1, 5);
            Field.bladeHeight = ValleyLandscape.GrassHeight;
            Field.bladeWidth = 0.018f;
            Field.maxSlope = highlands == null ? ValleyLandscape.GrassSlope : ValleyHighlands.GrassSlope;
            Field.drawDistance = highlands == null ? 74 : ValleySward.Distance;
            Field.shadowDistance = 11;
            Field.viewCamera = viewer;
            Field.interactor = interactor;
        }

        void FrameView()
        {
            viewer = viewCamera ? viewCamera : Camera.main;
            if (view == ValleyView.ExistingCamera) return;
            borrowedCamera = viewer;
            if (!viewer) viewer = Child("Valley camera").AddComponent<Camera>();
            originalPosition = viewer.transform.position;
            originalRotation = viewer.transform.rotation;
            originalNear = viewer.nearClipPlane;
            originalFar = viewer.farClipPlane;
            originalFov = viewer.fieldOfView;
            originalClear = viewer.clearFlags;
            originalOrtho = viewer.orthographic;
            originalSky = RenderSettings.skybox;
            preview = true;
            viewer.orthographic = false;
            viewer.nearClipPlane = 0.09f;
            viewer.farClipPlane = RecommendedFarClip;
            viewer.clearFlags = CameraClearFlags.Skybox;
            RenderSettings.skybox = atmosphere;
            PoseCamera();
            sun = RenderSettings.sun;
            if (!sun || sun.type != LightType.Directional)
            {
                sun = null;
                foreach (var candidate in FindObjectsByType<Light>(FindObjectsSortMode.None))
                    if (candidate.type == LightType.Directional && candidate.enabled) { sun = candidate; break; }
            }
            borrowedSun = sun;
            if (!sun) sun = Child("Valley sun").AddComponent<Light>();
            originalSunRotation = sun.transform.rotation;
            originalSunColor = sun.color;
            originalIntensity = sun.intensity;
            originalShadows = sun.shadows;
            sun.type = LightType.Directional;
            var direction = new Vector3(-.625f, -.485f, -.61f);
            if (highlands != null)
            {
                var light = ValleyHighlands.Daylight;
                direction = new Vector3(-light.X, -light.Y, -light.Z);
            }
            sun.transform.rotation = Quaternion.LookRotation(direction);
            sun.color = new Color(1, 0.944f, 0.844f);
            sun.intensity = 1.42f;
            sun.shadows = LightShadows.Soft;
        }

        void PoseCamera()
        {
            System.Numerics.Vector3 eye, target;
            if (highlands == null) map.Camera(view, out eye, out target);
            else highlands.Camera(view, out eye, out target);
            var position = new Vector3(eye.X, eye.Y, eye.Z);
            var look = new Vector3(target.X, target.Y, target.Z);
            viewer.transform.SetPositionAndRotation(origin + position, Quaternion.LookRotation(look - position));
            viewer.fieldOfView = highlands != null ? ValleyHighlands.Fov(view) :
                view == ValleyView.Cloudscape ? ValleyCloudSky.Fov : view == ValleyView.Watershed ? 57 :
                view == ValleyView.NorthFace ? 26 : view == ValleyView.HighPass ? 44 : 51;
        }

        void UpdateClouds(float dt)
        {
            if (skyUnavailable) return;
            if (preview && sun && litFamily != ResolvedCloudFamily)
            {
                litFamily = ResolvedCloudFamily;
                sun.intensity = 1.42f * ValleyCloudSky.Transmission(litFamily);
            }
            if ((!preview && !replaceExistingSky) || clouds == CloudFamily.Classic)
            {
                RestoreSky();
                return;
            }
            if (cloudSky != null && cloudSky.Lost) RestoreSky();
            if (cloudSky == null)
            {
                if (!preview) originalSky = RenderSettings.skybox;
                cloudSky = new RiverClouds();
            }
            try
            {
                cloudSky.Tick(this, cloudYaw, origin, preview ? sun : RenderSettings.sun, channel, dt);
                if (RenderSettings.skybox == (preview ? atmosphere : originalSky))
                    RenderSettings.skybox = cloudSky.Sky;
            }
            catch (Exception error)
            {
                RestoreSky();
                skyUnavailable = true;
                if (preview && sun) sun.intensity = 1.42f;
                Debug.LogWarning("Grass Engine will use the previous sky. " + error.Message, this);
            }
        }

        void RestoreSky()
        {
            if (cloudSky == null) return;
            if (cloudSky.Sky && RenderSettings.skybox == cloudSky.Sky)
                RenderSettings.skybox = preview ? atmosphere : originalSky;
            channel.SetVector("_CloudMap", Vector4.zero);
            channel.SetTexture("_CloudA", null);
            channel.SetTexture("_CloudB", null);
            cloudSky.Dispose();
            cloudSky = null;
        }

        void ApplyWeather()
        {
            appliedSeason = season;
            appliedWind = wind;
            float strength = Mathf.Clamp(wind, 0, 2);
            void Weather(Material material)
            {
                material.SetFloat("_Season", (float)season);
                material.SetFloat("_Gust", strength);
                material.SetFloat("_Climate", highlands != null ? 8 : (float)map.Climate);
            }
            Weather(surface);
            Weather(ranges);
            if (woods) Weather(woods);
            Weather(foliage);
            Weather(channel);
            Weather(atmosphere);
            appliedRange = Field.drawDistance;
            float inverseRange = 1 / Mathf.Max(1, highlands != null ? Mathf.Min(ValleySward.Distance, appliedRange) : appliedRange);
            surface.SetFloat("_CoverRange", inverseRange);
            ranges.SetFloat("_CoverRange", inverseRange);
            Field.windStrength = 0.24f * strength;
            appliedGrass = Field.InstanceMaterial;
            if (!appliedGrass) return;
            Color root = new Color(0.135f, 0.205f, 0.058f);
            Color tip = new Color(0.53f, 0.65f, 0.23f);
            Color dry = new Color(0.77f, 0.65f, 0.34f);
            if (highlands != null)
            {
                root = new Color(.157f, .168f, .078f);
                tip = new Color(.478f, .539f, .237f);
                dry = new Color(.729f, .548f, .299f);
            }
            if (season == ValleySeason.Spring)
            {
                tip = new Color(0.59f, 0.75f, 0.268f);
                dry = new Color(0.644f, 0.71f, 0.312f);
            }
            else if (season == ValleySeason.Autumn)
            {
                root = new Color(0.27f, 0.203f, 0.084f);
                tip = new Color(0.756f, 0.621f, 0.245f);
                dry = new Color(0.85f, 0.69f, 0.44f);
            }
            else if (season == ValleySeason.Winter)
            {
                root = new Color(0.435f, 0.365f, 0.236f);
                tip = new Color(0.928f, 0.94f, 0.958f);
                dry = new Color(0.837f, 0.734f, 0.52f);
            }
            appliedGrass.SetColor("_RootColor", root);
            appliedGrass.SetColor("_TipColor", tip);
            appliedGrass.SetColor("_DryColor", dry);
        }

        void Update()
        {
            if (map == null && highlands == null) return;
            bool usePreview = view != ValleyView.ExistingCamera;
            if (seed != appliedSeed || usePreview != preview || (landform == ValleyLandform.Highlands) != IsHighlands)
            {
                Rebuild();
                return;
            }
            if (view != appliedView && viewer) { appliedView = view; PoseCamera(); }
            UpdateClouds(Time.deltaTime);
            if (!Field) return;
            if (appliedSeason != season || appliedWind != wind || appliedRange != Field.drawDistance ||
                appliedGrass != Field.InstanceMaterial)
                ApplyWeather();
            Field.interactor = interactor;
        }

        void Release()
        {
            RestoreSky();
            if (preview && RenderSettings.skybox == atmosphere) RenderSettings.skybox = originalSky;
            if (borrowedCamera && viewer)
            {
                viewer.transform.SetPositionAndRotation(originalPosition, originalRotation);
                viewer.orthographic = originalOrtho;
                viewer.nearClipPlane = originalNear;
                viewer.farClipPlane = originalFar;
                viewer.fieldOfView = originalFov;
                viewer.clearFlags = originalClear;
            }
            if (borrowedSun && sun)
            {
                sun.transform.rotation = originalSunRotation;
                sun.color = originalSunColor;
                sun.intensity = originalIntensity;
                sun.shadows = originalShadows;
            }
            if (scene) { scene.SetActive(false); Destroy(scene); }
            foreach (var resource in generated) if (resource) Destroy(resource);
            generated.Clear();
            scene = null;
            Field = null;
            viewer = null;
            sun = null;
            litFamily = CloudFamily.Automatic;
            skyUnavailable = false;
            map = null;
            highlands = null;
            outcrops = null;
            appliedGrass = null;
            woods = null;
            borrowedCamera = borrowedSun = preview = false;
        }
    }
}
