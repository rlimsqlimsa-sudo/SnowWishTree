# Passthrough

## Opening And Closing PICO VST

PICO Video See Through (VST) / passthrough has two usage levels.

For simple VST on/off, configure the project correctly, then use the
engine-provided OpenXR environment blend mode API. A PICO passthrough stereo
layer is not required for this basic case.

Use PICO passthrough stereo layers only when the project needs explicit
passthrough composition layers or visual effects, such as fullscreen
passthrough styling, color mapping, edge rendering, overlay/underlay ordering,
custom shape passthrough, or depth-supported projected passthrough geometry.

Project setup:

```ini
[/Script/PICOOpenXRRuntimeSettings.PICOOpenXRRuntimeSettings]
bEnableVST=True

[/Script/Engine.RendererSettings]
r.Mobile.PropagateAlpha=True
r.PostProcessing.PropagateAlpha=True
```

In UE 5.8 the correct post-processing CVar is
`r.PostProcessing.PropagateAlpha`. If a note or config uses
`r.PostProcess.PropagateAlpha`, treat it as a typo and fix it; the engine
renderer settings class maps Alpha Output to `r.PostProcessing.PropagateAlpha`.

`bEnableVST` is the PICO OpenXR project setting named `Enable Video
Seethrough`. It is a startup/package-level capability switch. When true, the
PICO Android APL writes:

```xml
<addFeature android:name="com.oculus.feature.PASSTHROUGH" android:required="true"/>
<meta-data android:name="enable_vst" android:value="1" />
```

The PICO passthrough OpenXR extension plugin also uses this setting before the
OpenXR instance is created. If `bEnableVST` is true, it requests:

```text
XR_FB_passthrough
XR_FB_triangle_mesh
```

After `xrGetSystem`, the plugin checks that both extensions are enabled and
queries `XrSystemPassthroughProperties2FB`. `GetSupportedPassthroughPICO`
returns whether the extension path is active and outputs whether the current
device supports passthrough, color passthrough, and depth passthrough. Use this
query before creating PICO passthrough stereo layers. For simple environment
blend-mode switching, the essential runtime query is UE's
`GetSupportedEnvironmentBlendModes`.

Simple runtime VST switching is controlled through the OpenXR environment blend
mode. Use UE's engine-provided OpenXR Blueprint API:

```text
Get Supported Environment Blend Modes
Set Environment Blend Mode(AlphaBlend)
Get Environment Blend Mode
```

`SetEnvironmentBlendMode(None)` is ignored by UE. `SetEnvironmentBlendMode`
only changes the selected blend mode if the runtime reports that the requested
mode is supported. `GetSupportedEnvironmentBlendModes` returns the runtime's
supported modes in preference order. For VST, prefer `AlphaBlend` when it is
available. To return to fully opaque VR rendering, set the blend mode back to
`Opaque`.

The low-level fallback is the CVar:

```ini
xr.OpenXREnvironmentBlendMode=3 ; Alpha Blend
```

The CVar values are:

```text
1 = Opaque
2 = Additive
3 = Alpha Blend
```

The CVar overrides the selected blend mode at frame submission time. Prefer the
Blueprint API for normal runtime switching because it validates against the
runtime's supported environment blend modes.

Simple runtime open flow:

```text
Enable bEnableVST before launch/package
Enable r.Mobile.PropagateAlpha and r.PostProcessing.PropagateAlpha
At runtime, verify GetSupportedEnvironmentBlendModes includes AlphaBlend
Call SetEnvironmentBlendMode(AlphaBlend)
```

Simple runtime close flow:

```text
Call SetEnvironmentBlendMode(Opaque)
```

Use PICO passthrough stereo layers for advanced passthrough visuals, not for the
minimal VST toggle. Create a passthrough layer through
`UPassthroughLayerComponentPICO`, using one of the PICO stereo layer shapes:

```text
Passthrough Full Screen Layer PICO
Passthrough Custom Shape Layer PICO
```

`Passthrough Full Screen Layer PICO` creates an
`XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB` layer and is the usual full
screen VST choice. `Passthrough Custom Shape Layer PICO` creates an
`XR_PASSTHROUGH_LAYER_PURPOSE_PROJECTED_FB` layer and can attach static mesh
geometry through `AddSurfaceGeometryPICO`; the static mesh must have CPU access
available because the plugin reads its vertices and indices.

Layer placement matters:

```text
Underlay: passthrough layer is inserted before projection layers.
Overlay: passthrough layer is appended after projection layers.
```

For ordinary mixed reality, use an underlay plus scene alpha so virtual content
composites over the camera image. This is why mobile alpha propagation and
post-processing alpha propagation must be enabled. Without propagated alpha, an
AlphaBlend environment can still appear effectively opaque because the scene
does not preserve useful transparency for the runtime compositor.

Advanced layer open flow:

```text
Enable bEnableVST before launch/package
Enable r.Mobile.PropagateAlpha and r.PostProcessing.PropagateAlpha
At runtime, call GetSupportedPassthroughPICO
If supported, call SetEnvironmentBlendMode(AlphaBlend)
Create/show a UPassthroughLayerComponentPICO with a full-screen underlay shape
```

Advanced layer close flow:

```text
Hide or unregister the UPassthroughLayerComponentPICO, or call PausePassthroughPICO
Call SetEnvironmentBlendMode(Opaque)
```

`PausePassthroughPICO` and `ResumePassthroughPICO` pause/resume an already
created passthrough layer. Unregistering the component destroys the passthrough
layer. These calls do not replace the startup requirement to request the
OpenXR passthrough extensions.

Troubleshooting checklist:

- Verify `bEnableVST=True` was present before launch/package.
- Verify the Android manifest contains `enable_vst=1`.
- Verify `GetSupportedPassthroughPICO` returns a valid extension path and
  `Support=True` on device.
- Verify `GetSupportedEnvironmentBlendModes` includes `AlphaBlend`.
- Verify the app sets `AlphaBlend` for VST and `Opaque` when returning to VR.
- Verify `r.Mobile.PropagateAlpha=True` and
  `r.PostProcessing.PropagateAlpha=True`.
- For advanced effects only, verify a PICO passthrough layer component exists,
  is visible, and uses a PICO passthrough shape.
