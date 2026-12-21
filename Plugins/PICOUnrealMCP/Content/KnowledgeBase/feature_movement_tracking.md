# Movement Tracking Features

The `PICOOpenXRMovement` module owns four related motion-capture and peripheral
feature areas:

- Face Tracking
- Body Tracking
- Motion Tracker
- Expand Device, sometimes described as extend device in developer notes

They share the same high-level setup shape:

1. Enable the relevant capability in Project Settings > PICO OpenXR > Movement.
2. Make sure the runtime/device supports the requested OpenXR extension.
3. Use the Blueprint-callable APIs on `UMovementFunctionLibraryPICO`, or use the
   provided component when the feature has one.
4. Validate on a PICO device. Editor-only inspection can find project settings
   and API references, but cannot prove that runtime tracking data is available.

## Runtime Settings

The feature toggles are declared in:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRRuntimeSettings/Public/PICOOpenXRRuntimeSettings.h
```

Relevant settings:

- `bEnableFaceTracking`: Project Settings > PICO OpenXR > Movement > Enable Face
  Tracking.
- `bEnableBodyTracking`: Project Settings > PICO OpenXR > Movement > Enable Body
  Tracking.
- `EnableMotionTrackingEXT`: Project Settings > PICO OpenXR > Movement > Enable
  Motion Tracker.
- `EnableExpandDevicesEXT`: Project Settings > PICO OpenXR > Movement > Enable
  Expand Device.

`PICO_MovementExtension.cpp` reads these settings and only contributes the
corresponding OpenXR extensions for enabled and available submodules. Treat these
settings as feature prerequisites, not as proof that device data will be valid.

## Public API Surface

The common public Blueprint/C++ entry point is:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Public/PICO_MovementFunctionLibrary.h
```

The corresponding implementations are in:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Private/PICO_MovementFunctionLibrary.cpp
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Private/PICO_FaceTracking.cpp
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Private/PICO_BodyTracking.cpp
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Private/PICO_MotionTracking.cpp
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Private/PICO_ExpandDevice.cpp
```

Use these files as the first source references when a developer asks how to
build features around face capture, body joints, standalone PICO trackers, or
custom peripherals connected through trackers.

## Face Tracking

Face Tracking provides facial expression and lipsync weights. It can be consumed
directly through function-library calls or indirectly through a component that
drives morph targets on a skeletal mesh.

Project setting:

```text
bEnableFaceTracking
```

Main data types and modes:

- `EFaceTrackingModePICO`: `Default`, `WithAudio`, `WithAudioLipsync`,
  `OnlyAudioWithLipsync`.
- `EFaceBlendShapePICO`: face and lipsync blend-shape identifiers.
- `FFaceStatePICO`: sample time, validity flags, face expression weights, and
  lipsync expression weights.

Function-library APIs:

- `GetFaceTrackingSupportedPICO`
- `StartFaceTrackingPICO`
- `StopFaceTrackingPICO`
- `SetFaceTrackingCurrentModePICO`
- `GetFaceTrackingCurrentModePICO`
- `GetFaceTrackingDataPICO`

Component path:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Public/PICO_FaceTrackingComponent.h
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Private/PICO_FaceTrackingComponent.cpp
```

`UFaceTrackingComponentPICO` expects `FTTargetMeshComponentName` to name a
`USkinnedMeshComponent` on the same owner. It maps `EFaceBlendShapePICO` values
to skeletal mesh morph target names through `BlendShapeNameMapping`, starts face
tracking on `BeginPlay`, updates morph target curves during tick when upper or
lower face data is valid, and resets morph targets after
`InvalidFaceDataResetTime` if valid data disappears.

Use the component path for avatar/morph-target smoke tests. Use the raw
function-library path when the application wants to inspect or transform
expression weights before applying them.

## Body Tracking

Body Tracking uses PICO physical tracker devices to produce body joint data for
the application. It is the path to use when the feature intent is body pose,
joint transforms, body tracking state, calibration, velocity, acceleration, or
posture flags.

Project setting:

```text
bEnableBodyTracking
```

Main data types:

- `EBodyJointPICO`: 24 body joints from pelvis through hands.
- `EBodyTrackingModePICO`: `LowLatency` or `HighAccuracy`.
- `FBodyStatePICO`: active flag plus joint pose arrays, optional posture flags,
  velocities, and accelerations.
- `EBodyTrackingStatusPICO` and `EBodyTrackingErrorCodePICO`: runtime status and
  failure reason reporting.

Function-library APIs:

- `TryGetBodyStatePICO`
- `IsBodyTrackingEnabledPICO`
- `IsBodyTrackingSupportedPICO`
- `StartBodyTrackingPICO`
- `StopBodyTrackingPICO`
- `StartBodyTrackingCalibAppPICO`
- `GetBodyTrackingStatePICO`

