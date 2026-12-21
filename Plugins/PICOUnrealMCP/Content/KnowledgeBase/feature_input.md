# PICO Input

## Battery Queries

PICO OpenXR exposes controller battery through the Blueprint API:

```text
GetControllerBatteryLevelPICO(Hand, Level)
```

This API is named as a legacy controller battery query, but the current
implementation first tries the newer EXT-based path:

```text
UHMDFunctionLibraryPICO::GetBatteryStateDisplayPICO
XR_EXT_interaction_profile_battery_state_display
```

If the EXT query succeeds, `GetControllerBatteryLevelPICO` returns the EXT
`Valid` flag and fills `Level`. If the EXT path is unavailable, it falls back to
the legacy controller action path:

```text
/user/hand/left/input/battery/value
/user/hand/right/input/battery/value
```

Use `GetBatteryStateDisplayPICO` directly when the caller needs richer state
than level alone. It can query left controller, right controller, and HMD/head
paths, and returns:

```text
Valid
BatteryLevel
Charging
PluggedIn
NoBattery
```

For older code that only needs left/right controller level, keep using
`GetControllerBatteryLevelPICO`; it preserves compatibility while benefiting
from the newer EXT battery path on devices that support it.

## Parametric And Wideband Haptics

PICO wideband haptics use the OpenXR extension:

```text
XR_EXT_haptic_parametric
```

At startup the input module requests this extension and creates left/right
`XR_ACTION_TYPE_VIBRATION_OUTPUT` actions only when the extension is enabled.
At session time it queries `xrHapticParametricGetPropertiesEXT` per hand to get
the device-supported frequency range, ideal frame submission interval, and
minimum first-frame duration.

Blueprint entry points:

```text
PlayHapticEffectPICO(HapticEffect, Hand, Scale, bLoop, bUseTestCurve, TestCurveNumKeys, TestCurveDuration, MaxPointsPerFrame)
StopHapticEffectPICO(Hand)
PlayPHFHapticAssetPICO(PHFAsset, Hand, Scale, bLoop, MaxPointsPerFrame)
```

`PlayHapticEffectPICO` accepts `UHapticFeedbackEffect_Curve`. It can also accept
`UHapticFeedbackEffect_Buffer`, which the implementation converts to a curve by
mapping buffer amplitudes from `0..255` into normalized amplitude and assigning
a neutral frequency value of `0.5`.

If `bUseTestCurve=true`, the passed `HapticEffect` may be null. The function
generates a synthetic curve with `TestCurveNumKeys` keys over
`TestCurveDuration`. This is useful for validating whether the runtime path is
single-shot or streaming:

```text
TestCurveNumKeys <= 500: single-shot-sized test
TestCurveNumKeys >= 501: streaming-sized test
```

The OpenXR parametric haptics limit is:

```text
XR_HAPTIC_PARAMETRIC_MAX_POINTS_TRANSIENTS_EXT = 500
```

When amplitude or frequency curve keys exceed that limit, the implementation
uses streaming frames. Setting `MaxPointsPerFrame > 0` also forces streaming
mode even for smaller curves; the value is clamped to `1..500`. Leave
`MaxPointsPerFrame=0` for auto mode unless deliberately testing frame chunking
or runtime limits.

Before playback, the implementation stops any existing haptic effect on that
hand. `StopHapticEffectPICO` also resets streaming and loop state before calling
`xrStopHapticFeedback`.

## PHF Assets

`UPICOHapticAsset` stores PICO Haptic Format data:

```text
PHFVersion
FrameDuration
PatternData_L
PatternData_R
```

Each `FPICOHapticFrameData` contains:

```text
FrameSeq
Play
Frequency
Loop
Gain
```

`PlayPHFHapticAssetPICO` selects the left or right pattern data based on
`Hand`. Frames with `Play > 0` become active amplitude/frequency keys. Frames
with `Play == 0` still emit zero amplitude with neutral frequency so timing is
preserved.

PHF frequency values are absolute Hz values. The playback path queries the
effective device frequency range and normalizes each PHF frequency using:

```text
(Frequency - MinFrequencyHz) / (MaxFrequencyHz - MinFrequencyHz)
```

If the runtime does not report a valid frequency range for PHF playback, the
implementation falls back to the extension constants:

```text
XR_HAPTIC_PARAMETRIC_FREQUENCY_MIN_HZ_EXT = 1
XR_HAPTIC_PARAMETRIC_FREQUENCY_MAX_HZ_EXT = 1000
```

Use `PlayPHFHapticAssetPICO` for authored PICO haptic assets because it
preserves PHF-specific behavior such as play-state handling and absolute
frequency conversion. Use `PlayHapticEffectPICO` for ordinary Unreal curve or
buffer haptic assets and for test curves.

Troubleshooting checklist:

- Confirm `XR_EXT_haptic_parametric` is enabled in logs.
- Confirm the target hand reports parametric haptic support.
- For PHF playback, confirm the selected hand has non-empty pattern data.
- Confirm the PHF asset has at least one frame with `Play > 0`.
- Use `MaxPointsPerFrame=0` unless streaming behavior needs to be forced.
- Call `StopHapticEffectPICO` before changing gameplay state that should cancel
  pending loop or streaming haptics.
