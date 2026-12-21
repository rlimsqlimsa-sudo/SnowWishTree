# Eye Tracking

PICO eye tracking development has two valid data paths. Do not assume all ET
usage must go through the PICO movement module.

## Prerequisites

- The project should first pass the baseline PICO project health checks for
  Android/OpenXR development.
- Enable the `PICOOpenXR` plugin and the PICO OpenXR runtime setting for eye
  tracking.
- For the Unreal-standard gaze path, enable Unreal's built-in
  `OpenXREyeTracker` plugin.
- Android builds that use eye tracking need the PICO eye tracking manifest
  permission and should request/check the corresponding Android runtime
  permission before starting feature code.

## Runtime Setting And Android Permission

In Project Settings > PICO OpenXR > Movement, enable:

```text
Enable Eye Tracking
```

This maps to `UPICOOpenXRRuntimeSettings::bEyeTrackingEnabled` in
`PICOOpenXRRuntimeSettings.h`.

When this setting is enabled, the PICO Android UPL adds:

```text
com.picovr.permission.EYE_TRACKING
```

The manifest entry is necessary but should not be treated as sufficient for
runtime use. PICO eye tracking is a permission-gated Android feature. Feature
setup or diagnostics should consider Unreal's built-in `AndroidPermission`
interfaces for runtime permission checks and requests.

Generated ET test Pawns must include this runtime permission path by default:

1. On `BeginPlay`, call `CheckAndroidPermission` for
   `com.picovr.permission.EYE_TRACKING`.
2. If the permission is not granted, call `RequestAndroidPermissions` with that
   permission and bind the request proxy's permission result delegate.
3. In the delegate, either match the result for
   `com.picovr.permission.EYE_TRACKING` by permission name or re-check that
   permission with `CheckAndroidPermission`.
4. Only mark ET as ready after the required eye tracking permission is actually
   granted.
5. Keep the gaze update logic tolerant of missing data, because the first frames
   after launch may run before the user grants permission or before the runtime
   starts returning valid ET samples.

See `android_runtime_permissions.md` for the general Android permission pattern.

The related eye tracking calibration setting only contributes Android manifest
metadata for calibration behavior. It is not the API used to fetch ET samples.

## Path 1: PICO Movement Eye Tracking APIs

The project-local PICO OpenXR plugin exposes a PICO-specific ET path through the
`PICOOpenXRMovement` module.

