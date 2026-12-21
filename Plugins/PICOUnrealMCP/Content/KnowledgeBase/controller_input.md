# PICO Controller Input

PICO controller input smoke tests should use Enhanced Input assets in project
content and should register the default Input Mapping Context in Project
Settings before the OpenXR session starts.

## Recommended Setup

- Create project assets under `/Game/PICOUnrealMCP`, not under plugin content.
- Create one `UInputAction` per PICO controller `FKey`.
- Create one default `UInputMappingContext` that maps every PICO controller key
  to its matching Input Action.
- Add that IMC to `UEnhancedInputDeveloperSettings::DefaultMappingContexts`
  with `bAddImmediately=true`.
- Use the generated test Pawn as a quick smoke-test reference. It sets
  `EHMDTrackingOrigin::LocalFloor` on BeginPlay and prints each triggered Input
  Action with its bool or axis value. On-screen debug messages use the Input
  Action name as the print key and use world delta seconds as the display
  duration so continuous axis events update in place instead of piling up on
  screen.

The IMC asset and Default Mapping Context registration are the reusable parts of
this setup. A developer can use the generated `IA_PICO_*` actions and
`IMC_PICOController_AllButtons` from their own Pawn, character, or input
component. `BP_PICOControllerInputTestPawn` is only a fast validation asset, not
the required integration point.

## Why Default IMC Matters

OpenXR builds enhanced action sets from Enhanced Input default mapping contexts
when the XR session is attached. Runtime calls to add a mapping context to the
Enhanced Input subsystem can make gameplay code receive legacy fallback key
events, but they do not rebuild OpenXR enhanced actions after session attach.

For developer support and fresh-project tests, always prefer a default IMC so
the runtime sees the action bindings and avoids the warning:

```text
No mapping context provided in the OpenXR Input project settings, action bindings will not be visible to the OpenXR runtime.
```

## PICO Key Source

The PICO controller key names come from the engine `PICOController` plugin. The
MCP tool should load that module and verify the keys through `EKeys` instead of
redeclaring controller input behavior.

Current key coverage:

- Left: X/Y press and touch, menu, grip click/axis, trigger click/axis/touch,
  thumbstick 2D/X/Y/click/touch.
- Right: A/B press and touch, grip click/axis, trigger click/axis/touch,
  thumbstick 2D/X/Y/click/touch.

## Tooling

Use `PICOUnrealMCP.PICOOpenXRControllerInputToolset.ApplyPICOControllerInputTestSetup`.
Run it with `bDryRun=true` first, then use `bDryRun=false` only after developer
approval.

After applying the tool, developers who already have their own Pawn should bind
to the generated `IA_PICO_*` actions in that Pawn. They do not need to use the
generated test Pawn as long as the generated IMC remains listed in Enhanced
Input Default Mapping Contexts before the OpenXR session starts.