Component path:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Public/PICO_BodyTrackingComponent.h
Plugins/PICOOpenXR/Source/PICOOpenXRMovement/Private/PICO_BodyTrackingComponent.cpp
```

`UBodyTrackingComponentPICO` is a `UPoseableMeshComponent` wrapper. It starts
tracking on `BeginPlay`, maps `EBodyJointPICO` values to mesh bones through
`BoneNames`, applies runtime joint data each tick, and stops tracking on
`EndPlay` when the last component instance is done.

For generated examples, default to `HighAccuracy` unless the developer asks for
low latency. Include an explicit calibration/status step when the workflow
depends on trackers being worn and calibrated correctly.

## Motion Tracker

Motion Tracker treats PICO tracker hardware as independent tracked devices
instead of as body-tracking inputs. Use this path when the developer wants raw
pose, velocity, acceleration, battery, connection state, or power-key events for
individual tracker devices.

Project setting:

```text
EnableMotionTrackingEXT
```

Function-library APIs:

- `RequestMotionTrackerDevicePICO`
- `GetMotionTrackerBatteryStatePICO`
- `LocateMotionTrackerPICO`
- `BindOnMotionTrackerConnectionStateChangedPICO`
- `BindOnDataMotionTrackerPowerKeyStateChangedPICO`

Delegates:

- `FOnRequestMotionTrackerCompletePICO`
- `FOnMotionTrackerConnectionStateChangedPICO`
- `FOnDataMotionTrackerPowerKeyStateChangedPICO`

Typical workflow:

1. Bind connection and power-key delegates if the app needs live device events.
2. Call `RequestMotionTrackerDevicePICO(DeviceCount, Callback)`.
3. Wait for `OnRequestMotionTrackerCompletePICO` and keep the returned tracker
   IDs.
4. For each tracker ID, call `LocateMotionTrackerPICO`.
5. Query battery state with `GetMotionTrackerBatteryStatePICO` when needed.

If the requested tracker count exceeds currently connected trackers, the runtime
may start the calibration/request flow. Do not assume tracker IDs exist until
the request callback reports success.

## Expand Device

Expand Device is the PICO custom peripheral protocol path. It lets developers
connect custom physical external devices to PICO tracker hardware, then
communicate with those external devices indirectly through the tracker.

Project setting:

```text
EnableExpandDevicesEXT
```

Function-library APIs:

- `EnumerateExpandDevicePICO`
- `SetExpandDeviceMotorVibratePICO`
- `GetExpandDeviceBatteryStatePICO`
- `SetExpandDeviceCustomDataCapabilityPICO`
- `SetExpandDeviceCustomDataPICO`
- `GetExpandDeviceCustomDataPICO`

Data type:

- `FExpandDeviceDataPICO`: device ID plus a fixed-size custom data byte buffer.

Typical workflow:

1. Call `EnumerateExpandDevicePICO` to discover expand-device IDs.
2. Query battery with `GetExpandDeviceBatteryStatePICO` if device health matters.
3. Call `SetExpandDeviceCustomDataCapabilityPICO(true)` before custom data
   exchange.
4. Use `SetExpandDeviceCustomDataPICO` and `GetExpandDeviceCustomDataPICO` to
   exchange device-specific payloads.
5. Use `SetExpandDeviceMotorVibratePICO` for vibration output when the attached
   device supports the motor behavior.

The custom data payload is protocol-specific. MCP guidance should preserve the
distinction between PICO's transport API and the developer's own peripheral
protocol layered on top of it.

## Choosing The Right Capability

Use this decision rule when routing developer requests:

- Face Tracking: facial expression, lipsync, blend shapes, avatar face morphs.
- Body Tracking: full-body pose, body joints, tracker-based body capture,
  calibration, body tracking status/errors.
- Motion Tracker: individual tracker-as-device pose, battery, connection events,
  power-key events, velocity, acceleration.
- Expand Device: custom external peripheral communication through a PICO tracker,
  custom byte payloads, peripheral battery, peripheral vibration.

The source names use `ExpandDevice`, but developers may say `extend device`.
Treat both phrases as the same feature family unless the user explicitly means a
different external-device system.

## MCP Integration Guidance

For current MCP behavior, prefer existing engine/All Toolsets for general
project and Blueprint inspection. Use this knowledge base entry to decide which
PICO source file, component, or Blueprint API is relevant.

Future MCP feature-readiness checks can add read-only grouped checks for these
Movement features:

- whether `PICOOpenXR` and the `PICOOpenXRMovement` module are available,
- whether the related runtime setting is enabled,
- whether dependency plugins such as `LiveLink` are enabled when a workflow uses
  face/body streaming,
- whether a Face Tracking component names a valid skinned mesh component,
- whether a Body Tracking component has joint-to-bone mappings,
- whether Motion Tracker workflows bind the request callback before requesting
  device IDs,
- whether Expand Device workflows enable custom data capability before custom
  payload exchange.

Do not add a PICO-specific MCP write tool until the workflow needs repeatable
asset generation or project setting changes. The first useful write tools would
likely be explicit setup generators for validation Pawns under `/Game/PICOUnrealMCP`.
