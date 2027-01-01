# Agent Notes for Graphics-Engine

This is a personal C++20 / Win32 / Direct3D 11 graphics engine built to learn
computer graphics by implementing systems from scratch.

## How to work with the user (AI-assisted learning rule)

The goal of this repository is **learning computer graphics**, not delegating
the interesting parts to AI. Unless the user explicitly asks you to implement a
feature end-to-end, respect this boundary:

- **Good for AI (low learning value / plumbing):** build scripts, `.vcxproj`
  maintenance, D3D11 boilerplate (descriptors, view creation, bind wrappers),
  build/linker/shader-syntax fixes, ImGui debug-view plumbing, stat readouts,
  procedural stress-scene generators, asset parsing scaffolding, and test
  harnesses.
- **Keep for the user (high learning value / core decisions):** where a pass
  sits in the frame, what it reads/writes, architectural trade-offs, core
  rendering algorithms and math invariants (e.g. HZB reduction, mip selection,
  reversed-Z flips, culling/shading logic), and failure-case analysis.
- **Rule of thumb:** the user writes lines that encode a design decision or an
  invariant; the AI writes lines that move data or wire APIs. When running a
  learning lab, critique designs with questions rather than replacing them,
  stop on wrong predictions to investigate the mental-model gap, and prefer
  `REVIEW:` question comments over silent rewrites of user-written logic.
- **Default incremental working loop:** unless the user asks otherwise, apply
  changes in small, isolated, **unstaged** increments where each step builds
  and can be tested on its own. Then stop so the user can review the diff,
  request tweaks, and stage/commit it before moving to the next step. Always
  pause and ask when a non-arbitrary design decision comes up.
- **`REVIEW` comment review loop:** during review, the user may leave unstaged
  `REVIEW` comments directly in the code near the changes. When asked to start
  a review loop, find all `REVIEW` comments (including in untracked files),
  number them `R1`, `R2`, `R3`, ..., and for each one answer the question or
  assess whether the suggestion is worth applying — without editing the code
  yet. Wait for the user to choose which `R#` items to accept; when applying
  accepted items, remove the `REVIEW` comments and leave the changes unstaged.

## Build and test

Visual Studio solution (`Engine.sln`, Visual Studio 18 / toolset
`v145`, C++20, `x64` primary).

Use the CLI build wrapper from the repository root (`scripts\build.cmd` wraps
`scripts\build.ps1` with `-ExecutionPolicy Bypass`):

```powershell
# Default: Debug|x64 build of the whole solution
.\scripts\build.cmd

# Build and run GoogleTest suite (CommonTests)
.\scripts\build.cmd -RunTests

# Build and verify all HLSL shaders headlessly (--check-shaders; add -NoShaderCache to bypass bin_shaders/)
.\scripts\build.cmd -CheckShaders
.\scripts\build.cmd -CheckShaders -NoShaderCache

# Release build + tests
.\scripts\build.cmd -Config Release -RunTests

# Build a single project (All | Engine | Math | Tests)
.\scripts\build.cmd -Project Engine
.\scripts\build.cmd -Project Tests -RunTests
.\scripts\build.cmd -NoBuild -RunTests -TestFilter "Matrix*"

# Launch Engine.exe via the shared runner (sets working directory to Engine\ and resolves repo-relative capture paths)
.\scripts\run.cmd
.\scripts\run.cmd -Build -Config Debug
.\scripts\run.cmd -Frames 5 -Capture captures\frame.png

# Open the native WPF launcher frontend (uses scripts\build.ps1 and scripts\run.ps1)
.\launcher.cmd
```

Notes for agents:
- `scripts/build.ps1` auto-locates `MSBuild.exe` and passes `/m:1 /nr:false`
  (preventing `C1041` PDB write collisions across parallel `cl.exe` batches and
  lingering MSBuild nodes). Note that on Windows, MSVC `link.exe` can hang
  inside a restricted sandbox when finalizing `.exe`/`.pdb` output, so run
  `scripts\build.cmd` outside the sandbox if linking stalls.
