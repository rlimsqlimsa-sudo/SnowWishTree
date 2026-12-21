# Android Packaging

This document stores Android packaging and Android toolchain knowledge used by
`PICOUnrealMCP` diagnostics.

## Android SDK, JDK, And NDK Setup

The health check validates the Android toolchain against the current engine's
setup script:

```text
Engine/Extras/Android/SetupAndroid.bat
```

For UE 5.8, the default components installed by that script are:

```text
platforms;android-34
build-tools;35.0.1
cmake;3.22.1
ndk;27.2.12479018
```

The script also updates the Android environment used by Unreal:

```text
ANDROID_HOME=<Android SDK path>
JAVA_HOME=<Android Studio>/jbr
NDKROOT=<Android SDK path>/ndk/27.2.12479018
NDK_ROOT=<Android SDK path>/ndk/27.2.12479018
```

Unreal's Android SDK Project Settings are stored under:

```text
[/Script/AndroidPlatformEditor.AndroidSDKSettings]
SDKPath=
NDKPath=
JavaPath=
SDKAPILevel=
NDKAPILevel=
```

These settings are `globaluserconfig`, so they can outlive a single project and
can accidentally point a newer engine at an older Android toolchain. Unreal
Build Tool gives explicit settings precedence over environment variables:

```text
SDKPath  -> ANDROID_HOME
NDKPath  -> NDKROOT
JavaPath -> JAVA_HOME
```

`GetProjectHealthCheck` therefore reports both configured overrides and
environment variables, then checks the effective paths that UBT will use. If an
override differs from the corresponding environment variable, the check returns
`warning` so the agent can ask the developer to confirm whether the override is
intentional or stale. If required paths or UE 5.8 components are missing, the
check returns `error`.

The API level settings are checked separately:

```text
SDKAPILevel=latest       # UE 5.8 default, or use android-34+
NDKAPILevel=android-26   # UE 5.8 default minimum NDK API level
```

Project-level Android runtime settings can override those global values:

```text
[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]
SDKAPILevelOverride=
NDKAPILevelOverride=
```

When these override fields are non-empty, diagnostics should treat them as the
effective API level values because they are closer to the project build.

This catches stale-settings cases where an older engine leaves `SDKAPILevel`
pinned to an older `android-NN` value even though the UE 5.8 SDK components are
installed.

The recommended recovery path is:

1. Run this exact engine's `SetupAndroid.bat`.
2. Reopen Project Settings > Platforms > Android SDK.
3. Clear stale SDK/NDK/Java path overrides, or update them to the paths created
   by the UE 5.8 setup script.
4. Keep `NDKROOT` and `NDK_ROOT` aligned with `ndk/27.2.12479018`.

## Managed Android Toolchain Strategy

The long-term goal for PICO OpenXR MCP is to make UE Android packaging reliable
even for developers who have never installed Android Studio before.

The preferred strategy is not to silently rewrite global machine environment
variables. Global variables such as `ANDROID_HOME`, `ANDROID_SDK_ROOT`,
`NDKROOT`, `NDK_ROOT`, and `JAVA_HOME` can be shared by many projects and engine
versions. Changing them automatically can break existing workflows.

Instead, the MCP workflow should prefer a versioned Android SDK root for the
current Unreal Engine generation, then bind Unreal's Android SDK settings to
that known-good toolchain:

```text
D:/UEAndroid/UE_5.8/
  platforms/android-34/
  build-tools/35.0.1/
  cmake/3.22.1/
  ndk/27.2.12479018/
  platform-tools/adb.exe
```

The expected workflow is:

1. Run `GetAndroidEnvironmentReport` to collect the real machine state.
2. Run `GetAndroidToolchainFixPlan` to classify missing Android Studio,
   `sdkmanager`, adb, Java, SDK packages, NDK, CMake, and stale UE settings.
3. Install Android Studio or Android command-line tools if the machine is empty.
4. Run the current engine's `Engine/Extras/Android/SetupAndroid.bat`, or install
   the exact UE 5.8 SDK packages with `sdkmanager`.
5. Call `ApplyUnrealAndroidSdkSettings` with `bDryRun=true` to preview the UE
   SDK/NDK/Java binding.
6. Call `ApplyUnrealAndroidSdkSettings` with `bDryRun=false` only after explicit
   developer approval.
7. Re-run `GetAndroidEnvironmentReport` and `GetProjectHealthCheck`.

This gives a Unity-like "known toolchain for this engine version" experience
without hiding which external tools were installed or which Unreal settings were
changed.

## Phase 1 Android APK Packaging Readiness

The first PICO OpenXR MCP diagnostic phase targets the common onboarding cases:

- An existing Unreal project with PICO OpenXR enabled.
- A newly created Unreal project.
- A newly created Unreal VR template project.

