# PICO OpenXR MCP Examples

This directory stores concrete examples for using `PICOUnrealMCP` toolsets,
skills, and knowledge base content together.

Use this directory for Blueprint, asset, content, and interaction-flow examples.
C++-oriented reference examples live under `Source/PICOUnrealMCP/Examples/`.

Example design principles are kept in `INTERNAL_DEVELOPMENT_GUIDE.md` under
`Core Principle 3: Follow UE MCP Extension Design Guidance`.

## Fresh Project: PICO Controller Input Smoke Test

Use this example when a developer starts with a new Unreal project and wants to
quickly verify PICO controller buttons, touches, grips, triggers, and
thumbsticks.

1. Ask for a dry-run:

```text
Call PICOUnrealMCP.PICOOpenXRControllerInputToolset.ApplyPICOControllerInputTestSetup with bDryRun=true.
```

2. Review the planned assets:

```text
/Game/PICOUnrealMCP/Input/IMC_PICOController_AllButtons
/Game/PICOUnrealMCP/Input/IA_PICO_*
/Game/PICOUnrealMCP/Blueprints/BP_PICOControllerInputTestPawn
```

3. After explicit developer approval, apply the setup:

```text
Call PICOUnrealMCP.PICOOpenXRControllerInputToolset.ApplyPICOControllerInputTestSetup with bDryRun=false.
```

4. Verify Project Settings:

```text
Project Settings > Enhanced Input > Default Mapping Contexts
```

`IMC_PICOController_AllButtons` should be present with `bAddImmediately=true`.

5. Run the test Pawn:

Use `BP_PICOControllerInputTestPawn` as the default pawn, or place it in a test
map and possess it. The Pawn sets Local Floor tracking origin on BeginPlay and
prints `PICO Controller Input: IA_* Value=*` for each triggered action. Boolean
actions print `true/false`; axis actions print their current axis value. Each
on-screen message is keyed by the Input Action name and uses world delta seconds
as its display duration, so continuous axis values update in place instead of
piling up on screen.

If the developer already has a Pawn, keep using that Pawn. Bind its input logic
to the generated `IA_PICO_*` actions and keep
`IMC_PICOController_AllButtons` in Enhanced Input Default Mapping Contexts. The
generated Pawn is only a smoke-test reference.

6. Check the OpenXR input path:

The log should not contain:

```text
No mapping context provided in the OpenXR Input project settings
```

## Fresh Project: PICO Hand Tracking Smoke Test

Use this example when a developer wants to quickly verify PICO hand tracking
with the PICO hand component and built-in hand meshes.

1. Start with the baseline project health check:

```text
Call PICOUnrealMCP.PICOOpenXRDiagnosticToolset.GetProjectHealthCheck.
```

Resolve errors that block normal PICO OpenXR Android development before
debugging hand tracking itself.

2. Verify required plugins:

```text
PICOOpenXR
OpenXRHandTracking
```

Both plugins must be enabled. `PICOOpenXR` provides the PICO runtime integration
and `OpenXRHandTracking` provides Unreal's built-in OpenXR hand tracking path.

3. Enable PICO hand tracking:

```text
Project Settings > PICO OpenXR > Hand Tracking > Enable Hand Tracking
```

This writes `bIsHandTrackingUsed=true` for
`UPICOOpenXRRuntimeSettings`.

4. Create a test Pawn layout:

```text
TestPawn
  TrackingOrigin
    Camera
    PICOHand_Left
    PICOHand_Right
```

Add both hand components under the tracking origin, which is the camera's parent
in the XR Pawn hierarchy. Do not attach them directly under the camera.

5. Configure each PICO hand component:

```text
PICOHand_Left.SkeletonMeshType = HandLeft
PICOHand_Right.SkeletonMeshType = HandRight
```

`UHandTrackingComponentPICO` defaults to `HandLeft`, so the right component must
be changed explicitly. Keep `bUseBuiltInHandMesh=true` for the first smoke test
unless the developer is validating a custom hand mesh and bone mapping.

6. Verify on device:

Run the Pawn on a PICO headset. The left and right visual hands should track the
matching physical hands. If both components look like left-hand data, inspect
`PICOHand_Right.SkeletonMeshType` first. If no hand data appears, re-check the
plugin state, `Enable Hand Tracking`, and the baseline health report.

## Development Reference: PICO Hand Tracking APIs

Use this example when a developer asks how to implement a PICO hand tracking
feature, which Blueprint API to call, how gesture recognition works, or how a
custom hand mesh should be wired.

1. Check live project state first:

```text
Call PICOUnrealMCP.PICOOpenXRDiagnosticToolset.GetProjectHealthCheck.
Call PICOUnrealMCP.PICOOpenXRDiagnosticToolset.GetModuleStatus.
```