- Build outputs go under `bin/<Project>/<Platform>/<Config>/` (gitignored).
- **Working directory at runtime:** the engine loads assets from relative
  `data/` and shaders from relative `shaders/` (writing compiled blobs to
  `bin_shaders/`). Run `Engine.exe` with working directory set to `Engine\`.
- **CLI flags (`Engine.exe`, parsed in `src/core/CommandLine.*`):**
  - `--check-shaders` (`--no-cache`): compile all registered HLSL shaders
    without creating a window/device and exit `0`/`1`.
  - `--frames <N>`: run `N` rendered frames and exit cleanly.
  - `--capture <path.png>`: read back `colorMain` (pre-ImGui RGBA target) on
    frame `N` (or frame `1` if `--frames` is omitted) and save a PNG via
    `lodepng` (write repo-local captures under `captures/`, which is gitignored).
- **Adding/removing source files:** this repo uses MSBuild `.vcxproj` files
  (`Engine\Engine.vcxproj`, `Math\Math.vcxproj`,
  `CommonTests\CommonTests.vcxproj`) with explicit `<ClCompile>` and
  `<ClInclude>` lists. When adding or removing files, update the `.vcxproj`
  (and matching `.vcxproj.filters` when appropriate), and never commit
  machine-specific absolute paths (use `$(ProjectDir)` / `$(SolutionDir)`).
- **Line endings (CRLF):** all text files in the working tree must use CRLF
  line endings (matching `.editorconfig` and `.gitattributes`; only `*.sh`
  files use LF). File-writing tools often emit LF when creating new files,
  which triggers `LF will be replaced by CRLF` warnings on `git add`. After
  creating or rewriting text files (especially `.ps1`, `.cmd`, `.xaml`,
  `.cpp`, `.h`, `.hlsl`), convert LF to CRLF while preserving UTF-8 without
  BOM (avoid PowerShell 5.1 `Set-Content -Encoding UTF8`, which adds a BOM
  that breaks `.cmd` scripts) and verify before finishing that no non-`.sh`
  touched files have bare LF (e.g. `git ls-files --eol` for tracked files, or
  checking raw bytes for untracked files).
- Always run `.\scripts\build.cmd -RunTests` after changes and report the
  result. Do not commit or push unless asked.

## Repository layout

- `Engine/`: main application (`Engine.exe`).
  - `src/Main.cpp`: Win32 window (`960x640`), system initialization, hardcoded
    scene creation, and fixed 60 FPS main loop (`GlobalConfig.h`).
  - `src/core/`: `ThreadPool` (7 workers), `JobGraph`, `PoolAllocator`,
    `BitFlags`, `StackString`, `UniqueFunction`, `DataFilePath`.
  - `src/datamodel/`: scene graph (`Scene`, `Object` tree, `DMTrackedObject` /
    `DMTrackedProperty` change events), `DMMesh`, `DMCamera`, `DMLight`,
    `DMPhysics`, `Terrain`, and `bvh/` (`BVH`, `TLAS`).
  - `src/rendering/`:
    - `VisualSystem`: top-level graphics orchestrator; owns `Device`,
      `DeviceContext`, `MainRenderTargets`, managers, and frame begin/end.
    - `core/`: API-agnostic RHI (`Device.h`, `Buffer.h`, `Texture.h`,
      `RenderTarget.h`, `Geometry.h`, `Material.h`, `Mesh.h`, `Camera.h`,
      `Frustum.h`, `RenderPass.h`, `RenderSettings.h`, `VertexStreamIDs.h`) and
      its D3D11 backend under `core/d3d11/`.
    - `pipeline/`: `RenderManager` (draw-block storage, culling, pass building,
      instanced batching) and `DrawCall.h`.
    - `scene/`: `SceneListener` (consumes datamodel events) and `SceneManager`
      (tracks cameras/meshes and registers `DrawBlock`s with `RenderManager`).
    - `resources/`: `ResourceManager` (`MeshPool` batching, async mesh jobs,
      texture loading), `MaterialManager`, `MeshBuilder`, `TextureBuilder`, and
      `files/` (`GLTFFile` via `cgltf`, `PNGFile` via `lodepng`/`stb_image`).
    - `lights/`: `LightManager`, `SunLight`, `Light`, `LightDataGPU.h` (shadow
      atlas & cascades).
    - `postfx/`: `PostFXManager` (fullscreen quad, optional sky pass,
      `PassthroughPS` copy to swapchain).
    - `terrain2D/`: 2D heightmap terrain manager, material store, generator.
    - `VisualDebug`: per-frame 3D debug points, lines, boxes, frustums.
  - `src/physics/`: `PhysicsSystem`, dynamic `AABBTree`, GJK, `PhysicsObject`.
  - `src/input/`: Win32 input dispatch (`InputSystem`, `InputState`, `EventHandler`).
  - `include/`: vendored headers/sources (`imgui`, `cgltf`, `lodepng`, `stb`).
  - `shaders/`: HLSL 5.0 shaders (`vs_5_0`, `ps_5_0`) and `shaders/include/`
    (`.hlsli` shared headers).
  - `data/`: runtime test meshes and textures (keep large external scenes out
    of git).
- `Math/`: static library (`Utility.lib`, `Math\Math.vcxproj`).
  - `include/math/`: `Vector2/3/4`, `Matrix3/4`, `Quaternion`, `Transform`,
    `CFrame`, `AABB`, `OBB`, `Plane`, `Triangle`, `Color`, `PerlinNoise`,
    `QuickHull`, `ConvexHull`, `Compute`.
  - `include/core/`: `SlotMap`, `DynamicBitset`.
  - `include/util/`: `Logging.h` (`PRINTLOG`, writes timestamped entries to
    `Engine.log`), `Profiling.h` (`PROFILE_SCOPE`), `RenderDoc.h`
    (in-app RenderDoc capture via `C:\Program Files\RenderDoc\renderdoc.dll`).
- `CommonTests/`: GoogleTest executable (`CommonTests.exe`), linked against
  `Utility.lib` (`Math`).
- `scripts/`: CLI build/run scripts (`build.ps1`/`build.cmd`, `run.ps1`/`run.cmd`) and the native WPF launcher (`scripts/launcher/`, launched via root `launcher.cmd`).

## Frame flow and data flow

Per-frame order in `Main.cpp`:
1. Pump Win32 messages (ImGui + `InputSystem`).
2. `input_system.update()`
3. `visual_system.renderPrepare()`:
   - `scene_listener->update()` translates datamodel property changes into
     `SceneManager::UpdatePacket`s.
   - `scene_manager->update()` loads pending mesh/material resources and adds
     ready `DrawBlock`s to `RenderManager`.
   - `light_manager` pulls datamodel lights and updates sun cascades.
   - `resource_manager->updatePerform()` compacts/uploads `MeshPool` buffers.
   - Builds `RenderView` from the active `Camera` and passes it to
     `RenderManager::setMainView()`.
4. `visual_system.renderPerform()`:
   - `terrain2D->updatePerform(...)`
   - `beginRenderFrame()`: starts GPU pass queries, clears `colorMainTarget`.
   - `render_manager->perform()`: binds global textures/CBs, clears depth,
     `buildVisibleSet()` (OBB frustum cull), `kOpaque` pass, `kDebug` pass.
   - `visual_debug->render()`
   - `postfx_manager->render()` (optional sky pass)
   - `endRenderFrame()`: `PassthroughPS` copies `colorMain` to the swapchain
     back buffer, renders ImGui, ends GPU queries, `swapchain->Present(1, 0)`,
     resets CPU profiler.
5. `physics_system` pull → update → push.
6. `scene_graph.updateAndCleanObjects()`.

## Rendering contracts and conventions

- **Math & coordinate space:**
  - `Matrix4` (`Math/include/math/Matrix4.h`) is **column-major**
    (`data[col][row]`), matching HLSL default `float4x4` with column vectors
    (`mul(matrix, pos)`).
  - Camera looks along `+Z` by default and projects into Direct3D clip space
    `[-1, 1] x [-1, 1] x [0, 1]`.
  - Depth is currently **standard Z** (`0` at near, `1` at far;
    `D3D11_COMPARISON_LESS`, cleared to `1.0f` in `D3D11Device.cpp`).
- **Constant buffer layout (`RenderManager.cpp`, `V_Common.hlsli`,
  `P_Common.hlsli`, `V_TexturedMesh.hlsl`):**
  - `VCB0`: `screenFromWorld` (`mLocalToFrustum * mWorldToLocal`).
  - `VCB1`: `viewMatrix`, `projectionMatrix`.
  - `VCB2`: per-draw / technique constant buffer (when set on `Technique`).
  - `VCB3`: global `InstanceData` pool (currently a single D3D11 constant
    buffer, capped at `kConstantBufferMaxSize = 65536` bytes).
  - `VCB4`: per-batch `InstanceDataKey` index list (`SV_InstanceID` lookup).
  - `VCB5`: skinning joint matrices (`SKINNED_MESH` pin).
  - `PCB0`: `GlobalPixelShaderData` (camera pos/dir/near/far,
    `mWorldToScreen`, `mScreenToWorld`, viewport resolution).
  - `PCB1`: light / cascade shadow data (`LightManager::bindLightData`).
  - `PCB2`: per-draw / post-FX parameters.
- **Global pixel texture slots:** `t0` = `color_atlas`, `t1` = `shadow_atlas`.
- **Vertex streams (`VertexStreamIDs.h`):** separate non-interleaved vertex
  buffers per stream (`PosXYZ_TexU`, `NormXYZ_TexV`, `ColorRGBA`, `JOINTS`,
  `WEIGHTS`). If `VertexDataStream` changes, also update `StreamStrides` in
  `VertexStreamIDs.cpp` and `VertexAddressors` in `MeshBuilder.cpp`.
- **Shaders (`D3D11ShaderCompiler.cpp`):**
  - All shaders are registered in `GetShaderConfigs()` inside
    `D3D11ShaderCompiler.cpp` (hot-reloadable via ImGui
    `Render/Core -> Reload Shaders`, and verifiable headlessly via
    `Engine.exe --check-shaders [--no-cache]` or
    `.\scripts\build.cmd -CheckShaders [-NoShaderCache]`).
  - `#include` resolves relative to `shaders/include/`. Cache freshness checks
    both the `.hlsl` file and the max `last_write_time` under
    `shaders/include/`. Compile errors/warnings are written via `PRINTLOG` to
    `Engine.log` (truncated on each startup).

