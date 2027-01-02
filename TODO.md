# Graphics-Engine Follow-up & Hardening Backlog

Companion checklist to `AGENTS.md` tracking planned plumbing, hardening items,
latent bugs spotted during audits, and upcoming learning-lab work.

---

## 1. Point B — Inspection & Testing Plumbing

- [x] **B.1: Automated CLI Frame Capture (`CommandLine` + `VisualSystem`)**
  - Extend `Engine::CommandLineArgs` with `--frames <N>` and `--capture <path.png>`.
  - Add D3D11 staging-texture readback + PNG export (reusing vendored `lodepng`, capturing `colorMain` pre-ImGui RGBA while showing the window normally).
- [ ] **B.2: Debug Texture & Mip Viewer Plumbing**
  - Fix the per-frame `ID3D11ShaderResourceView` leak in `D3D11Texture::renderToImGui(uint8_t slice)` when `slice != 0`.
  - Cache per-`(slice, mip)` SRVs (released in `~D3D11Texture`) and add ImGui slice/mip controls.
  - Add a lightweight ImGui debug-view texture registry so passes (depth buffer, shadow atlas, future HZB mips) can register inspectable textures cleanly.
- [x] **B.3: `CommonTests` Math Unit Tests (`CommonTests/math/`)**
  - Follow-up: add `Frustum` unit tests (currently under `Engine/src/rendering/core/Frustum.*`) and add tests for `CubicInterp` once fixed below.

---

## 2. Known Bugs & Legacy Cleanup Backlog

### `Math/` (spotted during B.3 test authoring)
- [ ] **Broken `CubicInterp` formula:** `Math/src/math/Compute.cpp` (`L54-L59`) computes `(b - a + 1.5f) * t^3 - 1.5f * t^2 + a`, which does not have zero slope at `t = 1` (standard Hermite smoothstep is `a + (b - a) * (3t^2 - 2t^3)`).
- [ ] **`PerlinNoise` implementation quirks (`Math/src/math/PerlinNoise.cpp`):**
  - `grad2D` case `0x7` (`L50-L53`) returns `(-x - y) / sqrt2` instead of `(x - y) / sqrt2`.
  - `seedGenerator` loop (`L149`) runs `i < 254`, skipping `i = 254`.
  - `noise2D` / `noise3D` pass faded `xf`/`yf`/`zf` into `grad2D`/`grad3D` instead of the raw fractional cell offsets `x - floor(x)`, etc.
- [ ] **`computeSizeOfMip` edge case:** `Math/src/math/Compute.cpp` (`L19`) returns `originalTexelSize >> mip` without clamping to `1`.
- [ ] **Const-correctness:** `Matrix3::operator*(Matrix3&)`, `Vector4::operator*(Matrix4&)`, `Vector4::magnitude()`, and `Plane::distanceTo*()` are missing `const`.

### Engine & Shaders (spotted during Point A / audits)
- [ ] **`Camera::getPosition()` dangling reference:** `Engine/src/rendering/core/Camera.cpp` (`L79-L84`) returns `const Vector3&` to a local temporary (`warning C4172` in Release LTCG).
- [ ] **`Camera::forward()` translation bug:** `Engine/src/rendering/core/Camera.cpp` (`L74-L78`) multiplies `local_to_world_matrix * Vector4(0, 0, 1, 1)` (`w = 1` adds camera position to the forward vector instead of using `w = 0`).
- [ ] **`TextureAtlas` deallocation / slot reuse:** `Engine/src/rendering/core/TextureAtlas.*` only supports `allocateTexture(...)` with no `freeTexture(...)`, so destroying local lights cannot reclaim shadow atlas space yet.
- [ ] **Hardcoded camera aspect ratio:** `Camera.cpp` hardcodes `ASPECT_RATIO (1920.f / 1080.f)` independently of the `960x640` window size in `Main.cpp`.
- [ ] **Frustum culling inactive for meshes:** `SceneManager` does not populate `DrawBlockImpl::extents`, so `RenderManager::buildVisibleSet` skips OBB frustum culling.
- [ ] **Pre-existing HLSL compiler warnings (surfaced by `--check-shaders --no-cache`):**
  - `shaders/include/Common.hlsli(1)`: `warning X3568: 'once' : unknown pragma ignored` (FXC requires `#ifndef` include guards).
  - `shaders/include/Utility.hlsli(31)`: `warning X4008: floating point division by zero`.
  - `shaders/Post_Underwater.hlsl(75)`: `warning X3571: pow(f, e)` on potentially negative `f`.
  - `shaders/P_TexturedMesh.hlsl(28)`, `shaders/Post_Abovewater.hlsl(70,72,82)`, `shaders/Post_Underwater.hlsl(73)`: `warning X3206: implicit truncation of vector type`.