The phase-1 goal is that, after MCP diagnostics and approved low-risk fixes, the
project should theoretically be able to package a baseline Android APK for PICO
OpenXR. If that APK were installed onto a compatible PICO device, the basic
OpenXR runtime path is expected to be usable, but device install, launch, logcat
validation, and runtime feature verification are explicitly later phases.

The phase-1 blocking checks combine APK packaging blockers with MCP workflow
prerequisites that must be present for the guided diagnostic flow:

- Android Target Platform support is installed for the current engine.
- C++ projects have a compatible host compiler toolchain.
- Android SDK, NDK, JDK/JBR, adb, and required UE 5.8 SDK components are present
  and reachable by Unreal.
- Runtime plugins required for the baseline Android APK path are enabled,
  especially `PICOOpenXR` and `OpenXR`.
- Editor-side MCP workflow prerequisites may be enabled for guided diagnostics,
  especially `ModelContextProtocol`, `AllToolsets`, and `ToolsetRegistry`, but
  they are not Android runtime dependencies and should not be treated as APK
  packaging blockers.
- Packaging commandlets should not auto-start the MCP HTTP server. If packaging
  logs show `LogHttpListener: Error: HttpListener unable to bind to
  127.0.0.1:8000`, the commandlet tried to start an MCP server and collided
  with the editor-side MCP server.
- Core Android package settings match the PICO OpenXR baseline:
  `bBuildForArm64=True`, `bBuildForX8664=False`, `bSupportsVulkan=True`,
  `bBuildForES31=False`, `bPackageForMetaQuest=True`, and
  `bPackageForOpenXRImmersive=True`.
- Baseline mobile XR rendering settings are checked, including Mobile
  Multi-View, Mobile Forward, Mobile HDR, MSAA, and MSAA sample count.

Not every warning blocks phase-1 APK packaging. Package name quality,
distribution signing, optional feature plugins, and recommended quality settings
should remain visible, but they should not be confused with hard blockers unless
they prevent a normal development APK from being packaged.

`GetProjectHealthCheck` therefore exposes `summary.phase1Readiness` in addition
to the normal warning/error counts. Agents should use this object when answering
whether a developer is ready to attempt baseline Android APK packaging.

## APK Output Directory Convention

For ordinary PICO test APKs, keep the package output directory consistent with
Unreal Editor's common Android ASTC packaging output:

```text
<ProjectDir>/Android_ASTC/
```

When invoking UAT directly, pass the project directory as the archive root so
the ASTC subdirectory is created under the project root:

```text
-archive -archivedirectory=<ProjectDir>
```

For example, for this project the expected test APK location is:

```text
D:/UESDK/oxr/VRTPICOOpenXR/Android_ASTC/VRTPICOOpenXR-arm64.apk
```

Do not invent per-test directory names such as `Android_ASTC_InputPawnTickDuration`
or `Android_ASTC_MCPAutoStartFlow` for normal MCP-assisted test packaging. Also
avoid using `ArchivedBuilds/` for ordinary iteration APKs. Those names make it
harder for developers to find the latest build and create unnecessary cleanup
work.

Use a custom output directory only when the developer explicitly asks to keep a
named build archive, compare multiple APKs side by side, or preserve a packaged
artifact for a specific investigation. In that case, report the custom directory
clearly in the final answer.

## Unreal MCP Auto-Start During Packaging Commandlets

The Unreal MCP server is useful in the open editor, and enabling
`ModelContextProtocol` plus `AllToolsets` is not by itself an Android packaging
blocker. The conflict appears when MCP server auto-start is enabled and a
packaging commandlet tries to start a second MCP HTTP server while the open
editor is already listening on `127.0.0.1:8000`.

The observed failure is:

```text
LogHttpListener: Error: HttpListener unable to bind to 127.0.0.1:8000
```

For binary/installed engines, the preferred workaround is not to edit engine
files. Temporarily disable MCP server auto-start before packaging, then re-enable
it for normal MCP work after packaging if desired.

This setting controls future auto-start behavior only. Disabling it while the
editor MCP server is already running does not stop the current server and does
not disconnect the current Trae/MCP client connection. This makes it suitable
for an editor-open packaging workflow: the agent can turn off auto-start,
package, then turn it back on.

The relevant Unreal MCP setting is:

```cpp
UCLASS(config=EditorPerProjectUserSettings)
class UModelContextProtocolSettings : public UDeveloperSettings
{
	// ...
	UPROPERTY(Config, EditAnywhere, Category="Server")
	bool bAutoStartServer = false;
};
```

`ShouldAutoStartServer()` also returns true if the command line includes:

```text
-ModelContextProtocolStartServer
```

or the deprecated:

```text
-StartModelContextProtocolServer
```