## Known engine limitations and gotchas

Keep these in mind before designing or modifying features:
- **RHI scope today:** `Device` / `DeviceContext` currently expose only
  `Vertex`/`Index` buffers, `vs_5_0`/`ps_5_0` shaders, and
  `ShaderResource | DepthStencil | RenderTarget` textures. Compute shaders
  (`cs_5_0`), UAVs, `StructuredBuffer`s, indirect draw arguments, and per-mip
  views are not implemented yet.
- **Frustum culling is currently inactive for meshes:** `RenderManager` checks
  `drawBlock.extents != AABB()`, but `SceneManager` does not yet copy mesh
  AABBs into `DrawBlockImpl::extents`.
- **glTF loader limits:** `GLTFFile::ReadGLTFMesh` currently asserts a single
  mesh with a single triangle primitive and ignores materials/node hierarchy.
- **Hardcoded aspect ratio:** `Camera.cpp` defines `ASPECT_RATIO (1920.f /
  1080.f)` independently of the `960x640` window size in `Main.cpp`.
- **ImGui texture viewer leak:** `D3D11Texture::renderToImGui(slice)` creates a
  new `ID3D11ShaderResourceView` every frame when `slice != 0` without
  releasing it.

## Debugging, profiling, and style

- **ImGui:** register panels via `ImGuiHelper::RegisterImGuiCallback("Menu/Item", ...)`.
- **GPU timings:** wrap passes in `context->beginPass("Name")` / `endPass()`
  (`D3D11PassTracker` emits RenderDoc/PIX annotations and timestamp queries
  shown in `Render/Core`).
- **CPU timings:** use `PROFILE_SCOPE("Name")` (`Math/include/util/Profiling.h`,
  shown in the `Profiler` ImGui menu).
- **RenderDoc:** initialized at startup (`RenderDoc::InitializeRenderDoc()`),
  triggered from `Render/Renderdoc`.
- **Formatting:** follow `Engine/.clang-format` (LLVM base, 4-space
  indent, Allman braces on classes/structs/functions/control statements/namespaces,
  left-aligned pointers `T* ptr`). Keep CRLF line endings (matching
  `.editorconfig` and `.gitattributes`; `.sh` files use LF).
