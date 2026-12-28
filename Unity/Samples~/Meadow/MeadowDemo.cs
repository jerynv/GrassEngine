using UnityEngine;

namespace GrassEngine.Samples
{
    /// <summary>Add this component to an empty object in a new URP scene, then enter Play mode.</summary>
    [AddComponentMenu("Grass Engine/Meadow Demo")]
    public sealed class MeadowDemo : MonoBehaviour
    {
        public bool walkThrough = true;
        public bool cameraGlide;
        public bool castShadows = true;

        Camera viewer;
        Light sun;
        GameObject scene;
        GrassField field;
        Terrain terrain;
        TerrainData data;
        TerrainLayer soil;
        Texture2D diffuse;
        Transform contact;
        Vector3 origin, oldPosition, oldLightPosition;
        Quaternion oldRotation, oldLightRotation;
        float oldFov, oldNear, oldIntensity;
        Color oldColor;
        LightShadows oldShadows;
        bool borrowedCamera, borrowedSun;

        void OnEnable()
        {
            origin = transform.position;
            scene = new GameObject("Grass Engine • generated sample");
            scene.SetActive(false);

            float half = MeadowLandscape.Width * 0.5f;
            data = new TerrainData
            {
                heightmapResolution = MeadowLandscape.Resolution,
                size = new Vector3(MeadowLandscape.Width, MeadowLandscape.Range, MeadowLandscape.Width)
            };
            data.SetHeights(0, 0, MeadowLandscape.Heights());
            diffuse = new Texture2D(64, 64, TextureFormat.RGBA32, true);
            var pixels = new Color32[64 * 64];
            for (int i = 0; i < pixels.Length; i++)
            {
                float v = Mathf.PerlinNoise(i % 64 * 0.19f, i / 64 * 0.19f);
                pixels[i] = Color.Lerp(new Color(0.125f, 0.16f, 0.045f), new Color(0.26f, 0.245f, 0.11f), v);
            }
            diffuse.SetPixels32(pixels);
            diffuse.Apply();
            soil = new TerrainLayer { diffuseTexture = diffuse, tileSize = new Vector2(6, 6) };
            data.terrainLayers = new[] { soil };
            var land = Terrain.CreateTerrainGameObject(data);
            land.transform.SetParent(scene.transform);
            land.transform.position = origin + new Vector3(-half, MeadowLandscape.Base, -half);
            terrain = land.GetComponent<Terrain>();

            viewer = Camera.main;
            borrowedCamera = viewer;
            if (!viewer) viewer = Child("Meadow camera").AddComponent<Camera>();
            oldPosition = viewer.transform.position; oldRotation = viewer.transform.rotation;
            oldNear = viewer.nearClipPlane; oldFov = viewer.fieldOfView;
            viewer.nearClipPlane = 0.05f;
            viewer.fieldOfView = 46.41f;

            sun = RenderSettings.sun;
            if (!sun)
            {
                foreach (var candidate in FindObjectsByType<Light>(FindObjectsSortMode.None))
                    if (candidate.type == LightType.Directional) { sun = candidate; break; }
            }
            borrowedSun = sun;
            if (!sun) sun = Child("Meadow sun").AddComponent<Light>();
            oldLightPosition = sun.transform.position; oldLightRotation = sun.transform.rotation;
            oldColor = sun.color; oldIntensity = sun.intensity; oldShadows = sun.shadows;
            sun.type = LightType.Directional;
            sun.transform.rotation = Quaternion.LookRotation(new Vector3(-0.54f, -0.55f, -0.64f));
            sun.color = new Color(1, 0.945f, 0.85f);
            sun.intensity = 1.45f;
            sun.shadows = LightShadows.Soft;

            contact = Child("Moving contact").transform;
            field = Child("Meadow").AddComponent<GrassField>();
            field.transform.position = origin;
            field.ground = terrain;
            field.viewCamera = viewer;
            scene.SetActive(true);
            Update();
            Debug.Log($"Grass Engine • {field.TuftCount:N0} planted tufts in {field.PatchCount:N0} patches", field);
        }

        GameObject Child(string objectName)
        {
            var go = new GameObject(objectName);
            go.transform.SetParent(scene.transform);
            return go;
        }

        Vector3 OnSurface(float x, float z, float offset)
        {
            Vector3 at = origin + new Vector3(x, 0, z);
            at.y = data.GetInterpolatedHeight(0.5f + x / MeadowLandscape.Width,
                0.5f + z / MeadowLandscape.Width) + terrain.transform.position.y + offset;
            return at;
        }

        void Update()
        {
            float phase = Time.time * 0.38f;
            viewer.transform.SetPositionAndRotation(
                OnSurface(cameraGlide ? 2 * Mathf.Sin(phase) : 0, -17, 1.05f),
                Quaternion.Euler(8.4f, 0, 0));
            contact.position = OnSurface(2.1f * Mathf.Sin(phase * 2.3f), -14 + 0.5f * Mathf.Cos(phase * 3), 0.09f);
            field.interactor = walkThrough ? contact : null;
            field.shadowDistance = castShadows ? 12 : 0;
        }

        void OnDisable()
        {
            if (borrowedCamera && viewer)
            {
                viewer.transform.SetPositionAndRotation(oldPosition, oldRotation);
                viewer.fieldOfView = oldFov; viewer.nearClipPlane = oldNear;
            }
            if (borrowedSun && sun)
            {
                sun.transform.SetPositionAndRotation(oldLightPosition, oldLightRotation);
                sun.color = oldColor; sun.intensity = oldIntensity; sun.shadows = oldShadows;
            }
            if (scene) Destroy(scene);
            if (data) Destroy(data);
            if (soil) Destroy(soil);
            if (diffuse) Destroy(diffuse);
        }
    }
}