- [ ] **Legacy / unused shaders & subsystems audit:** review and decide what to remove or modernize (e.g. `Luminance.hlsl`, `VertexShader.hlsl`, legacy `ShadowShader*`, `MarchingCube`, etc.).
- [ ] **Logging follow-ups (deferred from A.3):** log severities (`INFO` / `WARN` / `ERROR`) and an in-app ImGui log viewer panel.

---

## 3. Point C — Feature Enablers (Build Just-In-Time for Labs)

- [ ] **D3D11 RHI extensions:** compute shaders (`cs_5_0`), UAVs, `StructuredBuffer`s, indirect draw arguments (`DrawIndexedInstancedIndirect`), and per-mip SRV/UAV views.
- [ ] **glTF 2.0 importer expansion:** lift single-mesh / single-primitive / ignored-materials / ignored-hierarchy limits in `GLTFFile` (*user decides vertex format, material mapping, and scene-node mapping*).
- [ ] **Procedural stress-scene generators:** configurable occluder city / instanced grids / dense overdraw fields for performance experiments.

---

## 4. Learning Labs & Hub Integration

- [ ] **Pilot Lab — Hi-Z Occlusion Culling** (see `Hub/ideas/ai-assisted-learning-labs.md`):
  1. Trace depth & culling flow in the engine.
  2. Write 1-page design doc (pass placement, latency model, reduction & mip-selection invariants, failure cases).
  3. Build in thin visual slices (depth pyramid + mip viewer -> single-box test -> real culling -> edge cases).
  4. Explain the full flow back to the tutor.
- [ ] **Hub `/lab` integration (after pilot findings):**
  - Create `Hub/skills/lab/SKILL.md` for coding-agent lab sessions.
  - Extend `Hub/skills/tutor/scripts/tutor.py` to track lab milestones and record engine-implementation evidence (keeping in-site `tutor_agent.py` sandboxed inside `Hub`).
  - Surface lab progress on Hub topic pages.

---

## 5. Scene Frontend & Rendering API Migration (Incremental)

Target architecture: a lightweight `Scene` frontend holds user-facing descriptors,
dirty bits, and strongly-typed rendering handles. ImGui, file import/export,
future datamodel layers, or an MCP server all mutate `Scene` and set dirty bits;
`VisualSystem::renderPrepare()` flushes dirty state into per-subsystem APIs
(`RenderManager`, `LightManager`, `Terrain2DManager`) while `renderPerform()`
executes rendering (kept read-only on scene state so it can go wide later).
Remove slices below as they complete.

