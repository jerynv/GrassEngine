using UnityEngine;
#if ENABLE_INPUT_SYSTEM
using UnityEngine.InputSystem;
#endif

namespace GrassEngine.Samples
{
    /// <summary>Standalone exploration controls for an empty Unity 6 desktop URP scene.</summary>
    [AddComponentMenu("Grass Engine/River Valley Demo"), DefaultExecutionOrder(-100)]
    public sealed class RiverValleyDemo : MonoBehaviour
    {
        public ValleyLandform landform;
        public int seed = 1337;
        public ValleySeason season = ValleySeason.Summer;
        public ValleyView view = ValleyView.RiverBank;
        [Tooltip("Relief beyond the original meadow or across the Highlands. Apply with Rebuild.")]
        [Range(0.5f, 1.3f)] public float mountainRelief = 1;
        [Range(0, 2)] public float wind = 1;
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

        [Header("Flight")]
        [Tooltip("Follow the river or climb the Highland trail. Any manual move cancels the tour.")]
        public bool riverTour;
        [Range(0.5f, 16)] public float speed = 4;
        [Range(0.02f, 0.5f)] public float lookSensitivity = 0.145f;

        public RiverValley Valley { get; private set; }
        Vector3 movement, origin;
        Vector2 look;
#if ENABLE_LEGACY_INPUT_MANAGER && !ENABLE_INPUT_SYSTEM
        Vector2 lastMouse;
#endif
        bool fast, wasTouring;
        float progress;
        float savedWind = 1;

        void OnEnable()
        {
            origin = transform.position;
            var go = new GameObject("River Valley • preview") { layer = gameObject.layer };
            go.SetActive(false);
            go.transform.position = origin;
            Valley = go.AddComponent<RiverValley>();
            Configure();
            go.SetActive(true);
            Debug.Log("River Valley • right-drag to look, WASD to fly, Q/E down/up, Shift to accelerate. " +
                "H switches to or from the Highlands. 1–4 frame the landing, pasture, bracken and ridge there. " +
                "T follows the river or climbs the trail. O cycles mountain views. C looks up. Z changes clouds. Shift+Z restores automatic weather. " +
                "Comma and period step the cloud seed. B pauses wind. Space cycles seasons. N/P changes seed. Y visits the next habitat.", this);
        }

        void OnDisable()
        {
            wasTouring = false;
            if (!Valley) return;
            Valley.gameObject.SetActive(false);
            Destroy(Valley.gameObject);
            Valley = null;
        }

        void Configure()
        {
            Valley.landform = landform;
            Valley.seed = seed;
            Valley.season = season;
            Valley.view = view == ValleyView.ExistingCamera ? ValleyView.RiverBank : view;
            Valley.wind = wind;
            Valley.clouds = clouds;
            Valley.followLandscapeSeed = followLandscapeSeed;
            Valley.weatherSeed = weatherSeed;
            Valley.cloudDensity = cloudDensity;
            Valley.cloudErosion = cloudErosion;
            Valley.freezeClouds = freezeClouds;
            Valley.cloudTime = cloudTime;
            Valley.mountainRelief = mountainRelief;
        }

        [ContextMenu("Rebuild")]
        void Rebuild()
        {
            if (!Valley) return;
            Configure();
            Valley.Rebuild();
        }

        void Preset(ValleyView selected)
        {
            riverTour = false;
            view = selected;
            if (Valley.view == selected) Valley.ResetView();
        }

        void SwitchLandscape()
        {
            landform = landform == ValleyLandform.Highlands ? ValleyLandform.RiverValley : ValleyLandform.Highlands;
            riverTour = false;
            view = ValleyView.RiverBank;
        }

        void MountainView()
        {
            Preset(view == ValleyView.Overlook ? ValleyView.NorthFace :
                view == ValleyView.NorthFace ? ValleyView.HighPass : ValleyView.Overlook);
        }

        void NextClouds()
        {
            var current = Valley.ResolvedCloudFamily;
            clouds = fast ? CloudFamily.Automatic : current == CloudFamily.Classic ? CloudFamily.Cumulus : current + 1;
            if (fast) followLandscapeSeed = true;
            Debug.Log("River Valley • " + clouds + " sky", this);
        }

        void StepWeather(int amount)
        {
            var current = Valley.ResolvedCloudFamily;
            clouds = current == CloudFamily.Classic ? CloudFamily.Cumulus : current;
            weatherSeed = unchecked(Valley.EffectiveWeatherSeed + amount);
            followLandscapeSeed = false;
            Debug.Log($"River Valley • {clouds}, cloud seed {weatherSeed}", this);
        }

