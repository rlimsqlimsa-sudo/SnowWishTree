# PICO Runtime Settings

## XR Loading Screen And PICO OS Splash

There are two different "loading/splash" concepts that agents must keep
separate when helping PICO OpenXR projects.

XR loading screens are Unreal runtime HMD loading screens. They are appropriate
for hiding level streaming or map transition stalls after the XR system is
running. Use the engine-provided `XRBase` Blueprint nodes instead of adding a
PICO-specific wrapper by default:

```text
Set Loading Screen
Add Loading Screen Splash
Show Loading Screen
Hide Loading Screen
Clear Loading Screen Splashes
```

Relevant UE 5.8 source:

```text
Engine/Plugins/Runtime/XRBase/Source/XRBase/Public/XRLoadingScreenFunctionLibrary.h
Engine/Plugins/Runtime/XRBase/Source/XRBase/Private/XRLoadingScreenFunctionLibrary.cpp
Engine/Plugins/Runtime/XRBase/Source/XRBase/Private/DefaultXRLoadingScreen.cpp
```

The Blueprint `Set Loading Screen` node clears existing splashes, builds one
`IXRLoadingScreen::FSplashDesc`, and optionally shows it immediately. Its
`Offset` is a 3D offset relative to tracking space, in meters. Its `Scale` is
the quad size; a zero scale produces no useful visible image. Epic's published
OpenXR loading-screen example uses a texture, a nonzero scale such as
`(1.0, 1.0)`, an offset such as `(1.0, 0.0, 0.5)`, then `Show Loading Screen`,
a short `Delay`, the level streaming operation, and `Hide Loading Screen`.

For robust level transitions:

```text
Set Loading Screen -> Show Loading Screen -> short Delay -> Load Stream Level -> Hide Loading Screen
```

The short delay is useful because the loading screen may need a frame to become
visible before blocking work begins. Another valid pattern is to show the
loading screen before opening/loading the next level and hide it from the next
level's `BeginPlay`; in that case the source level does not need to guess when
the destination has finished becoming visible.

The default UE implementation uses stereo layers. It requires an active
`GEngine->XRSystem`, a valid stereo rendering device, and a stereo layer system
that supports `PushLayerState` / `PopLayerState`. When shown, it pushes layer
state, hides the background layer, and creates tracker-locked stereo layers for
the splash texture. If the loading screen does not appear on device, verify that
the OpenXR runtime is active and that stereo layers are working before debugging
the texture asset itself.

Do not assume media playback works through XR loading screens. Epic's OpenXR
loading-screen documentation states that Media Framework playback is not
currently supported for XR loading screens. Prefer static textures unless the
current engine/runtime path has been tested on target hardware.

PICO `Enable OS Splash` is different. It maps to
`UPICOOpenXRRuntimeSettings::bUsingOSSplash` and `OSSplashScreen`. Some PICO
documentation or UI text may describe the same setting as `Is OS Splash Used`.

Use OS Splash when the game has a long startup path before the first rendered
game frame. Unreal needs time to initialize the render thread and other game
resources. Without an OS Splash, the system continues showing its default
loading UI during this gap, which can make players think the app has frozen or
crashed. With OS Splash enabled, the system loading spinner is replaced by a
developer-provided image until the app can submit its first real scene frame.
Treat it as startup reassurance for the player, not as a general in-game level
loading mechanism.

To configure it, enable OS Splash in Project Settings under the PICO OpenXR
panel and select a custom OS Splash image. The current implementation supports
PNG images. The source image can be chosen from any location on the development
machine. In editor, changing the setting copies the selected PNG to the project
root as `pico_splash.png`; this generated project-root file can be managed by
Git. During Android packaging, the PICO Android APL stages it as
`assets/pico_splash.png` and writes the Android manifest metadata:

```text
<meta-data android:name="pvr.app.splash" android:value="1" />
```

Use PICO OS Splash for the app startup / platform splash phase. Use Unreal XR
loading screens for in-app XR transitions after the session and stereo layers
are available. These mechanisms are complementary, not interchangeable.

## Display Refresh Rate

`Setup Device Display Refresh Rate` maps to
`UPICOOpenXRRuntimeSettings::DisplayRefreshRate`.

The setting is applied after the OpenXR session is created, through the
`XR_FB_display_refresh_rate` extension. PICO OpenXR first enumerates the
device-supported rates, reads the current runtime rate, then requests the
configured rate when the project setting selects an explicit value.

`EDisplayRefreshRatePICO::Default` maps to `0.0f`. Treat this as "do not
override the system/runtime default" in developer guidance. Explicit settings
map to fixed request values:

```text
Rate72  -> 72.0
Rate90  -> 90.0
Rate120 -> 120.0
```

Developers can also override the refresh rate at runtime from Blueprint:

```text
UHMDFunctionLibraryPICO::GetSupportedDisplayRefreshRatesPICO
UHMDFunctionLibraryPICO::GetCurrentDisplayRefreshRatePICO
UHMDFunctionLibraryPICO::SetDisplayRefreshRatePICO
```

The runtime setter succeeds only when `XR_FB_display_refresh_rate` is enabled,
an OpenXR session exists, and the requested float exactly matches one of the
enumerated supported rates. Query supported rates first instead of assuming a
device supports 72, 90, or 120 Hz.

`GetCurrentDisplayRefreshRatePICO` can return the cached value or, when
`DoubleCheck` is true, query `xrGetDisplayRefreshRateFB` and require it to match
the plugin's cached event value. Use the double-check path for diagnostics; for
ordinary UI display, the cached value is usually the simpler runtime state.

Refresh-rate changes are surfaced through:

```text
UDelegateManagerPICO::OnDeviceDisplayRefreshRateChanged
```

Current source caveat: the delegate is declared as
`(NewDisplayRefreshRate, OldDisplayRefreshRate)`, but the event handler
broadcasts the OpenXR event values as `(fromDisplayRefreshRate,
toDisplayRefreshRate)`. When documenting or binding this delegate, verify the
actual parameter order in the plugin version being used.

## Content Protect

`Enable Content Protect` maps to `UPICOOpenXRRuntimeSettings::bContentProtectEXT`.
When it is enabled and the runtime exposes
`XR_FB_composition_layer_secure_content`, PICO OpenXR adds
`XrCompositionLayerSecureContentFB` to the projection layer chain with
`XR_COMPOSITION_LAYER_SECURE_CONTENT_REPLACE_LAYER_BIT_FB`.

The practical effect is that the eye buffer is protected from system screen
recording. On device, the system recorder should not capture the application
eye-buffer image when this setting is active.

Current implementation scope:

```text
Project setting:
Plugins/PICOOpenXR/Source/PICOOpenXRRuntimeSettings/Public/PICOOpenXRRuntimeSettings.h

Runtime enable path:
Plugins/PICOOpenXR/Source/PICOOpenXRHMD/Private/PICO_HMD.cpp

Blueprint API:
UHMDFunctionLibraryPICO::EnableContentProtectPICO(bool Enable)
```

This is projection-layer content protection only. Do not treat it as a general
Android media, camera, mirror-window, overlay, or arbitrary composition-layer
privacy mechanism unless the relevant path is verified separately on device.