The recommended packaging workflow is:

1. Keep `PICOUnrealMCP` itself out of commandlets by declaring its module as
   `EditorNoCommandlet`.
2. Keep Unreal MCP, All Toolsets, and ToolsetRegistry dependencies scoped to the
   editor target. They are editor-side AI/tooling dependencies, not Android
   runtime dependencies.
3. Before packaging with the editor open, call
   `PICOUnrealMCP.PICOEditorLifecycleToolset.GetMCPServerAutoStartStatus` to
   inspect `bAutoStartServer`, command-line overrides, and current server state.
4. If auto-start is enabled, call
   `PICOUnrealMCP.PICOEditorLifecycleToolset.SetMCPServerAutoStart` with
   `bEnableAutoStart=false` and `bDryRun=true`, then call it again with
   `bDryRun=false` after developer approval.
5. The current MCP server/client connection should remain active after this
   setting change. If the current server is already running, do not call
   `StopServer` just to package.
6. Verify the packaging command line does not include
   `-ModelContextProtocolStartServer` or `-StartModelContextProtocolServer`.
7. Package Android ASTC.
8. After packaging, call `SetMCPServerAutoStart` with `bEnableAutoStart=true`
   if the editor MCP workflow needs the server to start automatically on future
   editor launches.

For a source-built engine, a cleaner long-term engine-side fix would be for the
MCP editor module to avoid server auto-start while `IsRunningCommandlet()` is
true, or for the editor server module to be excluded from cook/package
commandlets when its editor UI/server behavior is not needed by cook.

For an installed/binary engine, modifying files under the engine directory is an
exception path and should normally be avoided because those files are owned by
the engine installation and may be overwritten by engine repair, update, or team
machine setup. Treat any engine-side edit as a last resort only when all of the
following are true:

- The failure is proven to come from the engine MCP plugin being loaded by a
  packaging commandlet and auto-starting the MCP HTTP server.
- Temporarily disabling MCP server auto-start is not sufficient or not available
  in the target environment.
- The change is minimal, reversible, and documented in the project MCP knowledge
  base.
- Packaging is re-run with the editor open to verify the original conflict is
  gone.

The previous emergency workaround verified during investigation was:

```json
{
	"Name": "ModelContextProtocolEditor",
	"Type": "EditorNoCommandlet",
	"LoadingPhase": "Default"
}
```

in:

```text
Engine/Plugins/Experimental/ModelContextProtocol/ModelContextProtocol.uplugin
```

This prevents cook/package commandlets from loading `ModelContextProtocolEditor`
and starting the editor-side HTTP server, while preserving normal editor MCP
usage. It should remain a fallback for controlled local investigation, not the
default binary-engine workflow.

The expected validation evidence after disabling auto-start or applying any
fallback is:

```text
Packaging (Android (ASTC)): BUILD SUCCESSFUL
AutomationTool exiting with ExitCode=0 (Success)
```

and no current packaging log entry containing:

```text
HttpListener unable to bind to 127.0.0.1:8000
```

The validated positive path is:

1. `bAutoStartServer=true` and the open editor MCP server is already running on
   port `8000`.
2. Call `SetMCPServerAutoStart` with `bEnableAutoStart=false`.
3. Run Android ASTC packaging while leaving the editor open and the current MCP
   client connected.
4. Packaging succeeds, and the cook log does not contain MCP server startup or
   `HttpListener unable to bind`.
5. Call `SetMCPServerAutoStart` with `bEnableAutoStart=true` to restore normal
   editor startup behavior.

The validated negative path is:

1. Leave `bAutoStartServer=true`.
2. Keep the editor open with the current MCP server already listening on port
   `8000`.
3. Run Android ASTC packaging.
4. The cook commandlet logs:

```text
LogHttpListener: Error: HttpListener unable to bind to 127.0.0.1:8000
LogInit: Display: Failure - 1 error(s)
AutomationTool exiting with ExitCode=25 (Error_UnknownCookFailure)
```

This confirms that the packaging blocker is MCP server auto-start in the
commandlet process, not the presence of the Unreal MCP or All Toolsets plugins.

## Meta Quest Packaging Setting In The PICO Workflow

The current PICO OpenXR Android workflow expects:

```text
[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]
bPackageForMetaQuest=True
```

Although the setting name is Meta Quest-specific, the Unreal Android/XR
packaging path behind it also gates optimizations that this PICO workflow
depends on. `GetProjectHealthCheck` should therefore treat this setting as a
required optimization path for the current workflow, not as a conflict.

If a future project intentionally disables `bPackageForMetaQuest`, it should
first verify an alternative path for those Android/XR optimizations. Until that
alternative is explicit, the diagnostic should warn when the setting is missing
or disabled.
