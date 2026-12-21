# Fix Plan Classification

This document stores the engineering rationale behind
`GetProjectHealthFixPlan`.

## Purpose

`GetProjectHealthCheck` reports the current project state. It should stay the
single source of truth for diagnostic checks.

`GetProjectHealthFixPlan` is a read-only planning layer over that report. It
does not write project settings, move plugins, install tools, or modify assets.
Its job is to classify warning and error checks into actions an agent can
present to the developer before any future write tool is used.

The plan uses these categories:

```text
config      # low-risk project config value that can later be changed by an explicit write tool
manual      # project/product decision that needs developer input
external    # machine, engine installation, SDK, or credential setup outside project config
unsupported # not classified for structured automation yet
```

## First Auto-Fix Candidates

The first config candidates are Android packaging and mobile rendering baseline
values that have clear expected values for the current PICO workflow:

```text
android.package_for_meta_quest.enabled
android.package_for_openxr_immersive.enabled
android.arm64.enabled
android.x8664.disabled
android.vulkan.enabled
android.opengl_es31.disabled
render.mobile_multiview.enabled
render.mobile_hdr.disabled
render.mobile_antialiasing.msaa
render.msaa_sample_count.4x
```

These are still not written by `GetProjectHealthFixPlan`. A future write tool
should apply them only after explicit user approval, then rerun
`GetProjectHealthCheck`.

## First Explicit Write Tool

`PICOOpenXRProjectConfigToolset.ApplyAndroidPackagingBaseline` is the first
explicit write operation. It is intentionally separate from the diagnostic
toolset.

The tool supports:

```text
bDryRun=true   # preview only; no config writes
bDryRun=false  # write the approved Android packaging baseline to GEngineIni
```

The first version covers only Android packaging values:

```text
bPackageForMetaQuest=True
bPackageForOpenXRImmersive=True
bBuildForArm64=True
bBuildForX8664=False
bSupportsVulkan=True
bBuildForES31=False
```

Rendering values are intentionally left out of this first write tool so Android
packaging and renderer changes can be reviewed separately.

Agents should call `bDryRun=true` before applying changes unless the user has
already given explicit approval to write the Android packaging baseline.

## Manual Decisions

Some checks should not be guessed by automation:

```text
android.package_name.configured
android.distribution_signing.configured
plugin.pico_openxr.location
```

Package name is product identity. Signing credentials are project-owned secrets.
Plugin relocation changes the project layout and should be an explicit source
customization decision.

## External Setup

Some checks depend on machine or engine state and should not be treated as
project config fixes:

```text
host.cpp_toolchain.available
engine.android_target_platform.installed
android.sdk_paths.configured
android.sdk_components.installed
```

These require installing or repairing Visual Studio, Unreal Engine target
platform components, Android SDK/JDK/NDK components, or global user settings.
Diagnostics can guide the developer, but should not silently change this state.
