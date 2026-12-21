# Engine And Toolchain

This document stores the engineering rationale behind the engine, plugin
location, and host compiler checks used by `GetProjectHealthCheck`.

## PICOOpenXR Plugin Location And Rebuild Behavior

PICOOpenXR can be installed in different locations depending on how the developer
got the plugin:

- Fab / Unreal Marketplace install:
  - Typically located in the engine plugin tree, for example
    `Engine/Plugins/Marketplace/PICOOpenXR`.
  - Usually distributed as a precompiled plugin.
  - Source edits in the engine plugin location may not be rebuilt automatically
    by a project build.
  - If customization is required, copy the plugin from the engine plugin
    directory into `<Project>/Plugins/PICOOpenXR` before editing it.
- PICO website / manual project install:
  - Typically copied into `<Project>/Plugins/PICOOpenXR`.
  - Better suited for source customization.
  - The plugin can be rebuilt as part of the project.

For a project-local plugin in a C++ project, source edits can usually be picked
up by rebuilding from the code IDE, by running UBT, or by triggering Live Coding
while the editor is open.

For a project-local plugin in a Blueprint-only project, delete:

```text
<Project>/Plugins/PICOOpenXR/Binaries
<Project>/Plugins/PICOOpenXR/Intermediate
```

If the editor is open, accept the editor compile prompt or trigger Live Coding.
This is the preferred MCP-friendly path because Unreal MCP requires the editor to
be running. If the editor is closed, reopen the project to trigger the plugin
rebuild.

## Compiling Code While The Editor Is Open

When the Unreal Editor is already running, use the Live Coding build path for
small C++ iteration on project-local editor modules such as `PICOUnrealMCP`:

```powershell
& 'd:\UE\UE_5.8\Engine\Build\BatchFiles\Build.bat' VRTPICOOpenXREditor Win64 Development -Project='d:\UESDK\oxr\VRTPICOOpenXR\VRTPICOOpenXR.uproject' -WaitMutex -LiveCoding
```

This is useful for MCP development because the editor must stay open for Unreal
MCP server workflows. It validates that the touched C++ files compile in the
current editor session without requiring a full editor shutdown.

Do not treat this as a replacement for every build:

- New modules, new reflected classes, or changed `UFUNCTION` / `UCLASS` metadata
  may still require an editor restart before Unreal MCP and reflection discovery
  see the new surface reliably.
- A normal full build may fail while Live Coding is active. In that case, close
  the editor or disable Live Coding before running the full `Build.bat` path.
- For final verification of broader C++ changes, especially changes that may be
  affected by unity build behavior, also run a non-Live Coding build when the
  editor is closed.

## Unreal Engine Distribution

The health check reports whether the current editor comes from an installed
binary engine build or a source-built engine tree:

- Installed/binary engine:
  - Usually an Epic Launcher install or a generated installed build.
  - Detected by `FApp::IsEngineInstalled()` and the
    `Engine/Build/InstalledBuild.txt` marker.
  - Best for normal project development and project-local plugin changes.
  - Not ideal for engine source edits or engine plugin rebuild/debug workflows.
- Source-built engine:
  - Typically checked out and built from Unreal Engine source.
  - Better for engine debugging, engine source changes, and deep OpenXR runtime
    integration work.
  - Engine code changes and project plugin changes should still be kept as
    separate review/commit scopes.

For installed/binary engines, Android support is not guaranteed to be present.
Epic Launcher exposes it under the engine installation options:

```text
Target Platforms > Android
```

`GetProjectHealthCheck` checks `engine.android_target_platform.installed` by
looking for the Android target platform binary directory and related modules:

```text
Engine/Binaries/<HostPlatform>/Android
AndroidTargetPlatform
AndroidTargetPlatformControls
AndroidTargetPlatformSettings
```

If this is missing in an installed/binary engine, it is an `error` because PICO
Android packaging and deployment cannot proceed. The developer should enable the
Android target platform component in Epic Launcher and apply the engine
installation update.

## Project Type And C++ Toolchain

The health check reports whether the project appears to be Blueprint-only or C++:

- C++ project:
  - Detected from `Source/**/*.Target.cs`, `Source/**/*.Build.cs`,
    `Source/**/*.cpp`, `Source/**/*.h`, or `.uproject` `Modules`.
  - Requires a working host C++ toolchain for project code and source plugin
    rebuilds.
- Blueprint-only project:
  - Does not require a C++ toolchain for normal Blueprint iteration.
  - Still needs a C++ toolchain if the developer adds C++ code or rebuilds a
    project-local source plugin.

For Windows C++ projects, the toolchain check follows the same rule reflected in
Epic's VS Code setup documentation and UE source:

- VS Code is only an editor. It does not replace the compiler toolchain.
- Install Visual Studio 2022 or Build Tools for Visual Studio 2022.
- Required components include MSVC C++ tools and a Windows SDK.
- UE 5.8 requires at least Visual Studio 2022 v17.8 / MSVC 14.38, as enforced by
  `WindowsPlatformCompilerSetup.h`.

The MCP check uses `vswhere.exe` to find a Visual Studio / Build Tools
installation that contains:

```text
Microsoft.VisualStudio.Component.VC.Tools.x86.x64
```

Machines can have multiple Visual Studio generations installed at the same time,
for example Visual Studio 2026 and Visual Studio 2022. In that case, `vswhere`
can return more than one installation path. Diagnostics must parse each returned
path separately and pass if any installation has MSVC 14.38 or newer.

Then the check inspects `VC/Tools/MSVC` under the selected installation to report
the detected MSVC version. Windows SDK is checked separately under:

```text
%ProgramFiles(x86)%/Windows Kits/10/Include
```

This avoids false negatives on machines that have a newer Windows SDK installed.
