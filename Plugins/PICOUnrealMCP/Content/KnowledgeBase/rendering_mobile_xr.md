# Mobile XR Rendering

## FFR And ETFR On PICO OpenXR

PICO OpenXR provides two mutually exclusive Android FB foveation generators:

- `Use Engine Built-in FB Foveation` enabled: use Unreal Engine's
  `XR_FB_foveation` generator.
- `Use Engine Built-in FB Foveation` disabled: use PICO's generator, which
  caches the runtime-provided Fragment Density Map (FDM) images.

The Project Settings property
`bUseEngineBuiltInFBFoveation` is authoritative. At application startup, PICO
copies it to `UOpenXRHMDSettings::bIsFBFoveationEnabled`, before the engine
creates the OpenXR settings CDO. In the editor, changing the property persists
the same engine setting for the next launch. This selection requires an
application restart; do not try to switch generators in a running Android app.

`FBFoveationLevel` uses named values:

```text
0 = None
1 = Low
2 = Medium
3 = High
```

It is an Android startup/configuration setting. PICO writes the engine
generator's `xr.OpenXRFBFoveationLevel` to the Android Device Profile. If
`DefaultDeviceProfiles.ini` is absent, PICO creates it with an Android profile
entry. Changing this setting in the desktop editor only updates the Device
Profile; it is not expected to affect the active editor CVar.

Example Device Profile config shape:

```ini
[Android DeviceProfile]
+CVars=xr.OpenXRFBFoveationLevel=2
```

Example project INI config shape:

```ini
[ConsoleVariables]
xr.OpenXRFBFoveationLevel=2
```

Use the project's actual Device Profile hierarchy and existing config style
rather than copying this block blindly. The important part is that the CVar is
applied before the OpenXR foveation resources are initialized.

## Runtime Level Switching Caveat

`xr.OpenXRFBFoveationLevel` is engine read-only at runtime. Do not recommend
changing it through Blueprint, console commands, adb, or tick-time code.

PICO's generator instead exposes the runtime CVar:

```text
xr.PICO.FBFoveationLevel
```

It is initialized from `FBFoveationLevel` when the application starts and is
the supported runtime level control for the PICO generator. Changing it creates
and applies a new `XrFoveationProfileFB` through `xrUpdateSwapchainFB`, then
destroys only that temporary profile.

The FDM images are Vulkan resources associated with the color swapchain. Cache
them after the initial profile is applied, retain them while only the profile
level changes, and re-enumerate/wrap them only when the color swapchain handle
changes. On a new color swapchain, apply the profile with `xrUpdateSwapchainFB`
before retrieving its FDM images. Recreating the FDM wrappers on ordinary level
updates risks using released Vulkan resources and can crash.

Android `adb shell am broadcast -a android.intent.action.RUN -e cmd '...'` can
deliver UE console commands and CVar assignments to a running app. Treat
`xr.OpenXRFBFoveationLevel` examples sent through that path as syntax examples
or diagnostics only, not as the recommended way to switch FFR levels in normal
PICO OpenXR gameplay.

## ASW And OpenXR Frame Synthesis

In UE 5.8, OpenXR Application Space Warp / frame synthesis is driven by the
engine OpenXR plugin and the renderer's direct OpenXR motion-vector path. The
feature lets the application render at a lower cadence, commonly half rate,
while the XR runtime/compositor synthesizes the intermediate frames. The app
submits the normal projection layer plus small motion-vector and motion-vector
depth swapchains; the runtime uses those inputs to generate full-rate output.

The important CVars are:

```text
r.Velocity.DirectlyRenderOpenXRMotionVectors=1
xr.OpenXRFrameSynthesis=1
xr.PreferFBSpaceWarp=1
```

`r.Velocity.DirectlyRenderOpenXRMotionVectors` is `ECVF_ReadOnly`. Configure it
before startup through Device Profiles or INI. It enables the renderer path that
writes motion vectors directly in the OpenXR-required format and at the runtime
recommended motion-vector texture size. In UE 5.8 this path is only supported
for Vulkan mobile forward rendering, and `PlatformSupportsOpenXRMotionVectors`
requires a Vulkan mobile platform with mobile deferred disabled.

`xr.OpenXRFrameSynthesis` is `ECVF_RenderThreadSafe`, so it can be changed at
runtime. It is the runtime on/off switch for submitting frame synthesis data,
but it only works after the read-only motion-vector render path and a supported
OpenXR extension are available. The OpenXR HMD code enables
`StereoMotionVectors` only when:

```text
PlatformSupportsOpenXRMotionVectors(ShaderPlatform)
mobile multi-view is enabled
xr.OpenXRFrameSynthesis is enabled for the shader platform
XR_EXT_frame_synthesis or XR_FB_space_warp is enabled
```