Relevant source:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRMovement
```

The public Blueprint/C++ entry points are on `UMovementFunctionLibraryPICO`:

- `IsEyeTrackerSupportedPICO`
- `StartEyeTrackingPICO`
- `StopEyeTrackingPICO`
- `IsEyeTrackingRunningPICO`
- `GetEyeTrackingDataPICO`

This path wraps PICO-supported OpenXR eye tracker extensions. The implementation
selects between `XR_BD_eye_tracker` and `XR_PICO_eye_tracker` when available.

Use this path when the application needs PICO-specific data or behavior, such
as:

- left and right eye data separately,
- eye openness,
- PICO gaze depth and depth confidence,
- backend-specific compatibility behavior,
- direct development against the PICO movement module.

`GetEyeTrackingDataPICO` can also populate Unreal's `FEyeTrackerGazeData`, but
the reason to prefer this path is access to PICO-specific fields beyond the
standard gaze interface.

### Backend Selection And Fallback

The movement module prefers the BD backend when `XR_BD_eye_tracker` support has
been discovered and the active session can use it. An existing non-null BD
tracker handle also keeps BD selected when backend state is refreshed. This is
important because re-evaluating only the session extension state after a BD
tracker has been created can incorrectly switch subsequent reads to the PICO
backend.

If BD tracker creation fails and `XR_PICO_eye_tracker` is supported, startup
falls back to the PICO backend. The runtime log identifies the selected backend
and reports BD creation failures. Do not infer the active backend only from the
set of extensions advertised by the runtime; use the startup and backend
selection logs together with `IsEyeTrackingRunningPICO`.

### PICO-Specific Data Validity And Units

The BD data contract used by this plugin has the following behavior:

- `FEyeDataPICO::Openness` is a continuous floating-point sample. Do not
  quantize it to a Boolean open/closed value.
- Read `Openness` only when the corresponding `bOpennessValid` value is true.
  Openness validity comes from the `xrGetEyeDataBD` call and is independent of
  gaze pose and depth validity.
- Left and right locations and rotations are usable only when each eye's
  `bPoseValid` value is true. Invalid or closed-eye samples can retain
  non-useful pose values, so applications must gate pose consumption.
- BD depth is returned through `XrEyeTrackerGazeDepthBD` chained to
  `XrEyeTrackerGazeBD::next`. The plugin exposes it only when the chained
  structure reports `isValid`.
- `Depth` is converted from OpenXR meters into Unreal units with the active
  `WorldToMetersScale`. It can be added directly along the normalized
  world-space gaze direction from the world-space gaze origin.
- `DepthConfidence` is meaningful only when `bDepthValid` is true. Depth may be
  intermittent or noisy, so applications should apply a task-appropriate
  confidence threshold and temporal filtering instead of accepting every valid
  sample blindly.

When `QueryGazeData` is true, the movement implementation builds combined gaze
from the valid per-eye poses. The origin is the average of valid eye origins,
the direction is the normalized sum of valid eye forward vectors, and
`ConfidenceValue` is currently `1.0` for two valid eyes or `0.5` for one valid
eye. That confidence is a plugin-generated valid-eye-count signal, not the BD
runtime's depth confidence. Blink flags are derived from valid openness samples
whose value is less than or equal to zero.

These details were synchronized from PICO OpenXR repository commit
`e2926027f35d7b4cbc1cbd831d72dc08e39c5d2b`.

### Eye Tracking Debug Actor

`APICOEyeTrackingDebugActor` in the PICO movement module is the reference
on-device diagnostic actor for this data path. It can start and stop eye
tracking, retry startup, print sampled state, and draw:

- left-eye gaze in red,
- right-eye gaze in blue,
- combined gaze in green,
- valid gaze depth and its endpoint in cyan.

Its log line includes support-call status, selected runtime state, per-eye pose
and openness validity, continuous openness values, combined gaze, blink flags,
depth validity, depth confidence, and converted depth. `bDrawDepth`,
`DepthPointRadius`, and `DepthMarkerSize` control depth visualization. A cyan
depth marker requires both valid combined gaze and valid depth; absence of the
marker alone does not prove that eye tracking failed.

## Path 2: Unreal OpenXREyeTracker Plugin

UE 5.8 includes a built-in plugin:

```text
Engine/Plugins/Runtime/OpenXREyeTracker
```

This plugin uses the standard OpenXR extension:

```text
XR_EXT_eye_gaze_interaction
```

It binds the OpenXR pose input:

```text
/user/eyes_ext/input/gaze_ext/pose
```

The plugin implements Unreal's standard `IEyeTracker` interface, so project code
and Blueprints can use the built-in Unreal gaze APIs, including `Get Gaze Data`
and `GetEyeTrackerGazeData`.

The returned `FEyeTrackerGazeData` is already converted into Unreal world space:

- `GazeOrigin` is a world-space location.
- `GazeDirection` is a world-space direction.
- `FixationPoint` is not supported by this plugin and is left as zero.

Use this path when the application only needs the standard UE gaze ray and wants
to remain aligned with Unreal's engine-level eye tracker abstraction.

## Choosing A Path

Prefer the Unreal `OpenXREyeTracker` path when:

- the feature only needs standard gaze origin and direction,
- the code should use UE's generic eye tracker interface,
- portability across OpenXR runtimes matters more than PICO-specific fields.

Prefer the PICO movement path when:

- the feature needs left/right eye detail,
- openness, gaze depth, or backend-specific ET data is required,
- the user is debugging PICO-specific ET extension behavior,
- the implementation needs to compare `XR_BD_eye_tracker` and
  `XR_PICO_eye_tracker` behavior.

Do not conflate either data path with ETFR. Eye-tracked foveated rendering is a
rendering feature controlled by its own settings and runtime support checks. It
uses eye tracking capability but is not the general application ET data API.

## Diagnostic Notes

When diagnosing PICO eye tracking, check in this order:

1. Baseline PICO OpenXR Android readiness.
2. `PICOOpenXR` plugin state.
3. `AndroidPermission` plugin state when runtime permission handling is needed.
4. PICO OpenXR `Enable Eye Tracking` setting.
5. Android manifest output for `com.picovr.permission.EYE_TRACKING`.
6. Runtime permission grant state on device.
7. Selected data path:
   - PICO movement APIs for PICO/BD extension data.
   - `OpenXREyeTracker` for UE standard gaze data.
8. For the standard UE path, confirm `OpenXREyeTracker` is enabled and
   `XR_EXT_eye_gaze_interaction` is available on the runtime.
9. For the PICO movement path, inspect the backend selection and tracker
   creation logs; verify that BD remains selected after successful BD tracker
   creation or that an explicit PICO fallback occurred.
10. Validate openness, pose, and depth independently. Do not treat a successful
    data call as proof that every returned field is valid.
11. For depth problems, require `bDepthValid`, inspect `DepthConfidence`, and
    remember that `Depth` has already been converted to Unreal units.
12. Place `APICOEyeTrackingDebugActor` in a test level when the issue needs
    simultaneous log and world-space ray/depth visualization.

Future MCP feature readiness checks should report these facts rather than
silently enabling ET. Write operations should remain explicit and user-approved.