Confirm `PICOOpenXRHandTracking` is available before giving implementation
advice that depends on PICO APIs.

2. Use the PICO hand tracking module as the source reference:

```text
Plugins/PICOOpenXR/Source/PICOOpenXRHandTracking
```

Start from these files based on the developer's question:

```text
Public/PICO_HandTrackingComponent.h
Public/PICO_HandTrackingFunctionLibrary.h
Public/PICO_HandGestureRecognizerAsset.h
Public/PICO_HandGestureSemanticRecognizerAsset.h
Private/PICO_HandTrackingComponent.cpp
Private/PICO_HandTrackingFunctionLibrary.cpp
```

3. Map the question to the right API surface:

```text
Pawn setup and visual hands          -> UHandTrackingComponentPICO
Blueprint utility calls              -> UPICOHandTrackingFunctionLibrary
Pose matching and captured gestures  -> UPICOHandGestureRecognizerAsset
Semantic gesture rules               -> UPICOHandGestureSemanticRecognizerAsset
Custom skeletal mesh bone mapping    -> UHandTrackingComponentPICO.BoneMappings
```

4. Answer with both the Blueprint-facing path and the implementation reference.

For example, if the developer asks how to test a custom gesture, explain the
Blueprint asset/component workflow, then point to the recognizer asset headers
and `PICO_HandTrackingComponent.cpp` for the runtime matching behavior.

## Editor Restart: Same-Conversation MCP Recovery

Use this example when an agent must close or restart Unreal Editor before it can
finish a compile-driven workflow, such as after adding or changing reflected C++
types, Blueprint-callable APIs, Blueprint-spawnable components, or after a clean
UBT build that cannot run while the editor is open.

1. Decide whether the restart is required. Do not restart for ordinary MCP
editor operations, Blueprint or asset edits, non-restart settings changes, or
implementation-only C++ changes that Live Coding can handle.

2. Before restarting, state the interruption clearly:

```text
I need to restart Unreal Editor so the C++ reflection changes are visible to
Blueprints. Unreal MCP runs inside the editor process, so MCP tool calls will
disconnect while UE is closed. I will continue in this same conversation after
you reconnect the Unreal MCP entry in Trae.
```

3. Prefer the editor-native restart path when the editor is still reachable:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.RequestEditorRestart with
bDryRun=true and bWarn=true.
```

After approval:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.RequestEditorRestart with
bDryRun=false and bWarn=true.
```

4. If the editor must be closed for a full UBT build, do the non-MCP terminal
work while Unreal MCP is unavailable.

5. After UE starts again, stop and ask for an explicit checkpoint:

```text
Unreal Editor has restarted. Please reconnect the Unreal MCP connection, then
confirm so I can continue using Unreal MCP in this same conversation.
```

When the client supports buttons, offer these labels:

```text
UE has restarted; MCP is reconnected
Not ready yet
```

6. Continue only after the developer confirms. The first post-confirmation MCP
call must verify tool discovery:

```text
Call list_toolsets.
Call PICOUnrealMCP.PICOOpenXRDiagnosticToolset.GetPICOMCPCapabilities if the
PICO toolsets are visible.
```

7. Resume the original editor task only after tool discovery succeeds. If tool
discovery still fails, treat it as a client-side MCP reconnect issue before
investigating PICO module registration.

## Editor Iteration: Live Coding Compile

Use this example when a normal UBT build is blocked because the editor already
has Live Coding active.

1. Inspect the editor Live Coding state:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.GetLiveCodingStatus.
```

2. Dry-run the compile request:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.CompileWithLiveCoding with bDryRun=true, bWaitForCompletion=true, and bShowConsole=false.
```

3. After explicit developer approval, compile through the editor:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.CompileWithLiveCoding with bDryRun=false, bWaitForCompletion=true, and bShowConsole=false.
```

4. Verify the result:

Check the returned `compileResult`. `success` and `noChanges` are acceptable
terminal results. If the result is `failure`, `cancelled`, or `notStarted`,
inspect the Live Coding console/log and fall back to closing the editor followed
by a full UBT build with `-NoHotReload`.

5. Restart when required:

New modules, new reflected classes, or stale MCP tool discovery still require an
editor restart and MCP reconnect.

## Editor-Open Android Packaging: MCP Auto-Start Guard

Use this example when a developer wants to package Android while the Unreal
Editor is still open and Trae is connected to the editor MCP server.

The current MCP server can keep running. Do not stop the server just to package.
The guard only disables future auto-start so the cook commandlet does not try to
start a second server on port `8000`.

1. Inspect MCP server auto-start state:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.GetMCPServerAutoStartStatus.
```

If `serverRunning=true` and `activeServerPort=8000`, the current editor MCP
connection is healthy. If `effectiveAutoStart=true`, the packaging commandlet
may try to start a second server.

