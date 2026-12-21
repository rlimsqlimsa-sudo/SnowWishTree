# PICO OpenXR Render Model

PICO controller render models use the OpenXR render model extension path rather
than project-authored controller meshes.

The PICO HMD module requests these optional extensions:

```text
XR_EXT_render_model
XR_EXT_interaction_render_model
```

There is no PICO runtime setting that enables this feature. The runtime must
support and enable both extensions for render model loading to work.

## Runtime Data Flow

`FHMDPICO::GetRenderModelGLBBytes` performs the OpenXR-side asset query:

```text
xrEnumerateInteractionRenderModelIdsEXT
xrCreateRenderModelEXT
xrEnumerateRenderModelSubactionPathsEXT
xrGetRenderModelPropertiesEXT
xrCreateRenderModelAssetEXT
xrGetRenderModelAssetDataEXT
```

The implementation filters render models by top-level user path:

```text
/user/hand/left
/user/hand/right
```

Only `EControllerHand::Left` and `EControllerHand::Right` are valid. The
function fails if the session is null, the session state is not synchronized,
visible, or focused, either extension is not enabled, required function pointers
are missing, no render model ids are available, or no render model matches the
requested hand path.

The GLB asset is created from the runtime's `cacheId`. The current PMC layer
caches GLB bytes by hand. This is fast for normal left/right controller use,
but it is not keyed by `cacheId`, so multiple controller variants or runtime
skin changes are not fully represented by the cache yet.

## Procedural Mesh Component

`UOpenXRRenderModelPMCPICO` is the Blueprint-spawnable component for showing a
runtime-provided controller model:

```text
Class: UOpenXRRenderModelPMCPICO
Base: UProceduralMeshComponent
Category: PICO|HMD|RenderModel
```

Editable properties:

```text
Hand: Left or Right
OverrideMaterial: optional material override
bAutoReload: retry loading until the runtime data becomes available
```

Blueprint entry point:

```text
TryLoadRenderModel()
```

The component loads GLB bytes through `GetRenderModelGLBBytes`, parses the GLB
JSON/BIN chunks in C++, builds procedural mesh sections, decodes embedded image
bytes into transient `UTexture2D` objects, and applies a dynamic material
instance per mesh section. If `OverrideMaterial` is unset, it tries to use:

```text
/PICOOpenXR/Materials/M_OpenXRRenderModel_PICO.M_OpenXRRenderModel_PICO
```

The parser supports the practical glTF subset used by the runtime render model:

```text
POSITION
NORMAL
TEXCOORD_0
TEXCOORD_1
indices
pbrMetallicRoughness
baseColorTexture
normalTexture
metallicRoughnessTexture
occlusionTexture
emissiveTexture
KHR_texture_transform
```

Positions are converted from glTF coordinates to Unreal coordinates and meters
are converted to centimeters:

```text
UnrealPosition = (-GltfZ, GltfX, GltfY) * 100
```

Normals use the same axis conversion without the centimeter scale.

## Tracking Transform

Mesh loading and tracking transform are separate.

After a mesh has loaded, `TickComponent` calls
`FHMDPICO::GetRenderModelWorldTransform` each frame. That function creates a
render model space for the matching left/right render model by calling:

```text
xrCreateRenderModelSpaceEXT
```

It then locates the render model space against the current base space and
display time, and the component applies the returned world transform with
`SetWorldTransform`.

This means the component should usually be allowed to tick. If the mesh is
visible but not following the controller, inspect the transform path rather than
the GLB parser path.

## Usage Pattern

For a simple controller model:

```text
Add UOpenXRRenderModelPMCPICO to the controller actor or Pawn
Set Hand to Left or Right
Optionally set OverrideMaterial
Leave bAutoReload enabled
Let BeginPlay/Tick retry until the OpenXR session and runtime model are ready
```

Call `TryLoadRenderModel` manually only when the application wants explicit
control over retry timing. The default retry interval is every 20 frames while
the mesh is not loaded.

## Troubleshooting

- Verify the runtime enabled both `XR_EXT_render_model` and
  `XR_EXT_interaction_render_model`.
- Verify the OpenXR session is at least synchronized, visible, or focused before
  expecting render model data.
- Verify the component `Hand` is `Left` or `Right`; other values are rejected.
- If no model appears, check for `No render model ids available`, `No matching
  render model id found`, or GLB parse errors in `LogPICOOpenXRHMD`.
- If the mesh appears with missing textures, inspect embedded GLB image data and
  the default/override material texture parameter names.
- If repeated actor creation shows stale controller variants, remember the
  current GLB cache is keyed by hand, not by runtime `cacheId`.