`xr.PreferFBSpaceWarp` is also `ECVF_ReadOnly`. It controls extension selection
when both `XR_EXT_frame_synthesis` and `XR_FB_space_warp` are available. By
default UE prefers `XR_EXT_frame_synthesis` as the newer, platform-agnostic
extension. When `xr.PreferFBSpaceWarp=1`, UE requests `XR_FB_space_warp`
instead. If only one extension is available, UE selects the available one.

Typical startup config shape:

```ini
[ConsoleVariables]
r.Velocity.DirectlyRenderOpenXRMotionVectors=1
xr.OpenXRFrameSynthesis=1
xr.PreferFBSpaceWarp=1
```

For projects that switch ASW dynamically, keep
`r.Velocity.DirectlyRenderOpenXRMotionVectors=1` and the desired
`xr.PreferFBSpaceWarp` value in startup config, then toggle only
`xr.OpenXRFrameSynthesis` at runtime.

Known rendering constraints:

- Requires Vulkan mobile forward rendering and mobile multi-view.
- Direct OpenXR motion-vector rendering disables normal velocity rendering.
- Features that depend on normal velocity, including temporal anti-aliasing and
  motion blur, are automatically disabled or incompatible on this path.
- The OpenXR motion-vector path includes all meshes in the velocity pass,
  including stationary primitives that normal velocity rendering often skips.
- Fast-moving objects, disocclusion, particles, translucent content, animation
  mismatch, and incorrect motion vectors can produce visible frame-generation
  artifacts.

When diagnosing ASW, check the startup config first. If the read-only CVars were
not set before launch, toggling `xr.OpenXRFrameSynthesis` during gameplay is not
enough to activate the full path.

## XR Render Target Resolution

Use the engine XR CVar to adjust the OpenXR eye-buffer render target scale:

```text
xr.SecondaryScreenPercentage.HMDRenderTarget
```

The value is a percentage of the runtime-recommended texture size. `100` means
the OpenXR runtime's recommended size. Values below `100` reduce the submitted
HMD render target size. Values above `100` request supersampling relative to the
recommended size, but this is not unlimited: UE converts the value to HMD pixel
density and clamps it to the runtime/device maximum exposed through OpenXR view
configuration limits. Treat the clamp as the practical physical/runtime cap for
the headset.

In UE 5.8, `FHeadMountedDisplayBase` reads the CVar and calls
`IHeadMountedDisplay::SetPixelDensity`. The OpenXR HMD implementation then
calculates render target dimensions from each view's
`recommendedImageRectWidth` / `recommendedImageRectHeight` and the current
pixel density. The OpenXR HMD also computes `RuntimePixelDensityMax` from:

```text
maxImageRectWidth / recommendedImageRectWidth
maxImageRectHeight / recommendedImageRectHeight
```

so the final density cannot exceed the runtime-reported maximum.

PICO exposes three Blueprint query APIs for diagnosing the current resolution
state:

```text
GetViewportSizePICO
GetDefaultRenderTargetSizePICO
GetCurrentRenderTargetSizePICO
```

`GetDefaultRenderTargetSizePICO` returns the OpenXR HMD ideal render target
size. This is based on the runtime's initial recommended image rects, before
pixel-density scaling from `xr.SecondaryScreenPercentage.HMDRenderTarget`. With
mobile multi-view, the two eye views share the same render target position, so
the size is the max per-eye extent rather than left-plus-right width.

`GetCurrentRenderTargetSizePICO` calls OpenXR `CalculateRenderTargetSize` and
returns the current render target allocation size after pixel density is
applied. This is the size affected by
`xr.SecondaryScreenPercentage.HMDRenderTarget`.

`GetViewportSizePICO` returns the active render viewport size used by PICO's
adaptive resolution path. It starts from `GetCurrentRenderTargetSizePICO`,
multiplies by `CurrentDynamicPixelDensity`, and quantizes through
`QuantizeSceneBufferSize`. When dynamic/adaptive resolution is not reducing the
viewport, this normally matches `GetCurrentRenderTargetSizePICO`; when dynamic
resolution is active, the viewport can be smaller than the current render target
allocation.

Practical debugging rule:

```text
Default RT size  = runtime recommended baseline
Current RT size  = baseline * xr.SecondaryScreenPercentage.HMDRenderTarget, clamped
Viewport size    = current RT size * dynamic/adaptive pixel density, quantized
```

## PICO Dynamic Resolution

This behavior is verified for UE 5.8 and PICO OpenXR 6.1.4. Enable PICO dynamic
resolution by checking `Enable Dynamic Resolution` in PICO OpenXR Project
Settings. The property and its startup CVar mapping are:

```text
bDynamicResolution=true
xr.MobilePrimaryScalingMode=1
r.DynamicRes.OperationMode=2
```

The two mode CVars have different responsibilities:

- `xr.MobilePrimaryScalingMode=1` allows dynamic-resolution primary scaling to
  be redirected to the HMD runtime when the mobile renderer would otherwise not
  support it. The PICO plugin also treats any nonzero value as a request to
  initialize its adaptive-resolution path.
- `r.DynamicRes.OperationMode=2` enables UE dynamic resolution regardless of
  Game User Settings. Mode `0` disables dynamic resolution; mode `1` obeys Game
  User Settings. The PICO Project Settings default is `2`.

The current implementation does not resize the render target every time the
adaptive scale changes. It keeps the current RT allocation and renders into a
scaled viewport within that RT. This makes RT allocation and viewport scaling
independent controls:

```text
xr.SecondaryScreenPercentage.HMDRenderTarget = RT allocation scale
r.PICO.DynamicResolution.PixelDensity        = viewport scale override
```

`xr.SecondaryScreenPercentage.HMDRenderTarget` remains available while dynamic
resolution is active. Use it to change the allocated eye-buffer size relative
to the runtime-recommended size. Dynamic resolution then applies its viewport
fraction on top of that allocation:

```text
Current RT size = runtime baseline * HMDRenderTarget percentage, clamped
Viewport size   = Current RT size * CurrentDynamicPixelDensity, quantized
```

`MinimumDynamicResolutionScale` sets the lower bound for the viewport fraction;
its default is `0.6`. The upper bound is always `1.0`, so this path can reduce
the viewport within the current RT but cannot render a viewport larger than the
allocated RT.

The minimum is relative to the current RT allocation, not a fixed pixel size.
Changing `xr.SecondaryScreenPercentage.HMDRenderTarget` therefore also changes
the absolute viewport size represented by `MinimumDynamicResolutionScale`:

```text
Minimum viewport width  = Current RT width  * MinimumDynamicResolutionScale
Minimum viewport height = Current RT height * MinimumDynamicResolutionScale
```

For example, after enlarging or shrinking the RT, a minimum scale of `0.6`
still means 60% of the new RT width and height. The resulting minimum viewport
pixel dimensions change with the RT, and its pixel count is approximately 36%
of the current RT pixel count before scene-buffer quantization. Tune the RT
scale and minimum viewport scale together when defining the application's
absolute resolution and performance range.

`r.PICO.DynamicResolution.PixelDensity` chooses who controls the viewport
fraction:

```text
0    = no manual override; use the value returned by the PICO runtime
> 0  = manually request this viewport fraction
```

The plugin clamps both runtime and manual values to:

```text
[MinimumDynamicResolutionScale, 1.0]
```

Therefore a manual value above `1.0` does not supersample, and a value below the
configured minimum does not bypass the minimum. Use
`xr.SecondaryScreenPercentage.HMDRenderTarget` when the RT allocation itself
must be larger or smaller.

With no manual override, PICO calls `xrUpdateAdaptiveResolutionPICO` each frame.
`AdaptiveResolutionSetting` maps directly to
`r.Mobile.PICO.AdaptiveResolutionSetting` and selects the runtime policy:

```text
0 = HighQuality
1 = Balanced (default)
2 = PowerSaving
```

These values are policy hints interpreted by the PICO runtime. Do not document
fixed scale thresholds for them unless a specific runtime version provides
those guarantees. The runtime-returned scale is still constrained by the
plugin's configured minimum and the fixed `1.0` maximum.

The PICO path also requires runtime support for
`XR_PICO_adaptive_resolution`. If the extension is unavailable, setting
`xr.MobilePrimaryScalingMode` does not install the PICO dynamic-resolution
state. Diagnose startup with the `DynamicResolution resolve` log, which reports
both the scaling-mode value and extension support.

## PICO Super Resolution And Sharpening

PICO OpenXR exposes Super Resolution and sharpening from Project Settings and
through runtime CVars:

```text
r.Mobile.PICO.EnableSuperResolution   # 0 disable, 1 enable
r.Mobile.PICO.SharpeningSetting       # 0 none, 1 normal, 2 quality
r.Mobile.PICO.SharpeningEnhanceMode   # 0 none, 1 fixed foveated, 2 adaptive, 3 both
```

The runtime settings map these properties directly to the CVars:

```text
bEnableSuperResolution -> r.Mobile.PICO.EnableSuperResolution
SharpeningSetting -> r.Mobile.PICO.SharpeningSetting
SharpeningEnhanceMode -> r.Mobile.PICO.SharpeningEnhanceMode
```

Super Resolution and sharpening are mutually exclusive. The Project Settings
tooltips state this on both `Enable SuperResolution` and `Sharpening Setting`.
When diagnosing or configuring a project, do not enable Super Resolution while
also setting `SharpeningSetting` to `NormalSharpening` or `QualitySharpening`.