2. Dry-run the packaging guard:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.SetMCPServerAutoStart with bEnableAutoStart=false and bDryRun=true.
```

Confirm the response says the current server/client connection will not be
stopped.

3. After explicit developer approval, disable auto-start:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.SetMCPServerAutoStart with bEnableAutoStart=false and bDryRun=false.
```

4. Package Android ASTC with the editor still open:

```text
RunUAT.bat BuildCookRun -project=<Project>.uproject -noP4 -platform=Android -cookflavor=ASTC -clientconfig=Development -build -cook -stage -pak -package -archive -archivedirectory=<ProjectDir> -nocompileeditor -utf8output
```

Use `-nocompileeditor` when Live Coding is active in the open editor, otherwise
UAT may try to compile the editor target and fail before packaging.

For ordinary PICO test APKs, keep the output in the project root's standard
Android ASTC directory:

```text
<ProjectDir>/Android_ASTC/
```

Do not create ad hoc directories such as `Android_ASTC_<TestName>` or
`ArchivedBuilds/` unless the developer explicitly asks for a named archive.

5. Verify packaging output:

The expected result is:

```text
BUILD SUCCESSFUL
AutomationTool exiting with ExitCode=0 (Success)
```

The cook log should not contain:

```text
HttpListener unable to bind to 127.0.0.1:8000
```

6. Restore normal editor MCP startup:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.SetMCPServerAutoStart with bEnableAutoStart=true and bDryRun=false.
```

7. Confirm final state:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.GetMCPServerAutoStartStatus.
```

Expected final state: `autoStartSetting=true`, `serverRunning=true`, and the
current MCP client remains connected.

## MCP Android Build, Install, And Runtime Check

Use this example when a developer asks the AI to package a PICO Android APK,
install it to a device, launch it, and inspect runtime evidence.

1. Check baseline project and Android readiness:

```text
Call PICOUnrealMCP.PICOOpenXRDiagnosticToolset.GetProjectHealthCheck.
Call PICOUnrealMCP.PICOOpenXRAndroidToolchainToolset.GetAndroidEnvironmentReport if Android readiness is unclear.
```

2. Preview the APK packaging command:

```text
Call PICOUnrealMCP.PICOUnrealBuildToolset.GetUnrealBuildAutomationPlan with Operation=PackageAndroidApk and PluginPath="".
```

The expected ordinary test output is:

```text
<ProjectDir>/Android_ASTC/<ProjectName>-arm64.apk
```

3. If the editor is open and MCP auto-start may collide with commandlets, apply
the existing packaging guard:

```text
Call PICOUnrealMCP.PICOEditorLifecycleToolset.GetMCPServerAutoStartStatus.
Call PICOUnrealMCP.PICOEditorLifecycleToolset.SetMCPServerAutoStart with bEnableAutoStart=false and bDryRun=true.
Call PICOUnrealMCP.PICOEditorLifecycleToolset.SetMCPServerAutoStart with bEnableAutoStart=false and bDryRun=false after approval.
```

4. After explicit developer approval, run packaging:

```text
Call PICOUnrealMCP.PICOUnrealBuildToolset.RunUnrealBuildAutomation with Operation=PackageAndroidApk, PluginPath="", and bDryRun=false.
```

5. Inspect connected devices and packaged install script:

```text
Call PICOUnrealMCP.PICOAndroidDeviceToolset.GetAndroidDeviceReport.
Call PICOUnrealMCP.PICOAndroidDeviceToolset.GetPackagedApkInstallPlan.
```

If multiple devices are connected, ask the developer which `DeviceSerial` to
use before installing.

6. Preview and then install/launch:

```text
Call PICOUnrealMCP.PICOAndroidDeviceToolset.InstallPackagedApkAndLaunch with DeviceSerial=<serial or empty> and bDryRun=true.
Call PICOUnrealMCP.PICOAndroidDeviceToolset.InstallPackagedApkAndLaunch with DeviceSerial=<serial or empty> and bDryRun=false after approval.
```

7. Get a bounded runtime log snapshot:

```text
Call PICOUnrealMCP.PICOAndroidDeviceToolset.GetRecentLogcat with DeviceSerial=<serial or empty> and LineCount=500.
```

8. For Unreal Insights tracing, preview first:

```text
Call PICOUnrealMCP.PICOAndroidDeviceToolset.StartAndroidInsightsTrace with DeviceSerial=<serial or empty>, TraceChannels="Bookmark,Frame,CPU,GPU,LoadTime,File", and bDryRun=true.
```

Execute with `bDryRun=false` only after approval because the tool writes Android
`UECommandLine.txt`, configures `adb reverse`, force-stops the app, and launches
it again.
