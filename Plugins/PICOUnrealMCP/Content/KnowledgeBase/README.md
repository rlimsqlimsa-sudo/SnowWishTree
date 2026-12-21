# PICO OpenXR MCP Knowledge Base

This directory stores long-lived knowledge for the `PICOUnrealMCP` module.

## Topics

- `engine_and_toolchain.md`: engine distribution, plugin location, rebuild
  behavior, Android Target Platform, project type, and host compiler toolchain.
- `android_packaging.md`: Android SDK/JDK/NDK setup, UE 5.8 Android component
  versions, API levels, and stale override behavior.
- `android_device_logging.md`: PICO device logcat verbosity setup, runtime UE
  console-command broadcasts, and Unreal/OpenXR log capture ordering.
- `android_runtime_permissions.md`: runtime permission checks, AndroidPermission
  plugin request flow, delegate-result gating, and ET permission example.
- `unreal_mcp_server_runtime.md`: Unreal MCP server runtime prerequisites,
  auto-start behavior, and first-time restart requirement.
- `rendering_mobile_xr.md`: mobile XR rendering knowledge.
- `pico_runtime_settings.md`: PICO runtime settings knowledge.
- `controller_input.md`: PICO controller Enhanced Input defaults, key source,
  and fresh-project smoke-test setup.
- `vr_test_pawn_conventions.md`: default component layout, tracking origin,
  possession, and scene placement rules for generated VR test Pawns.
- `editor_live_coding.md`: Unreal editor Live Coding use, limits, and MCP
  compile workflow.
- `ue_helper_capability_migration.md`: how to migrate PICO UE Helper manual
  context-menu commands into MCP toolsets, skills, examples, and knowledge.
- `pico_openxr_source_alignment.md`: version-mismatch, source-inspection, and
  conflict-reporting rules for PICO OpenXR plugin knowledge.
- `feature_hand_tracking.md`: hand tracking feature knowledge.
- `feature_eye_tracking.md`: eye tracking feature knowledge.
- `feature_movement_tracking.md`: face tracking, body tracking, motion tracker,
  and expand device feature knowledge.
- `feature_camera.md`: camera image API flow, capability constraints, Android
  camera permission, and render target update notes.
- `feature_passthrough.md`: passthrough feature knowledge.
- `feature_input.md`: controller battery queries, parametric haptics, and PHF
  haptic asset playback.
- `feature_render_model.md`: OpenXR runtime-provided controller render model
  loading, procedural mesh conversion, and tracking transform notes.
- `feature_mr.md`: MR feature knowledge.
