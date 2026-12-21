# Camera Image

PICO camera image APIs expose device camera enumeration, capability queries,
asynchronous device/session creation, CPU image acquisition, and render target
updates through `UPICOCameraFunctionLibrary`.

## Prerequisites

- The project should first pass the baseline PICO Android/OpenXR readiness
  checks.
- Enable the `PICOOpenXR` plugin and confirm `IsCameraImageSupported` returns
  true before starting camera work.
- Declare the Android camera permission in Project Settings:

```text
android.permission.CAMERA
```

- Request and confirm the same permission at runtime before calling camera APIs.
  Use Unreal's built-in `AndroidPermission` plugin path: check first, request if
  needed, then continue only after the delegate result confirms the permission
  is granted.

Do not treat the manifest declaration as sufficient. Camera API calls can fail
until `android.permission.CAMERA` has been granted at runtime.

On first install, granting the runtime permission can briefly pause or resume
the Android activity while the camera is opening. Do not immediately create the
camera device or capture session inside the permission callback. Wait for a
short delay, or for the app to return to a stable foreground state, before
starting camera initialization.

## Expected Runtime Flow

Use the API in this order:

1. Call `IsCameraImageSupported`.
2. Call `EnumerateAvailableCameras`, optionally with a property filter.
3. For the selected camera ID, call `GetCameraProperties` if the workflow needs
   facing, position, or camera type information.
4. Query supported capture configuration values for that camera:
   `GetSupportedResolutions`, `GetSupportedImageFormats`, `GetSupportedFPS`,
   `GetSupportedTransferTypes`, and `GetSupportedModels`.
5. Build `FPICOCameraCaptureConfig` only from supported values returned by those
   queries.
6. Call `CreateCameraDeviceAsync` and wait for the latent action to report
   success before using the device handle.
7. Call `CreateCaptureSessionAsync` and wait for success before using the
   session handle.
8. Optionally call `GetCameraIntrinsics` and `GetCameraExtrinsics` for camera
   calibration and pose data.
9. Call `BeginCameraCapture`.
10. Poll `AcquireCameraImage`. A `false` return can simply mean there is no new
    image for the supplied `LastCaptureTime`; keep the caller tolerant of
    missing frames.
11. When finished, call `EndCameraCapture`, then destroy the capture session and
    camera device.

## Capture Config Constraint

`CreateCaptureSessionAsync` is strict about the requested capture configuration.
The resolution must be one of the values returned by `GetSupportedResolutions`
for the selected camera. Using a hand-written resolution, or relying on the
`FPICOCameraCaptureConfig` default resolution without checking support, can make
capture session creation fail.

Apply the same rule to other configurable capability fields when possible:
image format, transfer type, camera model, and FPS should be selected from the
corresponding supported-value query for that camera.

The currently exposed Blueprint types represent the main expected path as:

- image format: `RGBA_8888`,
- transfer type: `RawBuffer`,
- camera model: `Pinhole`,
- FPS: `FPS_30` or `FPS_60`, depending on camera support.

## CPU Buffer And Render Target Update

`AcquireCameraImage` returns `FPICOCameraImageData` with width, height, stride,
bytes per pixel, capture time, and a raw CPU buffer. The library releases the
underlying OpenXR image after copying the data into the Unreal buffer.

Use `UpdateRenderTargetWithImageData` to copy that CPU buffer into a
`UTextureRenderTarget2D`. The camera data is RGBA8888, so the render target
should use RGBA8. The implementation will initialize or resize the render target
to `PF_R8G8B8A8` when size or format differs.

Blueprint/C++ test flows should keep the last successful `CaptureTime` and pass
it as `LastCaptureTime` on the next `AcquireCameraImage` call, so polling asks
for frames newer than the last consumed image.

## Built-in Preview Actor

For a ready-to-run in-scene preview, place `APICOCameraPreviewActor` from the
`PICOOpenXRHMD` module in a level. Its source is kept in:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRHMD/Public/PICO_CameraPreviewActor.h
Plugins/PICOOpenXR/Source/PICOOpenXRHMD/Private/PICO_CameraPreviewActor.cpp
```

The actor creates a transient RGBA8 render target matching the selected camera
resolution and assigns this built-in material:

```text
/PICOOpenXR/Materials/M_PICOCameraPreview.M_PICOCameraPreview
```

The preview material should remain single-sided. The actor isolates display
orientation through its preview root and locally rotates the plane mesh by
`(Pitch=0, Yaw=90, Roll=90)`. Runtime image aspect is applied after that mesh
orientation fix: local X represents image width and local Y represents image
height.

For user-facing device validation, place the actor in front of `PlayerStart`
at about 150 cm height, then let runtime camera resolution selection update the
render target and display scale. Editor-time scale is only a preview of the
final layout; the selected camera resolution can change it at runtime.