        void PauseWind()
        {
            if (wind > 0)
            {
                savedWind = wind;
                wind = 0;
            }
            else wind = savedWind;
        }

        void Update()
        {
            if (!Valley) return;
            movement = Vector3.zero;
            look = Vector2.zero;
            fast = false;
#if ENABLE_INPUT_SYSTEM
            var keyboard = Keyboard.current;
            if (keyboard != null)
            {
                movement.x = (keyboard.dKey.isPressed || keyboard.rightArrowKey.isPressed ? 1 : 0) -
                    (keyboard.aKey.isPressed || keyboard.leftArrowKey.isPressed ? 1 : 0);
                movement.z = (keyboard.wKey.isPressed || keyboard.upArrowKey.isPressed ? 1 : 0) -
                    (keyboard.sKey.isPressed || keyboard.downArrowKey.isPressed ? 1 : 0);
                movement.y = (keyboard.eKey.isPressed ? 1 : 0) - (keyboard.qKey.isPressed ? 1 : 0);
                fast = keyboard.leftShiftKey.isPressed || keyboard.rightShiftKey.isPressed;
                if (keyboard.hKey.wasPressedThisFrame) SwitchLandscape();
                if (keyboard.oKey.wasPressedThisFrame) MountainView();
                if (keyboard.cKey.wasPressedThisFrame) Preset(ValleyView.Cloudscape);
                if (keyboard.zKey.wasPressedThisFrame) NextClouds();
                if (keyboard.commaKey.wasPressedThisFrame) StepWeather(-1);
                if (keyboard.periodKey.wasPressedThisFrame) StepWeather(1);
                if (keyboard.bKey.wasPressedThisFrame) PauseWind();
                if (keyboard.tKey.wasPressedThisFrame) riverTour = !riverTour;
                if (keyboard.yKey.wasPressedThisFrame) seed = RiverValley.NextHabitat(seed);
                if (keyboard.nKey.wasPressedThisFrame) seed = unchecked(seed + 1);
                if (keyboard.pKey.wasPressedThisFrame) seed = unchecked(seed - 1);
                if (keyboard.spaceKey.wasPressedThisFrame) season = (ValleySeason)(((int)season + 1) % 4);
                if (keyboard.digit1Key.wasPressedThisFrame) Preset(ValleyView.RiverBank);
                if (keyboard.digit2Key.wasPressedThisFrame) Preset(ValleyView.Watershed);
                if (keyboard.digit3Key.wasPressedThisFrame) Preset(ValleyView.MeadowEdge);
                if (keyboard.digit4Key.wasPressedThisFrame) Preset(ValleyView.UpperRiver);
            }
            var mouse = Mouse.current;
            if (mouse != null && mouse.rightButton.isPressed) look = mouse.delta.ReadValue();
#elif ENABLE_LEGACY_INPUT_MANAGER
            bool Held(KeyCode key) => Input.GetKey(key);
            movement.x = (Held(KeyCode.D) || Held(KeyCode.RightArrow) ? 1 : 0) -
                (Held(KeyCode.A) || Held(KeyCode.LeftArrow) ? 1 : 0);
            movement.z = (Held(KeyCode.W) || Held(KeyCode.UpArrow) ? 1 : 0) -
                (Held(KeyCode.S) || Held(KeyCode.DownArrow) ? 1 : 0);
            movement.y = (Held(KeyCode.E) ? 1 : 0) - (Held(KeyCode.Q) ? 1 : 0);
            fast = Held(KeyCode.LeftShift) || Held(KeyCode.RightShift);
            if (Input.GetKeyDown(KeyCode.H)) SwitchLandscape();
            if (Input.GetKeyDown(KeyCode.O)) MountainView();
            if (Input.GetKeyDown(KeyCode.C)) Preset(ValleyView.Cloudscape);
            if (Input.GetKeyDown(KeyCode.Z)) NextClouds();
            if (Input.GetKeyDown(KeyCode.Comma)) StepWeather(-1);
            if (Input.GetKeyDown(KeyCode.Period)) StepWeather(1);
            if (Input.GetKeyDown(KeyCode.B)) PauseWind();
            if (Input.GetKeyDown(KeyCode.T)) riverTour = !riverTour;
            if (Input.GetKeyDown(KeyCode.Y)) seed = RiverValley.NextHabitat(seed);
            if (Input.GetKeyDown(KeyCode.N)) seed = unchecked(seed + 1);
            if (Input.GetKeyDown(KeyCode.P)) seed = unchecked(seed - 1);
            if (Input.GetKeyDown(KeyCode.Space)) season = (ValleySeason)(((int)season + 1) % 4);
            if (Input.GetKeyDown(KeyCode.Alpha1)) Preset(ValleyView.RiverBank);
            if (Input.GetKeyDown(KeyCode.Alpha2)) Preset(ValleyView.Watershed);
            if (Input.GetKeyDown(KeyCode.Alpha3)) Preset(ValleyView.MeadowEdge);
            if (Input.GetKeyDown(KeyCode.Alpha4)) Preset(ValleyView.UpperRiver);
            Vector2 mousePosition = Input.mousePosition;
            if (Input.GetMouseButton(1) && !Input.GetMouseButtonDown(1)) look = mousePosition - lastMouse;
            lastMouse = mousePosition;
#endif
            if (movement.sqrMagnitude > 0 || look.sqrMagnitude > 0) riverTour = false;
            Configure();
        }