- [ ] **Slice 2 — `Scene` Frontend, ImGui Editor & Portable Scene Files:**
  - *Design contract:* `Scene` lives outside `Engine/src/rendering/` (under `Engine/src/scene/`, in `namespace Engine`, zero dependency on `Engine::Graphics`), owned by `Main.cpp`. `VisualSystem::renderPrepare(const Scene&)` is read-only on `Scene` and each subsystem syncs its slice of `Scene` (starting with `Engine/src/rendering/RenderScene.{h,cpp}` mirroring meshes into `{ DrawBlockHandle, shared_ptr<Geometry>, shared_ptr<Material> }` and owning the main `Camera`). `Main.cpp` calls `scene.clearDirtyState()` right after `renderPrepare(scene)` to clear dirty bits and erase `Removed` tombstones.
  - [x] **Step 1 — `Math::Transform` refactor:** compose `CFrame` + `Vector3 scale`, add `getCFrame()`/`setCFrame(...)`, implement `translationMatrix()`, update `CommonTests`.
  - [x] **Step 2 — Lightweight `Scene` class (`Engine/src/scene/Scene.{h,cpp}`, `MeshEntity.{h,cpp}`, `CameraEntity.{h,cpp}`):**
    - Strongly-typed `MeshEntityHandle` and `CameraEntityHandle` backed by `SlotMap`.
    - `MeshEntity`: `name`, `MeshDesc { path }`, `MaterialDesc { colormap }`, `Math::Transform`, `MeshEntityDirtyFlags` (`None`, `Added`, `Removed`, `MeshDirty`, `MaterialDirty`, `TransformDirty`). Entity mutators set dirty bits; `Scene::removeMesh` marks `Removed` and immediately hides the entity from public queries/iteration until `clearDirtyState()` erases it.
    - `CameraEntity`: `name`, `Math::CFrame`, `fov`, `zNear`, `zFar`, per-entity `dirty` flag; multiple cameras per scene with one `activeCamera` handle (explicit `setActiveCamera`) and `Scene::isCameraDirty()` combining active selection changes with the active camera's dirty flag.
  - [x] **Step 3 — Renderer-side `RenderScene` & `Main.cpp` cutover:**
    - Internal `Engine/src/rendering/RenderScene.{h,cpp}` owned by `VisualSystem`, mirroring `MeshEntityHandle -> { DrawBlockHandle, shared_ptr<Geometry>, shared_ptr<Material> }` in a direct-indexed `std::vector` and owning the synced main `Camera`.
    - Handles `Removed`, `Added`/`MeshDirty`/`MaterialDirty` (reloading only dirty resources; no `DrawBlock` if either resource is missing/empty), `TransformDirty` (`updateInstanceData`), and `isCameraDirty()` (resetting `main_camera` to default `CameraDesc{}` if no active camera).
    - Wired into `VisualSystem::renderPrepare(const Scene&)`, moved `Main.cpp` onto `Scene` + `scene.clearDirtyState()`, and removed direct `ResourceManager`/`MaterialManager`/`RenderManager` calls from `Main.cpp`.
  - [x] **Step 4 — ImGui Scene Inspector / Editor (`Engine/src/scene/SceneInspectorImGui.{h,cpp}`):**
    - Registered via `ImGuiHelper::RegisterImGuiCallback("Scene/Scene Inspector", ...)`; single split window listing cameras and meshes with `+ Mesh`, `+ Camera`, `Delete`, `Set Active` / `Clear Active`, name editing, position/scale editing (rotation deferred), camera FOV/near/far controls, and `data/` asset dropdowns (`.gltf`/`.glb` and `.png`) with Refresh.
    - Splits ImGui input gating (`ImGuiHelper::WantsTextInput()` for WASD movement, `ImGuiHelper::WantsCaptureMouse()` for right-click look) so camera movement stays usable while the Inspector window is open and only pauses while actively typing or interacting with UI widgets.
  - [ ] **Step 5 — Portable Scene File Import/Export & `--scene` CLI/Launcher wiring** (design round after Step 4).
- [ ] **Slice 3 — Subsystem Readiness & Future Frontends:**
  - `LightManager` + `ShadowLight`: once lighting/shadows are re-enabled, separate sun cascades from `SlotMap<ShadowLight>`, keep `ShadowMapQuality` internal, add strongly-typed `LightHandle`, `LightDesc` (`CFrame`, `Color`, `brightness`, `range`) + `LightDirtyFlags`, `SunDesc` (`direction`) + `SunDirtyFlags`, and remove the hardcoded per-frame `updateSunDirection` in `VisualSystem::renderPrepare()`.
  - `Terrain2DManager`: expose singleton `TerrainDesc` + dirty bits (including `enabled`) on `VisualSystem`, and move quadtree / draw-block mutations out of `renderPerform()` into `renderPrepare()`.
  - Optional future MCP server frontend driving `Scene` so agents can construct/edit test scenes.
