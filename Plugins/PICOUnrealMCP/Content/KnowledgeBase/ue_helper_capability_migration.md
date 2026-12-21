# UE Helper Capability Migration

`PICO UE Helper` is a VS Code and Trae extension that exposed common Unreal
project operations as manual context-menu commands. Its implementation was used
as private migration reference material while designing `PICOUnrealMCP`
workflow coverage. Do not expose or depend on a developer having that extension
or its source checkout installed.

For `PICOUnrealMCP`, these command patterns should be expressed as structured
MCP tools, skills, examples, and knowledge. Do not copy a client extension
directly into PICO-specific toolsets without checking whether Unreal MCP, All
Toolsets, or existing PICO toolsets already cover the underlying capability.

The current extension commands are:

- `UE: Open Project`
- `UE: Generate Or Refresh Project`
- `UE: Setup Android SDK`
- `UE: Build Editor`
- `UE: Trigger Live Coding`
- `UE: Build Android`
- `UE: Package Android APK`
- `UE: Install APK And Start Logcat`
- `UE: Install APK And Start Insights Trace`
- `UE: Package Plugin`
- `UE: Start Log Monitor`
- `UE: Stop Log Monitor`
- `UE: Register/Reconnect Unreal MCP Client`
- `UE: Query Current Operation`
- `UE: Cancel Current Operation`

## Current MCP Coverage

Some UE Helper behavior has already been internalized:

- Project health and Android packaging readiness:
  `PICOOpenXRDiagnosticToolset.GetProjectHealthCheck`,
  `GetProjectHealthFixPlan`, and `GetAndroidConfigSnapshot`.
- Android SDK/NDK/JDK evidence and explicit Unreal path binding:
  `PICOOpenXRAndroidToolchainToolset.GetAndroidEnvironmentReport`,
  `GetAndroidToolchainFixPlan`, and `ApplyUnrealAndroidSdkSettings`.
- Low-risk Android packaging project config:
  `PICOOpenXRProjectConfigToolset.ApplyAndroidPackagingBaseline`.
- Editor Live Coding iteration:
  `PICOEditorLifecycleToolset.GetLiveCodingStatus` and
  `CompileWithLiveCoding`.
- Editor-open APK packaging guard:
  `PICOEditorLifecycleToolset.GetMCPServerAutoStartStatus` and
  `SetMCPServerAutoStart`.
- MCP restart/reconnect knowledge:
  `unreal_mcp_server_runtime.md` and the diagnostic skill.
- PICO Android APK packaging command planning/execution:
  `PICOUnrealBuildToolset.GetUnrealBuildAutomationPlan` and
  `RunUnrealBuildAutomation`.
- Android device install, launch, logcat snapshot, and Insights trace setup:
  `PICOAndroidDeviceToolset.GetAndroidDeviceReport`,
  `GetPackagedApkInstallPlan`, `InstallPackagedApkAndLaunch`,
  `GetRecentLogcat`, and `StartAndroidInsightsTrace`.

## Migration Classification

Treat UE Helper buttons as three categories.

### Already Covered Or Mostly Covered

These should normally be handled by existing MCP tools and knowledge:

- `UE: Trigger Live Coding`
  - Covered by `PICOEditorLifecycleToolset`.
  - Prefer the MCP tool because it reports structured state and can wait for
    completion.
- `UE: Setup Android SDK`
  - Partially covered by Android toolchain diagnostics and
    `ApplyUnrealAndroidSdkSettings`.
  - The extension also runs the engine `SetupAndroid` script and writes
    `.pico-ue-helper.config.json`; that write path is not yet an MCP contract.
- `UE: Package Android APK`
  - The command shape is documented in `android_packaging.md` and
    `Content/Examples/README.md`.
  - Current MCP workflow still executes UAT outside an MCP tool. Keep
    `-archive -archivedirectory=<ProjectDir>` for ordinary test builds so the
    result lands under `<ProjectDir>/Android_ASTC/`.
- `UE: Register/Reconnect Unreal MCP Client`
  - The client-side Trae config write cannot be performed from an editor-side
    MCP tool once the client is disconnected.
  - Keep this as extension/client responsibility. MCP knowledge should tell the
    developer to reconnect the Trae MCP client when needed.

### Implemented As First-Phase MCP Toolsets

These are now structured MCP tools because they are common, repeatable, and
benefit from PICO-specific interpretation or validation.

- PICO Android APK packaging:
  - `PackageAndroidApk`
  - Implemented in `PICOUnrealBuildToolset`.
  - The first phase provides dry-run command reporting, resolved paths, process
    exit code, output tail, and artifact existence checks.
  - This is intentionally scoped to PICO test APK iteration and the known MCP
    auto-start packaging guard. General editor builds, Android target builds,
    and plugin packaging should continue to use existing Unreal, IDE, or engine
    MCP capabilities unless a PICO-specific gap is proven.
- Device operations:
  - `ListAndroidDevices`
  - `InstallPackagedApk`
  - `LaunchAndroidApp`
  - `GetRecentLogcat`
  - Implemented in `PICOAndroidDeviceToolset`.
  - The first phase resolves Unreal-generated install scripts from
    `Android_ASTC/` and `Saved/StagedBuilds/Archive/Android_ASTC/`, parses the
    package name from the install script, and uses `adb shell monkey` to launch.