        void LateUpdate()
        {
            if (!Valley || !Valley.Field || !Valley.Field.viewCamera) return;
            Transform cameraRig = Valley.Field.viewCamera.transform;
            float step = Mathf.Clamp(speed, 0.5f, 16) * Time.deltaTime;
            if (riverTour && Valley.IsHighlands)
            {
                const float run = RiverValley.TrailEnd - RiverValley.TrailStart;
                if (!wasTouring)
                {
                    progress = Mathf.Clamp01((cameraRig.position.x - origin.x - RiverValley.TrailStart) / run);
                    if (progress > .99f) progress = 0;
                }
                progress = Mathf.Min(1, progress + step * (fast ? 7 : 1) / run);
                if (Valley.TryHighlandTrail(progress, out var eye) &&
                    Valley.TryHighlandTrail(progress - .002f, out var previous) &&
                    Valley.TryHighlandTrail(progress + .006f, out var ahead))
                {
                    Vector3 tangent = ahead - previous;
                    tangent.y *= .74f;
                    cameraRig.SetPositionAndRotation(eye + Vector3.up * 1.75f, Quaternion.LookRotation(tangent));
                }
                if (progress >= 1) riverTour = false;
            }
            else if (riverTour)
            {
                if (!wasTouring) progress = 0.087f;
                progress += step / RiverValley.Width;
                if (Valley.TryRiverPoint(progress, out var eye) && Valley.TryRiverPoint(progress + 0.069f, out var lookAt))
                {
                    eye.y += 2.25f;
                    lookAt.y += 0.72f;
                    cameraRig.SetPositionAndRotation(eye, Quaternion.LookRotation(lookAt - eye));
                }
                if (progress >= 0.91f) riverTour = false;
            }
            else
            {
                if (look.sqrMagnitude > 0)
                {
                    Vector3 angles = cameraRig.eulerAngles;
                    float pitch = Mathf.DeltaAngle(0, angles.x) - look.y * lookSensitivity;
                    cameraRig.rotation = Quaternion.Euler(Mathf.Clamp(pitch, -83, 83),
                        angles.y + look.x * lookSensitivity, 0);
                }
                if (movement.sqrMagnitude > 0)
                {
                    Vector3 forward = cameraRig.forward;
                    float clearance = .31f;
                    if (Valley.IsHighlands)
                    {
                        forward = Vector3.ProjectOnPlane(forward, Vector3.up).normalized;
                        clearance = 1.75f;
                    }
                    Vector3 delta = forward * movement.z + cameraRig.right * movement.x + Vector3.up * movement.y;
                    Vector3 next = cameraRig.position + delta.normalized * step * (fast ? 3.5f : 1);
                    Rect bounds = Valley.GroundBounds;
                    next.x = Mathf.Clamp(next.x, bounds.xMin + 1, bounds.xMax - 1);
                    next.z = Mathf.Clamp(next.z, bounds.yMin + 1, bounds.yMax - 1);
                    if (Valley.TryWalkingSurface(next, out float floor))
                    {
                        if (Valley.IsHighlands && Valley.TryWalkingSurface(cameraRig.position, out float previous))
                            next.y += floor - previous;
                        next.y = Mathf.Max(next.y, floor + clearance);
                    }
                    cameraRig.position = next;
                }
            }
            wasTouring = riverTour;
        }
    }
}
