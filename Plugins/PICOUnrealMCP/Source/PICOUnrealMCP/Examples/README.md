# PICO Unreal MCP C++ Examples

This directory stores C++-oriented examples for `PICOUnrealMCP` workflows.

Use it for reference snippets, sample class layouts, API call sequences, and
small implementation notes that are easier to understand as C++ than as
Blueprint assets or content examples.

Keep this directory separate from the module's compiled implementation:

- `Private/` contains compiled toolsets, skills, and module code.
- `Examples/` contains reference material for developers and agents.
- Do not add ordinary `.cpp` compilation units here unless the example is
  intentionally meant to build as part of the editor module.

Blueprint/content examples remain under:

```text
Content/Examples/
```

Known compiled reference examples outside this MCP module:

- PICO Camera API preview actor:
  `Plugins/PICOOpenXR/Source/PICOOpenXRHMD/Public/PICO_CameraPreviewActor.h`
  and
  `Plugins/PICOOpenXR/Source/PICOOpenXRHMD/Private/PICO_CameraPreviewActor.cpp`.
  Place `APICOCameraPreviewActor` in a level to preview camera images on a
  runtime-created RT using
  `/PICOOpenXR/Materials/M_PICOCameraPreview.M_PICOCameraPreview`.

When adding a new C++ example, prefer a short README or code fence first. Do
not add compilable source files here unless the dependency and packaging impact
has been reviewed explicitly.