- Unreal Insights trace setup:
  - `StartAndroidInsightsTrace`
  - Implemented in `PICOAndroidDeviceToolset`.
  - The first phase supports configurable trace channels, device serial
    selection, `adb reverse`, Android `UECommandLine.txt`, and app launch.

### Future Toolset Improvements

The first-phase MCP tools are synchronous and return bounded output. Later work
can add a proper MCP task/session abstraction for:

- cancellable long-running build/package tasks;
- continuous logcat streaming;
- stopping or cleaning up Insights trace sessions;
- persistent operation status query and cancellation;
- richer Android environment injection for external UAT/UBT processes.

### Better Left To Client Or Engine Tools

These do not need PICO-specific editor-side toolsets unless a concrete workflow
gap appears:

- `UE: Open Project`
  - This is a launcher/client concern. An editor-side MCP tool cannot open the
    editor before the editor MCP server exists.
- `UE: Generate Or Refresh Project`
  - Prefer UnrealVersionSelector, UBT, or generic engine MCP/tooling if
    available. Add PICO-specific guidance only if project generation repeatedly
    blocks PICO workflows.
- `UE: Build Editor`, `UE: Build Android`, and `UE: Package Plugin`
  - These are general Unreal build operations. Do not duplicate them in PICO MCP
    just because they exist as IDE buttons.
  - Prefer existing Live Coding, UBT/UAT, IDE, or engine MCP capabilities first.
  - Add a PICO wrapper only if the workflow needs PICO-specific validation,
    output interpretation, config guarding, or artifact discovery.
- `UE: Start Log Monitor` and `UE: Stop Log Monitor`
  - Useful as a client-side streaming feature. An MCP tool can report log file
    paths or recent tail, but long-running streaming needs an MCP task/session
    abstraction. The first MCP phase exposes bounded `GetRecentLogcat` snapshots
    instead.
- `UE: Query Current Operation` and `UE: Cancel Current Operation`
  - These are not domain features; they are infrastructure requirements for any
    future long-running MCP operation.

## Toolset Design Notes

Do not create one large "UE Helper" toolset. Split by operational domain:

- `PICOUnrealBuildToolset`
  - package PICO Android test APKs;
  - returns dry-run command lines, resolved paths, process result,
    and artifact paths.
- `PICOAndroidDeviceToolset`
  - list devices, install packaged APK, launch app, force-stop app, capture
    logcat;
  - uses the same Android environment resolution rules as the Android toolchain
    toolset.
- Insights trace setup currently lives in `PICOAndroidDeviceToolset` because
  the workflow is tightly coupled to adb, device selection, generated install
  scripts, and app launch.

Default new write/execute tools to dry-run first. A command that starts a build,
installs an APK, force-stops an app, writes `UECommandLine.txt`, or modifies
MCP auto-start state must require explicit developer approval unless the user
has already asked for that exact operation.

## APK Packaging Parity

When using `PICOUnrealBuildToolset` for `PackageAndroidApk`, preserve these
command details:

- Run UAT `Turnkey -command=VerifySdk` before `BuildCookRun`.
- Use Android ASTC Development packaging unless the user requests another
  configuration.
- Use the resolved `UnrealEditor-Cmd` path.
- Prefer Android environment/toolchain checks before execution. Future versions
  can add explicit process environment injection for `ANDROID_SDK_ROOT`,
  `ANDROID_HOME`, `ANDROID_NDK_ROOT`, `NDKROOT`, and `JAVA_HOME`.
- Use `-archive -archivedirectory=<ProjectDir>` so normal test builds output to
  `<ProjectDir>/Android_ASTC/`.
- When packaging while the editor is open, temporarily disable MCP server
  auto-start before running the commandlet and restore it afterward if needed.

## Install, Logcat, And Insights Parity

When using `PICOAndroidDeviceToolset` for install and runtime diagnostics,
preserve these workflow choices:

- Prefer Unreal-generated install scripts over manually calling `adb install`,
  because the generated scripts know the packaged APK/OBB layout.
- Search install scripts under:
  - `<ProjectDir>/Android_ASTC/`
  - `<ProjectDir>/Saved/StagedBuilds/Archive/Android_ASTC/`
- If multiple devices are connected, require a device serial instead of picking
  silently.
- Before runtime log inspection, install the package, clear the log buffer,
  launch the app, then collect a bounded recent logcat snapshot.
- For Insights trace, start `UnrealTraceServer`, launch `UnrealInsights`,
  configure `adb reverse tcp:1981 tcp:1981`, write Android `UECommandLine.txt`,
  force-stop the package, and launch it again.

The extension currently uses these default trace arguments:

```text
../../../<Project>/<Project>.uproject -tracehost=127.0.0.1 -trace=Bookmark,Frame,CPU,GPU,LoadTime,File -statnamedevents
```

Trace channels are configurable through `StartAndroidInsightsTrace`.

## Recommended Implementation Order

1. Use the current build and device toolsets for dry-run planning before
   execution.
2. Add Android process environment injection to build/package execution if
   host-level environment drift still causes UAT differences.
3. Add a reusable MCP task/session abstraction for long-running operations.
4. Move continuous log streaming and cancellable trace cleanup onto that task
   abstraction.
5. Add richer examples after the tools are validated on more developer machines.
