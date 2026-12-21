# Hand Tracking

PICO hand tracking setup has two separate parts: enabling the runtime feature,
and placing PICO hand components in the Pawn under the same tracking origin as
the camera.

## Prerequisites

- The project should first pass the baseline PICO project health checks for
  Android/OpenXR development.
- Enable the `PICOOpenXR` plugin.
- Enable Unreal's built-in `OpenXRHandTracking` plugin.
- Use the project-local `PICOOpenXR` plugin copy when changing plugin source so
  the module can be rebuilt with the project.

## Runtime Setting

In Project Settings > PICO OpenXR > Hand Tracking, enable:

```text
Enable Hand Tracking
```

This maps to `UPICOOpenXRRuntimeSettings::bIsHandTrackingUsed` in
`PICOOpenXRRuntimeSettings.h`.

The related `Enable Hand Interaction` setting is gated by `Enable Hand
Tracking` and defaults to enabled. Do not treat it as a replacement for the base
hand tracking toggle.

## Hand Interaction Extension

`Enable Hand Interaction` maps to
`UPICOOpenXRRuntimeSettings::bEnableHandInteractionEXT`. When both
`bIsHandTrackingUsed` and `bEnableHandInteractionEXT` are true, the
`PICOOpenXRHandInteraction` module requests:

```text
XR_EXT_hand_interaction
```

This extension is separate from skeletal hand tracking. Hand tracking provides
hand joints and hand meshes; hand interaction exposes common interaction poses
and gesture-like action values through the normal OpenXR action system.

The PICO module suggests bindings for the interaction profile:

```text
/interaction_profiles/ext/hand_interaction_ext
```

Pose sources:

```text
/user/hand/left/input/grip/pose
/user/hand/right/input/grip/pose
/user/hand/left/input/aim/pose
/user/hand/right/input/aim/pose
/user/hand/left/input/pinch_ext/pose
/user/hand/right/input/pinch_ext/pose
/user/hand/left/input/poke_ext/pose
/user/hand/right/input/poke_ext/pose
```

These are exposed as motion sources:

```text
LeftGrip, RightGrip
LeftAim, RightAim
LeftPinch, RightPinch
LeftPoke, RightPoke
```

Use a Motion Controller Component with one of those motion sources when a
Blueprint needs a tracked interaction pose. `AnyHand` returns the first tracked
left or right grip pose. If `Support Hand Interaction Left Right` is enabled,
the generic `Left` and `Right` motion sources are remapped to `LeftGrip` and
`RightGrip`.

Enhanced Input keys:

```text
PICOHI_Left_Pinch_Axis
PICOHI_Left_Pinch_Click
PICOHI_Left_Aim_Axis
PICOHI_Left_Aim_Click
PICOHI_Left_Grasp_Axis
PICOHI_Left_Grasp_Click
PICOHI_Right_Pinch_Axis
PICOHI_Right_Pinch_Click
PICOHI_Right_Aim_Axis
PICOHI_Right_Aim_Click
PICOHI_Right_Grasp_Axis
PICOHI_Right_Grasp_Click
```

The module maps Enhanced Input key names to OpenXR action paths by convention:

```text
pinch axis -> /input/pinch_ext/value
pinch click -> /input/pinch_ext/ready_ext
aim axis -> /input/aim_activate_ext/value
aim click -> /input/aim_activate_ext/ready_ext
grasp axis -> /input/grasp_ext/value
grasp click -> /input/grasp_ext/ready_ext
```

Axis actions are `XR_ACTION_TYPE_FLOAT_INPUT`; click/ready actions are
`XR_ACTION_TYPE_BOOLEAN_INPUT`. The ready actions mean the runtime considers
the hand shape and tracking state ready to perform that gesture; they should not
be treated as ordinary button clicks without thinking about UX. Use ready
signals for affordances or intent hints, and use the axis value for actual
activation thresholds when the application needs more control.

Input mapping contexts must be known before OpenXR action sets are attached for
the current session. The module loads default Enhanced Input mapping contexts
from `UEnhancedInputDeveloperSettings` when default mapping contexts are
enabled, and also exposes `AttachInputMappingContexts` /
`SetEnhancedInputUserSettings` before actions are attached. Adding mappings
after session action attachment is too late for the OpenXR action bindings.

## Test Pawn Layout

For a simple validation Pawn:

1. Create or open a test Pawn with an XR tracking origin component and a camera
   under that tracking origin.
2. Add two `UHandTrackingComponentPICO` components under the tracking origin,
   not directly under the camera.
3. Name the components clearly, for example `PICOHand_Left` and
   `PICOHand_Right`.
4. Set `PICOHand_Left.SkeletonMeshType` to `HandLeft`.
5. Set `PICOHand_Right.SkeletonMeshType` to `HandRight`.

`UHandTrackingComponentPICO` defaults `SkeletonMeshType` to `HandLeft`, so the
right-hand component must be changed explicitly. The component uses built-in
PICO hand meshes by default through `bUseBuiltInHandMesh=true`; this is the
fastest smoke-test path before introducing custom skeletal meshes.

## Verification

Run the Pawn on a PICO headset after the runtime setting and plugins are active.
Both hand components should follow the corresponding physical hands. If both
visual hands behave like the left hand, inspect the right component first and
confirm its `SkeletonMeshType` is `HandRight`.

If hand data is still unavailable, diagnose in this order:

1. Re-run the baseline project health check.
2. Confirm both `PICOOpenXR` and `OpenXRHandTracking` are enabled.
3. Confirm `Enable Hand Tracking` is enabled in PICO OpenXR project settings.
4. Confirm the components are under the tracking origin and use the correct
   left/right `SkeletonMeshType` values.

## Development Reference Module

When a developer asks how to build PICO hand tracking features, prefer the
project-local `PICOOpenXRHandTracking` module as the first PICO-specific source
reference:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRHandTracking
```

This module is the practical reference for PICO hand tracking development in
this plugin. It contains the usual Unreal hand tracking integration patterns
and the PICO Blueprint API surface, including:

- `UHandTrackingComponentPICO` for Pawn component setup, runtime hand pose
  updates, built-in hand meshes, custom bone mapping, and gesture capture.
- `UPICOHandTrackingFunctionLibrary` for Blueprint-callable hand tracking
  utility APIs.
- Gesture recognizer assets and semantic recognizer assets for pose matching
  and higher-level hand gesture logic.
- The module startup/runtime code that shows how the PICO hand tracking feature
  is wired into the PICO OpenXR plugin.

Use engine-level Unreal MCP tools first to inspect live project state, plugin
state, Blueprint assets, and settings. Use the PICO module source when the user
asks about hand tracking API usage, Blueprint nodes, component behavior,
gesture recognition, custom hand meshes, or how PICO's implementation maps onto
Unreal's normal hand tracking workflow.