Current PICO OpenXR implementation applies these settings only while building
the OpenXR projection layer in `FHMDPICO::OnEndProjectionLayer_RHIThread`. This
means the effect is limited to projection layer content, namely the eye buffer.
Do not expect it to affect unrelated composition layers or external overlay
content.

The implementation depends on OpenXR layer-setting extension availability:

```text
XR_FB_composition_layer_settings: normal/quality sharpening flags
XR_PICO_layer_settings: Super Resolution and sharpening enhance-mode flags
```

Project Settings are appropriate for persistent defaults. Because the plugin
registers these CVars as `ECVF_Default` and reads them from the RHI thread when
ending each projection layer, application code can also change them at runtime
through UE's normal Blueprint or C++ console-variable APIs. Use Blueprint
`Execute Console Command`, `APlayerController::ConsoleCommand`, or direct C++
`IConsoleManager` / `IConsoleVariable::Set` when the feature is part of
application behavior.

For example, enabling Super Resolution while disabling sharpening can be
expressed as console commands:

```text
r.Mobile.PICO.EnableSuperResolution 1
r.Mobile.PICO.SharpeningSetting 0
```

For sharpening instead of Super Resolution:

```text
r.Mobile.PICO.EnableSuperResolution 0
r.Mobile.PICO.SharpeningSetting 1
r.Mobile.PICO.SharpeningEnhanceMode 3
```

For device debugging, the same command strings can be injected into a
non-Shipping Android test package through the adb broadcast mechanism documented
in `android_device_logging.md`. Treat adb broadcast as a debug transport, not as
the product runtime interface.

ETFR should be reasoned about separately from ordinary application eye tracking.
It depends on foveated rendering support and its own runtime/permission
requirements. Do not conflate ETFR with the PICO movement eye tracking APIs or
Unreal's standard `OpenXREyeTracker` gaze data path.

## Enabling ETFR

ETFR requires the PICO OpenXR eye tracking setting and the ETFR setting:

```text
bEyeTrackingEnabled=true
bEnableETFR=true
```

`bEnableETFR` is exposed in the PICO OpenXR runtime settings with an edit
condition on `bEyeTrackingEnabled`. The runtime setting code also treats ETFR as
dependent on ET; if ET is disabled while ETFR is enabled, ETFR is cleared and
written back to config.

At runtime, the PICO HMD module checks both settings before enabling the ETFR
configuration path. It also drives `r.Vulkan.AllowFDMOffset` from the combined
ET+ETFR state. When diagnosing ETFR, inspect:

```text
xr.OpenXRMetaEyeTrackedFoveation
r.VRS.Enable
r.Vulkan.VRSFormat
r.Vulkan.AllowFDMOffset
```

`xr.OpenXRMetaEyeTrackedFoveation` is a runtime switch for gaze-driven offset
updates after the ETFR configuration path is enabled. It is not the master
switch for the whole ETFR pipeline. When this CVar is `false`, the PICO path
should still be understood as running through the ETFR-configured rendering
pipeline, but it skips refreshing ET gaze data for foveation offsets and feeds
centered zero gaze points `(0,0)` to the Vulkan FDM offset update. Use this CVar
to pause or resume ET gaze offset updates, not to enable or disable ETFR setup.

## ETFR Permission

When `bEnableETFR` is enabled, PICO OpenXR adds the Android manifest permission:

```text
com.pico.xrpermission.ETFR
```

The manifest declaration is provided by the plugin, but the runtime permission
grant is still the developer's responsibility. ETFR permission is independent
from ordinary eye tracking permission:

```text
com.picovr.permission.EYE_TRACKING
```

If an application only uses ETFR and does not read application-level eye
tracking data, it may request only `com.pico.xrpermission.ETFR`. Do not request
`com.picovr.permission.EYE_TRACKING` just because ETFR is enabled unless the app
also reads gaze/eye tracking data through the PICO movement APIs or Unreal eye
tracker APIs.

## Tile Visualizer

PICO OpenXR provides a Blueprint component for visual debugging:

```text
Plugins/PICOOpenXR/Content/TileVisualizer/BP_TileVisualizerComponent.uasset
```

Use it to visualize the current FFR level and ETFR effect on device. Attach the
component directly under the Pawn camera component using snap-to-attach
semantics. Do not resize or otherwise force a transform by default. The intended
behavior is that the visualizer follows head motion like a sphere around the
headset view.

When the visualizer is added directly to an existing Blueprint Pawn, that
Blueprint creates a hard asset reference and no extra cook directory is needed
for the visualizer.

Only add an explicit cook directory when C++ references this component solely
through a soft reference, string path, or runtime `LoadObject`/`LoadSynchronous`
path. In that pure C++ soft-reference case, the cooker may not discover it as a
hard dependency, so add the plugin content directory that contains the visualizer
to `DirectoriesToAlwaysCook`, for example the `/PICOOpenXR/TileVisualizer`
content path.
