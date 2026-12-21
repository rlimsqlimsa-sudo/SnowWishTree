# VR Test Pawn Conventions

When creating a VR test Pawn for PICO OpenXR workflows, apply these defaults
unless the developer explicitly asks for a different setup.

## Component Layout

- Use a root scene component named `VROrigin`.
- Attach the camera and feature-specific test components under `VROrigin`.
- Keep generated assets under `/Game/PICOUnrealMCP` by default.

`VROrigin` is the stable tracking-origin component name. Do not leave the root as
`DefaultSceneRoot` for generated VR test Pawns.

## Runtime Defaults

On `BeginPlay`, call Unreal's HMD tracking origin API and set the tracking origin
to local floor:

```text
EHMDTrackingOrigin::LocalFloor
```

Also set the Pawn default:

```text
Auto Possess Player = Player0
```

The goal is that a developer can drag the generated Pawn into a level, package
for a PICO device, and immediately run the smoke test without additional
GameMode or possession setup.

## Scene Placement

If the developer asks MCP to place the generated test Pawn into the current
scene, prefer the existing `PlayerStart` location and rotation. Do not place the
Pawn at an arbitrary origin or hard-coded offset unless the developer requested
that location or no usable `PlayerStart` exists.

When no `PlayerStart` can be found, choose a conservative visible location and
report the fallback explicitly.
